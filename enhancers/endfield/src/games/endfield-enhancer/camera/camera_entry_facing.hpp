#pragma once

namespace entry_facing {
inline void Apply(void* controller, float blend, float yaw_offset, const Vec3& eyes,
                  Quat* orientation, Vec3* position, const Vec3& correction, const Quat& rotation_correction) {
  auto& entry = perspective.entry;
  void* frame = Invoke(motion::frame_number, nullptr);
  if (!frame) return;
  const int current_frame = *static_cast<int*>(object_unbox(frame));
  if (entry.frame != current_frame) {
    entry.frame_delta = 0.f;
    if (entry.captured && std::abs(entry.Pending(1.f)) < .001f) {
      entry.frame = current_frame;
      return;
    }
    void* param = Invoke(dialogue::camera_param, controller);
    void* angle = param ? Invoke(dialogue::horizontal, param) : nullptr;
    if (!angle || !dialogue::set_horizontal) return;
    if (!entry.captured) {
      // Sample before first-person movement can change the character's heading.
      void* entity = Invoke(character_method, nullptr);
      void* rotation = entity ? Invoke(movement::entity_rotation, entity) : nullptr;
      if (!rotation) return;
      const Quat body = *static_cast<Quat*>(object_unbox(rotation));
      const Vec3 facing = Rotate(body, {0, 0, 1});
      const Vec3 look = Rotate(AxisAngle({0, 1, 0}, yaw_offset) * (*orientation) * rotation_correction, {0, 0, 1});
      if (!Unit(body) || !Finite(facing) || std::hypot(facing.x, facing.z) < .001f
          || !Finite(look) || std::hypot(look.x, look.z) < .001f) return;
      entry.Capture(std::atan2(facing.x, facing.z) * 57.295779513f,
                    std::atan2(look.x, look.z) * 57.295779513f, blend);
    }
    const float delta = entry.Pending(blend);
    float horizontal = *static_cast<float*>(object_unbox(angle)) + delta;
    if (!std::isfinite(horizontal)) return;
    if (std::abs(delta) > .000001f) {
      bool tween = false;
      void* args[]{&horizontal, &tween};
      void* exception = nullptr;
      runtime_invoke(dialogue::set_horizontal, param, args, &exception);
      if (exception) return;
    }
    entry.applied += delta;
    entry.frame_delta = delta;
    entry.frame = current_frame;
  }
  // The native state reflects the preceding evaluation. Apply the new yaw to
  // this rendered view/orbit too, without advancing twice on repeated pushes.
  const Quat turn = AxisAngle({0, 1, 0}, entry.frame_delta);
  *orientation = turn * (*orientation);
  *position = eyes + Rotate(turn, *position + correction + eyes * -1.f) + correction * -1.f;
}
}
