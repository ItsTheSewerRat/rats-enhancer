// SPDX-License-Identifier: MIT
#pragma once
#include <Windows.h>
#include <cstdint>
#include <cstring>
namespace wuwa::memory {
inline bool Read(uintptr_t address, void* output, size_t size) {
  if (!size) return true;
  if (address < 0x10000 || address >= 0x0000800000000000ull || size > 0x0000800000000000ull - address) return false;
  SIZE_T copied=0;
  return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(address),output,size,&copied) && copied==size;

}
}
