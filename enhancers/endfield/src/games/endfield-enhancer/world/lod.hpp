#pragma once

#include "../core/enhancer.hpp"

namespace endfield::lod {
inline float force_highest_geometry_lod = 0.f;
inline std::atomic_bool requested = false;
inline std::atomic_bool renderer_reset = false;

namespace detail {
using namespace endfield::enhancer::detail;

using FieldStaticGetValue = void (*)(void*, void*);
using ObjectGetClass = Il2CppClass (*)(void*);

inline FieldStaticGetValue field_static_get_value = nullptr;
inline ObjectGetClass object_get_class = nullptr;

inline Il2CppMethod get_maximum_lod_level = nullptr;
inline Il2CppMethod set_maximum_lod_level = nullptr;
inline void* current_pipeline_field = nullptr;

inline bool api_ready = false;
inline std::atomic_bool force_lod_dirty = false;
inline bool maximum_lod_captured = false;
inline std::atomic_bool force_lod0_applied = false;
inline int original_maximum_lod = 0;
inline float observed_force_highest_geometry_lod = 0.f;
inline void* pipeline_object = nullptr;
inline ULONGLONG next_check = 0;
inline const char* last_failure = nullptr;

inline bool Fail(const char* reason) {
  if (!last_failure || std::strcmp(last_failure, reason)) {
    Log(reshade::log::level::warning, (std::string("Endfield LOD: ") + reason).c_str());
  }
  last_failure = reason;
  return false;
}

inline bool InvokeVoid(Il2CppMethod method, void* object) {
  if (method == nullptr) return false;
  void* exception = nullptr;
  runtime_invoke(method, object, nullptr, &exception);
  return exception == nullptr;
}

inline bool ResolveApi() {
  if (api_ready) return AttachThread() || Fail("IL2CPP thread attachment failed; retrying.");
  if (!compatibility::Require(compatibility::Feature::Lod)) return false;
  if (!endfield::enhancer::detail::ResolveApi()) return Fail("IL2CPP API is not ready; retrying.");

  HMODULE game_assembly = GetModuleHandleW(L"GameAssembly.dll");
  if (game_assembly == nullptr
      || !ResolveExport(
          game_assembly,
          "il2cpp_field_static_get_value",
          &field_static_get_value)
      || !ResolveExport(
          game_assembly, "il2cpp_object_get_class", &object_get_class)) {
    return Fail("Required IL2CPP exports are unavailable; retrying.");
  }

  Il2CppImage core = FindImage("UnityEngine.CoreModule");
  if (core == nullptr) return Fail("UnityEngine.CoreModule is unavailable; retrying.");

  get_maximum_lod_level = FindMethod(
      core, "UnityEngine", "QualitySettings", "get_maximumLODLevel", 0);
  set_maximum_lod_level = FindMethod(
      core, "UnityEngine", "QualitySettings", "set_maximumLODLevel", 1);

  Il2CppClass pipeline_manager = class_from_name(
      core, "UnityEngine.Rendering", "RenderPipelineManager");
  current_pipeline_field =
      pipeline_manager == nullptr
          ? nullptr
          : class_get_field_from_name(pipeline_manager, "s_currentPipeline");

  api_ready = get_maximum_lod_level != nullptr
              && set_maximum_lod_level != nullptr
              && current_pipeline_field != nullptr;
  if (!api_ready) return Fail("QualitySettings or current pipeline metadata is unavailable; retrying.");
  return AttachThread() || Fail("IL2CPP thread attachment failed; retrying.");
}

inline bool ApplyForceHighestGeometryLod() {
  const bool enabled = requested.load();
  if (!enabled && !maximum_lod_captured && !force_lod0_applied) return true;
  void* current_pipeline = nullptr;
  field_static_get_value(current_pipeline_field, &current_pipeline);
  if (enabled && !current_pipeline) return Fail("Render pipeline is not ready; retrying.");
  if (!enabled && force_lod0_applied && !current_pipeline) return Fail("Render pipeline is unavailable; cleanup pending.");
  if (pipeline_object != current_pipeline) {
    force_lod0_applied = false;
  }
  pipeline_object = current_pipeline;

  Il2CppMethod toggle = nullptr;
  if (enabled || force_lod0_applied) {
    const auto pipeline_class = object_get_class(current_pipeline);
    toggle = pipeline_class ? class_get_method_from_name(
                                  pipeline_class, enabled ? "EnableForceLOD0" : "DisableForceLOD0", 0)
                            : nullptr;
    if (!toggle) return Fail(enabled ? "EnableForceLOD0 is unavailable; retrying." : "DisableForceLOD0 is unavailable; cleanup pending.");
  }
  int current_level = 0;
  if (!ReadInt(get_maximum_lod_level, &current_level)) return Fail("Reading maximumLODLevel failed; retrying.");
  if (enabled) {
    if (!maximum_lod_captured) {
      original_maximum_lod = current_level;
      maximum_lod_captured = true;
    }
    if (current_level != 0 && !WriteInt(set_maximum_lod_level, 0)) return Fail("Setting maximumLODLevel failed; retrying.");
    // The game's art-tag settings refresh resets the HG biases on the same
    // pipeline. Reassert on the existing one-second LuaManager tick, including
    // when maximumLODLevel is still zero. The applied flag tracks restoration
    // ownership, not the current native culling state.
    if (!InvokeVoid(toggle, current_pipeline)) return Fail("EnableForceLOD0 call failed; retrying.");
    if (!force_lod0_applied || last_failure) {
      Log(reshade::log::level::info, "Endfield LOD: override applied.");
    }
    force_lod0_applied = true;
  } else {
    if (force_lod0_applied && !InvokeVoid(toggle, current_pipeline)) return Fail("DisableForceLOD0 call failed; cleanup pending.");
    force_lod0_applied = false;
    if (maximum_lod_captured && current_level == 0 && original_maximum_lod != 0
        && !WriteInt(set_maximum_lod_level, original_maximum_lod)) return Fail("Restoring maximumLODLevel failed; cleanup pending.");
    maximum_lod_captured = false;
    pipeline_object = nullptr;
    Log(reshade::log::level::info, "Endfield LOD: override restored.");
  }
  last_failure = nullptr;
  return true;
}
}  // namespace detail

inline void OnRendererReset() { renderer_reset.store(true); }

inline void OnPresent() {
  using namespace detail;

  if (renderer_reset.exchange(false)) {
    if (requested.load()) force_lod0_applied = false;
    next_check = 0;
  }
  if (observed_force_highest_geometry_lod != static_cast<float>(requested.load())) {
    observed_force_highest_geometry_lod = static_cast<float>(requested.load());
    next_check = 0;
  }
  if (!requested.load() && !maximum_lod_captured && !force_lod0_applied) {
    force_lod_dirty = false;
    return;
  }
  if (GetTickCount64() < next_check) return;
  next_check = GetTickCount64() + 1000;
  force_lod_dirty = true;
  if (ResolveApi() && ApplyForceHighestGeometryLod()) {
    force_lod_dirty = false;
    if (requested.load()) {
      compatibility::Activated(compatibility::Feature::Lod, true);
    }
  }
}

inline void Shutdown() {
  using namespace detail;

  requested.store(false);
  if (api_ready && AttachThread()) ApplyForceHighestGeometryLod();
}
}  // namespace endfield::lod
