#include "../world/shared_facility_combat.hpp"
#include <cassert>

using namespace endfield::shared_facilities::combat;
static World world{1, 2};
static NullableUnitId unit{1, {}, {42, 73}};
static uint64_t entity = (uint64_t{9} << 32) | 17;
static bool found = true;
static int getter_calls = 0, lookup_calls = 0;

int main() {
  int component = 0;  // No historical +0x1a8 storage is available.
  get_world = [](auto*) { return world; };
  get_unit_id = [](NullableUnitId* output, void* object, auto*) {
    assert(object);
    ++getter_calls;
    *static_cast<int*>(object) = 1;  // Lazy getter initialization must run.
    *output = unit;
    return output;
  };
  try_get_entity = [](UnitId id, uint64_t* output, auto*) {
    assert(id.map_id == 42 && id.factory_unit_id == 73);
    ++lookup_calls;
    *output = found ? entity : 0;
    return found;
  };
  auto current = std::make_shared<Snapshot>();
  current->world = world;
  current->expires = GetTickCount64() + 60000;
  current->entities = {entity};
  snapshot.store(current);
  assert(!Blocked(&component) && getter_calls == 0);
  enabled = true;
  assert(Blocked(&component) && component == 1 && lookup_calls == 1);
  unit.has_value = 0;
  assert(!Blocked(&component) && lookup_calls == 1);
  unit.has_value = 1;
  found = false;
  assert(!Blocked(&component));
  found = true;
  entity += uint64_t{1} << 32;  // Recycled ECS index, different generation.
  assert(!Blocked(&component));
  entity -= uint64_t{1} << 32;
  world.types = 3;
  auto calls = getter_calls;
  assert(!Blocked(&component) && getter_calls == calls);
  world.types = 2;
  current->expires = GetTickCount64();
  assert(!Blocked(&component) && getter_calls == calls);
  snapshot.store(nullptr);
  assert(!Blocked(&component));
}
