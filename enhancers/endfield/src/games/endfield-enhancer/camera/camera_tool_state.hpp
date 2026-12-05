#pragma once

namespace tool_state {
inline void* battle_field = nullptr;
inline Il2CppMethod throwing, spraying, input_instance, cursor_request;
inline Il2CppMethod player, using_tool, is_special;
inline void *general_field = nullptr, *using_field = nullptr;
inline void (*field_get)(void*, void*, void*) = nullptr;
inline size_t using_has_value = 0, using_value = 0;
inline bool special_active = false, special_resolved = false;
inline movement::Root cursor_manager, cursor_key;
inline bool cursor_owned = false, resolved = false;
inline bool throw_active = false, spray_active = false;
inline ULONGLONG retry_after = 0;

inline bool Resolve() {
  if (resolved) return true;
  if (GetTickCount64() < retry_after) return false;
  retry_after = GetTickCount64() + 2000;
  const auto module = GetModuleHandleW(L"GameAssembly.dll");
  const void* (*result_type)(Il2CppMethod) = nullptr;
  const void* (*parameter)(Il2CppMethod, uint32_t) = nullptr;
  const void* (*field_type)(void*) = nullptr;
  void* (*type_class)(const void*) = nullptr;
  void* (*parent)(void*) = nullptr;
  uint32_t (*method_flags)(Il2CppMethod, uint32_t*) = nullptr;
  uint32_t (*field_flags)(void*) = nullptr;
  if (!ResolveExport(module, "il2cpp_method_get_return_type", &result_type)
      || !ResolveExport(module, "il2cpp_method_get_param", &parameter)
      || !ResolveExport(module, "il2cpp_field_get_type", &field_type)
      || !ResolveExport(module, "il2cpp_class_from_type", &type_class)
      || !ResolveExport(module, "il2cpp_class_get_parent", &parent)
      || !ResolveExport(module, "il2cpp_method_get_flags", &method_flags)
      || !ResolveExport(module, "il2cpp_field_get_flags", &field_flags)) return false;
  const auto game = FindImage("Gameplay.Beyond.dll"), system = FindImage("mscorlib.dll");
  const auto world = class_from_name(game, "Beyond.Gameplay.Core", "GameWorld");
  const auto battle = class_from_name(game, "Beyond.Gameplay.Core", "BattleManager");
  const auto input = class_from_name(FindImage("Input.Beyond.dll"), "Beyond.Input", "InputManager");
  const auto boolean = class_from_name(system, "System", "Boolean");
  const auto string = class_from_name(system, "System", "String");
  const auto void_type = class_from_name(system, "System", "Void");
  if (!world || !battle || !input || !boolean || !string || !void_type) return false;
  battle_field = class_get_field_from_name(world, "battle");
  if (!battle_field || !(field_flags(battle_field) & 0x10) || type_class(field_type(battle_field)) != battle) return false;
  throwing = FindUniqueMethod(battle, "get_inThrowMode", 0);
  spraying = FindUniqueMethod(battle, "get_inWaterDroneMode", 0);
  for (auto query : {throwing, spraying})
    if (!query || (method_flags(query, nullptr) & 0x10) || type_class(result_type(query)) != boolean) return false;
  for (void* type = input; type; type = parent(type)) {
    input_instance = FindUniqueMethod(type, "get_instance", 0);
    if (input_instance) break;
  }
  cursor_request = FindUniqueMethod(input, "SetCursorShowRequest", 2);
  if (!input_instance || !(method_flags(input_instance, nullptr) & 0x10)
      || !cursor_request
      || (method_flags(cursor_request, nullptr) & 0x10) || type_class(result_type(cursor_request)) != void_type
      || type_class(parameter(cursor_request, 0)) != string || type_class(parameter(cursor_request, 1)) != boolean) return false;
  const auto resolve_special = [&]() {
  const auto general = class_from_name(game, "Beyond.Gameplay", "GeneralAbilitySystem");
  player = FindUniqueMethod(class_from_name(game, "Beyond.Gameplay", "GameInstance"), "get_player", 0);
  if (!general || !player || !(method_flags(player, nullptr) & 0x10)
      || !ResolveExport(module, "il2cpp_field_get_value", &field_get)) return false;
  general_field = class_get_field_from_name(type_class(result_type(player)), "generalAbilitySystem");
  using_field = class_get_field_from_name(general, "m_usingAbilityType");
  using_tool = FindUniqueMethod(general, "get_isInUsingState", 0);
  if (!general_field || type_class(field_type(general_field)) != general || !using_field
      || !using_tool || (method_flags(using_tool, nullptr) & 0x10)
      || type_class(result_type(using_tool)) != boolean) return false;
  uint32_t (*header_size)() = nullptr;
  int32_t (*value_size)(void*, uint32_t*) = nullptr;
  void* (*methods)(void*, void**) = nullptr;
  const char* (*method_name)(void*) = nullptr;
  uint32_t (*parameter_count)(void*) = nullptr;
  if (!ResolveExport(module, "il2cpp_object_header_size", &header_size)
      || !ResolveExport(module, "il2cpp_class_value_size", &value_size)
      || !ResolveExport(module, "il2cpp_class_get_methods", &methods)
      || !ResolveExport(module, "il2cpp_method_get_name", &method_name)
      || !ResolveExport(module, "il2cpp_method_get_param_count", &parameter_count)) return false;
  const auto nullable = type_class(field_type(using_field));
  const auto has = class_get_field_from_name(nullable, "hasValue"), value = class_get_field_from_name(nullable, "value");
  uint32_t alignment = 0;
  const int size = value_size(nullable, &alignment);
  if (!has || !value || type_class(field_type(has)) != boolean || size <= 0 || size > 16
      || value_size(type_class(field_type(value)), &alignment) != sizeof(int)
      || field_get_offset(has) < header_size() || field_get_offset(value) < header_size()) return false;
  using_has_value = field_get_offset(has) - header_size();
  using_value = field_get_offset(value) - header_size();
  if (using_has_value + sizeof(bool) > size || using_value + sizeof(int) > size) return false;
  const auto integer = class_from_name(system, "System", "Int32");
  void* iterator = nullptr;
  is_special = nullptr;
  while (auto candidate = methods(general, &iterator)) {
    if (std::strcmp(method_name(candidate), "IsTempAbility") || parameter_count(candidate) != 1
        || type_class(parameter(candidate, 0)) != integer) continue;
    if (is_special || (method_flags(candidate, nullptr) & 0x10) || type_class(result_type(candidate)) != boolean) return false;
    is_special = candidate;
  }
  return is_special != nullptr;
  };
  special_resolved = resolve_special();
  resolved = true;
  return true;
}

inline bool ReleaseCursor() {
  if (cursor_owned) {
    try {
      bool show = false;
      void* args[]{cursor_key.Get(), &show};
      movement::Call(cursor_request, cursor_manager.Get(), args);
      cursor_owned = false;
    } catch (...) { return false; }
  }
  cursor_manager = movement::Root();
  cursor_key = movement::Root();
  return true;
}

// Called on the game thread. Own only our named request; preserve vanilla Alt
// and every native UI cursor request when a tool ends or the mode changes.
inline void Update(bool gameplay, bool cursor_aim_ready = true) {
  special_active = false;
  throw_active = spray_active = false;
  bool show = false;
  try {
    if (gameplay && Resolve()) {
      void* value = nullptr;
      static_get(battle_field, &value);
      movement::Root battle(value);
      if (special_resolved) {
      movement::Root current_player(movement::Call(player));
      void* value_general = nullptr;
      if (current_player.Get()) field_get(current_player.Get(), general_field, &value_general);
      movement::Root general(value_general);
      if (general.Get() && movement::Value<bool>(using_tool, general.Get())) {
        alignas(16) std::array<unsigned char, 16> ability{};
        field_get(general.Get(), using_field, ability.data());
        if (Read<bool>(ability.data(), using_has_value)) {
          int type = Read<int>(ability.data(), using_value);
          void* args[]{&type};
          special_active = movement::Value<bool>(is_special, general.Get(), args);
        }
      }
      }
      if (battle.Get()) {
        throw_active = movement::Value<bool>(throwing, battle.Get());
        spray_active = movement::Value<bool>(spraying, battle.Get());
        show = ReadValues().isometric && cursor_aim_ready && isometric_input::allowed.load()
               && !special_active && (throw_active || spray_active);
      }
    }
    if (show && !cursor_owned) {
      cursor_manager = movement::Root(movement::Call(input_instance));
      cursor_key = movement::Root(movement::new_string("RenoDXToolAim"));
      if (cursor_manager.Get() && cursor_key.Get()) {
        void* args[]{cursor_key.Get(), &show};
        movement::Call(cursor_request, cursor_manager.Get(), args);
        cursor_owned = true;
      }
    }
  } catch (...) { show = false; }
  if (!show) ReleaseCursor();
}
}
