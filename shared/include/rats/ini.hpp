// SPDX-License-Identifier: MIT
#pragma once
#include <Windows.h>
#include <algorithm>
#include <charconv>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace rats::config {
// One file per ReShade installation. Keys and values are UTF-8, including long
// preset strings which exceed the Windows profile API's buffer limits.
class Ini {
    using Section = std::map<std::string, std::string, std::less<>>;
    using Sections = std::map<std::string, Section, std::less<>>;
    std::filesystem::path path_;
    std::mutex mutex_;
    Sections data_;
    std::vector<std::pair<std::string, std::string>> legacy_;
    bool dirty_ = false, writable_ = false;
    ULONGLONG next_save_ = 0;

    static std::string_view Trim(std::string_view value) {
        const auto start = value.find_first_not_of(" \t\r");
        if (start == value.npos) return {};
        return value.substr(start, value.find_last_not_of(" \t\r") - start + 1);
    }

    // Normal values stay human-readable, including commas and backslashes.
    // Escape only multiline values and strings beginning with the escape marker.
    static constexpr std::string_view marker = "@escaped:";
    static void AppendValue(std::string& output, const std::string& value) {
        if (!value.starts_with(marker) && value.find_first_of("\r\n") == value.npos) {
            output += value;
            return;
        }
        output += marker;
        for (char c : value) {
            if (c == '\r') output += "\\r";
            else if (c == '\n') output += "\\n";
            else if (c == '\\') output += "\\\\";
            else output += c;
        }
    }

    bool Read(const std::filesystem::path& path, std::span<const char* const> sections = {},
              std::string_view legacy_prefix = {}) {
        std::error_code ec;
        if (!std::filesystem::exists(path, ec)) return !ec;
        std::ifstream input(path, std::ios::binary);
        if (!input) return false;
        const bool legacy = !sections.empty();
        std::string section, line;
        bool first = true;
        while (std::getline(input, line)) {
            if (first && line.starts_with("\xEF\xBB\xBF")) line.erase(0, 3);
            first = false;
            if (line.find('\0') != line.npos) return false;
            if (!line.empty() && line.back() == '\r') line.pop_back();
            const auto view = Trim(line);
            if (view.empty() || view.front() == ';' || view.front() == '/' || view.front() == '#') continue;
            if (view.front() == '[') {
                const auto end = view.find(']');
                if (end == view.npos) return false;
                section = Trim(view.substr(1, end - 1));
                if (legacy && std::find(sections.begin(), sections.end(), section) == sections.end()
                    && (legacy_prefix.empty() || !section.starts_with(legacy_prefix))) section.clear();
                continue;
            }
            if (legacy && section.empty()) continue;
            const auto split = line.find('=');
            if (section.empty() || split == line.npos) return false;
            const std::string key(Trim(std::string_view(line).substr(0, split)));
            if (key.empty()) return false;
            auto raw = std::string_view(line).substr(split + 1);
            std::string value;
            if (legacy) {
                // ReShade writes literal commas twice in a scalar string.
                raw = Trim(raw);
                for (size_t i = 0; i < raw.size(); ++i) {
                    value += raw[i];
                    if (raw[i] == ',' && i + 1 < raw.size() && raw[i + 1] == ',') ++i;
                }
                legacy_.emplace_back(section, key);
            } else if (raw.starts_with(marker)) {
                for (size_t i = marker.size(); i < raw.size(); ++i) {
                    if (raw[i] != '\\') value += raw[i];
                    else {
                        if (++i == raw.size()) return false;
                        value += raw[i] == 'n' ? '\n' : raw[i] == 'r' ? '\r' : raw[i];
                    }
                }
            } else value = raw;
            // An existing enhancer.ini takes precedence over stale ReShade keys.
            data_[section].try_emplace(key, std::move(value));
        }
        return input.eof() && !input.bad();
    }

