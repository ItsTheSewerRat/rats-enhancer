// SPDX-License-Identifier: MIT
#pragma once
#include <MinHook.h>
#include <cstdint>
#include <mutex>

// Private MinHook buffer API from the statically linked addon-owned library.
extern "C" void* AllocateBuffer(void* origin);
extern "C" void FreeBuffer(void* buffer);

namespace rats::inline_hook {
inline std::mutex mutex;
inline unsigned hooks = 0;
inline void* startup_slot = nullptr;

// Keep one slot in MinHook's own nearby pool before gameplay allocations occupy
// every allocation-granularity boundary. No game code is patched here.
inline bool Reserve(uintptr_t origin) {
  const std::lock_guard lock(mutex);
  if(startup_slot)return true;
  if(!origin || hooks || MH_Initialize()!=MH_OK)return false;
  startup_slot=AllocateBuffer(reinterpret_cast<void*>(origin));
  if(!startup_slot)MH_Uninitialize();
  return startup_slot!=nullptr;
}
inline void ReleaseUnusedReservation() {
  const std::lock_guard lock(mutex);
  if(hooks || !startup_slot)return;
  FreeBuffer(startup_slot);startup_slot=nullptr;MH_Uninitialize();
}

// Callers verify code identity and patch ownership. MinHook suspends threads
// and relocates their instruction pointers while enabling/removing the hook.
template<class Function>
bool Change(uintptr_t target, Function* original, Function replacement, bool attach, MH_STATUS* result = nullptr) {
  const std::lock_guard lock(mutex);
  if (!target || !original || !replacement) return false;
  auto* address = reinterpret_cast<void*>(target);
  if (attach) {
    if (!hooks && !startup_slot) {const auto status=MH_Initialize();if(status!=MH_OK){if(result)*result=status;return false;}}
    void* trampoline = nullptr;
    const auto created=MH_CreateHook(address, reinterpret_cast<void*>(replacement), &trampoline);
    if (created != MH_OK) {
      if(result)*result=created;
      if (!hooks && !startup_slot) MH_Uninitialize();
      return false;
    }
    // Publish forwarding before enabling: another thread can enter immediately.
    *original = reinterpret_cast<Function>(trampoline);
    const auto enabled=MH_EnableHook(address);
    if(result)*result=enabled;
    if (enabled != MH_OK) {
      MH_RemoveHook(address); // Creation succeeded, but the hook is still disabled.
      *original = reinterpret_cast<Function>(target);
      if (!hooks && !startup_slot) MH_Uninitialize();
      return false;
    }
    ++hooks;
    return true;
  }
  if (!hooks) return false;
  const auto removed=MH_RemoveHook(address);
  if(result)*result=removed;
  if(removed!=MH_OK)return false;
  *original = reinterpret_cast<Function>(target);
  if (!--hooks && !startup_slot) MH_Uninitialize();
  return true;
}
}
