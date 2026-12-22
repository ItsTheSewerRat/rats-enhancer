// SPDX-License-Identifier: MIT
#pragma once
#include "../core/checked_memory.hpp"
#include <algorithm>
#include <chrono>
#include <cwchar>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

namespace wuwa::console {
enum class Kind;
namespace browser {
using wuwa::memory::Read;
struct Row {
    std::string name;
    Kind kind{};
    bool read_only = false;
    bool operator==(const Row&) const = default;
};
using Rows = std::vector<Row>;

inline std::string Lower(std::string name) {
    for (auto& c : name) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return name;
}

// Keep sorting and filtering on the overlay thread. Indices reference an
// immutable snapshot, so no frame has to lock the game while drawing rows.
struct Index {
    std::shared_ptr<const Rows> rows;
    std::vector<std::string> keys;
    std::vector<size_t> sorted, available, filtered;
    void Rebuild(std::shared_ptr<const Rows> source, const std::vector<std::string>& settings) {
        // Periodic registry refreshes usually reproduce the same ordered rows.
        // Compare on the overlay thread before rebuilding the search and sort keys.
        if (source && rows && source != rows && *source == *rows) rows = source;
        if (source != rows) {
            rows = std::move(source);
            keys.clear();
            sorted.clear();
            if (rows) {
                keys.reserve(rows->size());
                sorted.reserve(rows->size());
                for (const auto& row : *rows) {
                    sorted.push_back(keys.size());
                    keys.push_back(Lower(row.name));
                }
                // Keep the first registry entry for case-insensitive duplicates.
                std::sort(sorted.begin(), sorted.end(), [&](size_t a, size_t b) {
                    const int order = keys[a].compare(keys[b]);
                    return order ? order < 0 : a < b;
                });
                sorted.erase(std::unique(sorted.begin(), sorted.end(),
                    [&](size_t a, size_t b) { return keys[a] == keys[b]; }), sorted.end());
            }
        }
        available.clear();
        filtered.clear();
        if (!rows) return;
        std::unordered_set<std::string> used;
        used.reserve(settings.size());
        for (const auto& name : settings) used.insert(Lower(name));
        for (const auto i : sorted)
            if (!used.contains(keys[i])) available.push_back(i);
    }
    void Filter(const std::string& search, int type, bool writable) {
        const auto key = Lower(search);
        filtered.clear();
        for (const auto i : available) {
            const auto& row = (*rows)[i];
            if (writable && row.read_only) continue;
            if (type && type != 1 + static_cast<int>(row.kind)) continue;
            if (key.empty() || keys[i].find(key) != std::string::npos) filtered.push_back(i);
        }
    }
};

// The manager owns a sparse set of FString -> IConsoleObject* pairs. Use
// this only as a name source. Never call a method through a pointer read
// from the set, or retain an FString past the game-thread callback.
struct Registry {
    struct Array {
        uintptr_t data;
        int count, capacity;
        bool operator==(const Array&) const = default;
    };
    struct Pair { Array key; uintptr_t value; int next, hash; };
    static_assert(sizeof(Pair) == 32);
    uintptr_t address = 0;
    Array slots{};

