// SPDX-License-Identifier: MIT
void SaveUISettings() {
    reshade::set_config_value(nullptr, kConfigSection, "UI.Enabled", ui_enabled);
    reshade::set_config_value(nullptr, kConfigSection, "UI.HideAll", whole_ui_hidden);
    reshade::set_config_value(nullptr, kConfigSection, "UI.HideAllHotkey", whole_ui_hotkey);
}
void LoadUISettings() {
    reshade::get_config_value(nullptr, kConfigSection, "UI.Enabled", ui_enabled);
    reshade::get_config_value(nullptr, kConfigSection, "UI.HideAll", whole_ui_hidden);
    reshade::get_config_value(nullptr, kConfigSection, "UI.HideAllHotkey", whole_ui_hotkey);
    if (!hotkeys::Valid(whole_ui_hotkey)) whole_ui_hotkey = 0;
}
bool DrawUI(reshade::api::effect_runtime*, const char* search) {
    const auto matches = [&](const char* keywords) {
        return std::search(keywords, keywords + std::strlen(keywords), search, search + std::strlen(search),
            [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); }) != keywords + std::strlen(keywords);
    };
    const bool visibility = matches("UI Visibility Enable UI controls Hide UI Hotkey Reset UI settings");
    const bool inspection = matches("Widget inspection Capture active UI widgets read-only UI manager hierarchy");
    const std::lock_guard lock(probe::callback_mutex);
    if (visibility) {
        ImGui::SeparatorText("UI Visibility");
        rats::ui::VisibilityMenu controls;
        controls.enabled = ui_enabled; controls.hidden = whole_ui_hidden;
        controls.status = ui_restoring ? "Restoring UI..." : ui_enabled && whole_ui_hidden
            ? (ui_target && ui_override.active ? "Hidden" : ui_hide_status.c_str()) : nullptr;
        controls.set_enabled = [](bool enabled) { ui_enabled = enabled; SaveUISettings(); };
        controls.set_hidden = [](bool hidden) { whole_ui_hidden = hidden; ui_failed = false; ui_next_bind = 0; SaveUISettings(); };
        controls.draw_hotkey = [] { DrawHotkeyBinding(kWholeUiHotkey, whole_ui_hotkey); };
        controls.reset = [] {
            whole_ui_hidden = false; whole_ui_hotkey = 0; hotkey_capture.Cancel(); SaveUISettings();
        };
        rats::ui::DrawVisibilityMenu(controls);
        if (ui_failed && ImGui::Button("Retry UI binding")) { ui_failed = false; ui_next_bind = 0; ui_binding_capture.reset(); }
    }
    if (inspection && (*search || ImGui::CollapsingHeader("Widget inspection"))) {
        ImGui::BeginDisabled(widget_capture_requested || widget_capture || (ui_enabled && whole_ui_hidden)
            || std::strcmp(runtime_status.load(), "Ready on GameThread") != 0);
        if (ImGui::Button("Capture active UI widgets (read-only)")) {
            widget_capture_requested = true; widget_capture_status = "Queued on GameThread";
        }
        ImGui::EndDisabled();
        ImGui::TextWrapped("Captures the live manager's widget hierarchy to ReShade.log. Hidden subtrees and widget text are omitted. Turn off Hide UI before capturing.");
        rats::ui::StatusText(widget_capture_status.c_str());
    }
    return visibility || inspection;
}
