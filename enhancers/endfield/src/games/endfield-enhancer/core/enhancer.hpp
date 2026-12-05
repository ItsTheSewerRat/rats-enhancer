#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include <Windows.h>
#include <include/reshade.hpp>

#include "../compatibility/compatibility.hpp"
#include "../graphics/render_quality.hpp"
#include "../graphics/ssr/native_contracts.generated.hpp"
#include "../graphics/ssr/ssr_depth.hpp"
#include "./native_hooks.hpp"

namespace endfield::enhancer {
inline float gtao_resolution = 0.f;
inline float ssr_resolution = 0.f;
inline float ssr_full_depth = 0.f;
inline float dof_resolution = 0.f;

namespace detail {

using Il2CppDomain = void*;
using Il2CppAssembly = void*;
using Il2CppImage = void*;
using Il2CppClass = void*;
using Il2CppMethod = void*;

struct MethodInfo {
  void* method_pointer;
};

using DomainGet = Il2CppDomain (*)();
using ThreadAttach = void* (*)(Il2CppDomain);
using DomainGetAssemblies = Il2CppAssembly** (*)(Il2CppDomain, size_t*);
using AssemblyGetImage = Il2CppImage (*)(Il2CppAssembly);
using ImageGetName = const char* (*)(Il2CppImage);
using ClassFromName = Il2CppClass (*)(Il2CppImage, const char*, const char*);
using ClassGetMethodFromName = Il2CppMethod (*)(Il2CppClass, const char*, int);
using ClassGetFieldFromName = void* (*)(Il2CppClass, const char*);
using FieldGetOffset = size_t (*)(void*);
using RuntimeInvoke = void* (*)(Il2CppMethod, void*, void**, void**);
using ObjectUnbox = void* (*)(void*);
using RenderPath = void (*)(int64_t, void*, void*, void*, void*, void*);
using RenderSsr = void (*)(void*, void*, int32_t, void*, void*, bool);
using ResetSsr = void (*)(void*);

inline DomainGet domain_get = nullptr;
inline ThreadAttach thread_attach = nullptr;
inline DomainGetAssemblies domain_get_assemblies = nullptr;
inline AssemblyGetImage assembly_get_image = nullptr;
inline ImageGetName image_get_name = nullptr;
inline ClassFromName class_from_name = nullptr;
inline ClassGetMethodFromName class_get_method_from_name = nullptr;
inline ClassGetFieldFromName class_get_field_from_name = nullptr;
inline FieldGetOffset field_get_offset = nullptr;
inline RuntimeInvoke runtime_invoke = nullptr;
inline ObjectUnbox object_unbox = nullptr;

inline RenderPath render_path = nullptr;
inline RenderSsr render_ssr = nullptr;
inline ResetSsr reset_ssr = nullptr;

inline size_t render_params_gtao_offset = 0;
inline size_t gtao_width_offset = 0;
inline size_t gtao_height_offset = 0;

inline size_t before_culling_settings_offset = 0;
inline size_t dof_scale_adjust_offset = 0;
inline size_t render_params_dof_offset = 0;
inline size_t dof_scale_offset = 0;
inline bool dof_resolution_ready = false;
inline std::atomic_uint64_t ssr_resolution_state = 0;
struct SsrInstanceState {
  void* instance = nullptr;
  uint64_t resolution_state = 0;
};
inline std::array<SsrInstanceState, 64> ssr_instances = {};
inline size_t ssr_next_instance = 0;
inline SRWLOCK ssr_instances_lock = SRWLOCK_INIT;
inline std::atomic_bool ssr_resolution_failed = false;
inline std::atomic<float> dof_resolution_override = 0.f;
inline std::atomic_bool quality_access_failed = false;

inline std::atomic_bool shutting_down = false;
inline std::atomic_uint32_t gtao_resolution_multiplier = 1;

inline bool api_ready = false;
inline bool gtao_ready = false;
inline bool render_path_hook_installed = false;
inline void* render_path_entry = nullptr;
inline std::array<uint8_t, 16> render_path_patched{};
inline bool ssr_resolution_hook_installed = false;
inline bool ssr_depth_hooks_installed = false;
inline std::array<void*, 4> ssr_entries{};
inline std::array<std::array<uint8_t, 16>, 4> ssr_patched{};
inline uint32_t present_count = 0;
inline thread_local bool thread_attached = false;

inline void Log(reshade::log::level level, const char* message) {
  reshade::log::message(level, message);
}

template <typename T>
bool ResolveExport(HMODULE module, const char* name, T* target) {
  *target = reinterpret_cast<T>(GetProcAddress(module, name));
  return *target != nullptr;
}

inline bool AttachThread() {
  if (thread_attached) return true;
  if (domain_get == nullptr || thread_attach == nullptr) return false;
  Il2CppDomain domain = domain_get();
  if (domain == nullptr) return false;
  thread_attached = thread_attach(domain) != nullptr;
  return thread_attached;
}

inline bool ResolveApi() {
  if (api_ready) return AttachThread();

  HMODULE game_assembly = GetModuleHandleW(L"GameAssembly.dll");
  if (game_assembly == nullptr) return false;

  api_ready = ResolveExport(game_assembly, "il2cpp_domain_get", &domain_get)
              && ResolveExport(game_assembly, "il2cpp_thread_attach", &thread_attach)
              && ResolveExport(game_assembly, "il2cpp_domain_get_assemblies", &domain_get_assemblies)
              && ResolveExport(game_assembly, "il2cpp_assembly_get_image", &assembly_get_image)
              && ResolveExport(game_assembly, "il2cpp_image_get_name", &image_get_name)
              && ResolveExport(game_assembly, "il2cpp_class_from_name", &class_from_name)
              && ResolveExport(game_assembly, "il2cpp_class_get_method_from_name", &class_get_method_from_name)
              && ResolveExport(game_assembly, "il2cpp_class_get_field_from_name", &class_get_field_from_name)
              && ResolveExport(game_assembly, "il2cpp_field_get_offset", &field_get_offset)
              && ResolveExport(game_assembly, "il2cpp_runtime_invoke", &runtime_invoke)
              && ResolveExport(game_assembly, "il2cpp_object_unbox", &object_unbox);
  return api_ready && AttachThread();
}

inline Il2CppImage FindImage(const char* partial_name) {
  Il2CppDomain domain = domain_get();
  if (domain == nullptr) return nullptr;

  size_t count = 0;
  Il2CppAssembly** assemblies = domain_get_assemblies(domain, &count);
  if (assemblies == nullptr) return nullptr;

  Il2CppImage found = nullptr;
  for (size_t index = 0; index < count; ++index) {
    Il2CppImage image = assembly_get_image(assemblies[index]);
    const char* name = image == nullptr ? nullptr : image_get_name(image);
    if (!name) continue;
    const std::string_view requested(partial_name), actual(name);
    if (actual == requested || (actual.ends_with(".dll") && actual.substr(0, actual.size() - 4) == requested)) {
      if (found) return nullptr;
      found = image;
    }
  }
  return found;
}

inline Il2CppClass FindGraphicsClass(Il2CppImage image, const char* name) {
  Il2CppClass type = class_from_name(
      image, "UnityEngine.HyperGryphEngineCode", name);
  return type != nullptr ? type : class_from_name(image, "", name);
}

inline bool ResolveCppFieldOffset(
    Il2CppClass type,
    const char* primary_name,
    const char* fallback_name,
    size_t* offset) {
  constexpr size_t kObjectHeaderSize = 0x10;
  constexpr size_t kMaximumExpectedOffset = 0x10000;

  void* field = class_get_field_from_name(type, primary_name);
  if (field == nullptr && fallback_name != nullptr) {
    field = class_get_field_from_name(type, fallback_name);
  }
  if (field == nullptr) return false;

  const size_t metadata_offset = field_get_offset(field);
  if (metadata_offset < kObjectHeaderSize
      || metadata_offset >= kMaximumExpectedOffset) {
    return false;
  }

  *offset = metadata_offset - kObjectHeaderSize;
  return true;
}

inline void ResetSsrHistoryForResolution(void* self, uint64_t resolution_state) {
  AcquireSRWLockExclusive(&ssr_instances_lock);
  __try {
    SsrInstanceState* state = nullptr;
    for (auto& entry : ssr_instances) {
      if (entry.instance == self) {
        state = &entry;
        break;
      }
    }

    if (resolution_state >= 4
        && (state == nullptr || state->resolution_state != resolution_state)) {
      reset_ssr(self);
    }

    if (state == nullptr) {
      state = &ssr_instances[ssr_next_instance];
      ssr_next_instance = (ssr_next_instance + 1) % ssr_instances.size();
    }
    *state = {self, resolution_state};
  } __finally {
    ReleaseSRWLockExclusive(&ssr_instances_lock);
  }
}

inline void HookedRenderSsr(
    void* self, void* graph, int32_t pass, void* input, void* output, bool wetness) {
  RenderQualityOverrides quality;
  ssr_depth::Context depth_context = {graph, 0, 0};
  const auto* previous_depth_context = ssr_depth::active;
  const uint64_t resolution_state = ssr_resolution_state.load(std::memory_order_relaxed);
  bool prepare_resolution = false;
  if (!shutting_down.load(std::memory_order_relaxed)
      && compatibility::Allowed(compatibility::Feature::Ssr)
      && !ssr_resolution_failed.load(std::memory_order_relaxed)
      && input != nullptr && self != nullptr && reset_ssr != nullptr) {
    __try {
      auto* data = static_cast<uint8_t*>(input);
      const int32_t width = *reinterpret_cast<const int32_t*>(data + 0x04);
      const int32_t height = *reinterpret_cast<const int32_t*>(data + 0x08);
      if (data[0] != 0 && (wetness || data[3] == 0) && width > 0 && height > 0
          && width <= 16384 && height <= 16384) {
        if ((resolution_state & 1) != 0) {
          quality.Set<int32_t>(input, 0x14, 4);
        }
        depth_context.width = width;
        depth_context.height = height;
        prepare_resolution = true;
      }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
      ssr_resolution_failed.store(true, std::memory_order_relaxed);
      compatibility::Reject(compatibility::Feature::Ssr, "Native SSR input access failed", compatibility::Stage::Failed);
      quality.Restore();
      Log(reshade::log::level::error,
          "Endfield enhancer: native SSR input access failed; override disabled until restart.");
    }
  }

  __try {
    ssr_depth::active = prepare_resolution && (resolution_state & 2) != 0
                            ? &depth_context
                            : nullptr;
    if (prepare_resolution) ResetSsrHistoryForResolution(self, resolution_state);
    render_ssr(self, graph, pass, input, output, wetness);
  } __finally {
    if (!quality.Restore()) {
      ssr_resolution_failed.store(true, std::memory_order_relaxed);
      compatibility::Reject(compatibility::Feature::Ssr, "Native SSR restoration failed", compatibility::Stage::Failed);
      Log(reshade::log::level::error,
          "Endfield enhancer: native SSR input restoration failed; override disabled until restart.");
    }
    ssr_depth::active = previous_depth_context;
  }
}

inline bool UpdateSsrHooks(bool requested, bool depth_requested) {
  if (requested == ssr_resolution_hook_installed && depth_requested == ssr_depth_hooks_installed) return true;
  for (size_t i = 0; i < ssr_entries.size(); ++i)
    if ((i == 0 ? ssr_resolution_hook_installed : ssr_depth_hooks_installed)
        && std::memcmp(ssr_entries[i], ssr_patched[i].data(), ssr_patched[i].size())) return false;
  if (!native_hooks::Update("SSR hook selection", [&]() -> LONG {
        LONG result = NO_ERROR;
        if (requested != ssr_resolution_hook_installed)
          result = requested ? native_hooks::Attach(&render_ssr, HookedRenderSsr) : native_hooks::Detach(&render_ssr, HookedRenderSsr);
        if (result == NO_ERROR && depth_requested != ssr_depth_hooks_installed) {
          result = depth_requested ? native_hooks::Attach(&ssr_depth::build_pyramid, ssr_depth::HookedBuildPyramid) : native_hooks::Detach(&ssr_depth::build_pyramid, ssr_depth::HookedBuildPyramid);
          if (result == NO_ERROR) result = depth_requested ? native_hooks::Attach(&ssr_depth::register_full, ssr_depth::HookedRegisterFull) : native_hooks::Detach(&ssr_depth::register_full, ssr_depth::HookedRegisterFull);
          if (result == NO_ERROR) result = depth_requested ? native_hooks::Attach(&ssr_depth::register_low, ssr_depth::HookedRegisterLow) : native_hooks::Detach(&ssr_depth::register_low, ssr_depth::HookedRegisterLow);
        }
        return result;
      })) return false;
  ssr_resolution_hook_installed = requested;
  ssr_depth_hooks_installed = depth_requested;
  for (size_t i = 0; i < ssr_entries.size(); ++i)
    if (i == 0 ? requested : depth_requested) std::memcpy(ssr_patched[i].data(), ssr_entries[i], ssr_patched[i].size());
  return true;
}
inline bool InstallSsrResolutionHook() {
  if (ssr_resolution != 1.f && ssr_full_depth != 1.f) return false;
  if (!compatibility::Allowed(compatibility::Feature::Ssr) || ssr_resolution_failed.load()) return false;
  const auto module = GetModuleHandleW(L"UnityPlayer.dll");
  if (!module || !compatibility::Require(compatibility::Feature::Ssr)) return false;
  using namespace ssr_native;
  using native_resolver::FindUnique;
  if (!ssr_resolution_hook_installed) {
    render_ssr = reinterpret_cast<RenderSsr>(FindUnique(module, kRenderSsr));
    reset_ssr = reinterpret_cast<ResetSsr>(FindUnique(module, kResetSsr));
    if (!render_ssr || !reset_ssr || !FindUnique(module, kResetHistory)
        || !FindUnique(module, kRenderFullInput) || !FindUnique(module, kRenderLowInput)
        || !FindUnique(module, kRenderFullQuality) || !FindUnique(module, kRenderLowQuality)
        || !FindUnique(module, kRenderOutput))
      return compatibility::Reject(compatibility::Feature::Ssr, "SSR instruction contracts could not be resolved uniquely");
    ssr_entries[0] = reinterpret_cast<void*>(render_ssr);
  }
  const bool depth_requested = ssr_full_depth == 1.f;
  if (depth_requested && !ssr_depth_hooks_installed) {
    ssr_depth::build_pyramid = reinterpret_cast<ssr_depth::BuildPyramid>(FindUnique(module, kBuildPyramid));
    ssr_depth::register_full = reinterpret_cast<ssr_depth::RegisterRay>(FindUnique(module, kRegisterFull));
    ssr_depth::register_low = reinterpret_cast<ssr_depth::RegisterRay>(FindUnique(module, kRegisterLow));
    ssr_depth::add_read = reinterpret_cast<ssr_depth::AddRead>(FindUnique(module, kAddRead));
    if (!ssr_depth::build_pyramid || !ssr_depth::register_full || !ssr_depth::register_low || !ssr_depth::add_read
        || !FindUnique(module, kPyramidSource) || !FindUnique(module, kFullDepthInput) || !FindUnique(module, kLowDepthInput))
      return compatibility::Reject(compatibility::Feature::Ssr, "SSR depth instruction contracts could not be resolved uniquely");
    ssr_entries[1] = reinterpret_cast<void*>(ssr_depth::build_pyramid);
    ssr_entries[2] = reinterpret_cast<void*>(ssr_depth::register_full);
    ssr_entries[3] = reinterpret_cast<void*>(ssr_depth::register_low);
  }
  if (!UpdateSsrHooks(true, depth_requested)) return false;
  compatibility::Activated(compatibility::Feature::Ssr, true);
  return true;
}

// Resolve by metadata identity. Reject ambiguous overloads instead of picking
// whichever method happens to appear first in a new client build.
inline Il2CppMethod FindUniqueMethod(Il2CppClass type, const char* name, int count) {
  if (!type) return nullptr;
  void* (*methods)(void*, void**) = nullptr;
  const char* (*method_name)(void*) = nullptr;
  uint32_t (*parameter_count)(void*) = nullptr;
  const auto module = GetModuleHandleW(L"GameAssembly.dll");
  if (!ResolveExport(module, "il2cpp_class_get_methods", &methods)
      || !ResolveExport(module, "il2cpp_method_get_name", &method_name)
      || !ResolveExport(module, "il2cpp_method_get_param_count", &parameter_count)) return nullptr;
  void* found = nullptr;
  void* iterator = nullptr;
  while (void* method = methods(type, &iterator)) {
    const char* candidate = method_name(method);
    if (candidate && std::strcmp(candidate, name) == 0 && parameter_count(method) == count) {
      if (found) return nullptr;
      found = method;
    }
  }
  return found;
}
inline Il2CppMethod FindMethod(Il2CppImage image, const char* namespaze,
                               const char* class_name, const char* method_name, int count) {
  return image ? FindUniqueMethod(class_from_name(image, namespaze, class_name), method_name, count) : nullptr;
}
inline void* NativePointer(Il2CppMethod method) {
  if (!method) return nullptr;
  const auto module = GetModuleHandleW(L"GameAssembly.dll");
  void* (*get_pointer)(void*) = nullptr;
  void* address = ResolveExport(module, "il2cpp_method_get_pointer", &get_pointer)
                      ? get_pointer(method)
                      : static_cast<MethodInfo*>(method)->method_pointer;
  return compatibility::ExecutableTarget(module, address) ? address : nullptr;
}
template <typename T>
bool ResolveNativeMethod(Il2CppClass type, const char* name, int count, bool is_static, T* target) {
  *target = nullptr;
  void* method = FindUniqueMethod(type, name, count);
  uint32_t (*flags)(void*, uint32_t*) = nullptr;
  if (!method || !ResolveExport(GetModuleHandleW(L"GameAssembly.dll"), "il2cpp_method_get_flags", &flags)
      || ((flags(method, nullptr) & 0x10) != 0) != is_static) return false;
  *target = reinterpret_cast<T>(NativePointer(method));
  return *target != nullptr;
}

inline bool ReadInt(Il2CppMethod method, int* value) {
  void* exception = nullptr;
  void* result = runtime_invoke(method, nullptr, nullptr, &exception);
  if (result == nullptr || exception != nullptr) return false;
  void* unboxed = object_unbox(result);
  if (unboxed == nullptr) return false;
  std::memcpy(value, unboxed, sizeof(*value));
  return true;
}

inline bool WriteInt(Il2CppMethod method, int value) {
  void* parameters[] = {&value};
  void* exception = nullptr;
  runtime_invoke(method, nullptr, parameters, &exception);
  return exception == nullptr;
}

inline void HookedRenderPath(
    int64_t pointer,
    void* render_path_params,
    void* before_culling_params,
    void* camera,
    void* render_context,
    void* command) {
  RenderQualityOverrides quality;
  if (!shutting_down.load(std::memory_order_relaxed)
      && render_path_params != nullptr) {
    __try {
      auto* parameters = static_cast<uint8_t*>(render_path_params);
      void* gtao = *reinterpret_cast<void**>(
          parameters + render_params_gtao_offset);
      if (gtao != nullptr) {
        auto* settings = static_cast<uint8_t*>(gtao);
        auto* width = reinterpret_cast<int32_t*>(settings + gtao_width_offset);
        auto* height = reinterpret_cast<int32_t*>(settings + gtao_height_offset);
        const uint32_t multiplier = gtao_resolution_multiplier.load(std::memory_order_relaxed);

        if (multiplier == 2 && *width > 0 && *width <= 8192 && *height > 0 && *height <= 8192) {
          quality.Set<int32_t>(settings, gtao_width_offset, *width * 2);
          quality.Set<int32_t>(settings, gtao_height_offset, *height * 2);
        }
      }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
      gtao_resolution_multiplier.store(1, std::memory_order_relaxed);
      Log(
          reshade::log::level::error,
          "Endfield enhancer: render-path metadata access failed; dependent features disabled.");
    }
  }

  __try {
    if (!shutting_down.load(std::memory_order_relaxed)
        && !quality_access_failed.load(std::memory_order_relaxed)
        && render_path_params != nullptr && before_culling_params != nullptr) {
      __try {
        const float dof_scale = dof_resolution_override.load(std::memory_order_relaxed);
        if (dof_resolution_ready && dof_scale != 0.f) {
          void* native_settings = *reinterpret_cast<void**>(
              static_cast<uint8_t*>(before_culling_params) + before_culling_settings_offset);
          if (native_settings != nullptr) {
            void* dof = *reinterpret_cast<void**>(
                static_cast<uint8_t*>(render_path_params) + render_params_dof_offset);
            if (dof != nullptr) {
              quality.Set<uint8_t>(native_settings, dof_scale_adjust_offset, 0);
              quality.Set<float>(dof, dof_scale_offset, dof_scale);
            }
          }
        }
      } __except (EXCEPTION_EXECUTE_HANDLER) {
        quality.Restore();
        quality_access_failed.store(true, std::memory_order_relaxed);
        Log(reshade::log::level::error, "Endfield enhancer: DoF parameter access failed; quality overrides disabled until restart.");
      }
    }
    render_path(pointer, render_path_params, before_culling_params, camera, render_context, command);
  } __finally {
    if (!quality.Restore()) {
      quality_access_failed.store(true, std::memory_order_relaxed);
      Log(reshade::log::level::error, "Endfield enhancer: DoF parameter restoration failed; quality overrides disabled until restart.");
    }
  }
}

inline bool InstallRenderPathHook() {
  if (render_path_hook_installed) return true;
  if (!native_hooks::retry_safe) return false;
  if (!compatibility::Require(compatibility::Feature::Graphics) || !ResolveApi()) return false;

  Il2CppImage graphics_image = FindImage("UnityEngine.HGGraphicsCPPModule");
  if (graphics_image == nullptr) return false;

  Il2CppClass render_params = FindGraphicsClass(
      graphics_image, "HGRenderPathParamsCPP");
  Il2CppClass gtao_settings = FindGraphicsClass(
      graphics_image, "HGGTAmbientOcclusionSettingParameters");
  Il2CppClass render_graph = FindGraphicsClass(
      graphics_image, "HGRenderGraphCPP");
  if (render_params == nullptr || gtao_settings == nullptr
      || render_graph == nullptr) {
    return false;
  }

  if (!ResolveCppFieldOffset(
          render_params,
          "gtaoSettingParameters",
          "gtao",
          &render_params_gtao_offset)
      || !ResolveCppFieldOffset(
          gtao_settings, "screenWidth", nullptr, &gtao_width_offset)
      || !ResolveCppFieldOffset(
          gtao_settings, "screenHeight", nullptr, &gtao_height_offset)) {
    return false;
  }

  Il2CppMethod method = class_get_method_from_name(
      render_graph, "HGRenderPath_Render", 6);
  if (method == nullptr) return false;
  render_path_entry = NativePointer(method);
  render_path = reinterpret_cast<RenderPath>(render_path_entry);
  if (render_path == nullptr) return false;

  Il2CppClass before_culling = FindGraphicsClass(graphics_image, "HGRenderPathBeforeCullingParamsCPP");
  Il2CppClass quality_settings = FindGraphicsClass(graphics_image, "HGSettingParametersCpp");
  Il2CppClass dof_settings = FindGraphicsClass(graphics_image, "HGDepthOfFieldParameters");
  if (before_culling != nullptr && quality_settings != nullptr
      && ResolveCppFieldOffset(before_culling, "settingParameters", nullptr, &before_culling_settings_offset)) {
    const bool dof_parameters_ready = dof_settings != nullptr
                                      && ResolveCppFieldOffset(render_params, "dofParameters", nullptr, &render_params_dof_offset)
                                      && ResolveCppFieldOffset(dof_settings, "scale", nullptr, &dof_scale_offset);
    dof_resolution_ready = dof_parameters_ready
                           && ResolveCppFieldOffset(quality_settings, "depthOfFieldScaleAdjust", nullptr, &dof_scale_adjust_offset);
  }

  if (!native_hooks::Update("Render path install", [] { return native_hooks::Attach(&render_path, HookedRenderPath); })) {
    return false;
  }

  std::memcpy(render_path_patched.data(), render_path_entry, render_path_patched.size());
  render_path_hook_installed = true;
  compatibility::Activated(compatibility::Feature::Graphics, true);
  gtao_ready = true;
  if (!dof_resolution_ready) {
    Log(reshade::log::level::warning,
        "Endfield enhancer: DoF resolution fields are unavailable; its override will be skipped.");
  }
  return true;
}

}  // namespace detail
inline bool TryInstallSsrResolutionHook() {
  using namespace detail;
  if (shutting_down.load(std::memory_order_relaxed)) return false;
  return InstallSsrResolutionHook();
}

inline void OnPresent(reshade::api::device* device) {
  using namespace detail;
  if (shutting_down.load(std::memory_order_relaxed)) return;

  ++present_count;
  if (ssr_resolution != 1.f && ssr_full_depth != 1.f && gtao_resolution != 1.f
      && dof_resolution != 1.f
      && !ssr_resolution_hook_installed && !render_path_hook_installed) return;
  if (ssr_resolution_hook_installed) ssr_depth::epoch.fetch_add(1, std::memory_order_relaxed);

  if ((ssr_resolution == 1.f || ssr_full_depth == 1.f) && (!ssr_resolution_hook_installed || (ssr_full_depth == 1.f) != ssr_depth_hooks_installed)
      && !ssr_resolution_failed.load() && (present_count == 1 || present_count % 120 == 0)) TryInstallSsrResolutionHook();
  const bool gtao_enabled = gtao_resolution == 1.f;
  if (ssr_resolution_hook_installed && !ssr_resolution_failed.load(std::memory_order_relaxed)) {
    uint64_t previous = ssr_resolution_state.load(std::memory_order_relaxed);
    const uint64_t requested = (ssr_resolution == 1.f ? 1u : 0u)
                               | (ssr_full_depth == 1.f ? 2u : 0u);
    while ((previous & 3) != requested) {
      if (ssr_resolution_state.compare_exchange_weak(
              previous, ((previous + 4) & ~uint64_t{3}) | requested,
              std::memory_order_relaxed)) {
        break;
      }
    }
  }
  if (ssr_resolution != 1.f && ssr_full_depth != 1.f && ssr_resolution_hook_installed) {
    // Each previously modified instance restores its temporal history on its
    // next render. Never call engine methods on stale instances from Present.
    AcquireSRWLockExclusive(&ssr_instances_lock);
    const bool restored = std::all_of(ssr_instances.begin(), ssr_instances.end(), [](const auto& entry) {
      return !entry.instance || (entry.resolution_state & 3) == 0;
    });
    ReleaseSRWLockExclusive(&ssr_instances_lock);
    if (restored && UpdateSsrHooks(false, false)) {
      AcquireSRWLockExclusive(&ssr_instances_lock);
      ssr_instances = {};
      ssr_next_instance = 0;
      ReleaseSRWLockExclusive(&ssr_instances_lock);
    }
  }
  const bool render_path_hook_requested =
      gtao_enabled
      || dof_resolution == 1.f;
  if (render_path_hook_requested && !render_path_hook_installed
      && (present_count == 1 || present_count % 120 == 0)) {
    InstallRenderPathHook();
  }
  if (!render_path_hook_requested && render_path_hook_installed
      && !std::memcmp(render_path_entry, render_path_patched.data(), render_path_patched.size())
      && native_hooks::Update("Render-path removal", [] { return native_hooks::Detach(&render_path, HookedRenderPath); })) {
    render_path_hook_installed = false;
    gtao_ready = false;
  }
  gtao_resolution_multiplier.store(
      gtao_ready && gtao_enabled ? 2u : 1u, std::memory_order_relaxed);
  dof_resolution_override.store(dof_resolution == 1.f ? 1.f : 0.f, std::memory_order_relaxed);
}

inline void Shutdown() {
  using namespace detail;
  shutting_down.store(true);
  gtao_resolution_multiplier.store(1);
  dof_resolution_override.store(0);
  UpdateSsrHooks(false, false);
  if (render_path_hook_installed && !std::memcmp(render_path_entry, render_path_patched.data(), render_path_patched.size())
      && native_hooks::Update("Render path removal", [] { return native_hooks::Detach(&render_path, HookedRenderPath); })) {
    render_path_hook_installed = false;
  }
}
}  // namespace endfield::enhancer
