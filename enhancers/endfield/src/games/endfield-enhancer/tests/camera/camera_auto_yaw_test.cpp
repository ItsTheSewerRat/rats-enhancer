#include <cassert>
#include <cstdint>
#include <initializer_list>

struct MethodInfo {};
struct Values {
  bool first_person = true, first_person_movement = true;
} values;
inline uint32_t head_root = 1;
inline int player, other, owner;
inline bool context_active = true, native_result = true;
inline int calls = 0;
inline void* character_method = &player;
inline Values ReadValues() { return values; }
inline void* Context(const Values&) { return context_active ? &owner : nullptr; }
inline void* Invoke(void*, void*) { return &player; }
#include "../../camera/camera_auto_yaw.hpp"

int main() {
  auto_yaw::module_need = auto_yaw::legacy_need = [](void* self, void* entity, MethodInfo*) {
    assert(self == &owner && (entity == &player || entity == &other));
    ++calls;
    return native_result;
  };
  for (auto hook : {auto_yaw::HookedModule, auto_yaw::HookedLegacy}) {
    calls = 0;
    assert(!hook(&owner, &player, nullptr) && calls == 0);
    assert(hook(&owner, &other, nullptr) && calls == 1);
    values.first_person_movement = false;
    assert(hook(&owner, &player, nullptr) && calls == 2);
    values.first_person_movement = true;
    values.first_person = false;
    assert(hook(&owner, &player, nullptr) && calls == 3);
    values.first_person = true;
    context_active = false;
    assert(hook(&owner, &player, nullptr) && calls == 4);
    context_active = true;
    head_root = 0;
    assert(hook(&owner, &player, nullptr) && calls == 5);
    native_result = false;
    assert(!hook(&owner, &player, nullptr) && calls == 6);
    native_result = true;
    head_root = 1;
    assert(!hook(&owner, &player, nullptr) && calls == 6);
  }
}
