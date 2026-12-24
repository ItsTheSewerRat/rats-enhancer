// SPDX-License-Identifier: MIT

void DrawThirdPersonProfile(int edit) {
    namespace skin = rats::ui::skin;
    namespace third = camera_controls::third;
    auto& cfg = edit ? third::routes[edit].custom : third::settings;
    constexpr camera::ThirdPerson::Settings defaults{};
    ImGui::PushID("ThirdPerson");
    ImGui::PushID(edit);
    bool changed = false, released = false;
    const auto slider = [&](const char* id, int* value, int lower, int upper, const char* format, auto reset) {
        ImGui::PushID(id);
        const float reserve = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.x;
        ImGui::SetNextItemWidth((std::max)(1.f, ImGui::GetContentRegionAvail().x - reserve));
        bool edited = skin::SliderInt("##value", value, lower, upper, format, ImGuiSliderFlags_AlwaysClamp);
        released |= ImGui::IsItemDeactivatedAfterEdit();
        ImGui::SameLine();
        if (DrawResetCircle("Reset")) { reset(); edited = released = true; }
        ImGui::PopID();
        return edited;
    };
    if (!edit) {
        changed = skin::SettingCheckbox("Use game camera in combat", &cfg.native_combat);
        ImGui::SetItemTooltip("Applies to the default view. An explicit combat profile takes priority.");
    }
    changed |= skin::SettingCheckbox("Override field of view", &cfg.fov_enabled);
    if (cfg.fov_enabled)
        changed |= slider("fov", &cfg.fov, 45, 120, "FOV %d°", [&] { cfg.fov = defaults.fov; });
    changed |= skin::SettingCheckbox("Prevent sprint zoom", &cfg.prevent_sprint);
    const auto rangeControls = [&](const camera::ThirdPerson::Axis& axis) {
        const bool distance = axis.field == &camera::ThirdPerson::Settings::length;
        auto& range = cfg.*axis.field;
        ImGui::PushID(axis.label);
        skin::RowLabel(axis.label, skin::Label(axis.label, false, ImGui::GetFontSize()), true);
        const int columns = ImGui::GetContentRegionAvail().x > ImGui::GetFontSize() * 26.f ? 2 : 1;
        if (ImGui::BeginTable("range", columns, ImGuiTableFlags_SizingStretchSame)) {
            ImGui::TableNextColumn();
            changed |= slider("near", &range.close, axis.minimum, distance ? range.distant : axis.maximum, "Near  %d",
                              [&] { range.Reset(true, defaults.*axis.field, distance); });
            ImGui::TableNextColumn();
            changed |= slider("far", &range.distant, distance ? range.close : axis.minimum, axis.maximum, "Far  %d",
                              [&] { range.Reset(false, defaults.*axis.field, distance); });
            ImGui::EndTable();
        }
        ImGui::PopID();
    };
    const auto& [zoom, height, shoulder, tilt] = camera::ThirdPerson::axes;
    changed |= skin::SettingCheckbox("Override zoom range", &cfg.distance);
    ImGui::SetItemTooltip("Near and Far define the scroll range. Equal distances lock the camera to Near.");
    if (cfg.distance) rangeControls(zoom);
    changed |= skin::SettingCheckbox("Override framing", &cfg.framing);
    if (cfg.framing) {
        rangeControls(height);
        rangeControls(shoulder);
    }
    changed |= skin::SettingCheckbox("Override view tilt", &cfg.tilt);
    ImGui::SetItemTooltip("Look up (+) or down (-) without moving the camera.");
    if (cfg.tilt) rangeControls(tilt);
    if (edit) {
        if (skin::Button("Copy from...")) ImGui::OpenPopup("copy_profile");
        if (ImGui::BeginPopup("copy_profile")) {
            for (int i = 0; i < IM_ARRAYSIZE(third::activities); ++i) {
                if (i == edit || (i && third::routes[i].mode != third::Route::Custom)) continue;
                if (skin::ComboOption(third::activities[i], false)) {
                    cfg = i ? third::routes[i].custom : third::settings;
                    changed = true;
                }
            }
            ImGui::EndPopup();
        }
        if (ImGui::GetContentRegionAvail().x > ImGui::GetFontSize()*19.f) ImGui::SameLine();
    }
    if (skin::Button(edit ? "Reset profile" : "Reset third-person settings")) {
        cfg = cfg.Gameplay(false);
        changed = true;
    }
    if (changed) {
        third::Config(kConfigSection, true, edit);
        third::next_check = GetTickCount64() + 80;
    }
    if (released) third::next_check = 0;
    ImGui::PopID();
    ImGui::PopID();
}

