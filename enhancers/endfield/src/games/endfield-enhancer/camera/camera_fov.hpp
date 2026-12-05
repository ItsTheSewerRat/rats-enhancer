#pragma once

namespace projection {
inline Il2CppMethod output_camera = nullptr, aspect = nullptr, horizontal_to_vertical = nullptr;

inline bool Resolve(Il2CppImage unity, Il2CppImage cine,
                    void* (*class_from_type)(const void*), const void* (*return_type)(Il2CppMethod),
                    uint32_t (*method_flags)(Il2CppMethod, uint32_t*)) {
  output_camera = FindMethod(cine, "Cinemachine", "CinemachineBrain", "get_OutputCamera", 0);
  aspect = FindMethod(unity, "UnityEngine", "Camera", "get_aspect", 0);
  horizontal_to_vertical = FindMethod(unity, "UnityEngine", "Camera", "HorizontalToVerticalFieldOfView", 2);
  const void* (*parameter)(Il2CppMethod, uint32_t) = nullptr;
  void* single = class_from_name(FindImage("mscorlib.dll"), "System", "Single");
  if (single && output_camera && aspect && horizontal_to_vertical
      && ResolveExport(GetModuleHandleW(L"GameAssembly.dll"), "il2cpp_method_get_param", &parameter)
      && !(method_flags(output_camera, nullptr) & 0x10) && !(method_flags(aspect, nullptr) & 0x10)
      && (method_flags(horizontal_to_vertical, nullptr) & 0x10)
      && class_from_type(return_type(output_camera)) == class_from_name(unity, "UnityEngine", "Camera")
      && class_from_type(return_type(aspect)) == single
      && class_from_type(return_type(horizontal_to_vertical)) == single
      && class_from_type(parameter(horizontal_to_vertical, 0)) == single
      && class_from_type(parameter(horizontal_to_vertical, 1)) == single) return true;
  output_camera = aspect = horizontal_to_vertical = nullptr;
  return false;
}

// Read the actual output camera on each push, including after viewport changes.
// A missing camera/API keeps the incoming vertical FOV rather than guessing an aspect.
inline float FirstPersonVertical(void* brain, float horizontal, float fallback) {
  if (!brain || !output_camera || !aspect || !horizontal_to_vertical
      || !std::isfinite(horizontal) || horizontal <= 0.f || horizontal >= 180.f) return fallback;
  try {
    movement::Root camera(movement::Call(output_camera, brain));
    if (!camera.Get()) return fallback;
    float ratio = movement::Value<float>(aspect, camera.Get());
    if (!std::isfinite(ratio) || ratio <= 0.f) return fallback;
    void* args[]{&horizontal, &ratio};
    const float vertical = movement::Value<float>(horizontal_to_vertical, nullptr, args);
    return std::isfinite(vertical) && vertical > 0.f && vertical < 180.f ? vertical : fallback;
  } catch (...) {
    return fallback;
  }
}
}  // namespace projection
