// SPDX-License-Identifier: MIT
#pragma once
// Kept local to avoid shared cross-addon runtime state; one pacer per swapchain.
#include <chrono>
#include <vector>
#include <thread>
#include <algorithm>
#include <functional>
#include <windows.h>
namespace wuwa::fps {
inline constexpr size_t MAX_LATENCY_HISTORY_SIZE=1000;
// Keep the exact rolling percentile without copying and partitioning the
// whole window after each sleep. Storage is allocated only for active pacing.
struct WaitHistory {
  using Sample=std::chrono::nanoseconds;
  std::vector<Sample> samples,ordered;
  size_t oldest=0;
  void Clear() {
    samples.clear();
    ordered.clear();
    oldest=0;
  }
  void Record(Sample value) {
    if(samples.empty()) {
      samples.reserve(MAX_LATENCY_HISTORY_SIZE);
      ordered.reserve(MAX_LATENCY_HISTORY_SIZE);
    }
    if(samples.size()==MAX_LATENCY_HISTORY_SIZE) {
      const auto expired=samples[oldest];
      samples[oldest]=value;
      oldest=(oldest+1)%MAX_LATENCY_HISTORY_SIZE;
      if(expired==value)return;
      ordered.erase(std::lower_bound(ordered.begin(),ordered.end(),expired));
    } else samples.push_back(value);
    ordered.insert(std::lower_bound(ordered.begin(),ordered.end(),value),value);
  }
  Sample TailLatency() const {
    return ordered[ordered.size()-1-ordered.size()/100];
  }
};
struct Pacer {
  std::chrono::steady_clock::time_point last_time_point{};
  float last_fps_limit=0;
  std::chrono::nanoseconds busy_spin_duration{};
  uint32_t busy_spin_failures=0;
  WaitHistory history;
  void Wait(float fps_limit) {
  if (last_fps_limit != fps_limit) {
    busy_spin_duration = std::chrono::nanoseconds(0);
    history.Clear();
    last_fps_limit = fps_limit;
    last_time_point = {};
    busy_spin_failures = 0;
  }
  if (fps_limit <= 0.f) return;

  const auto time_per_frame = std::chrono::steady_clock::duration(std::chrono::milliseconds(1000)) / static_cast<double>(fps_limit);
  const auto next_time_point = last_time_point + time_per_frame;

  auto now = std::chrono::steady_clock::now();
  auto time_till_next_frame = next_time_point - now;
  if (time_till_next_frame.count() <= 0) {
    last_time_point = now;
    return;
  }

  // Use sleep/timer for as much as reliably possible
  auto wait_duration = time_till_next_frame - busy_spin_duration;
  if (wait_duration.count() > 0) {
    std::this_thread::sleep_for(wait_duration);

    auto after_wait = std::chrono::steady_clock::now();
    auto actual_wait_duration = after_wait - now;
    auto wait_latency = actual_wait_duration - wait_duration;

    history.Record(std::chrono::duration_cast<std::chrono::nanoseconds>(wait_latency));
    if (history.ordered.size() >= MAX_LATENCY_HISTORY_SIZE / 10) {
      const auto worst_1_percent = history.TailLatency();
      busy_spin_duration = std::chrono::duration_cast<std::chrono::nanoseconds>(worst_1_percent * 1.5);
    }

    busy_spin_failures = 0;
    now = after_wait;
  } else {
    ++busy_spin_failures;

    if (busy_spin_failures > fps_limit) {
      // Full second of failures, try increasing
      busy_spin_failures = 0;

      if (history.ordered.empty()) {
        busy_spin_duration = std::chrono::nanoseconds(0);
      } else {
        if (history.ordered.front() * 1.5 < time_per_frame) {
          // Decrease spin lock duration by 10%
          busy_spin_duration = std::chrono::duration_cast<std::chrono::nanoseconds>(busy_spin_duration * 0.90f);
        } else {
          // Lowest latency is longer than time per frame
        }
      }
    }
  }

  while (now < next_time_point) {
    YieldProcessor();  // __builtin_ia32_pause or _mm_pause
    // Spin lock until the next time point
    now = std::chrono::steady_clock::now();
  }

  last_time_point = now;
  }
};
}
