#pragma once

namespace native_aim {
using Update = void (*)(void*, float, void*, MethodInfo*);
inline Update update = nullptr;
inline float weight = 0.f;
inline double sample_time = 0;
inline void* owner = nullptr;
inline Vec3 move_forward{0, 0, 1};

inline void HookedUpdate(void* blackboard, float dt, void* data, MethodInfo* method) {
  alignas(16) std::array<uint8_t, 0x5c> copy;
  bool corrected = false;
  try {
    const Values v = ReadValues();
    movement::Root entity(Invoke(character_method, nullptr));
    movement::Root component(entity.Get() ? Invoke(movement::get_component, entity.Get()) : nullptr);
    movement::Root current(component.Get() ? Invoke(motion::get_blackboard, component.Get()) : nullptr);
    if (current.Get() == blackboard) {
      const double now = movement::ClockSeconds();
      const float elapsed = sample_time ? std::clamp(float(now - sample_time), 0.f, .1f) : 0.f;
      sample_time = now;
      if (owner != blackboard) {
        owner = blackboard;
        weight = 0.f;
        move_forward = data ? Read<Vec3>(data, 0x38) : Vec3{0, 0, 1};
      }
      movement::Root ability(entity.Get() ? Invoke(movement::ability_component, entity.Get()) : nullptr);
      movement::Root player(Invoke(movement::player_controller, nullptr));
      movement::Root rotator(entity.Get() ? Invoke(movement::get_rotator, entity.Get()) : nullptr);
      const bool active = data && v.first_person && v.first_person_movement && head_root && Context(v)
                          && movement::attached && entity.Get() == movement::visual_entity.Get()
                          && ability.Get() && player.Get() && rotator.Get()
                          && !movement::Value<bool>(movement::in_skill, ability.Get())
                          && !movement::Value<bool>(movement::casting_attack, player.Get())
                          && !movement::Value<bool>(movement::lock_to_camera, rotator.Get());
      if (!active) weight = 0.f;
      else {
        // Keep the locomotion aim through braking/recovery; ease back to native
        // idle aiming instead of switching its target on the key-release frame.
        const auto axes = movement::Value<movement::MoveAxes>(movement::raw_move_axis, player.Get());
        const bool has_input = std::isfinite(axes.x) && std::isfinite(axes.y) && std::hypot(axes.x, axes.y) > .01f;
        if (has_input) {
          const Vec3 view = Rotate(motion::input_view, {0, 0, 1});
          const Vec3 requested{view.z * axes.x + view.x * axes.y, 0, -view.x * axes.x + view.z * axes.y};
          const float length = std::hypot(requested.x, requested.z);
          if (Finite(requested) && length > .001f) move_forward = requested * (1.f / length);
        }
        // Native aiming runs before the camera updates moving_visual. Correct
        // its input on the first directional-input frame, before a transient
        // side/back look target can enter the animation's own smoothing.
        if (movement::moving_visual || has_input) {
          weight = 1.f;
        } else {
          weight *= std::exp(-8.f * elapsed);
        }
        if (weight > .001f) {
          const Vec3 forward = Read<Vec3>(data, 0x38), camera = Read<Vec3>(data, 0x50);
          if (Finite(forward) && Finite(camera) && std::hypot(forward.x, forward.z) > .001f
              && std::hypot(camera.x, camera.z) > .001f) {
            const float yaw = std::atan2(move_forward.x, move_forward.z) * 57.295779513f;
            const float entity_delta = std::remainder(yaw - std::atan2(forward.x, forward.z) * 57.295779513f, 360.f);
            const float camera_delta = std::remainder(yaw - std::atan2(camera.x, camera.z) * 57.295779513f, 360.f);
            std::memcpy(copy.data(), data, copy.size());
            // Native turn anticipation compares movement with entityForward.
            // Our displayed body does not follow that native start turn. Give
            // only the head-aim calculation a consistent movement-facing basis.
            const Quat correction = AxisAngle({0, 1, 0}, entity_delta * weight);
            Write(copy.data(), 0x38, Rotate(correction, forward));
            Write(copy.data(), 0x44, Rotate(correction, Read<Vec3>(data, 0x44)));
            Write(copy.data(), 0x50, Rotate(AxisAngle({0, 1, 0}, camera_delta * weight), camera));
            corrected = true;
          }
        }
      }
    }
  } catch (...) {
    weight = 0.f;
  }
  update(blackboard, dt, corrected ? copy.data() : data, method);
}
}
