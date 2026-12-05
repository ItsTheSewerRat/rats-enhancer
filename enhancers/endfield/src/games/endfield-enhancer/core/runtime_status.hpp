#pragma once

#include "renderer_addon.hpp"

#include "../ui/localization/localization.hpp"

#include <array>
#include <cstdio>
#include <cstring>
#include <string>
#include <Windows.h>
#include <dxgi1_4.h>
#include <wrl/client.h>
#include <include/reshade.hpp>
#include <deps/imgui/imgui.h>
#include "../platform/driver_version.hpp"

namespace endfield::runtime_status {
inline HMODULE addon_module = nullptr;

inline std::string LoadedVersion(HMODULE module) {
  if (module == nullptr) return "Not loaded";
  const HRSRC resource = FindResourceW(module, MAKEINTRESOURCEW(VS_VERSION_INFO), MAKEINTRESOURCEW(16));
  if (resource == nullptr) return "Loaded (version unavailable)";
  const DWORD size = SizeofResource(module, resource);
  const auto* bytes = static_cast<const unsigned char*>(LockResource(LoadResource(module, resource)));
  constexpr wchar_t key[] = L"VS_VERSION_INFO";
  constexpr size_t value_offset = (6 + sizeof(key) + 3) & ~size_t(3);
  if (bytes == nullptr || size < value_offset + sizeof(VS_FIXEDFILEINFO)) return "Loaded (version unavailable)";
  std::array<WORD, 3> header;
  std::memcpy(header.data(), bytes, sizeof(header));
  if (header[0] > size || header[0] < value_offset + sizeof(VS_FIXEDFILEINFO)
      || header[1] < sizeof(VS_FIXEDFILEINFO) || header[2] != 0
      || std::memcmp(bytes + 6, key, sizeof(key)) != 0) return "Loaded (version unavailable)";
  VS_FIXEDFILEINFO version;
  std::memcpy(&version, bytes + value_offset, sizeof(version));
  if (version.dwSignature != VS_FFI_SIGNATURE) return "Loaded (version unavailable)";
  return std::to_string(HIWORD(version.dwFileVersionMS)) + "."
         + std::to_string(LOWORD(version.dwFileVersionMS)) + "."
         + std::to_string(HIWORD(version.dwFileVersionLS))
         + (module == addon_module && LOWORD(version.dwFileVersionLS) == 0
                ? std::string{} : "." + std::to_string(LOWORD(version.dwFileVersionLS)));
}

inline std::string DriverVersion(reshade::api::device* device) {
  if (device == nullptr) return "Unavailable";
  uint32_t vendor = 0, reported = 0;
  device->get_property(reshade::api::device_properties::vendor_id, &vendor);
  if (vendor == 0x10de && device->get_property(reshade::api::device_properties::driver_version, &reported) && reported)
    return FormatDriverVersion(vendor, 0, reported);

  static const HMODULE dxgi = LoadLibraryExW(L"dxgi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
  if (dxgi != nullptr) {
    const auto create_factory = reinterpret_cast<HRESULT(WINAPI*)(REFIID, void**)>(GetProcAddress(dxgi, "CreateDXGIFactory1"));
    LUID luid = {};
    Microsoft::WRL::ComPtr<IDXGIFactory4> factory;
    Microsoft::WRL::ComPtr<IDXGIAdapter> adapter;
    LARGE_INTEGER version = {};
    if (create_factory != nullptr
        && device->get_property(reshade::api::device_properties::adapter_luid, &luid)
        && SUCCEEDED(create_factory(IID_PPV_ARGS(&factory)))
        && SUCCEEDED(factory->EnumAdapterByLuid(luid, IID_PPV_ARGS(&adapter)))
        && SUCCEEDED(adapter->CheckInterfaceSupport(__uuidof(IDXGIDevice), &version))
        && version.QuadPart != 0) {
      return FormatDriverVersion(vendor, static_cast<uint64_t>(version.QuadPart));
    }
  }
  return FormatDriverVersion(vendor, 0);
}

inline void DrawRuntimeInfoRow(const char* label, const std::string& value) {
  static std::string copied_value;
  static double copied_until = 0.;
  ImGui::TableNextRow();
  for (const char* text : {label, value.c_str()}) {
    ImGui::TableNextColumn();
    ImGui::TextWrapped("%s", text);
    if (ImGui::IsItemHovered()) {
      ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
      if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
        ImGui::SetClipboardText(value.c_str());
        copied_value = value;
        copied_until = ImGui::GetTime() + 1.5;
      }
      ImGui::SetTooltip("%s", (copied_value == value && ImGui::GetTime() < copied_until ? "Copied" : "Click to copy"));
    }
  }
}

inline void Draw(reshade::api::device* device) {
  if (!ImGui::BeginTable("RuntimeProperties", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoSavedSettings)) return;
  ImGui::TableSetupColumn("Property", ImGuiTableColumnFlags_WidthStretch, .55f);
  ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, .45f);
  std::array<char, 256> gpu = {};
  if (device && device->get_property(reshade::api::device_properties::description, gpu.data())) {
    gpu.back() = '\0';
    DrawRuntimeInfoRow("GPU", gpu.data());
  } else DrawRuntimeInfoRow("GPU", "Unavailable");
  static reshade::api::device* driver_device = nullptr;
  static std::string driver_version = "Unavailable";
  if (driver_device != device) {
    driver_device = device;
    driver_version = DriverVersion(device);
  }
  DrawRuntimeInfoRow("GPU Driver", driver_version);
  DrawRuntimeInfoRow("Graphics API", device == nullptr ? "Unavailable"
      : device->get_api() == reshade::api::device_api::vulkan ? "Vulkan"
      : device->get_api() == reshade::api::device_api::d3d11 ? "DX11" : "Unavailable");
  ImGui::EndTable();
  if (!ImGui::BeginTable("RuntimeModules", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoSavedSettings)) return;
  ImGui::TableSetupColumn("Component", ImGuiTableColumnFlags_WidthStretch, .55f);
  ImGui::TableSetupColumn("Version", ImGuiTableColumnFlags_WidthStretch, .45f);
  ImGui::TableHeadersRow();
  DrawRuntimeInfoRow("Endfield Enhancer", LoadedVersion(addon_module));
  DrawRuntimeInfoRow("RenoDX Endfield", LoadedVersion(endfield::RendererAddon()));
  for (const auto& module : std::array<std::pair<const char*, const wchar_t*>, 2>{{
           {"Streamline", L"sl.interposer.dll"},
           {"NVIDIA DLSS", L"nvngx_dlss.dll"}}}) {
    DrawRuntimeInfoRow(module.first, LoadedVersion(GetModuleHandleW(module.second)));
  }
  ImGui::EndTable();
  ImGui::Spacing();
}
}
