// SPDX-License-Identifier: MIT
#pragma once
#include <Windows.h>
#include <atomic>
#include <cstdint>
#include <array>
#include <mutex>

namespace wuwa::inspector::probe {
// x64 FActorTickFunction::ExecuteTick ABI. Preserve all five arguments.
using Tick = void (*)(void*, float, int32_t, uint32_t, const void*);
inline std::mutex callback_mutex;
inline thread_local bool executing_action=false;
inline Tick original = nullptr;
inline std::atomic<void*> selected_tick{nullptr};
inline std::atomic<uint64_t> next_fallback_ms{0};
inline void** installed_slot = nullptr;
inline std::atomic<bool> recording{false};
inline std::atomic<uint64_t> matched{0}, other{0};
inline std::atomic<DWORD> first_thread{0};
inline std::atomic<uint32_t> first_named_thread{0xFFFFFFFF};
inline std::atomic<bool> mixed_os_threads{false}, mixed_named_threads{false};
inline bool attempted = false;
inline void (*tick_action)(bool, DWORD, uint32_t) = nullptr;
inline void (*tick_tail)(bool, DWORD, uint32_t) = nullptr;
// Runs outside callback_mutex, before native work, for ordered publication locks.
inline std::atomic<void (*)()> tick_admission{nullptr};
inline bool (*restore_outstanding)() = nullptr;
inline bool (*validate_live_objects)() = nullptr;
inline std::atomic<uint32_t> noop_state{0}; // 0 none, 1 queued, 2 validating, 3 acknowledged, 4 refused
inline DWORD ack_thread = 0;
inline uint32_t ack_named_thread = 0;
inline const char* install_result = "Not attempted";
inline const char* stop_result = "Not attempted";
inline uintptr_t final_slot_value = 0;
inline bool slot_readback_ok = false, protection_restored = false;

inline void Observe(void* tick, float delta, int32_t type, uint32_t named_thread, const void* completion) {
  const bool selected=tick==selected_tick.load(std::memory_order_acquire);
  if(!selected && !recording.load(std::memory_order_relaxed)) {
    // This vtable is shared by other actors. Only the manager needs per-frame
    // maintenance; unrelated ticks provide a bounded restoration fallback.
    if(named_thread!=3){original(tick,delta,type,named_thread,completion);return;}
    auto due=next_fallback_ms.load(std::memory_order_relaxed);
    const auto now=GetTickCount64();
    if(now<due || !next_fallback_ms.compare_exchange_strong(due,now+12,std::memory_order_relaxed)) {
      original(tick,delta,type,named_thread,completion);return;
    }
  }
  {
  const std::unique_lock lock(callback_mutex, std::try_to_lock);
  if (lock.owns_lock()) {
  if (recording.load(std::memory_order_acquire)) {
    if (tick == selected_tick) {
      uint32_t queued = 1;
      if (noop_state.compare_exchange_strong(queued, 2)) {
        if (validate_live_objects && validate_live_objects()) {
          ack_thread = GetCurrentThreadId();
          ack_named_thread = named_thread;
          noop_state.store(3, std::memory_order_release);
        } else noop_state.store(4, std::memory_order_release);
      }
      DWORD expected = 0;
      const DWORD tid = GetCurrentThreadId();
      first_thread.compare_exchange_strong(expected, tid);
      if (expected && expected != tid) mixed_os_threads.store(true);
      uint32_t unset = 0xFFFFFFFF;
      first_named_thread.compare_exchange_strong(unset, named_thread);
      if (unset != 0xFFFFFFFF && unset != named_thread) mixed_named_threads.store(true);
      if (matched.fetch_add(1, std::memory_order_relaxed) + 1 >= 300) recording.store(false);
    } else other.fetch_add(1, std::memory_order_relaxed);
  }
  if (tick_action) {executing_action=true;tick_action(tick == selected_tick, GetCurrentThreadId(), named_thread);executing_action=false;}
  }
  } // Never hold the command lock across engine execution.
  if(selected)if(const auto admit=tick_admission.load(std::memory_order_acquire))admit();
  // The pre-pass dirties opacity before native layout/draw-data processing.
  original(tick, delta, type, named_thread, completion);
  if(!selected)return;
  const std::unique_lock tail_lock(callback_mutex,std::try_to_lock);
  if(tail_lock.owns_lock() && tick==selected_tick && tick_tail) {
    executing_action=true;tick_tail(true,GetCurrentThreadId(),named_thread);executing_action=false;
  }
}

// Only the overlay calls Start/Stop. Callback state is immutable once published.
// Pinning protects already-fetched callback pointers after slot restoration.
inline const char* Start(void** slot, Tick expected, void* target) {
  if (attempted && installed_slot) {
    if (installed_slot != slot || original != expected) return "REFUSED: observer identity changed; restart required";
    selected_tick = target;
    matched.store(0); other.store(0); first_thread.store(0); first_named_thread.store(0xFFFFFFFF);
    mixed_os_threads.store(false); mixed_named_threads.store(false);
    recording.store(true, std::memory_order_release);
    return "Observer reused; fresh acknowledgment queued";
  }
  if (!slot || reinterpret_cast<uintptr_t>(slot) % sizeof(void*) || !expected || !target) return "REFUSED: invalid probe arguments";
  HMODULE pinned{};
  if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                        reinterpret_cast<LPCWSTR>(&Observe), &pinned)) return "REFUSED: could not pin callback module";
  attempted = true;
  original = expected;
  selected_tick = target;
  matched.store(0);other.store(0);first_thread.store(0);first_named_thread.store(0xFFFFFFFF);
  mixed_os_threads.store(false);mixed_named_threads.store(false);
  DWORD protection = 0;
  if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &protection)) return "REFUSED: slot protection change failed";
  recording.store(true, std::memory_order_release);
  void* previous = InterlockedCompareExchangePointer(slot, reinterpret_cast<void*>(&Observe), reinterpret_cast<void*>(expected));
  DWORD ignored = 0;
  const bool restored = VirtualProtect(slot, sizeof(void*), protection, &ignored) != FALSE;
  if (previous != reinterpret_cast<void*>(expected)) {
    recording.store(false);
    return restored ? "REFUSED: slot changed; no hook installed (module pinned)" : "ERROR: slot conflict and protection restoration failed";
  }
  installed_slot = slot;
  if (!restored) {
    recording.store(false);
    InterlockedCompareExchangePointer(slot, reinterpret_cast<void*>(expected), reinterpret_cast<void*>(&Observe));
    installed_slot = nullptr;
    VirtualProtect(slot, sizeof(void*), protection, &ignored);
    return "ERROR: protection restoration failed; attempted slot rollback; restart required";
  }
  return "UI controls attached; validating native tick context";
}

