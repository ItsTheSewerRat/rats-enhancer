#pragma once
#include "../core/cpu_timing.hpp"
#include "hdr_bindings.hpp"
#include "../core/inline_hook.hpp"
#include <include/reshade.hpp>
#include <atomic>
#include <cstdlib>
#include <future>
#include <mutex>
// Route overlay and after-postprocess LGUI through the engine-owned HDR UI target.
namespace wuwa::hdr {
using Fn5=uintptr_t(*)(uintptr_t,uintptr_t,uintptr_t,uintptr_t,uintptr_t);
using Fn6=uintptr_t(*)(uintptr_t,uintptr_t,uintptr_t,uintptr_t,uintptr_t,uintptr_t);
using Fn12=uintptr_t(*)(uintptr_t,uintptr_t,uintptr_t,uintptr_t,uintptr_t,uintptr_t,uintptr_t,uintptr_t,uintptr_t,uintptr_t,uintptr_t,uintptr_t);
inline Bindings binding;
inline Fn5 slate_original=nullptr,pass_original=nullptr,early_pass_original=nullptr,after_pass_original=nullptr;
inline Fn6 late_original=nullptr,early_original=nullptr,after_original=nullptr;
inline Fn12 batches_original=nullptr;
inline std::atomic<bool> enabled=false;
inline bool installed=false;
inline std::atomic<unsigned> owner_thread=0;
inline uintptr_t pooled=0,texture=0,release=0;
inline uint32_t width=0,height=0;
inline bool rendered=false,cleared_ui=false;
inline std::atomic<const char*> status="Inactive";
inline uintptr_t viewport_owner=0;
inline ViewportLifetime lifetime;
inline uintptr_t(*destroy_original)(uintptr_t,uint32_t)=nullptr;
inline uintptr_t(*release_original)(uintptr_t)=nullptr;
struct Scope {uintptr_t graph=0,original=0,target=0;bool applied=false,redirect_at_submission=false;std::array<uint32_t,2> extent{};std::array<int32_t,4> rect{};};
inline thread_local Scope* current=nullptr;
inline bool Cvar(uintptr_t slot){uintptr_t data=0;std::array<int32_t,2> v{};return memory::Read(slot,&data,8) && data && memory::Read(data,v.data(),8) && v[0]==1 && v[1]==1;}
inline bool Active(){return enabled.load(std::memory_order_relaxed) && Cvar(binding.hdr_value) && Cvar(binding.composite_value);}
inline bool Writable(uintptr_t address,size_t size){MEMORY_BASIC_INFORMATION m{};return VirtualQuery(reinterpret_cast<void*>(address),&m,sizeof(m)) && m.State==MEM_COMMIT && !(m.Protect&(PAGE_GUARD|PAGE_NOACCESS)) && (m.Protect&(PAGE_READWRITE|PAGE_EXECUTE_READWRITE)) && address>=reinterpret_cast<uintptr_t>(m.BaseAddress) && size<=m.RegionSize-(address-reinterpret_cast<uintptr_t>(m.BaseAddress));}
inline void Drop(){if(pooled && release)reinterpret_cast<uint32_t(*)(uintptr_t)>(release)(pooled);pooled=texture=release=0;width=height=0;viewport_owner=0;}
inline bool Pool(uintptr_t candidate,uintptr_t* native,uint32_t* w,uint32_t* h,uintptr_t* add,uintptr_t* drop){
 std::array<uintptr_t,9> table{};uintptr_t vtable=0;uint8_t format=0;
 if(!candidate || !memory::Read(candidate,&vtable,8) || !memory::Read(vtable,table.data(),sizeof(table)) || !memory::Read(candidate+binding.pool_texture,native,8) || !*native || !memory::Read(*native+binding.width,w,4) || !memory::Read(*native+binding.height,h,4) || !memory::Read(*native+binding.format,&format,1) || format!=2 || *w<64 || *h<64 || *w>16384 || *h>16384)return false;
 std::array<unsigned char,80> code{};hde64s i{};
 if(!memory::Read(table[2],code.data(),code.size()))return false;hde64_disasm(code.data(),&i);
 if(i.flags&F_ERROR || i.opcode!=0x8d || i.modrm!=0x41 || !i.rex_w || code[i.len]!=0xc3)return false;
 const auto desc=candidate+i.disp.disp8;uintptr_t name=0;std::array<wchar_t,11> text{};std::array<uint32_t,5> clear{};
 if(!memory::Read(desc,&name,8) || !memory::Read(name,text.data(),sizeof(text)) || memcmp(text.data(),L"UITargetRT",sizeof(text)) || !memory::Read(desc+8,clear.data(),sizeof(clear)) || clear[0]!=1 || clear[1] || clear[2] || clear[3] || clear[4])return false;
 if(!memory::Read(table[7],code.data(),code.size()))return false;uint32_t counter=0;bool increment=false,store=false;
 for(size_t n=0;n<48;){hde64_disasm(code.data()+n,&i);if(!i.len || i.flags&F_ERROR)return false;if(i.opcode==0x8b && i.modrm==0x81)counter=i.disp.disp32;if(i.opcode==0xff && i.modrm==0xc0)increment=true;if(counter && i.opcode==0x89 && i.modrm==0x81 && i.disp.disp32==counter)store=true;if(i.opcode==0xc3)break;n+=i.len;}
 Body r;if(!counter || !increment || !store || !r.Load(table[8]))return false;bool decrement=false;
 for(const auto& a:r.code)decrement|=a.d.opcode==0x83 && a.d.modrm==0xa9 && a.d.disp.disp32==counter && a.d.imm.imm8==1;
 uint32_t references=0;if(!decrement || !memory::Read(candidate+counter,&references,4) || references==0 || references>1000000)return false;
 *add=table[7];*drop=table[8];return true;
}
inline uintptr_t RoutePass(Fn5 original,uintptr_t self,uintptr_t name,uintptr_t parameters,uintptr_t flags,uintptr_t capture){
 wuwa::cpu_timing::Scope timing(wuwa::cpu_timing::Feature::LGUIHDR);

 if(current){
  uintptr_t target=0,uniform=0,data=0;uint32_t load=0,hdr=0;
  const bool readable=memory::Read(parameters+binding.params_color,&target,8) && memory::Read(parameters,&uniform,8) && uniform && memory::Read(uniform+binding.uniform_data,&data,8) && data && memory::Read(data+binding.hdr,&hdr,4) && memory::Read(parameters+binding.params_load,&load,4);
  bool geometry=true;
  if(current->redirect_at_submission){
   std::array<uint32_t,2> extent{};std::array<int32_t,4> viewport{},rect{};
   geometry=memory::Read(capture+binding.after_extent,extent.data(),sizeof(extent)) && extent==current->extent &&
       memory::Read(capture+binding.after_viewport,viewport.data(),sizeof(viewport)) && viewport==current->rect &&
       memory::Read(capture+binding.after_rect,rect.data(),sizeof(rect)) && rect==current->rect &&
       Writable(capture+binding.after_viewport,binding.after_rect+sizeof(rect)-binding.after_viewport);
  }
  if(target==(current->redirect_at_submission?current->original:current->target) && Writable(parameters+binding.params_color,8)){
   if(readable && geometry && hdr==1 && load==0xffff0001 && !current->applied && Writable(parameters+binding.params_load,4) && Writable(data+binding.hdr,4)){
    if(current->redirect_at_submission){
     const std::array<uint32_t,2> extent{width,height};const std::array<int32_t,4> rect{0,0,static_cast<int32_t>(width),static_cast<int32_t>(height)};
     memcpy(reinterpret_cast<void*>(capture+binding.after_extent),extent.data(),sizeof(extent));
     memcpy(reinterpret_cast<void*>(capture+binding.after_viewport),rect.data(),sizeof(rect));
     memcpy(reinterpret_cast<void*>(capture+binding.after_rect),rect.data(),sizeof(rect));
    }
    const uint32_t clear_load=rendered?0xffff0001:0xffff0002,disabled=0;memcpy(reinterpret_cast<void*>(parameters+binding.params_color),&current->target,8);memcpy(reinterpret_cast<void*>(parameters+binding.params_load),&clear_load,4);memcpy(reinterpret_cast<void*>(data+binding.hdr),&disabled,4);current->applied=true;rendered=true;status="Applied";
   }else{memcpy(reinterpret_cast<void*>(parameters+binding.params_color),&current->original,8);status="Unavailable: UI contract";}
  }else{enabled=false;status="Unavailable: UI contract";}
 }
 timing.Finish(); // Original engine submission is not Enhancer CPU overhead.
 return original(self,name,parameters,flags,capture);
}
inline uintptr_t Pass(uintptr_t self,uintptr_t name,uintptr_t parameters,uintptr_t flags,uintptr_t capture){return RoutePass(pass_original,self,name,parameters,flags,capture);}
inline uintptr_t EarlyPass(uintptr_t self,uintptr_t name,uintptr_t parameters,uintptr_t flags,uintptr_t capture){return RoutePass(early_pass_original,self,name,parameters,flags,capture);}
inline uintptr_t AfterPass(uintptr_t self,uintptr_t name,uintptr_t parameters,uintptr_t flags,uintptr_t capture){return RoutePass(after_pass_original,self,name,parameters,flags,capture);}
inline uintptr_t After(uintptr_t self,uintptr_t graph,uintptr_t color,uintptr_t depth,uintptr_t view,uintptr_t flags){
 wuwa::cpu_timing::Scope timing(wuwa::cpu_timing::Feature::LGUIHDR);
 if(GetCurrentThreadId()!=owner_thread.load(std::memory_order_relaxed) || !pooled || current || !Active()){timing.Finish();return after_original(self,graph,color,depth,view,flags);}
 // Keep reference arguments unchanged. At submission, retarget the color
 // attachment and its captured viewport; the native callback rebuilds view
 // uniforms for that output while keeping its original depth sampling.
 struct ScreenTexture {uintptr_t texture;std::array<int32_t,4> rect;};
 ScreenTexture source{};std::array<uint32_t,2> extent{};uint8_t stencil=1;
 if(!memory::Read(color,&source,sizeof(source)) || !source.texture || !memory::Read(source.texture+binding.rdg_extent,extent.data(),sizeof(extent)) ||
    extent[0]<64 || extent[1]<64 || extent[0]>16384 || extent[1]>16384 || source.rect[0] || source.rect[1] ||
    source.rect[2]<64 || source.rect[3]<64 || source.rect[2]>static_cast<int32_t>(extent[0]) || source.rect[3]>static_cast<int32_t>(extent[1]) ||
    std::abs(static_cast<int64_t>(source.rect[2])*height-static_cast<int64_t>(source.rect[3])*width)>static_cast<int64_t>(width)+height ||
    !memory::Read(view+binding.stencil,&stencil,1) || stencil){timing.Finish();return after_original(self,graph,color,depth,view,flags);}
 const auto target=reinterpret_cast<uintptr_t(*)(uintptr_t,const uintptr_t*,uint8_t)>(binding.external)(graph,&pooled,0);
 if(!target){timing.Finish();return after_original(self,graph,color,depth,view,flags);}
 Scope scope{graph,source.texture,target,false,true,extent,source.rect};current=&scope;
 timing.Finish();
 const auto result=after_original(self,graph,color,depth,view,flags);
 wuwa::cpu_timing::Scope cleanup(wuwa::cpu_timing::Feature::LGUIHDR);
 current=nullptr;return result;
}
inline uintptr_t Route(Fn6 original,uintptr_t self,uintptr_t graph,uintptr_t color,uintptr_t depth,uintptr_t view,uintptr_t flags){
 wuwa::cpu_timing::Scope timing(wuwa::cpu_timing::Feature::LGUIHDR);
 if(GetCurrentThreadId()!=owner_thread.load(std::memory_order_relaxed) || !pooled || current || !Active()){timing.Finish();return original(self,graph,color,depth,view,flags);}
 std::array<int32_t,4> rect{};uint8_t stencil=1;
 if(!memory::Read(view+binding.rect,rect.data(),sizeof(rect)) || rect[0] || rect[1] || rect[2]!=static_cast<int32_t>(width) || rect[3]!=static_cast<int32_t>(height) || !memory::Read(view+binding.stencil,&stencil,1) || stencil){status="Unavailable: UI contract";timing.Finish();return original(self,graph,color,depth,view,flags);}
 const auto target=reinterpret_cast<uintptr_t(*)(uintptr_t,const uintptr_t*,uint8_t)>(binding.external)(graph,&pooled,0);
 if(!target){status="Unavailable: UI contract";timing.Finish();return original(self,graph,color,depth,view,flags);}
 Scope scope{graph,color,target,false};current=&scope;
 timing.Finish();
 const auto result=original(self,graph,target,depth,view,flags);
 wuwa::cpu_timing::Scope cleanup(wuwa::cpu_timing::Feature::LGUIHDR);
 current=nullptr;return result;
}
inline uintptr_t Late(uintptr_t self,uintptr_t graph,uintptr_t color,uintptr_t depth,uintptr_t view,uintptr_t flags){return Route(late_original,self,graph,color,depth,view,flags);}
inline uintptr_t Early(uintptr_t self,uintptr_t graph,uintptr_t color,uintptr_t depth,uintptr_t view,uintptr_t flags){return Route(early_original,self,graph,color,depth,view,flags);}
inline uintptr_t Batches(uintptr_t target,uintptr_t clear,uintptr_t a3,uintptr_t viewport,uintptr_t a5,uintptr_t a6,uintptr_t a7,uintptr_t a8,uintptr_t a9,uintptr_t a10,uintptr_t a11,uintptr_t a12){
 wuwa::cpu_timing::Scope timing(wuwa::cpu_timing::Feature::LGUIHDR);
 uintptr_t native=0;
 if(GetCurrentThreadId()==owner_thread.load(std::memory_order_relaxed) && pooled && memory::Read(target,&native,8) && native==texture){clear=rendered?0:1;if(clear)cleared_ui=true;}
 timing.Finish();
 return batches_original(target,clear,a3,viewport,a5,a6,a7,a8,a9,a10,a11,a12);
}
inline uintptr_t DestroyViewport(uintptr_t self,uint32_t flags){
 wuwa::cpu_timing::Scope timing(wuwa::cpu_timing::Feature::LGUIHDR);
 if(self==viewport_owner)Drop();timing.Finish();return destroy_original(self,flags);
}
inline uintptr_t ReleaseViewport(uintptr_t self){
 wuwa::cpu_timing::Scope timing(wuwa::cpu_timing::Feature::LGUIHDR);
 if(self==viewport_owner)Drop();timing.Finish();return release_original(self);
}
inline bool BindLifetime(uintptr_t viewport){
 uintptr_t table=0;if(!memory::Read(viewport,&table,8))return false;
 if(lifetime.destroy){uintptr_t destroy=0;return memory::Read(table,&destroy,8) && destroy==lifetime.destroy;}
 ViewportLifetime found;if(!ResolveViewport(table,binding,&found))return false;
 if(!inline_hook::Change(found.destroy,&destroy_original,&DestroyViewport,true))return false;
 if(!inline_hook::Change(found.release,&release_original,&ReleaseViewport,true)){inline_hook::Change(found.destroy,&destroy_original,&DestroyViewport,false);return false;}
 lifetime=found;return true;
}
inline uintptr_t Slate(uintptr_t self,uintptr_t command,uintptr_t viewport,uintptr_t batches,uintptr_t a5){
 wuwa::cpu_timing::Scope before(wuwa::cpu_timing::Feature::LGUIHDR);
 if(GetCurrentThreadId()==owner_thread.load(std::memory_order_relaxed))cleared_ui=false;
 before.Finish();
 const auto result=slate_original(self,command,viewport,batches,a5);
 wuwa::cpu_timing::Scope after(wuwa::cpu_timing::Feature::LGUIHDR);
 const auto thread=GetCurrentThreadId();unsigned expected=0;owner_thread.compare_exchange_strong(expected,thread);
 if(thread!=owner_thread.load(std::memory_order_relaxed))return result;
 rendered=false;
 if(!Active()){if(!pooled || cleared_ui)Drop();if(enabled)status="Inactive";return result;}
 uintptr_t candidate=0;if(!memory::Read(viewport+binding.viewport_ui,&candidate,8)){Drop();return result;}
 if(candidate==pooled){viewport_owner=viewport;return result;}
 if(!BindLifetime(viewport)){enabled=false;Drop();status="Unavailable: viewport lifecycle";return result;}
 uintptr_t native=0,add=0,drop=0;uint32_t w=0,h=0;
 if(!Pool(candidate,&native,&w,&h,&add,&drop)){Drop();status="Unavailable: UI contract";return result;}
 reinterpret_cast<uint32_t(*)(uintptr_t)>(add)(candidate);Drop();viewport_owner=viewport;pooled=candidate;texture=native;release=drop;width=w;height=h;return result;
}

inline bool Install(const Bindings& resolved){
 binding=resolved;
 const bool slate=inline_hook::Change(binding.slate,&slate_original,&Slate,true);
 const bool late=slate && inline_hook::Change(binding.late,&late_original,&Late,true);
 const bool pass=late && inline_hook::Change(binding.pass,&pass_original,&Pass,true);
 const bool early=pass && inline_hook::Change(binding.early,&early_original,&Early,true);
 const bool early_pass=early && inline_hook::Change(binding.early_pass,&early_pass_original,&EarlyPass,true);
 const bool after=early_pass && inline_hook::Change(binding.after,&after_original,&After,true);
 const bool after_pass=after && inline_hook::Change(binding.after_pass,&after_pass_original,&AfterPass,true);
 const bool batches=after_pass && inline_hook::Change(binding.batches,&batches_original,&Batches,true);
 if(!batches){if(after_pass)inline_hook::Change(binding.after_pass,&after_pass_original,&AfterPass,false);if(after)inline_hook::Change(binding.after,&after_original,&After,false);if(early_pass)inline_hook::Change(binding.early_pass,&early_pass_original,&EarlyPass,false);if(early)inline_hook::Change(binding.early,&early_original,&Early,false);if(pass)inline_hook::Change(binding.pass,&pass_original,&Pass,false);if(late)inline_hook::Change(binding.late,&late_original,&Late,false);if(slate)inline_hook::Change(binding.slate,&slate_original,&Slate,false);status="Unavailable: native hook";return false;}
 installed=true;enabled=true;status="Ready";return true;
}
inline std::mutex pump_mutex;
inline bool started=false;
struct Discovery {Bindings binding;bool valid=false;};
inline std::future<Discovery> pending;
inline void Pump(reshade::api::swapchain* swapchain){
  wuwa::cpu_timing::Scope timing(wuwa::cpu_timing::Feature::HDR);
 const std::unique_lock lock(pump_mutex,std::try_to_lock);if(!lock.owns_lock())return;
 if(pending.valid() && pending.wait_for(std::chrono::seconds(0))==std::future_status::ready){
  try{auto result=pending.get();if(result.valid)Install(result.binding);else status="Unavailable: native bindings";}catch(...){status="Unavailable: native bindings";}
 }
 if(started || !swapchain || swapchain->get_device()->get_api()!=reshade::api::device_api::d3d12 || swapchain->get_color_space()!=reshade::api::color_space::hdr10_pq)return;
 // Native callbacks and worker publication follow the addon's pinned lifetime.
 HMODULE pinned=nullptr;if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,reinterpret_cast<LPCWSTR>(&Pump),&pinned)){status="Unavailable: module lifetime";started=true;return;}
 started=true;status="Resolving";
 try{pending=std::async(std::launch::async,[]{SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);Discovery result;result.valid=Resolve(&result.binding);return result;});}catch(...){status="Unavailable: native bindings";}
}
}
