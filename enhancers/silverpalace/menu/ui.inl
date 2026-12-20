// SPDX-License-Identifier: MIT
void WidgetConfig(bool load, bool changed_only) {
    // The first widget build saved Focus=true for every row, even untouched
    // ones. Migrate that default once; subsequent explicit choices are kept.
    bool focus_opt_in = false;
    bool migrated = false;
    if (load) rats::config::Get(kConfigSection, "UI.Widget.FocusOptIn", focus_opt_in);
    const auto field = [&](const std::string& prefix, const char* name, auto* value) {
        const auto key = prefix + name;
        if (load) rats::config::Get(kConfigSection, key.c_str(), *value);
        else rats::config::Set(kConfigSection, key.c_str(), *value);
    };
    for (size_t i = 0; i < widget_controls::group_config.size() + widget_controls::config.size(); ++i) {
        if (changed_only && !dirty_widgets[i]) continue;
        const bool group = i < widget_controls::group_config.size();
        const auto index = group ? i : i - widget_controls::group_config.size();
        auto& control = group ? widget_controls::group_config[index] : widget_controls::config[index];
        auto prefix = std::string("UI.Widget.") + (group ? "Group" + std::to_string(index) : ui_widgets::definitions[index].id) + ".";
        if (load && !group && ui_widgets::definitions[index].legacy_settings
            && !rats::config::Get(kConfigSection, (prefix + "Independent").c_str(), control.independent)) {
            // Split old toolbar rules into their constituent entries. Existing
            // toolbar shortcuts continue toggling that same set of buttons;
            // each entry can subsequently be rebound independently.
            prefix = std::string("UI.Widget.") + ui_widgets::definitions[index].legacy_settings + ".";
            migrated = true;
        }
        field(prefix, "Independent", &control.independent);
        field(prefix, "Mode", &control.rule.mode);
        field(prefix, "Transparency", &control.rule.transparency);
        field(prefix, "Delay", &control.rule.delay_seconds);
        field(prefix, "Hover", &control.rule.reveal_hover);
        field(prefix, "GroupHover", &control.rule.reveal_group_hover);
        field(prefix, "Focus", &control.rule.reveal_focus);
        if (load && !focus_opt_in) {
            control.rule.reveal_focus = false;
            rats::config::Set(kConfigSection, (prefix + "Focus").c_str(), false);
        }
        field(prefix, "Notification", &control.rule.reveal_notification);
        field(prefix, "Quest", &control.rule.reveal_quest);
        const bool supports_combat = group
            ? std::any_of(std::begin(ui_widgets::definitions), std::end(ui_widgets::definitions), [index](const auto& entry) {
                return entry.group == static_cast<int>(index) && (entry.capabilities & rats::ui::widgets::Combat);
            })
            : (ui_widgets::definitions[index].capabilities & rats::ui::widgets::Combat) != 0;
        if (supports_combat)
            field(prefix, "Combat", &control.rule.reveal_combat);
        field(prefix, "Hotkey", &control.hotkey);
        field(prefix, "Controller", &control.controller);
        field(prefix, "PreviousMode", &control.previous_mode);
        if (load) {
            control.rule.mode = std::clamp(control.rule.mode, 0, 2);
            control.rule.transparency = std::clamp(control.rule.transparency, 0, 100);
            control.rule.delay_seconds = std::clamp(control.rule.delay_seconds, 3, 300);
            if (control.previous_mode != 0 && control.previous_mode != 2) control.previous_mode = 0;
            if (!hotkeys::Valid(control.hotkey, true)) control.hotkey = 0;
        }
    }
    if (load) widget_controls::rules_dirty = true;
    dirty_widgets.reset();
    if (!changed_only) rats::config::Set(kConfigSection, "UI.Widget.FocusOptIn", true);
    if (load && migrated) WidgetConfig(false);
}
void DrawWidgetControls() {
    namespace widgets = rats::ui::widgets;
    static widgets::MenuState menu;
    static const std::vector<const char*> groups(ui_widgets::groups.begin(), ui_widgets::groups.end());
    std::vector<widgets::MenuRow> rows;
    std::vector<size_t> indices;
    const auto capabilities = [](size_t index) {
        auto caps = ui_widgets::definitions[index].capabilities;
        if (!widget_controls::input.HoverReady()) caps &= ~(widgets::Hover | widgets::GroupHover);
        if (!widget_controls::input.FocusReady() || !widget_controls::navigation.Ready()) caps &= ~widgets::Focus;
        return caps;
    };
    widget_controls::inspect_until = GetTickCount64() + 500;
    for (size_t group = 0; group < groups.size(); ++group) {
        unsigned caps = 0; bool available = false;
        for (size_t i = 0; i < widget_controls::config.size(); ++i) if (ui_widgets::definitions[i].group == static_cast<int>(group)) {
            caps |= capabilities(i); available |= widget_controls::counts[i] != 0;
        }
        // Group IDs are fixed labels; child IDs are stable configuration keys.
        rows.push_back({groups[group], "Group defaults", static_cast<int>(group), widget_controls::group_config[group].rule, caps, true, true, available});
        indices.push_back(group);
        for (size_t i = 0; i < widget_controls::config.size(); ++i) {
            const auto& definition = ui_widgets::definitions[i];
            if (definition.group != static_cast<int>(group)) continue;
            const auto& state = widget_controls::config[i];
            rows.push_back({definition.id, definition.label, definition.group, widget_controls::Effective(i), capabilities(i),
                false, state.independent, widget_controls::counts[i] != 0, widget_controls::hidden[i],
                !widget_controls::counts[i] ? "Not present in the current screen" : widget_controls::item_status[i].empty() ? "Game default" : widget_controls::item_status[i].c_str()});
            indices.push_back(widget_controls::group_config.size() + i);
        }
    }
    rats::ui::StatusText(widget_controls::status.c_str());
    widgets::DrawMenu(&menu, groups, &rows, [&](int row_index, bool inheritance) {
        const auto index = indices[row_index]; auto& row = rows[row_index];
        if (index < widget_controls::group_config.size()) {
            widget_controls::group_config[index].rule = row.rule;
            for (size_t i = 0; i < widget_controls::config.size(); ++i) if (ui_widgets::definitions[i].group == static_cast<int>(index)) widget_controls::Changed(i);
        } else {
            const auto element = index - widget_controls::group_config.size();
            auto& control = widget_controls::config[element];
            if (inheritance && row.independent) control.rule = widget_controls::Effective(element);
            control.independent = row.independent;
            if (!inheritance) control.rule = row.rule;
            row.rule = widget_controls::Effective(element); widget_controls::Changed(element);
        }
        WidgetConfig(false);
    }, [&](int row_index) {
        const auto index = indices[row_index];
        auto& control = index < widget_controls::group_config.size() ? widget_controls::group_config[index] : widget_controls::config[index - widget_controls::group_config.size()];
        const int id = kWidgetHotkeyBase + static_cast<int>(index);
        DrawHotkeyBinding(id, control.hotkey);
        constexpr const char* names[]{"None", "Back + D-pad Up", "Back + D-pad Down", "Back + D-pad Left", "Back + D-pad Right", "Back + A", "Back + B", "Back + X", "Back + Y"};
        constexpr uint16_t masks[]{0,0x21,0x22,0x24,0x28,0x1020,0x2020,0x4020,0x8020};
        static hotkeys::Capture controller_capture;
        const auto choice = [&](uint32_t mask) {
            for (int i = 1; i < static_cast<int>(std::size(masks)); ++i) if (mask == masks[i]) return i;
            return 0;
        };
        const auto assign = [&](int target, uint32_t mask) {
            if (target != id) return;
            control.controller = static_cast<uint16_t>(mask);
            WidgetConfig(false);
        };
        int selected = choice(control.controller);
        ImGui::TextUnformatted("Controller shortcut"); ImGui::SetNextItemWidth(-1.f);
        if (ImGui::Combo("##controller", &selected, names, static_cast<int>(std::size(names)))) {
            controller_capture.Begin(id, ImGui::GetFrameCount());
            controller_capture.Offer(masks[selected], GameHotkeys(true), assign);
            if (controller_capture.pending) ImGui::OpenPopup("share_controller");
        }
        ImGui::SetItemTooltip("Toggles Hide for this element or group. Uses the active controller without remapping game input.");
        if (controller_capture.id == id) {
            if (ImGui::BeginPopup("share_controller")) {
                DrawShareHotkey(&controller_capture, names[choice(controller_capture.pending)], assign);
                ImGui::EndPopup();
            } else controller_capture.Cancel();
        }
    });
}
void SaveUISettings() {
    rats::config::Set(kConfigSection, "UI.Enabled", ui_enabled);
    rats::config::Set(kConfigSection, "UI.HideAll", whole_ui_hidden);
    rats::config::Set(kConfigSection, "UI.HideAllHotkey", whole_ui_hotkey);
    WidgetConfig(false);
}
void LoadUISettings() {
    rats::config::Get(kConfigSection, "UI.Enabled", ui_enabled);
    rats::config::Get(kConfigSection, "UI.HideAll", whole_ui_hidden);
    rats::config::Get(kConfigSection, "UI.HideAllHotkey", whole_ui_hotkey);
    if (!hotkeys::Valid(whole_ui_hotkey, true)) whole_ui_hotkey = 0;
    bool labels = false;
    rats::config::Get(kConfigSection, "HDR.WorldLabelLayer", labels);
    hdr::Enable(labels);
    bool pause = true;
    rats::config::Get(kConfigSection, framegen::key, pause);
    framegen::enabled = pause;
    WidgetConfig(true);
}
bool DrawUI(reshade::api::effect_runtime*, const char* search) {
    const auto matches = [&](const char* keywords) {
        return std::search(keywords, keywords + std::strlen(keywords), search, search + std::strlen(search),
            [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); }) != keywords + std::strlen(keywords);
    };
    const bool visibility = matches("UI Visibility Enable UI controls Hide UI Hotkey Reset UI settings");
    const bool widgets = matches("Individual widgets HUD UID Ping separator Minimap Map image Map icons Tracked markers Weather Player marker Battle radar enemy markers Monster radar wave Collection radar wave Quest Log Menu Buttons Tutorials Combat Team List Chat Prompts Story Welcome Screen Walk Run Function Wheel Quest button Transparency Auto-hide Hover Focus Controller Notifications");
    const bool composite = matches("HDR UI composition NPC speech bubbles icons investigation eye markers wall text world labels");
    const bool menus = matches("Pause frame generation in menus framegen DLSS FG FSR XeFG XeSS");
    const bool artwork = matches("Overlay appearance Use Silver Palace Theme ReShade skin Apply header to addon tab banner Header artwork Munin Hugin Cinderella Red Rose Original panorama Asset browser textures");
    if (artwork) appearance::Draw();
    const std::lock_guard lock(probe::callback_mutex);
    if (visibility || widgets) {
        rats::ui::skin::SeparatorText("UI Visibility");
        if (!dispatch.thread) {
            rats::ui::StatusText(runtime_status.load());
            if (hook_attempted && !hook_installed && rats::ui::skin::Button("Retry game thread")) {
                hook_attempted = false; validation_attempts = 0; next_validation = 0;
            }
        }
        rats::ui::VisibilityMenu controls;
        controls.enabled = ui_enabled; controls.hidden = whole_ui_hidden;
        controls.status = ui_restoring ? "Restoring UI..." : ui_enabled && whole_ui_hidden
            ? (ui_target && ui_override.active && ui_target->HasOpacity() && ui_target->VisibilitySetter() ? "Hidden" : ui_hide_status.c_str()) : nullptr;
        controls.set_enabled = [](bool enabled) { ui_enabled = enabled; SaveUISettings(); };
        controls.set_hidden = [](bool hidden) { whole_ui_hidden = hidden; ui_failed = false; ui_next_bind = 0; SaveUISettings(); };
        controls.draw_hotkey = [] { DrawHotkeyBinding(kWholeUiHotkey, whole_ui_hotkey); };
        controls.draw_widgets = DrawWidgetControls;
        controls.reset = [] {
            widget_controls::group_config = {}; widget_controls::config = {};
            for (size_t i = 0; i < widget_controls::config.size(); ++i) widget_controls::Changed(i);
            whole_ui_hidden = false; whole_ui_hotkey = 0; hotkey_capture.Cancel(); SaveUISettings();
        };
        rats::ui::DrawVisibilityMenu(controls);
        if (ui_failed && rats::ui::skin::Button("Retry UI binding")) { ui_failed = false; ui_next_bind = 0; ui_binding_capture.reset(); }
    }
    if (menus) {
        rats::ui::skin::SeparatorText("Game menus");
        bool pause = framegen::enabled;
        if (rats::ui::skin::Checkbox("Pause frame generation in menus", &pause)) {
            framegen::enabled = pause;
            framegen::sampled = 0;
            framegen::menu_mode = 0;
            rats::config::Set(kConfigSection, framegen::key, pause);
        }
        ImGui::SetItemTooltip("Temporarily disable DLSS, Xe or FSR frame generation while the game is in menu mode. DLSS keeps its resources allocated for a faster return to gameplay. Upscaling stays unchanged.");
        if (framegen::pause.owned && framegen::pause.failed) rats::ui::StatusText(framegen::pause.status.c_str());
        else if (pause) {
            if (!lookup_ready) rats::ui::StatusText(runtime_status.load());
            else if (!framegen::sampled || GetTickCount64() - framegen::sampled.load() >= 1000)
                rats::ui::StatusText("Waiting for game input. Open the game's Graphics settings.");
            else if (framegen::provider)
                rats::ui::StatusText(framegen::pause.owned ? "Frame generation paused" : framegen::pause.status.c_str());
        }
    }
    if (composite) {
        rats::ui::skin::SeparatorText("HDR UI composition");
        bool enabled = hdr::add_widgets;
        if (rats::ui::skin::Checkbox("Add NPC speech bubbles, icons and wall text", &enabled)) {
            hdr::Enable(enabled);
            rats::config::Set(kConfigSection, "HDR.WorldLabelLayer", enabled);
        }
        if (enabled) rats::ui::StatusText(hdr::stage.load());
    }
    return visibility || widgets || menus || composite || artwork;
}
