#pragma once
#include <array>
#include <cmath>
#include <cstdint>

// Shared validity rule for asynchronous coverage, independent of visual size.
struct LensTriggerResult {
  bool hit = false;
  uint64_t frame = 0;
  std::array<float, 48> pose{};

  bool AppliesTo(const std::array<float, 48>& current, uint64_t now) const {
    if (!hit || current[0] < .5f || now < frame || now - frame > 3) return false;
    for (size_t i = 20; i <= 32; ++i)
      if (!std::isfinite(current[i]) || !std::isfinite(pose[i])
          || std::abs(current[i] - pose[i]) > ((i == 23 || i == 27 || i == 31) ? .5f : .03f)) return false;
    for (size_t i : {size_t(1), size_t(2), size_t(4), size_t(5)})
      if (!std::isfinite(current[i]) || !std::isfinite(pose[i]) || std::abs(current[i] - pose[i]) > .05f) return false;
    return true;
  }
};
