#pragma once

#include <Windows.h>
#include <TlHelp32.h>
#include <array>
#include <cstring>
#include <mutex>

namespace endfield {

// Match ReShade's exported display identity, independent of the DLL filename.
// Retry periodically so loading the renderer after the Enhancer also works.
inline HMODULE RendererAddon() {
  static std::mutex mutex;
  static HMODULE renderer = nullptr;
  static ULONGLONG refreshed = 0;
  const std::lock_guard lock(mutex);
  const auto now = GetTickCount64();
  if (refreshed && now - refreshed < 1000) return renderer;
  refreshed = now;
  renderer = nullptr;
  const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
  if (snapshot == INVALID_HANDLE_VALUE) return nullptr;
  MODULEENTRY32W entry{};
  entry.dwSize = sizeof(entry);
  if (Module32FirstW(snapshot, &entry)) {
    do {
      HMODULE module = nullptr;
      if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
              reinterpret_cast<LPCWSTR>(entry.modBaseAddr), &module)) continue;
      constexpr char expected[] = "RenoDX: Arknights Endfield";
      const char* name = nullptr;
      std::array<char, sizeof(expected)> value{};
      const auto exported = GetProcAddress(module, "NAME");
      const bool matches = exported
          && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(exported), &name, sizeof(name), nullptr)
          && name && ReadProcessMemory(GetCurrentProcess(), name, value.data(), value.size(), nullptr)
          && std::memcmp(value.data(), expected, sizeof(expected)) == 0;
      if (matches) renderer = module;
      FreeLibrary(module);
      if (matches) break;
    } while (Module32NextW(snapshot, &entry));
  }
  CloseHandle(snapshot);
  return renderer;
}

}  // namespace endfield
