#pragma once

// Read-only native camera sensitivity bindings, used only by active freecam.
namespace look {
struct Binding {
  void* type;
  const char* name;
  Il2CppMethod method;
};
inline std::vector<Binding> bindings;
inline void* data_manager_field = nullptr;

inline Il2CppMethod Method(void* type, const char* name, int result_kind,
                          bool is_static = false, bool float_argument = false) {
  if (!type) throw std::runtime_error("Native look type unavailable");
  for (const auto& binding : bindings)
    if (binding.type == type && std::strcmp(binding.name, name) == 0) return binding.method;
  void* (*parent)(void*) = nullptr;
  const void* (*result)(Il2CppMethod) = nullptr;
  const void* (*parameter)(Il2CppMethod, uint32_t) = nullptr;
  int (*kind)(const void*) = nullptr;
  uint32_t (*flags)(Il2CppMethod, uint32_t*) = nullptr;
  const HMODULE module = GetModuleHandleW(L"GameAssembly.dll");
  if (!ResolveExport(module, "il2cpp_class_get_parent", &parent)
      || !ResolveExport(module, "il2cpp_method_get_return_type", &result)
      || !ResolveExport(module, "il2cpp_method_get_param", &parameter)
      || !ResolveExport(module, "il2cpp_type_get_type", &kind)
      || !ResolveExport(module, "il2cpp_method_get_flags", &flags))
    throw std::runtime_error("Native look metadata API unavailable");
  Il2CppMethod method = nullptr;
  for (void* current = type; current; current = parent(current)) {
    method = FindUniqueMethod(current, name, float_argument ? 1 : 0);
    if (method) break;
  }
  if (!method || bool(flags(method, nullptr) & 0x10) != is_static
      || (result_kind && kind(result(method)) != result_kind)
      || (float_argument && kind(parameter(method, 0)) != 12))
    throw std::runtime_error(std::string("Native look method contract mismatch: ") + name);
  bindings.push_back({type, name, method});
  return method;
}

inline void* Object(void* object, const char* getter) {
  if (!object) throw std::runtime_error("Native camera configuration unavailable");
  void* result = movement::Call(Method(object_class(object), getter, 0), object);
  if (!result) throw std::runtime_error(std::string("Native camera configuration missing: ") + getter);
  return result;
}
inline float Float(void* object, const char* getter) {
  if (!object) throw std::runtime_error("Native camera configuration unavailable");
  const float value = movement::Value<float>(Method(object_class(object), getter, 12), object);
  if (!std::isfinite(value)) throw std::runtime_error("Invalid native camera value");
  return value;
}
inline float Evaluate(void* object, const char* method, float value) {
  if (!object) throw std::runtime_error("Native camera curve unavailable");
  void* args[]{&value};
  const float result = movement::Value<float>(Method(object_class(object), method, 12, false, true), object, args);
  if (!std::isfinite(result)) throw std::runtime_error("Invalid native camera curve result");
  return result;
}

inline Vec3 Sample(void* controller, float x, float y, float reference_pitch) {
  if (!controller) throw std::runtime_error("Native camera controller unavailable");
  const auto core = FindImage("UnityEngine.CoreModule.dll");
  const auto common = FindImage("Common.Beyond.dll");
  const auto game = FindImage("Gameplay.Beyond.dll");
  if (!core || !common || !game) throw std::runtime_error("Native look dependencies unavailable");
  void* screen = class_from_name(core, "UnityEngine", "Screen");
  const int width = movement::Value<int32_t>(Method(screen, "get_width", 8, true), nullptr);
  const int height = movement::Value<int32_t>(Method(screen, "get_height", 8, true), nullptr);
  if (width <= 0 || height <= 0) throw std::runtime_error("Invalid native screen size");
  void* settings = class_from_name(common, "Beyond", "GameSetting");
  if (!data_manager_field) {
    void* (*field)(void*, const char*) = nullptr;
    int (*flags)(void*) = nullptr;
    const HMODULE module = GetModuleHandleW(L"GameAssembly.dll");
    if (!ResolveExport(module, "il2cpp_class_get_field_from_name", &field)
        || !ResolveExport(module, "il2cpp_field_get_flags", &flags))
      throw std::runtime_error("Native data manager metadata unavailable");
    void* instance = class_from_name(game, "Beyond.Gameplay", "GameInstance");
    void* candidate = instance ? field(instance, "dataManager") : nullptr;
    if (!candidate || !(flags(candidate) & 0x10))
      throw std::runtime_error("Native data manager field unavailable");
    data_manager_field = candidate;
  }
  void* data = nullptr;
  static_get(data_manager_field, &data);
  if (!data || object_class(data) != class_from_name(game, "Beyond.Gameplay", "DataManager"))
    throw std::runtime_error("Native data manager unavailable");
  void* camera_settings = Object(data, "get_gameplayCameraSetting");
  void* config = Object(controller, "get_currentConfig");
  const float speed_x = movement::Value<float>(Method(settings, "get_controllerCachedCameraSpeedX", 12, true), nullptr);
  const float speed_y = movement::Value<float>(Method(settings, "get_controllerCachedCameraSpeedY", 12, true), nullptr);
  const bool reverse_x = movement::Value<bool>(Method(settings, "get_controllerCachedCameraReverseX", 2, true), nullptr);
  const bool reverse_y = movement::Value<bool>(Method(settings, "get_controllerCachedCameraReverseY", 2, true), nullptr);
  if (!std::isfinite(speed_x) || !std::isfinite(speed_y)) throw std::runtime_error("Invalid native sensitivity");
  const float gain_x = Evaluate(Object(camera_settings, "get_cameraSettingControlSpeedXCurve"), "Evaluate", speed_x);
  const float gain_y = Evaluate(Object(camera_settings, "get_cameraSettingControlSpeedYCurve"), "Evaluate", speed_y);
  // LevelCameraCtrl applies these factors before normalizing to screen dimensions.
  const float input_x = x * .9f / width;
  float input_y = -y * .63f / height;
  const float dt = movement::Value<float>(Method(class_from_name(core, "UnityEngine", "Time"), "get_unscaledDeltaTime", 12, true), nullptr);
  if (!std::isfinite(dt) || dt <= 0.f) return {};
  void* acceleration = Object(config, "get_yAccelerationConfig");
  const float threshold = Float(acceleration, "get_speedMinThreshold");
  if (std::abs(input_y / dt) > threshold) {
    const float minimum = Float(acceleration, "get_minAcceleration");
    const float maximum = Float(acceleration, "get_maxAcceleration");
    const float slope = Float(acceleration, "get_accelerationChangeRate");
    if (maximum < minimum) throw std::runtime_error("Invalid native mouse acceleration");
    input_y += std::copysign(std::clamp((std::abs(input_y / dt) - threshold) * slope + minimum, minimum, maximum) * dt, input_y);
  }
  float orbit_low, orbit_high;
  // SnapshotCameraController inherits the level camera's orbit configuration.
  if (object_class(controller) == level_class || object_class(controller) == photo_class) {
    void* runtime_config = Object(controller, "get_config");
    void* (*field_from_name)(void*, const char*) = nullptr;
    void* (*field_value)(void*, void*) = nullptr;
    const HMODULE module = GetModuleHandleW(L"GameAssembly.dll");
    if (!ResolveExport(module, "il2cpp_class_get_field_from_name", &field_from_name)
        || !ResolveExport(module, "il2cpp_field_get_value_object", &field_value))
      throw std::runtime_error("Native pitch curve metadata unavailable");
    void* field = field_from_name(object_class(runtime_config), "pitchToVerticalValue");
    if (!field) throw std::runtime_error("Native pitch curve field missing");
    void* curve = field_value(field, runtime_config);
    orbit_low = Evaluate(curve, "Evaluate", reference_pitch - .05f);
    orbit_high = Evaluate(curve, "Evaluate", reference_pitch + .05f);
  } else {
    void* camera = Object(controller, "get_freeLookVirtualCamera");
    orbit_low = Evaluate(camera, "GetVerticalValueByPitch", reference_pitch - .05f);
    orbit_high = Evaluate(camera, "GetVerticalValueByPitch", reference_pitch + .05f);
  }
  const float derivative = (orbit_high - orbit_low) / .1f;
  if (!std::isfinite(derivative) || std::abs(derivative) < .000001f)
    throw std::runtime_error("Native pitch mapping is degenerate");
  return {input_x * Float(config, "get_xDragSpeed") * gain_x * (reverse_x ? -1.f : 1.f) * 360.f,
          input_y * Float(config, "get_yDragSpeed") * gain_y * (reverse_y ? -1.f : 1.f) / derivative, 0.f};
}
}
