#include "lens_trigger_result.hpp"
#include <cassert>
#include <limits>

int main() {
  LensTriggerResult hit{true, 10, {}};
  hit.pose[0] = 1.f;
  hit.pose[32] = .45f;
  auto current = hit.pose;
  assert(hit.AppliesTo(current, 10));
  assert(hit.AppliesTo(current, 13));
  assert(!hit.AppliesTo(current, 14));
  assert(!hit.AppliesTo(current, 9));
  // Size, softness and outside opacity cannot turn the trigger into the mask.
  for (auto index : {3, 6, 7, 8, 9}) current[index] = 99.f;
  assert(hit.AppliesTo(current, 11));
  for (auto index : {20, 21, 22, 24, 25, 26, 28, 29, 30, 32}) {
    auto changed = current;
    changed[index] += .1f;
    assert(!hit.AppliesTo(changed, 11));
  }
  for (auto index : {23, 27, 31}) {
    auto changed = current;
    changed[index] += 1.f;
    assert(!hit.AppliesTo(changed, 11));
  }
  for (auto index : {1, 2, 4, 5}) {
    auto changed = current;
    changed[index] += .2f;
    assert(!hit.AppliesTo(changed, 11));
  }
  current[0] = 0.f;
  assert(!hit.AppliesTo(current, 11));
  current = hit.pose;
  current[31] = std::numeric_limits<float>::quiet_NaN();
  assert(!hit.AppliesTo(current, 11));
  hit.hit = false;
  assert(!hit.AppliesTo(hit.pose, 11));
}
