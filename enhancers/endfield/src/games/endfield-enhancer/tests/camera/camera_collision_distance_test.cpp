#include <cassert>
#include <cmath>
#include "../../camera/camera_collision_distance.hpp"
using namespace endfield::camera;
int main() {
  const Vec3 target{0, 1, 0};
  assert(IsCeilingCollision(target, {0, 3, -2}, {0, -1, 0}, .75f));
  assert(IsCeilingCollision(target, {0, 30, -25}, {.6f, -.8f, 0}, .75f)); // High/sloped roof.
  assert(!IsCeilingCollision(target, {0, 0, -2}, {0, 1, 0}, .75f)); // Ground.
  assert(!IsCeilingCollision(target, {0, 1.3f, -1}, {0, -1, 0}, .75f)); // Low table underside.
  assert(!IsCeilingCollision(target, {0, 3, -2}, {0, 0, 1}, .75f)); // Vertical wall.
  assert(!IsCeilingCollision(target, {0, 3, -2}, {0, 1, 0}, .75f)); // Top of prop/platform.
  assert(!IsCeilingCollision(target, {0, 3, -2}, {}, .75f)); // Invalid/overlap normal.
  assert(IsCeilingCollision(target, {0, 1.5f, -1}, {0, -1, 0}, .25f));
  assert(!IsCeilingCollision(target, {0, 1.5f, -1}, {0, -1, 0}, 1.f));
  assert(IsCeilingCollision(target, {0, 2, -1}, {0, -1, 0}, 1.f));
  assert(!IsCeilingCollision(target, {0, 3, -1}, {0, -1, 0}, -1.f));
  CameraCollisionDistance state;
  assert(state.Update(30, 0, .2f) == 30);
  assert(state.Update(4, .01, .2f) == 4);  // New ceiling: instant inward.
  assert(state.Update(30, .1, .2f) == 4);  // Hold through a small ceiling gap.
  const float recovering = state.Update(30, .3, .2f);
  assert(recovering > 4 && recovering < 30);
  assert(state.Update(2, .301, .2f) == 2); // Never smooth into a closer obstruction.
  assert(state.Update(2, .4, .2f) == 2);
  assert(state.Update(0, .401, .2f) == 0); // No artificial minimum pushes through walls.
  state = {};
  assert(state.Update(12, 10, .2f) == 12);
  assert(state.Update(3, 9, .2f) == 3); // Clock reset.
  assert(state.Update(20, 11, .2f) == 20); // Interrupted camera mode.
  // A long-stable ceiling must still hold when clearance increases later.
  state = {};
  for (int i = 0; i <= 20; ++i) assert(state.Update(3, i * .1, 1.f) == 3);
  for (int i = 21; i <= 29; ++i) assert(state.Update(20, i * .1, 1.f) == 3);
  assert(state.Update(20, 3.1, 1.f) > 3);
  assert(state.Update(1, 3.2, 1.f) == 1); // Inward never waits.
  assert(state.Update(20, 3.3, 0.f) == 1); // Existing hold finishes before recovery.
  state = {};
  assert(state.Update(3, 0, 0.f) == 3);
  assert(state.Update(20, .1, 0.f) > 3); // Zero delay still eases outward.
  CameraCollisionDistance a, b;
  a.Update(2, 0, .2f); b.Update(2, 0, .2f);
  for (int i = 1; i <= 60; ++i) a.Update(20, i / 60., .2f);
  for (int i = 1; i <= 120; ++i) b.Update(20, i / 120., .2f);
  assert(std::abs(a.distance - b.distance) < .0001f); // Frame-rate-independent release.
}
