#include <atomic>
#include <cassert>
#include <stdexcept>
#include <type_traits>
#include "../../camera/camera_isometric.hpp"
using namespace endfield::camera;
struct MethodInfo {};
struct Values { bool isometric = true; } values;
Values ReadValues() { return values; }
int player, camera, transform;
bool context = true, alive = true, locked = false, fail = false;
int frame = 10, calls = 0;
Quat actual{};
std::atomic_bool cleanup_requested = false;
void* Context(const Values&) { return context ? &camera : nullptr; }
void* gc_target(unsigned) { return &camera; }
namespace movement {
struct MoveAxes { float x, y; } input{};
struct Root { void* p = nullptr; explicit Root(void* v = nullptr) : p(v) {} void* Get() const { return p; } };
inline int player_controller = 1, component_transform = 2, world_rotation = 3;
void* Call(int method, void* = nullptr) { return method == player_controller ? &player : &transform; }
bool Alive(void* p) { return p && alive; }
template<class T> T Value(int, void*) {
  if constexpr (std::is_same_v<T, int>) return frame;
  else return actual;
}
}
namespace motion {
inline bool isometric_capture = true;
inline unsigned camera_root = 1;
inline int captured_frame = 10, frame_number = 4;
inline Quat input_view{};
void set_rotation(void*, const Quat* value) { actual = *value; }
}
#include "../../camera/camera_control_axes.hpp"
bool Same(Quat a, Quat b) {
  return a.x == b.x && a.y == b.y && a.z == b.z && a.w == b.w;
}
int main() {
  control_axes::get_axes = [](void*, MethodInfo*) {
    ++calls;
    if (fail) throw std::runtime_error("native input failure");
    if (locked) return movement::MoveAxes{};
    Vec3 forward = Rotate(actual, {0, 0, 1}), right = Rotate(actual, {1, 0, 0});
    return movement::MoveAxes{right.x * movement::input.x + forward.x * movement::input.y,
                              right.z * movement::input.x + forward.z * movement::input.y};
  };
  for (float pitch : {55.f, 90.f}) for (float heading : {-135.f, 0.f, 90.f}) {
    const Quat render = IsometricPose({}, pitch, 8, heading).rotation;
    motion::input_view = IsometricControlView(render);
    for (movement::MoveAxes input : {movement::MoveAxes{0, 1}, {0, -1}, {1, 0}, {-1, 0}}) {
      movement::input = input;
      // Repeated fixed updates can precede CameraManager.Tick. Restore the
      // rendering pose after every read; never depend on camera tick ordering.
      for (frame = 10; frame <= 11; ++frame) {
        actual = render;
        const auto out = control_axes::HookedGetAxes(&player, nullptr);
        assert(std::abs(std::hypot(out.x, out.y) - 1.f) < .0001f);
        assert(Same(actual, render));
      }
    }
  }
  frame = 10; movement::input = {0, 1};
  const Quat down = IsometricPose({}, 90, 8, 0).rotation;
  actual = down; motion::input_view = IsometricControlView(down);
  for (int skip = 0; skip < 7; ++skip) {
    values.isometric = skip != 0; motion::isometric_capture = skip != 1;
    cleanup_requested = skip == 2; context = skip != 3; alive = skip != 4;
    frame = skip == 5 ? 13 : 10;
    const int before = calls;
    const auto out = control_axes::HookedGetAxes(skip == 6 ? &camera : &player, nullptr);
    assert(calls == before + 1 && std::hypot(out.x, out.y) < .0001f && Same(actual, down));
  }
  values.isometric = motion::isometric_capture = context = alive = true;
  cleanup_requested = false; frame = 10; locked = true;
  const auto out = control_axes::HookedGetAxes(&player, nullptr);
  assert(out.x == 0 && out.y == 0 && Same(actual, down));
  locked = false; fail = true;
  try { control_axes::HookedGetAxes(&player, nullptr); assert(false); }
  catch (const std::runtime_error&) { assert(Same(actual, down)); }
}
