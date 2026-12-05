// SPDX-License-Identifier: MIT
#pragma once
#include <Windows.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <memory>
#include <mutex>

namespace wuwa::cpu_timing {
enum class Feature {Runtime,Bindings,Layout,Spawn,Hide,Reveal,Setters,Graphics,CVars,Camera,Overlay,Hotkeys,HDR,Outline,FPS,Input,Hierarchy,Plan,UiLocks,Discovery,OutlineRefresh,HZB,BackgroundHierarchy,LGUIHDR,GameplayBindings,Count};
inline constexpr const char* names[]={"Runtime maintenance","UI bindings","UI layout guard","UI first-show binding",
    "UI hiding / restoration","UI reveal conditions","UI setter guards","Graphics maintenance","CVar overrides",
    "Camera maintenance","Enhancer menu","Hotkeys","HDR maintenance","Outline strength","FPS limiter (excluding wait)","Background input checks",
    "UI hierarchy capture","UI binding plan","UI guard lock waits","Full engine discovery","Outline cache refresh","HZB compatibility","Background UI hierarchy","LGUI HDR compositing","Gameplay binding recovery"};
inline int64_t Now(){LARGE_INTEGER value{};QueryPerformanceCounter(&value);return value.QuadPart;}
inline const int64_t frequency=[] {LARGE_INTEGER value{};QueryPerformanceFrequency(&value);return value.QuadPart;}();
struct Metric {std::atomic<uint64_t> ticks{0},calls{0},maximum{0};};
struct Capture {
  int64_t begin=0,end=0;
  std::array<Metric,static_cast<size_t>(Feature::Count)> metrics;
};
inline std::atomic<bool> enabled{false};
inline std::atomic<std::shared_ptr<Capture>> capture;
inline std::mutex capture_mutex;
// A new session owns fresh counters. In-flight scopes retain the old session.
inline void Start(double seconds=10,double delay=3) {
  const std::lock_guard lock(capture_mutex);
  auto next=std::make_shared<Capture>();
  next->begin=Now()+static_cast<int64_t>(delay*frequency);
  next->end=next->begin+static_cast<int64_t>(seconds*frequency);
  capture.store(std::move(next));enabled.store(true);
}
class Scope {
  std::shared_ptr<Capture> session;
  Scope* parent=nullptr;
  int64_t begin=0,children=0;
  Feature feature;
  inline static thread_local Scope* current=nullptr;
public:
  explicit Scope(Feature id):feature(id) {
    if(!enabled.load(std::memory_order_relaxed))return;
    session=capture.load();
    if(!session)return;
    begin=Now();
    if(begin<session->begin || begin>=session->end){session.reset();return;}
    parent=current;current=this;
  }
  Scope(const Scope&)=delete;
  Scope& operator=(const Scope&)=delete;
  void Finish() {
    if(!session)return;
    const auto elapsed=std::max<int64_t>(0,std::min(Now(),session->end)-begin);
    current=parent;
    if(parent && parent->session==session)parent->children+=elapsed;
    const auto own=static_cast<uint64_t>(std::max<int64_t>(0,elapsed-children));
    auto& metric=session->metrics[static_cast<size_t>(feature)];
    metric.ticks.fetch_add(own,std::memory_order_relaxed);
    metric.calls.fetch_add(1,std::memory_order_relaxed);
    auto maximum=metric.maximum.load(std::memory_order_relaxed);
    while(maximum<own && !metric.maximum.compare_exchange_weak(maximum,own,std::memory_order_relaxed)){}
    session.reset();
  }
  ~Scope(){Finish();}
};
// Called from an existing frame callback, never a timer thread or file poll.
inline void Poll() {
  if(!enabled.load(std::memory_order_relaxed))return;
  const std::lock_guard lock(capture_mutex);
  const auto session=capture.load();
  if(session && Now()>=session->end)enabled.store(false);
}
}