bool DrawCamera(reshade::api::effect_runtime*, const char* search) {
    using theme_ui::Panel;
    const auto matches = [search](Panel panel, std::string_view words) {
        return theme_ui::Showing(panel) && (!*search || std::search(words.begin(), words.end(), search, search+std::strlen(search),
            [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); }) != words.end());
    };
    const bool views = matches(Panel::View, "Camera view Third person third-person zoom range distance shoulder prevent sprint zoom unlock vertical camera angle pitch limits look up down view tilt framing use game camera in combat exploration First person first-person view FOV field of view height character self-shadows self shadows body clothing full character head and neck shadows on body hair accessories");
    const bool dynamic = matches(Panel::Dynamic, "Dynamic camera mode walking jogging running combat activity third person third-person zoom range distance shoulder prevent sprint zoom framing tilt first person FOV field of view");
    const bool effects = matches(Panel::Effects, "Effects & photo Cutscenes ultrawide side black bars Camera fade Disable character dithering transparency player NPC Disable character outlines outline shader strength thickness Photo mode screenshots RenoDX SDR HDR PNG EXR");
    if (!views && !dynamic && !effects) return false;
    const std::lock_guard lock(probe::callback_mutex);
    namespace view = camera_controls::view;
    namespace third = camera_controls::third;
    namespace skin = rats::ui::skin;
    const bool first = view::enabled;
    if (views) {
        theme_ui::ChapterHeading(Panel::View,theme_ui::illustrations::View,"Camera view","Set up first-person and third-person views.");
        DrawFeature(FirstPerson, "On foot, look up to 85 degrees to either side. Keep looking to turn your character. Riding uses the game's movement and look range.");
        const bool uses_first = third::dynamic && std::any_of(third::routes.begin(), third::routes.end(),
            [](const auto& route) { return route.mode == third::Route::First; });
        if (first || uses_first) {
            ImGui::PushID("FirstPerson");
            if (!first) rats::ui::StatusText("First-person profile for dynamic camera");
            if (first && rats::ui::skin::SettingCheckbox("Use game camera in combat", &view::settings.native_combat)) {
                rats::config::Set(kConfigSection, camera::FirstPerson::combat_key, view::settings.native_combat);
                view::next_check = 0;
            }
            if (first) ImGui::SetItemTooltip("Switch to the game's camera during combat and resume first person afterward.");
            static constexpr const char* shadow_modes[] = {"Off", "Body and clothing", "Full character"};
            rats::ui::skin::SettingLabel("Self-shadows");
            if (rats::ui::skin::SliderInt("##self_shadows", &view::settings.self_shadows, 0, 2,
                    shadow_modes[view::settings.self_shadows], ImGuiSliderFlags_NoInput | ImGuiSliderFlags_AlwaysClamp))
                rats::config::Set(kConfigSection, camera::FirstPerson::shadows_key, view::settings.self_shadows);
            ImGui::SetItemTooltip("Body and clothing excludes shadows from the head, neck, hair and headgear. Full character includes them. All three modes keep the complete ground shadow.");
            ImGui::PopID();
            rats::ui::skin::SettingLabel("Horizontal FOV");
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
        if (first || view::routed) {
            if (const auto* issue = view::BodyIssue(view::body_status.load())) rats::ui::StatusText(issue);
        }
        DrawFeature(UnlockPitch, "Look almost straight up or down (±89.9°). With default framing, lowering the camera past its normal limit eases it toward center.");
        if (third::settings.unlock_pitch && !third::enabled && !third::dynamic && !first) rats::ui::StatusText(third::status);
        skin::SeparatorText("Third-person camera");
        DrawFeature(ThirdPerson, "Set the default third-person view. Dynamic profiles can override this view independently.");
        if (third::enabled) {
            DrawThirdPersonProfile(0);
            if (first && !third::dynamic) rats::ui::StatusText("Paused during first person");
            else if (!first && third::routes[third::selected].mode == third::Route::Default) rats::ui::StatusText(third::status);
        }
    }
    if (dynamic) {
        theme_ui::ChapterHeading(Panel::Dynamic,theme_ui::illustrations::Dynamic,"Dynamic camera","Switch views as you move or enter combat.");
        DrawFeature(DynamicCamera, "Switch views by activity. Combat takes priority. Manual first person overrides dynamic switching.");
        if (third::dynamic) {
            static int edit = 1;
            ImGui::PushID("DynamicCamera");
            if (first) rats::ui::StatusText("Paused during manual first person");
            else if (!third::activity.Fresh(GetTickCount64(), true))
                rats::ui::StatusText("Waiting for movement data. Open the game's Graphics settings to connect.");
            else if (third::activity.mode < 0) rats::ui::StatusText("Movement state unavailable. Using the default view.");
            else {
                const int mode = third::routes[third::selected].mode;
                const auto* active = mode == third::Route::Default
                    ? (third::enabled ? "Default third person" : "Game camera") : third::modes[mode];
                if (skin::current)
                    theme_ui::Facts({{"Current activity",third::activities[third::selected]},{"Active camera",active}});
                else ImGui::TextDisabled("Active  %s  /  %s",third::activities[third::selected],active);
            }

            // The selected editor stays put when the character changes gait.
            const auto choices = [](const char* id, const char* const* labels, int start, int* selected, float min_width) {
                const float available = ImGui::GetContentRegionAvail().x;
                const float gap = ImGui::GetStyle().ItemSpacing.x;
                const float cell = ImGui::GetFontSize() * min_width;
                const int columns = available >= cell*4 + gap*3 ? 4 : available >= cell*2 + gap ? 2 : 1;
                const float width = (available - (columns - 1)*gap) / columns;
                const int previous = *selected;
                ImGui::PushID(id);
                for (int i = 0; i < 4; ++i) {
                    if (i % columns) ImGui::SameLine();
                    const bool active = previous == i + start;
                    if (skin::current && start == 1) {
                        if (theme_ui::Activity(labels[i+1],third::modes[third::routes[i+1].mode],width,active))
                            *selected = i+1;
                        continue;
                    }
                    if (skin::Button(labels[i + start], {width, ImGui::GetFrameHeight()*1.15f},
                                     active ? skin::SelectedTab : skin::Tab)) *selected = i + start;
                    if (active && ImGui::IsItemVisible()) {
                        const auto end = ImGui::GetItemRectMax();
                        ImGui::GetWindowDrawList()->AddLine({ImGui::GetItemRectMin().x, end.y}, end,
                            ImGui::GetColorU32(skin::current ? skin::current->accent : ImGui::GetStyleColorVec4(ImGuiCol_CheckMark)), 2.f);
                    }
                }
                ImGui::PopID();
                return previous != *selected;
            };
            choices("activity", third::activities, 1, &edit, skin::current ? 8.5f : 7.f);
            auto& route = third::routes[edit];
            if (skin::current) skin::SettingLabel("Camera mode");
            if (skin::current ? skin::Combo("##mode",&route.mode,third::modes,int(std::size(third::modes)))
                              : choices("mode", third::modes, 0, &route.mode, 9.f)) {
                third::Config(kConfigSection, true, edit);
                third::next_check = view::next_check = 0;
            }
            if (route.mode == third::Route::Custom) {
                if (skin::current) skin::SeparatorText(third::activities[edit]);
                else ImGui::TextDisabled("%s third-person settings", third::activities[edit]);
                DrawThirdPersonProfile(edit);
                if (!first && edit == third::selected) rats::ui::StatusText(third::status);
            } else if (route.mode == third::Route::First) {
                rats::ui::StatusText("Uses your first-person settings in Camera view.");
            } else if (route.mode == third::Route::Native) {
                rats::ui::StatusText("Uses the game's own camera for this activity.");
            } else {
                rats::ui::StatusText("Uses the regular camera. Select Third person to customize this activity.");
            }
            ImGui::PopID();
        }
    }
    if (effects) {
        if (skin::current) theme_ui::ChapterHeading(Panel::Effects,theme_ui::illustrations::Effects,
            "Camera effects","Adjust cutscene framing and character visibility.");
        else skin::SeparatorText("Cutscenes");
        bool bars = third::remove_bars.load();
        if (skin::SettingCheckbox(skin::current ? "Remove side black bars in cutscenes" : "Remove side black bars", &bars)) {
            third::remove_bars = bars;
            rats::config::Set(kConfigSection, third::bars_key, bars);
        }
        ImGui::SetItemTooltip("Allow wider framing on constrained in-engine cutscene cameras. Pre-rendered movies are unchanged.");
        if (bars) rats::ui::StatusText(!third::activity.Fresh(GetTickCount64(), false) ? "Open the game's Graphics settings to connect the camera"
            : third::bars_status < 0 ? "Camera control unavailable" : third::bars_status > 0 ? "Side constraint removed" : "Waiting for a constrained cutscene camera");
        if (!skin::current) skin::SeparatorText("Camera fade");
        DrawFeature(CharacterDithering, "Suppress camera dithering for the player and other characters. Camera collision stays enabled.");
        const auto& fade = camera_controls::status;
        if (skin::current && dispatch.thread && fade.starts_with("Camera override active")) {
            theme_ui::Status(fade.find("waiting for") == std::string::npos
                ? "Dithering disabled" : "Dithering override active. Waiting for some characters.");
            ImGui::SetItemTooltip("%s",fade.c_str());
        } else if (!skin::current || !dispatch.thread || fade != "Off") {
            rats::ui::StatusText(dispatch.thread ? fade.c_str() : runtime_status.load());
        }
        if (!skin::current) skin::SeparatorText("Character outlines");
        bool disabled = outlines::disabled.load();
        if (rats::ui::skin::SettingCheckbox("Disable character outlines", &disabled)) {
            outlines::result = -2;
            outlines::disabled = disabled;
            rats::config::Set(kConfigSection, outlines::disable_key, disabled);
        }
        ImGui::BeginDisabled(disabled);
        int strength = outlines::percent.load();
        rats::ui::skin::SettingLabel("Outline strength");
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
            if (skin::current) ImGui::Spacing();
            theme_ui::ChapterHeading(Panel::Effects,theme_ui::illustrations::Photo,"Photo mode","Save to Pictures in one or more formats.");
            bool save = photo_mode::enabled.load();
            if (rats::ui::skin::SettingCheckbox("Enable HDR photo fix", &save)) {
                photo_mode::enabled.store(save);
                rats::config::Set(kConfigSection, photo_mode::enabled_key, save);
            }
            ImGui::SetItemTooltip("Press Save in the photo preview to keep the selected formats in Pictures. Select at least one format.");
            if (save) {
                const int formats = photo_mode::formats.load();
                if (const int next = theme_ui::PhotoFormats(formats); next != formats) {
                    photo_mode::formats.store(next);
                    rats::config::Set(kConfigSection,photo_mode::formats_key,next);
                }
                theme_ui::PhotoExposure(photo_mode::Settings());
                if (const auto* message = photo_mode::status.load()) rats::ui::StatusText(message);
            }
        }
    }
    return true;
}
