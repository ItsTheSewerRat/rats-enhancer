#pragma once
#include "camera_free_pose.hpp"

namespace endfield::camera {
struct ToolAimRay { Vec3 origin, direction; };
struct ToolAimRect { float x, y, width, height; };

inline bool ToolScreenRay(const FreeCameraView& view, const ToolAimRect& rect,
                          float fov, float aspect, Vec3 pixel, ToolAimRay* ray) {
  if (!Finite(view.position) || !Unit(view.rotation) || !Finite(pixel)
      || !std::isfinite(rect.x) || !std::isfinite(rect.y)
      || !std::isfinite(rect.width) || !std::isfinite(rect.height)
      || rect.width <= 0 || rect.height <= 0 || !std::isfinite(fov) || fov <= 0 || fov >= 179
      || !std::isfinite(aspect) || aspect <= 0
      || pixel.x < rect.x || pixel.x > rect.x + rect.width
      || pixel.y < rect.y || pixel.y > rect.y + rect.height) return false;
  const float slope = std::tan(fov * .00872664625997f);
  Vec3 direction = Rotate(view.rotation, {(2 * (pixel.x - rect.x) / rect.width - 1) * slope * aspect,
                                         (2 * (pixel.y - rect.y) / rect.height - 1) * slope, 1});
  const float length = std::hypot(direction.x, direction.y, direction.z);
  if (!Finite(direction) || !std::isfinite(length) || length < .001f) return false;
  *ray = {view.position, direction * (1.f / length)};
  return true;
}

inline bool ToolRayToTarget(Vec3 source, Vec3 target, ToolAimRay* ray) {
  const Vec3 delta = target + source * -1.f;
  const float distance = std::hypot(delta.x, delta.y, delta.z);
  if (!Finite(source) || !Finite(target) || !std::isfinite(distance) || distance < .01f) return false;
  *ray = {source, delta * (1.f / distance)};
  return true;
}
}
