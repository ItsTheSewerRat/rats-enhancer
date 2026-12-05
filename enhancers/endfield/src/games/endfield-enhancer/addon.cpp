/*
 * SPDX-License-Identifier: MIT
 */

#include <atomic>
#include <cwchar>

#include <Windows.h>

#include <shellapi.h>

#pragma comment(lib, "shell32.lib")

#include "../../utils/settings.hpp"
#include "../../utils/swapchain.hpp"
#include "./camera/camera.hpp"
#include "./camera/puzzle_phase_transition.hpp"
#include "./compatibility/compatibility.hpp"
#include "./core/enhancer.hpp"
#include "./core/hook_recovery.hpp"
#include "./core/runtime_status.hpp"
#include "./graphics/ssr/ssr_resolve.hpp"
#include "./input/shortcuts.hpp"
#include "./ui/camera_bookmarks.hpp"
#include "./ui/menu.hpp"
#include "./ui/ui_visibility.hpp"
#include "./world/lod.hpp"
#include "./world/npc_distance.hpp"
#include "./world/npc_loading.hpp"
#include "./world/npc_offcamera.hpp"
#include "./world/uncensor.hpp"
#include "./world/world_distance.hpp"

namespace {

constexpr uint32_t kLimiterResumeDelayFrames = 120;
constexpr uint32_t kSettingTint = 0x5C8FEA;
std::atomic_uint32_t limiter_resume_delay = kLimiterResumeDelayFrames;
bool frame_generation_available = false;
bool ssr_override_available = false;
reshade::api::device* overlay_device = nullptr;
std::once_flag feature_initialization;
std::atomic_bool features_initialized = false;

void OnOverlayFrame(reshade::api::effect_runtime* runtime) {
  endfield::localization::native_language.store(endfield::localization::LanguageIndex(), std::memory_order_relaxed);
  if (features_initialized.load()) endfield::shortcuts::OnFrame(runtime);
  if (features_initialized.load()) {
    const endfield::performance_capture::Measure timing(endfield::performance_capture::Job::TrackerCompose);
    endfield::tracker::DrawHud();
  }
}

// Called from create_device, after addon loading and outside the loader lock.
// These registrations must precede device/pipeline creation for SSR bytecode capture.
void InitializeFeatures() {
  std::call_once(feature_initialization, [] {
    if (endfield::enhancer::ssr_resolution == 1.f) endfield::ssr_resolve::Use(DLL_PROCESS_ATTACH);
    features_initialized.store(true);
  });
}

endfield::compatibility::RendererScope ObserveRenderer(reshade::api::device_api api, bool presenting = false) {
  return endfield::compatibility::RendererScope(api == reshade::api::device_api::vulkan ? 2 : api == reshade::api::device_api::d3d11 ? 1
                                                                                                                                     : 0,
                                                presenting);
}

bool HasSsrBaseAddon(reshade::api::device_api api) {
  if (api != reshade::api::device_api::vulkan && api != reshade::api::device_api::d3d11) return false;
  auto environment = endfield::compatibility::Observe();
  environment.vulkan = api == reshade::api::device_api::vulkan;
  environment.dx11 = api == reshade::api::device_api::d3d11;
  return endfield::compatibility::Missing(endfield::compatibility::Feature::ImprovedSsr, environment) == nullptr;
}

bool OnCreateDevice(reshade::api::device_api api, uint32_t&) {
  const auto renderer_scope = ObserveRenderer(api);
  InitializeFeatures();
  if (!features_initialized.load()) return false;
  return false;
}

void OnInitSwapchain(reshade::api::swapchain* swapchain, bool) {
  if (!features_initialized.load()) return;
  if (endfield::hook_recovery::requested.exchange(false)) endfield::hook_recovery::Retry();
  const auto renderer_scope = ObserveRenderer(swapchain->get_device()->get_api());
  endfield::lod::OnRendererReset();
  endfield::enhancer::TryInstallStreamlineHook(swapchain->get_device());
  limiter_resume_delay.store(
      kLimiterResumeDelayFrames, std::memory_order_relaxed);
}

void OnDestroySwapchain(reshade::api::swapchain*, bool) {
  if (!features_initialized.load()) return;
  if (endfield::hook_recovery::requested.exchange(false)) endfield::hook_recovery::Retry();
  endfield::lod::OnRendererReset();
  limiter_resume_delay.store(
      kLimiterResumeDelayFrames, std::memory_order_relaxed);
}

void OnInitDevice(reshade::api::device* device) {
  if (!device || !features_initialized.load()) return;
  const auto renderer_scope = ObserveRenderer(device->get_api());

  if ((endfield::enhancer::ssr_resolution == 1.f || endfield::enhancer::ssr_full_depth == 1.f)
      && device->get_api() == reshade::api::device_api::vulkan) {
    endfield::enhancer::TryInstallSsrResolutionHook();
  }
  endfield::enhancer::TryInstallStreamlineHook(device);
}

void ClampFpsLimit(
    renodx::utils::settings::Setting* setting,
    float,
    float current) {
  if (current <= 0.f || current >= 15.f) return;
  setting->Set(15.f)->Write();
}

void UpdateFpsLimitFormat(renodx::utils::settings::Setting* setting) {
  setting->format = setting->GetValue() <= 0.f ? "Off" : "%.0f FPS";
}

renodx::utils::settings::Setting* fps_limit_setting;
renodx::utils::settings::Setting* frame_generation_fps_limit_setting;
renodx::utils::settings::Setting* background_fps_limit_setting;
renodx::utils::settings::Setting* dof_near_setting;
renodx::utils::settings::Setting* dof_far_setting;

bool IsEndfieldProcess() {
  wchar_t process_path[MAX_PATH] = {};
  GetModuleFileNameW(
      nullptr, process_path, static_cast<DWORD>(std::size(process_path)));
  const wchar_t* process_name = std::wcsrchr(process_path, L'\\');
  return _wcsicmp(
             process_name == nullptr ? process_path : process_name + 1,
             L"Endfield.exe")
         == 0;
}

float SnapEntityDistance(float value) {
  return std::isfinite(value) ? std::clamp(std::round(value * 2.f) * 0.5f, 1.f, 10.f) : 2.f;
}

void SnapEntityDistanceSetting(const char* key) {
  auto* setting = renodx::utils::settings::FindSetting(key);
  if (setting) setting->Set(std::clamp(SnapEntityDistance(setting->GetValue()), setting->min, setting->max));
}

renodx::utils::settings::Settings settings = {
    new renodx::utils::settings::Setting{
        .key = "FieldPlayerEnabled",
        .binding = &endfield::field_player::enabled,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Field Player MK-I",
        .section = "Field Player MK-I",
        .tooltip = "Play your unlocked Phonograph music while exploring. Use the native player's controls with the cursor visible.",
        .labels = {"Off", "On"},
        .tint = kSettingTint,
    },
    new renodx::utils::settings::Setting{
        .key = "FieldPlayerHidden",
        .binding = &endfield::field_player::hidden,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Hide Field Player",
        .section = "Field Player MK-I",
        .tooltip = "Hide the player without stopping music. The shortcut toggles this setting.",
        .labels = {"Off", "On"},
    },
    new renodx::utils::settings::Setting{
        .key = "FieldPlayerAutoHideControls",
        .value_type = renodx::utils::settings::SettingValueType::CUSTOM,
        .label = "Field Player Auto-Hide",
        .section = "Field Player MK-I",
        .on_draw = [] {
          endfield::ui_auto_hide::Draw(&endfield::field_player::auto_hide_settings, "endfield-enhancer", false, "FieldPlayer");
          return false; },
        .is_visible = [] { return false; },
    },
    new renodx::utils::settings::Setting{
        .key = "Language",
        .binding = &endfield::localization::language,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Language",
        .max = static_cast<float>(std::size(endfield::localization::catalogs) - 1),
    },
    new renodx::utils::settings::Setting{
        .key = "PerformanceCapture",
        .value_type = renodx::utils::settings::SettingValueType::CUSTOM,
        .label = "Performance capture",
        .section = "Runtime Information",
        .on_draw = [] {
          const bool active = endfield::performance_capture::active.load() != 0 || endfield::performance_capture::requested.load();
          ImGui::BeginDisabled(active);
          if (ImGui::Button(endfield::localization::Label("Capture performance (30 seconds)").c_str()))
            endfield::performance_capture::requested.store(true);
          ImGui::EndDisabled();
          ImGui::TextWrapped("%s", endfield::localization::Translate(active
                                                                         ? "Capturing. Close the overlay and reproduce the stutter."
                                                                         : "Writes enhancer CPU timings to ReShade.log. Does not measure GPU execution time."));
          if (endfield::hook_recovery::Available()) {
            ImGui::Spacing();
            ImGui::TextWrapped("%s", endfield::localization::Translate("A hook allocation failed. You can retry without resetting your settings."));
            if (ImGui::Button(endfield::localization::Label("Retry failed hook allocations").c_str()))
              endfield::hook_recovery::requested.store(true);
          }
          return false;
        },
    },
    new renodx::utils::settings::Setting{
        .key = "FPSUnlock",
        .binding = &endfield::enhancer::fps_unlock,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "FPS Unlock",
        .section = "FPS Limit",
        .tooltip = "Removes the game's FPS cap and disables VSync.",
        .labels = {"Off", "On"},
        .tint = kSettingTint,
    },
    new renodx::utils::settings::Setting{
        .key = "FPSLimitEnabled",
        .binding = &endfield::enhancer::fps_limit_enabled,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .is_visible = [] { return false; },
    },
    fps_limit_setting = new renodx::utils::settings::Setting{
        .key = "FPSLimit",
        .binding = &endfield::enhancer::fps_limit,
        .value_type = renodx::utils::settings::SettingValueType::FLOAT,
        .default_value = 120.f,
        .label = "FPS Limit",
        .section = "FPS Limit",
        .tooltip = "Limits FPS when frame generation is off or paused.",
        .tint = kSettingTint,
        .min = 0.f,
        .max = 480.f,
        .format = "%.0f FPS",
        .on_change_value = [](float previous, float current) {
          ClampFpsLimit(fps_limit_setting, previous, current);
        },
    },
    new renodx::utils::settings::Setting{
        .key = "FrameGenerationFPSLimitEnabled",
        .binding = &endfield::enhancer::frame_generation_fps_limit_enabled,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .is_visible = [] { return false; },
    },
    frame_generation_fps_limit_setting = new renodx::utils::settings::Setting{
        .key = "FrameGenerationFPSLimit",
        .binding = &endfield::enhancer::frame_generation_fps_limit,
        .value_type = renodx::utils::settings::SettingValueType::FLOAT,
        .default_value = 240.f,
        .label = "Frame Generation FPS Limit",
        .section = "FPS Limit",
        .tooltip = "Limits FPS while frame generation is active.",
        .tint = kSettingTint,
        .min = 0.f,
        .max = 480.f,
        .format = "%.0f FPS",
        .is_enabled = [] { return frame_generation_available; },
        .on_change_value = [](float previous, float current) { ClampFpsLimit(
                                                                   frame_generation_fps_limit_setting, previous, current); },
    },
    new renodx::utils::settings::Setting{
        .key = "BackgroundFPSLimitEnabled",
        .binding = &endfield::enhancer::background_fps_limit_enabled,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .is_visible = [] { return false; },
    },
    background_fps_limit_setting = new renodx::utils::settings::Setting{
        .key = "BackgroundFPSLimit",
        .binding = &endfield::enhancer::background_fps_limit,
        .value_type = renodx::utils::settings::SettingValueType::FLOAT,
        .default_value = 60.f,
        .label = "Background FPS Limit",
        .section = "FPS Limit",
        .tooltip = "Limits FPS while the game is in the background.",
        .tint = kSettingTint,
        .min = 0.f,
        .max = 120.f,
        .format = "%.0f FPS",
        .on_change_value = [](float previous, float current) {
          ClampFpsLimit(background_fps_limit_setting, previous, current);
        },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraGameplayView",
        .value_type = renodx::utils::settings::SettingValueType::CUSTOM,
        .label = "Gameplay View",
        .section = "Gameplay View",
        .on_draw = [] {
          constexpr const char* modes[]{"Default", "First Person", "Top Down", "ARPG"};
          const int current = endfield::camera::isometric >= .5f      ? (endfield::camera::isometric_mode >= .5f ? 3 : 2)
                              : endfield::camera::first_person >= .5f ? 1
                                                                      : 0;
          int selected = current;
          if (ImGui::BeginTable("control", 3, ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.58f);
            ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 0.42f);
            ImGui::TableSetupColumn("Reset", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight());
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-1.f);
            if (ImGui::BeginCombo("##value", endfield::localization::Translate(modes[current]))) {
              for (int i = 0; i < 4; ++i) {
                ImGui::BeginDisabled(i != 0 && endfield::camera::unavailable);
                if (ImGui::Selectable(endfield::localization::Label(modes[i]).c_str(), current == i)) selected = i;
                if (current == i) ImGui::SetItemDefaultFocus();
                ImGui::EndDisabled();
              }
              ImGui::EndCombo();
            }
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(endfield::localization::Translate("Gameplay View"));
            ImGui::SetItemTooltip("%s", endfield::localization::Translate("Choose one gameplay camera mode. Each mode keeps its own settings."));
            ImGui::TableNextColumn();
            ImGui::BeginDisabled(current == 0);
            if (ImGui::Button(renodx::utils::icons::View(renodx::utils::icons::UNDO), ImVec2(ImGui::GetFrameHeight(), 0.f))) selected = 0;
            ImGui::SetItemTooltip("%s", endfield::localization::Translate("Restore default"));
            ImGui::EndDisabled();
            ImGui::EndTable();
          }
          if (selected == current) return false;
          using renodx::utils::settings::FindSetting;
          // Disable the previous consumer before enabling its replacement.
          endfield::shortcuts::Set(FindSetting("CameraIsometric"), 0.f);
          endfield::shortcuts::Set(FindSetting("CameraFirstPerson"), 0.f);
          if (selected >= 2) {
            endfield::shortcuts::Set(FindSetting("CameraIsometricMode"), static_cast<float>(selected - 2));
            endfield::shortcuts::Set(FindSetting("CameraIsometric"), 1.f);
          } else if (selected == 1) {
            endfield::camera::detail::freecam::requested.store(false);
            endfield::shortcuts::Set(FindSetting("CameraFirstPerson"), 1.f);
          }
          return true;
        },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraFreePrototype",
        .value_type = renodx::utils::settings::SettingValueType::CUSTOM,
        .label = "Free Camera",
        .section = "Camera Controls",
        .on_draw = [] {
          namespace freecam = endfield::camera::detail::freecam;
          bool enabled = freecam::requested.load();
          ImGui::BeginDisabled(endfield::camera::unavailable);
          if (ImGui::Checkbox(endfield::localization::Label("Free Camera").c_str(), &enabled)) freecam::requested.store(enabled);
          ImGui::EndDisabled();
          if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("%s", endfield::localization::Translate("Move independently of your character. Configure controls in Keybinds > Freecam."));
          return false;
        },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraSavedPositions",
        .value_type = renodx::utils::settings::SettingValueType::CUSTOM,
        .label = "Saved Camera Positions",
        .section = "Saved Camera Positions",
        .on_draw = endfield::camera_saves::Draw,
    },
    new renodx::utils::settings::Setting{
        .key = "CameraFreezeWorld",
        .value_type = renodx::utils::settings::SettingValueType::CUSTOM,
        .label = "Freeze World",
        .section = "Camera Controls",
        .on_draw = [] {
          endfield::world_freeze::EnforceFreecam();
          bool enabled = endfield::world_freeze::requested.load();
          ImGui::BeginDisabled(!endfield::camera::detail::freecam::active.load()
                               || !endfield::camera::detail::freecam::requested.load());
          if (ImGui::Checkbox(endfield::localization::Label("Freeze World").c_str(), &enabled)) {
            endfield::world_freeze::status.store(enabled ? 1 : 4);
            endfield::world_freeze::requested.store(enabled);
          }
          ImGui::EndDisabled();
          if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("%s", endfield::localization::Translate("Pause the world while freecam is active. Exiting freecam releases the pause."));
          switch (endfield::world_freeze::status.load()) {
            case 1: ImGui::TextUnformatted(endfield::localization::Translate("Waiting for the world to pause.")); break;
            case 3: ImGui::TextUnformatted(endfield::localization::Translate("World freeze unavailable. Try again in gameplay.")); break;
            case 4: ImGui::TextUnformatted(endfield::localization::Translate("Waiting for world freeze cleanup.")); break;
            case 5: ImGui::TextUnformatted(endfield::localization::Translate("World freeze cleanup failed. Restart the game to restore it.")); break;
          }
          return false;
        },
    },
    endfield::shortcuts::Create("ShortcutFreeCamera", 0, "Toggle Freecam", "Freecam Keybinds"),
    endfield::shortcuts::Create("ShortcutFreeCameraFreeze", 0, "Toggle Freecam + World Freeze", "Freecam Keybinds"),
    endfield::shortcuts::Create("ShortcutIsometric", 0, "Toggle Isometric", "Isometric Keybinds"),
    endfield::shortcuts::Create("ShortcutIsometricMode", 0, "Switch View Mode", "Isometric Keybinds"),
    endfield::shortcuts::Create("ShortcutIsometricLeft", 'Q' | 1024, "Rotate Left", "Isometric Keybinds"),
    endfield::shortcuts::Create("ShortcutIsometricRight", 'E' | 1024, "Rotate Right", "Isometric Keybinds"),
    endfield::shortcuts::Create("ShortcutIsometricUp", 0, "Increase Viewing Angle", "Isometric Keybinds"),
    endfield::shortcuts::Create("ShortcutIsometricDown", 0, "Decrease Viewing Angle", "Isometric Keybinds"),
    endfield::shortcuts::Create("ShortcutWorldFreeze", 0, "Toggle World Freeze", "Freecam Keybinds"),
    endfield::shortcuts::Create("ShortcutPlayerNext", 0, "Next Song", "Field Player Keybinds"),
    endfield::shortcuts::Create("ShortcutPlayerPrevious", 0, "Previous Song", "Field Player Keybinds"),
    endfield::shortcuts::Create("ShortcutPlayerPause", 0, "Play / Pause", "Field Player Keybinds"),
    endfield::shortcuts::Create("ShortcutFreeExit", VK_ESCAPE, "Exit Freecam", "Freecam Keybinds"),
    endfield::shortcuts::Create("ShortcutFreeForward", 'W', "Move Forward", "Freecam Keybinds"),
    endfield::shortcuts::Create("ShortcutFreeBackward", 'S', "Move Backward", "Freecam Keybinds"),
    endfield::shortcuts::Create("ShortcutFreeLeft", 'A', "Move Left", "Freecam Keybinds"),
    endfield::shortcuts::Create("ShortcutFreeRight", 'D', "Move Right", "Freecam Keybinds"),
    endfield::shortcuts::Create("ShortcutFreeDown", 'Q', "Move Down", "Freecam Keybinds"),
    endfield::shortcuts::Create("ShortcutFreeUp", 'E', "Move Up", "Freecam Keybinds"),
    endfield::shortcuts::Create("ShortcutFreeBoost", VK_SHIFT, "Speed Boost (Hold)", "Freecam Keybinds"),
    endfield::shortcuts::Create("ShortcutFreeSlow", VK_CONTROL, "Slow Down (Hold)", "Freecam Keybinds"),
    endfield::shortcuts::Create("ShortcutFieldPlayerHidden", 0, "Toggle Hide Field Player", "UI Keybinds"),
    endfield::shortcuts::Create("ShortcutTracker", 0, "Toggle Activity Record", "UI Keybinds"),
    endfield::shortcuts::Create("ShortcutHideUI", 0, "Toggle Hide UI", "UI Keybinds"),
    endfield::shortcuts::Create("ShortcutHideUID", 0, "Toggle Hide UID", "UI Keybinds"),
    endfield::shortcuts::Create("ShortcutHideLatencyBar", 0, "Toggle Hide Latency Bar", "UI Keybinds"),
    endfield::shortcuts::Create("ShortcutHidePing", 0, "Toggle Hide Ping", "UI Keybinds"),
    endfield::shortcuts::Create("ShortcutHideQuestLog", 0, "Toggle Hide Quest Log", "UI Keybinds"),
    endfield::shortcuts::Create("ShortcutHideMap", 0, "Toggle Hide Map", "UI Keybinds"),
    endfield::shortcuts::Create("ShortcutHideMapButtons", 0, "Toggle Hide Map Buttons", "UI Keybinds"),
    endfield::shortcuts::Create("ShortcutHideMenuButtons", 0, "Toggle Hide Menu Buttons", "UI Keybinds"),
    endfield::shortcuts::Create("ShortcutHideUtilityWheel", 0, "Toggle Hide Utility Wheel Button", "UI Keybinds"),
    endfield::shortcuts::Create("ShortcutUtilityWheelPage", 0, "Switch Utility Wheel Page", "UI Keybinds"),
    endfield::shortcuts::Create("ShortcutHideLowEnergy", 0, "Toggle Hide Power Reserve Warning", "UI Keybinds"),
    endfield::shortcuts::Create("ShortcutFirstPerson", 0, "Toggle First Person", "First Person Keybinds"),
    new renodx::utils::settings::Setting{
        .key = "CameraFreeSpeed",
        .binding = &endfield::camera::detail::freecam::speed,
        .default_value = 5.f,
        .label = "Free Camera Speed",
        .section = "Camera Controls",
        .min = .1f,
        .max = 50.f,
        .format = "%.1f m/s",
    },
    new renodx::utils::settings::Setting{
        .key = "CameraFreeMovementMode",
        .binding = &endfield::camera::detail::freecam::movement_mode,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Free Camera Movement",
        .section = "Camera Controls",
        .tooltip = "Mixed: camera movement with vertical up/down. World: level movement following camera heading. Camera: all directions follow the camera.",
        .labels = {"Mixed", "World", "Camera"},
    },
    new renodx::utils::settings::Setting{
        .key = "CameraFreeHoldRightMouse",
        .binding = &endfield::camera::detail::freecam::hold_right_mouse,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Hold Right Mouse to Look",
        .section = "Camera Controls",
        .tooltip = "Hold right mouse to look around. Movement keys work independently.",
        .labels = {"Off", "On"},
    },
    new renodx::utils::settings::Setting{
        .key = "CameraZoomLimitEnabled",
        .binding = &endfield::camera::zoom_limit_enabled,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .labels = {"Off", "On"},
        .is_visible = [] { return false; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraZoomLimit",
        .binding = &endfield::camera::zoom_limit,
        .default_value = 1.0f,
        .label = "Maximum Zoom-Out Range",
        .section = "Camera Controls",
        .tooltip = "Multiplies the native maximum zoom scale. Use the usual zoom controls; native zoom collision handling remains active.",
        .min = 1.0f,
        .max = 5.0f,
        .format = "%.2fx",
        .is_enabled = [] { return !endfield::camera::unavailable; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraFOVOverride",
        .binding = &endfield::camera::fov_override,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .labels = {"Off", "On"},
        .is_visible = [] { return false; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraFOV",
        .binding = &endfield::camera::fov,
        .default_value = 60.0f,
        .label = "Field of View",
        .section = "Camera Controls",
        .tooltip = "Camera field of view outside first person.",
        .min = 20.0f,
        .max = 120.0f,
        .format = "%.0f",
        .is_enabled = [] { return !endfield::camera::unavailable; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraHeightEnabled",
        .binding = &endfield::camera::height_enabled,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .labels = {"Off", "On"},
        .is_visible = [] { return false; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraHeight",
        .binding = &endfield::camera::height,
        .default_value = 0.0f,
        .label = "Height Offset",
        .section = "Camera Position",
        .tooltip = "Moves the camera vertically in world space.",
        .min = -10.0f,
        .max = 10.0f,
        .format = "%.2f m",
        .is_enabled = [] { return !endfield::camera::unavailable; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraHorizontalEnabled",
        .binding = &endfield::camera::horizontal_enabled,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .labels = {"Off", "On"},
        .is_visible = [] { return false; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraHorizontal",
        .binding = &endfield::camera::horizontal,
        .default_value = 0.0f,
        .label = "Side Offset",
        .section = "Camera Position",
        .tooltip = "Moves the camera along its right axis.",
        .min = -10.0f,
        .max = 10.0f,
        .format = "%.2f m",
        .is_enabled = [] { return !endfield::camera::unavailable; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraDistanceEnabled",
        .binding = &endfield::camera::distance_enabled,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .labels = {"Off", "On"},
        .is_visible = [] { return false; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraDistance",
        .binding = &endfield::camera::distance,
        .default_value = 0.0f,
        .label = "Distance Offset",
        .section = "Camera Position",
        .tooltip = "Positive moves backward along the viewing direction. These extra offsets may pass through walls; maximum zoom range uses native collision handling.",
        .min = -10.0f,
        .max = 50.0f,
        .format = "%.2f m",
        .is_enabled = [] { return !endfield::camera::unavailable; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraPitchEnabled",
        .binding = &endfield::camera::pitch_enabled,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .labels = {"Off", "On"},
        .is_visible = [] { return false; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraPitch",
        .binding = &endfield::camera::pitch,
        .default_value = 0.0f,
        .label = "Pitch Offset",
        .section = "Camera Rotation",
        .tooltip = "Adds rotation while keeping normal mouse and controller input.",
        .min = -89.0f,
        .max = 89.0f,
        .format = "%.1f deg",
        .is_enabled = [] { return !endfield::camera::unavailable; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraYawEnabled",
        .binding = &endfield::camera::yaw_enabled,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .labels = {"Off", "On"},
        .is_visible = [] { return false; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraYaw",
        .binding = &endfield::camera::yaw,
        .default_value = 0.0f,
        .label = "Yaw Offset",
        .section = "Camera Rotation",
        .tooltip = "Adds rotation while keeping normal mouse and controller input.",
        .min = -180.0f,
        .max = 180.0f,
        .format = "%.1f deg",
        .is_enabled = [] { return !endfield::camera::unavailable; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraRollEnabled",
        .binding = &endfield::camera::roll_enabled,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .labels = {"Off", "On"},
        .is_visible = [] { return false; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraRoll",
        .binding = &endfield::camera::roll,
        .default_value = 0.0f,
        .label = "Roll",
        .section = "Camera Rotation",
        .tooltip = "Adds rotation while keeping normal mouse and controller input.",
        .min = -180.0f,
        .max = 180.0f,
        .format = "%.1f deg",
        .is_enabled = [] { return !endfield::camera::unavailable; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraIsometric",
        .binding = &endfield::camera::isometric,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Isometric",
        .section = "Isometric",
        .tooltip = "Follow your character from a fixed side and angle.",
        .labels = {"Off", "On"},
        .on_change_value = [](float, float current) {
          if (current >= .5f)
            endfield::shortcuts::Set(renodx::utils::settings::FindSetting("CameraFirstPerson"), 0.f); },
        .is_visible = [] { return false; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraIsometricMode",
        .binding = &endfield::camera::isometric_mode,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "View Mode",
        .section = "Isometric",
        .labels = {"Top Down", "ARPG"},
        .is_visible = [] { return false; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraCollision",
        .binding = &endfield::camera::camera_collision,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Camera Collision",
        .section = "Isometric",
        .tooltip = "Move inward immediately for overhead ceilings, ignoring low objects and walls. Ease outward after a short delay when the ceiling clears.",
        .labels = {"Off", "On"},
    },
    new renodx::utils::settings::Setting{
        .key = "CameraCollisionOverheadHeight",
        .binding = &endfield::camera::collision_overhead_height,
        .default_value = 2.5f,
        .label = "Minimum Overhead Height",
        .section = "Isometric",
        .tooltip = "Minimum ceiling height above the player's upper-body camera target. Higher values ignore more low overhangs.",
        .min = 0.f,
        .max = 20.f,
        .format = "%.2f m",
        .is_visible = [] { return endfield::camera::camera_collision >= .5f; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraCollisionRecoveryDelay",
        .binding = &endfield::camera::collision_recovery_delay,
        .default_value = 3.f,
        .label = "Collision Recovery Delay",
        .section = "Isometric",
        .tooltip = "Hold the current camera distance for this many seconds when a ceiling rises or clears, then ease outward. Closer ceilings move the camera inward immediately.",
        .min = 0.f,
        .max = 5.f,
        .format = "%.2f s",
        .is_visible = [] { return endfield::camera::camera_collision >= .5f; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraNativeObstruction",
        .binding = &endfield::camera::lens::native_enabled,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Native Obstruction Fade",
        .section = "Isometric",
        .tooltip = "Use the game's own fading for objects blocking your character.",
        .labels = {"Off", "On"},
        .on_change_value = [](float, float current) {
          if (current >= .5f) {
            endfield::shortcuts::Set(renodx::utils::settings::FindSetting("CameraLensEnabled"), 0.f);
            endfield::camera::lens::Publish({});
          } },
        .is_visible = [] { return false; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraLensEnabled",
        .binding = &endfield::camera::lens::enabled,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Obstruction Lens",
        .section = "Isometric",
        .tooltip = "Cut away scenery blocking your character.",
        .labels = {"Off", "On"},
        .on_change_value = [](float, float current) {
          if (current < .5f) endfield::camera::lens::Publish({});
          else endfield::shortcuts::Set(renodx::utils::settings::FindSetting("CameraNativeObstruction"), 0.f); },
        .is_visible = [] { return false; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraLensDetectionRadius",
        .binding = &endfield::camera::lens::detection_radius,
        .default_value = .45f,
        .label = "Obstruction Detection Radius",
        .section = "Isometric",
        .tooltip = "Radius around the character used to detect overhead obstructions. Independent of the opening size.",
        .min = .1f,
        .max = 1.5f,
        .format = "%.2f m",
        .is_visible = [] { return false; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraLensShape",
        .binding = &endfield::camera::lens::shape,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Lens Shape",
        .section = "Isometric",
        .tooltip = "Choose a circular or oval opening.",
        .labels = {"Circle", "Oval"},
        .is_visible = [] { return false; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraLensSize",
        .binding = &endfield::camera::lens::size,
        .default_value = 25.f,
        .label = "Lens Size",
        .section = "Isometric",
        .tooltip = "Opening size relative to screen height.",
        .min = 5.f,
        .max = 100.f,
        .format = "%.0f%%",
        .is_visible = [] { return false; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraLensWidth",
        .binding = &endfield::camera::lens::width,
        .default_value = 140.f,
        .label = "Oval Width",
        .section = "Isometric",
        .tooltip = "Adjust the opening width.",
        .min = 25.f,
        .max = 250.f,
        .format = "%.0f%%",
        .is_visible = [] { return false; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraLensHeight",
        .binding = &endfield::camera::lens::height,
        .default_value = 100.f,
        .label = "Oval Height",
        .section = "Isometric",
        .tooltip = "Adjust the opening height.",
        .min = 25.f,
        .max = 250.f,
        .format = "%.0f%%",
        .is_visible = [] { return false; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraLensSoftness",
        .binding = &endfield::camera::lens::softness,
        .default_value = 25.f,
        .label = "Edge Softness",
        .section = "Isometric",
        .tooltip = "Fade the edge of the opening.",
        .min = 0.f,
        .max = 100.f,
        .format = "%.0f%%",
        .is_visible = [] { return false; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraLensOutsideOpacity",
        .binding = &endfield::camera::lens::outside_opacity,
        .default_value = 100.f,
        .label = "Outside Opacity",
        .section = "Isometric",
        .tooltip = "Opacity of obstructing scenery outside the opening.",
        .min = 0.f,
        .max = 100.f,
        .format = "%.0f%%",
        .is_visible = [] { return false; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraNativeLensProbe",
        .value_type = renodx::utils::settings::SettingValueType::CUSTOM,
        .label = "Inspect Obstruction",
        .section = "Isometric",
        .tooltip = "Record native material support in the log. Does not change materials.",
        .on_draw = [] {
          if (ImGui::Button(endfield::localization::Label("Inspect Obstruction").c_str()))
            endfield::camera::detail::lens_probe::requested.store(true);
          return false; },
        .is_visible = [] { return false; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraIsometricLabels",
        .binding = &endfield::camera::isometric_labels,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Camera-Facing Labels",
        .section = "Isometric",
        .tooltip = "Face speech bubbles, names and head icons toward the camera.",
        .labels = {"Off", "On"},
    },
    new renodx::utils::settings::Setting{
        .key = "CameraIsometricConversationTransition",
        .binding = &endfield::camera::isometric_conversation_transition,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Smooth Conversation Transition",
        .section = "Isometric",
        .tooltip = "Blend into the conversation camera and back.",
        .labels = {"Off", "On"},
    },
    new renodx::utils::settings::Setting{
        .key = "CameraIsometricAngle",
        .binding = &endfield::camera::isometric_angle,
        .default_value = 55.f,
        .label = "Viewing Angle",
        .section = "ARPG",
        .tooltip = "Downward camera angle in ARPG mode.",
        .min = 20.f,
        .max = 80.f,
        .format = "%.1f deg",
    },
    new renodx::utils::settings::Setting{
        .key = "CameraIsometricDistance",
        .binding = &endfield::camera::isometric_distance,
        .default_value = 8.f,
        .label = "Camera Distance",
        .section = "ARPG",
        .tooltip = "Scroll during gameplay to adjust this mode's camera distance.",
        .min = 3.f,
        .max = 60.f,
        .format = "%.1f m",
    },
    new renodx::utils::settings::Setting{
        .key = "CameraIsometricFOV",
        .binding = &endfield::camera::isometric_fov,
        .default_value = 45.f,
        .label = "Field of View",
        .section = "ARPG",
        .min = 20.f,
        .max = 90.f,
        .format = "%.0f",
    },
    new renodx::utils::settings::Setting{
        .key = "CameraIsometricSide",
        .binding = &endfield::camera::isometric_side,
        .default_value = 0.0f,
        .label = "Viewing Side",
        .section = "ARPG",
        .tooltip = "Rotate around your character.",
        .min = -180.0f,
        .max = 180.0f,
        .format = "%.1f deg",
    },
    new renodx::utils::settings::Setting{
        .key = "CameraTopDownAngle",
        .binding = &endfield::camera::top_down_angle,
        .default_value = 90.f,
        .label = "Viewing Angle",
        .section = "Top Down",
        .tooltip = "Downward camera angle in Top Down mode.",
        .min = 60.f,
        .max = 90.f,
        .format = "%.1f deg",
    },
    new renodx::utils::settings::Setting{
        .key = "CameraTopDownDistance",
        .binding = &endfield::camera::top_down_distance,
        .default_value = 8.f,
        .label = "Camera Distance",
        .section = "Top Down",
        .tooltip = "Scroll during gameplay to adjust this mode's camera distance.",
        .min = 3.f,
        .max = 60.f,
        .format = "%.1f m",
    },
    new renodx::utils::settings::Setting{
        .key = "CameraTopDownFOV",
        .binding = &endfield::camera::top_down_fov,
        .default_value = 45.f,
        .label = "Field of View",
        .section = "Top Down",
        .min = 20.f,
        .max = 90.f,
        .format = "%.0f",
    },
    new renodx::utils::settings::Setting{
        .key = "CameraTopDownSide",
        .binding = &endfield::camera::top_down_side,
        .default_value = 0.0f,
        .label = "Viewing Side",
        .section = "Top Down",
        .tooltip = "Rotate around your character.",
        .min = -180.0f,
        .max = 180.0f,
        .format = "%.1f deg",
    },
    new renodx::utils::settings::Setting{
        .key = "CameraFirstPerson",
        .binding = &endfield::camera::first_person,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "First Person",
        .section = "First Person",
        .tooltip = "View through your character's eyes.",
        .labels = {"Off", "On"},
        .is_enabled = [] { return !endfield::camera::unavailable; },
        .on_change_value = [](float, float current) {
          if (current >= .5f)
            endfield::shortcuts::Set(renodx::utils::settings::FindSetting("CameraIsometric"), 0.f); },
        .is_visible = [] { return false; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraThirdPersonInCombat",
        .binding = &endfield::camera::third_person_in_combat,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Change View During Combat",
        .section = "Gameplay View",
        .tooltip = "Switch to the combat view during combat, then return to the selected gameplay view.",
        .labels = {"Off", "On"},
        .is_enabled = [] { return !endfield::camera::unavailable; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraCombatView",
        .binding = &endfield::camera::combat_view,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Combat View",
        .section = "Gameplay View",
        .tooltip = "Gameplay view to use during combat or attacks.",
        .labels = {"Default", "First Person", "Top Down", "ARPG"},
        .is_enabled = [] { return !endfield::camera::unavailable && endfield::camera::third_person_in_combat >= .5f; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraCombatReturnDelayEnabled",
        .binding = &endfield::camera::combat_return_delay_enabled,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .labels = {"Off", "On"},
        .is_visible = [] { return false; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraCombatReturnDelay",
        .binding = &endfield::camera::combat_return_delay,
        .default_value = 3.f,
        .label = "View Return Delay",
        .section = "Gameplay View",
        .tooltip = "Wait before returning to the selected gameplay view after combat or attacks end.",
        .min = 1.f,
        .max = 6.f,
        .format = "%.1f s",
        .is_enabled = [] { return !endfield::camera::unavailable && endfield::camera::third_person_in_combat >= .5f; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraCombatOnAttack",
        .binding = &endfield::camera::combat_on_attack,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Change View When Attacking",
        .section = "Gameplay View",
        .tooltip = "Also switch to the combat view during attacks and skills.",
        .labels = {"Off", "On"},
        .is_enabled = [] { return !endfield::camera::unavailable && endfield::camera::third_person_in_combat >= .5f; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraSmoothPerspectiveTransition",
        .binding = &endfield::camera::smooth_transition,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Smooth First Person Transition",
        .section = "First Person",
        .tooltip = "Fly into and out of the character's eyes when toggling First Person or switching for combat.",
        .labels = {"Off", "On"},
        .is_enabled = [] { return !endfield::camera::unavailable; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraMeshHeadHiding",
        .binding = &endfield::camera::hide_head,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Hide Head and Accessories",
        .section = "First Person",
        .tooltip = "Hides the head, hair, and head accessories.",
        .labels = {"Off", "On"},
        .is_enabled = [] { return !endfield::camera::unavailable; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraEFMICompatibility",
        .binding = &endfield::camera::efmi_compatibility,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "EFMI / XXMI Compatibility (Experimental)",
        .section = "First Person",
        .tooltip = "Keeps EFMI and XXMI skin mods visible when hiding the head. Warning: The character's shadow will appear headless.",
        .labels = {"Off", "On"},
        .is_enabled = [] { return !endfield::camera::unavailable; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraFillNeckHole",
        .binding = &endfield::camera::fill_neck_hole,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Fill Neck Hole (Warning: Breaks Some Textures)",
        .section = "First Person",
        .tooltip = "Closes the opening left by the hidden head.",
        .labels = {"Off", "On"},
        .is_enabled = [] { return !endfield::camera::unavailable && endfield::camera::efmi_compatibility < .5f; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraExtendLookRange",
        .binding = &endfield::camera::extend_look_range,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Extend Look Range",
        .section = "First Person",
        .tooltip = "Look farther up and down in first person.",
        .labels = {"Off", "On"},
        .is_enabled = [] { return !endfield::camera::unavailable; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraFirstPersonFOVOverride",
        .binding = &endfield::camera::first_person_fov_override,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .labels = {"Off", "On"},
        .is_visible = [] { return false; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraFirstPersonFOV",
        .binding = &endfield::camera::first_person_fov,
        .default_value = 90.0f,
        .label = "Field of View",
        .section = "First Person",
        .tooltip = "Horizontal field of view while First Person is active. Converted using the current camera aspect ratio.",
        .min = 20.0f,
        .max = 120.0f,
        .format = "%.0f",
        .is_enabled = [] { return !endfield::camera::unavailable; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraFirstPersonMovement",
        .binding = &endfield::camera::first_person_movement,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "First Person Movement",
        .section = "First Person",
        .tooltip = "Keeps your character facing forward, with a slight turn when moving sideways.",
        .labels = {"Off", "On"},
        .is_enabled = [] { return !endfield::camera::unavailable; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraFirstPersonDialogue",
        .binding = &endfield::camera::first_person_dialogue,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "First Person Conversations",
        .section = "First Person",
        .tooltip = "Stay in first person during supported NPC chats.",
        .labels = {"Off", "On"},
        .is_enabled = [] { return !endfield::camera::unavailable; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraAnimationFacing",
        .binding = &endfield::camera::animation_facing,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Animation Facing",
        .section = "First Person",
        .tooltip = "Follow body or head animations. Realistic includes head roll.",
        .labels = {"Off", "Body", "Head", "Realistic"},
        .is_enabled = [] { return !endfield::camera::unavailable; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraAnimationMotion",
        .binding = &endfield::camera::animation_motion,
        .default_value = 35.f,
        .label = "Camera Motion",
        .section = "First Person",
        .tooltip = "How much animation moves the view.",
        .min = 0.f,
        .max = 100.f,
        .format = "%.0f%%",
        .is_enabled = [] { return !endfield::camera::unavailable; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraSideLookLimit",
        .binding = &endfield::camera::side_look_limit,
        .default_value = 60.f,
        .label = "Sideways Look Limit",
        .section = "First Person",
        .tooltip = "How far you can look sideways while standing still before your character turns.",
        .min = 0.f,
        .max = 90.f,
        .format = "%.0f degrees",
        .is_enabled = [] { return !endfield::camera::unavailable && endfield::camera::first_person_movement >= .5f; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraEyeHeight",
        .binding = &endfield::camera::eye_height,
        .default_value = 0.05f,
        .label = "Eye Height Adjustment",
        .section = "First Person",
        .tooltip = "Fine-tunes eye height relative to the head bone.",
        .min = -0.5f,
        .max = 0.5f,
        .format = "%.2f m",
        .is_enabled = [] { return !endfield::camera::unavailable; },
    },
    new renodx::utils::settings::Setting{
        .key = "CameraEyeForward",
        .binding = &endfield::camera::eye_forward,
        .default_value = 0.03f,
        .label = "Eye Forward Offset",
        .section = "First Person",
        .tooltip = "Moves the camera slightly ahead of the head, without shifting downward when looking down.",
        .min = 0.0f,
        .max = 0.5f,
        .format = "%.2f m",
        .is_enabled = [] { return !endfield::camera::unavailable; },
    },
    new renodx::utils::settings::Setting{
        .value_type = renodx::utils::settings::SettingValueType::TEXT,
        .label = "Camera controls unavailable for this game build or modified camera code.",
        .section = "Camera Controls",
        .is_visible = [] { return endfield::camera::unavailable; },
    },
    new renodx::utils::settings::Setting{
        .value_type = renodx::utils::settings::SettingValueType::TEXT,
        .label = "First person: exit the game built-in photo first-person mode.",
        .section = "Camera Controls",
        .is_visible = [] { return endfield::camera::status.load() == 4; },
    },
    new renodx::utils::settings::Setting{
        .value_type = renodx::utils::settings::SettingValueType::TEXT,
        .label = "First person: no recognized head bone found on the current character.",
        .section = "Camera Controls",
        .is_visible = [] { return endfield::camera::status.load() == 5; },
    },
    new renodx::utils::settings::Setting{
        .value_type = renodx::utils::settings::SettingValueType::TEXT,
        .label = "Camera state was not valid; the original camera was preserved.",
        .section = "Camera Controls",
        .is_visible = [] { return endfield::camera::status.load() == 3; },
    },

    new renodx::utils::settings::Setting{
        .key = "SkipPuzzleRevealCamera",
        .binding = &endfield::puzzle_phase_transition::enabled,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Puzzle Phase Transition",
        .section = "Puzzle Phase Transition",
        .tooltip = "Skips camera transitions between spot-the-difference puzzle phases.",
        .labels = {"Off", "On"},
        .is_enabled = [] { return endfield::puzzle_phase_transition::enabled >= .5f || !endfield::puzzle_phase_transition::unavailable; },
    },
    new renodx::utils::settings::Setting{
        .key = "UtilityWheelEnabled",
        .binding = &endfield::utility_wheel::enabled,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Enable Utility Wheel Pages",
        .section = "Utility Wheel",
        .tooltip = "Adds management shortcuts and native team switching to the utility wheel.",
        .labels = {"Off", "On"},
        .tint = kSettingTint,
    },
    new renodx::utils::settings::Setting{
        .key = "UtilityWheelToolsPage",
        .binding = &endfield::utility_wheel::tools_page,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 1.f,
        .label = "Tools Page",
        .section = "Utility Wheel",
        .tooltip = "Show the native tools page. With all pages off, the normal game wheel is restored.",
        .labels = {"Off", "On"},
    },
    new renodx::utils::settings::Setting{
        .key = "UtilityWheelManagementPage",
        .binding = &endfield::utility_wheel::management_page,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 1.f,
        .label = "Management Page",
        .section = "Utility Wheel",
        .labels = {"Off", "On"},
    },
    new renodx::utils::settings::Setting{
        .key = "UtilityWheelTeamsPage",
        .binding = &endfield::utility_wheel::teams_page,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 1.f,
        .label = "Teams Page",
        .section = "Utility Wheel",
        .labels = {"Off", "On"},
    },
    new renodx::utils::settings::Setting{
        .key = "UtilityWheelPageOrder",
        .binding = &endfield::utility_wheel::page_order,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Page Order",
        .section = "Utility Wheel",
        .tooltip = "Disabled pages are skipped. Changing page settings cancels any pending wheel action.",
        .labels = {"Tools / Management / Teams", "Tools / Teams / Management", "Management / Tools / Teams", "Management / Teams / Tools", "Teams / Tools / Management", "Teams / Management / Tools"},
    },
    new renodx::utils::settings::Setting{
        .key = "UtilityWheelRememberPage",
        .binding = &endfield::utility_wheel::remember_page,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 1.f,
        .label = "Remember Last Page",
        .section = "Utility Wheel",
        .tooltip = "Reopen the last selected page. When off, open the first enabled page in the configured order.",
        .labels = {"Off", "On"},
    },
    new renodx::utils::settings::Setting{
        .key = "HideUI",
        .binding = &endfield::ui_visibility::hide_all,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Hide UI",
        .section = "UI Visibility",
        .tooltip = "Hides the game UI, including UID, latency bar and ping. The ReShade overlay stays available to restore it.",
        .labels = {"Off", "On"},
        .tint = kSettingTint,
        .is_enabled = [] { return !endfield::ui_visibility::unavailable.load(); },
    },
    new renodx::utils::settings::Setting{
        .key = "HideUID",
        .binding = &endfield::ui_visibility::hide_uid,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Hide UID",
        .section = "UI Visibility",
        .tooltip = "Hides only the on-screen UID. This choice remains set when Hide UI is turned off.",
        .labels = {"Off", "On"},
        .tint = kSettingTint,
        .is_enabled = [] { return !endfield::ui_visibility::unavailable.load(); },
        .is_visible = [] { return false; },
    },
    new renodx::utils::settings::Setting{
        .key = "HideLatencyBar",
        .binding = &endfield::ui_visibility::hide_bar,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Hide Latency Bar",
        .section = "UI Visibility",
        .tooltip = "Hides the connection-quality bar independently of the numeric ping and UID.",
        .labels = {"Off", "On"},
        .tint = kSettingTint,
        .is_enabled = [] { return !endfield::ui_visibility::unavailable.load(); },
        .is_visible = [] { return false; },
    },
    new renodx::utils::settings::Setting{
        .key = "HidePing",
        .binding = &endfield::ui_visibility::hide_ping,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Hide Ping",
        .section = "UI Visibility",
        .tooltip = "Hides the numeric ping in milliseconds independently of the connection-quality bar and UID.",
        .labels = {"Off", "On"},
        .tint = kSettingTint,
        .is_enabled = [] { return !endfield::ui_visibility::unavailable.load(); },
        .is_visible = [] { return false; },
    },
    new renodx::utils::settings::Setting{
        .key = "HideQuestLog",
        .binding = &endfield::ui_visibility::hide_quest,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Hide Quest Log",
        .section = "UI Visibility",
        .tooltip = "Hides the on-screen quest tracker while preserving the quest-menu shortcut.",
        .labels = {"Off", "On"},
        .tint = kSettingTint,
        .is_enabled = [] { return !endfield::ui_visibility::unavailable.load(); },
        .is_visible = [] { return false; },
    },
    new renodx::utils::settings::Setting{
        .key = "HideMap",
        .binding = &endfield::ui_visibility::hide_map,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Hide Map",
        .section = "UI Visibility",
        .tooltip = "Hides the HUD minimap independently of its surrounding buttons. The full-screen map remains available.",
        .labels = {"Off", "On"},
        .tint = kSettingTint,
        .is_enabled = [] { return !endfield::ui_visibility::unavailable.load(); },
        .is_visible = [] { return false; },
    },
    new renodx::utils::settings::Setting{
        .key = "HideMapButtons",
        .binding = &endfield::ui_visibility::hide_map_buttons,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Hide Map Buttons",
        .section = "UI Visibility",
        .tooltip = "Hides the top-left HUD buttons and the quest and chat shortcuts around the minimap.",
        .labels = {"Off", "On"},
        .tint = kSettingTint,
        .is_enabled = [] { return !endfield::ui_visibility::unavailable.load(); },
        .is_visible = [] { return false; },
    },
    new renodx::utils::settings::Setting{
        .key = "HideMenuButtons",
        .binding = &endfield::ui_visibility::hide_menu_buttons,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Hide Menu Buttons",
        .section = "UI Visibility",
        .tooltip = "Hides the top-right HUD menu buttons. Menu shortcuts remain usable.",
        .labels = {"Off", "On"},
        .tint = kSettingTint,
        .is_enabled = [] { return !endfield::ui_visibility::unavailable.load(); },
        .is_visible = [] { return false; },
    },
    new renodx::utils::settings::Setting{
        .key = "HideUtilityWheel",
        .binding = &endfield::ui_visibility::hide_utility,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Hide Utility Wheel Button",
        .section = "UI Visibility",
        .tooltip = "Hides the HUD utility button and its key hint. The opened utility wheel stays visible and usable.",
        .labels = {"Off", "On"},
        .tint = kSettingTint,
        .is_enabled = [] { return !endfield::ui_visibility::unavailable.load(); },
        .is_visible = [] { return false; },
    },
    new renodx::utils::settings::Setting{
        .key = "HideLowEnergy",
        .binding = &endfield::ui_visibility::hide_low_energy,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Hide Power Reserve Warning",
        .section = "UI Visibility",
        .tooltip = "Hides the power reserve depletion warning.",
        .labels = {"Off", "On"},
        .tint = kSettingTint,
        .is_enabled = [] { return !endfield::ui_visibility::unavailable.load(); },
    },
    new renodx::utils::settings::Setting{
        .value_type = renodx::utils::settings::SettingValueType::TEXT,
        .label = "UI visibility unavailable; the game UI will be restored automatically.",
        .section = "UI Visibility",
        .is_visible = [] { return endfield::ui_visibility::unavailable.load(); },
    },
    new renodx::utils::settings::Setting{
        .value_type = renodx::utils::settings::SettingValueType::TEXT,
        .label = "Waiting for the game's UI runtime...",
        .section = "UI Visibility",
        .is_visible = [] { return endfield::ui_visibility::status.load() == 1 || endfield::ui_visibility::status.load() == 2; },
    },

    new renodx::utils::settings::Setting{
        .key = "FullResolutionGTAO",
        .binding = &endfield::enhancer::gtao_resolution,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "GTAO Full Resolution",
        .section = "Ambient Occlusion",
        .tooltip = "Renders ambient occlusion at full resolution. Off restores the vanilla half resolution.",
        .labels = {"Off", "On"},
        .tint = kSettingTint,
        .parse = [](float value) {
          return value == 1.f || value == 2.f ? 1.f : 0.f;
        },
    },
    new renodx::utils::settings::Setting{
        .key = "SSRResolution",
        .binding = &endfield::enhancer::ssr_resolution,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "SSR Full Resolution",
        .section = "Screen Space Reflections",
        .tooltip = "Renders reflections and depth at full resolution on DX11 or Vulkan. Off restores vanilla resolution. If shader bytecode was created before enabling, restart with this enabled.",
        .labels = {"Off", "On"},
        .tint = kSettingTint,
        .is_enabled = [] { return overlay_device && (overlay_device->get_api() == reshade::api::device_api::vulkan || overlay_device->get_api() == reshade::api::device_api::d3d11); },
        .parse = [](float value) {
          endfield::enhancer::ssr_full_depth = value == 1.f ? 1.f : 0.f;
          return value == 1.f ? 1.f : 0.f; },
    },
    new renodx::utils::settings::Setting{
        .key = "ImprovedSSROverride",
        .binding = &endfield::ssr_resolve::improved_override_setting,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Improved SSR Override",
        .section = "Screen Space Reflections",
        .tooltip = "Corrects RenoDX Improved SSR at full resolution on DX11 or Vulkan. Requires RenoDX Improved SSR On. Off leaves RenoDX in control.",
        .labels = {"Off", "On"},
        .tint = kSettingTint,
        .is_enabled = [] { return ssr_override_available; },
    },
    new renodx::utils::settings::Setting{
        .value_type = renodx::utils::settings::SettingValueType::TEXT,
        .label = "Override unavailable; base shaders retained. See ReShade.log for the cause.",
        .section = "Screen Space Reflections",
        .tint = 0xE6AD45,
        .is_visible = [] { return endfield::ssr_resolve::improved_override_setting == 1.f && endfield::ssr_resolve::override_failed.load(); },
    },
    new renodx::utils::settings::Setting{
        .key = "FullResolutionDoF",
        .binding = &endfield::enhancer::dof_resolution,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "DoF Resolution",
        .section = "Depth of Field",
        .tooltip = "Controls depth-of-field resolution: Vanilla uses half resolution; Full uses full resolution.",
        .labels = {"Vanilla", "Full"},
        .tint = kSettingTint,
    },
    new renodx::utils::settings::Setting{
        .key = "ForceDoF",
        .binding = &endfield::enhancer::force_dof,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Force DoF",
        .section = "Depth of Field",
        .tooltip = "Enables high-quality depth of field with manual controls.",
        .labels = {"Off", "On"},
        .tint = kSettingTint,
    },
    new renodx::utils::settings::Setting{
        .key = "DoFFocusDistance",
        .binding = &endfield::enhancer::dof_focus_distance,
        .value_type = renodx::utils::settings::SettingValueType::FLOAT,
        .default_value = 10.f,
        .label = "Focus Distance",
        .section = "Depth of Field",
        .tooltip = "Controls the distance from the camera that remains in focus.",
        .tint = kSettingTint,
        .min = 0.5f,
        .max = 200.f,
        .format = "%.1f",
        .is_enabled = [] { return endfield::enhancer::force_dof >= 0.5f; },
    },
    dof_near_setting = new renodx::utils::settings::Setting{
        .key = "DoFNearBlur",
        .binding = &endfield::enhancer::dof_near_blur,
        .value_type = renodx::utils::settings::SettingValueType::FLOAT,
        .default_value = 3.f,
        .label = "Near Blur Strength",
        .section = "Depth of Field",
        .tooltip = "Controls foreground blur strength.",
        .tint = kSettingTint,
        .min = 0.f,
        .max = 10.f,
        .format = "%.1f",
        .is_enabled = [] { return endfield::enhancer::force_dof >= 0.5f; },
    },
    dof_far_setting = new renodx::utils::settings::Setting{
        .key = "DoFFarBlur",
        .binding = &endfield::enhancer::dof_far_blur,
        .value_type = renodx::utils::settings::SettingValueType::FLOAT,
        .default_value = 5.f,
        .label = "Far Blur Strength",
        .section = "Depth of Field",
        .tooltip = "Controls background blur strength.",
        .tint = kSettingTint,
        .min = 0.f,
        .max = 10.f,
        .format = "%.1f",
        .is_enabled = [] { return endfield::enhancer::force_dof >= 0.5f; },
    },
    new renodx::utils::settings::Setting{
        .key = "ActivityTrackerEnabled",
        .binding = &endfield::tracker::enabled,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Activity Record",
        .section = "Activity Record",
        .tooltip = "Show Activity Record. Tracking stops while off unless Track While Off is enabled.",
        .labels = {"Off", "On"},
        .is_enabled = [] { return !endfield::ui_visibility::unavailable.load(); },
    },
    new renodx::utils::settings::Setting{
        .key = "UiAutoHideControls",
        .value_type = renodx::utils::settings::SettingValueType::CUSTOM,
        .label = "HUD Visibility and Auto-Hide",
        .section = "UI Visibility",
        .tooltip = "Automatic rules apply while the element's manual Hide toggle is off.",
        .is_enabled = [] { return !endfield::ui_visibility::unavailable.load(); },
        .on_draw = [] { endfield::ui_visibility::DrawAutoHide(); return false; },
    },
    new renodx::utils::settings::Setting{
        .key = "ActivityTrackerAutoHide",
        .value_type = renodx::utils::settings::SettingValueType::CUSTOM,
        .label = "Activity Record Auto-Hide",
        .section = "Auto-Hide",
        .tooltip = "Hide in AIC mode, combat, Dijiang, outside the overworld, after inactivity, or when dailies are done; configure reappearance.",
        .on_draw = [] {
          if (ImGui::TreeNodeEx(endfield::localization::Label("Activity Record").c_str())) {
            endfield::ui_auto_hide::Draw(&endfield::tracker::auto_hide_settings, endfield::tracker::kConfig, true, "", false, true);
            ImGui::TreePop();
          }
          return false; },
        .is_visible = [] { return false; },
    },
    new renodx::utils::settings::Setting{
        .key = "ActivityTrackerSettings",
        .value_type = renodx::utils::settings::SettingValueType::CUSTOM,
        .label = "Activity Record",
        .section = "Activity Record",
        .on_draw = [] {
          endfield::tracker::DrawSettings();
          return false;
        },
    },
    new renodx::utils::settings::Setting{
        .key = "RuntimeInformation",
        .value_type = renodx::utils::settings::SettingValueType::CUSTOM,
        .label = "Runtime Information",
        .section = "Runtime Information",
        .on_draw = [] {
          endfield::runtime_status::Draw(overlay_device);
          return false;
        },
    },
    new renodx::utils::settings::Setting{
        .key = "ForceHighestGeometryLOD",
        .binding = &endfield::lod::force_highest_geometry_lod,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Geometry LOD Override",
        .section = "Geometry",
        .tooltip = "Keeps geometry at its highest detail level. Can significantly increase VRAM usage and reduce performance.",
        .labels = {"Off", "On"},
        .tint = kSettingTint,
    },
    new renodx::utils::settings::Setting{
        .key = "NPCModelLimitOverride",
        .binding = &endfield::npc_distance::limit_enabled,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Override NPC Model Limit",
        .section = "Entity Population & Distance",
        .tooltip = "Off restores the game's values.",
        .labels = {"Off", "On"},
        .tint = kSettingTint,
    },
    new renodx::utils::settings::Setting{
        .key = "NPCModelLimit",
        .binding = &endfield::npc_distance::model_limit,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 100.f,
        .label = "NPC Model Limit",
        .section = "Entity Population & Distance",
        .tooltip = "Maximum active NPC models. Off-camera unloads free slots.",
        .tint = kSettingTint,
        .min = 50.f,
        .max = endfield::npc_distance::kMaxModelLimit,
        .format = "%d",
        .is_enabled = [] { return endfield::npc_distance::limit_enabled >= 0.5f && !endfield::npc_distance::unavailable; },
    },
    new renodx::utils::settings::Setting{
        .key = "NPCModelDistanceOverride",
        .binding = &endfield::npc_distance::regular_enabled,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Override NPC Model Distance",
        .section = "Entity Population & Distance",
        .tooltip = "Off restores the game's values.",
        .labels = {"Off", "On"},
        .tint = kSettingTint,
    },
    new renodx::utils::settings::Setting{
        .key = "NPCModelDistance",
        .binding = &endfield::npc_distance::regular_multiplier,
        .default_value = 2.f,
        .label = "NPC Model Distance",
        .section = "Entity Population & Distance",
        .tooltip = "Adjusts how far NPC models remain loaded.",
        .tint = kSettingTint,
        .min = 1.f,
        .max = endfield::npc_distance::kMaxDistanceMultiplier,
        .format = "%.1fx",
        .is_enabled = [] { return endfield::npc_distance::regular_enabled >= 0.5f && !endfield::npc_distance::unavailable; },

        .parse = SnapEntityDistance,
        .on_change = [] { SnapEntityDistanceSetting("NPCModelDistance"); },
    },
    new renodx::utils::settings::Setting{
        .key = "AmbientNPCModelDistanceOverride",
        .binding = &endfield::npc_distance::ambient_enabled,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Override Ambient NPC Distance",
        .section = "Entity Population & Distance",
        .tooltip = "Off restores the game's values.",
        .labels = {"Off", "On"},
        .tint = kSettingTint,
    },
    new renodx::utils::settings::Setting{
        .key = "AmbientNPCModelDistance",
        .binding = &endfield::npc_distance::ambient_multiplier,
        .default_value = 2.f,
        .label = "Ambient NPC Distance",
        .section = "Entity Population & Distance",
        .tooltip = "Adjusts the loading distance for background crowds.",
        .tint = kSettingTint,
        .min = 1.f,
        .max = endfield::npc_distance::kMaxDistanceMultiplier,
        .format = "%.1fx",
        .is_enabled = [] { return endfield::npc_distance::ambient_enabled >= 0.5f && !endfield::npc_distance::unavailable; },

        .parse = SnapEntityDistance,
        .on_change = [] { SnapEntityDistanceSetting("AmbientNPCModelDistance"); },
    },
    new renodx::utils::settings::Setting{
        .key = "EnemyLoadDistanceOverride",
        .binding = &endfield::world_distance::enemies_enabled,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Override Enemy Load Distance",
        .section = "Entity Population & Distance",
        .tooltip = "Off restores the game's values.",
        .labels = {"Off", "On"},
        .tint = kSettingTint,
    },
    new renodx::utils::settings::Setting{
        .key = "EnemyLoadDistance",
        .binding = &endfield::world_distance::enemies_multiplier,
        .default_value = 2.f,
        .label = "Enemy Load Distance",
        .section = "Entity Population & Distance",
        .tooltip = "Adjusts how far enemies remain loaded.",
        .tint = kSettingTint,
        .min = 1.f,
        .max = 10.f,
        .format = "%.1fx",
        .is_enabled = [] { return endfield::world_distance::enemies_enabled >= 0.5f && !endfield::world_distance::unavailable; },

        .parse = SnapEntityDistance,
        .on_change = [] { SnapEntityDistanceSetting("EnemyLoadDistance"); },
    },
    new renodx::utils::settings::Setting{
        .key = "InteractiveLoadDistanceOverride",
        .binding = &endfield::world_distance::interactive_enabled,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Override Interactive Entity Load Distance",
        .section = "Entity Population & Distance",
        .tooltip = "Off restores the game's values.",
        .labels = {"Off", "On"},
        .tint = kSettingTint,
    },
    new renodx::utils::settings::Setting{
        .key = "InteractiveLoadDistance",
        .binding = &endfield::world_distance::interactive_multiplier,
        .default_value = 2.f,
        .label = "Interactive Entity Load Distance",
        .section = "Entity Population & Distance",
        .tooltip = "Adjusts the loading distance for interactive objects, such as teleporters.",
        .tint = kSettingTint,
        .min = 1.f,
        .max = 10.f,
        .format = "%.1fx",
        .is_enabled = [] { return endfield::world_distance::interactive_enabled >= 0.5f && !endfield::world_distance::unavailable; },

        .parse = SnapEntityDistance,
        .on_change = [] { SnapEntityDistanceSetting("InteractiveLoadDistance"); },
    },
    new renodx::utils::settings::Setting{
        .value_type = renodx::utils::settings::SettingValueType::TEXT,
        .label = "Entity distance unavailable; check ReShade.log.",
        .section = "Entity Population & Distance",
        .is_visible = [] { return endfield::world_distance::unavailable; },
    },
    new renodx::utils::settings::Setting{
        .value_type = renodx::utils::settings::SettingValueType::TEXT,
        .label = "NPC distance controls unavailable; check ReShade.log for details.",
        .section = "Entity Population & Distance",
        .is_visible = [] { return endfield::npc_distance::unavailable; },
    },
    new renodx::utils::settings::Setting{
        .key = "NPCOffCameraUnload",
        .binding = &endfield::npc_offcamera::enabled,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Unload Off-camera Crowds",
        .section = "NPC Unloading (Experimental)",
        .tooltip = "Unloads background crowds outside the camera view.",
        .labels = {"Off", "On"},
        .tint = kSettingTint,
        .min = 0.0f,
        .max = 1.0f,
        .format = "%d",
        .is_enabled = [] { return !endfield::npc_offcamera::unavailable; },
    },
    new renodx::utils::settings::Setting{
        .key = "NPCOffCameraOrdinary",
        .binding = &endfield::npc_offcamera::npcs_enabled,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Unload Off-camera NPC Models",
        .section = "NPC Unloading (Experimental)",
        .tooltip = "Unloads ordinary NPC models outside the camera view.",
        .labels = {"Off", "On"},
        .tint = kSettingTint,
        .min = 0.0f,
        .max = 1.0f,
        .format = "%d",
        .is_enabled = [] { return !endfield::npc_offcamera::unavailable; },
    },
    new renodx::utils::settings::Setting{
        .key = "NPCReloadOrder",
        .binding = &endfield::npc_offcamera::closest_first,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 1.0f,
        .label = "Crowd Loading Priority",
        .section = "NPC Unloading (Experimental)",
        .tooltip = "Prioritizes nearby crowds and shares work between unfinished loads.",
        .labels = {"Default", "Closest First"},
        .tint = kSettingTint,
        .min = 0.0f,
        .max = 1.0f,
        .format = "%d",
        .is_enabled = [] { return !endfield::npc_offcamera::unavailable && endfield::npc_offcamera::enabled >= 0.5f; },
    },
    new renodx::utils::settings::Setting{
        .key = "NPCOffCameraRefresh",
        .binding = &endfield::npc_offcamera::refresh_interval,
        .value_type = renodx::utils::settings::SettingValueType::FLOAT,
        .default_value = 0.1f,
        .label = "View Recheck Interval",
        .section = "NPC Unloading (Experimental)",
        .tooltip = "Lower values let NPC models respond to camera turns sooner.",
        .tint = kSettingTint,
        .min = 0.05f,
        .max = 1.0f,
        .format = "%.2f s",
        .is_enabled = [] { return !endfield::npc_offcamera::unavailable; },
    },
    new renodx::utils::settings::Setting{
        .key = "NPCOffCameraDelay",
        .binding = &endfield::npc_offcamera::delay,
        .value_type = renodx::utils::settings::SettingValueType::FLOAT,
        .default_value = 2.0f,
        .label = "Unload Delay",
        .section = "NPC Unloading (Experimental)",
        .tooltip = "Seconds outside the view before unloading.",
        .tint = kSettingTint,
        .min = 0.5f,
        .max = 10.0f,
        .format = "%.1f s",
        .is_enabled = [] { return !endfield::npc_offcamera::unavailable && (endfield::npc_offcamera::enabled >= 0.5f || endfield::npc_offcamera::npcs_enabled >= 0.5f); },
    },
    new renodx::utils::settings::Setting{
        .key = "NPCOffCameraMargin",
        .binding = &endfield::npc_offcamera::margin,
        .value_type = renodx::utils::settings::SettingValueType::FLOAT,
        .default_value = 25.0f,
        .label = "View Margin",
        .section = "NPC Unloading (Experimental)",
        .tooltip = "Extra space around the view for earlier loading.",
        .tint = kSettingTint,
        .min = 0.0f,
        .max = 100.0f,
        .format = "%.0f%%",
        .is_enabled = [] { return !endfield::npc_offcamera::unavailable && (endfield::npc_offcamera::enabled >= 0.5f || endfield::npc_offcamera::npcs_enabled >= 0.5f); },
    },
    new renodx::utils::settings::Setting{
        .key = "NPCOffCameraProtection",
        .binding = &endfield::npc_offcamera::protection,
        .value_type = renodx::utils::settings::SettingValueType::FLOAT,
        .default_value = 15.0f,
        .label = "Nearby Protection",
        .section = "NPC Unloading (Experimental)",
        .tooltip = "Keeps nearby entities loaded in every direction.",
        .tint = kSettingTint,
        .min = 5.0f,
        .max = 100.0f,
        .format = "%.0f m",
        .is_enabled = [] { return !endfield::npc_offcamera::unavailable && (endfield::npc_offcamera::enabled >= 0.5f || endfield::npc_offcamera::npcs_enabled >= 0.5f); },
    },
    new renodx::utils::settings::Setting{
        .value_type = renodx::utils::settings::SettingValueType::TEXT,
        .label = "Off-camera entities unavailable; check ReShade.log.",
        .section = "NPC Unloading (Experimental)",
        .is_visible = [] { return endfield::npc_offcamera::unavailable; },
    },
    new renodx::utils::settings::Setting{
        .key = "NPCCameraCulling",
        .binding = &endfield::npc_loading::culling_mode,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Override NPC Culling",
        .section = "NPC Culling",
        .tooltip = "Controls animation culling for off-camera and obscured NPCs.",
        .labels = {"Off", "On"},
        .tint = kSettingTint,
        .min = 0.0f,
        .max = 1.0f,
        .format = "%d",
        .is_enabled = [] { return !endfield::npc_loading::unavailable; },
    },
    new renodx::utils::settings::Setting{
        .key = "NPCCullingStartLOD",
        .binding = &endfield::npc_loading::culling_start_lod,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.0f,
        .label = "Culling Starts at LOD",
        .section = "NPC Culling",
        .tooltip = "LOD 0 includes the highest-detail NPCs.",
        .labels = {"LOD 0 (All)", "LOD 1", "LOD 2", "LOD 3", "LOD 4"},
        .tint = kSettingTint,
        .min = 0.0f,
        .max = 4.0f,
        .format = "%d",
        .is_enabled = [] { return !endfield::npc_loading::unavailable && endfield::npc_loading::culling_mode == 1.f; },
    },
    new renodx::utils::settings::Setting{
        .key = "NPCCullingUpdateInterval",
        .binding = &endfield::npc_loading::update_interval,
        .value_type = renodx::utils::settings::SettingValueType::FLOAT,
        .default_value = 0.25f,
        .label = "LOD Check Interval",
        .section = "NPC Culling",
        .tooltip = "Seconds between visibility and LOD checks. Lower values respond faster.",
        .tint = kSettingTint,
        .min = 0.05f,
        .max = 2.0f,
        .format = "%.2f s",
        .is_enabled = [] { return !endfield::npc_loading::unavailable && endfield::npc_loading::culling_mode == 1.f; },
    },
    new renodx::utils::settings::Setting{
        .key = "NPCLoadingOverride",
        .binding = &endfield::npc_loading::loading_override,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Override NPC Loading",
        .section = "NPC Loading",
        .tooltip = "Adjusts how quickly background NPCs load.",
        .labels = {"Off", "On"},
        .tint = kSettingTint,
        .min = 0.0f,
        .max = 1.0f,
        .format = "%d",
        .is_enabled = [] { return !endfield::npc_loading::unavailable; },
    },
    new renodx::utils::settings::Setting{
        .key = "NPCCreatePerFrame",
        .binding = &endfield::npc_loading::create_per_frame,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 1.0f,
        .label = "New NPCs per Frame",
        .section = "NPC Loading",
        .tooltip = "Maximum NPC creations started each frame.",
        .tint = kSettingTint,
        .min = 1.0f,
        .max = 8.0f,
        .format = "%d",
        .is_enabled = [] { return !endfield::npc_loading::unavailable && endfield::npc_loading::loading_override >= 0.5f; },
    },
    new renodx::utils::settings::Setting{
        .key = "NPCCreateStepsPerFrame",
        .binding = &endfield::npc_loading::steps_per_frame,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 2.0f,
        .label = "Loading Steps per Frame",
        .section = "NPC Loading",
        .tooltip = "Maximum NPC loading steps processed each frame.",
        .tint = kSettingTint,
        .min = 1.0f,
        .max = 32.0f,
        .format = "%d",
        .is_enabled = [] { return !endfield::npc_loading::unavailable && endfield::npc_loading::loading_override >= 0.5f; },
    },
    new renodx::utils::settings::Setting{
        .key = "NPCCreateWorkBudget",
        .binding = &endfield::npc_loading::work_budget_ms,
        .value_type = renodx::utils::settings::SettingValueType::FLOAT,
        .default_value = 1.0f,
        .label = "Loading Time Budget",
        .section = "NPC Loading",
        .tooltip = "Maximum frame time spent creating NPCs.",
        .tint = kSettingTint,
        .min = 0.25f,
        .max = 5.0f,
        .format = "%.2f ms",
        .is_enabled = [] { return !endfield::npc_loading::unavailable && endfield::npc_loading::loading_override >= 0.5f; },
    },
    new renodx::utils::settings::Setting{
        .key = "NPCRetentionBonus",
        .binding = &endfield::npc_loading::retention_bonus,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 200.0f,
        .label = "Loaded NPC Priority",
        .section = "NPC Loading",
        .tooltip = "Higher values favor keeping already-loaded NPCs.",
        .tint = kSettingTint,
        .min = 0.0f,
        .max = 1000.0f,
        .format = "%d",
        .is_enabled = [] { return !endfield::npc_loading::unavailable && endfield::npc_loading::loading_override >= 0.5f; },
    },
    new renodx::utils::settings::Setting{
        .key = "Uncensor",
        .binding = &endfield::uncensor::enabled,
        .value_type = renodx::utils::settings::SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Uncensor",
        .section = "Uncensor",
        .tooltip = "Disables camera-driven character transparency. May also affect proximity fading.",
        .labels = {"Off", "On"},
        .tint = kSettingTint,
    },
    new renodx::utils::settings::Setting{
        .value_type = renodx::utils::settings::SettingValueType::TEXT,
        .label = "Uncensor unavailable for this game build or another camera patch is active.",
        .section = "Uncensor",
        .is_visible = []() { return endfield::uncensor::unavailable; },
    },
    new renodx::utils::settings::Setting{
        .value_type = renodx::utils::settings::SettingValueType::CUSTOM,
        .label = "About Endfield Enhancer",
        .section = "About",
        .tooltip = "Credits, support and addon version.",
        .on_draw = [] {
          ImGui::PushID("enhancer_about");
          ImGui::Spacing();
          ImGui::Indent(ImGui::GetStyle().FramePadding.x);
          ImGui::TextWrapped("%s", endfield::localization::Translate("Created by ItsTheSewerRat"));
          ImGui::Spacing();
          ImGui::SeparatorText(endfield::localization::Translate("With thanks to"));
          if (ImGui::BeginTable("credits", 2, ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("##creator", ImGuiTableColumnFlags_WidthStretch, 0.3f);
            ImGui::TableSetupColumn("##contribution", ImGuiTableColumnFlags_WidthStretch, 0.7f);
            const char* credits[][2] = {
                {"ShortFuse", endfield::localization::Translate("RenoDX")},
                {"RankFTW", endfield::localization::Translate("ReLimiter")},
                {"EightySixK", endfield::localization::Translate("Original FPS Unlocker and Graphical Enhancement Tool")},
            };
            for (const auto& credit : credits) {
              ImGui::TableNextRow();
              ImGui::TableNextColumn();
              ImGui::TextWrapped("%s", credit[0]);
              ImGui::TableNextColumn();
              ImGui::TextWrapped("%s", credit[1]);
            }
            ImGui::EndTable();
          }
          ImGui::Spacing();
          ImGui::TextWrapped("%s", endfield::localization::Translate("If you like my work, you can support me here:"));
          ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(ImGui::GetFontSize(), ImGui::GetFontSize() * 0.4f));
          if (ImGui::Button(endfield::localization::Label("ItsaRat on Ko-fi###Support on Ko-fi").c_str())) {
            ShellExecuteW(nullptr, L"open", L"https://ko-fi.com/itsarat", nullptr, nullptr, SW_SHOWNORMAL);
          }
          ImGui::PopStyleVar();
          ImGui::SetItemTooltip("%s", "https://ko-fi.com/itsarat");
          ImGui::Spacing();
          ImGui::Separator();
          ImGui::Spacing();
          ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
          ImGui::TextWrapped(endfield::localization::Translate("Version %s"), endfield::localization::Message(endfield::runtime_status::LoadedVersion(endfield::runtime_status::addon_module)).c_str());
          ImGui::PopStyleColor();
          ImGui::Unindent(ImGui::GetStyle().FramePadding.x);
          ImGui::Spacing();
          ImGui::PopID();
          return false;
        },
    },
};

void OnOverlay(reshade::api::effect_runtime* runtime) {
  const auto renderer_scope = ObserveRenderer(runtime->get_device()->get_api(), true);
  overlay_device = runtime->get_device();

  frame_generation_available = endfield::compatibility::SettingAvailable("FrameGenerationFPSLimit");
  ssr_override_available = HasSsrBaseAddon(runtime->get_device()->get_api());

  ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase);
  endfield::menu::Draw(settings);
  ImGui::PopFont();
  overlay_device = nullptr;
}

void OnPresent(
    reshade::api::command_queue* queue,
    reshade::api::swapchain* swapchain,
    const reshade::api::rect*,
    const reshade::api::rect*,
    uint32_t,
    const reshade::api::rect*) {
  const auto renderer_scope = ObserveRenderer(swapchain == nullptr ? reshade::api::device_api{} : swapchain->get_device()->get_api(), swapchain != nullptr);
  if (!features_initialized.load()) return;
  if (endfield::hook_recovery::requested.exchange(false)) endfield::hook_recovery::Retry();
  endfield::performance_capture::Poll(swapchain, endfield::tracker::kGroups);
  const endfield::performance_capture::Measure present_timing(endfield::performance_capture::Job::Present);
  {
    const endfield::performance_capture::Measure timing(endfield::performance_capture::Job::Settings);
    static std::vector<renodx::utils::settings::Setting*> paused_settings;
    for (auto* setting : settings) {
      if (!setting->binding) continue;
      const auto paused = std::find(paused_settings.begin(), paused_settings.end(), setting);
      if (endfield::compatibility::StopSetting(setting->key)) {
        if (paused == paused_settings.end()) paused_settings.push_back(setting);
        *setting->binding = 0.f;
      } else if (paused != paused_settings.end()) {
        // Restore the user's in-memory selection without writing ReShade.ini.
        setting->Write();
        paused_settings.erase(paused);
      }
    }
    if (!endfield::compatibility::Allowed(endfield::compatibility::Feature::Ssr)) {
      endfield::enhancer::ssr_resolution = 0.f;
      endfield::enhancer::ssr_full_depth = 0.f;
    }
    if (!endfield::compatibility::Allowed(endfield::compatibility::Feature::Camera)) {
      endfield::camera::detail::freecam::requested.store(false);
      endfield::uncensor::force_body_visible.store(false);
    }
    UpdateFpsLimitFormat(fps_limit_setting);
    UpdateFpsLimitFormat(frame_generation_fps_limit_setting);
    UpdateFpsLimitFormat(background_fps_limit_setting);
    dof_near_setting->format = dof_near_setting->GetValue() == 0.f ? "Off" : "%.1f";
    dof_far_setting->format = dof_far_setting->GetValue() == 0.f ? "Off" : "%.1f";
  }
  HWND window = swapchain == nullptr ? nullptr : static_cast<HWND>(swapchain->get_hwnd());

  {
    const endfield::performance_capture::Measure timing(endfield::performance_capture::Job::Core);
    endfield::puzzle_phase_transition::OnPresent();
    const float requested_ssr = endfield::enhancer::ssr_resolution;
    const float requested_depth = endfield::enhancer::ssr_full_depth;
    if (endfield::ssr_resolve::failed.load()) {
      endfield::enhancer::ssr_resolution = endfield::enhancer::ssr_full_depth = 0.f;
    }
    endfield::enhancer::OnPresent(swapchain == nullptr ? nullptr : swapchain->get_device());
    endfield::enhancer::ssr_resolution = requested_ssr;
    endfield::enhancer::ssr_full_depth = requested_depth;
  }
  {
    const endfield::performance_capture::Measure timing(endfield::performance_capture::Job::Camera);
    endfield::uncensor::OnPresent();
    endfield::camera_saves::Poll();
    endfield::camera::OnPresent();
  }
  {
    const endfield::performance_capture::Measure timing(endfield::performance_capture::Job::Visibility);
    endfield::ui_visibility::OnPresent();
  }
  {
    const endfield::performance_capture::Measure timing(endfield::performance_capture::Job::Ssr);
    endfield::ssr_resolve::OnPresent(
        swapchain == nullptr ? nullptr : swapchain->get_device(),
        swapchain != nullptr && (swapchain->get_device()->get_api() == reshade::api::device_api::vulkan
            || swapchain->get_device()->get_api() == reshade::api::device_api::d3d11)
            && endfield::enhancer::ssr_resolution == 1.f
            && !endfield::enhancer::detail::ssr_resolution_failed.load() && !endfield::ssr_resolve::failed.load(),
        swapchain != nullptr && (swapchain->get_device()->get_api() == reshade::api::device_api::vulkan
            || swapchain->get_device()->get_api() == reshade::api::device_api::d3d11)
            && endfield::enhancer::ssr_resolution == 1.f
            && !endfield::enhancer::detail::ssr_resolution_failed.load() && !endfield::ssr_resolve::failed.load()
            && endfield::ssr_resolve::improved_override_setting == 1.f
            && swapchain != nullptr
            && HasSsrBaseAddon(swapchain->get_device()->get_api()),
        queue, endfield::enhancer::detail::ssr_resolution_hook_installed);
  }
  {
    const endfield::performance_capture::Measure timing(endfield::performance_capture::Job::World);
    if (endfield::lod::requested.exchange(endfield::lod::force_highest_geometry_lod >= .5f)
        != (endfield::lod::force_highest_geometry_lod >= .5f)) {
      endfield::lod::detail::force_lod_dirty.store(true);
    }
    endfield::npc_distance::OnPresent();
    endfield::npc_offcamera::OnPresent();
    endfield::npc_loading::OnPresent();
    endfield::world_distance::OnPresent();
  }

  uint32_t delay = limiter_resume_delay.load(std::memory_order_relaxed);
  if (delay != 0) {
    limiter_resume_delay.compare_exchange_weak(
        delay, delay - 1, std::memory_order_relaxed);
    renodx::utils::swapchain::fps_limit = 0.f;
    return;
  }

  renodx::utils::swapchain::fps_limit =
      endfield::enhancer::GetActiveFpsLimit(
          window == nullptr || GetForegroundWindow() == window);
  if (renodx::utils::swapchain::fps_limit > 0.f)
    renodx::utils::swapchain::internal::OnPresent(queue, swapchain, nullptr, nullptr, 0, nullptr);
}

}  // namespace

extern "C" __declspec(dllexport) const char* const NAME =
    "RenoDX: Arknights Endfield Enhancer";
extern "C" __declspec(dllexport) const char* const AUTHOR =
    "ItsaRat";
extern "C" __declspec(dllexport) const char* const DESCRIPTION =
    "FPS, SSR, DoF, GTAO, LOD, camera, and visibility improvements for Arknights: Endfield";

BOOL APIENTRY DllMain(HMODULE h_module, DWORD reason, LPVOID) {
  if (reason == DLL_THREAD_ATTACH || reason == DLL_THREAD_DETACH) return TRUE;
  if (!IsEndfieldProcess()) return TRUE;

  switch (reason) {
    case DLL_PROCESS_ATTACH:
      endfield::native_hooks::log = [](const char* message) { reshade::log::message(reshade::log::level::error, message); };
      endfield::runtime_status::addon_module = h_module;
      endfield::compatibility::log = [](const char* message) { reshade::log::message(reshade::log::level::warning, message); };
      if (!reshade::register_addon(h_module)) return FALSE;
      for (size_t i = 0; i < endfield::shared_facilities::hide.size(); ++i) {
        constexpr const char* keys[] = {"TravelPoles", "Battle", "Signs", "DepositBeacons"};
        constexpr const char* labels[] = {"Hide Shared Travel Poles", "Hide Shared Battle Facilities",
                                          "Hide Shared Signs", "Hide Shared Stash"};
        settings.push_back(new renodx::utils::settings::Setting{
            .key = std::string("SharedFacilityHide") + keys[i],
            .binding = &endfield::shared_facilities::hide[i],
            .value_type = renodx::utils::settings::SettingValueType::INTEGER,
            .default_value = 0.f,
            .label = labels[i],
            .section = "Shared Facilities",
            .tooltip = i == 1 ? "Hides shared battle facilities and disables collision and new attacks." : "Hides this shared facility type and disables its collision.",
            .labels = {"Off", "On"},
            .tint = kSettingTint,
            .is_enabled = [] { return !endfield::shared_facilities::unavailable.load() && !endfield::ui_visibility::unavailable.load(); },
        });
      }
      settings.push_back(new renodx::utils::settings::Setting{
          .key = "SharedFacilityStatus",
          .value_type = renodx::utils::settings::SettingValueType::CUSTOM,
          .label = "Shared Facility Status",
          .section = "Shared Facilities",
          .on_draw = [] {
            if (endfield::shared_facilities::unavailable.load() || endfield::ui_visibility::unavailable.load()) {
              ImGui::TextWrapped("%s", endfield::localization::Translate("Shared facilities unavailable. See ReShade.log."));
            }
            return false;
          },
      });
      for (auto* setting : settings) {
        setting->is_global = true;
        auto enabled = setting->is_enabled;
        setting->is_enabled = [setting, enabled] {
          return endfield::compatibility::SettingAvailable(setting->key) && (!enabled || enabled());
        };
      }
      // Preserve explicitly saved legacy caps when introducing enable checkboxes.
      // A fresh configuration leaves all three checkboxes off.
      for (const char* key : {"FPSLimit", "FrameGenerationFPSLimit", "BackgroundFPSLimit"}) {
        float saved_limit = 0.f;
        float saved_enabled = 0.f;
        if (!reshade::get_config_value(nullptr, "endfield-enhancer", (std::string(key) + "Enabled").c_str(), saved_enabled)
            && reshade::get_config_value(nullptr, "endfield-enhancer", key, saved_limit)) {
          reshade::set_config_value(nullptr, "endfield-enhancer", (std::string(key) + "Enabled").c_str(), saved_limit > 0.f ? 1.f : 0.f);
        }
      }
      renodx::utils::settings::global_name = "endfield-enhancer";
      renodx::utils::settings::use_presets = false;
      renodx::utils::settings::overlay_title = "Endfield Enhancer";
      reshade::register_event<reshade::addon_event::create_device>(OnCreateDevice);
      reshade::register_event<reshade::addon_event::init_device>(OnInitDevice);
      reshade::register_event<reshade::addon_event::init_swapchain>(
          OnInitSwapchain);
      reshade::register_event<reshade::addon_event::destroy_swapchain>(
          OnDestroySwapchain);
      reshade::register_event<reshade::addon_event::present>(OnPresent);
      reshade::register_event<reshade::addon_event::reshade_overlay>(OnOverlayFrame);
      break;
    case DLL_PROCESS_DETACH:
      reshade::unregister_event<reshade::addon_event::present>(OnPresent);
      reshade::unregister_event<reshade::addon_event::reshade_overlay>(OnOverlayFrame);
      reshade::unregister_event<reshade::addon_event::destroy_swapchain>(
          OnDestroySwapchain);
      reshade::unregister_event<reshade::addon_event::init_swapchain>(
          OnInitSwapchain);
      reshade::unregister_event<reshade::addon_event::init_device>(OnInitDevice);
      reshade::unregister_event<reshade::addon_event::create_device>(OnCreateDevice);
      if (!features_initialized.load()) break;
      endfield::world_distance::Shutdown();
      endfield::npc_offcamera::Shutdown();
      endfield::npc_loading::Shutdown();
      endfield::npc_distance::Shutdown();
      endfield::lod::requested.store(false);
      endfield::ui_visibility::Shutdown();
      endfield::puzzle_phase_transition::Shutdown();
      endfield::camera::Shutdown();
      endfield::enhancer::Shutdown();
      endfield::uncensor::Shutdown();
      endfield::ssr_resolve::Use(reason);
      break;
  }

  if (reason == DLL_PROCESS_DETACH) {
    reshade::unregister_overlay(renodx::utils::settings::overlay_title.c_str(), OnOverlay);
  }
  renodx::utils::settings::Use(reason, &settings);
  if (reason == DLL_PROCESS_ATTACH) {
    reshade::unregister_overlay(
        renodx::utils::settings::overlay_title.c_str(),
        renodx::utils::settings::OnRegisterOverlay);
    reshade::register_overlay(renodx::utils::settings::overlay_title.c_str(), OnOverlay);
  }

  if (reason == DLL_PROCESS_DETACH) reshade::unregister_addon(h_module);
  return TRUE;
}

// Temporary versioned test bridge. Copies values; never exposes game pointers.
extern "C" __declspec(dllexport) bool EndfieldLensSnapshotV4(float* output, uint32_t count) {
  return endfield::camera::lens::Read(output, count);
}
