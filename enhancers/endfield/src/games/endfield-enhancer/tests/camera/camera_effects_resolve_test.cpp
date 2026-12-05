#define NOMINMAX
#include <Windows.h>
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <string>
#include <stdexcept>
#include <vector>
#include <iostream>
using Il2CppMethod = void*;
using Il2CppImage = void*;
struct Root { void* p = nullptr; Root(void* p = nullptr): p(p) {} void* Get() const { return p; } };
Root visual_transform;
void* parent_transform = nullptr;
bool Alive(void* p) { return p != nullptr; }
void* Call(void*, void* = nullptr, void** = nullptr) { return nullptr; }
template<class T> T Value(void*, void*, void** = nullptr) { return {}; }
template<class T> T Read(const void*, size_t) { return {}; }
void* object_class(void* p) { return p; }
bool assignable(void* a, void* b) { return a == b; }
static int instance, manager, game_instance, transform, buckets, bucket, list, count_method, item_method, refresh, instance_id;
struct Field { void* type; bool is_static = false; } manager_f{&manager,true}, target_f{&transform}, rotation_f{&transform}, buckets_f{&buckets}, list_f{&list}, duplicate_f{&list};
static std::vector<Field*> bucket_fields{&list_f};
void* class_from_name(void*, const char*, const char* name) {
  if (!std::strcmp(name,"EffectInstance")) return &instance;
  if (!std::strcmp(name,"EffectManager")) return &manager;
  if (!std::strcmp(name,"GameInstance")) return &game_instance;
  if (!std::strcmp(name,"Transform")) return &transform;
  return nullptr;
}
void* class_get_field_from_name(void*, const char* name) {
  if (!std::strcmp(name,"effectManager")) return &manager_f;
  if (!std::strcmp(name,"m_followTarget")) return &target_f;
  if (!std::strcmp(name,"m_followTargetRot")) return &rotation_f;
  if (!std::strcmp(name,"m_activeEffects")) return &buckets_f;
  return nullptr;
}
void* FindMethod(void*, const char*, const char*, const char* name, int) { return !std::strcmp(name,"ManualUpdateFollow") ? &refresh : &instance_id; }
void GetField(void*,void*,void*) {}
void SetField(void*,void*,void*) {}
void GetStatic(void*,void*) {}
const void* FieldType(void* p) { return static_cast<Field*>(p)->type; }
void* TypeClass(const void* p) { return const_cast<void*>(p); }
const void* ReturnType(void* p) { return p == &item_method ? &instance : nullptr; }
void* Element(void*) { return &bucket; }
void* Fields(void*,void** it) { auto i=reinterpret_cast<uintptr_t>(*it); if(i>=bucket_fields.size())return nullptr; *it=reinterpret_cast<void*>(i+1);return bucket_fields[i]; }
int TypeKind(const void* p) { return p == &buckets ? 0x1d : 0; }
uintptr_t Length(void*) { return 0; }
void* Method(void* klass,const char* name,int) { if(klass!=&list)return nullptr;return !std::strcmp(name,"get_Count") ? &count_method : &item_method; }
int Flags(void* p) { return static_cast<Field*>(p)->is_static ? 0x10 : 0; }
template<class T> bool ResolveExport(HMODULE,const char* name,T* target) {
#define EXPORT(key,fn) if(!std::strcmp(name,key)){*target=reinterpret_cast<T>(fn);return true;}
  EXPORT("il2cpp_field_get_value",GetField)
  EXPORT("il2cpp_field_set_value_object",SetField)
  EXPORT("il2cpp_field_get_type",FieldType)
  EXPORT("il2cpp_class_from_type",TypeClass)
  EXPORT("il2cpp_method_get_return_type",ReturnType)
  EXPORT("il2cpp_class_get_element_class",Element)
  EXPORT("il2cpp_class_get_fields",Fields)
  EXPORT("il2cpp_type_get_type",TypeKind)
  EXPORT("il2cpp_array_length",Length)
  EXPORT("il2cpp_class_get_method_from_name",Method)
  EXPORT("il2cpp_field_static_get_value",GetStatic)
  EXPORT("il2cpp_field_get_flags",Flags)
#undef EXPORT
  return false;
}
#include "../../camera/camera_effects.hpp"
int main() {
  assert(effects::Resolve(&game_instance,&transform));
  effects::Restore();
  assert(effects::Resolve(&game_instance,&transform));
  assert(effects::list_field==&list_f);
  bucket_fields={&list_f,&duplicate_f};
  assert(!effects::Resolve(&game_instance,&transform));
  assert(effects::list_field==&list_f);
  bucket_fields.clear();
  assert(!effects::Resolve(&game_instance,&transform));
  bucket_fields={&duplicate_f};
  assert(effects::Resolve(&game_instance,&transform));
  assert(effects::list_field==&duplicate_f);
  assert(effects::Resolve(&game_instance,&transform));
  std::cout << "Passed effects resolver reactivation and duplicate rejection\n";
}
