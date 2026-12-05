#include <MinHook.h>
#include <cassert>
#include <cstdio>
#include <string>
static bool fail_create = false;
static int fail_apply = 0;
static MH_STATUS CheckedCreate(void* target, void* replacement, void** original) {
  if (fail_create) return MH_ERROR_MEMORY_ALLOC;
  return MH_CreateHook(target, replacement, original);
}
static MH_STATUS CheckedApply() {
  if (fail_apply > 0) {
    --fail_apply;
    return MH_ERROR_MEMORY_PROTECT;
  }
  return MH_ApplyQueued();
}
#define MH_CreateHook  CheckedCreate
#define MH_ApplyQueued CheckedApply
#include "../../core/native_hooks.hpp"
#undef MH_CreateHook
#undef MH_ApplyQueued
extern "C" __declspec(dllexport) const char* const NAME = "Enhancer hook test";
__declspec(noinline) int Target(int value) { return value + 11; }
using Function = int (*)(int);
Function original = Target;
__declspec(noinline) int Replacement(int value) { return original(value) + 100; }
__declspec(noinline) int SecondTarget(int value) { return value + 22; }
Function second_original = SecondTarget;
__declspec(noinline) int SecondReplacement(int value) { return second_original(value) + 200; }
int main() {
  static std::string captured;
  endfield::native_hooks::log = [](const char* message) { captured += message; };
  fail_create = true;
  assert(!endfield::native_hooks::Update("creation", [] { return endfield::native_hooks::Attach(&original, Replacement); }));
  assert(endfield::native_hooks::retry_safe && original == Target);
  assert(captured.find("MH_ERROR_MEMORY_ALLOC") != std::string::npos);
  fail_create = false;
  fail_apply = 1;
  assert(!endfield::native_hooks::Update("activation", [] { return endfield::native_hooks::Attach(&original, Replacement); }));
  assert(endfield::native_hooks::retry_safe);
  assert(captured.find("MH_ApplyQueued") != std::string::npos);
  volatile Function invoke = Target;
  if (invoke(3) != 14) return 1;
  if (endfield::native_hooks::Update("intentional rollback", [] {
        const auto status = endfield::native_hooks::Attach(&original, Replacement);
        return status == NO_ERROR ? ERROR_INVALID_DATA : status;
      })) return 2;
  if (invoke(3) != 14) return 3;
  for (int i = 0; i < 3; ++i) {
    if (!endfield::native_hooks::Update("enable", [] { return endfield::native_hooks::Attach(&original, Replacement); })) return 4;
    if (invoke(3) != 114) return 5;
    if (!endfield::native_hooks::Update("disable", [] { return endfield::native_hooks::Detach(&original, Replacement); })) return 6;
    if (invoke(3) != 14 || original(3) != 14) return 7;
  }
  assert(original == Target);
  volatile Function second_invoke = SecondTarget;
  fail_create = true;
  assert(!endfield::native_hooks::Update("partial preparation", [] {
    const auto status = endfield::native_hooks::Attach(&original, Replacement);
    return status == NO_ERROR ? endfield::native_hooks::Attach(&second_original, SecondReplacement) : status;
  }));
  assert(original == Target && second_original == SecondTarget);
  assert(invoke(3) == 14 && second_invoke(3) == 25);
  fail_create = false;
  assert(endfield::native_hooks::Update("batch enable", [] {
    const auto status = endfield::native_hooks::Attach(&original, Replacement);
    return status == NO_ERROR ? endfield::native_hooks::Attach(&second_original, SecondReplacement) : status;
  }));
  assert(invoke(3) == 114 && second_invoke(3) == 225);
  assert(!endfield::native_hooks::Update("batch rollback", [] {
    endfield::native_hooks::Detach(&original, Replacement);
    endfield::native_hooks::Detach(&second_original, SecondReplacement);
    return ERROR_INVALID_DATA;
  }));
  assert(invoke(3) == 114 && second_invoke(3) == 225);
  assert(endfield::native_hooks::Update("batch disable", [] {
    const auto status = endfield::native_hooks::Detach(&original, Replacement);
    return status == NO_ERROR ? endfield::native_hooks::Detach(&second_original, SecondReplacement) : status;
  }));
  assert(original == Target && second_original == SecondTarget);
  assert(invoke(3) == 14 && second_invoke(3) == 25);
  fail_apply = 2;
  assert(!endfield::native_hooks::Update("unsafe rollback", [] { return endfield::native_hooks::Attach(&original, Replacement); }));
  assert(!endfield::native_hooks::retry_safe);
  assert(!endfield::native_hooks::Update("blocked retry", [] { assert(false); return NO_ERROR; }));
  puts("MinHook rollback and three enable/disable cycles passed");
}
