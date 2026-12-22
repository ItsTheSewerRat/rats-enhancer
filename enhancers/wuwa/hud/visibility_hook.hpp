// SPDX-License-Identifier: MIT
#pragma once
#include "../core/cpu_timing.hpp"
#include "../core/inline_hook.hpp"
#include "../core/checked_memory.hpp"
#include "named_hud_rules.hpp"
#include <array>
#include <atomic>
#include <memory>
#include <vector>
#include <algorithm>
#include <string_view>

namespace wuwa::visibility_hook {
using Active=void (*)(void*,bool);
using Alpha=void (*)(void*,float);
inline Active active_original=nullptr;
inline Alpha alpha_original=nullptr;
struct Patch {uintptr_t entry=0;std::array<uint8_t,16> before{},after{};};
inline Patch active_patch,alpha_patch;
inline std::mutex mutex;
inline std::atomic<std::shared_ptr<const std::vector<uintptr_t>>> targets;
inline std::atomic<std::shared_ptr<const std::vector<uintptr_t>>> layout_targets;
inline std::atomic<bool> discover_prompts=false;
inline std::atomic<uint32_t> prompt_name_offset=0;
inline std::atomic<uint32_t> prompt_parent_offset=0;
inline std::atomic<std::shared_ptr<const std::vector<uintptr_t>>> prompt_parents;
inline bool PromptCreation(uintptr_t address) {
  const auto offset=prompt_name_offset.load(std::memory_order_relaxed);
  if(!offset)return false;
  struct Name {uintptr_t data;int32_t count,capacity;} name{};
  if(!memory::Read(address+offset,&name,sizeof(name)) || !name.data
      || name.count<2 || name.count>64 || name.capacity<name.count || name.capacity>2048)return false;
  std::array<wchar_t,64> text{};
  if(!memory::Read(name.data,text.data(),name.count*sizeof(wchar_t)) || text[name.count-1]!=0)return false;
  const std::wstring_view label(text.data(),name.count-1);
  if(label==L"UiItem_HotKeyGroupVer" || label==L"PnlHotkey")return true;
  static constexpr auto leaves=[] {
    std::array<std::string_view,kStoryHudRules.size()> names{};
    for(size_t i=0;i<names.size();++i) {
      const std::string_view path=kStoryHudRules[i].path;
      names[i]=path.substr(path.find_last_of('/')+1);
    }
    return names;
  }();
  for(auto leaf:leaves)
    if(leaf.size()==label.size() && std::equal(leaf.begin(),leaf.end(),label.begin()))return true;
  return false;
}
inline bool PromptChild(uintptr_t address) {
  const auto parents=prompt_parents.load();const auto offset=prompt_parent_offset.load(std::memory_order_relaxed);
  uintptr_t parent=0;
  return parents && offset && memory::Read(address+offset,&parent,sizeof(parent))
      && std::binary_search(parents->begin(),parents->end(),parent);
}
inline void (*enforce)(uintptr_t)=nullptr;
inline void (*prepare)(uintptr_t,bool,float*)=nullptr;
inline thread_local bool inside=false;
inline bool Owned(const Patch& patch) {
  std::array<uint8_t,16> bytes{};
  return patch.entry && memory::Read(patch.entry,bytes.data(),bytes.size()) && bytes==patch.after;
}
inline void Enforce(void* object) {
  cpu_timing::Scope timing(cpu_timing::Feature::Setters);
  if(inside)return;
  const auto current=targets.load();
  const auto address=reinterpret_cast<uintptr_t>(object);
  if(!current || !std::binary_search(current->begin(),current->end(),address) || !enforce)return;
  inside=true;
  try {enforce(address);} catch(...) {}
  inside=false;
}
inline void SetActive(void* object,bool value) {
  cpu_timing::Scope timing(cpu_timing::Feature::Setters);
  float requested=value?1.f:0.f;
  if(!inside && value && prepare) {
    const auto current=targets.load();
    const auto address=reinterpret_cast<uintptr_t>(object);
    if((current && std::binary_search(current->begin(),current->end(),address))
        || (discover_prompts.load() && (PromptChild(address) || PromptCreation(address)))) {
      inside=true;try {prepare(address,true,&requested);} catch(...) {}inside=false;
    }
  }
  timing.Finish();
  active_original(object,requested!=0);
  if(requested!=0)Enforce(object);
}
inline void SetAlpha(void* object,float value) {
  cpu_timing::Scope timing(cpu_timing::Feature::Setters);
  if(!inside && prepare) {
    const auto current=targets.load();
    const auto address=reinterpret_cast<uintptr_t>(object);
    if((current && std::binary_search(current->begin(),current->end(),address))
        || (value>0 && discover_prompts.load() && (PromptChild(address) || PromptCreation(address)))) {
      inside=true;try {prepare(address,false,&value);} catch(...) {}inside=false;
    }
  }
  timing.Finish();
  alpha_original(object,value);
  if(value>0)Enforce(object);
}
template<class Function>
bool InstallOne(Patch* patch,uintptr_t entry,const std::array<uint8_t,16>& expected,Function* original,Function replacement) {
  if(patch->entry)return patch->entry==entry && Owned(*patch);
  if(!entry || !memory::Read(entry,patch->before.data(),patch->before.size()) || patch->before!=expected)return false;
  *original=reinterpret_cast<Function>(entry);
  if(!inline_hook::Change(entry,original,replacement,true))return false;
  patch->entry=entry;
  if(memory::Read(entry,patch->after.data(),patch->after.size()))return true;
  if(inline_hook::Change(entry,original,replacement,false))*patch={};
  return false;
}
inline bool Install(uintptr_t active,uintptr_t alpha,const std::array<uint8_t,16>& active_bytes,const std::array<uint8_t,16>& alpha_bytes) {
  const std::lock_guard lock(mutex);
  // The caller supplies only metadata-resolved, instruction-validated setters.
  HMODULE pinned{};
  if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
      reinterpret_cast<LPCWSTR>(&SetActive),&pinned))return false;
  const bool activation=InstallOne(&active_patch,active,active_bytes,&active_original,SetActive);
  const bool opacity=activation && InstallOne(&alpha_patch,alpha,alpha_bytes,&alpha_original,SetAlpha);
  if(!opacity && Owned(active_patch) && inline_hook::Change(active_patch.entry,&active_original,SetActive,false))active_patch={};
  return activation && opacity;
}
inline void Stop() {
  targets.store(nullptr);
  layout_targets.store(nullptr);
  discover_prompts.store(false);
  prompt_parents.store(nullptr);prompt_parent_offset.store(0);
  const std::lock_guard lock(mutex);
  if(Owned(alpha_patch) && inline_hook::Change(alpha_patch.entry,&alpha_original,SetAlpha,false))alpha_patch={};
  if(Owned(active_patch) && inline_hook::Change(active_patch.entry,&active_original,SetActive,false))active_patch={};
}
// Metadata refresh must see our saved entry bytes, but only while we still own
// the patch. Never conceal another addon's changes from contract validation.
inline bool BindingRead(uintptr_t address,void* output,size_t size) {
  const std::lock_guard lock(mutex);
  if(!memory::Read(address,output,size))return false;
  for(const auto& patch:{active_patch,alpha_patch})if(patch.entry && address<patch.entry+patch.before.size() && address+size>patch.entry) {
    if(!Owned(patch))return false;
    const auto begin=std::max(address,patch.entry),end=std::min(address+size,patch.entry+patch.before.size());
    std::memcpy(static_cast<uint8_t*>(output)+begin-address,patch.before.data()+begin-patch.entry,end-begin);
  }
  return true;
}
}
