#pragma once
#include "camera_math.hpp"
namespace endfield::camera {
struct FreeCameraView { Vec3 position; Quat rotation; };
// Presentation adjustments do not change the freecam navigation pose.
inline FreeCameraView AdjustFreeCamera(Vec3 position, Quat rotation, float height, float side, float distance,
                                     float pitch, float yaw, float roll) {
  const Quat view = AxisAngle({0, 1, 0}, yaw) * rotation * AxisAngle({1, 0, 0}, pitch);
  return {position + Vec3{0, height, 0} + Rotate(view, {side, 0, -distance}), view * AxisAngle({0, 0, 1}, roll)};
}
inline FreeCameraView RemoveFreeCameraAdjustments(Vec3 position, Quat rotation, float height, float side, float distance,
                                                float pitch, float yaw, float roll) {
  const Quat view = rotation * AxisAngle({0, 0, 1}, -roll);
  return {position + Vec3{0, -height, 0} + Rotate(view, {-side, 0, distance}),
          AxisAngle({0, 1, 0}, -yaw) * view * AxisAngle({1, 0, 0}, -pitch)};
}
}
