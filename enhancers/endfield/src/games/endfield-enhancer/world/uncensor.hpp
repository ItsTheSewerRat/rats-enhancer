#pragma once

#include <Windows.h>
#include "../core/native_hooks.hpp"

#include "../core/enhancer.hpp"

namespace endfield::uncensor {
inline std::atomic_bool allocation_failed = false;
inline float enabled = 0.f;
inline std::atomic_bool active = false;
inline std::atomic_bool force_body_visible = false;
inline std::atomic<void*> obstruction_camera{nullptr};
inline std::atomic<ULONGLONG> obstruction_stamp{0};
inline bool installed = false;
inline bool unavailable = false;
inline std::array<uint8_t, 19> installed_entry{};
inline void* pitch_entry = nullptr;
using CameraMethod = void (*)(void*, enhancer::detail::MethodInfo*);
inline CameraMethod process_pitch = nullptr;
inline enhancer::detail::MethodInfo* clear_method = nullptr;

inline bool ValidateTargets(const uint8_t* base, const void* pitch, const void* clear) {
  return compatibility::Require(compatibility::Feature::Uncensor)
         && compatibility::Target(compatibility::Feature::Uncensor, reinterpret_cast<HMODULE>(const_cast<uint8_t*>(base)), pitch)
         && compatibility::Target(compatibility::Feature::Uncensor, reinterpret_cast<HMODULE>(const_cast<uint8_t*>(base)), clear);
}

inline void HookedProcessPitch(void* camera, enhancer::detail::MethodInfo* method) {
  // ForceClearDither would undo the scenery fade as well as the body fade.
  if (camera && camera == obstruction_camera.load() && GetTickCount64() - obstruction_stamp.load() < 100
      && (active.load() || force_body_visible.load()) && !enhancer::detail::shutting_down.load()) return;
  process_pitch(camera, method);

  if (camera != nullptr && (active.load(std::memory_order_relaxed) || force_body_visible.load(std::memory_order_relaxed))
      && !enhancer::detail::shutting_down.load(std::memory_order_relaxed)) {
    reinterpret_cast<CameraMethod>(NativePointer(clear_method))(camera, clear_method);
  }
}

inline bool UpdateHook(bool attach) {
  return native_hooks::Update(attach ? "Uncensor install" : "Uncensor removal", [attach]() -> LONG {
    return attach ? native_hooks::Attach(&process_pitch, HookedProcessPitch) : native_hooks::Detach(&process_pitch, HookedProcessPitch);
  });
}

inline void Shutdown();
inline void OnPresent() {
  using namespace enhancer::detail;
  if (enabled < .5f && !force_body_visible.load()) { Shutdown(); return; }
  active.store(enabled >= 0.5f && !unavailable, std::memory_order_relaxed);
  if (shutting_down.load(std::memory_order_relaxed) || (enabled < 0.5f && !force_body_visible.load(std::memory_order_relaxed))
      || installed || unavailable || (present_count != 1 && present_count % 120 != 0)) return;
  if (!compatibility::Allowed(compatibility::Feature::Uncensor) || !ResolveApi()) return;
  Il2CppImage image = FindImage("Gameplay.Beyond.dll");
  if (image == nullptr) return;
  Il2CppClass camera = class_from_name(image, "Beyond.Gameplay.View", "CameraMono");
  auto* pitch = camera == nullptr ? nullptr : static_cast<MethodInfo*>(class_get_method_from_name(camera, "_ProcessDitherByPitch", 0));
  auto* clear = camera == nullptr ? nullptr : static_cast<MethodInfo*>(class_get_method_from_name(camera, "ForceClearDither", 0));
  if (pitch == nullptr || clear == nullptr
      || !ValidateTargets(reinterpret_cast<const uint8_t*>(GetModuleHandleW(L"GameAssembly.dll")),
                          NativePointer(pitch), NativePointer(clear))) {
    unavailable = true;
    active.store(false, std::memory_order_relaxed);
    Log(reshade::log::level::warning, "Endfield enhancer: Uncensor unsupported camera methods or modified code; hook refused.");
    return;
  }
  process_pitch = reinterpret_cast<CameraMethod>(NativePointer(pitch));
  clear_method = clear;
  pitch_entry = NativePointer(pitch);
  if (UpdateHook(true)) {
    std::memcpy(installed_entry.data(), pitch_entry, installed_entry.size());
    installed = true;
    compatibility::Activated(compatibility::Feature::Uncensor, true);
    return;
  }
  allocation_failed.store(native_hooks::last_error == ERROR_NOT_ENOUGH_MEMORY);
  unavailable = true;
  active.store(false, std::memory_order_relaxed);
  process_pitch = nullptr;
  clear_method = nullptr;
  Log(reshade::log::level::warning, "Endfield enhancer: Uncensor hook transaction failed; camera unchanged.");
}

inline void Shutdown() {
  active.store(false, std::memory_order_relaxed);
  if (!installed) return;
  if (std::memcmp(pitch_entry, installed_entry.data(), installed_entry.size()) != 0) {
    enhancer::detail::Log(reshade::log::level::error,
                          "Endfield enhancer: Uncensor entry changed; refusing to overwrite another patch.");
    return;
  }
  if (UpdateHook(false)) {
    installed = false;
    return;
  }
  enhancer::detail::Log(reshade::log::level::error, "Endfield enhancer: Uncensor camera hook detach failed.");
}
}
