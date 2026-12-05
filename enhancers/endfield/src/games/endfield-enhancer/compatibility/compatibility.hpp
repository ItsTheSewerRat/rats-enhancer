#pragma once

#include <atomic>
#include <cstdio>
#include <mutex>
#include <string_view>
#include "./compatibility_image.hpp"

namespace endfield::compatibility {

enum class Feature : size_t {
  Fps,
  FrameGeneration,
  Graphics,
  Lod,
  Ssr,
  ImprovedSsr,
  Camera,
  Mesh,
  Ui,
  Facilities,
  FacilityCombat,
  NpcDistance,
  NpcLoading,
  World,
  OffCamera,
  Uncensor,
  LuaBridge,
  Tracker,
  UtilityWheel,
  FieldPlayer,
  PuzzlePhaseTransition,
  Count
};
enum Requirement : uint32_t {
  Game = 1,
  Unity = 2,
  Vulkan = 4,
  RendererAddon = 8,
  Bridge = 16,
  Streamline = 32
};
enum class Stage { Unchecked,
                   Waiting,
                   Validated,
                   Active,
                   Incompatible,
                   Failed };
struct Contract {
  const char* name;
  uint32_t requirements;
  std::string_view settings;
  std::string_view stop_settings;
  Feature dependency = Feature::Count;
};
// Single integration point: declare only actual requirements. Interface/layout
// checks stay with the feature and report through Validate; native contracts
// are generated from reviewed function ranges, independent of store packaging.
inline constexpr Contract contracts[] = {
    {"FPS unlock", Game, "FPSUnlock", "FPSUnlock"},
    {"Frame generation detection", Vulkan | Streamline, "FrameGenerationFPSLimit*", ""},
    {"GTAO / depth of field", Game | Unity, "FullResolutionGTAO|FullResolutionDoF|ForceDoF|DoF*", "FullResolutionGTAO|FullResolutionDoF|ForceDoF"},
    {"Geometry LOD", Game, "ForceHighestGeometryLOD", "ForceHighestGeometryLOD"},
    {"Native SSR", Unity, "SSRResolution|ImprovedSSROverride", "SSRResolution"},
    {"Improved SSR", Unity | RendererAddon, "ImprovedSSROverride", "ImprovedSSROverride"},
    {"Camera", Game | Unity, "Camera*", "CameraFirstPerson"},
    {"Camera mesh", Game | Unity, "CameraMeshHeadHiding|CameraFillNeckHole", "CameraMeshHeadHiding|CameraFillNeckHole"},
    {"UI visibility", Game | Unity, "UiAutoHide*|HideUI|HideUID|HideLatencyBar|HidePing|HideQuestLog|HideMap|HideMapButtons|HideMenuButtons|HideUtilityWheel|HideLowEnergy", "HideUI|HideUID|HideLatencyBar|HidePing|HideQuestLog|HideMap|HideMapButtons|HideMenuButtons|HideUtilityWheel|HideLowEnergy", Feature::LuaBridge},
    {"Shared facilities", Game, "SharedFacilityHide*", "SharedFacilityHide*", Feature::LuaBridge},
    {"Shared battle facilities", Game, "SharedFacilityHideBattle", "SharedFacilityHideBattle", Feature::Facilities},
    {"NPC distance", Game, "NPCModel*|AmbientNPCModel*", "NPCModelLimitOverride|NPCModelDistanceOverride|AmbientNPCModelDistanceOverride"},
    {"NPC loading", Game, "NPCCameraCulling|NPCCulling*|NPCLoadingOverride|NPCCreate*|NPCRetentionBonus", "NPCCameraCulling|NPCLoadingOverride"},
    {"World distance", Game, "EnemyLoadDistance*|InteractiveLoadDistance*", "EnemyLoadDistanceOverride|InteractiveLoadDistanceOverride"},
    {"Off-camera NPCs", Game | Unity, "NPCOffCamera*|NPCReloadOrder", "NPCOffCameraUnload|NPCOffCameraOrdinary"},
    {"Uncensor", Game, "Uncensor", "Uncensor"},
    {"Lua bridge", Game, "", ""},
    {"Activity Record", Game | Unity, "ActivityTracker*", "ActivityTrackerEnabled", Feature::LuaBridge},
    {"Utility wheel management", Game | Unity, "UtilityWheelEnabled", "UtilityWheelEnabled", Feature::LuaBridge},
    {"Field Player MK-I", Game | Unity, "FieldPlayer*|ShortcutFieldPlayerHidden", "FieldPlayerEnabled", Feature::LuaBridge},
    {"Puzzle Phase Transition", Game, "SkipPuzzleRevealCamera", "SkipPuzzleRevealCamera"},
};
static_assert(std::size(contracts) == static_cast<size_t>(Feature::Count));
static_assert([] {
  for (size_t i = 0; i < std::size(contracts); ++i) {
    auto dependency = contracts[i].dependency;
    for (size_t depth = 0; dependency != Feature::Count; ++depth) {
      if (static_cast<size_t>(dependency) >= std::size(contracts) || depth >= std::size(contracts)) return false;
      dependency = contracts[static_cast<size_t>(dependency)].dependency;
    }
  }
  return true;
}(),
              "Feature dependencies must be valid and acyclic");

struct Environment {
  bool game = false, unity = false, vulkan = false, dx11 = false;
  bool vulkan_addon = false, dx11_addon = false, bridge = false, streamline = false;
};
inline std::atomic_uint32_t renderer = 0;  // 0 unknown, 1 DX11, 2 Vulkan
inline thread_local int callback_renderer = -1;

// Device creation may be nested or run on a helper thread. Its renderer only
// applies to that callback; only presentation publishes the fallback renderer.
class RendererScope {
  int previous;

