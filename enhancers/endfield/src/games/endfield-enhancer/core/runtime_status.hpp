#pragma once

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
         + std::to_string(HIWORD(version.dwFileVersionLS)) + "."
         + std::to_string(LOWORD(version.dwFileVersionLS));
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

inline void Draw(reshade::api::device* device) {

  if (ImGui::BeginTable("RuntimeModules", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
    ImGui::TableSetupColumn(endfield::localization::Label("Module").c_str(), ImGuiTableColumnFlags_WidthStretch, 1.5f);
    ImGui::TableSetupColumn(endfield::localization::Label("Status").c_str(), ImGuiTableColumnFlags_WidthStretch, 0.7f);
    ImGui::TableSetupColumn(endfield::localization::Label("Version").c_str(), ImGuiTableColumnFlags_WidthStretch, 1.f);
    ImGui::TableHeadersRow();
    const auto draw_module = [](const char* label, HMODULE handle, bool show_version = true) {
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::TextWrapped("%s", label);
      ImGui::TableNextColumn();
      ImGui::TextUnformatted(localization::Translate(handle != nullptr ? "Loaded" : "Not loaded"));
      ImGui::TableNextColumn();
      if (!show_version) return;
      if (handle == nullptr) {
        ImGui::TextUnformatted("--");

      } else {
        const auto version = LoadedVersion(handle);
        ImGui::TextWrapped("%s", version.starts_with("Loaded") ? localization::Translate("Unavailable") : version.c_str());
      }
    };
    constexpr struct {
      const wchar_t* file;
      const char* label;
    } modules[] = {
        {L"renodx-endfield.addon64", "renodx-endfield.addon64"},
        {L"sl.interposer.dll", "Streamline (sl.interposer.dll)"}};
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(localization::Translate("Renderer"));
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(localization::Translate(device != nullptr ? "Initialized" : "Unavailable"));
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(device == nullptr ? "--"
        : device->get_api() == reshade::api::device_api::vulkan ? "Vulkan"
        : device->get_api() == reshade::api::device_api::d3d11 ? "DX11" : "--");
    for (const auto& module : modules) draw_module(module.label, GetModuleHandleW(module.file));
    draw_module("NVIDIA DLSS", GetModuleHandleW(L"nvngx_dlss.dll"));
    ImGui::EndTable();
  }
  std::array<char, 256> gpu = {};
  if (device != nullptr && device->get_property(reshade::api::device_properties::description, gpu.data())) {
    gpu.back() = '\0';
    ImGui::Text(endfield::localization::Translate("GPU: %s"), gpu.data());
  } else {
    ImGui::TextUnformatted(endfield::localization::Translate("GPU: Unavailable"));
  }
  static reshade::api::device* driver_device = nullptr;
  static std::string driver_version = "Unavailable";
  if (driver_device != device) {
    driver_device = device;
    driver_version = DriverVersion(device);
  }
  ImGui::TextWrapped(endfield::localization::Translate("GPU Driver: %s"), localization::Message(driver_version).c_str());
}
}
