// SPDX-License-Identifier: MIT
#pragma once
#include <array>
#include <charconv>
#include <cmath>
#include <filesystem>
#include <memory>
#include <set>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace silverpalace::alteria {
constexpr size_t limit = 256 * 1024;
constexpr int memory[]{0, 3072, 6144, 8192, 10240, 12288, 16384};
using Files = std::array<std::string, 6>;
struct Value {
    std::string name, literal;
    double number;
};
using Rows = std::vector<Value>;
inline bool StartupSwitch(const std::string& name) {
    return !_stricmp(name.c_str(), "r.XeFG.Load") || !_stricmp(name.c_str(), "r.FidelityFX.FI.Load")
        || !_stricmp(name.c_str(), "r.Streamline.DLSSG.Load");
}
struct NameLess {
    bool operator()(const std::string& a, const std::string& b) const {
        return _stricmp(a.c_str(), b.c_str()) < 0;
    }
};
struct Library {
    std::string revision;
    std::array<Rows, 5> configs;
    std::array<Rows, std::size(memory)> streaming;
    std::set<std::string, NameLess> profile_names;

    bool Streaming(const std::string& name) const {
        return !_strnicmp(name.c_str(), "r.Streaming.", 12) || !_stricmp(name.c_str(), "r.RenderTargetPoolMin")
            || profile_names.contains(name);
    }
};

inline bool Revision(std::string_view sha) {
    return sha.size() == 40 && sha.find_first_not_of("0123456789abcdef") == sha.npos;
}
inline std::string_view Trim(std::string_view text) {
    auto begin = text.find_first_not_of(" \t\r\n");
    return begin == text.npos ? std::string_view{} : text.substr(begin, text.find_last_not_of(" \t\r\n") - begin + 1);
}
inline bool Equal(std::string_view a, std::string_view b) {
    return a.size() == b.size() && (a.empty() || !_strnicmp(a.data(), b.data(), a.size()));
}

inline bool Prefix(std::string_view name, std::string_view prefix) {
    return Equal(name.substr(0, prefix.size()), prefix);
}

// Restrict imports to SP graphics families and the two non-renderer settings
// shipped in SystemSettings. Never interpret renderer or launch directives.
inline std::string_view Category(std::string_view key) {
    if (Prefix(key, "r.Streaming.") || Equal(key, "r.RenderTargetPoolMin")) return "Texture streaming";
    if (Prefix(key, "r.Shadow")) return "Shadows";
    if (Prefix(key, "r.SSR.") || Prefix(key, "r.Lumen.Reflections.") ||
        Prefix(key, "r.Lumen.TranslucencyReflections.") || Prefix(key, "r.Water.")) return "Reflections";
    if (Prefix(key, "r.AO") || Prefix(key, "r.AmbientOcclusion") || Equal(key, "r.DistanceFieldAO")) return "Ambient occlusion";
    if (Prefix(key, "r.Lumen.") || Prefix(key, "r.MegaLights.") || Equal(key, "r.SkylightIntensityMultiplier") ||
        Equal(key, "r.RayTracing.LightGridLocalLights")) return "Lighting";
    if (Prefix(key, "r.TemporalAA") || Prefix(key, "r.TSR.") || Prefix(key, "r.Upscale.") ||
        Prefix(key, "r.ScreenPercentage")) return "Anti-aliasing and upscaling";
    if (Equal(key, "r.MaxAnisotropy") || Equal(key, "r.VT.MaxAnisotropy")) return "Texture filtering";
    if (Equal(key, "r.StaticMeshLODDistanceScale") || Equal(key, "r.ViewDistanceScale") ||
        Equal(key, "r.LightMaxDrawDistanceScale")) return "View distance";
    if (Prefix(key, "r.Tonemapper.") || Equal(key, "r.SceneColorFringeQuality") || Equal(key, "r.BloomQuality") ||
        Equal(key, "r.FilmGrain") || Equal(key, "r.Outline.Enable")) return "Post-processing";
    if (Equal(key, "SP.MouseSmoothEnable")) return "Input";
    if (Equal(key, "a.URO.ForceAnimRate") || Equal(key, "r.PSOPrecaching")) return "Performance";
    return {};
}

