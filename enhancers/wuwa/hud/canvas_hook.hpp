// SPDX-License-Identifier: MIT
#pragma once
#include <Windows.h>
#include <array>
#include <mutex>
#include "../core/checked_memory.hpp"
#include "canvas_bindings.hpp"
#include "../core/inline_hook.hpp"
namespace wuwa::canvas_hook {
using Update=void (*)(void*);
inline Update original=nullptr;
inline uintptr_t entry=0;
inline std::array<uint8_t,16> installed_bytes{},original_bytes{};
inline bool installed=false;
inline std::mutex binding_mutex;
inline bool Owned() {
  std::array<uint8_t,16> bytes{};
  return installed && memory::Read(entry,bytes.data(),bytes.size()) && bytes==installed_bytes;
}
inline bool Install(uintptr_t target,Update replacement,const std::array<uint8_t,16>& expected) {
  const std::lock_guard lock(binding_mutex);
  if(installed)return entry==target && Owned();
  std::array<uint8_t,16> bytes{};
  if(!memory::Read(target,bytes.data(),bytes.size()) || bytes!=expected)return false;
  HMODULE pinned{};
  if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
      reinterpret_cast<LPCWSTR>(replacement),&pinned))return false;
  original_bytes=bytes;original=reinterpret_cast<Update>(target);entry=target;
  if(!inline_hook::Change(entry,&original,replacement,true)){original=nullptr;entry=0;return false;}
  installed=true;
  if(!memory::Read(entry,installed_bytes.data(),installed_bytes.size())) {
    if(inline_hook::Change(entry,&original,replacement,false)){installed=false;entry=0;}
    return false;
  }
  return true;
}
inline bool Remove(Update replacement) {
  const std::lock_guard lock(binding_mutex);
  if(!installed)return true;
  if(!Owned() || !inline_hook::Change(entry,&original,replacement,false))return false;
  installed=false;return true;
}
// Revalidate the unchanged body while permitting only our own verified entry patch.
inline bool BindingRead(uintptr_t address,void* output,size_t size) {
  const std::lock_guard lock(binding_mutex);
  if(installed && address<entry+original_bytes.size() && address+size>entry) {
    if(!Owned() || !memory::Read(address,output,size))return false;
    const auto begin=std::max(address,entry),end=std::min(address+size,entry+original_bytes.size());
    std::memcpy(static_cast<uint8_t*>(output)+(begin-address),original_bytes.data()+(begin-entry),end-begin);return true;
  }
  return memory::Read(address,output,size);
}
}
