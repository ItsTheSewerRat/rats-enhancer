#pragma once
#include <array>
#include <mutex>

namespace endfield::camera::lens {
inline float enabled = 0.f, shape = 0.f, size = 25.f;
inline float native_enabled = 0.f;
inline float detection_radius = .45f;
inline float width = 140.f, height = 100.f, softness = 25.f, outside_opacity = 100.f;
inline std::mutex mutex;
inline std::array<float, 48> snapshot{};
inline ULONGLONG sampled = 0;

// V4: slots 12-15 are the render command viewport; 20-31 are the
// view-to-world basis and camera position. Slots 32-35 describe the character
// capsule (radius, lower/upper offsets, front padding); 36-37 constrain overhead
// height and geometric slope. Slots 38-47 are reserved. No physics collider or
// managed pointer crosses the game/render thread boundary.
inline void Publish(const std::array<float, 48>& value) {
  std::lock_guard lock(mutex);
  snapshot = value;
  sampled = GetTickCount64();
}
inline bool Read(float* output, uint32_t count) {
  if (!output || count != snapshot.size()) return false;
  std::lock_guard lock(mutex);
  std::copy(snapshot.begin(), snapshot.end(), output);
  if (GetTickCount64() - sampled > 200) output[0] = 0.f;
  return true;
}
}  // namespace endfield::camera::lens
