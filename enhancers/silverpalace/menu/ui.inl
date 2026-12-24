// SPDX-License-Identifier: MIT
void WidgetConfig(bool load, bool changed_only) {
    // The first widget build saved Focus=true for every row, even untouched
    // ones. Migrate that default once; subsequent explicit choices are kept.
    bool focus_opt_in = false;
    bool migrated = false;
    if (load) rats::config::Get(kConfigSection, "UI.Widget.FocusOptIn", focus_opt_in);
    const auto field = [&](const std::string& prefix, const char* name, auto* value) {
        const auto key = prefix + name;
        if (load) return rats::config::Get(kConfigSection, key.c_str(), *value);
        rats::config::Set(kConfigSection, key.c_str(), *value);
        return true;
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
        rats::ui::skin::SettingLabel("Controller shortcut");
        if (rats::ui::skin::Combo("##controller", &selected, names, IM_ARRAYSIZE(names))) {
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
    }, nullptr, nullptr, theme_ui::HudElement);
}
void SaveUISettings() {
    rats::config::Set(kConfigSection, "UI.Enabled", ui_enabled);
    rats::config::Set(kConfigSection, "UI.HideAll", whole_ui_hidden);
    rats::config::Set(kConfigSection, "UI.HideAllHotkey", whole_ui_hotkey);
    WidgetConfig(false);
}
namespace game_fonts {
namespace fs = std::filesystem;
constexpr const char* keys[] = {"UI.Font.DefaultFile", "UI.Font.SerifFile", "UI.Font.ArtFile", "UI.Font.NumericFile", "UI.Font.MartianFile"};
std::string selected[std::size(keys)], folder;
std::vector<std::string> files;
font_files::Catalog installed;
font_files::Weights weights;
std::map<std::string,font_files::FaceMetrics> measuredFaces;
font_files::LocalFaces localFaces;
using Request = font_files::FontRequest<std::size(keys)>;
Request overrides;
Request::Jobs activeFonts, previousFonts;

struct Style {
    int size = 100, spacing = 0, lineSpacing = 100, thickness = 0;
    bool matchSize = true;
    bool operator==(const Style&) const = default;
};
std::array<Style, std::size(keys)> styles;

void StyleSettings(const char* role, Style* style, bool load) {
    const std::string prefix = std::string("UI.Font.") + role;
    const auto setting = [&](const char* suffix, auto* value) {
        const auto key = prefix + suffix;
        if (load) return rats::config::Get(kConfigSection, key.c_str(), *value);
        rats::config::Set(kConfigSection, key.c_str(), *value);
        return true;
    };
    setting("Size", &style->size);
    setting("MatchSize", &style->matchSize);
    setting("Spacing", &style->spacing);
    setting("LineSpacing", &style->lineSpacing);
    if (!setting("ThicknessPercent", &style->thickness)) {
        int stroke = 0;
        bool bold = false;
        if (!setting("Thickness", &stroke)) setting("Bold", &bold);
        style->thickness = bold ? 25 : 25 * std::clamp(stroke, 0, 4);
    }
    style->lineSpacing = std::clamp(style->lineSpacing, 50, 200);
    style->thickness = std::clamp(style->thickness, -100, 100);
    style->size = std::clamp(style->size, 50, 150);
    style->spacing = std::clamp(style->spacing, -100, 200);
}

void Publish(int choice) {
    namespace font = dialogue::fonts;
    if (!overrides.Begin(choice)) {
        const std::lock_guard guard(font::mutex);
        font::selection = 0;
        return;
    }
    decltype(font::paths) paths;
    std::array<font_files::FaceMetrics,std::size(keys)> metrics{};
    std::array<uint8_t,std::size(keys)> lighter{};
    Request::Jobs next;
    static_assert(std::size(keys) == std::tuple_size_v<decltype(paths)>);
    for (size_t i = 0; i < paths.size(); ++i) {
        const auto mode = (choice >> (4*i)) & 15;
        const int reduction = -styles[i].thickness;
        if (mode != 5) {
            if (mode > 6 || reduction <= 0) continue;
            const auto index = mode == 6 ? 4 : mode ? size_t(mode-1) : i;
            paths[i] = localFaces.Find(ui_capture::FontNames::english[index].typeface,installed,folder,files);
        } else if (selected[i].starts_with(font_files::prefix)) {
            const auto it = installed.find(selected[i].substr(sizeof(font_files::prefix) - 1));
            if (it != installed.end()) paths[i] = it->second;
        } else if (std::find(files.begin(), files.end(), selected[i]) != files.end()) {
            paths[i] = folder + "/" + selected[i];
        }
        if (mode == 5 && styles[i].matchSize && !paths[i].empty()) {
            auto [it, inserted] = measuredFaces.try_emplace(paths[i]);
            if (inserted) it->second = font_files::MeasureFace(paths[i]);
            metrics[i] = it->second;
        }
        if (reduction <= 0 || paths[i].empty()) continue;
        // Share one immutable file between roles and across unrelated edits.
        auto& job = next[i];
        for (const auto* pool : {&overrides.jobs,&next}) {
            const auto match = std::find_if(pool->begin(),pool->end(),[&](const auto& item) {
                return item && item->reduction == reduction && item->input == paths[i];
            });
            if (match != pool->end()) { job = *match; break; }
        }
        if (!job) job = font_files::ThinFont::Start(paths[i],reduction);
        if (!job->ready.load(std::memory_order_acquire)) { overrides.pending = true; continue; }
        const auto& original = job->input;
        paths[i] = job->output.empty() ? weights.Lighter(original,reduction,installed,folder,files) : job->output;
        if (paths[i] != original) lighter[i] = job->output.empty() ? 2 : 1;
        else if (mode != 5) paths[i].clear();
    }
    overrides.jobs = std::move(next);
    if (overrides.pending) return; // Publish the face and its style in the same revision.
    if (overrides.jobs != activeFonts) {
        // The game can still be resolving the previous lazy-loaded face.
        previousFonts = std::move(activeFonts);
        activeFonts = overrides.jobs;
    }
    const std::lock_guard guard(font::mutex);
    font::paths = std::move(paths);
    // One integer per style keeps all Lua results within the default stack.
    for (size_t i = 0; i < styles.size(); ++i) {
        const auto& style = styles[i];
        const auto mode = (choice >> (4*i)) & 15;
        const bool match = style.matchSize && mode && mode <= 6 && mode != (i == 4 ? 6 : int(i+1));
        // A saved preference on an original face must not enable the font scan.
        const bool unstyled = !match && style == Style{.matchSize = style.matchSize};
        // Bit 32 is the stroke sign, 33-34 select the lighter face, 35
        // matches glyph heights and 36-45 hold the file's baseline.
        font::file_heights[i] = metrics[i].heights;
        font::styles[i] = unstyled ? 0 :
            (style.size == 100 ? 0 : style.size) | ((style.spacing + 100) << 8) |
            (std::abs(style.thickness) << 17) | (uint32_t(style.lineSpacing) << 24) |
            (uint64_t(style.thickness < 0) << 32) | (uint64_t(lighter[i]) << 33) | (uint64_t(match) << 35) |
            (uint64_t(metrics[i].baseline) << 36);
        if (font::styles[i]) choice |= font::styled;
    }
    ++font::revision;
    font::error.clear();
    font::result = -1;
    font::selection = choice;
}

void Poll() {
    if (overrides.Ready()) Publish(overrides.roles);
}

void Scan(int choice, bool create) {
    if (!overrides.enabled) return Publish(choice);
    {
        const std::lock_guard lock(dialogue::fonts::mutex);
        ++dialogue::fonts::cache_generation;
    }
    files.clear();
    installed.clear();
    measuredFaces.clear();
    weights.Clear();
    localFaces.Clear();
    overrides.jobs = {};
    try {
        installed = font_files::Installed();
        wchar_t module[32768];
        const auto n = GetModuleFileNameW(reinterpret_cast<HMODULE>(&__ImageBase), module, DWORD(std::size(module)));
        if (n && n < std::size(module)) {
            const auto directory = fs::path(module).parent_path() / L"Fonts";
            folder = font_files::Utf8(directory);
            if (create) fs::create_directory(directory);
            if (fs::is_directory(directory)) {
                for (const auto& entry : fs::directory_iterator(directory)) {
                    if (!font_files::Supported(entry.path()) || entry.is_symlink() || !entry.is_regular_file()) continue;
                    files.push_back(font_files::Utf8(entry.path().filename()));
                }
                std::sort(files.begin(), files.end());
            }
        }
    } catch (const fs::filesystem_error&) { files.clear(); }
    Publish(choice);
}

// Four language themes followed by the standalone Martian font.
constexpr const char* labels[] = {"Default", "Serif", "Art", "Numeric", "Martian"};
constexpr const char* examples[] = {
    "HUD prompts, menu buttons, quest descriptions and other interface labels.",
    "Headings, notifications, NPC names, some dialogue and inventory counts.",
    "Ornamental lettering and special highlights within styled text.",
    "The Esc menu clock, clue totals and some prices. Other numbers can use the surrounding text style.",
    "Martian text, including timed dialogue choices."
};
static_assert(std::size(labels) == std::size(keys) && std::size(examples) == std::size(labels)
              && std::size(labels) == ui_capture::FontNames::english.size());

const auto& OriginalNames() {
    static ui_capture::FontNames originals;
    const auto& names = originals.faces;
    static ULONGLONG retry = 0;
    const auto now = GetTickCount64();
    if (!overrides.enabled || now < retry || !engine::image) return names;
    const engine::ReadScope reads;
    if (!ui_binding_capture) ui_binding_capture = CreateWidgetSession(true);
    if (ui_binding_capture && !ui_binding_capture->Done()) {
        ui_binding_capture->Step(std::chrono::microseconds(400));
        return names;
    }
    retry = now + 3000;
    if (ui_binding_capture && !ui_binding_capture->MainWidget()) ui_binding_capture.reset();
    if (ui_binding_capture) originals.Update(*ui_binding_capture);
    return names;
}

void Draw() {
    namespace font = dialogue::fonts;
    namespace skin = rats::ui::skin;
    const auto& names = OriginalNames();
    const float em = ImGui::GetFontSize();
    const float width = ImGui::GetContentRegionAvail().x;
    const int request = font::selection.load();
    const int selection = overrides.roles;
    const int count = font::result;
    bool reset = false, changed = false;
    ImGui::PushID("game_fonts");
    constexpr char heading[] = "Game fonts (Beta)";
    const bool illustrated = skin::current && theme_ui::visible == theme_ui::Panel::Fonts;
    if (illustrated) theme_ui::FeatureBand(theme_ui::illustrations::Fonts,heading,"Choose a typeface and adjust each text style.");
    const float actions = ImGui::CalcTextSize("(?)EnabledRefreshReset").x
        + 5*(ImGui::GetStyle().FramePadding.x + ImGui::GetStyle().ItemSpacing.x) + ImGui::GetFrameHeight() + em;
    const bool inlineActions = !illustrated && width >= ImGui::CalcTextSize(heading).x + actions;
    if (ImGui::BeginTable("##actions", inlineActions ? 2 : 1, ImGuiTableFlags_NoPadOuterX)) {
        ImGui::TableSetupColumn("##heading", ImGuiTableColumnFlags_WidthStretch);
        if (inlineActions) ImGui::TableSetupColumn("##buttons", ImGuiTableColumnFlags_WidthFixed);
        if (!illustrated) {
            ImGui::TableNextColumn();
            skin::SeparatorText(heading);
        }
        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        if (request && count < -1) ImGui::TextColored({1.f,.72f,.4f,1.f}, "(!)");
        else ImGui::TextDisabled("(?)");
        if (ImGui::BeginItemTooltip()) {
            ImGui::PushTextWrapPos(22.f*em);
            ImGui::TextUnformatted("Each font follows a text style across the game. Hover a label for examples. Keycap images keep their original lettering.");
            if (request) {
                ImGui::Separator();
                const int native = font::native_roles;
                if (count == -2) ImGui::TextUnformatted("Font unavailable. Check the file and refresh.");
                else if (count == -3) ImGui::TextUnformatted("Font update failed.");
                else if (count == -1) ImGui::TextUnformatted("Open the game's Graphics settings to connect.");
                else if (native) ImGui::Text("Game font manager active for %d language themes", native);
                else ImGui::Text("Updated %d text widgets", count);
                const std::lock_guard guard(font::mutex);
                if (!font::error.empty()) ImGui::TextUnformatted(font::error.c_str());
            }
            ImGui::PopTextWrapPos();
            ImGui::EndTooltip();
        }
        ImGui::SameLine();
        if (skin::Checkbox("Enabled", &overrides.enabled)) {
            rats::config::Set(kConfigSection, "UI.Font.Enabled", overrides.enabled);
            if (overrides.enabled && installed.empty() && files.empty()) {
                Scan(selection, false);
            } else {
                if (overrides.enabled) overrides.jobs = activeFonts;
                Publish(selection);
            }
        }
        ImGui::SetItemTooltip("Turn off all game font and style overrides without losing your settings.");
        if (width >= actions) ImGui::SameLine();
        ImGui::BeginDisabled(!overrides.enabled);
        if (skin::Button("Refresh")) Scan(selection, true);
        ImGui::SetItemTooltip("Rebuild replacement fonts and refresh Windows fonts and files in\n%s", folder.c_str());
        ImGui::SameLine();
        reset = skin::Button("Reset");
        ImGui::SetItemTooltip("Restore original fonts and styles, including saved Martian overrides");
        ImGui::EndDisabled();
        ImGui::EndTable();
    }

    float labelWidth = 0.f;
    // Keep the standalone Martian face selectable and its saved override
    // intact. Only the four language themes have editable rows.
    constexpr int themes = 4;
    for (int i = 0; i < themes; ++i) {
        const auto label = labels[i];
        const skin::Label text(label, false, em);
        labelWidth = std::max(labelWidth, text.width > 0 ? text.width : ImGui::CalcTextSize(label).x);
    }
    labelWidth += em*.6f;
    const bool annotated = skin::current && width >= 32.f*em;
    if (annotated) labelWidth = std::max(width*.44f,15.f*em);
    const int columns = !annotated && width >= 2*(labelWidth + 18.f*em) ? 2 : 1;
    int next = reset ? 0 : selection & (15 << (4*themes));
    ImGui::BeginDisabled(!overrides.enabled);
    if (reset) {
        styles[themes] = {};
        StyleSettings(labels[themes], &styles[themes], false);
        changed = true;
    }
    for (int i = 0; i < themes; ++i) {
        ImGui::PushID(i);
        if (i % columns) ImGui::SameLine(0, em);
        const float cell = (width - (columns-1)*em) / columns;
        const float x = ImGui::GetCursorPosX();
        const bool stacked = cell < labelWidth + 10.f*em;
        if (annotated) theme_ui::FontRole(i,labels[i],labelWidth);
        else {
            if (!stacked) ImGui::AlignTextToFramePadding();
            skin::RowLabel(labels[i], skin::Label(labels[i], false, em), stacked);
        }
        ImGui::SetItemTooltip("%s (%s)\n%s", names[i].typeface, names[i].asset, examples[i]);
        if (!annotated && !stacked) ImGui::SameLine(x + labelWidth);
        auto& file = selected[i];
        int mode = (selection >> (4*i)) & 15;
        if (mode > 6 || mode == i+1 || reset) mode = 0;
        const bool windows = file.starts_with(font_files::prefix);
        // Mode 5 is reserved for Windows and loose font files in saved settings.
        const auto* face = mode == 5 ? nullptr : &names[mode == 6 ? 4 : mode ? mode-1 : i];
        const char* label = face ? face->typeface : file.c_str() + (windows ? sizeof(font_files::prefix)-1 : 0);
        const float button = 2.4f*em, buttonY = ImGui::GetCursorPosY();
        const float field = cell - (stacked ? 0.f : labelWidth) - button - ImGui::GetStyle().ItemSpacing.x;
        ImGui::SetNextItemWidth(field);
        ImGui::SetNextWindowSizeConstraints({std::max(field, 19.f*em), 0}, {FLT_MAX, 23.f*em});
        if (skin::BeginCombo("##font", label)) {
            static char filter[128]{};
            // Keep each ID stable while the popup is open, including on a language change.
            static auto popupNames = names;
            ImGui::PushID(i);
            if (ImGui::IsWindowAppearing()) {
                popupNames = names;
                filter[0] = 0;
                ImGui::SetScrollY(0);
                ImGui::SetKeyboardFocusHere();
            }
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (rats::ui::skin::SearchField("##font_filter", "Search fonts...", filter, sizeof(filter)))
                ImGui::SetScrollY(0);
            const auto match = [&](std::string_view name) {
                return !*filter || std::search(name.begin(), name.end(), filter, filter + std::strlen(filter),
                    [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); }) != name.end();
            };
            const char* section = "Original game fonts";
            const auto option = [&](const char* name, bool active) {
                if (section) {
                    skin::SeparatorText(section);
                    section = nullptr;
                }
                return skin::ComboOption(name, active);
            };
            for (int j = 0; j < static_cast<int>(popupNames.size()); ++j) {
                const auto& item = popupNames[j];
                if (!match(item.typeface) && !match(item.asset)) continue;
                ImGui::PushID(j);
                const int choice = i == j ? 0 : j == 4 ? 6 : j+1;
                if (option(item.typeface, mode == choice)) mode = choice;
                if (j == 3)
                    ImGui::SetItemTooltip("Numeric uses fallback fonts for letters. Compare digits such as item counts.");
                ImGui::PopID();
            }
            const auto show = [&](const std::string& name, bool system) {
                if (!match(name)) return;
                const char* key = system ? font_files::prefix : "";
                ImGui::PushID(key);
                const bool active = mode == 5 && file.starts_with(font_files::prefix) == system
                    && std::string_view(file).substr(std::strlen(key)) == name;
                if (option(name.c_str(), active)) {
                    file = key + name;
                    mode = 5;
                    changed = true;
                    rats::config::Set(kConfigSection, keys[i], file.c_str());
                }
                ImGui::PopID();
            };
            section = "Enhancer";
            for (const auto name : font_files::featured)
                if (installed.contains(name)) show(name, true);
            section = "Fonts folder";
            for (const auto& name : files) show(name, false);
            section = "Windows";
            for (const auto& [name, path] : installed) {
                if (std::find(std::begin(font_files::featured), std::end(font_files::featured), name)
                    == std::end(font_files::featured)) show(name, true);
            }
            ImGui::PopID();
            ImGui::EndCombo();
        } else if (face) {
            ImGui::SetItemTooltip("%s (%s)", face->typeface, face->asset);
        } else if (ImGui::CalcTextSize(label).x + ImGui::GetFrameHeight()*1.5f > field) {
            ImGui::SetItemTooltip("%s", label);
        }
        ImGui::SameLine();
        if (annotated) ImGui::SetCursorPosY(buttonY);
        auto& style = styles[i];
        if (skin::Button("Aa", {button, 0})) ImGui::OpenPopup("style");
        ImGui::SetItemTooltip("Edit %s style", labels[i]);
        bool save = reset;
        if (ImGui::BeginPopup("style")) {
            skin::SeparatorText(labels[i]);
            save |= skin::Checkbox("Match original size", &style.matchSize);
            ImGui::SetItemTooltip("Match lettering height and position before applying Size.\nUID, ping and version numbers keep their native sizing and follow Size.");
            ImGui::PushItemWidth(11.f*em);
            skin::SliderInt("Size", &style.size, 50, 150, "%d%%", ImGuiSliderFlags_AlwaysClamp);
            save |= ImGui::IsItemDeactivatedAfterEdit();
            if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
                style.size = 100;
                save = true;
            }
            ImGui::SetItemTooltip("Scale from each label's starting size after matching. Right-click to restore 100%%.");
            skin::SliderInt("Letter spacing", &style.spacing, -100, 200, "%+d", ImGuiSliderFlags_AlwaysClamp);
            save |= ImGui::IsItemDeactivatedAfterEdit();
            ImGui::SetItemTooltip("Offset from each label's original letter spacing, in thousandths of an em.");
            skin::SliderInt("Line spacing", &style.lineSpacing, 50, 200, "%d%%", ImGuiSliderFlags_AlwaysClamp);
            save |= ImGui::IsItemDeactivatedAfterEdit();
            ImGui::SetItemTooltip("Distance between lines within one text block. 100%% keeps the original spacing.");
            skin::SliderInt("Thickness", &style.thickness, -100, 100, "%d%%", ImGuiSliderFlags_AlwaysClamp);
            save |= ImGui::IsItemDeactivatedAfterEdit();
            if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
                style.thickness = 0;
                save = true;
            }
            ImGui::SetItemTooltip("Negative values thin glyphs and reduce outlines when font data is available.\nPositive values add a stroke. Right-click to reset.");
            if (style.thickness < 0 && !ImGui::IsItemActive()) {
                const auto lighter = font::lighter.load();
                if ((overrides.pending && overrides.jobs[i]) || (lighter & (1u << (5+i)))) ImGui::TextDisabled("Preparing lighter font...");
                else if (count >= 0 && (lighter & (1u << (10+i)))) ImGui::TextDisabled("Font conversion failed. Try Refresh.");
                else if (count >= 0 && !(lighter & (1u << i)))
                    ImGui::TextDisabled(mode == 5 ? "No lighter face available" : "Game font data unavailable. Try a matching file in Fonts.");
            }
            ImGui::PopItemWidth();
            if (skin::Button("Reset style")) {
                style = {};
                save = true;
            }
            ImGui::EndPopup();
        }
        if (reset) style = {};
        if (save) {
            StyleSettings(labels[i], &style, false);
            changed = true;
        }
        next |= mode << (4*i);
        ImGui::PopID();
    }
    ImGui::EndDisabled();
    ImGui::PopID();
    if (selection != next || changed) {
        Publish(next);
        rats::config::Set(kConfigSection, "UI.Font.Roles", next);
    }
}
}

