#pragma once

namespace control_axes {
using GetAxes = movement::MoveAxes (*)(void*, MethodInfo*);
inline GetAxes get_axes = nullptr;

// PlayerController reads the camera's ground-plane axes in both frame and
// fixed updates. CameraManager.Tick alone cannot bracket all those reads.
inline movement::MoveAxes HookedGetAxes(void* player, MethodInfo* method) {
  struct RotationScope {
    movement::Root transform;
    Quat original{};
    bool changed = false;
    ~RotationScope() {
      if (changed) motion::set_rotation(transform.Get(), &original);
    }
  } rotation;
  const Values v = ReadValues();
  if (v.isometric && motion::isometric_capture && motion::camera_root
      && motion::captured_frame >= 0 && !cleanup_requested.load()) {
    try {
      const int frame = movement::Value<int>(motion::frame_number, nullptr);
      if (frame >= motion::captured_frame && frame - motion::captured_frame <= 1
          && Context(v) && player == movement::Call(movement::player_controller)) {
        rotation.transform = movement::Root(movement::Call(movement::component_transform, gc_target(motion::camera_root)));
        if (movement::Alive(rotation.transform.Get()) && Unit(motion::input_view)) {
          rotation.original = movement::Value<Quat>(movement::world_rotation, rotation.transform.Get());
          if (Unit(rotation.original)) {
            motion::set_rotation(rotation.transform.Get(), &motion::input_view);
            rotation.changed = true;
          }
        }
      }
    } catch (...) {
      // Scene/camera loss must leave the game's input processing available.
    }
  }
  // Keep native input locks, joystick protection and command processing. The
  // scope restores the exact rendering rotation, including on exception.
  return get_axes(player, method);
}
}
