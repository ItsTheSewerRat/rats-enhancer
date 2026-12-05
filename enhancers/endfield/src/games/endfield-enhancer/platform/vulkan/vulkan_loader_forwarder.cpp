#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>

#include <cstdint>
#include <cstring>
#include <string>

#include <glad/vulkan.h>

#include "./vulkan_loader_api.hpp"
#include "./vulkan_loader_exports.hpp"

namespace {

bool IsVulkanLaunch(const wchar_t* command_line) {
  bool executable = true;
  while (*command_line != L'\0') {
    while (*command_line == L' ' || *command_line == L'\t') ++command_line;
    if (*command_line == L'\0') break;
    std::wstring argument;
    bool quoted = false;
    while (*command_line != L'\0' && (quoted || (*command_line != L' ' && *command_line != L'\t'))) {
      size_t slashes = 0;
      while (*command_line == L'\\') {
        ++slashes;
        ++command_line;
      }
      if (*command_line == L'"') {
        argument.append(slashes / 2, L'\\');
        if ((slashes & 1) != 0) argument += L'"';
        else quoted = !quoted;
        ++command_line;
      } else {
        argument.append(slashes, L'\\');
        if (*command_line == L'\0' || (!quoted && (*command_line == L' ' || *command_line == L'\t'))) break;
        argument += *command_line++;
      }
    }
    if (executable) {
      executable = false;
      continue;
    }
    // GRYPHLINK's Vulkan selection uses the game's default (no renderer flag).
    // Explicit Direct3D selections still need ReShade's graphics export hooks.
    if (argument == L"-force-d3d11" || argument == L"-force-d3d12"
        || argument == L"-force-glcore" || argument == L"-force-opengl"
        || argument == L"-force-gles" || argument == L"-force-gles30"
        || argument == L"-force-gles31" || argument == L"-force-gles32") return false;
  }
  return true;
}

HMODULE GetSystemVulkan() {
  static HMODULE module = [] {
    wchar_t path[MAX_PATH] = {};
    const UINT length = GetSystemDirectoryW(path, MAX_PATH);
    if (length == 0u || length + 14u >= MAX_PATH) return HMODULE{};
    std::memcpy(path + length, L"\\vulkan-1.dll", 14u * sizeof(wchar_t));
    return LoadLibraryW(path);
  }();
  return module;
}

PFN_vkGetInstanceProcAddr GetSystemInstanceProcAddr() {
  static const auto function = reinterpret_cast<PFN_vkGetInstanceProcAddr>(
      GetProcAddress(GetSystemVulkan(), "vkGetInstanceProcAddr"));
  return function;
}

PFN_vkGetDeviceProcAddr GetSystemDeviceProcAddr() {
  static const auto function = reinterpret_cast<PFN_vkGetDeviceProcAddr>(
      GetProcAddress(GetSystemVulkan(), "vkGetDeviceProcAddr"));
  return function;
}

}

extern "C" __declspec(dllexport) PFN_vkVoidFunction VKAPI_CALL
vkGetInstanceProcAddr(VkInstance instance, const char* name);
extern "C" __declspec(dllexport) PFN_vkVoidFunction VKAPI_CALL
vkGetDeviceProcAddr(VkDevice device, const char* name);

extern "C" __declspec(dllexport) PFN_vkVoidFunction VKAPI_CALL
vkGetInstanceProcAddr(VkInstance instance, const char* name) {
  if (name != nullptr && std::strcmp(name, "vkGetInstanceProcAddr") == 0) {
    return reinterpret_cast<PFN_vkVoidFunction>(vkGetInstanceProcAddr);
  }
  if (name != nullptr && std::strcmp(name, "vkGetDeviceProcAddr") == 0) {
    return reinterpret_cast<PFN_vkVoidFunction>(vkGetDeviceProcAddr);
  }
  const auto get_instance_proc_addr = GetSystemInstanceProcAddr();
  return get_instance_proc_addr == nullptr
             ? nullptr
             : get_instance_proc_addr(instance, name);
}

extern "C" __declspec(dllexport) PFN_vkVoidFunction VKAPI_CALL
vkGetDeviceProcAddr(VkDevice device, const char* name) {
  if (name != nullptr && std::strcmp(name, "vkGetDeviceProcAddr") == 0) {
    return reinterpret_cast<PFN_vkVoidFunction>(vkGetDeviceProcAddr);
  }
  const auto get_device_proc_addr = GetSystemDeviceProcAddr();
  return get_device_proc_addr == nullptr
             ? nullptr
             : get_device_proc_addr(device, name);
}

extern "C" __declspec(dllexport) uint32_t WINAPI
RenoDXEndfieldVulkanBridgeStatusV1() {
  uint32_t value = GetSystemVulkan() == nullptr
                       ? 0u
                       : endfield::vulkan_loader::SYSTEM_VULKAN_READY;
  if (GetModuleHandleW(L"ReShade64.dll") != nullptr
      || GetModuleHandleW(L"ReShade.dll") != nullptr) {
    value |= endfield::vulkan_loader::RESHADE_READY;
  }
  if (GetModuleHandleW(L"sl.interposer.dll") != nullptr) {
    value |= endfield::vulkan_loader::STREAMLINE_READY;
  }
  return value;
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
  if (reason != DLL_PROCESS_ATTACH) return TRUE;

  DisableThreadLibraryCalls(module);
  SetEnvironmentVariableW(L"RESHADE_DISABLE_LOADING_CHECK", L"1");
  // The Vulkan probe also runs on DX11 launches, which need ReShade's Direct3D
  // hooks. Suppress them for the default/explicit Vulkan launch to avoid hooking
  // RTSS's helper devices. Do not overwrite a user's inherited hook policy.
  if (IsVulkanLaunch(GetCommandLineW())
      && GetEnvironmentVariableW(L"RESHADE_DISABLE_GRAPHICS_HOOK", nullptr, 0) == 0) {
    SetEnvironmentVariableW(L"RESHADE_DISABLE_GRAPHICS_HOOK", L"1");
  }

  wchar_t module_path[MAX_PATH] = {};
  const DWORD length = GetModuleFileNameW(module, module_path, MAX_PATH);
  if (length == 0u || length >= MAX_PATH) return TRUE;
  for (DWORD index = length; index != 0u; --index) {
    if (module_path[index - 1u] != L'\\') continue;
    module_path[index - 1u] = L'\0';
    // Preserve other tools' layers and the loader's normal registry discovery.
    // An explicit override takes precedence over the additive search path.
    const wchar_t* path_variable =
        GetEnvironmentVariableW(L"VK_IMPLICIT_LAYER_PATH", nullptr, 0) != 0
            ? L"VK_IMPLICIT_LAYER_PATH"
            : L"VK_ADD_IMPLICIT_LAYER_PATH";
    std::wstring layer_paths(GetEnvironmentVariableW(path_variable, nullptr, 0), L'\0');
    if (!layer_paths.empty()) {
      const DWORD copied = GetEnvironmentVariableW(path_variable, layer_paths.data(),
                                                   static_cast<DWORD>(layer_paths.size()));
      if (copied >= layer_paths.size()) return TRUE;
      layer_paths.resize(copied);
      if (!layer_paths.empty()) layer_paths += L';';
    }
    layer_paths += module_path;
    SetEnvironmentVariableW(path_variable, layer_paths.c_str());
    break;
  }
  return TRUE;
}
