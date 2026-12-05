#pragma once
// UI publishes one command; the camera callback consumes it on the game thread.
namespace bookmarks {
enum class Command { Idle, Capture, Load, Processing, Done, Failed };
inline std::atomic<Command> command{Command::Idle};
inline camera::bookmarks::Saved payload;
inline bool loading = false;
inline void Cancel() {
  auto current = command.load(std::memory_order_acquire);
  if (current == Command::Capture || current == Command::Load)
    command.compare_exchange_strong(current, Command::Failed, std::memory_order_acq_rel);
}
inline void Tick(Vec3* position, float* yaw, float* pitch, float* roll) {
  auto current = command.load(std::memory_order_acquire);
  if (current != Command::Capture && current != Command::Load) return;
  if (!command.compare_exchange_strong(current, Command::Processing, std::memory_order_acq_rel)) return;
  try {
    camera::bookmarks::Pose pose{*position, *yaw, *pitch, *roll};
    Vec3 origin{};
    float facing = 0.f;
    if (payload.relative) {
      movement::Root entity(movement::Call(character_method));
      movement::Root model(entity.Get() ? movement::Call(model_method, entity.Get()) : nullptr);
      movement::Root go(model.Get() ? movement::Call(model_go_method, model.Get()) : nullptr);
      movement::Root transform(go.Get() ? movement::Call(transform_method, go.Get()) : nullptr);
      if (!transform.Get() || !movement::Alive(transform.Get())) throw std::runtime_error("Character unavailable");
      position_injected(transform.Get(), &origin);
      const Quat rotation = movement::Value<Quat>(movement::entity_rotation, entity.Get());
      if (!Finite(origin) || !Unit(rotation)) throw std::runtime_error("Character pose invalid");
      const Vec3 forward = Rotate(rotation, {0, 0, 1});
      if (std::hypot(forward.x, forward.z) < .001f) throw std::runtime_error("Character facing invalid");
      facing = std::atan2(forward.x, forward.z) * 57.295779513f;
    }
    if (current == Command::Capture) {
      payload.pose = payload.relative ? camera::bookmarks::Relative(pose, origin, facing) : pose;
      if (!camera::bookmarks::Valid(payload)) throw std::runtime_error("Camera save invalid");
    } else {
      if (!camera::bookmarks::Valid(payload)) throw std::runtime_error("Camera save invalid");
      pose = payload.relative ? camera::bookmarks::World(payload.pose, origin, facing) : payload.pose;
      if (!Finite(pose.position) || !std::isfinite(pose.yaw)) throw std::runtime_error("Camera pose invalid");
      *position = pose.position;
      *yaw = pose.yaw;
      *pitch = pose.pitch;
      *roll = pose.roll;
    }
    command.store(Command::Done, std::memory_order_release);
  } catch (...) {
    command.store(Command::Failed, std::memory_order_release);
  }
}
}
