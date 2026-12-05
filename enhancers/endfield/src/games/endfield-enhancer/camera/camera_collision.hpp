#pragma once

namespace collision {
inline CameraCollisionDistance response;
inline Il2CppMethod sphere_cast = nullptr;
inline Il2CppMethod sphere_cast_all = nullptr;
inline size_t distance_offset = 0, point_offset = 0, normal_offset = 0;
inline size_t hit_stride = 0, array_header = 0;
inline void* hit_class = nullptr;
inline void* (*new_array)(void*, uintptr_t) = nullptr;
inline uintptr_t (*array_length)(void*) = nullptr;
inline movement::Root hit_buffer;
inline constexpr int hit_capacity = 64;
inline int layer_mask = 0, ignore_triggers = 0;
inline ULONGLONG retry_after = 0;
inline Vec3 previous_target{};

inline void Reset() {
  response = {};
  hit_buffer = {};
}

inline void Resolve() {
  if (sphere_cast) return;
  const auto physics = FindImage("UnityEngine.PhysicsModule.dll");
  const auto core = FindImage("UnityEngine.CoreModule.dll");
  const auto module = GetModuleHandleW(L"GameAssembly.dll");
  auto hit = class_from_name(physics, "UnityEngine", "RaycastHit");
  auto vector = class_from_name(core, "UnityEngine", "Vector3");
  auto trigger = class_from_name(physics, "UnityEngine", "QueryTriggerInteraction");
  auto layers = class_from_name(FindImage("Gameplay.Beyond.dll"), "Beyond.Gameplay", "LayerDef");
  auto method = FindUniqueMethod(class_from_name(physics, "UnityEngine", "Physics"), "SphereCastNonAlloc", 7);
  auto all = FindUniqueMethod(class_from_name(physics, "UnityEngine", "Physics"), "SphereCastAll", 6);
  const void* (*parameter)(Il2CppMethod, uint32_t) = nullptr;
  const void* (*result)(Il2CppMethod) = nullptr;
  const void* (*field_type)(void*) = nullptr;
  void* (*type_class)(const void*) = nullptr;
  int (*kind)(const void*) = nullptr;
  bool (*byref)(const void*) = nullptr;
  int32_t (*size_of)(void*, uint32_t*) = nullptr;
  size_t (*offset)(void*) = nullptr;
  uint32_t (*header_size)() = nullptr;
  uint32_t (*flags)(Il2CppMethod, uint32_t*) = nullptr;
  void (*initialize)(void*) = nullptr;
  void* (*element_class)(void*) = nullptr;
  int32_t (*element_size)(void*) = nullptr;
  uint32_t (*array_header_size)() = nullptr;
  if (!hit || !vector || !trigger || !layers || !method || !all
      || !ResolveExport(module, "il2cpp_method_get_param", &parameter)
      || !ResolveExport(module, "il2cpp_method_get_return_type", &result)
      || !ResolveExport(module, "il2cpp_field_get_type", &field_type)
      || !ResolveExport(module, "il2cpp_class_from_type", &type_class)
      || !ResolveExport(module, "il2cpp_type_get_type", &kind)
      || !ResolveExport(module, "il2cpp_type_is_byref", &byref)
      || !ResolveExport(module, "il2cpp_class_value_size", &size_of)
      || !ResolveExport(module, "il2cpp_field_get_offset", &offset)
      || !ResolveExport(module, "il2cpp_object_header_size", &header_size)
      || !ResolveExport(module, "il2cpp_method_get_flags", &flags)
      || !ResolveExport(module, "il2cpp_runtime_class_init", &initialize)
      || !ResolveExport(module, "il2cpp_class_get_element_class", &element_class)
      || !ResolveExport(module, "il2cpp_array_element_size", &element_size)
      || !ResolveExport(module, "il2cpp_array_object_header_size", &array_header_size)
      || !ResolveExport(module, "il2cpp_array_new", &new_array)
      || !ResolveExport(module, "il2cpp_array_length", &array_length))
    throw std::runtime_error("camera collision API unavailable");
  uint32_t alignment = 0;
  const int hit_size = size_of(hit, &alignment);
  const size_t header = header_size();
  auto field = class_get_field_from_name(hit, "m_Distance");
  if (size_of(vector, &alignment) != sizeof(Vec3) || size_of(trigger, &alignment) != sizeof(int)
      || hit_size <= 0 || hit_size > 128 || header < 16 || header > 128
      || !field || kind(field_type(field)) != 12 || offset(field) < header
      || offset(field) - header + sizeof(float) > static_cast<size_t>(hit_size)
      || kind(result(method)) != 8 || !(flags(method, nullptr) & 0x10)
      || type_class(parameter(method, 0)) != vector || kind(parameter(method, 1)) != 12
      || type_class(parameter(method, 2)) != vector || kind(parameter(method, 3)) != 29
      || element_class(type_class(parameter(method, 3))) != hit
      || kind(parameter(method, 4)) != 12 || kind(parameter(method, 5)) != 8
      || type_class(parameter(method, 6)) != trigger)
    throw std::runtime_error("camera collision signature or hit layout mismatch");
  for (uint32_t i = 0; i < 7; ++i)
    if (byref(parameter(method, i)))
      throw std::runtime_error("camera collision reference signature mismatch");
  if (!(flags(all, nullptr) & 0x10) || type_class(result(all)) != type_class(parameter(method, 3)))
    throw std::runtime_error("camera collision overflow query mismatch");
  for (uint32_t i = 0; i < 6; ++i)
    if (byref(parameter(all, i)) || type_class(parameter(all, i)) != type_class(parameter(method, i < 3 ? i : i + 1)))
      throw std::runtime_error("camera collision overflow signature mismatch");
  distance_offset = offset(field) - header;
  auto point = class_get_field_from_name(hit, "m_Point");
  auto normal = class_get_field_from_name(hit, "m_Normal");
  for (auto vector_field : {point, normal})
    if (!vector_field || type_class(field_type(vector_field)) != vector || offset(vector_field) < header
        || offset(vector_field) - header + sizeof(Vec3) > static_cast<size_t>(hit_size))
      throw std::runtime_error("camera collision surface layout mismatch");
  point_offset = offset(point) - header;
  normal_offset = offset(normal) - header;
  hit_stride = element_size(type_class(parameter(method, 3)));
  array_header = array_header_size();
  if (hit_stride != static_cast<size_t>(hit_size) || array_header < header || array_header > 128)
    throw std::runtime_error("camera collision hit array layout mismatch");
  hit_class = hit;
  initialize(layers);
  layer_mask = 0;
  for (const char* name : {"ALL_STATIC_SCENE_WITH_TERRAIN_LAYER_MASK", "BUILDING_LAYER_MASK", "PHYSICS_LAYER_MASK", "INTERACTIVE_LAYER_MASK"}) {
    auto mask = class_get_field_from_name(layers, name);
    if (!mask || kind(field_type(mask)) != 8) throw std::runtime_error("camera collision environment mask unavailable");
    int value = 0;
    static_get(mask, &value);
    layer_mask |= value;
  }
  // Exclude actor layers even if an environment mask expands in a later build.
  for (const char* name : {"CHARACTER_LAYER_MASK", "ENEMY_LAYER_MASK", "NPC_LAYER_MASK"}) {
    auto mask = class_get_field_from_name(layers, name);
    if (!mask || kind(field_type(mask)) != 8) throw std::runtime_error("camera collision actor mask unavailable");
    int value = 0;
    static_get(mask, &value);
    layer_mask &= ~value;
  }
  auto ignore = class_get_field_from_name(trigger, "Ignore");
  if (!layer_mask || !ignore) throw std::runtime_error("camera collision filter unavailable");
  static_get(ignore, &ignore_triggers);
  sphere_cast_all = all;
  sphere_cast = method;
  Log(reshade::log::level::info, "Endfield camera collision: ceiling-only sphere cast ready");
}

inline void Apply(Vec3 target, float minimum_height, float recovery_delay, FreeCameraView* view) {
  if (GetTickCount64() < retry_after) return;
  try {
    Resolve();
    const Vec3 delta = view->position + target * -1.f;
    float requested = std::hypot(delta.x, delta.y, delta.z);
    if (!Finite(target) || !Finite(view->position) || !std::isfinite(requested) || requested < .001f) {
      response = {};
      return;
    }
    Vec3 direction = delta * (1.f / requested);
    float radius = .3f;
    if (!hit_buffer.Get()) hit_buffer = movement::Root(new_array(hit_class, hit_capacity));
    if (!hit_buffer.Get()) throw std::runtime_error("camera collision hit buffer unavailable");
    void* args[]{&target, &radius, &direction, hit_buffer.Get(), &requested, &layer_mask, &ignore_triggers};
    float allowed = requested;
    const int count = movement::Value<int>(sphere_cast, nullptr, args);
    if (count < 0 || count > hit_capacity) throw std::runtime_error("camera collision hit count invalid");
    movement::Root overflow;
    // NonAlloc results are unordered. A full buffer may omit the nearest
    // ceiling, so fall back to a complete query only in this uncommon case.
    if (count == hit_capacity) {
      void* all_args[]{&target, &radius, &direction, &requested, &layer_mask, &ignore_triggers};
      overflow = movement::Root(movement::Call(sphere_cast_all, nullptr, all_args));
      if (!overflow.Get()) throw std::runtime_error("camera collision overflow query unavailable");
    }
    const size_t total = overflow.Get() ? array_length(overflow.Get()) : static_cast<size_t>(count);
    if (total > 65536) throw std::runtime_error("camera collision hit array too large");
    const auto* hits = static_cast<const uint8_t*>(overflow.Get() ? overflow.Get() : hit_buffer.Get()) + array_header;
    for (size_t i = 0; i < total; ++i) {
      Vec3 point{}, normal{};
      std::memcpy(&point, hits + i * hit_stride + point_offset, sizeof(point));
      std::memcpy(&normal, hits + i * hit_stride + normal_offset, sizeof(normal));
      if (!IsCeilingCollision(target, point, normal, minimum_height)) continue;
      float distance = 0;
      std::memcpy(&distance, hits + i * hit_stride + distance_offset, sizeof(distance));
      if (!std::isfinite(distance) || distance < 0 || distance > requested)
        throw std::runtime_error("camera collision returned invalid distance");
      allowed = std::min(allowed, std::max(0.f, distance - .05f));
    }
    if (std::hypot(target.x - previous_target.x, target.y - previous_target.y, target.z - previous_target.z) > 5.f)
      response = {};
    previous_target = target;
    view->position = target + direction * response.Update(allowed, movement::ClockSeconds(), recovery_delay);
  } catch (const std::exception& error) {
    response = {};
    retry_after = GetTickCount64() + 1000;
    static std::string reported;
    if (reported != error.what()) {
      reported = error.what();
      Log(reshade::log::level::warning, ("Endfield camera collision: " + reported).c_str());
    }
  }
}
}
