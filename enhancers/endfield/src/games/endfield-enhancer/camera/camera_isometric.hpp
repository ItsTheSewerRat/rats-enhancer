#pragma once
#include "camera_free_pose.hpp"

namespace endfield::camera {
// The configured world heading is independent of native mouse input and recentering.
inline FreeCameraView IsometricPose(Vec3 target, float angle, float distance, float side) {
  const Quat view = AxisAngle({0, 1, 0}, side) * AxisAngle({1, 0, 0}, angle);
  return {target + Rotate(view, {0, 0, -distance}), view};
}
inline Quat IsometricControlView(Quat view) {
  const Vec3 right = Rotate(view, {1, 0, 0});
  return AxisAngle({0, 1, 0}, std::atan2(-right.z, right.x) * 57.295779513f);
}
// Smooth only the orbit parameters, keeping character following responsive.
struct IsometricOrbit {
  bool initialized = false;
  float angle = 0, distance = 0, side = 0;
  double sampled = 0;
  void Update(float next_angle, float next_distance, float next_side, double now) {
    if (!initialized || now < sampled || now - sampled > .5) {
      angle = next_angle; distance = next_distance; side = next_side;
      initialized = true;
    } else {
      const float amount = 1.f - std::exp(-12.f * static_cast<float>(now - sampled));
      angle += (next_angle - angle) * amount;
      distance += (next_distance - distance) * amount;
      side = std::remainder(side + std::remainder(next_side - side, 360.f) * amount, 360.f);
    }
    sampled = now;
  }
};

struct IsometricHandoff {
  bool valid = false, conversation = false;
  double started = -1.;
  FreeCameraView previous{}, origin{};
  float previous_fov = 60, origin_fov = 60;
  void Apply(bool in_conversation, bool smooth, double now, FreeCameraView* view, float* fov) {
    if (valid && in_conversation != conversation) {
      origin = previous; origin_fov = previous_fov; started = now;
    }
    conversation = in_conversation;
    if (valid && smooth && started >= 0.) {
      const float t = std::clamp(static_cast<float>((now - started) / .4), 0.f, 1.f);
      const float blend = t * t * (3.f - 2.f * t);
      view->position = origin.position * (1.f - blend) + view->position * blend;
      view->rotation = BlendRotation(origin.rotation, view->rotation, blend);
      *fov = origin_fov + (*fov - origin_fov) * blend;
      if (t >= 1.f) started = -1.;
    } else started = -1.;
    previous = *view; previous_fov = *fov; valid = true;
  }
};

// Preserve the displayed pose when crossing between gameplay views. The normal
// first/third-person transition remains responsible for that pair of modes.
struct GameplayHandoff {
  int mode = 0;
  bool valid = false;
  double started = -1., sampled = 0.;
  FreeCameraView previous{}, origin{};
  float previous_fov = 60, origin_fov = 60;
  bool Apply(int next_mode, double now, FreeCameraView* view, float* fov) {
    if (valid && (now < sampled || now - sampled > .5)) { valid = false; started = -1.; }
    if (valid && mode != next_mode && (mode >= 2 || next_mode >= 2 || started >= 0.)) {
      origin = previous; origin_fov = previous_fov; started = now;
    }
    mode = next_mode;
    if (valid && started >= 0.) {
      const float t = std::clamp(static_cast<float>((now - started) / .4), 0.f, 1.f);
      const float blend = t * t * (3.f - 2.f * t);
      view->position = origin.position * (1.f - blend) + view->position * blend;
      view->rotation = BlendRotation(origin.rotation, view->rotation, blend);
      *fov = origin_fov + (*fov - origin_fov) * blend;
      if (t >= 1.f) started = -1.;
    }
    previous = *view; previous_fov = *fov; sampled = now; valid = true;
    return started >= 0.;
  }
};

}
