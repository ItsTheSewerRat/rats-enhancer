// SPDX-License-Identifier: MIT
#pragma once
#include "hdr_bindings.hpp"
#include "../core/inline_hook.hpp"
#include <rats/windowed.hpp>
#include <atomic>
#include <type_traits>

namespace wuwa::startup_window {
using rats::windowed::Size;
using SetSize=void(*)(void*,Size);
static_assert(sizeof(Size)==8 && std::is_trivially_copyable_v<Size>);

// Both launcher settings passes index the fullscreen list, even in a window.
// Only adjust their managed SetScreenResolution call. The native engine setter,
// ApplySettings, swapchain, window messages and persisted IDs remain untouched.
struct Calls {
  uintptr_t setter=0;
  void* (*settings)()=nullptr;
  uint8_t (*mode)(void*)=nullptr;
};

inline Calls Resolve(const hdr::Metadata& image) {
  constexpr const char* names[]={
      "UnrealEngine.UGameUserSettings::__SetScreenResolution_Internal",
      "UnrealEngine.UGameUserSettings::__GetGameUserSettings_Internal",
      "UnrealEngine.UGameUserSettings::__GetFullscreenMode_Internal"};
  uintptr_t entries[3]{},registrar=0;
  const auto bytes=[&](uintptr_t address,size_t length,bool code)->const unsigned char* {
    for(const auto& section:image.sections)
      if(section.executable==code && address>=section.address && length<=section.bytes.size() &&
         address-section.address<=section.bytes.size()-length)return section.bytes.data()+(address-section.address);
    return nullptr;
  };
  const auto relative=[](uintptr_t next,const unsigned char* data) {
    int32_t displacement;
    memcpy(&displacement,data,sizeof(displacement));
    return next+displacement;
  };
  // Each managed registration loads the function and its exact name into
  // RDX and RCX, then calls the same registrar. Reject aliases and ambiguity.
  for(const auto& section:image.sections) {
    if(!section.executable || section.bytes.size()<19)continue;
    const auto* begin=section.bytes.data();
    const auto* end=begin+section.bytes.size()-18;
    for(const auto* p=begin;p<end;++p) {
      if(p[1]!=0x8d || p[0]!=0x48 || p[2]!=0x15 || p[7]!=0x48 || p[8]!=0x8d || p[9]!=0x0d || p[14]!=0xe8)continue;
      const auto site=section.address+(p-begin);
      const auto name=relative(site+14,p+10);
      for(size_t n=0;n<std::size(names);++n) {
        const auto length=strlen(names[n])+1;
        const auto* text=bytes(name,length,false);
        if(!text || memcmp(text,names[n],length))continue;
        if(entries[n] || !hdr::Unique(relative(site+19,p+15),&registrar))return {};
        entries[n]=relative(site+7,p+3);
      }
    }
  }
  if(!image.Executable(registrar,1) || !image.Executable(entries[1],5) ||
     !image.Executable(entries[2],5) || entries[1]==entries[2] ||
     entries[0]==entries[1] || entries[0]==entries[2])return {};
  // The binding is a dedicated tail call. Validate the FIntPoint by-value ABI
  // against the two adjacent 32-bit stores on the receiver before detouring it.
  const auto* thunk=bytes(entries[0],5,true);
  if(!thunk || thunk[0]!=0xe9)return {};
  const auto* setter=bytes(relative(entries[0]+5,thunk+1),56,true);
  if(!setter)return {};
  uint32_t width=0,height=0;
  bool split=false;
  for(size_t offset=0;offset<40;) {
    hde64s i{};
    hde64_disasm(setter+offset,&i);
    if(!i.len || i.flags&F_ERROR || i.opcode==0xc3 || i.opcode==0xe9)break;
    offset+=i.len;
    if(i.opcode==0xc1 && i.rex_w && i.modrm==0xea && i.imm.imm8==32)split=true;
    if(i.opcode==0x89 && !i.rex && i.modrm==0x91) {
      if(split)height=i.disp.disp32;
      else width=i.disp.disp32;
    }
  }
  if(width<32 || width>4096 || (width&3) || height!=width+4)return {};
  return {entries[0],reinterpret_cast<decltype(Calls::settings)>(entries[1]),
          reinterpret_cast<decltype(Calls::mode)>(entries[2])};
}

inline Calls calls;
inline SetSize original=nullptr;
inline Size preferred;
inline std::atomic<bool> active=false;
inline ULONGLONG deadline=0;
inline std::array<unsigned char,5> patch{};
inline const std::atomic<HWND>* game_window=nullptr;

inline void Set(void* settings,Size value) {
  if(active.load() && settings && value!=preferred && value.Valid()) {
    const auto window=game_window->load();
    DWORD pid=0;
    if(GetTickCount64()>=deadline)active=false;
    else if(window && GetWindowThreadProcessId(window,&pid)==GetCurrentThreadId() &&
            pid==GetCurrentProcessId() && settings==calls.settings() && calls.mode(settings)==2) {
      MONITORINFOEXW info{};
      info.cbSize=sizeof(info);
      DEVMODEW mode{};
      mode.dmSize=sizeof(mode);
      if(GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&info) &&
         EnumDisplaySettingsW(info.szDevice,ENUM_CURRENT_SETTINGS,&mode) &&
         preferred.Fits({int(mode.dmPelsWidth),int(mode.dmPelsHeight)}))value=preferred;
    }
  }
  original(settings,value);
}

inline bool Start(const hdr::Metadata& image,Size size,const std::atomic<HWND>* window) {
  calls=Resolve(image);
  if(!calls.setter)return false;
  preferred=size;
  game_window=window;
  deadline=GetTickCount64()+300000;
  active=true;
  if(!inline_hook::Change(calls.setter,&original,&Set,true)) {
    active=false;
    return false;
  }
  return memory::Read(calls.setter,patch.data(),patch.size());
}

inline void Shutdown() {
  active=false;
  std::array<unsigned char,5> current{};
  if(original && memory::Read(calls.setter,current.data(),current.size()) && current==patch)
    inline_hook::Change(calls.setter,&original,&Set,false);
}
}
