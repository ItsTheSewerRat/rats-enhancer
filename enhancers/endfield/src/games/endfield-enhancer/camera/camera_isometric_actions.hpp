#pragma once

namespace isometric_input {
inline bool actions_resolved = false;
inline Il2CppMethod input_instance, action_key, button_action, using_controller;
inline void* binding_action_field = nullptr;
inline void* (*field_object)(void*, void*) = nullptr;
inline int action_level = 0;

inline bool ResolveActions() {
  if (actions_resolved) return true;
  // These camera exports are initialized by Resolve(), after ResolveApi().
  if (!static_get || !class_from_name || !class_get_field_from_name) return false;
  const auto module = GetModuleHandleW(L"GameAssembly.dll");
  const auto image = FindImage("Input.Beyond.dll");
  if (!image) return false;
  auto manager = class_from_name(image, "Beyond.Input", "InputManager");
  auto keys = class_from_name(image, "Beyond.Input", "KeyboardKeyCode");
  auto level = class_from_name(image, "Beyond.Input", "InputSettingLevel");
  auto binding = class_from_name(image, "Beyond.Input", "InputBindingInfo");
  const void* (*return_type)(Il2CppMethod) = nullptr;
  const void* (*parameter_type)(Il2CppMethod, uint32_t) = nullptr;
  const void* (*field_type)(void*) = nullptr;
  const void* (*enum_base)(void*) = nullptr;
  void* (*type_class)(const void*) = nullptr;
  int (*kind)(const void*) = nullptr;
  uint32_t (*flags)(Il2CppMethod, uint32_t*) = nullptr;
  if (!manager || !keys || !level || !binding
      || !ResolveExport(module, "il2cpp_method_get_return_type", &return_type)
      || !ResolveExport(module, "il2cpp_method_get_param", &parameter_type)
      || !ResolveExport(module, "il2cpp_field_get_type", &field_type)
      || !ResolveExport(module, "il2cpp_class_enum_basetype", &enum_base)
      || !ResolveExport(module, "il2cpp_class_from_type", &type_class)
      || !ResolveExport(module, "il2cpp_type_get_type", &kind)
      || !ResolveExport(module, "il2cpp_method_get_flags", &flags)
      || !ResolveExport(module, "il2cpp_field_get_value_object", &field_object)) return false;
  action_key = FindUniqueMethod(manager, "GetActionKeyboardKeyCode", 4);
  binding_action_field = class_get_field_from_name(binding, "playerActionId");
  if (!action_key || !binding_action_field || (flags(action_key, nullptr) & 0x10)
      || type_class(return_type(action_key)) != keys || kind(enum_base(keys)) != 8
      || kind(enum_base(level)) != 8 || kind(field_type(binding_action_field)) != 14
      || kind(parameter_type(action_key, 0)) != 14
      || kind(parameter_type(action_key, 1)) != 2 || kind(parameter_type(action_key, 2)) != 2
      || type_class(parameter_type(action_key, 3)) != level) return false;
  input_instance = freecam::look::Method(manager, "get_instance", 0, true);
  using_controller = freecam::look::Method(manager, "get_usingController", 2);
  button_action = freecam::look::Method(class_from_name(FindImage("UI.Beyond.dll"), "Beyond.UI", "UIButton"),
                                      "get_bindingViewActionId", 14);
  auto pending = class_get_field_from_name(level, "Pending");
  if (!pending) return false;
  static_get(pending, &action_level);
  // Named enum values only; no low-level keyboard queries are hooked here.
  for (int vk = 1; vk < 256; ++vk) {
    std::string name;
    if (vk >= 'A' && vk <= 'Z') name = static_cast<char>(vk);
    else if (vk >= '0' && vk <= '9') name = "Alpha" + std::string(1, static_cast<char>(vk));
    else if (vk >= VK_F1 && vk <= VK_F12) name = "F" + std::to_string(vk - VK_F1 + 1);
    else switch (vk) {
      case VK_SPACE: name = "Space"; break;
      case VK_TAB: name = "Tab"; break;
      case VK_UP: name = "UpArrow"; break;
      case VK_DOWN: name = "DownArrow"; break;
      case VK_LEFT: name = "LeftArrow"; break;
      case VK_RIGHT: name = "RightArrow"; break;
      default: break;
    }
    native_keys[vk] = 0;
    if (auto field = name.empty() ? nullptr : class_get_field_from_name(keys, name.c_str()))
      static_get(field, &native_keys[vk]);
  }
  actions_resolved = native_keys['Q'] && native_keys['E'];
  return actions_resolved;
}

inline bool BlockAction(void* object, bool button) {
  const Values v = ReadValues();
  const auto stamp = isometric_gameplay_stamp.load(std::memory_order_acquire);
  if (!object || !actions_resolved || !v.isometric || !allowed.load()
      || !stamp || GetTickCount64() - stamp >= 250 || cleanup_requested.load()) return false;
  // Do not even inspect native actions when neither rotation chord is active.
  const int held_modifiers = modifiers.load();
  const int left = left_binding.load(), right = right_binding.load();
  if (!((left & 255) && (left & ~255) == held_modifiers)
      && !((right & 255) && (right & ~255) == held_modifiers)) return false;
  try {
    movement::Root action(button ? movement::Call(button_action, object) : field_object(binding_action_field, object));
    if (!action.Get() || string_length(action.Get()) <= 0) return false;
    movement::Root manager(movement::Call(input_instance));
    if (!manager.Get()) return false;
    if (movement::Value<bool>(using_controller, manager.Get())) return false;
    for (bool primary : {true, false}) {
      bool modify = false;
      void* args[]{action.Get(), &modify, &primary, &action_level};
      const int key = movement::Value<int>(action_key, manager.Get(), args);
      for (int binding : {left, right})
        if ((binding & 255) && (binding & ~255) == held_modifiers
            && native_keys[binding & 255] && key == native_keys[binding & 255]) return true;
    }
  } catch (...) {
    // A disappearing scene/UI object must retain normal native dispatch.
  }
  return false;
}
}
