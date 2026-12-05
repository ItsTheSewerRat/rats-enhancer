#pragma once

#include <cstdint>
#include <cstdio>
#include <string>

namespace endfield::runtime_status {

// ReShade normalizes NVIDIA's release number on both Vulkan and DirectX.
// AMD and Intel retain their complete adapter-specific driver package version;
// their Vulkan version encoding must not be interpreted as NVIDIA's scheme.
inline std::string FormatDriverVersion(uint32_t vendor, uint64_t windows_version, uint32_t nvidia_version = 0) {
  const char* name = vendor == 0x10de ? "NVIDIA " : vendor == 0x1002 ? "AMD "
                                                : vendor == 0x8086   ? "Intel "
                                                                     : "";
  char text[96];
  if (vendor == 0x10de) {
    if (!nvidia_version && windows_version)
      nvidia_version = ((windows_version >> 16) & 0xffff) % 10 * 10000 + (windows_version & 0xffff);
    if (nvidia_version) {
      std::snprintf(text, sizeof(text), "%s%u.%02u", name, nvidia_version / 100, nvidia_version % 100);
      return text;
    }
  }
  if (!windows_version) return std::string(name) + "Unavailable";
  std::snprintf(text, sizeof(text), "%s%u.%u.%u.%u", name,
                unsigned((windows_version >> 48) & 0xffff), unsigned((windows_version >> 32) & 0xffff),
                unsigned((windows_version >> 16) & 0xffff), unsigned(windows_version & 0xffff));
  return text;
}
}  // namespace endfield::runtime_status