 public:
  explicit RendererScope(uint32_t value, bool presenting = false) : previous(callback_renderer) {
    callback_renderer = static_cast<int>(value);
    if (presenting) renderer.store(value);
  }
  ~RendererScope() { callback_renderer = previous; }
  RendererScope(const RendererScope&) = delete;
  RendererScope& operator=(const RendererScope&) = delete;
};

inline Environment Observe() {
  const auto active_renderer = callback_renderer >= 0 ? static_cast<uint32_t>(callback_renderer) : renderer.load();
  return {GetModuleHandleW(L"GameAssembly.dll") != nullptr, GetModuleHandleW(L"UnityPlayer.dll") != nullptr,
          active_renderer == 2, active_renderer == 1,
          GetModuleHandleW(L"renodx-endfield.addon64") != nullptr, GetModuleHandleW(L"renodx-endfield-dx11.addon64") != nullptr,
          GetModuleHandleW(L"vulkan-1.dll") != nullptr && GetProcAddress(GetModuleHandleW(L"vulkan-1.dll"), "RenoDXEndfieldVulkanBridgeStatusV1") != nullptr,
          GetModuleHandleW(L"sl.interposer.dll") != nullptr};
}
inline const char* Missing(Feature feature, const Environment& env, bool before_device = false) {
  const auto dependency = contracts[static_cast<size_t>(feature)].dependency;
  if (dependency != Feature::Count)
    if (const auto* reason = Missing(dependency, env, before_device)) return reason;
  const auto requirements = contracts[static_cast<size_t>(feature)].requirements;
  if ((requirements & Game) && !env.game) return "Waiting for GameAssembly.dll";
  if ((requirements & Unity) && !env.unity) return "Waiting for UnityPlayer.dll";
  if ((requirements & Vulkan) && !env.vulkan) return "Requires Vulkan";
  if ((requirements & RendererAddon)
      && !(env.vulkan ? env.vulkan_addon : env.dx11 && (env.vulkan_addon || env.dx11_addon))) return "Requires the RenoDX addon for the active renderer";
  if ((requirements & Bridge) && !env.bridge) return "Requires the enhancer Vulkan loader bridge; restart after installing it";
  if ((requirements & Streamline) && !env.streamline && !before_device) return "Waiting for Streamline";
  return nullptr;
}

struct Result {
  Stage stage = Stage::Unchecked;
  const char* reason = "Not checked";
};
inline std::mutex mutex;
inline std::array<Result, std::size(contracts)> results;
inline std::array<std::atomic_bool, std::size(contracts)> revoked{};
inline void (*log)(const char*) = nullptr;

inline void Set(Feature feature, Stage stage, const char* reason) {
  const std::lock_guard lock(mutex);
  if (revoked[static_cast<size_t>(feature)].load(std::memory_order_acquire)
      && (stage == Stage::Unchecked || stage == Stage::Waiting || stage == Stage::Validated || stage == Stage::Active)) return;
  auto& result = results[static_cast<size_t>(feature)];
  if (result.stage == stage && result.reason == reason) return;
  result = {stage, reason};
  if (log && (stage == Stage::Incompatible || stage == Stage::Failed)) {
    char message[384];
    std::snprintf(message, sizeof(message), "Endfield compatibility: %s: %s", contracts[static_cast<size_t>(feature)].name, reason);
    log(message);
  }
}
inline bool Allowed(Feature feature) {
  if (revoked[static_cast<size_t>(feature)].load(std::memory_order_acquire)) return false;
  const auto dependency = contracts[static_cast<size_t>(feature)].dependency;
  if (dependency != Feature::Count && !Allowed(dependency)) return false;
  return true;
}
inline Result Read(Feature feature) {
  const auto dependency = contracts[static_cast<size_t>(feature)].dependency;
  if (dependency != Feature::Count && !Allowed(dependency)) return Read(dependency);
  const std::lock_guard lock(mutex);
  return results[static_cast<size_t>(feature)];
}
inline bool MatchesSetting(std::string_view key, std::string_view rules) {
  while (!rules.empty()) {
    const auto end = rules.find('|');
    const auto rule = rules.substr(0, end);
    if (!rule.empty() && (rule.back() == '*' ? key.starts_with(rule.substr(0, rule.size() - 1)) : key == rule)) return true;
    if (end == std::string_view::npos) break;
    rules.remove_prefix(end + 1);
  }
  return false;
}
inline bool SettingAvailable(std::string_view key) {
  // The recovery panel must remain interactive while its feature gates are closed.
  if (key == "RuntimeInformation") return true;
  const auto env = Observe();
  for (size_t i = 0; i < std::size(contracts); ++i)
    if (MatchesSetting(key, contracts[i].settings)
        && (!Allowed(static_cast<Feature>(i)) || Missing(static_cast<Feature>(i), env))) return false;
  return true;
}
inline bool StopSetting(std::string_view key) {
  for (size_t i = 0; i < std::size(contracts); ++i)
    if (!Allowed(static_cast<Feature>(i)) && MatchesSetting(key, contracts[i].stop_settings)) return true;
  return false;
}
inline bool Reject(Feature feature, const char* reason, Stage stage = Stage::Incompatible) {
  revoked[static_cast<size_t>(feature)].store(true, std::memory_order_release);
  Set(feature, stage, reason);
  return false;
}

// No timestamp allowlists, full-DLL allowlists, or hardcoded image sizes. The mapping
// is bounded before native contracts or local metadata validators may read it.
inline Image LoadedImage(HMODULE module) {
  if (!module) return {};
  MEMORY_BASIC_INFORMATION region{};
  if (VirtualQuery(module, &region, sizeof(region)) != sizeof(region)
      || region.AllocationBase != module || region.State != MEM_COMMIT
      || (region.Protect & (PAGE_NOACCESS | PAGE_GUARD)) || region.RegionSize < sizeof(IMAGE_DOS_HEADER)) return {};
  const auto* base = reinterpret_cast<const uint8_t*>(module);
  const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
  if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < sizeof(*dos)
      || size_t(dos->e_lfanew) > region.RegionSize
      || sizeof(IMAGE_NT_HEADERS64) > region.RegionSize - dos->e_lfanew) return {};
  const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
  if (nt->Signature != IMAGE_NT_SIGNATURE || !nt->OptionalHeader.SizeOfImage
      || nt->OptionalHeader.SizeOfImage > 0x80000000u) return {};
  if (size_t(dos->e_lfanew) + sizeof(*nt) + nt->FileHeader.NumberOfSections * sizeof(IMAGE_SECTION_HEADER) > region.RegionSize) return {};
  Image image{{base, nt->OptionalHeader.SizeOfImage}, reinterpret_cast<uintptr_t>(module)};
  return image.Header() ? image : Image{};
}

