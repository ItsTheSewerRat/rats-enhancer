// SPDX-License-Identifier: MIT
constexpr const char* kProfileSections[]{"silverpalace-enhancer-off", kConfigSection};
constexpr int enhancer_profile = 1;
constexpr char kCVarSharePrefix[] = "SilverPalace-CVars";
constexpr char kCVarShareName[] = "Silver Palace";
struct GraphicsControl { std::string key; double value = 0; bool enabled = false; uint32_t hotkey = 0; };
std::vector<GraphicsControl> graphics_controls;
constexpr size_t kConsoleGraphicsControlBase = 0;
constexpr int kGraphicsHotkeyBase = 10000;
constexpr int kWholeUiHotkey = 1;
constexpr int kWidgetHotkeyBase = 100;
std::atomic<bool> overlay_open{false};

#include <rats/cvars/config.inl>
void ApplyGraphicsControl(size_t index, bool save_cvars = true) {
    auto& entry = console_graphics_settings[index];
    const auto& control = graphics_controls[index];
    entry.enabled = control.enabled;
    if (entry.combined) entry.group_value = control.value; else entry.value = control.value;
    entry.value_valid = true; entry.refresh = true; entry.failed = false;
    ApplyLinkedCVars(index);
    cvar_pending = true;
    if (save_cvars) SaveCVars();
}
void ResetGraphicsControl(size_t index) {
    const auto& entry = console_graphics_settings[index];
    if (!entry.original_valid) return;
    if (entry.text) entry.text->value = entry.text->baseline;
    else graphics_controls[index].value = entry.baseline;
    ApplyGraphicsControl(index, false);
    ApplyLinkedCVars(index, true);
    SaveCVars();
}
void SaveUISettings();
void WidgetConfig(bool load, bool changed_only = false);
enum Feature { FirstPerson, CharacterDithering, AudioMix, ThirdPerson, UnlockPitch, DynamicCamera };
constexpr int kFeatureHotkeyBase = kWholeUiHotkey + 1;
struct FeatureToggle {
    const char* label;
    const char* key;
    bool* enabled;
    void (*apply)();
    bool needs_thread = true;
    uint32_t chord = 0;
    std::string shortcut_key = std::string(key) + ".Hotkey";

    bool Available() const { return !needs_thread || dispatch.thread; }
    void Toggle() const {
        *enabled = !*enabled;
        rats::config::Set(kConfigSection, key, *enabled);
        apply();
    }
};
FeatureToggle features[]{
    {"First person", camera::FirstPerson::key, &camera_controls::view::enabled, [] {
        camera_controls::view::next_check = 0;
        camera_controls::view::status = "Queued on GameThread";
    }},
    {"Disable character dithering", camera_controls::key, &camera_controls::enabled, [] {
        camera_controls::next_check = 0;
        camera_controls::status = camera_controls::enabled || camera_controls::fade.active ? "Queued on GameThread" : "Off";
    }},
    {"Enable audio mix", sound::AudioPreset::key, &sound_controls::mix.enabled, sound_controls::ApplyPreset, false},
    {"Third person", camera::ThirdPerson::key, &camera_controls::third::enabled, [] {
        camera_controls::third::next_check = 0;
    }},
    {"Unlock vertical camera angle", camera::ThirdPerson::unlock_key, &camera_controls::third::settings.unlock_pitch, [] {
        camera_controls::third::next_check = 0;
    }},
    {"Dynamic camera", camera::ThirdPerson::dynamic_key, &camera_controls::third::dynamic, [] {
        camera_controls::third::next_check = camera_controls::view::next_check = 0;
    }},
};
static_assert(kFeatureHotkeyBase + std::size(features) <= kWidgetHotkeyBase);

