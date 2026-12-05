#include <cassert>
#include "../../camera/camera_math.hpp"

namespace endfield::camera::detail {
inline int model_root = 1, model, transform, controller, param, writes = 0;
inline int transform_method = 1;
inline bool interaction_aligned = false, fail_write = false;
inline float horizontal = 0.f;
inline Quat body{0, 0, 0, 1};
namespace movement { inline bool interaction_alignment = true; inline int world_rotation = 2; }
namespace dialogue { inline int camera_param = 3, horizontal = 4, set_horizontal = 5; }
inline void* gc_target(int) { return &model; }
inline void* object_unbox(void* p) { return p; }
inline void* Invoke(int method, void*) {
  if (method == transform_method) return &transform;
  if (method == movement::world_rotation) return &body;
  if (method == dialogue::camera_param) return &param;
  if (method == dialogue::horizontal) return &horizontal;
  assert(false); return nullptr;
}
inline void runtime_invoke(int, void*, void** args, void** exception) {
  if (fail_write) { *exception = &model; return; }
  horizontal = *static_cast<float*>(args[0]);
  ++writes;
}
#include "../../camera/camera_interaction.hpp"
}

int main() {
  using namespace endfield::camera;
  using namespace endfield::camera::detail;
  Quat view{0, 0, 0, 1};
  body = AxisAngle({0, 1, 0}, 90.f);
  assert(AlignInteraction(&controller, &view));
  assert(std::abs(horizontal - 90.f) < .001f && writes == 1);
  // A camera-relative traversal pose must not feed its yaw back every frame.
  for (int i = 0; i < 100; ++i) {
    horizontal = 20.f + i; // Mouse look remains owned by the native camera.
    view = AxisAngle({0, 1, 0}, horizontal);
    body = AxisAngle({0, 1, 0}, horizontal + 30.f);
    const Quat expected = view;
    assert(!AlignInteraction(&controller, &view));
    assert(writes == 1 && horizontal == 20.f + i);
    assert(view.x == expected.x && view.y == expected.y && view.z == expected.z && view.w == expected.w);
  }
  movement::interaction_alignment = false;
  assert(!AlignInteraction(&controller, &view) && !interaction_aligned);
  movement::interaction_alignment = true;
  fail_write = true;
  assert(!AlignInteraction(&controller, &view) && !interaction_aligned);
  fail_write = false;
  assert(AlignInteraction(&controller, &view) && writes == 2);
}
