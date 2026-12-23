// SPDX-License-Identifier: MIT
#pragma once
#include "../core/cpu_timing.hpp"
#include "fps_pacer.hpp"
#include "../core/inline_hook.hpp"
#include "sl_dlss_g.h"
#include <include/reshade.hpp>
#include <atomic>
#include <array>
#include <cstring>
namespace wuwa::fps {
inline std::array<std::atomic<int>,3> limits{120,240,60};
inline std::array<std::atomic<bool>,3> enabled{false,false,false};
inline std::atomic<bool> generation{false},observed{false},available{false},retry{true};
inline std::atomic<uint32_t> frame_multiplier{1};
inline std::atomic<uint32_t> generation_viewport{UINT32_MAX};
inline std::atomic<uint64_t> generation_epoch{0};
inline std::atomic<HWND> game_window{nullptr};
inline std::atomic<bool> presentation_ready{false},frames_observed{false};
inline std::mutex frame_mutex;
inline Pacer frame_pacer;
inline uint32_t last_frame=0;
inline uint64_t last_epoch=0;
inline bool have_frame=false;
inline std::mutex hook_mutex;
inline std::atomic<unsigned> swapchain_count{0};
inline PFun_slDLSSGSetOptions* original=nullptr;
inline PFun_slSetConstants* constants_original=nullptr;
inline uintptr_t entry=0,constants_entry=0;
inline std::array<unsigned char,16> installed{},constants_installed{};
inline sl::Result Observe(const sl::ViewportHandle& viewport,const sl::DLSSGOptions& options) {
  const auto result=original(viewport,options);
  if(result==sl::Result::eOk && options.structType==sl::DLSSGOptions::s_structType && options.structVersion>=1){
    // Generated presents can be above or below ReShade in the proxy chain.
    // Track options here, but pace only the application's real-frame tokens.
    const bool active=options.mode!=sl::DLSSGMode::eOff && options.numFramesToGenerate!=0;
    const uint32_t multiplier=active && options.numFramesToGenerate<UINT32_MAX?options.numFramesToGenerate+1:1;
    bool changed=frame_multiplier.exchange(multiplier)!=multiplier;
    changed|=generation_viewport.exchange(static_cast<uint32_t>(viewport))!=static_cast<uint32_t>(viewport);
    changed|=generation.exchange(active)!=active;
    if(changed)generation_epoch.fetch_add(1);
    observed.store(true);
  }
  return result;
}
inline sl::Result Constants(const sl::Constants& values,const sl::FrameToken& frame,const sl::ViewportHandle& viewport) {
  const auto result=constants_original(values,frame,viewport);
  cpu_timing::Scope timing(cpu_timing::Feature::FPS);
  if(result!=sl::Result::eOk || !available.load() || !observed.load() ||
     static_cast<uint32_t>(viewport)!=generation_viewport.load() ||
     frame.structType!=sl::FrameToken::s_structType || frame.structVersion<1)return result;
  frames_observed.store(true,std::memory_order_relaxed);
  const auto window=game_window.load();
  const bool active=generation.load() && enabled[1].load() && presentation_ready.load() &&
                    window && GetForegroundWindow()==window && limits[1].load()>0;
  const std::lock_guard lock(frame_mutex);
  if(!active){frame_pacer.Wait(0);have_frame=false;return result;}
  const auto index=static_cast<uint32_t>(frame);
  const auto epoch=generation_epoch.load();
  if(epoch!=last_epoch){frame_pacer.Wait(0);have_frame=false;last_epoch=epoch;}
  if(have_frame && last_frame==index)return result;
  have_frame=true;last_frame=index;
  const auto limit=static_cast<float>(limits[1].load())/frame_multiplier.load();
  timing.Finish();
  frame_pacer.Wait(limit);
  return result;
}
inline void BindGeneration() {
  if(!retry.load() || !retry.exchange(false) || available.load() || (!enabled[0].load() && !enabled[1].load()))return;
  std::lock_guard lock(hook_mutex);
  if(entry || constants_entry)return;
  const auto module=GetModuleHandleW(L"sl.interposer.dll");if(!module)return;
  auto* get=reinterpret_cast<PFun_slGetFeatureFunction*>(GetProcAddress(module,"slGetFeatureFunction"));void* target=nullptr;
  const auto constants=GetProcAddress(module,"slSetConstants");
  if(!constants || !get || get(sl::kFeatureDLSS_G,"slDLSSGSetOptions",target)!=sl::Result::eOk || !target)return;
  for(const auto address:{reinterpret_cast<uintptr_t>(target),reinterpret_cast<uintptr_t>(constants)}){
    MEMORY_BASIC_INFORMATION region{};
    if(!VirtualQuery(reinterpret_cast<void*>(address),&region,sizeof(region)) || region.State!=MEM_COMMIT || (region.Protect&(PAGE_GUARD|PAGE_NOACCESS))
        || !(region.Protect&(PAGE_EXECUTE|PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY)))return;
  }
  entry=reinterpret_cast<uintptr_t>(target);
  constants_entry=reinterpret_cast<uintptr_t>(constants);
  if(!wuwa::inline_hook::Change(entry,&original,&Observe,true)){entry=constants_entry=0;return;}
  std::memcpy(installed.data(),target,installed.size());
  if(!wuwa::inline_hook::Change(constants_entry,&constants_original,&Constants,true)){
    if(wuwa::inline_hook::Change(entry,&original,&Observe,false))entry=0;
    constants_entry=0;return;
  }
  std::memcpy(constants_installed.data(),reinterpret_cast<void*>(constants_entry),constants_installed.size());
  available.store(true);
}
inline void Stop() {
  std::lock_guard lock(hook_mutex);
  available.store(false);
  if(constants_entry && std::memcmp(reinterpret_cast<void*>(constants_entry),constants_installed.data(),constants_installed.size())==0 &&
     wuwa::inline_hook::Change(constants_entry,&constants_original,&Constants,false))constants_entry=0;
  if(entry && std::memcmp(reinterpret_cast<void*>(entry),installed.data(),installed.size())==0 &&
     wuwa::inline_hook::Change(entry,&original,&Observe,false))entry=0;
  observed.store(false);generation.store(false);frame_multiplier.store(1);frames_observed.store(false);
  game_window.store(nullptr);presentation_ready.store(false);generation_epoch.fetch_add(1);
}
inline float ActiveLimit(bool foreground) {
  const size_t index=!foreground?2:observed.load() && generation.load()?1:0;
  // FG is paced by Constants once per real frame, never by generated presents.
  if(index==1 || !enabled[index].load())return 0.f;
  return static_cast<float>(limits[index].load());
}
struct __declspec(uuid("14B870DA-3A7C-46F6-B35B-0D79DBA65B3D")) Swapchain {
  Pacer pacer;
  unsigned resume=120;
};
inline void Init(reshade::api::swapchain* swapchain,bool) {
  swapchain->create_private_data<Swapchain>();++swapchain_count;retry.store(true);
  // Startup settings can run before the first Present.
  HWND empty=nullptr;
  if(auto window=static_cast<HWND>(swapchain->get_hwnd()))game_window.compare_exchange_strong(empty,window);
}
inline void Destroy(reshade::api::swapchain* swapchain,bool) {swapchain->destroy_private_data<Swapchain>();if(--swapchain_count==0)Stop();}
inline void Present(reshade::api::command_queue*,reshade::api::swapchain* swapchain,const reshade::api::rect*,const reshade::api::rect*,uint32_t,const reshade::api::rect*) {
  cpu_timing::Scope timing(cpu_timing::Feature::FPS);
  auto* state=swapchain->get_private_data<Swapchain>();if(!state)return;
  BindGeneration();
  const auto window=static_cast<HWND>(swapchain->get_hwnd());
  const bool foreground=!window || GetForegroundWindow()==window;
  const auto current=game_window.load();
  if(window && window!=current && (!current || foreground))game_window.store(window);
  if(state->resume){--state->resume;return;}
  if(!presentation_ready.load())presentation_ready.store(true);
  const float limit=ActiveLimit(foreground);
  timing.Finish();
  state->pacer.Wait(limit);
}
inline void Use(bool attach) {
  if(attach){
    reshade::register_event<reshade::addon_event::init_swapchain>(Init);
    reshade::register_event<reshade::addon_event::destroy_swapchain>(Destroy);
    reshade::register_event<reshade::addon_event::present>(Present);
  }else{
    reshade::unregister_event<reshade::addon_event::present>(Present);
    reshade::unregister_event<reshade::addon_event::init_swapchain>(Init);
    reshade::unregister_event<reshade::addon_event::destroy_swapchain>(Destroy);
    Stop();
  }
}
}
