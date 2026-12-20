// SPDX-License-Identifier: MIT
#pragma once
#include "console.hpp"
#include <chrono>
#include <cwchar>
#include <memory>
#include <unordered_set>
#include <vector>

namespace silverpalace::console::browser {
struct Row {
    std::string name;
    Kind kind{};
    bool read_only = false;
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
        if (!Read(slots.data + index * sizeof(Pair), &item, sizeof(item)) || !item.value ||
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
                a.count < 64 || a.capacity < a.count || a.capacity > 262144) continue;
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

inline bool Describe(uintptr_t address, const wchar_t* name, Rows* rows) {
    Variable v;
    uint32_t flags = 0;
    if (Bind(address, &v, false) || !Read(address + 0x18, &flags, sizeof(flags)) || (flags & 0x18)) return false;
    rows->push_back({std::string(name, name + std::wcslen(name)), v.kind, (flags & 4) != 0});
    return true;
}

// Some engine versions replace the console map. In that case collect
// candidate names from the image incrementally, still requiring a live
// typed lookup for every result. This fallback cannot see generated names.
struct Literals {
    uintptr_t next = 0;
    wchar_t text[192]{};
    size_t size = 0;
    bool dotted = false;
    template<class Visit>
    void Feed(std::span<const wchar_t> page, Visit visit) {
        for (auto c : page) {
            if (!c) {
                if (size > 2 && size < std::size(text) && dotted && text[0] != '.' && text[size-1] != '.') {
                    text[size] = 0;
                    visit(text);
                }
                size = 0;
                dotted = false;
            } else if (size < std::size(text)) {
                if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                    c == '_' || c == '-' || c == '.') {
                    text[size++] = c;
                    dotted |= c == '.';
                } else size = std::size(text);
            }
        }
    }
};

struct Details {
    std::string name, help, value;
};

// Read strings and help only on hover. The table polls visible numbers.
inline Details Inspect(const std::string& name, bool hover) {
    Details info{name, {}, {}};
    Variable v;
    const auto address = Find(std::wstring(name.begin(), name.end()).c_str());
    if (const auto* error = Bind(address, &v, false)) {
        info.value = error;
        return info;
    }
    if (hover) info.help = Help(v);
    uint32_t flags = 0;
    if (!Validate(v, &flags)) {
        const auto reason = CVarRestriction(flags);
        info.value = reason ? reason : "Value unavailable";
        return info;
    }
    if (v.kind == Kind::String) {
        if (!hover) return info;
        if (!ReadValue(v, &info.value, &flags)) info.value = "Value unavailable";
        else if (info.value.size() > 256) info.value = info.value.substr(0, 256) + "...";
    } else {
        double value = 0;
        if (ReadValue(v, &value, &flags)) {
            char buffer[48];
            std::snprintf(buffer, sizeof(buffer), "%.9g", value);
            info.value = buffer;
        } else info.value = "Value unavailable";
    }
    return info;
}

struct Catalog {
    uintptr_t owner = 0;
    ULONGLONG visible_until = 0, refresh_at = 0, inspect_at = 0;
    std::shared_ptr<const Rows> published;
    std::shared_ptr<Rows> building;
    Registry map;
    Literals literals;
    int index = 0;
    bool limited = false;
    std::string hover;
    Details detail;
    std::vector<size_t> visible;
    struct Sample { size_t id; std::string value; };
    std::vector<Sample> values;
    ULONGLONG read_at = 0;
    size_t cursor = 0;

    void SetVisible(const std::vector<size_t>& ids) {
        visible = ids;
        values.clear();
        cursor = read_at = 0;
    }

    void Tick(bool ready, ULONGLONG now) {
        if (!ready || owner != manager) {
            if (owner) {
                published.reset();
                building.reset();
                SetVisible({});
                detail = {};
                refresh_at = 0;
                owner = 0;
            }
            if (!ready) return;
        }
        if (now >= visible_until) {
            building.reset();
            hover.clear();
            detail = {};
            return;
        }
        owner = manager;
        if (!hover.empty() && (hover != detail.name || now >= inspect_at)) {
            detail = Inspect(hover, true);
            inspect_at = now + 350;
        }
        if (published && !visible.empty() && now >= read_at) {
            for (int n = 0; n < 12 && cursor < visible.size(); ++n) {
                const auto i = visible[cursor];
                if (cursor == values.size()) values.emplace_back();
                values[cursor++] = {i, Inspect((*published)[i].name, false).value};
            }
            if (cursor >= visible.size()) { cursor = 0; read_at = now + 500; }
        }
        if (!building) {
            if (now < refresh_at) return;
            map = Registry::Locate(manager, Find);
            literals = {engine::bindings.data.begin};
            index = 0;
            building = std::make_shared<Rows>();
            building->reserve(map.address ? map.slots.count : 8192);
        }
        using Clock = std::chrono::steady_clock;
        const auto end = Clock::now() + std::chrono::microseconds(400);
        if (map.address) {
            if (!map.Current()) { building.reset(); refresh_at = now + 100; return; }
            for (int i = 0; index < map.slots.count && i < 192; ++i) {
                wchar_t name[192];
                if (const auto p = map.Name(index++, name, Find)) Describe(p, name, building.get());
                if (Clock::now() >= end) break;
            }
            if (index < map.slots.count) return;
        } else {
            const auto limit = engine::bindings.data.end;
            for (int i = 0; literals.next < limit && i < 96; ++i) {
                wchar_t page[2048];
                const auto bytes = std::min<size_t>(4096 - (literals.next & 4095), limit - literals.next);
                if (Read(literals.next, page, bytes)) {
                    literals.Feed({page, bytes / sizeof(wchar_t)}, [&](const wchar_t* name) {
                        if (const auto p = Find(name)) Describe(p, name, building.get());
                    });
                } else literals.size = std::size(literals.text);
                literals.next += bytes;
                if (Clock::now() >= end) break;
            }
            if (literals.next < limit) return;
        }
        limited = !map.address;
        published = std::move(building);
        SetVisible({});
        refresh_at = now + (limited ? 30000 : 6000);
    }
};
}
