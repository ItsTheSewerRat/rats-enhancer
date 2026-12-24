// SPDX-License-Identifier: MIT
#pragma once
#include <reshade.hpp>
#include <rats/ini.hpp>

namespace rats::config {
namespace detail {
inline Ini ini;
inline bool enabled = false;

inline void Flush(bool force) {
    if (!ini.Flush(force, [](const char* section, const char* key) {
        reshade::set_config_value(nullptr, section, key, static_cast<const char*>(nullptr));
    })) reshade::log::message(reshade::log::level::error, "Cannot save enhancer.ini. Existing settings retained. Will retry.");
}
inline void Present(reshade::api::effect_runtime*) { Flush(false); }
inline void Destroy(reshade::api::effect_runtime*) { Flush(true); }
}

// Opt in before the first settings read. Pass only sections owned by this
// addon. ReShade and other addons' own keys stay on their original APIs.
inline void UseEnhancerIni(std::span<const char* const> sections, std::string_view legacy_prefix = {}) {
    size_t size = 0;
    reshade::get_reshade_base_path(nullptr, &size);
    std::string path(size, '\0');
    if (size) reshade::get_reshade_base_path(path.data(), &size);
    const auto directory = std::filesystem::path(reinterpret_cast<const char8_t*>(path.c_str()));
    detail::enabled = true;
    if (!detail::ini.Open(directory, sections, legacy_prefix))
        reshade::log::message(reshade::log::level::error, "Cannot load enhancer.ini or import ReShade.ini. Changes will only last for this session.");
    reshade::register_event<reshade::addon_event::reshade_present>(detail::Present);
    reshade::register_event<reshade::addon_event::destroy_effect_runtime>(detail::Destroy);
}

inline void Shutdown() {
    if (!detail::enabled) return;
    reshade::unregister_event<reshade::addon_event::reshade_present>(detail::Present);
    reshade::unregister_event<reshade::addon_event::destroy_effect_runtime>(detail::Destroy);
    detail::Flush(true);
}

inline std::vector<std::string> EnhancerKeys(const char* section, std::string_view prefix) {
    return detail::ini.Keys(section, prefix);
}

template<class... Args>
bool Get(const char* section, const char* key, Args&&... args) {
    if (detail::enabled) return detail::ini.Get(section, key, std::forward<Args>(args)...);
    return reshade::get_config_value(nullptr, section, key, std::forward<Args>(args)...);
}

template<class T>
void Set(const char* section, const char* key, const T& value) {
    if (detail::enabled) detail::ini.Set(section, key, value);
    else reshade::set_config_value(nullptr, section, key, value);
}
}
