#pragma once

namespace native_obstruction {
using Trace = void (*)(void*, MethodInfo*);
inline Trace trace = nullptr;
inline Il2CppMethod transform = nullptr;

inline bool Release() {
  uncensor::obstruction_camera.store(nullptr);
  // Native CameraMono owns its touched sets and its trace/OnDisable cleanup.
  return true;
}

inline bool Resolve() {
  const auto module = GetModuleHandleW(L"GameAssembly.dll");
  const auto type = class_from_name(FindImage("Gameplay.Beyond.dll"), "Beyond.Gameplay.View", "CameraMono");
  if (!type) return false;
  const auto method = FindUniqueMethod(type, "_ProcessDitherByTrace", 0);
  const auto getter = FindUniqueMethod(type, "get_camTransform", 0);
  const void* (*result)(Il2CppMethod) = nullptr;
  int (*kind)(const void*) = nullptr;
  uint32_t (*flags)(Il2CppMethod, uint32_t*) = nullptr;
  if (!method || !getter
      || !ResolveExport(module, "il2cpp_method_get_return_type", &result)
      || !ResolveExport(module, "il2cpp_type_get_type", &kind)
      || !ResolveExport(module, "il2cpp_method_get_flags", &flags)
      || kind(result(method)) != 1 || kind(result(getter)) != 18
      || (flags(method, nullptr) & 0x10) || (flags(getter, nullptr) & 0x10)
      || !compatibility::ExecutableTarget(module, NativePointer(method))
      || !compatibility::ExecutableTarget(module, NativePointer(getter))) return false;
  transform = getter;
  trace = reinterpret_cast<Trace>(NativePointer(method));
  return true;
}

inline void HookedTrace(void* camera, MethodInfo* method) {
  Release();
  movement::Root camera_transform;
  Vec3 position{};
  Quat rotation{};
  bool adjusted = false;
  try {
    const auto v = ReadValues();
    if (camera && lens::native_enabled >= .5f && v.isometric && !cleanup_requested.load()
        && !shutting_down.load() && !freecam::active.load() && motion::isometric_capture
        && motion::captured_frame >= 0) {
      void* controller = Context(v);
      void* (*field_object)(void*, void*) = nullptr;
      if (controller && (object_class(controller) == level_class || object_class(controller) == free_class)
          && ResolveExport(GetModuleHandleW(L"GameAssembly.dll"), "il2cpp_field_get_value_object", &field_object)) {
        auto field = class_get_field_from_name(object_class(controller), "m_cameraMono");
        movement::Root mono(field ? field_object(field, controller) : nullptr);
        const int frame = movement::Value<int32_t>(motion::frame_number, nullptr);
        if (mono.Get() == camera && frame >= motion::captured_frame && frame - motion::captured_frame <= 1) {
          camera_transform = movement::Root(movement::Call(transform, camera));
          if (movement::Alive(camera_transform.Get()) && Finite(motion::isometric_render.position)
              && Unit(motion::isometric_render.rotation)) {
            position_injected(camera_transform.Get(), &position);
            rotation = movement::Value<Quat>(movement::world_rotation, camera_transform.Get());
            if (Finite(position) && Unit(rotation)) {
              motion::set_position(camera_transform.Get(), &motion::isometric_render.position);
              motion::set_rotation(camera_transform.Get(), &motion::isometric_render.rotation);
              adjusted = true;
              uncensor::obstruction_stamp.store(GetTickCount64());
              uncensor::obstruction_camera.store(camera);
            }
          }
        }
      }
    }
  } catch (...) {
    static bool reported = false;
    if (!reported) Log(reshade::log::level::warning, "Endfield native obstruction: pose unavailable; keeping native trace");
    reported = true;
  }
  // One invocation at the original call site. Never evaluate from TailTick
  // or manually clear native touched sets from PushState.
  try {
    trace(camera, method);
  } catch (...) {
    if (adjusted) {
      motion::set_rotation(camera_transform.Get(), &rotation);
      motion::set_position(camera_transform.Get(), &position);
    }
    Release();
    throw;
  }
  if (adjusted) {
    motion::set_rotation(camera_transform.Get(), &rotation);
    motion::set_position(camera_transform.Get(), &position);
    static bool reported = false;
    if (!reported) Log(reshade::log::level::info, "Endfield native obstruction: scheduled trace adapted; no extra evaluation");
    reported = true;
  }
}
}