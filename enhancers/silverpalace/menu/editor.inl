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
void SetControlHotkey(int index, uint32_t chord) {
    if (index == kWholeUiHotkey) { whole_ui_hotkey = chord; SaveUISettings(); return; }
    if (index < kGraphicsHotkeyBase || static_cast<size_t>(index - kGraphicsHotkeyBase) >= graphics_controls.size()) return;
    graphics_controls[index - kGraphicsHotkeyBase].hotkey = chord;
    SaveCVars();
}
hotkeys::Bindings GameHotkeys() {
    hotkeys::Bindings bindings;
    if (whole_ui_hotkey) bindings.push_back({kWholeUiHotkey, whole_ui_hotkey, "Hide UI"});
    return bindings;
}
#include <rats/cvars/hotkey_widgets.inl>
void DrawPresetDescription(size_t) {} // No game-specific preset collection.
#include <rats/cvars/share.inl>
#include "presets.inl"
#include <rats/cvars/editor.inl>

std::atomic<reshade::api::effect_runtime*> shortcut_runtime{};
hotkeys::Shortcuts shortcut_bindings;
bool dirty_whole_ui = false, dirty_cvars = false;

void ConfigureShortcuts() {
    shortcut_bindings = {};
    if (ui_enabled) for (const auto& binding : GameHotkeys()) shortcut_bindings.Add(binding.chord);
    for (const auto& control : graphics_controls) shortcut_bindings.Add(control.hotkey);
}

// Never write ReShade settings on the game thread. Only persist rows the
// shortcut actually changed, even when several share one press.
void FlushShortcutSettings() {
    if (dirty_whole_ui) {
        reshade::set_config_value(nullptr, kConfigSection, "UI.HideAll", whole_ui_hidden);
        dirty_whole_ui = false;
    }
    if (dirty_cvars) { SaveCVars(); dirty_cvars = false; }
}

void PollHotkeys(reshade::api::effect_runtime* runtime) {
    if (runtime != shortcut_runtime.load()) return;
    const bool foreground = GetForegroundWindow() == runtime->get_hwnd();
    const bool overlay = overlay_open.load();
    if (!foreground) {
        hotkey_capture.Cancel();
        return;
    }
    if (overlay) {
        PollHotkeyCapture(runtime);
        return;
    }

    // ReShade tracks the press edge. Check it before any game-state lock so
    // an active widget scan cannot discard a press with a failed try_lock.
    hotkeys::Presses pressed;
    if (!ImGui::GetIO().WantCaptureKeyboard && !ImGui::GetIO().WantCaptureMouse)
        pressed = shortcut_bindings.Pressed(runtime);
    if (pressed.none()) return;

    const std::lock_guard lock(probe::callback_mutex);
    if (runtime != shortcut_runtime.load() || overlay_open.load()) return;
    if (ui_enabled && pressed[whole_ui_hotkey]) {
        whole_ui_hidden = !whole_ui_hidden;
        ui_failed = false;
        ui_next_bind = 0;
        dirty_whole_ui = true;
    }
    if (pressed.any()) dirty_cvars |= ApplyGraphicsHotkeys(pressed);
}

bool DrawCVars(reshade::api::effect_runtime*, const char* search) {
    rats::ui::StatusText(runtime_status.load());
    bool can_retry = false;
    {
        const std::lock_guard lock(probe::callback_mutex);
        can_retry = hook_attempted && !hook_installed && file_verified;
    }
    if (can_retry && ImGui::Button("Retry interface")) {
        const std::lock_guard lock(probe::callback_mutex);
        hook_attempted = false; validation_attempts = 0; next_validation = 0;
    }
    bool enabled = editor_enabled.load();
    if (ImGui::Checkbox("Enable live CVar editing", &enabled)) {
        const std::lock_guard lock(probe::callback_mutex);
        editor_enabled.store(enabled);
        reshade::set_config_value(nullptr, kConfigSection, "CVar.EditorEnabled", enabled);
        for (auto& entry : console_graphics_settings) { entry.refresh = true; entry.failed = false; }
    }
    ImGui::SetItemTooltip("Off restores owned values and their SetBy priority. Saved controls are retained.");
    ImGui::SetNextWindowContentSize(ImVec2(std::max(620.f, ImGui::GetContentRegionAvail().x), 0));
    if (ImGui::BeginChild("##cvar_editor", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar)) DrawCVarEditor(search);
    ImGui::EndChild();
    return true;
}
