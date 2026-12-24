// SPDX-License-Identifier: MIT
#pragma once
#include "../core/cpu_timing.hpp"
#include "outline_binding.hpp"
#include "../core/inline_hook.hpp"
#include "../core/checked_memory.hpp"
#include <atomic>
#include <mutex>
#include <unordered_set>

namespace wuwa::outline_strength {
using namespace inspector;
using instructions::Body;
using instructions::Instruction;
struct Binding {
  uintptr_t scalar_step=0,update=0,cache=0,destroy=0,table=0;
  uint32_t context_stack=0,proxy_offset=0,owner_offset=0;
  lgui::Name parameter{};
  std::vector<lgui::NativeObject> seeds;
  std::array<uint8_t,16> prefix{};
  std::string status="Material parameter binding unavailable";
};
// The preshader interpreter exceeds the small-method decoder's limit. Its
// scalar opcode precedes the first return; bound this read by native unwind data.
inline bool Load(lgui::ReadMemory read,const std::vector<lgui::Range>& code,uintptr_t address,Body* body) {
  if(body->Load(read,code,address))return true;
  DWORD64 image=0;RUNTIME_FUNCTION function{};
  auto* unwind=RtlLookupFunctionEntry(address,&image,nullptr);
  if(!unwind || !read(reinterpret_cast<uintptr_t>(unwind),&function,sizeof(function))
      || image+function.BeginAddress!=address || instructions::UnwindRoot(read,image,function)!=address)return false;
  size_t size=function.EndAddress-function.BeginAddress;
  for(unsigned count=0;count<64;++count) {
    DWORD64 next_image=0;RUNTIME_FUNCTION next{};
    auto* entry=RtlLookupFunctionEntry(address+size,&next_image,nullptr);
    if(!entry || next_image!=image || !read(reinterpret_cast<uintptr_t>(entry),&next,sizeof(next))
        || image+next.BeginAddress!=address+size || instructions::UnwindRoot(read,image,next)!=address)break;
    if(next.EndAddress<=next.BeginAddress)return false;
    size=image+next.EndAddress-address;
  }
  if(!size || size>32768 || !instructions::Contains(code,address,size))return false;
  std::vector<uint8_t> bytes(size+16);
  if(!read(address,bytes.data(),size))return false;
  body->address=address;body->size=size;body->code.clear();
  for(size_t offset=0;offset<size;) {
    Instruction i;i.address=address+offset;hde64_disasm(bytes.data()+offset,&i.code);
    auto& d=i.code;d.rex=(d.flags&F_PREFIX_REX)?static_cast<uint8_t>(0x40|(d.rex_w<<3)|(d.rex_r<<2)|(d.rex_x<<1)|d.rex_b):0;
    if((d.flags&F_ERROR) || !d.len || d.len>size-offset || d.opcode==0xcc)return false;
    body->code.push_back(i);offset+=d.len;
    if(d.opcode==0xc3){body->size=offset;return true;}
  }
  return false;
}
// Only the completed scalar value is scaled, after native instance/default
// resolution, before its four identical components enter preshader arithmetic.
inline bool ScalarStep(const Body& body,uintptr_t* step,uint32_t* context) {
  bool lookup=false,parameter=false,fallback=false;unsigned matches=0;
  for(size_t n=0;n<body.code.size();++n) {
    const auto& i=body.code[n];
    lookup|=i.Is(0xff,0x50) && i.Field()==0x60;
    parameter|=i.Is(0x8b,0xd3,0x48);
    fallback|=i.Is(0x0f,0x43,0,0x10,0xf3) && i.Field()==0x18;
    if(n+3>=body.code.size() || !i.Is(0x0f,0x44,0x42,0x11,0xf3) || i.code.sib!=0xf6 || i.Field()!=8)continue;
    const auto& y=body.code[n+1];const auto& z=body.code[n+2];const auto& restore=body.code[n+3];
    if(!y.Is(0x0f,0x44,0x42,0x11,0xf3) || y.code.sib!=0xf6 || y.Field()!=4
        || !z.Is(0x0f,0x04,0x42,0x11,0xf3) || z.code.sib!=0xf6
        || !restore.Is(0x8b,0xad,0x4c) || restore.Field()<32 || restore.Field()>4096)return false;
    *step=i.address;*context=restore.Field();++matches;
  }
  return lookup && parameter && fallback && matches==1;
}
template<class Loader>
inline Binding ResolveCode(lgui::ReadMemory read,lgui::OutlineMetadata metadata,Loader&& load) {
  Binding result;
  if(!metadata.complete)return result;
  const auto& parameters=metadata.scalar_setter.parameters;
  if(!parameters.contains("ParameterName") || !parameters.contains("Value")
      || parameters.at("ParameterName").type!="NameProperty" || parameters.at("ParameterName").offset!=0
      || parameters.at("ParameterName").size!=sizeof(lgui::Name) || parameters.at("Value").type!="FloatProperty"
      || parameters.at("Value").offset!=sizeof(lgui::Name) || parameters.at("Value").size!=4)return result;
  Body thunk,wrapper,internal,queue,command,cache,deferred;
  if(!load(metadata.scalar_setter.native_thunk,&thunk)
      || !load(instructions::ThunkTarget(thunk),&wrapper))return result;
  for(auto call:wrapper.Calls()) {
    Body candidate;
    if(!load(call,&candidate))continue;
    const auto* field=candidate.One(0x8d,0xb9,0x48);
    if(!field || field->Field()!=metadata.scalar_offset || !candidate.One(0x0f,0xf2,0,0x28))continue;
    if(internal.address)return result;
    internal=std::move(candidate);
  }
  if(!internal.address)return result;
  result.status="Material update queue unavailable";
  for(auto call:internal.Calls()) {
    Body candidate;
    if(!load(call,&candidate) || !candidate.One(0x8b,0xfa,0x48) || !candidate.One(0x8b,0xd8,0x49))continue;
    const auto* field=candidate.One(0x8b,0x87,0x48);
    if(!field || field->Field()<sizeof(lgui::Object) || field->Field()>0x4000)continue;
    if(queue.address)return result;
    result.proxy_offset=field->Field();queue=std::move(candidate);
  }
  if(!queue.address)return result;
  std::set<uintptr_t> calls;for(auto call:queue.Calls())calls.insert(call);
  uint32_t scalar_array=0;
  for(auto call:calls) {
    Body candidate;
    if(!load(call,&candidate) || !candidate.One(0x8b,0x39,0x48)
        || !candidate.One(0x0f,0x46,0,0x10,0xf3))continue;
    const auto* field=candidate.One(0x81,0xc7,0x48);
    if(!field || field->code.imm.imm32<0x20 || field->code.imm.imm32>0x1000)continue;
    uintptr_t tail=0;
    for(const auto& i:candidate.code)if(i.code.opcode==0xe9 && (i.Target()<candidate.address || i.Target()>=candidate.address+candidate.size)) {
      if(tail && tail!=i.Target())return result;tail=i.Target();
    }
    if(!tail || command.address || !load(tail,&cache))return result;
    scalar_array=field->code.imm.imm32;command=std::move(candidate);
  }
  if(!command.address || !cache.One(0xff,0x50) || !cache.One(0xff,0x90))return result;
  // 4.0 inserted a method into the render proxy table. Follow the
  // cache's virtual call, then verify its receiver against a live instance.
  const auto mark_dirty=cache.One(0xff,0x90)->Field();
  if(cache.One(0xff,0x50)->Field()!=0x28 || mark_dirty<0x80 || mark_dirty%8 || mark_dirty>=24*8)return result;
  const auto cache_calls=cache.Calls();
  if(cache_calls.empty() || !load(cache_calls.back(),&deferred))return result;
  result.cache=cache.address;result.update=deferred.address;
  result.status="Material scalar evaluator unavailable";
  std::set<uintptr_t> inspected;
  for(auto evaluate:deferred.Calls()) {
    Body evaluation;
    if(!load(evaluate,&evaluation) || !evaluation.One(0x89,0x4c,0x4c))continue;
    for(auto fill:evaluation.Calls()) {
      Body fill_body;
      if(!inspected.insert(fill).second || !load(fill,&fill_body))continue;
      for(auto scalar:fill_body.Calls()) {
        Body interpreter;uintptr_t step=0;uint32_t context=0;
        if(!load(scalar,&interpreter) || !ScalarStep(interpreter,&step,&context))continue;
        if(result.scalar_step && result.scalar_step!=step)return Binding{};
        result.scalar_step=step;result.context_stack=context;
      }
    }
  }
  if(!result.scalar_step)return result;
  result.status="Material resource lifetime unavailable";
  for(const auto& seed:metadata.instances) {
    uintptr_t proxy=0,table=0;
    if(!read(seed.address+result.proxy_offset,&proxy,8) || !proxy || !read(proxy,&table,8))continue;
    if(!result.table || table!=result.table) {
      std::array<uintptr_t,24> virtuals{};
      Body destroy,name,dirty;
      if(!read(table,virtuals.data(),sizeof(virtuals)) || !load(virtuals[0],&destroy) || destroy.size>512 ||
          !load(virtuals[0x38/8],&name) || name.size>256 || !load(virtuals[mark_dirty/8],&dirty) || dirty.size>128)continue;
      // The name accessor and the cache invalidator both load the owning material.
      const auto* owner=name.One(0x8b,0x81,0x48);
      const auto* marked=dirty.One(0x8b,0x81,0x48);
      if(!owner || !marked || marked->Field()!=owner->Field() || owner->Field()<0x20 || owner->Field()>0x1000)continue;
      bool releases_scalar=false;
      for(const auto& i:destroy.code)releases_scalar|=i.Is(0x8b,0x8b,0x48) && i.Field()==scalar_array;
      if(!releases_scalar)continue;
      uintptr_t back=0;
      if(!read(proxy+owner->Field(),&back,8) || back!=seed.address)continue;
      if(result.table)return Binding{};
      result.table=table;result.destroy=virtuals[0];result.owner_offset=owner->Field();
    }
    uintptr_t back=0;
    if(read(proxy+result.owner_offset,&back,8) && back==seed.address)result.seeds.push_back(seed);
  }
  if(!result.destroy || result.seeds.empty() || !read(result.scalar_step,result.prefix.data(),result.prefix.size()))return result;
  result.parameter=metadata.parameter;result.status.clear();return result;
}
inline Binding Resolve(lgui::ReadMemory read,const std::vector<lgui::Range>& code,lgui::OutlineMetadata metadata) {
  return ResolveCode(read,std::move(metadata),[&](uintptr_t address,Body* body){return Load(read,code,address,body);});
}
}

