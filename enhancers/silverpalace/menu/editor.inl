// SPDX-License-Identifier: MIT
constexpr char kConfigSection[] = "silverpalace-enhancer";
constexpr auto& kPresetLibrarySection = kConfigSection;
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
void SetControlHotkey(int index, uint32_t chord) {
    if (index == kWholeUiHotkey) { whole_ui_hotkey = chord; SaveUISettings(); return; }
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
hotkeys::Bindings GameHotkeys(bool controller = false) {
    hotkeys::Bindings bindings;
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
void DrawPresetDescription(size_t) {} // No game-specific preset collection.
#include <rats/cvars/share.inl>
#include "presets.inl"
#include <rats/cvars/editor.inl>

std::atomic<reshade::api::effect_runtime*> shortcut_runtime{};
hotkeys::Shortcuts shortcut_bindings;
std::atomic<bool> controller_bound{false};
std::bitset<widget_controls::group_config.size() + widget_controls::config.size()> dirty_widgets;
bool dirty_whole_ui = false, dirty_cvars = false;

void ConfigureShortcuts() {
    shortcut_bindings = {};
    controller_bound.store(ui_enabled && !GameHotkeys(true).empty());
    if (ui_enabled) for (const auto& binding : GameHotkeys()) shortcut_bindings.Add(binding.chord, true);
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
    widget_controls::input_sample_time.store(GetTickCount64());

    // XInput queries for disconnected pads can block. Do not hold the game
    // callback lock or query any controllers for keyboard-only setups.
    using GetControllerState = decltype(&XInputGetState);
    static const auto controller_state = []() -> GetControllerState {
        const auto module = LoadLibraryExW(L"XInput1_4.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        return module ? std::bit_cast<GetControllerState>(GetProcAddress(module, "XInputGetState")) : nullptr;
    }();
    static std::array<uint16_t, 4> controller_before{};
    static std::array<bool, 4> controller_seen{};
    std::array<uint16_t, 4> controller_down{}, controller_pressed{};
    if (!controller_bound.load()) controller_seen.fill(false);
    else for (DWORD i = 0; i < 4; ++i) {
        XINPUT_STATE state{};
        if (!controller_state || controller_state(i, &state) != ERROR_SUCCESS) { controller_seen[i] = false; controller_before[i] = 0; continue; }
        controller_down[i] = state.Gamepad.wButtons;
        if (controller_seen[i] && widget_controls::input_allowed.load()) controller_pressed[i] = controller_down[i] & ~controller_before[i];
        controller_before[i] = controller_down[i]; controller_seen[i] = true;
    }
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
    const bool pad_pressed = std::any_of(controller_pressed.begin(), controller_pressed.end(), [](auto mask) { return mask != 0; });
    if (pressed.none() && !pad_pressed) return;

    const std::lock_guard lock(probe::callback_mutex);
    if (runtime != shortcut_runtime.load() || overlay_open.load()) return;
    if (ui_enabled && pressed[whole_ui_hotkey]) {
        whole_ui_hidden = !whole_ui_hidden;
        ui_failed = false;
        ui_next_bind = 0;
        dirty_whole_ui = true;
    }
    if (ui_enabled) ToggleWidgets([&](const auto& control) {
        if (pressed[control.hotkey]) return true;
        if (pad_pressed && control.controller) {
            for (size_t pad = 0; pad < controller_down.size(); ++pad)
                if ((controller_down[pad] & control.controller) == control.controller && (controller_pressed[pad] & control.controller)) return true;
        }
        return false;
    });
    if (pressed.any()) dirty_cvars |= ApplyGraphicsHotkeys(pressed);
}

bool DrawCVars(reshade::api::effect_runtime*, const char* search) {
    ImGui::SeparatorText("CVars");
    rats::ui::StatusText(runtime_status.load());
    bool can_retry = false;
    {
        const std::lock_guard lock(probe::callback_mutex);
        can_retry = hook_attempted && (!hook_installed || (dispatch.thread && !lookup_ready));
    }
    if (can_retry && ImGui::Button("Retry interface")) {
        const std::lock_guard lock(probe::callback_mutex);
        if (hook_installed) next_lookup = 0;
        else { hook_attempted = false; validation_attempts = 0; next_validation = 0; }
    }
    bool enabled = editor_enabled.load();
    if (ImGui::Checkbox("Enable live CVar editing", &enabled)) {
        const std::lock_guard lock(probe::callback_mutex);
        editor_enabled.store(enabled);
        rats::config::Set(kConfigSection, "CVar.EditorEnabled", enabled);
        for (auto& entry : console_graphics_settings) { entry.refresh = true; entry.failed = false; }
    }
    ImGui::SetItemTooltip("Off restores owned values and their SetBy priority. Saved controls are retained.");
    ImGui::SetNextWindowContentSize(ImVec2(std::max(620.f, ImGui::GetContentRegionAvail().x), 0));
    if (ImGui::BeginChild("##cvar_editor", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar)) DrawCVarEditor(search);
    ImGui::EndChild();
    return true;
}