void LoadUISettings() {
    bool navigation = false;
    rats::config::Get(kConfigSection, dpad::key, navigation);
    dpad::enabled = navigation;
    rats::config::Get(kConfigSection, "UI.Font.Enabled", game_fonts::overrides.enabled);
    for (size_t i = 0; i < std::size(game_fonts::keys); ++i) {
        char file[1024]{};
        size_t size = sizeof(file);
        rats::config::Get(kConfigSection, game_fonts::keys[i], file, &size);
        file[sizeof(file)-1] = 0;
        game_fonts::selected[i] = file;
        game_fonts::StyleSettings(game_fonts::labels[i], &game_fonts::styles[i], true);
    }
    int choice = 0;
    // Each role has a four-bit choice. The old two-role layout used 3 for files.
    if (!rats::config::Get(kConfigSection, "UI.Font.Roles", choice)) {
        int legacy = 0;
        if (rats::config::Get(kConfigSection, "UI.Font.Selection", legacy) && legacy >= 0 && legacy <= 15) {
            const auto migrate = [](int mode) { return mode == 3 ? 5 : mode; };
            choice = migrate(legacy & 3) | (migrate(legacy >> 2) << 4);
        }
    }
    game_fonts::Scan(choice >= 0 && choice <= 0xfffff ? choice : 0, false);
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
    using theme_ui::Panel;
    const bool hud = theme_ui::Showing(Panel::Hud);
    const bool game = theme_ui::Showing(Panel::Menus);
    const bool visibility = hud && matches("UI Visibility Enable UI controls Hide UI Hotkey Reset UI settings");
    const bool widgets = hud && matches("Individual widgets HUD UID Ping separator Minimap Map image Map icons Tracked markers Weather Player marker Battle radar enemy markers Monster radar wave Collection radar wave Quest Log Menu Buttons Tutorials Combat HUD Damage counter floating numbers hit numbers Team List Chat Prompts Story Welcome Screen Walk Run Function Wheel Quest button Group defaults Inherited Overridden Override group settings Game default Transparency Hidden Auto-hide Hover Focus Controller Notifications");
    const bool composite = game && matches("HDR UI composition NPC speech bubbles icons investigation eye markers wall text world labels");
    const bool navigation = game && matches("Game menus D-pad menu navigation controller gamepad left stick");
    const bool menus = game && matches("Pause frame generation in menus framegen DLSS FG FSR XeFG XeSS");
    const bool fonts = theme_ui::Showing(Panel::Fonts) && (matches("Game fonts (Beta) typography match original size letter spacing line spacing thickness bold Default Serif Art Numeric Martian general UI text HUD prompts menu buttons labels quest descriptions emphasized text headings titles notifications alerts NPC names dialogue inventory counts decorative text lettering highlights numeric displays numbers clock clue totals prices typeface custom font file ttf otf folder Windows Georgia Segoe UI")
        || matches("Enable game fonts") || std::any_of(ui_capture::FontNames::english.begin(),ui_capture::FontNames::english.end(),
                       [&](const auto& face) { return matches(face.typeface) || matches(face.asset); }));
    const bool artwork = theme_ui::Showing(Panel::Appearance) &&
        (matches("Overlay appearance Use Silver Palace Theme ReShade skin Reset artwork Reset all artwork Reset Enhancer Reset ReShade Global defaults Enhancer Home UI Camera Dialogue Sound CVars ReShade tab banner inherited custom Header artwork Background artwork Moonlit Sky Loading screens City at night Tower Rooftops Alley Game menu wallpaper Asset browser textures") ||
         std::any_of(std::begin(silverpalace::artwork::headers), std::end(silverpalace::artwork::headers),
                     [&](const auto& item) { return matches(item.name); }));
    if (artwork) appearance::Draw();
    const std::lock_guard lock(probe::callback_mutex);
    if (fonts) game_fonts::Draw();
    if (visibility || widgets) {
        theme_ui::ChapterHeading(Panel::Hud,theme_ui::illustrations::Hud,"UI visibility","Hide the entire HUD or adjust individual elements.");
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
    if (navigation || menus) {
        theme_ui::ChapterHeading(Panel::Menus,theme_ui::illustrations::Menus,"Game menus","Adjust navigation and frame generation in menus.");
    }
    if (navigation) {
        bool enabled = dpad::enabled;
        if (rats::ui::skin::SettingCheckbox("D-pad menu navigation (Beta)", &enabled)) {
            dpad::menu.Reset();
            dpad::enabled = enabled;
            rats::config::Set(kConfigSection, dpad::key, enabled);
        }
        ImGui::SetItemTooltip("Use the D-pad as the left stick in menus. Menu shortcuts keep their directions. In City Property, hold LT and press Left for Milestone.");
        const int status = dpad::status;
        const auto sample = dpad::menu.sample.load();
        if (status == -2) rats::ui::StatusText("Retrying D-pad restoration");
        else if (enabled && status == -3) rats::ui::StatusText("Open the game's Graphics settings to connect navigation");
        else if (enabled && status == -1) rats::ui::StatusText("Menu navigation unavailable");
        else if (enabled && status == 2) rats::ui::StatusText("D-pad directions added to the focused menu");
        else if (enabled && status == 0) rats::ui::StatusText("Waiting for a game menu");
        else if (enabled && menu_input::failed) rats::ui::StatusText("XInput menu support unavailable");
        else if (enabled && status == 3 && GetTickCount64() < (sample >> dpad::MenuInput::deadline_shift)) {
            std::string text = (sample & dpad::MenuInput::directions) ? "Menu shortcuts use" : "";
            if (sample & XINPUT_GAMEPAD_DPAD_UP) text += " Up";
            if (sample & XINPUT_GAMEPAD_DPAD_DOWN) text += " Down";
            if (sample & XINPUT_GAMEPAD_DPAD_LEFT) text += " Left";
            if (sample & XINPUT_GAMEPAD_DPAD_RIGHT) text += " Right";
            if (sample & dpad::MenuInput::city_property) {
                if (!text.empty()) text += ". ";
                text += "Milestone uses LT + Left";
            }
            rats::ui::StatusText(text.empty() ? "D-pad to left-stick emulation ready" : text.c_str());
        }
        else if (enabled) rats::ui::StatusText("Waiting for the game to read an XInput controller");
    }
    if (menus) {
        bool pause = framegen::enabled;
        if (rats::ui::skin::SettingCheckbox("Pause frame generation in menus", &pause)) {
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
        theme_ui::ChapterHeading(Panel::Menus,theme_ui::illustrations::WorldLabels,"HDR UI composition","Include world labels in the HDR interface.");
        bool enabled = hdr::add_widgets;
        if (rats::ui::skin::SettingCheckbox("Add NPC speech bubbles, icons and wall text", &enabled)) {
            hdr::Enable(enabled);
            rats::config::Set(kConfigSection, "HDR.WorldLabelLayer", enabled);
        }
        if (enabled) rats::ui::StatusText(hdr::stage.load());
    }
    return visibility || widgets || navigation || menus || composite || artwork || fonts;
}