void SetControlHotkey(int index, uint32_t chord) {
    if (index == kWholeUiHotkey) { whole_ui_hotkey = chord; SaveUISettings(); return; }
    if (index >= kFeatureHotkeyBase && index < kFeatureHotkeyBase + static_cast<int>(std::size(features))) {
        auto& feature = features[index - kFeatureHotkeyBase];
        feature.chord = chord;
        rats::config::Set(kConfigSection, feature.shortcut_key.c_str(), chord);
        return;
    }
    if (index >= kWidgetHotkeyBase && index < kWidgetHotkeyBase + static_cast<int>(widget_controls::group_config.size() + widget_controls::config.size())) {
        const auto item = static_cast<size_t>(index - kWidgetHotkeyBase);
        (item < widget_controls::group_config.size() ? widget_controls::group_config[item]
            : widget_controls::config[item - widget_controls::group_config.size()]).hotkey = chord;
        WidgetConfig(false); return;
    }
    if (index < kGraphicsHotkeyBase || static_cast<size_t>(index - kGraphicsHotkeyBase) >= graphics_controls.size()) return;
    graphics_controls[index - kGraphicsHotkeyBase].hotkey = chord;
    SaveCVars();
}
hotkeys::Bindings GameHotkeys(bool controller = false, bool include_ui = true) {
    hotkeys::Bindings bindings;
    if (!controller) for (int i = 0; i < static_cast<int>(std::size(features)); ++i)
        if (features[i].chord) bindings.push_back({kFeatureHotkeyBase + i, features[i].chord, features[i].label});
    if (!include_ui) return bindings;
    if (!controller && whole_ui_hotkey) bindings.push_back({kWholeUiHotkey, whole_ui_hotkey, "Hide UI"});
    const auto groups = widget_controls::group_config.size();
    for (size_t i = 0; i < groups + widget_controls::config.size(); ++i) {
        const auto& control = i < groups ? widget_controls::group_config[i] : widget_controls::config[i - groups];
        const auto shortcut = controller ? control.controller : control.hotkey;
        if (!shortcut) continue;
        const auto label = i < groups ? std::string(ui_widgets::groups[i]) + " (group)" : ui_widgets::definitions[i - groups].label;
        bindings.push_back({kWidgetHotkeyBase + static_cast<int>(i), shortcut, label});
    }
    return bindings;
}
#include <rats/cvars/hotkey_widgets.inl>
void DrawFeature(Feature id, const char* tooltip) {
    const auto& feature = features[id];
    const float width = ImGui::GetContentRegionAvail().x;
    const float bind_width = ImGui::GetFontSize() * 7.f;
    const float row_width = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x
        + ImGui::CalcTextSize(feature.label).x + ImGui::GetStyle().ItemSpacing.x + bind_width;
    ImGui::PushID(feature.key);
    bool enabled = *feature.enabled;
    ImGui::BeginDisabled(!feature.Available());
    if (rats::ui::skin::SettingCheckbox(feature.label, &enabled,
            width >= row_width ? bind_width + ImGui::GetStyle().ItemSpacing.x : 0.f)) feature.Toggle();
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("%s", tooltip);
    if (width >= row_width) ImGui::SameLine(ImGui::GetCursorPosX() + width - bind_width);
    DrawHotkeyBinding(kFeatureHotkeyBase + id, feature.chord);
    ImGui::PopID();
}

void DrawPresetDescription(size_t) {}
#include <rats/cvars/share.inl>
#include "presets.inl"
#include "cvar_delete.inl"
#include <rats/cvars/editor.inl>
#include "browser.inl"

std::atomic<reshade::api::effect_runtime*> shortcut_runtime{};
hotkeys::Shortcuts shortcut_bindings;
std::atomic<bool> controller_bound{false};
std::bitset<widget_controls::group_config.size() + widget_controls::config.size()> dirty_widgets;
bool dirty_whole_ui = false, dirty_cvars = false;

void ConfigureShortcuts() {
    shortcut_bindings = {};
    controller_bound.store(ui_enabled && !GameHotkeys(true).empty());
    for (const auto& binding : GameHotkeys(false, ui_enabled)) shortcut_bindings.Add(binding.chord, true);
    for (const auto& control : graphics_controls) shortcut_bindings.Add(control.hotkey);
}

