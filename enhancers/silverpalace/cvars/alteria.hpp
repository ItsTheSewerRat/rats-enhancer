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
constexpr size_t limit = 32768;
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
inline bool Add(Rows& rows, std::string_view line) {
    const auto split = line.find('=');
    if (split == line.npos || rows.size() >= 256) return false;
    auto key = Trim(line.substr(0, split)), value = Trim(line.substr(split + 1));
    if (key.size() < 3 || key.size() > 96 || key.back() == '.' || value.empty() || value.size() > 32
        || !(key.starts_with("r.") || key == "SP.MouseSmoothEnable" || key == "a.URO.ForceAnimRate")
        || key.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._") != key.npos) return false;
    double number = 0;
    const auto end = value.data() + value.size();
    auto result = std::from_chars(value.data(), end, number);
    if (result.ec != std::errc{} || result.ptr != end || !std::isfinite(number) || std::abs(number) > 1000000) return false;
    std::string name(key);
    if (StartupSwitch(name)) return false;
    for (const auto& row : rows) if (!_stricmp(row.name.c_str(), name.c_str())) return false;
    rows.push_back({std::move(name), std::string(value), number});
    return true;
}

// The common file has one block per memory size. Rendering plugin load
// switches are installation-specific startup settings, never live controls.
inline bool Parse(const Files& files, Library& dest) {
    Library next;
    for (size_t i = 0; i < files.size(); ++i) {
        std::string_view text = files[i];
        if (text.empty() || text.size() > limit || text.find('\0') != text.npos) return false;
        if (text.starts_with("\xef\xbb\xbf")) text.remove_prefix(3);
        Rows* rows = nullptr;
        bool renderer = false;
        while (!text.empty()) {
            auto line = text.substr(0, text.find('\n'));
            text.remove_prefix(line.size() + (line.size() < text.size()));
            line = Trim(line.substr(0, line.find_first_of(";#")));
            if (line.empty()) continue;
            if (line.front() == '[') {
                rows = nullptr;
                renderer = i && line == "[/Script/Engine.RendererSettings]";
                if (renderer) continue;
                if (i && line == "[SystemSettings]") rows = &next.configs[i-1];
                if (!i) for (size_t m = 1; m < std::size(memory); ++m)
                    if (line == "[WindowsClient " + std::to_string(memory[m]) + " DeviceProfile]") rows = &next.streaming[m];
                if (!rows || !rows->empty()) return false;
                continue;
            }
            if (renderer) continue;
            if (!i) {
                if (!line.starts_with("CVars=")) return false;
                line.remove_prefix(6);
            }
            if (!rows || !Add(*rows, line)) return false;
        }
    }
    for (const auto& rows : next.configs) if (rows.empty()) return false;
    for (size_t m = 1; m < next.streaming.size(); ++m) if (next.streaming[m].empty()) return false;
    // Build the shared profile index once on the worker. Reject duplicates here
    // and reuse the index when preserving streaming settings during review.
    for (const auto& pool : next.streaming)
        for (const auto& entry : pool) next.profile_names.insert(entry.name);
    for (const auto& config : next.configs)
        for (const auto& setting : config)
            if (next.profile_names.contains(setting.name)) return false;
    dest = std::move(next);
    return true;
}

struct Snapshot {
    std::shared_ptr<const Library> library;
    std::shared_ptr<const Files> pending_cache;
    std::string latest;
    const char* status = "Download the presets to get started.";
    bool busy = false;

    bool Outdated(std::string_view applied) const {
        return !applied.empty() && !latest.empty() && applied != latest;
    }
    bool CanReview(std::string_view applied) const {
        if (busy || !library) return false;
        // A cache alone cannot establish which of two different commits is newer.
        if (latest.empty()) return applied.empty() || library->revision == applied;
        return library->revision == latest;
    }
};
namespace detail {
const char* Publish(Snapshot& next, Files files, const std::filesystem::path& path);
const char* Update(Snapshot& next, bool online, const std::filesystem::path& path);
}
Snapshot Read();
void Refresh(bool online);
}
