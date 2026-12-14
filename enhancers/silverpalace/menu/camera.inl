// SPDX-License-Identifier: MIT
bool DrawCamera(reshade::api::effect_runtime*, const char* search) {
    constexpr std::string_view keywords = "Camera Disable character dithering fade transparency player NPC";
    if (*search && std::search(keywords.begin(), keywords.end(), search, search + std::strlen(search),
        [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); }) == keywords.end()) return false;
    const std::lock_guard lock(probe::callback_mutex);
    ImGui::SeparatorText("Camera fade");
    ImGui::BeginDisabled(!dispatch.thread);
    if (ImGui::Checkbox("Disable character dithering", &camera_controls::requested)) {
        camera_controls::next_check = 0;
        camera_controls::status = "Queued on GameThread";
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Suppress camera dithering for the player and other characters. Camera collision stays enabled.");
    rats::ui::StatusText(dispatch.thread ? camera_controls::status.c_str() : runtime_status.load());
    return true;
}