namespace wuwa::outline_strength {
inline std::atomic<float> requested{1.f},active{1.f};
inline Binding binding;
inline std::recursive_mutex resources_mutex;
inline std::unordered_set<uintptr_t> resources;
inline std::atomic<bool> installed{false};
inline void* bridge=nullptr;
inline RUNTIME_FUNCTION bridge_function{};
using Update=void(*)(bool);
using Destroy=uintptr_t(*)(uintptr_t,unsigned);
inline Update update_original=nullptr;
inline Destroy destroy_original=nullptr;
inline float Scale(const lgui::Name* parameter,float value,const uintptr_t* context) noexcept {
  wuwa::cpu_timing::Scope timing(wuwa::cpu_timing::Feature::Outline);
  if(parameter->comparison!=binding.parameter.comparison || parameter->number || !std::isfinite(value))return value;
  // The interpreter owns both objects for this call. No UObject reads here.
  if(!context || !*context || *reinterpret_cast<const uintptr_t*>(*context)!=binding.table){
    return value;
  }
  try {
    const std::lock_guard lock(resources_mutex);
    if(!resources.contains(*context)) {
      if(resources.size()>=8192)return value;
      resources.insert(*context);
    }
  } catch(...) {return value;}
  const float factor=active.load(std::memory_order_relaxed);
  return factor==1.f?value:value*factor;
}
inline uintptr_t DestroyResource(uintptr_t resource,unsigned flags) {
  const std::lock_guard lock(resources_mutex);
  resources.erase(resource);
  return destroy_original(resource,flags);
}
inline void UpdateResources(bool recreate) {
  static thread_local bool updating=false;
  static uint64_t refreshed_at=0;
  if(installed.load(std::memory_order_acquire) && !updating && requested.load(std::memory_order_relaxed)!=active.load(std::memory_order_relaxed)) {
    const auto now=GetTickCount64();
    // Coalesce slider dragging, but apply enable/restore immediately. Resource
    // lifetime remains protected by the existing destructor/cache lock.
    if(requested.load()!=1.f && active.load()!=1.f && now-refreshed_at<33){update_original(recreate);return;}
    cpu_timing::Scope timing(cpu_timing::Feature::OutlineRefresh);
    const std::lock_guard lock(resources_mutex);
    updating=true;
    refreshed_at=now;
    active.store(requested.load(std::memory_order_relaxed),std::memory_order_relaxed);
    // Seed already-cached materials once. New resources register naturally when
    // the interpreter evaluates their outline parameter; destruction removes them.
    for(const auto& seed:binding.seeds) {
      lgui::Slot slot{};lgui::Object object{};uintptr_t proxy=0,table=0,owner=0;
      if(memory::Read(seed.slot_address,&slot,sizeof(slot)) && slot.object==seed.address && slot.serial==seed.slot.serial
          && !(slot.flags&((1u<<28)|(1u<<29))) && memory::Read(seed.address,&object,sizeof(object))
          && object.index==seed.object.index && object.type==seed.object.type && !(object.flags&0x18030)
          && memory::Read(seed.address+binding.proxy_offset,&proxy,8) && memory::Read(proxy,&table,8) && table==binding.table
          && memory::Read(proxy+binding.owner_offset,&owner,8) && owner==seed.address
          && resources.size()<8192)resources.insert(proxy);
    }
    binding.seeds.clear();
    const std::vector<uintptr_t> pending(resources.begin(),resources.end());
    for(auto proxy:pending)if(resources.contains(proxy))reinterpret_cast<void(*)(uintptr_t,bool)>(binding.cache)(proxy,false);
    updating=false;
  }
  update_original(recreate);
}
// A small ABI-preserving bridge at the validated scalar opcode. The native
// interpreter resumes through MinHook's relocated instructions, not a fixed RVA.
inline bool Install(Binding candidate) {
  if(installed)return true;
  std::array<uint8_t,16> current{};
  if(!candidate.status.empty() || !memory::Read(candidate.scalar_step,current.data(),current.size()) || current!=candidate.prefix)return false;
  binding=std::move(candidate);resources.reserve(8192);
  auto* code=static_cast<uint8_t*>(VirtualAlloc(nullptr,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
  if(!code)return false;
  std::vector<uint8_t> bytes{0xff,0x35,0,0,0,0,0x9c,0x50,0x51,0x52,0x41,0x50,0x41,0x51,0x41,0x52,0x41,0x53,
      0x48,0x81,0xec,0x88,0,0,0};
  const auto append=[&](auto value) {const auto* p=reinterpret_cast<const uint8_t*>(&value);bytes.insert(bytes.end(),p,p+sizeof(value));};
  for(uint8_t reg=1;reg<=5;++reg)bytes.insert(bytes.end(),{0xf3,0x0f,0x7f,static_cast<uint8_t>(0x44|(reg<<3)),0x24,static_cast<uint8_t>(0x20+(reg-1)*16)});
  bytes.insert(bytes.end(),{0x48,0x8b,0xcb,0x0f,0x28,0xc8,0x4c,0x8b,0x85});append(binding.context_stack);
  bytes.insert(bytes.end(),{0x48,0xb8});append(reinterpret_cast<uintptr_t>(&Scale));bytes.insert(bytes.end(),{0xff,0xd0});
  for(uint8_t reg=1;reg<=5;++reg)bytes.insert(bytes.end(),{0xf3,0x0f,0x6f,static_cast<uint8_t>(0x44|(reg<<3)),0x24,static_cast<uint8_t>(0x20+(reg-1)*16)});
  bytes.insert(bytes.end(),{0x48,0x81,0xc4,0x88,0,0,0,0x41,0x5b,0x41,0x5a,0x41,0x59,0x41,0x58,0x5a,0x59,0x58,0x9d,0x48,0x8d,0x64,0x24,8,
      0xf3,0x41,0x0f,0x11,0x47,0x0c,0xff,0x25,0,0,0,0});
  const auto jump=bytes.size();append(uintptr_t{0});
  // A synthetic return PC gives the bridge a real unwind frame even though
  // MinHook enters by jump. Unwinding then resumes in the native interpreter.
  const auto return_slot=bytes.size();append(binding.scalar_step);
  const int32_t return_displacement=static_cast<int32_t>(return_slot-6);
  std::memcpy(bytes.data()+2,&return_displacement,4);
  std::memcpy(code,bytes.data(),bytes.size());
  // Describe all stack changes, including partially executed prologue pushes.
  const uint8_t unwind[]{1,19,10,0,19,1,17,0,12,2,10,2,8,2,6,2,4,2,3,2,2,2,1,2};
  std::memcpy(code+512,unwind,sizeof(unwind));
  bridge_function={6,static_cast<DWORD>(bytes.size()),512};
  DWORD old=0;
  if(!VirtualProtect(code,4096,PAGE_EXECUTE_READ,&old) || !RtlAddFunctionTable(&bridge_function,1,reinterpret_cast<DWORD64>(code))) {
    VirtualFree(code,0,MEM_RELEASE);return false;
  }
  FlushInstructionCache(GetCurrentProcess(),code,bytes.size());
  // Create the scalar hook without enabling it until the trampoline address is
  // written into the bridge. Other hooks see active=1 until all are installed.
  bool scalar_created=false,destructor_installed=false,update_installed=false;
  {
    const std::lock_guard lock(inline_hook::mutex);
    if(inline_hook::hooks || inline_hook::startup_slot || MH_Initialize()==MH_OK) {
      void* trampoline=nullptr;
      if(MH_CreateHook(reinterpret_cast<void*>(binding.scalar_step),code,&trampoline)==MH_OK) {
        scalar_created=true;++inline_hook::hooks;
        if(VirtualProtect(code,4096,PAGE_READWRITE,&old)) {
          std::memcpy(code+jump,&trampoline,8);
          if(!VirtualProtect(code,4096,PAGE_EXECUTE_READ,&old)) {
            MH_RemoveHook(reinterpret_cast<void*>(binding.scalar_step));scalar_created=false;--inline_hook::hooks;
          } else FlushInstructionCache(GetCurrentProcess(),code,bytes.size());
        } else {MH_RemoveHook(reinterpret_cast<void*>(binding.scalar_step));scalar_created=false;--inline_hook::hooks;}
      }
    }
  }
  if(scalar_created)destructor_installed=inline_hook::Change(binding.destroy,&destroy_original,DestroyResource,true);
  if(destructor_installed)update_installed=inline_hook::Change(binding.update,&update_original,UpdateResources,true);
  if(update_installed) {
    const std::lock_guard lock(inline_hook::mutex);
    if(MH_EnableHook(reinterpret_cast<void*>(binding.scalar_step))==MH_OK){bridge=code;installed.store(true,std::memory_order_release);return true;}
  }
  if(update_installed)inline_hook::Change(binding.update,&update_original,UpdateResources,false);
  if(destructor_installed)inline_hook::Change(binding.destroy,&destroy_original,DestroyResource,false);
  if(scalar_created){const std::lock_guard lock(inline_hook::mutex);MH_RemoveHook(reinterpret_cast<void*>(binding.scalar_step));--inline_hook::hooks;}
  RtlDeleteFunctionTable(&bridge_function);VirtualFree(code,0,MEM_RELEASE);return false;
}
}
