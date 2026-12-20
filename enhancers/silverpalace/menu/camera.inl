// SPDX-License-Identifier: MIT

bool DrawCamera(reshade::api::effect_runtime*, const char* search) {
    constexpr std::string_view keywords = "Camera Third person zoom range distance shoulder prevent sprint zoom unlock vertical camera angle pitch limits look up down view tilt framing use game camera in combat exploration First person first-person view FOV field of view height character head and neck shadows on body hair accessories Disable character dithering fade transparency player NPC Disable character outlines outline shader strength thickness Photo mode screenshots RenoDX SDR HDR PNG EXR";
    if (*search && std::search(keywords.begin(), keywords.end(), search, search + std::strlen(search),
        [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); }) == keywords.end()) return false;
    const std::lock_guard lock(probe::callback_mutex);
    namespace view = camera_controls::view;
    rats::ui::skin::SeparatorText("Camera view");
    DrawFeature(FirstPerson, "On foot, look up to 85 degrees to either side. Keep looking to turn your character. Riding uses the game's movement and look range.");
    const bool first = view::enabled;
    if (first) {
        ImGui::PushID("FirstPerson");
        if (rats::ui::skin::SettingCheckbox("Use game camera in combat", &view::settings.native_combat)) {
            rats::config::Set(kConfigSection, camera::FirstPerson::combat_key, view::settings.native_combat);
            view::next_check = 0;
        }
        ImGui::SetItemTooltip("Switch to the game's camera during combat and resume first person afterward.");
        if (rats::ui::skin::SettingCheckbox("Head and neck shadows on body", &view::settings.head_shadows))
            rats::config::Set(kConfigSection, camera::FirstPerson::shadows_key, view::settings.head_shadows);
        ImGui::SetItemTooltip("Let the head, neck, hair and accessories cast shadows on your body and clothing. The full character always casts a ground shadow.");
        ImGui::PopID();
        ImGui::TextUnformatted("Horizontal FOV");
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (rats::ui::skin::SliderInt("##first_person_fov", &view::settings.fov, 60, 120, "%d°", ImGuiSliderFlags_AlwaysClamp)) {
            rats::config::Set(kConfigSection, camera::FirstPerson::fov_key, view::settings.fov);
            view::next_check = GetTickCount64() + 150;
        }
        if (ImGui::IsItemDeactivatedAfterEdit()) view::next_check = 0;
        if (rats::ui::skin::Button("Reset horizontal FOV")) {
            view::settings.fov = camera::FirstPerson::Settings{}.fov;
            rats::config::Set(kConfigSection, camera::FirstPerson::fov_key, view::settings.fov);
            view::next_check = 0;
        }
    }
    rats::ui::StatusText(dispatch.thread ? view::status.c_str() : runtime_status.load());
    if (first) {
        if (const auto* issue = view::BodyIssue(view::body_status.load())) rats::ui::StatusText(issue);
    }
    namespace third = camera_controls::third;
    DrawFeature(UnlockPitch, "Look almost straight up or down (±89.9°). With default framing, lowering the camera past its normal limit eases it toward center.");
    if (third::settings.unlock_pitch && !third::enabled && !first) rats::ui::StatusText(third::status);
    rats::ui::skin::SeparatorText("Third-person camera");
    DrawFeature(ThirdPerson, "Customize the gameplay camera. First person takes precedence while enabled.");
    if (third::enabled) {
        auto& cfg = third::settings;
        ImGui::PushID("ThirdPerson");
        constexpr camera::ThirdPerson::Settings defaults{};
        bool released = false;
        const auto slider = [&](const char* id, int* value, int lower, int upper, const char* format, auto reset) {
            ImGui::PushID(id);
            const float reserve = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.x;
            ImGui::SetNextItemWidth((std::max)(1.f, ImGui::GetContentRegionAvail().x - reserve));
            bool edited = rats::ui::skin::SliderInt("##value", value, lower, upper, format, ImGuiSliderFlags_AlwaysClamp);
            released |= ImGui::IsItemDeactivatedAfterEdit();
            ImGui::SameLine();
            if (DrawResetCircle("Reset")) { reset(); edited = released = true; }
            ImGui::PopID();
            return edited;
        };
        bool changed = rats::ui::skin::SettingCheckbox("Use game camera in combat", &cfg.native_combat);
        ImGui::SetItemTooltip("Apply third-person overrides only during exploration. Combat keeps the game’s camera settings.");
        changed |= rats::ui::skin::SettingCheckbox("Override field of view", &cfg.fov_enabled);
        if (cfg.fov_enabled)
            changed |= slider("fov", &cfg.fov, 45, 120, "FOV %d°", [&] { cfg.fov = defaults.fov; });
        changed |= rats::ui::skin::SettingCheckbox("Prevent sprint zoom", &cfg.prevent_sprint);
        changed |= rats::ui::skin::SettingCheckbox("Override zoom range", &cfg.distance);
        ImGui::SetItemTooltip("Near and Far define the scroll range for all framing controls. Equal distances lock the camera to Near.");
        changed |= rats::ui::skin::SettingCheckbox("Override framing", &cfg.framing);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Replaces the camera socket offset.");
        changed |= rats::ui::skin::SettingCheckbox("Override view tilt", &cfg.tilt);
        ImGui::SetItemTooltip("Look up (+) or down (-) without moving the camera. Zero keeps the original view.");
        for (const auto& axis : camera::ThirdPerson::axes) {
            const bool distance = axis.field == &camera::ThirdPerson::Settings::length;
            const bool pitch = axis.field == &camera::ThirdPerson::Settings::pitch;
            if (distance ? !cfg.distance : pitch ? !cfg.tilt : !cfg.framing) continue;
            auto& range = cfg.*axis.field;
            ImGui::TextUnformatted(axis.label);
            ImGui::PushID(axis.label);
            changed |= slider("near", &range.close, axis.minimum, distance ? range.distant : axis.maximum, "Near  %d",
                              [&] { range.Reset(true, defaults.*axis.field, distance); });
            changed |= slider("far", &range.distant, distance ? range.close : axis.minimum, axis.maximum, "Far  %d",
                              [&] { range.Reset(false, defaults.*axis.field, distance); });
            ImGui::PopID();
        }
        if (rats::ui::skin::Button("Reset third-person settings")) { cfg = cfg.Gameplay(false); changed = true; }
        if (changed) {
            third::Config(kConfigSection, true);
            third::next_check = GetTickCount64() + 80;
        }
        if (released) third::next_check = 0;
        ImGui::PopID();
        rats::ui::StatusText(first ? "Paused during first person" : !cfg.Enabled() ? "Game defaults" : third::status);
    }
    rats::ui::skin::SeparatorText("Camera fade");
    DrawFeature(CharacterDithering, "Suppress camera dithering for the player and other characters. Camera collision stays enabled.");
    rats::ui::StatusText(dispatch.thread ? camera_controls::status.c_str() : runtime_status.load());
    rats::ui::skin::SeparatorText("Character outlines");
    bool disabled = outlines::disabled.load();
    if (rats::ui::skin::SettingCheckbox("Disable character outlines", &disabled)) {
        outlines::result = -2;
        outlines::disabled = disabled;
        rats::config::Set(kConfigSection, outlines::disable_key, disabled);
    }
    ImGui::BeginDisabled(disabled);
    ImGui::TextUnformatted("Outline strength");
    int strength = outlines::percent.load();
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (rats::ui::skin::SliderInt("##outline_strength", &strength, 0, 200, "%d%%", ImGuiSliderFlags_AlwaysClamp)) {
        outlines::result = -2;
        outlines::percent = strength;
        rats::config::Set(kConfigSection, outlines::strength_key, strength);
    }
    ImGui::SetItemTooltip("Scale the outline on supported character materials. 100%% restores the original and 0%% disables outlines.");
    ImGui::EndDisabled();
    if (outlines::Requested() != 100) {
        const int result = outlines::result.load();
        if (result <= 0) rats::ui::StatusText(result == -1 ? "Open the game's Graphics settings to connect."
            : result == -2 ? "Waiting for characters" : result == -3 ? "Character materials unavailable"
            : outlines::Requested() ? "No adjustable outline parameters found" : "No character outlines found");
    }
    if (photo_mode::available.load()) {
        rats::ui::skin::SeparatorText("Photo mode");
        bool save = photo_mode::enabled.load();
        if (rats::ui::skin::SettingCheckbox("Enable HDR photo fix", &save)) {
            photo_mode::enabled.store(save);
            rats::config::Set(kConfigSection, photo_mode::enabled_key, save);
        }
        ImGui::SetItemTooltip("Press Save in the photo preview to keep the selected formats in Pictures. Select at least one format.");
        if (save) {
            int formats = photo_mode::formats.load();
            const auto option = [&](const char* label, int bit, const char* tip) {
                bool checked = (formats & bit) != 0;
                ImGui::BeginDisabled(formats == bit);
                if (rats::ui::skin::SettingCheckbox(label, &checked)) {
                    formats ^= bit;
                    photo_mode::formats.store(formats);
                    rats::config::Set(kConfigSection, photo_mode::formats_key, formats);
                }
                ImGui::EndDisabled();
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                    ImGui::SetTooltip("%s", formats == bit ? "Select another format before disabling the last one." : tip);
            };
            option("Save SDR PNG", photos::SDR, "Save a color-corrected PNG using RenoDX brightness settings.");
            option("Save HDR PNG", photos::HDR, "Save a 16-bit HDR PNG.");
            option("Keep original EXR", photos::EXR, "When off, remove the temporary EXR after the selected PNGs save successfully.");
            const auto settings = photo_mode::Settings();
            ImGui::TextDisabled("RenoDX preset %d   Game white %.0f nits   Peak %.0f nits%s",
                settings.profile, settings.nits.white, settings.nits.peak, settings.fallback ? " (fallback)" : "");
            if (const auto* message = photo_mode::status.load()) rats::ui::StatusText(message);
        }
    }
    return true;
}
