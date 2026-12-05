#pragma once

#include <MinHook.h>
#include <Windows.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <include/reshade.hpp>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <vector>

namespace endfield::native_hooks {
struct Entry {
  void* target;
  void* replacement;
  void** original;
  void* trampoline;
  bool enabled = false;
  bool requested = false;
};
static std::shared_mutex mutex;
static std::vector<Entry> entries;
static bool initialized = false;
static LONG last_error = NO_ERROR;
static std::atomic_bool retry_safe = true;
static const char* failure_stage = "operation";
static MH_STATUS failure_status = MH_OK;
static void* failure_target = nullptr;
static void (*log)(const char*) = nullptr;

template <typename T>
LONG Attach(T* original, T replacement) {
  auto found = std::find_if(entries.begin(), entries.end(), [original](const Entry& entry) {
    return entry.original == reinterpret_cast<void**>(original);
  });
  if (found == entries.end()) {
    Entry entry{.target = reinterpret_cast<void*>(*original), .replacement = reinterpret_cast<void*>(replacement), .original = reinterpret_cast<void**>(original), .trampoline = nullptr};
    entries.reserve(entries.size() + 1);
    const auto status = MH_CreateHook(entry.target, entry.replacement, &entry.trampoline);
    if (status != MH_OK) {
      failure_stage = "MH_CreateHook";
      failure_status = status;
      failure_target = entry.target;
      return status == MH_ERROR_MEMORY_ALLOC ? ERROR_NOT_ENOUGH_MEMORY : ERROR_INVALID_DATA;
    }
    entries.push_back(entry);
    found = entries.end() - 1;
  }
  if (found->replacement != reinterpret_cast<void*>(replacement)) return ERROR_INVALID_DATA;
  *original = reinterpret_cast<T>(found->trampoline);
  found->requested = true;
  return NO_ERROR;
}

template <typename T>
LONG Detach(T* original, T replacement) {
  for (auto& entry : entries) {
    if (entry.original != reinterpret_cast<void**>(original)) continue;
    if (entry.replacement != reinterpret_cast<void*>(replacement)) return ERROR_INVALID_DATA;
    entry.requested = false;
    return NO_ERROR;
  }
  return NO_ERROR;
}

template <typename Operation>
bool Update(const char* label, Operation operation) {
  const std::unique_lock lock(mutex);
  if (!retry_safe) return false;
  last_error = NO_ERROR;
  failure_stage = "operation";
  failure_status = MH_OK;
  failure_target = nullptr;
  const auto report = [label]() {
    char message[512];
    std::snprintf(message, sizeof(message), "Endfield enhancer: %s failed at %s: %s (error %ld, target %p, rollback %s).",
                  label, failure_stage, MH_StatusToString(failure_status), last_error, failure_target,
                  retry_safe ? "safe" : "failed; restart required");
    static std::string previous;
    if (log && previous != message) {
      log(message);
    }
    previous = message;
  };
  if (!initialized) {
    HMODULE owner = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                            reinterpret_cast<LPCWSTR>(&entries), &owner)) {
      last_error = GetLastError();
      failure_stage = "GetModuleHandleExW";
      report();
      return false;
    }
    failure_status = MH_Initialize();
    if (failure_status != MH_OK) {
      last_error = ERROR_INVALID_OPERATION;
      failure_stage = "MH_Initialize";
      report();
      return false;
    }
    initialized = true;
  }
  for (auto& entry : entries) entry.requested = entry.enabled;
  try {
    last_error = operation();
  } catch (...) {
    last_error = ERROR_NOT_ENOUGH_MEMORY;
  }
  if (last_error == NO_ERROR) {
    for (const auto& entry : entries) {
      if (entry.requested == entry.enabled) continue;
      const auto status = entry.requested ? MH_QueueEnableHook(entry.target) : MH_QueueDisableHook(entry.target);
      if (status != MH_OK) {
        failure_stage = "MH_QueueEnable/DisableHook";
        failure_status = status;
        failure_target = entry.target;
        last_error = ERROR_INVALID_DATA;
        break;
      }
    }
    if (last_error == NO_ERROR) {
      failure_status = MH_ApplyQueued();
      if (failure_status != MH_OK) {
        failure_stage = "MH_ApplyQueued";
        last_error = ERROR_INVALID_DATA;
      }
    }
  }
  if (last_error != NO_ERROR) {
    bool restored = true;
    for (auto& entry : entries) {
      restored &= (entry.enabled ? MH_QueueEnableHook(entry.target) : MH_QueueDisableHook(entry.target)) == MH_OK;
      entry.requested = entry.enabled;
    }
    restored &= MH_ApplyQueued() == MH_OK;
    retry_safe = restored;
    if (restored) {
      for (const auto& entry : entries) {
        if (!entry.enabled) {
          *entry.original = entry.target;
        }
      }
    }
    report();
    return false;
  }
  for (auto& entry : entries) {
    entry.enabled = entry.requested;
    // Cached resolvers expect the native entry after a successful detach.
    if (!entry.enabled) {
      *entry.original = entry.target;
    }
  }
  // Retain trampolines in this pinned module for callbacks already in flight.
  return true;
}
}  // namespace endfield::native_hooks
