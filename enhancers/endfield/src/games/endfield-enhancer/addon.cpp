#define ImTextureID ImU64
#include <Windows.h>

#include <deps/imgui/imgui.h>
#include <shellapi.h>
#include <include/reshade.hpp>
#include "../../utils/settings.hpp"
#include "core/enhancer.hpp"
#include "core/runtime_status.hpp"
#include "graphics/ssr/ssr_resolve.hpp"
#include "input/shortcuts.hpp"
#include "ui/menu.hpp"
#include "ui/ui_visibility.hpp"
#include "world/lod.hpp"
#include "world/uncensor.hpp"

extern "C" __declspec(dllexport) const char* const NAME = "Endfield Enhancer";
extern "C" __declspec(dllexport) const char* DESCRIPTION = "Optional quality and visibility controls for Endfield 1.7. MinHook backend. Experimental.";

namespace {
using renodx::utils::settings::Setting;
using renodx::utils::settings::SettingValueType;
constexpr uint32_t kSettingTint = 0x5C8FEA;
reshade::api::device* overlay_device = nullptr;
renodx::utils::settings::Settings settings = {
    new Setting{
        .key = "DisableMouseSmoothing",
        .binding = &endfield::mouse_smoothing::disabled,
        .value_type = SettingValueType::INTEGER,
        .default_value = 0.f,
        .label = "Disable Mouse Smoothing",
        .section = "Camera",
        .tooltip = "Removes rotation tweening for mouse look during normal gameplay. Preserves camera follow, controller input and scripted camera transitions. Takes effect once any existing rotation tween finishes.",
        .labels = {"Off", "On"},
        .tint = kSettingTint,
        .is_enabled = [] { return !endfield::mouse_smoothing::unavailable.load() && !endfield::ui_visibility::unavailable.load(); },
    },
    new Setting{
        .value_type = SettingValueType::TEXT,
        .label = "Mouse smoothing override unavailable; see ReShade.log. Restart to retry.",
        .section = "Camera",
        .is_visible = [] { return endfield::mouse_smoothing::unavailable.load(); },
    },
    new Setting{
        .value_type = SettingValueType::CUSTOM,
        .label = "Mouse Smoothing Runtime",
        .section = "Camera",
        .on_draw = [] {
          const std::lock_guard lock(endfield::mouse_smoothing::status_mutex);
          ImGui::TextWrapped("%s", endfield::mouse_smoothing::status.c_str());
          ImGui::SetItemTooltip("Changed counts actual axis updates, not just an enabled toggle. Pending means an existing rotation tween was preserved. H is degrees; V is the game's vertical-value units. Vanilla blend 1 means that axis already reaches its target in one frame without the override. Counters reset when disabled.");
          return false;
        },
        .is_visible = [] { return endfield::mouse_smoothing::disabled >= .5f; },
    },
    endfield::shortcuts::Create("ShortcutHideUI", 0, "Toggle Hide UI", "UI Keybinds"),
    endfield::shortcuts::Create("ShortcutHideUID", 0, "Toggle Hide UID", "UI Keybinds"),
    endfield::shortcuts::Create("ShortcutHideLatencyBar", 0, "Toggle Hide Latency Bar", "UI Keybinds"),
    endfield::shortcuts::Create("ShortcutHidePing", 0, "Toggle Hide Ping", "UI Keybinds"),
    endfield::shortcuts::Create("ShortcutHideQuestLog", 0, "Toggle Hide Quest Log", "UI Keybinds"),
    endfield::shortcuts::Create("ShortcutHideMap", 0, "Toggle Hide Map", "UI Keybinds"),
    endfield::shortcuts::Create("ShortcutHideMapButtons", 0, "Toggle Hide Map Buttons", "UI Keybinds"),
    endfield::shortcuts::Create("ShortcutHideMenuButtons", 0, "Toggle Hide Menu Buttons", "UI Keybinds"),
    endfield::shortcuts::Create("ShortcutHideUtilityWheel", 0, "Toggle Hide Utility Wheel Button", "UI Keybinds"),
    endfield::shortcuts::Create("ShortcutHideLowEnergy", 0, "Toggle Hide Power Reserve Warning", "UI Keybinds"),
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
        .is_enabled = [] { return overlay_device && (overlay_device->get_api() == reshade::api::device_api::vulkan || overlay_device->get_api() == reshade::api::device_api::d3d11) && endfield::RendererAddon() != nullptr; },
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
        .key = "UiAutoHideControls",
        .value_type = renodx::utils::settings::SettingValueType::CUSTOM,
        .label = "HUD Visibility and Auto-Hide",
        .section = "UI Visibility",
        .tooltip = "Automatic rules apply while the element's manual Hide toggle is off.",
        .is_enabled = [] { return !endfield::ui_visibility::unavailable.load(); },
        .on_draw = [] { endfield::ui_visibility::DrawAutoHide(); return false; },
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
        .label = "LOD Override",
        .section = "Geometry",
        .tooltip = "Keeps geometry at its highest detail level. Can significantly increase VRAM usage and reduce performance.",
        .labels = {"Off", "On"},
        .tint = kSettingTint,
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
        .value_type = renodx::utils::settings::SettingValueType::CUSTOM,
        .label = "About Endfield Enhancer",
        .section = "About",
        .tooltip = "Credits, support and addon version.",
        .on_draw = [] {
          ImGui::PushID("enhancer_about");
          ImGui::Spacing();
          ImGui::TextWrapped("%s", endfield::localization::Translate("Endfield Enhancer by ItsTheSewerRat"));
          ImGui::Spacing();
          ImGui::SeparatorText(endfield::localization::Translate("Credits & thanks"));
          if (ImGui::BeginTable("credits", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg | ImGuiTableFlags_NoSavedSettings)) {
            ImGui::TableSetupColumn("Contributor", ImGuiTableColumnFlags_WidthStretch, 0.55f);
            ImGui::TableSetupColumn("Contribution", ImGuiTableColumnFlags_WidthStretch, 0.45f);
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
          ImGui::Separator();
          ImGui::Text("Enhancer Build: %s", endfield::runtime_status::LoadedVersion(endfield::runtime_status::addon_module).c_str());
          ImGui::TextWrapped("Built %s at %s", __DATE__, __TIME__);
          ImGui::Spacing();
          ImGui::PopID();
          return false;
        },
    },
    new Setting{
        .value_type = SettingValueType::CUSTOM,
        .label = "Community and support",
        .section = "Links",
        .tooltip = "Discord, GitHub, more mods and Ko-fi support.",
        .on_draw = [] {
          endfield::menu::DrawLink("Discord", "https://discord.com/invite/renodx", 0x5865F2, 3);
          ImGui::SameLine();
          endfield::menu::DrawLink("GitHub", "https://github.com/ItsTheSewerRat/RenoDX", 0x2B3137, 2);
          ImGui::SameLine();
          endfield::menu::DrawLink("More Mods", "https://github.com/clshortfuse/renodx/wiki/Mods", 0x2B3137, 1);
          endfield::menu::DrawLink("Ko-fi Rat", "https://ko-fi.com/itsarat", 0xFF5A16, 2);
          ImGui::SameLine();
          endfield::menu::DrawLink("Ko-fi ShortFuse", "https://ko-fi.com/shortfuse", 0xFF5A16, 1);
          ImGui::Spacing();
          return false;
        },
    },
    new Setting{
        .key = "SharedFacilityHideTravelPole",
        .binding = &endfield::shared_facilities::hide[0],
        .value_type = SettingValueType::INTEGER,
        .label = "Hide Shared Travel Poles",
        .section = "Shared Facilities",
        .tooltip = "Hides this shared facility type and disables its collision.",
        .labels = {"Off", "On"},
        .tint = kSettingTint,
        .is_enabled = [] { return !endfield::shared_facilities::unavailable.load() && !endfield::ui_visibility::unavailable.load(); },
    },

    new Setting{
        .key = "SharedFacilityHideBattle",
        .binding = &endfield::shared_facilities::hide[1],
        .value_type = SettingValueType::INTEGER,
        .label = "Hide Shared Battle Facilities",
        .section = "Shared Facilities",
        .tooltip = "Hides shared battle facilities and disables collision and new attacks.",
        .labels = {"Off", "On"},
        .tint = kSettingTint,
        .is_enabled = [] { return !endfield::shared_facilities::unavailable.load() && !endfield::ui_visibility::unavailable.load(); },
    },

    new Setting{
        .key = "SharedFacilityHideSign",
        .binding = &endfield::shared_facilities::hide[2],
        .value_type = SettingValueType::INTEGER,
        .label = "Hide Shared Signs",
        .section = "Shared Facilities",
        .tooltip = "Hides this shared facility type and disables its collision.",
        .labels = {"Off", "On"},
        .tint = kSettingTint,
        .is_enabled = [] { return !endfield::shared_facilities::unavailable.load() && !endfield::ui_visibility::unavailable.load(); },
    },

    new Setting{
        .key = "SharedFacilityHideDepositBeacon",
        .binding = &endfield::shared_facilities::hide[3],
        .value_type = SettingValueType::INTEGER,
        .label = "Hide Shared Stash",
        .section = "Shared Facilities",
        .tooltip = "Hides this shared facility type and disables its collision.",
        .labels = {"Off", "On"},
        .tint = kSettingTint,
        .is_enabled = [] { return !endfield::shared_facilities::unavailable.load() && !endfield::ui_visibility::unavailable.load(); },
    },

    new renodx::utils::settings::Setting{
        .value_type = renodx::utils::settings::SettingValueType::TEXT,
        .label = "Override unavailable; base shaders retained. See ReShade.log for the cause.",
        .section = "Screen Space Reflections",
        .tint = 0xE6AD45,
        .is_visible = [] { return endfield::ssr_resolve::improved_override_setting == 1.f && endfield::ssr_resolve::override_failed.load(); },
    },
    new renodx::utils::settings::Setting{
        .value_type = renodx::utils::settings::SettingValueType::TEXT,
        .label = "Uncensor unavailable for this game build or another camera patch is active.",
        .section = "Uncensor",
        .is_visible = []() { return endfield::uncensor::unavailable; },
    },
};

void OnOverlay(reshade::api::effect_runtime* runtime) {
  overlay_device = runtime->get_device();
  const endfield::compatibility::RendererScope renderer(overlay_device->get_api() == reshade::api::device_api::vulkan ? 2 : 1);
  ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase);
  endfield::menu::Draw(settings);
  ImGui::PopFont();
  overlay_device = nullptr;
}

