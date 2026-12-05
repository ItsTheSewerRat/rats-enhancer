#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>

namespace endfield::performance {
// Temporary diagnosis: counters only on sampled jobs, no per-frame file output.
// Each bucket has one writer except provider timings, which are published serially.
enum class Job : size_t { Snapshot, Hud, Publish, Progress, Compose, AceWorker, AceLaunch, Count };
inline constexpr std::array names = {"Tracker scan slice/bridge", "Tracker HUD/bridge", "Snapshot parse", "Tracker progress/save", "Tracker HUD compose", "ACE worker", "ACE thread launch"};
struct Totals { uint64_t count, sum_us, max_us; };
struct Counter {
  std::atomic_uint64_t count = 0, sum_us = 0, max_us = 0;
  void Add(uint64_t us) {
    sum_us.fetch_add(us, std::memory_order_relaxed);
    auto peak = max_us.load(std::memory_order_relaxed);
    while (peak < us && !max_us.compare_exchange_weak(peak, us, std::memory_order_relaxed)) {}
    count.fetch_add(1, std::memory_order_relaxed);
  }
  Totals Read() const { return {count.load(), sum_us.load(), max_us.load()}; }
};
inline std::array<Counter, static_cast<size_t>(Job::Count)> jobs;
struct Measure {
  Job job;
  std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
  explicit Measure(Job value) : job(value) {}
  ~Measure() { jobs[static_cast<size_t>(job)].Add(static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-start).count())); }
};
}