// Never write ReShade settings on the game thread. Only persist rows the
// shortcut actually changed, even when several share one press.
void FlushShortcutSettings() {
    if (dirty_whole_ui) {
        rats::config::Set(kConfigSection, "UI.HideAll", whole_ui_hidden);
        dirty_whole_ui = false;
    }
    if (dirty_widgets.any()) WidgetConfig(false, true);
    if (dirty_cvars) { SaveCVars(); dirty_cvars = false; }
}

template<class Matches>
void ToggleWidgets(Matches matches) {
    std::array<bool, ui_widgets::groups.size()> toggled_groups{};
    for (size_t i = 0; i < dirty_widgets.size(); ++i) {
        const bool group = i < widget_controls::group_config.size();
        const auto index = group ? i : i - widget_controls::group_config.size();
        auto& control = group ? widget_controls::group_config[index] : widget_controls::config[index];
        if (!matches(control)) continue;
        // A child inheriting its group's toggle has already changed once.
        if (!group && !control.independent && toggled_groups[ui_widgets::definitions[index].group]) continue;
        if (!group && !control.independent) { control.rule = widget_controls::Effective(index); control.independent = true; }
        if (control.rule.mode == 1) control.rule.mode = control.previous_mode;
        else { control.previous_mode = control.rule.mode; control.rule.mode = 1; }
        if (group) {
            toggled_groups[index] = true;
            for (size_t child = 0; child < widget_controls::config.size(); ++child)
                if (ui_widgets::definitions[child].group == static_cast<int>(index)) widget_controls::Changed(child);
        } else widget_controls::Changed(index);
        dirty_widgets.set(i);
    }
}

