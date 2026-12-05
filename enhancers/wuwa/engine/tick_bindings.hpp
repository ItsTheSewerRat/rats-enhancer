// SPDX-License-Identifier: MIT
#pragma once
#include "native_instructions.hpp"
namespace wuwa::tick_binding {
struct OwnedHook {uintptr_t slot=0,original=0,observer=0;};
struct Binding {
  uintptr_t slot=0,execute=0,actor_dispatch=0,manager_update=0;
  uint32_t owner_offset=0,actor_slot=0,update_slot=0;
};
inline bool Resolve(inspector::lgui::ReadMemory read,const std::vector<inspector::lgui::Range>& executable,
    const inspector::lgui::Snapshot::TickCandidate& tick,uintptr_t object_array,const OwnedHook& owned,Binding* output) {
  *output={};Binding result;
  for(size_t slot=0;slot<tick.entries.size();++slot) {
    uintptr_t target=0;if(!read(tick.vtable+slot*8,&target,8))return false;
    if(tick.vtable+slot*8==owned.slot && target==owned.observer && owned.original)target=owned.original;
    instructions::Body body;
    if(!body.Load(read,executable,target) || !instructions::ObjectArray(body,object_array))continue;
    const auto* owner=body.One(0x8b,0x49,0x4c); // r9 = tick.owner
    const auto* forward=body.One(0x0f,0xb1,0,0x59,0xf3); // tick delta * actor time dilation
    if(!owner || !forward || owner->Field()<8 || owner->Field()+8>tick.raw.size())continue;
    uint32_t actor_slot=0;
    for(size_t i=2;i<body.code.size();++i)if(body.code[i].Is(0xff,0x90)
        && body.code[i-1].Is(0x0f,0xce,0,0x28) && body.code[i-2].Is(0x8b,0x01,0x48))actor_slot=body.code[i].Field();
    if(!actor_slot || actor_slot%8 || actor_slot>0x2000)continue;
    if(result.slot)return false;
    result.slot=tick.vtable+slot*8;result.execute=target;result.owner_offset=owner->Field();result.actor_slot=actor_slot;
  }
  if(!result.slot)return false;
  uintptr_t owner=0,table=0,actor_table=0;
  if(!read(tick.tick_address+result.owner_offset,&owner,8) || owner!=tick.actor_address
      || !read(tick.tick_address,&table,8) || table!=tick.vtable
      || !read(tick.actor_address,&actor_table,8) || actor_table!=tick.actor_vtable
      || !read(actor_table+result.actor_slot,&result.actor_dispatch,8))return false;
  instructions::Body dispatch;
  if(!dispatch.Load(read,executable,result.actor_dispatch) || !instructions::ObjectArray(dispatch,object_array))return false;
  for(size_t i=2;i<dispatch.code.size();++i)if(dispatch.code[i].Is(0xff,0x90)
      && dispatch.code[i-1].Is(0x8b,0xcb,0x48) && dispatch.code[i-2].Is(0x0f,0xce,0,0x28)) {
    if(result.update_slot)return false;
    result.update_slot=dispatch.code[i].Field();
  }
  instructions::Body manager;
  if(!result.update_slot || result.update_slot%8 || result.update_slot>0x2000
      || !read(actor_table+result.update_slot,&result.manager_update,8)
      || !manager.Load(read,executable,result.manager_update))return false;
  *output=result;return true;
}
}