void OnShortcuts(reshade::api::effect_runtime* runtime) {
  // Feature availability checks need the runtime device even with the menu closed.
  overlay_device = runtime->get_device();
  const endfield::compatibility::RendererScope renderer(overlay_device->get_api() == reshade::api::device_api::vulkan ? 2 : 1);
  endfield::shortcuts::OnFrame(runtime);
  overlay_device = nullptr;
}

void OnPresent(reshade::api::command_queue* queue, reshade::api::swapchain*, const reshade::api::rect*,
               const reshade::api::rect*, uint32_t, const reshade::api::rect*) {
  // Auxiliary D3D12 devices must not tear down the game's active SSR state.
  if (queue->get_device()->get_api() != reshade::api::device_api::vulkan
      && queue->get_device()->get_api() != reshade::api::device_api::d3d11) return;
  const endfield::compatibility::RendererScope renderer(queue->get_device()->get_api() == reshade::api::device_api::vulkan ? 2 : 1, true);
  const bool ssr_requested = endfield::enhancer::ssr_resolution >= .5f;
  if (endfield::ssr_resolve::failed.load()) {
    endfield::enhancer::ssr_resolution = 0;
  }
  endfield::enhancer::ssr_full_depth = endfield::enhancer::ssr_resolution;
  endfield::enhancer::OnPresent(queue->get_device());
  endfield::ssr_resolve::OnPresent(queue->get_device(), endfield::enhancer::ssr_resolution >= .5f, endfield::ssr_resolve::improved_override_setting >= .5f, queue, endfield::enhancer::detail::ssr_resolution_hook_installed);
  endfield::enhancer::ssr_resolution = ssr_requested ? 1.f : 0.f;
  if (endfield::lod::requested.exchange(endfield::lod::force_highest_geometry_lod >= .5f)
      != (endfield::lod::force_highest_geometry_lod >= .5f)) {
    endfield::lod::detail::force_lod_dirty.store(true);
  }
  endfield::uncensor::OnPresent();
  endfield::mouse_smoothing::requested.store(endfield::mouse_smoothing::disabled >= .5f && !endfield::mouse_smoothing::unavailable.load());
  endfield::ui_visibility::OnPresent();
}