inline bool Add(Rows& rows, std::string_view line, bool streaming) {
    const auto split = line.find('=');
    const auto key = Trim(line.substr(0, split));
    const auto category = Category(key);
    if (category.empty() || (streaming && category != "Texture streaming")) return true;
    if (split == line.npos || rows.size() >= 256 || key.size() > 96 || key.back() == '.' ||
        key.find("..") != key.npos || key.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._") != key.npos)
        return false;
    std::string name(key);
    if (StartupSwitch(name) || (key.size() >= 5 && Equal(key.substr(key.size()-5), ".Load"))) return true;
    auto value = Trim(line.substr(split + 1));
    if (Equal(value, "true") || Equal(value, "on") || Equal(value, "yes")) value = "1";
    if (Equal(value, "false") || Equal(value, "off") || Equal(value, "no")) value = "0";
    if (value.empty() || value.size() > 32) return false;
    double number = 0;
    const auto end = value.data() + value.size();
    auto result = std::from_chars(value.data(), end, number);
    if (result.ec != std::errc{} || result.ptr != end || !std::isfinite(number) || std::abs(number) > 1000000) return false;
    for (const auto& row : rows) if (Equal(row.name, name)) return false;
    rows.push_back({std::move(name), std::string(value), number});
    return true;
}

inline bool Parse(const Files& files, Library& dest) {
    Library next;
    for (size_t i = 0; i < files.size(); ++i) {
        std::string_view text = files[i];
        if (text.empty() || text.size() > limit || text.find('\0') != text.npos) return false;
        if (text.starts_with("\xef\xbb\xbf")) text.remove_prefix(3);
        Rows* rows = nullptr;
        std::set<Rows*> seen;
        while (!text.empty()) {
            auto line = text.substr(0, text.find('\n'));
            text.remove_prefix(line.size() + (line.size() < text.size()));
            line = Trim(line.substr(0, line.find_first_of(";#")));
            line = Trim(line.substr(0, line.find("//")));
            if (line.empty()) continue;
            if (line.front() == '[') {
                if (line.back() != ']') return false;
                const auto section = Trim(line.substr(1, line.size()-2));
                rows = nullptr;
                if (i && Equal(section, "SystemSettings")) rows = &next.configs[i-1];
                if (!i) for (size_t m = 1; m < std::size(memory); ++m)
                    if (Equal(section, "WindowsClient " + std::to_string(memory[m]) + " DeviceProfile")) rows = &next.streaming[m];
                if (rows && !seen.insert(rows).second) return false;
                continue;
            }
            if (!rows) continue;
            if (!i) {
                const auto split = line.find('=');
                const auto directive = Trim(line.substr(0, split));
                if (!Equal(directive, "CVars") && !Equal(directive, "+CVars")) continue;
                if (split == line.npos) return false;
                line = Trim(line.substr(split+1));
                if (line.empty()) return false;
            }
            if (!Add(*rows, line, !i)) return false;
        }
    }
    // A valid prefix of a truncated INI can still contain dozens of keys.
    // Require representatives of the graphics and final settings blocks.
    const auto has = [](const Rows& rows, std::string_view key) {
        for (const auto& row : rows) if (Equal(row.name, key)) return true;
        return false;
    };
    for (const auto& rows : next.configs)
        if (rows.size() < 10 || !has(rows, "r.MaxAnisotropy") || !has(rows, "SP.MouseSmoothEnable")) return false;
    for (size_t m = 1; m < next.streaming.size(); ++m) {
        const auto& pool = next.streaming[m];
        if (pool.size() < 4 || !has(pool, "r.Streaming.PoolSize") || !has(pool, "r.Streaming.DropMips")) return false;
        for (const auto& entry : pool) next.profile_names.insert(entry.name);
    }
    for (const auto& config : next.configs)
        for (const auto& setting : config)
            if (next.profile_names.contains(setting.name)) return false;
    dest = std::move(next);
    return true;
}

struct Snapshot {
    std::shared_ptr<const Library> library, previous;
    std::shared_ptr<const Files> pending_cache;
    std::string latest;
    const char* status = "Download the presets to get started.";
    bool busy = false, checked = false, changed = false;

    const Library* Baseline(std::string_view revision) const {
        if (library && library->revision == revision) return library.get();
        if (previous && previous->revision == revision) return previous.get();
        return nullptr;
    }

    bool Outdated(std::string_view applied) const {
        return !applied.empty() && !latest.empty() && applied != latest;
    }
    bool CanApply(std::string_view applied) const {
        if (busy || !library || (!applied.empty() && !Baseline(applied))) return false;
        // A cache alone cannot establish which of two different commits is newer.
        if (latest.empty()) return applied.empty() || library->revision == applied;
        return library->revision == latest;
    }
};
namespace detail {
const char* Publish(Snapshot& next, Files files, const std::filesystem::path& path);
const char* Update(Snapshot& next, bool online, const std::filesystem::path& path, std::string_view applied = {});
}
Snapshot Read();
bool Refresh(bool online, const std::string& applied);
}
