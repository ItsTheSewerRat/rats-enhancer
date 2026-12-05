#pragma once

// Both camera motion and head hiding need the non-generic (Type, bool) overload.
inline Il2CppMethod FindComponentsInChildren(Il2CppImage unity) {
  const auto system = FindImage("mscorlib.dll");
  void* owner = class_from_name(unity, "UnityEngine", "GameObject");
  void* type = class_from_name(system, "System", "Type");
  void* boolean = class_from_name(system, "System", "Boolean");
  void* component = class_from_name(unity, "UnityEngine", "Component");
  void* (*methods)(void*, void**) = nullptr;
  const char* (*name)(void*) = nullptr;
  uint32_t (*count)(void*) = nullptr;
  const void* (*parameter)(void*, uint32_t) = nullptr;
  const void* (*result)(void*) = nullptr;
  void* (*type_class)(const void*) = nullptr;
  void* (*array_class)(void*, uint32_t) = nullptr;
  uint32_t (*flags)(void*, uint32_t*) = nullptr;
  bool (*generic)(void*) = nullptr;
  const auto module = GetModuleHandleW(L"GameAssembly.dll");
  if (!owner || !type || !boolean || !component
      || !ResolveExport(module, "il2cpp_class_get_methods", &methods)
      || !ResolveExport(module, "il2cpp_method_get_name", &name)
      || !ResolveExport(module, "il2cpp_method_get_param_count", &count)
      || !ResolveExport(module, "il2cpp_method_get_param", &parameter)
      || !ResolveExport(module, "il2cpp_method_get_return_type", &result)
      || !ResolveExport(module, "il2cpp_class_from_type", &type_class)
      || !ResolveExport(module, "il2cpp_array_class_get", &array_class)
      || !ResolveExport(module, "il2cpp_method_get_flags", &flags)
      || !ResolveExport(module, "il2cpp_method_is_generic", &generic)) return nullptr;
  void* components = array_class(component, 1);
  if (!components) return nullptr;
  void* found = nullptr;
  void* iterator = nullptr;
  while (void* method = methods(owner, &iterator)) {
    const char* candidate = name(method);
    if (!candidate || std::strcmp(candidate, "GetComponentsInChildren") != 0
        || count(method) != 2 || generic(method) || (flags(method, nullptr) & 0x10)
        || type_class(parameter(method, 0)) != type
        || type_class(parameter(method, 1)) != boolean
        || type_class(result(method)) != components) continue;
    if (found) return nullptr;
    found = method;
  }
  return found;
}