inline bool Require(Feature feature, const Environment& environment = Observe()) {
  if (!Allowed(feature)) return false;
  const auto dependency = contracts[static_cast<size_t>(feature)].dependency;
  if (dependency != Feature::Count && !Require(dependency, environment)) {
    Set(feature, Stage::Waiting, Read(dependency).reason);
    return false;
  }
  if (const auto* reason = Missing(feature, environment)) {
    Set(feature, Stage::Waiting, reason);
    return false;
  }
  if (Read(feature).stage != Stage::Active) Set(feature, Stage::Validated, "Ready to initialize");
  return true;
}

template <typename Validator>
bool Validate(Feature feature, Validator&& validator) {
  if (!Require(feature)) return false;
  return validator() || Reject(feature, "Required method, field, layout, or target contract did not match");
}
inline void Activated(Feature feature, bool success) {
  if (success)
    Set(feature, Stage::Active, "Initialized");
  else
    Reject(feature, "Feature installation failed", Stage::Failed);
}
// Validate the resolved address, not a historical RVA. No DLL hashing or scan.
inline bool ExecutableTarget(HMODULE module, const void* address) {
  const auto image = LoadedImage(module);
  const auto start = reinterpret_cast<uintptr_t>(image.bytes.data());
  const auto target = reinterpret_cast<uintptr_t>(address);
  if (!address || target < start || target - start > UINT32_MAX
      || !image.Executable(static_cast<uint32_t>(target - start), 1)) return false;
  MEMORY_BASIC_INFORMATION region{};
  return VirtualQuery(address, &region, sizeof(region)) == sizeof(region)
         && region.AllocationBase == module && region.State == MEM_COMMIT
         && !(region.Protect & (PAGE_NOACCESS | PAGE_GUARD))
         && (region.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY));
}
inline bool Target(Feature feature, HMODULE module, const void* address) {
  return ExecutableTarget(module, address)
         || Reject(feature, "Resolved method is outside executable module memory");
}

}  // namespace endfield::compatibility
