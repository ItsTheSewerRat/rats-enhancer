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
void SetControlHotkey(int index, uint32_t chord) {
    if (index < kGraphicsHotkeyBase || static_cast<size_t>(index - kGraphicsHotkeyBase) >= graphics_controls.size()) return;
    graphics_controls[index - kGraphicsHotkeyBase].hotkey = chord;
    SaveCVars();
}
hotkeys::Bindings GameHotkeys() { return {}; }
#include <rats/cvars/hotkey_widgets.inl>
void DrawPresetDescription(size_t) {} // No game-specific preset collection.
#include <rats/cvars/share.inl>
#include "presets.inl"
#include <rats/cvars/editor.inl>

void PollHotkeys(reshade::api::effect_runtime* runtime) {
    const auto window = runtime->get_hwnd();
    if (!window || window != GetForegroundWindow()) return;
    if (overlay_open.load()) {
        PollHotkeyCapture(runtime);
        return;
    }
    if (hotkey_capture.Active()) hotkey_capture.Cancel();
    const std::unique_lock lock(probe::callback_mutex, std::try_to_lock);
    if (!lock.owns_lock()) return;
    static std::array<bool, 256> before{};
    static bool initialized = false;
    std::array<bool, 256> down{}, needed{};
    needed[VK_CONTROL] = needed[VK_SHIFT] = needed[VK_MENU] = true;
    for (const auto& control : graphics_controls) needed[control.hotkey & 255] = true;
    for (unsigned key = 8; key < 255; ++key) if (needed[key]) down[key] = runtime->is_key_down(key);
    if (initialized) ToggleGraphicsHotkeys(hotkeys::Pressed(down, before));
    before = down;
    initialized = true;
}

bool DrawCVars(reshade::api::effect_runtime*, const char* search) {
    ImGui::TextWrapped("%s", runtime_status.load());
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
