#pragma once

namespace auto_yaw {
using NeedYaw = bool (*)(void*, void*, MethodInfo*);
inline NeedYaw module_need = nullptr, legacy_need = nullptr;

inline bool Suppress(void* entity) {
  const Values v = ReadValues();
  return v.first_person && v.first_person_movement && head_root && Context(v)
         && entity && Invoke(character_method, nullptr) == entity;
}

inline bool HookedModule(void* module, void* entity, MethodInfo* method) {
  return !Suppress(entity) && module_need(module, entity, method);
}

inline bool HookedLegacy(void* controller, void* entity, MethodInfo* method) {
  return !Suppress(entity) && legacy_need(controller, entity, method);
}
}
