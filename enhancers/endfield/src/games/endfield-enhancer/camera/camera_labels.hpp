#pragma once

namespace labels {
using Update = void (*)(void*, MethodInfo*);
inline Update update = nullptr;
inline void* camera_field = nullptr;
inline void (*field_get)(void*, void*, void*) = nullptr;

inline void HookedUpdate(void* label, MethodInfo* method) {
  // Keep native placement and visibility. Its world-up LookRotation loses the
  // screen heading at a vertical view, so use the complete render rotation.
  update(label, method);
  const Values v = ReadValues();
  if (v.isometric && v.isometric_labels && motion::isometric_capture && motion::camera_root
      && motion::captured_frame >= 0 && !cleanup_requested.load()) {
    try {
      const int frame = movement::Value<int>(motion::frame_number, nullptr);
      void* camera_transform = nullptr;
      field_get(label, camera_field, &camera_transform);
      if (frame >= motion::captured_frame && frame - motion::captured_frame <= 1 && camera_transform
          && camera_transform == movement::Call(movement::component_transform, gc_target(motion::camera_root))
          && movement::Alive(camera_transform)) {
        movement::Root transform(movement::Call(movement::component_transform, label));
        if (transform.Get() && movement::Alive(transform.Get()) && Unit(motion::isometric_render.rotation))
          motion::set_rotation(transform.Get(), &motion::isometric_render.rotation);
      }
    } catch (...) {
      // Preserve the native label update when the scene or camera is unavailable.
    }
  }
}

inline bool Resolve() {
  const auto module = GetModuleHandleW(L"GameAssembly.dll");
  const auto image = FindImage("UI.Gameplay.Beyond.dll");
  void* type = class_from_name(image, "Beyond.UI", "UIHeadLabel");
  const auto method = type ? FindUniqueMethod(type, "_UpdatePos", 0) : nullptr;
  const void* (*return_type)(Il2CppMethod) = nullptr;
  int (*kind)(const void*) = nullptr;
  const void* (*field_type)(void*) = nullptr;
  void* (*type_class)(const void*) = nullptr;
  uint32_t (*flags)(Il2CppMethod, uint32_t*) = nullptr;
  camera_field = type ? class_get_field_from_name(type, "m_camera") : nullptr;
  if (!method || !camera_field
      || !ResolveExport(module, "il2cpp_field_get_value", &field_get)
      || !ResolveExport(module, "il2cpp_field_get_type", &field_type)
      || !ResolveExport(module, "il2cpp_class_from_type", &type_class)
      || !ResolveExport(module, "il2cpp_method_get_return_type", &return_type)
      || !ResolveExport(module, "il2cpp_type_get_type", &kind)
      || !ResolveExport(module, "il2cpp_method_get_flags", &flags)
      || (flags(method, nullptr) & 0x10) || kind(return_type(method)) != 1
      || type_class(field_type(camera_field)) != class_from_name(FindImage("UnityEngine.CoreModule.dll"), "UnityEngine", "Transform")
      || !compatibility::ExecutableTarget(module, NativePointer(method))) return false;
  update = reinterpret_cast<Update>(NativePointer(method));
  return true;
}
}