inline const char* Stop() {
  if (restore_outstanding && restore_outstanding()) return "Stop deferred: cancel the alpha test and wait for restoration";
  recording.store(false, std::memory_order_release);
  if (!installed_slot) return stop_result;
  DWORD protection = 0;
  if (!VirtualProtect(installed_slot, sizeof(void*), PAGE_READWRITE, &protection)) return stop_result = "ERROR: unable to restore slot protection; forwarding hook remains";
  const auto previous = InterlockedCompareExchangePointer(installed_slot, reinterpret_cast<void*>(original), reinterpret_cast<void*>(&Observe));
  DWORD ignored = 0;
  const bool restored = VirtualProtect(installed_slot, sizeof(void*), protection, &ignored) != FALSE;
  protection_restored = restored;
  SIZE_T read = 0;
  slot_readback_ok = ReadProcessMemory(GetCurrentProcess(), installed_slot, &final_slot_value, sizeof(final_slot_value), &read) && read == sizeof(final_slot_value);
  if (previous != reinterpret_cast<void*>(&Observe)) return stop_result = "CONFLICT: another writer owns slot; recording stopped, no third-party pointer overwritten";
  installed_slot = nullptr;
  return stop_result = restored && slot_readback_ok && final_slot_value == reinterpret_cast<uintptr_t>(original)
                           ? "Stopped; original slot readback verified. Module remains pinned until game exit."
                           : "ERROR: restoration or slot readback failed";
}
}  // namespace wuwa::inspector::probe
