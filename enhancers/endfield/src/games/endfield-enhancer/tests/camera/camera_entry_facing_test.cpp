#include <cassert>
#include <limits>
#include "../../camera/camera_math.hpp"
#include "../../camera/camera_transition.hpp"

namespace endfield::camera::detail {
inline PerspectiveTransition perspective;
inline int frame_index = 1, controller, entity, param, writes = 0;
inline bool fail_write = false, missing_character = false;
inline float horizontal = 90.f;
inline Quat body{0, 0, 0, 1};
namespace motion { inline int frame_number = 1; }
namespace dialogue { inline int camera_param = 2, horizontal = 3, set_horizontal = 4; }
namespace movement { inline int entity_rotation = 5; }
inline int character_method = 6;
inline void* object_unbox(void* object) { return object; }
inline void* Invoke(int method, void* object) {
  if (method == motion::frame_number) return &frame_index;
  if (method == dialogue::camera_param) { assert(object == &controller); return &param; }
  if (method == dialogue::horizontal) { assert(object == &param); return &horizontal; }
  if (method == character_method) return missing_character ? nullptr : &entity;
  if (method == movement::entity_rotation) { assert(object == &entity); return &body; }
  assert(false);
  return nullptr;
}
inline void runtime_invoke(int method, void* object, void** args, void** exception) {
  assert(method == dialogue::set_horizontal && object == &param);
  assert(!*static_cast<bool*>(args[1]));
  if (fail_write) { *exception = &entity; return; }
  horizontal = *static_cast<float*>(args[0]);
  ++writes;
}
#include "../../camera/camera_entry_facing.hpp"
}

using namespace endfield::camera;
using namespace endfield::camera::detail;

int main() {
  const Quat identity{0, 0, 0, 1};
  const Vec3 eyes{10, 2, 30}, correction{.1f, .2f, .3f};
  for (float initial : {90.f, -90.f, 179.f, -179.f}) {
    perspective = {};
    horizontal = initial;
    writes = 0;
    frame_index = 1;
    for (int step = 0; step <= 4; ++step) {
      const float blend = step * .25f;
      const float native_yaw = horizontal;
      Quat view = AxisAngle({0, 1, 0}, native_yaw);
      Vec3 position = eyes + Rotate(view, {0, 0, -3}) + correction * -1.f;
      entry_facing::Apply(&controller, blend, 0.f, eyes, &view, &position, correction, identity);
      assert(std::abs(horizontal - initial * (1.f - blend)) < .001f);
      const Vec3 facing = Rotate(view, {0, 0, 1});
      assert(std::abs(std::remainder(std::atan2(facing.x, facing.z) * 57.295779513f - horizontal, 360.f)) < .001f);
      assert(body.x == 0 && body.y == 0 && body.z == 0 && body.w == 1);
      const int before = writes;
      const Vec3 expected = position;
      view = AxisAngle({0, 1, 0}, native_yaw);
      position = eyes + Rotate(view, {0, 0, -3}) + correction * -1.f;
      entry_facing::Apply(&controller, blend, 0.f, eyes, &view, &position, correction, identity);
      assert(writes == before);
      assert(std::hypot(position.x - expected.x, position.z - expected.z) < .001f);
      ++frame_index;
    }
    const int before = writes;
    horizontal = 35.f; // Subsequent user look input must remain free.
    Quat view = AxisAngle({0, 1, 0}, horizontal);
    Vec3 position{};
    entry_facing::Apply(&controller, 1.f, 0.f, eyes, &view, &position, correction, identity);
    assert(horizontal == 35.f && writes == before);
  }

  // Instant entry accounts for camera offsets/corrections and takes the short arc.
  perspective = {};
  horizontal = 170.f;
  body = AxisAngle({0, 1, 0}, -170.f);
  Quat view = AxisAngle({0, 1, 0}, 150.f);
  Vec3 position{};
  entry_facing::Apply(&controller, 1.f, 10.f, eyes, &view, &position, correction, AxisAngle({0, 1, 0}, 10.f));
  assert(std::abs(perspective.entry.yaw - 20.f) < .001f);
  assert(std::abs(horizontal - 190.f) < .001f);

  // A failed write cannot consume the pending turn or enable the facing handoff.
  perspective = {};
  horizontal = 90.f;
  body = identity;
  view = AxisAngle({0, 1, 0}, horizontal);
  fail_write = true;
  entry_facing::Apply(&controller, 1.f, 0.f, eyes, &view, &position, correction, identity);
  assert(horizontal == 90.f && perspective.entry.applied == 0.f);
  assert(std::abs(perspective.entry.Pending(1.f)) > 89.f);
  fail_write = false;
  entry_facing::Apply(&controller, 1.f, 0.f, eyes, &view, &position, correction, identity);
  assert(std::abs(horizontal) < .001f);

  perspective.Update(false, true, 1.); // Manual/combat exits rearm character capture.
  assert(!perspective.entry.captured);
  missing_character = true;
  entry_facing::Apply(&controller, 1.f, 0.f, eyes, &view, &position, correction, identity);
  assert(!perspective.entry.captured);
  missing_character = false;
  body = {0, std::numeric_limits<float>::quiet_NaN(), 0, 1};
  entry_facing::Apply(&controller, 1.f, 0.f, eyes, &view, &position, correction, identity);
  assert(!perspective.entry.captured);
}
