// SPDX-License-Identifier: MIT

bool DrawCamera(reshade::api::effect_runtime*, const char* search) {
    constexpr std::string_view keywords = "Camera First person first-person view FOV field of view height character head Disable character dithering fade transparency player NPC";
    if (*search && std::search(keywords.begin(), keywords.end(), search, search + std::strlen(search),
        [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); }) == keywords.end()) return false;
    const std::lock_guard lock(probe::callback_mutex);
    namespace view = camera_controls::view;
    ImGui::SeparatorText("Camera view");
    ImGui::BeginDisabled(!dispatch.thread);
    if (ImGui::Checkbox("First person", &view::enabled)) {
        rats::config::Set(kConfigSection, camera::FirstPerson::key, view::enabled);
        view::next_check = 0;
        view::status = "Queued on GameThread";
    }
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("Use first person during exploration and combat. Horizontal FOV stays fixed across characters.");
    if (view::enabled) {
        ImGui::TextUnformatted("Horizontal FOV");
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::SliderInt("##first_person_fov", &view::settings.fov, 60, 120, "%d°", ImGuiSliderFlags_AlwaysClamp)) {
            rats::config::Set(kConfigSection, camera::FirstPerson::fov_key, view::settings.fov);
            view::next_check = GetTickCount64() + 150;
        }
        if (ImGui::IsItemDeactivatedAfterEdit()) view::next_check = 0;
        if (ImGui::Button("Reset horizontal FOV")) {
            view::settings.fov = camera::FirstPerson::Settings{}.fov;
            rats::config::Set(kConfigSection, camera::FirstPerson::fov_key, view::settings.fov);
            view::next_check = 0;
        }
    }
    rats::ui::StatusText(dispatch.thread ? view::status.c_str() : runtime_status.load());
    ImGui::SeparatorText("Camera fade");
    ImGui::BeginDisabled(!dispatch.thread);
    if (ImGui::Checkbox("Disable character dithering", &camera_controls::enabled)) {
        rats::config::Set(kConfigSection, camera_controls::key, camera_controls::enabled);
        camera_controls::next_check = 0;
        camera_controls::status = camera_controls::enabled || camera_controls::fade.active ? "Queued on GameThread" : "Off";
    }
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("Suppress camera dithering for the player and other characters. Camera collision stays enabled.");
    rats::ui::StatusText(dispatch.thread ? camera_controls::status.c_str() : runtime_status.load());
    return true;
}
