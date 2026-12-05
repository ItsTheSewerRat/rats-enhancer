#pragma once

inline bool AlignInteraction(void* controller, Quat* view) {
  if (!movement::interaction_alignment || !model_root) {
    interaction_aligned = false;
    return false;
  }
  // Align on attachment only. Traversal can derive character yaw from the
  // camera; continuously following that yaw creates a rotation feedback loop.
  if (interaction_aligned) return false;
  void* transform = Invoke(transform_method, gc_target(model_root));
  void* rotation = transform ? Invoke(movement::world_rotation, transform) : nullptr;
  void* param = Invoke(dialogue::camera_param, controller);
  void* horizontal = param ? Invoke(dialogue::horizontal, param) : nullptr;
  if (!rotation || !horizontal || !dialogue::set_horizontal) return false;
  const Quat body = *static_cast<Quat*>(object_unbox(rotation));
  if (!Unit(body)) return false;
  const Vec3 forward = Rotate(body, {0, 0, 1}), look = Rotate(*view, {0, 0, 1});
  if (!Finite(forward) || !Finite(look) || std::hypot(forward.x, forward.z) < .001f
      || std::hypot(look.x, look.z) < .001f) return false;
  const float yaw = std::atan2(forward.x, forward.z) * 57.295779513f;
  const float delta = std::remainder(yaw - std::atan2(look.x, look.z) * 57.295779513f, 360.f);
  float angle = *static_cast<float*>(object_unbox(horizontal)) + delta;
  if (!std::isfinite(angle)) return false;
  bool tween = false;
  void* args[]{&angle, &tween};
  void* exception = nullptr;
  runtime_invoke(dialogue::set_horizontal, param, args, &exception);
  if (exception) return false;

  *view = AxisAngle({0, 1, 0}, delta) * (*view);
  interaction_aligned = true;
  return true;
}
