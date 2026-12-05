#pragma once

namespace tool_aim {
using Update = void (*)(void*, MethodInfo*);
using ScreenRay = ToolAimRay* (*)(ToolAimRay*, void*, const Vec3*, MethodInfo*);
inline std::array<Update, 2> update{};
inline bool resolved = false;
inline Update distance_guard = nullptr;
inline void (*toggle_shoot)(void*, bool, MethodInfo*) = nullptr;
inline MethodInfo* toggle_shoot_method = nullptr;
inline void HookedDistanceGuard(void* object, MethodInfo* method) {
  const auto v = ReadValues();
  // Native code tests camera-to-player-capsule distance, which is always near
  // zero in first person. Only replace that test; native aim validity, range,
  // obstruction and liquid checks still run in _UpdateWaterDroneAim.
  if (toggle_shoot && v.first_person && !v.isometric && !cleanup_requested.load()
      && !freecam::active.load() && !freecam::requested.load()
      && motion::rendered_view_valid && motion::captured_frame >= 0
      && !motion::isometric_capture && Context(v)) {
    toggle_shoot(object, true, toggle_shoot_method);
    return;
  }
  distance_guard(object, method);
}
inline ScreenRay screen_ray = nullptr;
using CursorVisible = bool (*)(MethodInfo*);
inline CursorVisible native_cursor_visible = nullptr;
inline std::array<std::atomic<ULONGLONG>, 2> cursor_aim_stamp{};
inline thread_local bool tool_input = false;
inline bool HookedCursorVisible(MethodInfo* method) {
  return tool_input ? false : native_cursor_visible(method);
}
inline bool DispatchInput(void* binding, bool is_repeat, bool allow_failure_delay, MethodInfo* method, bool (*original)(void*, bool, bool, MethodInfo*)) {
  struct Scope { bool previous = tool_input; ~Scope() { tool_input = previous; } } scope;
  tool_input = false;
  const Values v = ReadValues();
  if (resolved && v.isometric && isometric_input::actions_resolved && isometric_input::allowed.load()
      && (tool_state::cursor_owned || (isometric_input::modifiers.load() & 1024)) && !cleanup_requested.load()
      && motion::isometric_capture && Context(v)) {
    try {
      movement::Root action(isometric_input::field_object(isometric_input::binding_action_field, binding));
      if (action.Get()) {
        const std::wstring_view id(string_chars(action.Get()), string_length(action.Get()));
        const int index = id == L"battle_throw_mode_throw_show_only" ? 0 : id == L"water_drone_attack_start" ? 1 : -1;
        if (index >= 0) {
          const auto stamp = cursor_aim_stamp[index].load();
          // Native action groups already decide whether gameplay owns this
          // click. A generic EventSystem hit also includes noninteractive HUD
          // graphics and must not veto a dispatched gameplay tool action.
          tool_input = stamp && GetTickCount64() - stamp < 250;
        }
      }
    } catch (...) { tool_input = false; }
  }
  return original(binding, is_repeat, allow_failure_delay, method);
}
inline Il2CppMethod pixel_rect, field_of_view, aspect, orthographic, mouse_position, cursor_visible;
inline Il2CppMethod throw_data, node_position, drone_start, raycast;
inline void *throw_system_field = nullptr, *spray_owner_field = nullptr;
inline void (*field_get)(void*, void*, void*) = nullptr;
inline size_t throw_mount = 0, throw_offset = 0, hit_point = 0;
inline int mouse_size = 0, layer_mask = 0, ignore_triggers = 0;
inline ULONGLONG retry_after = 0;
inline thread_local void* owner = nullptr;
inline thread_local int kind = -1;
inline thread_local int aim_status = 0;
inline Il2CppMethod aim_type;
inline void *aim_hit_field = nullptr, *aim_range_field = nullptr, *real_hit_field = nullptr, *real_diff_field = nullptr;
inline std::array<int, 10> aim_codes{};
inline constexpr std::array<const char*, 10> aim_names{"None", "AimAndGood", "AimButBanned", "AimButNoUse", "NoLiquid", "OutOfRange", "ShootAndGood", "ShootButBanned", "ShootButNoUse", "CannotShoot"};
inline bool diagnostics_ready = false;

template <int Kind>
inline void HookedUpdate(void* object, MethodInfo* method) {
  struct Scope {
    void* previous_owner = owner;
    int previous_kind = kind, previous_status = aim_status;
    ~Scope() { owner = previous_owner; kind = previous_kind; aim_status = previous_status; }
  } scope;
  owner = object; kind = Kind; aim_status = 0;
  update[Kind](object, method);
  static std::array<int, 3> reported{-1, -1, -1};
  const auto v = ReadValues();
  const int mode = v.isometric ? 2 : v.first_person ? 1 : 0;
  if constexpr (Kind == 1) {
    static ULONGLONG next_sample = 0;
    static unsigned samples = 0;
    if (mode != 1) samples = 0;
    if (mode == 1 && diagnostics_ready && samples < 120 && GetTickCount64() >= next_sample) {
      next_sample = GetTickCount64() + 1000; ++samples;
      try {
        void* value = nullptr;
        field_get(object, spray_owner_field, &value);
        movement::Root ability(value);
        if (ability.Get()) {
          const int code = movement::Value<int>(aim_type, ability.Get());
          const char* name = "Unknown";
          for (size_t i = 0; i < aim_codes.size(); ++i) if (code == aim_codes[i]) name = aim_names[i];
          Vec3 hit{}, real{};
          float range = 0; bool different = false;
          field_get(ability.Get(), aim_hit_field, &hit);
          field_get(ability.Get(), aim_range_field, &range);
          field_get(ability.Get(), real_hit_field, &real);
          field_get(ability.Get(), real_diff_field, &different);
          const Vec3 source = movement::Value<Vec3>(drone_start, ability.Get());
          const Vec3 direction = Rotate(motion::rendered_view.rotation, {0,0,1});
          char message[640];
          std::snprintf(message, sizeof(message), "Endfield FP spray: aim=%s(%d) ray=%d range=%.2f source=(%.2f,%.2f,%.2f) eye=(%.2f,%.2f,%.2f) forward=(%.3f,%.3f,%.3f) hit=(%.2f,%.2f,%.2f) real=(%.2f,%.2f,%.2f) differs=%d",
                        name, code, aim_status, range, source.x,source.y,source.z,
                        motion::rendered_view.position.x,motion::rendered_view.position.y,motion::rendered_view.position.z,
                        direction.x,direction.y,direction.z,hit.x,hit.y,hit.z,real.x,real.y,real.z,different);
          Log(reshade::log::level::info, message);
        }
      } catch (...) {}
    }
  }
  if (reported[mode] != aim_status) {
    reported[mode] = aim_status;
    char message[128];
    std::snprintf(message, sizeof(message), "Endfield tool aim: tool=%d mode=%d ray=%d (0=not called, 1=native fallback, 2=adjusted)", Kind, mode, aim_status);
    Log(reshade::log::level::info, message);
  }
}

inline ToolAimRay* HookedScreenRay(ToolAimRay* result, void* camera, const Vec3* pixel, MethodInfo* method) {
  screen_ray(result, camera, pixel, method);
  if (owner) aim_status = 1;
  if (!result || !owner || kind < 0 || !resolved || !isometric_input::allowed.load()
      || cleanup_requested.load() || freecam::requested.load() || freecam::active.load()
      || !motion::camera_root
      || !motion::rendered_view_valid || motion::captured_frame < 0) return result;
  // Tool code can retain a different Camera wrapper. Use the camera whose
  // rendered pose we captured, rather than falling back to its native centre ray.
  camera = gc_target(motion::camera_root);
  if (!camera) return result;
  const Values v = ReadValues();
  const bool cursor = v.isometric && motion::isometric_capture && (tool_state::cursor_owned || (isometric_input::modifiers.load() & 1024));
  const bool first_person_spray = kind == 1 && v.first_person && !v.isometric && !motion::isometric_capture;
  if (!cursor && !first_person_spray) return result;
  try {
    const int frame = movement::Value<int>(motion::frame_number, nullptr);
    if (frame < motion::captured_frame || frame - motion::captured_frame > 1 || !Context(v)
        || movement::Value<bool>(orthographic, camera)
        || (cursor && !movement::Value<bool>(cursor_visible, nullptr))) return result;
    const auto rect = movement::Value<ToolAimRect>(pixel_rect, camera);
    Vec3 point{rect.x + rect.width * .5f, rect.y + rect.height * .5f, 0};
    if (cursor) {
      movement::Root mouse(movement::Call(mouse_position));
      if (!mouse.Get()) return result;
      std::memcpy(&point, object_unbox(mouse.Get()), mouse_size);
    }
    ToolAimRay view_ray{};
    if (!ToolScreenRay(motion::rendered_view, rect, movement::Value<float>(field_of_view, camera),
                       movement::Value<float>(aspect, camera), point, &view_ray)) return result;

    Vec3 source{};
    if (kind == 0) {
      movement::Root data(movement::Call(throw_data, owner));
      if (!data.Get()) return result;
      void* system = nullptr;
      field_get(owner, throw_system_field, &system);
      movement::Root rooted_system(system);
      if (!rooted_system.Get()) return result;
      int mount = Read<int>(data.Get(), throw_mount);
      const Vec3 offset = Read<Vec3>(data.Get(), throw_offset);
      // Native GetNodePosition receives an empty nullable mount request.
      alignas(16) std::array<unsigned char, 128> request{};
      void* args[]{rooted_system.Get(), &mount, request.data()};
      movement::Root transform(movement::Call(movement::component_transform, camera));
      const Quat native_rotation = movement::Value<Quat>(movement::world_rotation, transform.Get());
      if (!Unit(native_rotation)) return result;
      source = movement::Value<Vec3>(node_position, nullptr, args) + Vec3{0, offset.y, 0}
               + Rotate(native_rotation, {1, 0, 0}) * offset.x
               + Rotate(native_rotation, {0, 0, 1}) * offset.z;
    } else {
      void* ability = nullptr;
      field_get(owner, spray_owner_field, &ability);
      movement::Root rooted_ability(ability);
      if (!rooted_ability.Get()) return result;
      source = movement::Value<Vec3>(drone_start, rooted_ability.Get());
    }
    if (!Finite(source)) return result;
    if (first_person_spray) {
      // Keep the centre-screen ray. Start at the drone's depth along that ray,
      // matching native projection without subtracting camera distance from range.
      const Vec3 delta{source.x - view_ray.origin.x, source.y - view_ray.origin.y, source.z - view_ray.origin.z};
      const float depth = delta.x * view_ray.direction.x + delta.y * view_ray.direction.y + delta.z * view_ray.direction.z;
      *result = {view_ray.origin + view_ray.direction * depth, view_ray.direction};
      aim_status = 2;
      return result;
    }
    // The screen ray only selects a point. The original tool performs its own
    // cast/trajectory from its emitter, with its original range and masks.
    float distance = 200.f;
    alignas(16) std::array<unsigned char, 128> hit{};
    void* args[]{&view_ray.origin, &view_ray.direction, hit.data(), &distance, &layer_mask, &ignore_triggers};
    Vec3 target = view_ray.origin + view_ray.direction * distance;
    if (movement::Value<bool>(raycast, nullptr, args)) target = Read<Vec3>(hit.data(), hit_point);
    ToolAimRay aimed{};
    if (ToolRayToTarget(source, target, &aimed)) {
      *result = aimed;
      aim_status = 2;
      if (cursor) {
        cursor_aim_stamp[kind].store(GetTickCount64());
        if (kind == 1) endfield::tool_reticle::heartbeat.store(GetTickCount64());
      }
    }
  } catch (...) {
    // Keep the native ray if dependencies or scene data disappear mid-update.
  }
  return result;
}

inline bool Resolve() {
  if (resolved) return true;
  if (GetTickCount64() < retry_after) return false;
  retry_after = GetTickCount64() + 2000;
  const auto module = GetModuleHandleW(L"GameAssembly.dll");
  const auto core = FindImage("UnityEngine.CoreModule.dll"), game = FindImage("Gameplay.Beyond.dll");
  const auto physics = FindImage("UnityEngine.PhysicsModule.dll"), system = FindImage("mscorlib.dll");
  const void* (*result_type)(Il2CppMethod) = nullptr;
  const void* (*parameter)(Il2CppMethod, uint32_t) = nullptr;
  const void* (*field_type)(void*) = nullptr;
  void* (*type_class)(const void*) = nullptr;
  void* (*nested)(void*, void**) = nullptr;
  void* (*parent)(void*) = nullptr;
  const char* (*class_name)(void*) = nullptr;
  int32_t (*value_size)(void*, uint32_t*) = nullptr;
  uint32_t (*header_size)() = nullptr;
  uint32_t (*flags)(Il2CppMethod, uint32_t*) = nullptr;
  bool (*byref)(const void*) = nullptr;
  void (*initialize)(void*) = nullptr;
  if (!core || !game || !physics || !system
      || !ResolveExport(module, "il2cpp_method_get_return_type", &result_type)
      || !ResolveExport(module, "il2cpp_method_get_param", &parameter)
      || !ResolveExport(module, "il2cpp_field_get_type", &field_type)
      || !ResolveExport(module, "il2cpp_class_from_type", &type_class)
      || !ResolveExport(module, "il2cpp_class_get_nested_types", &nested)
      || !ResolveExport(module, "il2cpp_class_get_parent", &parent)
      || !ResolveExport(module, "il2cpp_class_get_name", &class_name)
      || !ResolveExport(module, "il2cpp_class_value_size", &value_size)
      || !ResolveExport(module, "il2cpp_object_header_size", &header_size)
      || !ResolveExport(module, "il2cpp_method_get_flags", &flags)
      || !ResolveExport(module, "il2cpp_type_is_byref", &byref)
      || !ResolveExport(module, "il2cpp_field_get_value", &field_get)
      || !ResolveExport(module, "il2cpp_runtime_class_init", &initialize)) return false;
  auto vector = class_from_name(core, "UnityEngine", "Vector3");
  auto ray = class_from_name(core, "UnityEngine", "Ray");
  auto rect = class_from_name(core, "UnityEngine", "Rect");
  auto boolean = class_from_name(system, "System", "Boolean");
  auto single = class_from_name(system, "System", "Single");
  auto integer = class_from_name(system, "System", "Int32");
  auto void_type = class_from_name(system, "System", "Void");
  auto camera = class_from_name(core, "UnityEngine", "Camera");
  auto drone = class_from_name(game, "Beyond.Gameplay", "WaterDroneAbility");
  auto thrower = class_from_name(game, "Beyond.Gameplay.InteractiveEvent", "InteractiveInstigatorControlComponent");
  auto data_type = class_from_name(game, "Beyond.Gameplay.InteractiveEvent", "EnterThrowModeData");
  auto ability_system = class_from_name(game, "Beyond.Gameplay.Core", "AbilitySystem");
  auto hit_type = class_from_name(physics, "UnityEngine", "RaycastHit");
  auto trigger = class_from_name(physics, "UnityEngine", "QueryTriggerInteraction");
  if (!vector || !ray || !rect || !boolean || !single || !integer || !void_type || !camera || !drone
      || !thrower || !data_type || !ability_system || !hit_type || !trigger) return false;
  void* aim = nullptr;
  void* iterator = nullptr;
  while (void* candidate = nested(drone, &iterator))
    if (std::strcmp(class_name(candidate), "WaterDroneAimSubComponent") == 0) aim = candidate;
  if (!aim) return false;
  uint32_t alignment = 0;
  const size_t header = header_size();
  const int data_size = value_size(data_type, &alignment), hit_size = value_size(hit_type, &alignment);
  if (header < 16 || header > 64 || data_size <= 0 || hit_size <= 0 || hit_size > 128
      || value_size(vector, &alignment) != sizeof(Vec3) || value_size(ray, &alignment) != sizeof(ToolAimRay)
      || value_size(rect, &alignment) != sizeof(ToolAimRect)) return false;
  const auto value_field = [&](void* type, const char* name, void* expected, size_t offset) {
    auto field = class_get_field_from_name(type, name);
    return field && type_class(field_type(field)) == expected && field_get_offset(field) == header + offset;
  };
  if (!value_field(ray, "m_Origin", vector, 0) || !value_field(ray, "m_Direction", vector, sizeof(Vec3))
      || !value_field(rect, "m_XMin", single, 0) || !value_field(rect, "m_YMin", single, 4)
      || !value_field(rect, "m_Width", single, 8) || !value_field(rect, "m_Height", single, 12)) return false;
  const auto method = [&](void* type, const char* name, void* result, bool is_static,
                          std::initializer_list<void*> parameters) -> Il2CppMethod {
    if (!type) return nullptr;
    auto found = FindUniqueMethod(type, name, static_cast<int>(parameters.size()));
    if (!found || bool(flags(found, nullptr) & 0x10) != is_static || type_class(result_type(found)) != result) return nullptr;
    uint32_t index = 0;
    for (void* expected : parameters) {
      if (byref(parameter(found, index)) || type_class(parameter(found, index++)) != expected) return nullptr;
    }
    return found;
  };
  auto input_manager = class_from_name(FindImage("Input.Beyond.dll"), "Beyond.Input", "InputManager");
  const auto cursor_query = method(input_manager, "get_cursorVisible", boolean, true, {});
  const auto screen = method(camera, "ScreenPointToRay", ray, false, {vector});
  const auto bomb = method(thrower, "_UpdateThrowParams", void_type, false, {});
  const auto spray = method(aim, "_UpdateWaterDroneAim", void_type, false, {});
  for (auto entry : {screen, bomb, spray, cursor_query})
    if (!entry || !compatibility::ExecutableTarget(module, NativePointer(entry))) return false;
  const auto guard = method(aim, "_ProcessDisableShootByDistance", void_type, false, {});
  const auto toggle = method(aim, "_ToggleEnableShoot", void_type, false, {boolean});
  if (guard && toggle && compatibility::ExecutableTarget(module, NativePointer(guard))
      && compatibility::ExecutableTarget(module, NativePointer(toggle))) {
    distance_guard = reinterpret_cast<Update>(NativePointer(guard));
    toggle_shoot = reinterpret_cast<decltype(toggle_shoot)>(NativePointer(toggle));
    toggle_shoot_method = static_cast<MethodInfo*>(toggle);
  }
  pixel_rect = method(camera, "get_pixelRect", rect, false, {});
  field_of_view = method(camera, "get_fieldOfView", single, false, {});
  aspect = method(camera, "get_aspect", single, false, {});
  orthographic = method(camera, "get_orthographic", boolean, false, {});
  cursor_visible = method(class_from_name(core, "UnityEngine", "Cursor"), "get_visible", boolean, true, {});
  throw_data = method(thrower, "get_throwData", data_type, false, {});
  drone_start = method(drone, "GetWaterDroneRaycastStartPos", vector, false, {});
  mouse_position = FindUniqueMethod(class_from_name(FindImage("Input.Beyond.dll"), "Beyond.Input", "InputManager"), "get_mousePosition", 0);
  if (!mouse_position || !(flags(mouse_position, nullptr) & 0x10)) return false;
  auto mouse_type = type_class(result_type(mouse_position));
  if (mouse_type != vector && mouse_type != class_from_name(core, "UnityEngine", "Vector2")) return false;
  mouse_size = value_size(mouse_type, &alignment);
  if (mouse_size != 8 && mouse_size != 12) return false;
  node_position = FindUniqueMethod(class_from_name(game, "Beyond.Gameplay.Core", "AbilitySystemUtils"), "GetNodePosition", 3);
  if (!pixel_rect || !field_of_view || !aspect || !orthographic || !cursor_visible || !throw_data || !drone_start || !node_position
      || !(flags(node_position, nullptr) & 0x10) || type_class(result_type(node_position)) != vector
      || type_class(parameter(node_position, 0)) != ability_system) return false;
  auto mount = class_get_field_from_name(data_type, "aimMountPoint");
  auto offset = class_get_field_from_name(data_type, "aimOffset");
  if (!mount || !offset || type_class(field_type(mount)) != type_class(parameter(node_position, 1))
      || value_size(type_class(field_type(mount)), &alignment) != sizeof(int)
      || type_class(field_type(offset)) != vector) return false;
  auto request_type = type_class(parameter(node_position, 2));
  const int request_size = value_size(request_type, &alignment);
  auto has_value = class_get_field_from_name(request_type, "hasValue");
  if (!has_value || type_class(field_type(has_value)) != boolean || request_size <= 0 || request_size > 128) return false;
  for (uint32_t i = 0; i < 3; ++i) if (byref(parameter(node_position, i))) return false;
  throw_mount = field_get_offset(mount); throw_offset = field_get_offset(offset);
  if (throw_mount < header || throw_mount + sizeof(int) > header + data_size
      || throw_offset < header || throw_offset + sizeof(Vec3) > header + data_size) return false;
  throw_system_field = class_get_field_from_name(thrower, "m_abilitySystem");
  for (void* type = aim; type && !spray_owner_field; type = parent(type))
    spray_owner_field = class_get_field_from_name(type, "m_ownerAbility");
  if (!throw_system_field || type_class(field_type(throw_system_field)) != ability_system
      || !spray_owner_field || type_class(field_type(spray_owner_field)) != drone) return false;
  raycast = FindUniqueMethod(class_from_name(physics, "UnityEngine", "Physics"), "Raycast", 6);
  if (!raycast || !(flags(raycast, nullptr) & 0x10) || type_class(result_type(raycast)) != boolean) return false;
  const std::array<void*, 6> ray_args{vector, vector, hit_type, single, integer, trigger};
  for (uint32_t i = 0; i < ray_args.size(); ++i)
    if (type_class(parameter(raycast, i)) != ray_args[i] || byref(parameter(raycast, i)) != (i == 2)) return false;
  auto hit_field = class_get_field_from_name(hit_type, "m_Point");
  if (!hit_field || type_class(field_type(hit_field)) != vector || field_get_offset(hit_field) < header
      || field_get_offset(hit_field) + sizeof(Vec3) > header + hit_size) return false;
  hit_point = field_get_offset(hit_field) - header;
  auto layers = class_from_name(game, "Beyond.Gameplay", "LayerDef");
  if (!layers) return false;
  initialize(layers); layer_mask = 0;
  for (const char* name : {"ALL_STATIC_SCENE_WITH_TERRAIN_LAYER_MASK", "BUILDING_LAYER_MASK", "PHYSICS_LAYER_MASK", "INTERACTIVE_LAYER_MASK", "ENEMY_LAYER_MASK"}) {
    auto field = class_get_field_from_name(layers, name);
    if (!field || type_class(field_type(field)) != integer) return false;
    int value = 0; static_get(field, &value); layer_mask |= value;
  }
  for (const char* name : {"CHARACTER_LAYER_MASK", "ABILITY_ENTITY_LAYER_MASK", "PROJECTILE_LAYER_MASK"}) {
    auto field = class_get_field_from_name(layers, name);
    if (!field || type_class(field_type(field)) != integer) return false;
    int value = 0; static_get(field, &value); layer_mask &= ~value;
  }
  auto ignore = class_get_field_from_name(trigger, "Ignore");
  if (!ignore || !layer_mask) return false;
  static_get(ignore, &ignore_triggers);
  native_cursor_visible = reinterpret_cast<CursorVisible>(NativePointer(cursor_query));
  screen_ray = reinterpret_cast<ScreenRay>(NativePointer(screen));
  update = {reinterpret_cast<Update>(NativePointer(bomb)), reinterpret_cast<Update>(NativePointer(spray))};
  aim_type = FindUniqueMethod(drone, "get_aimType", 0);
  aim_hit_field = class_get_field_from_name(drone, "m_hitPoint");
  aim_range_field = class_get_field_from_name(drone, "m_waterMaxDistance");
  real_hit_field = class_get_field_from_name(drone, "m_lastAimRealHitPoint");
  real_diff_field = class_get_field_from_name(drone, "m_lastAimRealHitDiff");
  diagnostics_ready = aim_type && !(flags(aim_type, nullptr) & 0x10)
      && value_size(type_class(result_type(aim_type)), &alignment) == sizeof(int)
      && aim_hit_field && type_class(field_type(aim_hit_field)) == vector
      && aim_range_field && type_class(field_type(aim_range_field)) == single
      && real_hit_field && type_class(field_type(real_hit_field)) == vector
      && real_diff_field && type_class(field_type(real_diff_field)) == boolean;
  aim_codes.fill(-1);
  if (diagnostics_ready) {
    for (size_t i = 0; i < aim_names.size(); ++i)
      if (auto field = class_get_field_from_name(type_class(result_type(aim_type)), aim_names[i])) static_get(field, &aim_codes[i]);
  }
  resolved = true;
  return true;
}
}
