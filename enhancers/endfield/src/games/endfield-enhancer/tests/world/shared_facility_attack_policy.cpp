#include "../../world/shared_facility_attack_policy.hpp"

#include <cassert>
#include <string>

int main() {
  using namespace endfield::shared_facilities::combat;
  Snapshot state{{10, 20}, 2000, {}};
  assert(ParseEntities("2:1,1:1,2:1,4294967295:4294967295", &state.entities));
  assert(state.entities.size() == 3);
  assert(state.Blocks((uint64_t{1} << 32) | 2, {10, 20}, 1999));
  assert(state.Blocks(UINT64_MAX, {10, 20}, 1999));
  assert(!state.Blocks((uint64_t{2} << 32) | 2, {10, 20}, 1999));
  assert(!state.Blocks((uint64_t{1} << 32) | 3, {10, 20}, 1999));
  assert(!state.Blocks(UINT64_MAX, {11, 20}, 1999));
  assert(!state.Blocks(UINT64_MAX, {10, 21}, 1999));
  assert(!state.Blocks(UINT64_MAX, {10, 20}, 2000));
  const auto saved = state.entities;
  for (auto input : {"0:1", "1:0", "1:", ":1", "1:1,", "1:1,2:x", "-1:1", "1:1x", "4294967296:1", "1:4294967296", " 1:1"}) {
    assert(!ParseEntities(input, &state.entities));
    assert(state.entities == saved);
  }
  std::string oversized = "1:1";
  for (int i = 0; i < 8192; ++i) oversized += ",1:1";
  assert(!ParseEntities(oversized, &state.entities));
  assert(state.entities == saved);
  assert(ParseEntities("", &state.entities));
  assert(!state.Blocks(UINT64_MAX, {10, 20}, 1999));
  state = {{0, 20}, 2000, {UINT64_MAX}};
  assert(!state.Blocks(UINT64_MAX, {0, 20}, 1999));
}
