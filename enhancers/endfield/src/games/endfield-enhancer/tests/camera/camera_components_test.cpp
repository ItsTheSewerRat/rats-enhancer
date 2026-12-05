#define NOMINMAX
#include <Windows.h>
#include <cassert>
#include <cstring>
#include <vector>
#include <iostream>
using Il2CppMethod = void*;
using Il2CppImage = void*;
static int owner, type, bool_class, component, components, other;
struct Method {
  const char* name = "GetComponentsInChildren";
  std::vector<void*> params{&type, &bool_class};
  void* result = &components;
  bool generic = false;
  uint32_t flags = 0;
};
static std::vector<Method> candidates;
static bool missing_export = false;
void* FindImage(const char*) { return &owner; }
void* class_from_name(void*, const char*, const char* name) {
  if (!std::strcmp(name, "GameObject")) return &owner;
  if (!std::strcmp(name, "Type")) return &type;
  if (!std::strcmp(name, "Boolean")) return &bool_class;
  if (!std::strcmp(name, "Component")) return &component;
  return nullptr;
}
void* Methods(void*, void** iterator) {
  const auto i = reinterpret_cast<uintptr_t>(*iterator);
  if (i >= candidates.size()) return nullptr;
  *iterator = reinterpret_cast<void*>(i + 1);
  return &candidates[i];
}
const char* Name(void* p) { return static_cast<Method*>(p)->name; }
uint32_t Count(void* p) { return static_cast<Method*>(p)->params.size(); }
const void* Parameter(void* p, uint32_t i) { return static_cast<Method*>(p)->params.at(i); }
const void* Result(void* p) { return static_cast<Method*>(p)->result; }
void* TypeClass(const void* p) { return const_cast<void*>(p); }
void* ArrayClass(void* p, uint32_t rank) { return p == &component && rank == 1 ? &components : nullptr; }
uint32_t Flags(void* p, uint32_t*) { return static_cast<Method*>(p)->flags; }
bool Generic(void* p) { return static_cast<Method*>(p)->generic; }
template<class T> bool ResolveExport(HMODULE, const char* name, T* target) {
  if (missing_export) return false;
#define EXPORT(key, function) if (!std::strcmp(name, key)) { *target = reinterpret_cast<T>(function); return true; }
  EXPORT("il2cpp_class_get_methods", Methods)
  EXPORT("il2cpp_method_get_name", Name)
  EXPORT("il2cpp_method_get_param_count", Count)
  EXPORT("il2cpp_method_get_param", Parameter)
  EXPORT("il2cpp_method_get_return_type", Result)
  EXPORT("il2cpp_class_from_type", TypeClass)
  EXPORT("il2cpp_array_class_get", ArrayClass)
  EXPORT("il2cpp_method_get_flags", Flags)
  EXPORT("il2cpp_method_is_generic", Generic)
#undef EXPORT
  return false;
}
#include "../../camera/camera_components.hpp"
int main() {
  Method generic; generic.generic = true; generic.params = {&bool_class, &other}; generic.result = &other;
  candidates = {generic, Method{}};
  assert(FindComponentsInChildren(&owner) == &candidates[1]);
  candidates = {Method{}, generic};
  assert(FindComponentsInChildren(&owner) == &candidates[0]);
  candidates = {Method{}, Method{}};
  assert(!FindComponentsInChildren(&owner));
  candidates = {generic};
  assert(!FindComponentsInChildren(&owner));
  candidates = {Method{}}; candidates[0].params[0] = &bool_class;
  assert(!FindComponentsInChildren(&owner));
  candidates = {Method{}}; candidates[0].result = &other;
  assert(!FindComponentsInChildren(&owner));
  candidates = {Method{}}; candidates[0].flags = 0x10;
  assert(!FindComponentsInChildren(&owner));
  candidates = {Method{}}; missing_export = true;
  assert(!FindComponentsInChildren(&owner));
  std::cout << "Passed typed component lookup overload, ambiguity and signature checks\n";
}
