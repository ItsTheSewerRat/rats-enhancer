// SPDX-License-Identifier: MIT
#pragma once
// Kept local to avoid shared cross-addon runtime state; one pacer per swapchain.
#include <chrono>
#include <deque>
#include <thread>
#include <algorithm>
#include <array>
#include <windows.h>
namespace wuwa::fps {
inline constexpr size_t MAX_LATENCY_HISTORY_SIZE=1000;
// Select the same descending percentile as the old full sort, without copying
// a deque (and its allocations) or sorting values that are never consumed.
inline std::chrono::nanoseconds TailLatency(const std::deque<std::chrono::nanoseconds>& history) {
  std::array<std::chrono::nanoseconds,MAX_LATENCY_HISTORY_SIZE> values;
  if(history.empty() || history.size()>values.size())return {};
  std::copy(history.begin(),history.end(),values.begin());
  const auto rank=history.size()/100;
  std::nth_element(values.begin(),values.begin()+rank,values.begin()+history.size(),std::greater<>());
  return values[rank];
}
struct Pacer {
  std::chrono::steady_clock::time_point last_time_point{};
  float last_fps_limit=0;
  std::chrono::nanoseconds busy_spin_duration{};
  uint32_t busy_spin_failures=0;
  std::deque<std::chrono::nanoseconds> wait_latency_history;
  void Wait(float fps_limit) {
  if (last_fps_limit != fps_limit) {
    busy_spin_duration = std::chrono::nanoseconds(0);
    wait_latency_history.clear();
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

    // Record the wait latency
    wait_latency_history.push_back(std::chrono::duration_cast<std::chrono::nanoseconds>(wait_latency));
    auto current_size = wait_latency_history.size();
    if (current_size > MAX_LATENCY_HISTORY_SIZE) {
      wait_latency_history.pop_front();
      --current_size;
    }

    // Calculate the worst 1% latency
    if (current_size >= MAX_LATENCY_HISTORY_SIZE * 0.10f) {  // Ensure enough data points
      auto worst_1_percent = TailLatency(wait_latency_history);
      busy_spin_duration = std::chrono::duration_cast<std::chrono::nanoseconds>(worst_1_percent * 1.5);
    }

    busy_spin_failures = 0;
    now = after_wait;
  } else {
    ++busy_spin_failures;

    if (busy_spin_failures > fps_limit) {
      // Full second of failures, try increasing
      busy_spin_failures = 0;

      if (wait_latency_history.empty()) {
        busy_spin_duration = std::chrono::nanoseconds(0);
      } else {
        if (*std::min_element(wait_latency_history.begin(),wait_latency_history.end()) * 1.5 < time_per_frame) {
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
