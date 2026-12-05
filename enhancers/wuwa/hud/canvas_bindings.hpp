// SPDX-License-Identifier: MIT
#pragma once
#include "../engine/native_instructions.hpp"
namespace wuwa::canvas_binding {
struct Binding {uintptr_t canvas_update=0,traverse=0,post_update=0;uint32_t dirty_offset=0;std::array<uint8_t,16> entry_bytes{};};
inline bool Wrapper(inspector::lgui::ReadMemory read,const std::vector<inspector::lgui::Range>& executable,
    uintptr_t target,uintptr_t object_array,uint32_t children,uint32_t active,uint32_t parent,Binding* output) {
  instructions::Body body;
  if(!body.Load(read,executable,target) || !instructions::ObjectArray(body,object_array))return false;
  const auto* load=body.One(0x0f,0x81,0,0xb6);const auto* store=body.One(0x88,0x81);
  bool test=false,clear=false,own=false,ancestor=false;
  for(const auto& i:body.code) {
    test|=i.code.opcode==0xa8 && i.code.imm.imm8==8;
    clear|=i.code.opcode==0x24 && i.code.imm.imm8==0xf7;
    if(i.Is(0x80,0xb8) && i.code.imm.imm8==0){own|=i.Field()==active;ancestor|=i.Field()==parent;}
  }
  const auto calls=body.Calls();
  if(!load || !store || load->Field()!=store->Field() || load->Field()<48 || load->Field()>0x10000
      || !test || !clear || !own || !ancestor || calls.empty())return false;
  instructions::Body traverse;
  if(!traverse.Load(read,executable,calls.back()))return false;
  const auto* data=traverse.One(0x8b,0xbb,0x48);const auto* count=traverse.One(0x63,0x83,0x48);
  size_t recursion=0;for(const auto& i:traverse.code)if(i.code.opcode==0xe8 && i.Target()==traverse.address)++recursion;
  if(!data || !count || data->Field()!=children || count->Field()!=children+8 || recursion!=2)return false;
  *output={target,traverse.address,0,load->Field()};return read(target,output->entry_bytes.data(),output->entry_bytes.size());
}
inline bool Resolve(inspector::lgui::ReadMemory read,const std::vector<inspector::lgui::Range>& executable,
    uintptr_t manager_update,uintptr_t post_execute,uint32_t owner_offset,uintptr_t object_array,uint32_t children,uint32_t active,uint32_t parent,Binding* output) {
  *output={};instructions::Body manager,stub,post;
  if(!manager.Load(read,executable,manager_update) || !stub.Load(read,executable,post_execute))return false;
  const auto* owner=stub.One(0x8b,0x49,0x48);
  uintptr_t post_target=0;
  for(const auto& i:stub.code)if(i.code.opcode==0xe9){if(post_target)return false;post_target=i.Target();}
  if(!owner || owner->Field()!=owner_offset || !post_target || !post.Load(read,executable,post_target))return false;
  const auto deferred=post.Calls();Binding result;
  for(auto target:manager.Calls()) {
    if(std::count(deferred.begin(),deferred.end(),target)!=1)continue;
    Binding candidate;
    if(!Wrapper(read,executable,target,object_array,children,active,parent,&candidate))continue;
    if(result.canvas_update && result.canvas_update!=target)return false;
    result=candidate;
  }
  if(!result.canvas_update)return false;
  result.post_update=post_target;*output=result;return true;
}
}