    bool Write() const {
        std::string output;
        for (const auto& [section, entries] : data_) {
            if (entries.empty()) continue;
            output += '[' + section + "]\n";
            for (const auto& [key, value] : entries) {
                output += key;
                output += '=';
                AppendValue(output, value);
                output += '\n';
            }
            output += '\n';
        }
        auto temp = path_;
        temp += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
        const HANDLE file = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) return false;
        size_t offset = 0;
        while (offset < output.size()) {
            const auto size = static_cast<DWORD>(std::min<size_t>(output.size() - offset, 1u << 20));
            DWORD written = 0;
            if (!WriteFile(file, output.data() + offset, size, &written, nullptr) || !written) break;
            offset += written;
        }
        // Force durable storage before retiring the legacy keys. Ordinary edits
        // only need atomic replacement and can use Windows' normal write cache.
        const bool migrating = !legacy_.empty();
        const bool complete = offset == output.size() && (!migrating || FlushFileBuffers(file));
        CloseHandle(file);
        const DWORD flags = MOVEFILE_REPLACE_EXISTING | (migrating ? MOVEFILE_WRITE_THROUGH : 0);
        if (complete && MoveFileExW(temp.c_str(), path_.c_str(), flags)) return true;
        DeleteFileW(temp.c_str());
        return false;
    }

public:
    bool Open(const std::filesystem::path& directory, std::span<const char* const> sections,
              std::string_view legacy_prefix = {}) {
        if (directory.empty() || sections.empty()) return false;
        path_ = directory / L"enhancer.ini";
        if (!Read(path_)) { data_.clear(); return false; }
        writable_ = Read(directory / L"ReShade.ini", sections, legacy_prefix);
        dirty_ = writable_ && !legacy_.empty();
        return writable_;
    }

    std::vector<std::string> Keys(const char* section, std::string_view prefix) {
        const std::lock_guard lock(mutex_);
        std::vector<std::string> keys;
        const auto group = data_.find(section);
        if (group == data_.end()) return keys;
        const auto& entries = group->second;
        for (auto it = entries.lower_bound(prefix); it != entries.end() && it->first.starts_with(prefix); ++it)
            keys.push_back(it->first);
        return keys;
    }

    bool Get(const char* section, const char* key, char* buffer, size_t* length) {
        const std::lock_guard lock(mutex_);
        const auto group = data_.find(section);
        if (group == data_.end()) return false;
        const auto item = group->second.find(key);
        if (item == group->second.end()) return false;
        const auto& text = item->second;
        const size_t required = text.size() + 1;
        if (!buffer) { *length = required; return true; }
        if (*length < required) { *length = required; return false; }
        std::memcpy(buffer, text.c_str(), required);
        *length = text.size();
        return true;
    }

    template<class T>
    bool Get(const char* section, const char* key, T& value) {
        char text[64];
        size_t length = sizeof(text);
        if (!Get(section, key, text, &length)) return false;
        std::conditional_t<std::is_same_v<T, bool>, int, T> result{};
        const auto parsed = std::from_chars(text, text + length, result);
        if (parsed.ec != std::errc{} || parsed.ptr != text + length) return false;
        value = static_cast<T>(result);
        return true;
    }

    void Set(const char* section, const char* key, const char* value) {
        const std::lock_guard lock(mutex_);
        auto& group = data_[section];
        const auto item = group.find(key);
        if (!value) {
            if (item == group.end()) return;
            group.erase(item);
        } else {
            if (item != group.end() && item->second == value) return;
            group.insert_or_assign(key, value);
        }
        if (legacy_.empty()) next_save_ = GetTickCount64() + 750;
        dirty_ = true;
    }

    template<class T> requires std::is_arithmetic_v<T>
    void Set(const char* section, const char* key, T value) {
        char text[64]{};
        if constexpr (std::is_same_v<T, bool>) Set(section, key, value ? "1" : "0");
        else if (std::to_chars(text, text + sizeof(text) - 1, value).ec == std::errc{}) Set(section, key, text);
    }

    // Only the owner of ReShade's live cache may remove keys. Never rewrite
    // ReShade.ini behind its back, or remove anything before a successful save.
    template<class Remove>
    bool Flush(bool force, Remove remove) {
        std::vector<std::pair<std::string, std::string>> migrated;
        {
            const std::lock_guard lock(mutex_);
            if (!writable_ || !dirty_ || (!force && GetTickCount64() < next_save_)) return true;
            if (!Write()) {
                next_save_ = GetTickCount64() + 5000;
                return false;
            }
            dirty_ = false;
            migrated.swap(legacy_);
        }
        for (const auto& [section, key] : migrated) remove(section.c_str(), key.c_str());
        return true;
    }
};
}
