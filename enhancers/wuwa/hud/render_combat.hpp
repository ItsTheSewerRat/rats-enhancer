// SPDX-License-Identifier: MIT
#pragma once
#include "../engine/live_identity.hpp"
#include "../engine/native_bindings.hpp"
namespace wuwa::render_combat {
inline bool Sample(inspector::lgui::ReadMemory read,uintptr_t /*base*/,const inspector::lgui::RenderCombatBinding& binding,bool* value) {
  *value=false;
  if(binding.candidates!=1 || !binding.world || !binding.subsystem || binding.signal.objects.empty()
      || binding.signal.field!=binding.subsystem+native::bindings.combat_offset || binding.signal.objects.back().address!=binding.subsystem
      || binding.signal.objects.back().object.outer!=binding.world)return false;
  bool world_present=false;
  for(const auto& object:binding.signal.objects)if(object.address==binding.world)world_present=true;
  if(!world_present)return false;
  if(!native::bindings.combat_offset || !native::bindings.combat_get || !native::bindings.combat_set
      || !inspector::ValidateNativeChain(read,binding.signal))return false;
  uint8_t before=0,after=0;
  if(!read(binding.signal.field,&before,1) || before>1 || !read(binding.signal.field,&after,1) || before!=after
      || !inspector::ValidateNativeChain(read,binding.signal))return false;
  *value=before!=0;return true;
}
}
