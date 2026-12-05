#pragma once

#include <algorithm>
#include <cmath>

namespace endfield::camera {
// Spatial guard around the head, expanded by the camera near plane. A small
// exit margin prevents head visibility flickering at the boundary.
struct HeadVisibility {
  bool hidden = false;
  bool Update(bool enabled, float distance, float near_clip) {
    if (!enabled || !std::isfinite(distance) || !std::isfinite(near_clip)) return hidden = false;
    const float radius = .25f + std::clamp(near_clip, 0.f, .3f);
    hidden = distance <= radius + (hidden ? .05f : 0.f);
    return hidden;
  }
};

struct CombatCameraHold {
  bool active = false, tool_skill = false;
  bool Attack(bool performing, bool using_tool) {
    if (using_tool) tool_skill = true;
    else if (!performing) tool_skill = false;
    return performing && !tool_skill;
  }
  double ended_at = -1.;

  bool Update(bool enabled, bool triggered, float delay, double now) {
    if (!enabled || !std::isfinite(now)) {
      *this = {};
      return false;
    }
    if (triggered) {
      active = true;
      ended_at = -1.;
      return true;
    }
    if (!active) return false;
    if (ended_at < 0. || now < ended_at) ended_at = now;
    if (now - ended_at < delay) return true;
    *this = {};
    return false;
  }
};

struct PerspectiveEntryYaw {
  bool captured = false;
  float yaw = 0.f, applied = 0.f, start_blend = 0.f, frame_delta = 0.f;
  int frame = -1;

  void Capture(float character_yaw, float camera_yaw, float blend) {
    *this = {};
    yaw = std::remainder(character_yaw - camera_yaw, 360.f);
    start_blend = blend;
    captured = true;
  }

  float Pending(float blend) const {
    const float amount = start_blend < 1.f ? std::clamp((blend - start_blend) / (1.f - start_blend), 0.f, 1.f) : 1.f;
    return yaw * amount - applied;
  }
};

// A reversible blend between live camera endpoints; never retain world positions
// across character switches, teleports, or camera-controller changes.
struct PerspectiveTransition {
  float progress = 0.f;
  double sampled = 0.;
  PerspectiveEntryYaw entry;
  bool requested = false;

  void Suspend() {
    // A controller handoff is not a perspective toggle. Finish the existing
    // choice without carrying a flight or entry-facing turn into the new view.
    progress = requested ? 1.f : 0.f;
    sampled = 0.;
    entry = {};
    if (requested) entry.Capture(0.f, 0.f, 1.f);
  }

  float Update(bool first_person, bool smooth, double now, bool target_available = true) {
    requested = first_person;
    if (!first_person) entry = {};
    const float elapsed = sampled > 0. && std::isfinite(now)
                              ? std::clamp(static_cast<float>(now - sampled), 0.f, .1f) : 0.f;
    sampled = now;
    // Streaming a replacement character may temporarily remove its head target.
    // Render the native camera for that frame, but do not restart an active entry.
    if (!target_available) {
      if (!first_person) progress = 0.f;
      return 0.f;
    }
    if (!smooth) progress = first_person ? 1.f : 0.f;
    else progress = std::clamp(progress + (first_person ? elapsed : -elapsed) / .4f, 0.f, 1.f);
    return progress * progress * (3.f - 2.f * progress);
  }
};
}