    bool Current() const {
        Array live{};
        return address && Read(address, &live, sizeof(live)) && live == slots;
    }
    template<class Lookup>
    uintptr_t Name(int index, wchar_t (&name)[192], Lookup find) const {
        Pair item{};
        const auto& key = item.key;
        if (index < 0 || index >= slots.count || !Read(slots.data + index * sizeof(Pair), &item, sizeof(item)) || !item.value ||
            !key.data || key.count < 2 || key.count > 192 || key.capacity < key.count ||
            !Read(key.data, name, key.count * sizeof(wchar_t)) || name[key.count - 1]) return 0;
        for (int i = 0; i < key.count - 1; ++i) {
            const auto c = name[i];
            if (!(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') &&
                !(c >= '0' && c <= '9') && c != '.' && c != '_' && c != '-') return 0;
        }
        const auto variable = find(name);
        return variable == item.value ? variable : 0;
    }
    template<class Lookup>
    static Registry Locate(uintptr_t instance, Lookup find) {
        for (size_t offset = sizeof(uintptr_t); offset < 512; offset += sizeof(uintptr_t)) {
            Registry candidate{instance + offset};
            auto& a = candidate.slots;
            if (!Read(candidate.address, &a, sizeof(a)) || !a.data || a.data % 8 ||
                a.count < 64 || a.capacity < a.count || a.capacity > 262144 || a.data >= 0x0000800000000000ull) continue;
            uintptr_t matches[3]{};
            unsigned n = 0;
            for (int i = 0; i < 64; ++i) {
                wchar_t name[192];
                const auto p = candidate.Name(i, name, find);
                if (!p || p == matches[0] || p == matches[1]) continue;
                matches[n++] = p;
                if (n == 3 && candidate.Current()) return candidate;
                if (n == 3) break;
            }
        }
        return {};
    }
};

struct Details {
    std::string name, help, value;
    const char* status = nullptr;
};

struct Catalog {
    uintptr_t owner = 0;
    uint64_t visible_until = 0, refresh_at = 0, inspect_at = 0, read_at = 0;
    std::shared_ptr<const Rows> published;
    std::shared_ptr<Rows> building;
    Registry map;
    int index = 0;
    bool limited = false;
    std::string hover;
    Details detail;
    std::vector<size_t> visible;
    struct Sample { size_t id; std::string value; };
    std::vector<Sample> values;
    size_t cursor = 0;

    void SetVisible(const std::vector<size_t>& ids) {
        visible = ids;
        values.clear();
        cursor = read_at = 0;
    }

    // Only the acknowledged game thread touches the live registry. The menu
    // receives immutable rows and a small set of formatted viewport samples.
    template<class Source>
    void Tick(Source& source, uintptr_t manager, uint64_t now) {
        if (owner != manager) {
            const auto deadline = visible_until;
            *this = {};
            visible_until = deadline;
            owner = manager;
            source.Reset();
        }
        if (!manager || now >= visible_until) return;
        using Clock = std::chrono::steady_clock;
        const auto end = Clock::now() + std::chrono::microseconds(400);
        if (!hover.empty() && (hover != detail.name || now >= inspect_at)) {
            detail = source.Inspect(hover, true);
            inspect_at = now + 350;
        }
        if (published && !visible.empty() && now >= read_at) {
            for (int n = 0; n < 12 && cursor < visible.size(); ++n) {
                const auto i = visible[cursor];
                if (i >= published->size()) { SetVisible({}); return; }
                if (cursor == values.size()) values.emplace_back();
                auto info = source.Inspect((*published)[i].name, false);
                values[cursor++] = {i, info.status ? "-" : std::move(info.value)};
                if (Clock::now() >= end) return;
            }
            if (cursor >= visible.size()) { cursor = 0; read_at = now + 500; }
        }
        if (!building) {
            if (now < refresh_at) return;
            source.Reset();
            map = Registry::Locate(manager, Source::Find);
            index = 0;
            building = std::make_shared<Rows>();
            building->reserve(map.address ? std::min(map.slots.count, 16384) : 128);
        }
        if (map.address) {
            if (!map.Current()) { building.reset(); refresh_at = now + 100; return; }
            for (int n = 0; index < map.slots.count && n < 192 && Clock::now() < end; ++n) {
                wchar_t name[192];
                if (const auto p = map.Name(index++, name, Source::Find)) source.Describe(p, name, building.get());
            }
            if (index < map.slots.count) return;
            if (!map.Current()) { building.reset(); refresh_at = now + 100; return; }
        } else {
            // The profile library supplies bounded candidate names when the
            // engine changes its registry layout. Every name still needs a live match.
            while (index < source.FallbackCount() && Clock::now() < end) {
                const auto name = source.Fallback(index++);
                if (const auto p = Source::Find(name.c_str())) source.Describe(p, name.c_str(), building.get());
            }
            if (index < source.FallbackCount()) return;
        }
        limited = !map.address;
        published = std::move(building);
        SetVisible({});
        refresh_at = now + (limited ? 30000 : 6000);
    }
};
}
}