void PollHotkeys(reshade::api::effect_runtime* runtime) {
    if (runtime != shortcut_runtime.load()) return;
    const bool foreground = GetForegroundWindow() == runtime->get_hwnd();
    const bool overlay = overlay_open.load();
    widget_controls::input_allowed.store(foreground && !overlay);
    const auto now = GetTickCount64();
    widget_controls::input_sample_time.store(now);

    // Poll outside the game callback lock. Keyboard-only setups never load XInput.
    static ControllerInput pads;
    if (controller_bound.load()) {
        using GetControllerState = decltype(&XInputGetState);
        static const auto controller_state = []() -> GetControllerState {
            const auto module = LoadLibraryExW(L"XInput1_4.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
            return module ? std::bit_cast<GetControllerState>(GetProcAddress(module, "XInputGetState")) : nullptr;
        }();
        if (controller_state) pads.Sample(now, foreground && !overlay, controller_state);
    } else pads = {};
    if (!foreground) {
        hotkey_capture.Cancel();
        return;
    }
    if (overlay) {
        PollHotkeyCapture(runtime, hotkey_capture.id < kGraphicsHotkeyBase);
        return;
    }

    // ReShade tracks the press edge. Check it before any game-state lock so
    // an active widget scan cannot discard a press with a failed try_lock.
    hotkeys::Presses pressed;
    if (!ImGui::GetIO().WantCaptureKeyboard && !ImGui::GetIO().WantCaptureMouse)
        pressed = shortcut_bindings.Pressed(runtime);
    const bool pad_pressed = std::any_of(pads.pressed.begin(), pads.pressed.end(), [](auto mask) { return mask != 0; });
    if (pressed.none() && !pad_pressed) return;

    const std::lock_guard lock(probe::callback_mutex);
    if (runtime != shortcut_runtime.load() || overlay_open.load()) return;
    for (const auto& feature : features)
        if (pressed[feature.chord] && feature.Available())
            feature.Toggle();
    if (ui_enabled && pressed[whole_ui_hotkey]) {
        whole_ui_hidden = !whole_ui_hidden;
        ui_failed = false;
        ui_next_bind = 0;
        dirty_whole_ui = true;
    }
    if (ui_enabled) ToggleWidgets([&](const auto& control) {
        return pressed[control.hotkey] || (pad_pressed && control.controller && pads.Matches(control.controller));
    });
    if (pressed.any()) dirty_cvars |= ApplyGraphicsHotkeys(pressed);
}

bool DrawCVars(reshade::api::effect_runtime*, const char* search) {
    using theme_ui::Panel;
    const auto panel = rats::ui::skin::current ? theme_ui::visible : Panel::All;
    const auto view = panel == Panel::Saved ? CVarView::Saved : panel == Panel::Commands ? CVarView::Commands :
                      panel == Panel::Presets ? CVarView::Presets : CVarView::All;
    if (panel == Panel::Commands) {
        theme_ui::FeatureBand(theme_ui::illustrations::Commands,"Read or set CVars",runtime_status.load());
    } else if (panel == Panel::Presets) {
        theme_ui::FeatureBand(theme_ui::illustrations::Presets,"Graphics presets",runtime_status.load());
    } else if (panel == Panel::Saved) {
        theme_ui::FeatureBand(theme_ui::illustrations::Saved,"Saved controls",runtime_status.load());
    } else if (panel == Panel::Browse) {
        theme_ui::FeatureBand(theme_ui::illustrations::Browser,"Browse CVars",runtime_status.load());
    } else {
        rats::ui::skin::SeparatorText("CVars");
        rats::ui::StatusText(runtime_status.load());
    }
    bool can_retry = false, empty = false;
    {
        const std::lock_guard lock(probe::callback_mutex);
        empty = console_graphics_settings.empty();
        can_retry = hook_attempted && (!hook_installed || (dispatch.thread && !lookup_ready));
    }
    if (can_retry && rats::ui::skin::Button("Retry interface")) {
        const std::lock_guard lock(probe::callback_mutex);
        if (hook_installed) { next_lookup = 0; cvar_pending = true; }
        else { hook_attempted = false; validation_attempts = 0; next_validation = 0; }
    }
    static bool browsing = false;
    constexpr auto label = "Enable live CVar editing";
    const auto& style = ImGui::GetStyle();
    const auto width = ImGui::GetContentRegionAvail().x;
    const auto button_width = std::max(ImGui::CalcTextSize("Browse CVars").x, ImGui::CalcTextSize("Saved controls").x)
        + 2 * style.FramePadding.x + ImGui::GetFontSize();
    const auto reserve = button_width + style.ItemSpacing.x;
    const bool show_browser_button = panel == Panel::All && !*search;
    const bool inline_button = show_browser_button && width >= ImGui::CalcTextSize(label).x + 4 * ImGui::GetFontSize() + reserve;
    const float button_x = ImGui::GetCursorPosX() + width - button_width;
    bool enabled = editor_enabled.load();
    if (rats::ui::skin::SettingCheckbox(label, &enabled, inline_button ? reserve : 0.f)) {
        const std::lock_guard lock(probe::callback_mutex);
        editor_enabled.store(enabled);
        cvar_pending = true;
        rats::config::Set(kConfigSection, "CVar.EditorEnabled", enabled);
        for (auto& entry : console_graphics_settings) { entry.refresh = true; entry.failed = false; }
    }
    ImGui::SetItemTooltip("Off restores owned values and their SetBy priority. Saved controls are retained.");
    if (inline_button) ImGui::SameLine(button_x);
    if (show_browser_button && rats::ui::skin::Button(browsing ? "Saved controls" : "Browse CVars", {inline_button ? button_width : -1.f, 0}))
        browsing = !browsing;
    if (panel == Panel::Browse || (show_browser_button && browsing)) {
        DrawCVarBrowser();
        return true;
    }
    if (panel == Panel::Commands)
        rats::ui::StatusText("Enter a name to read its value or name=value to change it. Separate entries with commas or new lines.");
    if (panel == Panel::Saved && empty)
        rats::ui::StatusText("Add controls from Browse, enter a CVar in Read / Set or choose a graphics preset.");
    if (ImGui::BeginChild("##cvar_editor")) {
        if (DrawCVarEditor(search,view,cvar_presets::DrawDelete,cvar_presets::CategoryHeader,
                           cvar_presets::OrderPresetCategories)) cvar_pending = true;
    }
    ImGui::EndChild();
    return true;
}
