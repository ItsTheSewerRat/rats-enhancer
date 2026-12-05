#pragma once
namespace isometric_input {
using KeyQuery = bool (*)(int, MethodInfo*);
inline std::array<KeyQuery, 3> query{};
inline std::array<int, 256> native_keys{};
inline std::atomic_int left_binding{0}, right_binding{0}, modifiers{0};
inline std::atomic_bool allowed{false}, ready{false};

template <size_t Index>
inline bool HookedKey(int key, MethodInfo* method) {
  const Values v = ReadValues();
  const auto stamp = isometric_gameplay_stamp.load(std::memory_order_acquire);
  if (v.isometric && v.isometric_arpg && allowed.load() && stamp && GetTickCount64() - stamp < 250
      && !cleanup_requested.load() && !freecam::requested.load() && !freecam::active.load()) {
    for (int binding : {left_binding.load(), right_binding.load()})
      if ((binding & 255) && (binding & ~255) == modifiers.load()
          && native_keys[binding & 255] && key == native_keys[binding & 255]) return false;
  }
  return query[Index](key, method);
}
inline bool Resolve() {
  const auto image = FindImage("Input.Beyond.dll");
  const auto module = GetModuleHandleW(L"GameAssembly.dll");
  auto type = class_from_name(image, "Beyond.Input", "KeyboardHandler");
  auto keys = class_from_name(image, "Beyond.Input", "KeyboardKeyCode");
  const void* (*return_type)(Il2CppMethod) = nullptr;
  const void* (*parameter_type)(Il2CppMethod, uint32_t) = nullptr;
  void* (*type_class)(const void*) = nullptr;
  int (*kind)(const void*) = nullptr;
  uint32_t (*flags)(Il2CppMethod, uint32_t*) = nullptr;
  if (!type || !keys || !ResolveExport(module, "il2cpp_method_get_return_type", &return_type)
      || !ResolveExport(module, "il2cpp_method_get_param", &parameter_type)
      || !ResolveExport(module, "il2cpp_class_from_type", &type_class)
      || !ResolveExport(module, "il2cpp_type_get_type", &kind)
      || !ResolveExport(module, "il2cpp_method_get_flags", &flags)) return false;
  const char* names[]{"GetKey", "GetKeyDown", "GetKeyUp"};
  for (size_t i = 0; i < query.size(); ++i) {
    const auto method = FindUniqueMethod(type, names[i], 1);
    if (!method || !(flags(method, nullptr) & 0x10) || kind(return_type(method)) != 2
        || type_class(parameter_type(method, 0)) != keys
        || !compatibility::ExecutableTarget(module, NativePointer(method))) return false;
    query[i] = reinterpret_cast<KeyQuery>(NativePointer(method));
  }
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
    if (auto field = name.empty() ? nullptr : class_get_field_from_name(keys, name.c_str())) static_get(field, &native_keys[vk]);
  }
  return native_keys['Q'] && native_keys['E'];
}
}