void OnDestroySwapchain(reshade::api::swapchain*, bool) { endfield::lod::OnRendererReset(); }
}  // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
  if (reason == DLL_PROCESS_ATTACH) {
    if (!reshade::register_addon(module)) return FALSE;
    endfield::native_hooks::log = [](const char* message) { reshade::log::message(reshade::log::level::error, message); };
    endfield::compatibility::log = [](const char* message) { reshade::log::message(reshade::log::level::warning, message); };
    // Retain the saved-settings section used before the product rename.
    renodx::utils::settings::global_name = "endfield-enhancer-mini";
    renodx::utils::settings::overlay_title = "Endfield Enhancer";
    renodx::utils::settings::use_presets = false;
    renodx::utils::settings::settings = &settings;
    endfield::ui_visibility::InitializeShortcuts();
    endfield::shortcuts::InitializeFeatureBindings();
    endfield::runtime_status::addon_module = module;
    renodx::utils::settings::Use(reason, &settings);
    reshade::unregister_overlay(renodx::utils::settings::overlay_title.c_str(), renodx::utils::settings::OnRegisterOverlay);
    reshade::register_overlay(renodx::utils::settings::overlay_title.c_str(), OnOverlay);
    if (endfield::enhancer::ssr_resolution >= .5f) endfield::ssr_resolve::Use(reason);
    reshade::register_event<reshade::addon_event::reshade_overlay>(OnShortcuts);
    reshade::register_event<reshade::addon_event::present>(OnPresent);
    reshade::register_event<reshade::addon_event::destroy_swapchain>(OnDestroySwapchain);
  } else if (reason == DLL_PROCESS_DETACH) {
    reshade::unregister_overlay(renodx::utils::settings::overlay_title.c_str(), OnOverlay);
    reshade::unregister_event<reshade::addon_event::reshade_overlay>(OnShortcuts);
    reshade::unregister_event<reshade::addon_event::present>(OnPresent);
    reshade::unregister_event<reshade::addon_event::destroy_swapchain>(OnDestroySwapchain);
    endfield::ui_visibility::Shutdown();
    endfield::uncensor::Shutdown();
    endfield::enhancer::Shutdown();
    endfield::ssr_resolve::Use(reason);
    renodx::utils::settings::Use(reason, &settings);
    reshade::unregister_addon(module);
  }
  return TRUE;
}
