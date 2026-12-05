#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdint>
#include <span>
#include <include/reshade.hpp>

namespace endfield::performance_capture {
enum class Job : size_t { FrameInterval, Present, Settings, Core, Camera, Visibility, Ssr, World,
  NativeTick, Bridge, TrackerScan, TrackerHud, Wheel, Player, Facilities, UiBridge, TrackerCompose, BridgeEncode, BridgeRun, BridgeResult, HudSetup, HudText, HudData, HudIdle, Count };
inline constexpr std::array names={"Present interval (not GPU time)","Enhancer present (includes limiter)",
  "Settings gates","Core graphics","Camera/uncensor/bookmarks","Visibility configuration","SSR/HDR",
  "World/NPC","Original LuaManager tick","Enhancer Lua bridge total","Tracker scan slice",
  "Tracker HUD command","Utility wheel update","Field Player update","Shared facilities","UI heartbeat","Tracker HUD composition",
  "Lua input encode/validate", "Lua DoString", "Lua result copy", "HUD setup/settings", "HUD text update", "HUD activity update", "HUD unchanged heartbeat"};
struct Counter {
  std::atomic_uint64_t count=0,sum=0,peak=0,slow=0;
  void Add(uint64_t us) {
    count.fetch_add(1,std::memory_order_relaxed);sum.fetch_add(us,std::memory_order_relaxed);
    if (us>=1000) slow.fetch_add(1,std::memory_order_relaxed);
    auto old=peak.load(std::memory_order_relaxed);
    while (old<us && !peak.compare_exchange_weak(old,us,std::memory_order_relaxed)) {}
  }
};
inline std::array<Counter,static_cast<size_t>(Job::Count)> counters;
inline std::array<Counter,32> providers; // Indexed by the tracker's stable group catalog.
inline std::atomic_bool requested=false;
inline std::atomic_uint64_t active=0;
using Clock=std::chrono::steady_clock;
inline Clock::time_point deadline{}; // Render-thread owned; exposed for offline clock-boundary tests.
struct Measure {
  Job job;
  uint64_t session=active.load(std::memory_order_relaxed);
  Clock::time_point start=session ? Clock::now() : Clock::time_point{};
  explicit Measure(Job value):job(value) {}
  void Finish() {
    if (session && active.load(std::memory_order_relaxed)==session)
      counters[static_cast<size_t>(job)].Add(static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-start).count()));
    session=0;
  }
  ~Measure() { Finish(); }
};
// Called only on the render thread. No clocks or logging while idle. Capture
// records totals in memory and emits one summary, never per-frame disk writes.
inline void Poll(const void* swapchain, std::span<const char* const> provider_names = {}) {
  static uint64_t serial=0;
  static Clock::time_point previous{};
  static const void* observed=nullptr;
  if (requested.exchange(false)) {
    if (!active.load()) {
      for (auto& c:counters) { c.count=0;c.sum=0;c.peak=0;c.slow=0; }
      for (auto& c:providers) { c.count=0;c.sum=0;c.peak=0;c.slow=0; }
      previous=Clock::now();deadline=previous+std::chrono::seconds(30);observed=swapchain;
      active.store(++serial);
      reshade::log::message(reshade::log::level::info,"Endfield performance capture started (30 seconds; CPU wall times, nested scopes overlap).");
    }
  }
  if (!active.load(std::memory_order_relaxed)) return;
  const auto now=Clock::now();
  if (swapchain==observed) {
    counters[static_cast<size_t>(Job::FrameInterval)].Add(static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(now-previous).count()));
    previous=now;
  }
  if (now<deadline) return;
  active.store(0);
  reshade::log::message(reshade::log::level::info,"Endfield performance capture finished; intervals include game/GPU/limiter waits, not just addon work.");
  for (size_t i=0;i<counters.size()+provider_names.size() && i<counters.size()+providers.size();++i) {
    const auto& counter=i<counters.size() ? counters[i] : providers[i-counters.size()];
    const auto count=counter.count.load();
    if (!count) continue;
    char line[256];
    std::snprintf(line,sizeof(line),"Endfield perf | %s%s | count=%llu avg_ms=%.4f max_ms=%.4f over_1ms=%llu",
      i<counters.size() ? "" : "Provider active CPU/cycle: ",
      i<counters.size() ? names[i] : provider_names[i-counters.size()],static_cast<unsigned long long>(count),counter.sum.load()/1000.0/count,
      counter.peak.load()/1000.0,static_cast<unsigned long long>(counter.slow.load()));
    reshade::log::message(reshade::log::level::info,line);
  }
}
}
