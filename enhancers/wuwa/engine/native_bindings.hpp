// SPDX-License-Identifier: MIT
#pragma once
#include "lgui_inspector.hpp"
#include "native_instructions.hpp"
namespace wuwa::native {
struct Bindings {
  uintptr_t alpha=0,activation=0,projection=0,combat_get=0,combat_set=0;
  uint32_t combat_offset=0,parent_active_offset=0,activation_slot=0;
  std::array<uint8_t,16> alpha_entry{},activation_entry{};
};
inline Bindings bindings;
// Only the native operations consumed by the addon are checked. Metadata fixes
// the public ABI; decoded operands corroborate fields and called implementations.
inline bool Alpha(inspector::lgui::ReadMemory read,const instructions::Body& body,uint32_t alpha) {
  bool maximum=false,scale=false,write=false,byte_write=false;
  for(const auto& i:body.code) {
    float value=0;
    if(i.Is(0x0f,0x35,0,0x5d,0xf3))maximum=read(i.Relative(),&value,4) && value==1;
    if(i.Is(0x0f,0x05,0,0x59,0xf3))scale=read(i.Relative(),&value,4) && value==255;
    if(i.Is(0x0f,0xb6,0,0x11,0xf3) && i.Field()==alpha)write=true;
    if(i.Is(0x88,0x9e))byte_write=true;
  }
  return maximum && scale && write && byte_write && body.One(0x0f,0xd8,0,0x2c,0xf3);
}
inline uint32_t Activation(const instructions::Body& body,uint32_t active) {
  const auto* write=body.One(0x88,0x93);uint32_t parent=0;unsigned comparisons=0;
  if(!write || write->Field()!=active)return 0;
  for(const auto& i:body.code)if((i.Is(0x80,0xb9) || i.Is(0x80,0xbb)) && i.Field()!=active && !i.code.imm.imm8) {
    if(parent && parent!=i.Field())return 0;
    parent=i.Field();++comparisons;
  }
  return comparisons==2 && parent>=sizeof(inspector::lgui::Object) && parent<0x10000?parent:0;
}
inline bool Projection(const instructions::Body& body,uint32_t class_size) {
  // Projection consumes the computed rectangle, not the serialized Width/Height
  // properties. Derive its adjacent scalar fields and bound them to UIItem.
  const auto* width=body.One(0x0f,0x89,0,0x59,0xf3);
  const auto* height=body.One(0x0f,0x81,0,0x59,0xf3);
  const auto* pivot_x=body.One(0x0f,0x89,0,0x5c,0xf3);
  if(!width || !height || !pivot_x || width->Field()<48 || height->Field()!=width->Field()+4
      || height->Field()+4>class_size || pivot_x->Field()<48 || pivot_x->Field()+8>class_size)return false;
  bool pivot_y=false;
  for(const auto& i:body.code)if(i.Is(0x0f,0x81,0,0x5c,0xf3)) {
    if(i.Field()!=pivot_x->Field()+4)return false;
    pivot_y=true;
  }
  return pivot_y && body.One(0x8b,0xda,0x48) && body.One(0x8b,0xc3,0x48)
      && body.One(0x0f,0xe8,0x41,0xb6) && body.One(0x0f,0x09,0x41,0x10,0xf3) && body.Calls().size()>=2;
}
inline bool Resolve(inspector::lgui::ReadMemory read,const std::vector<inspector::lgui::Range>& ranges,
                    const inspector::lgui::Snapshot& snapshot,Bindings* output,bool combat_only=false) {
  *output={};Bindings candidate;
  const std::array<const char*,5> names={"SetAlpha","SetUIActive","GetPositionInScreenWithPivot","GetCharacterInBattle","SetCharacterInBattle"};
  if(!combat_only && (!snapshot.properties.contains("Alpha") || !snapshot.properties.contains("bIsUIActive")
      || !snapshot.properties.contains("Width") || !snapshot.properties.contains("Height")))return false;
  std::array<instructions::Body,5> bodies;
  std::array<uintptr_t,5> targets{};
  for(size_t i=combat_only?3:0;i<names.size();++i) {
    const inspector::lgui::Setter* method=nullptr;
    for(const auto& entry:snapshot.setters) {
      if(entry.name!=names[i] || entry.owner_name!=(i<3?"UIItem":"KuroRenderingRuntimeBPPluginBPLibrary")
          || entry.package_name!=(i<3?"/Script/LGUI":"/Script/KuroRenderingRuntimeBPPlugin"))continue;
      if(method){method=nullptr;break;}
      method=&entry;
    }
    instructions::Body thunk_body;
    if(!method || !(method->flags&0x400) || !thunk_body.Load(read,ranges,method->native_thunk)) {if(i<2)return false;continue;}
    // Reject incompatible parameter layouts even when names match.
    std::vector<std::pair<int32_t,std::pair<std::string,int32_t>>> shape;
    bool valid_parameters=true;
    for(const auto& [name,field]:method->parameters) {
      const bool returns=(i==2 && field.offset==12) || (i==3 && field.offset==8);
      if(!(field.flags&0x80) || static_cast<bool>(field.flags&0x400)!=returns)valid_parameters=false;
      shape.push_back({field.offset,{field.type,field.size}});
    }
    std::sort(shape.begin(),shape.end());
    using Field=decltype(shape)::value_type;
    const std::array<std::vector<Field>,5> expected={
      std::vector<Field>{{0,{"FloatProperty",4}}},
      std::vector<Field>{{0,{"BoolProperty",1}}},
      std::vector<Field>{{0,{"BoolProperty",1}},{4,{"StructProperty",8}},{12,{"StructProperty",8}}},
      std::vector<Field>{{0,{"ObjectProperty",8}},{8,{"BoolProperty",1}}},
      std::vector<Field>{{0,{"ObjectProperty",8}},{8,{"BoolProperty",1}}}};
    if(!valid_parameters || shape!=expected[i]){if(i<2)return false;continue;}
    if(i==1) {
      candidate.activation_slot=static_cast<uint32_t>(instructions::ThunkTarget(thunk_body,true));
      if(candidate.activation_slot<8 || candidate.activation_slot>0x2000 || candidate.activation_slot%8)return false;
      for(const auto& item:snapshot.items) {
        if(item.class_name!="UIItem")continue;
        inspector::lgui::Object object{};inspector::lgui::Slot slot{};
        if(!read(item.slot_address,&slot,sizeof(slot)) || slot.object!=item.live_address || slot.serial!=item.serial
            || (slot.flags&((1u<<28)|(1u<<29))) || !read(item.live_address,&object,sizeof(object))
            || object.index!=item.index || object.vtable!=item.instance_vtable)continue;
        if(!read(object.vtable+candidate.activation_slot,&targets[i],sizeof(uintptr_t)))return false;
        break;
      }
    } else targets[i]=instructions::ThunkTarget(thunk_body);
    bool valid=targets[i] && bodies[i].Load(read,ranges,targets[i]);
    if(valid && i==0)valid=Alpha(read,bodies[i],snapshot.properties.at("Alpha").offset);
    if(valid && i==1)valid=(candidate.parent_active_offset=Activation(bodies[i],snapshot.properties.at("bIsUIActive").offset))!=0;
    if(valid && i==2) {
      inspector::lgui::Object function{};int32_t class_size=0;
      valid=read(method->address,&function,sizeof(function)) && read(function.outer+0x60,&class_size,4)
          && class_size>48 && class_size<=0x10000 && Projection(bodies[i],class_size);
    }
    if(!valid){targets[i]=0;if(i<2)return false;continue;}
    // Recheck the source binding after resolution; publication never uses a recycled UFunction.
    inspector::lgui::Slot slot{};uint32_t flags=0;uintptr_t thunk=0;
    if(!read(method->slot_address,&slot,sizeof(slot)) || slot.object!=method->address || slot.serial!=method->serial
        || (slot.flags&((1u<<28)|(1u<<29))) || !read(method->address+0xB8,&flags,sizeof(flags)) || flags!=method->flags
        || !read(method->address+0xE0,&thunk,sizeof(thunk)) || thunk!=method->native_thunk) {
      targets[i]=0;if(i<2)return false;
    }
  }
  if(targets[3] && targets[4]) {
    const auto* get=bodies[3].One(0x0f,0x80,0,0xb6);const auto* set=bodies[4].One(0x88,0x98);
    const auto get_calls=bodies[3].Calls(),set_calls=bodies[4].Calls();
    int32_t class_size=0;
    const bool class_valid=!snapshot.render_combat.signal.objects.empty()
        && read(snapshot.render_combat.signal.objects.back().object.type+0x60,&class_size,4)
        && class_size>static_cast<int32_t>(sizeof(inspector::lgui::Object)) && class_size<=0x10000;
    if(get && set && get->Field()==set->Field() && get->Field()>=sizeof(inspector::lgui::Object) && class_valid && get->Field()<static_cast<uint32_t>(class_size)
        && get_calls.size()==2 && get_calls==set_calls)candidate.combat_offset=get->Field();
  }
  candidate.alpha=targets[0];candidate.activation=targets[1];candidate.projection=targets[2];
  if(!combat_only && (!read(candidate.alpha,candidate.alpha_entry.data(),candidate.alpha_entry.size())
      || !read(candidate.activation,candidate.activation_entry.data(),candidate.activation_entry.size())))return false;
  if(candidate.combat_offset){candidate.combat_get=targets[3];candidate.combat_set=targets[4];}
  *output=candidate;return !combat_only || candidate.combat_offset!=0;
}
}
