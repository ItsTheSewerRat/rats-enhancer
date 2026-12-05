#pragma once
#include <algorithm>
#include <cmath>
#include "camera_math.hpp"

namespace endfield::camera {
inline bool IsCeilingCollision(Vec3 target, Vec3 point, Vec3 normal, float minimum_height) {
  if (!Finite(target) || !Finite(point) || !Finite(normal)
      || !std::isfinite(minimum_height) || minimum_height < 0) return false;
  const float length = std::hypot(normal.x, normal.y, normal.z);
  // Target is one metre above the player's origin. Require an overhead hit
  // and a downward-facing underside; ground, low props and walls are ignored.
  return length > .5f && length < 1.5f && point.y >= target.y + minimum_height
      && normal.y <= -.35f * length;
}

// Collision clearance is an upper bound: never smooth toward a closer obstacle.
struct CameraCollisionDistance {
  bool valid = false;
  float distance = 0;
  double sampled = 0, release_after = 0;
  float Update(float allowed, double now, float recovery_delay) {
    allowed = std::max(0.f, allowed);
    if (!valid || now < sampled || now - sampled > .5) {
      valid = true;
      distance = allowed;
      release_after = now + recovery_delay;
    } else if (allowed <= distance) {
      distance = allowed;
      release_after = now + recovery_delay;
    } else {
      const double elapsed = std::max(0., now - std::max(sampled, release_after));
      distance += (allowed - distance) * (1.f - std::exp(-static_cast<float>(elapsed) / .45f));
    }
    sampled = now;
    return distance = std::min(distance, allowed);
  }
};
}
