// Built in separate DLL/executable modules against independently selected headers.
#include <windows.h>
#include <cstdio>
#include <cstdint>

#ifndef ALLOCATOR_PRODUCER
static bool invalid_free = false;
static BOOL CheckedHeapFree(HANDLE heap, DWORD flags, LPVOID allocation) {
  // Report the old ABI's interior-pointer free without corrupting the test heap.
  if (!HeapValidate(heap, 0, allocation)) {
    invalid_free = true;
    return FALSE;
  }
  return HeapFree(heap, flags, allocation);
}
#define HeapFree CheckedHeapFree
#endif
#include PLATFORM_HEADER
#undef HeapFree

struct alignas(64) SharedBlock {
  int value = 42;
};
using renodx::utils::platform::ProcessAllocator;
using renodx::utils::platform::CreateSharedObject;
using renodx::utils::platform::DeleteSharedObject;

#ifdef ALLOCATOR_PRODUCER
extern "C" __declspec(dllexport) SharedBlock* AllocateBlock(bool object) {
  return object ? CreateSharedObject<SharedBlock>() : ProcessAllocator<SharedBlock>().allocate(3);
}
extern "C" __declspec(dllexport) void ReleaseBlock(SharedBlock* block, bool object) {
  if (object) DeleteSharedObject(block);
  else ProcessAllocator<SharedBlock>().deallocate(block, 3);
}
#else
extern "C" __declspec(dllimport) SharedBlock* AllocateBlock(bool object);
extern "C" __declspec(dllimport) void ReleaseBlock(SharedBlock* block, bool object);
int main() {
  for (bool object : {false, true}) {
    auto* block = AllocateBlock(object);
    if (!block || reinterpret_cast<uintptr_t>(block) % alignof(SharedBlock) != 0) return 2;
    if (object && block->value != 42) return 3;
    if (object) DeleteSharedObject(block);
    else ProcessAllocator<SharedBlock>().deallocate(block, 3);
    if (invalid_free) {
      std::puts("FAIL: consumer attempted to free an interior pointer allocated by the renderer ABI");
      // The checked free did not release the allocation. Let its own module do so.
      if (!object) ReleaseBlock(block, false);
      return 1;
    }
    block = object ? CreateSharedObject<SharedBlock>() : ProcessAllocator<SharedBlock>().allocate(3);
    if (!block || reinterpret_cast<uintptr_t>(block) % alignof(SharedBlock) != 0) return 4;
    ReleaseBlock(block, object);
  }
  std::puts("PASS: aligned allocator and shared objects cross DLL boundaries in both directions");
}
#endif
