// SPDX-License-Identifier: MIT
#pragma once
#include "../engine.hpp"
#include "ownership.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cmath>
#include <cstring>
#include <initializer_list>
#include <string>

namespace silverpalace::console {
enum class Kind {Integer, Float, String, Boolean};
inline constexpr uint32_t priority_mask = 0xff000000;
inline constexpr uint32_t code_priority = 0x0d000000;
using engine::Matches;
using engine::Read;
using engine::Slot;
inline uintptr_t manager = 0, lookup = 0;
inline size_t lookup_slot = 0;
inline bool LookupValid() {
    return lookup && lookup_slot && Slot(manager, lookup_slot, true) == lookup;
}
inline uintptr_t Find(const wchar_t* name) {
    if (!LookupValid()) return 0;
    return reinterpret_cast<uintptr_t (*)(uintptr_t, const wchar_t*)>(lookup)(manager, name);
}
struct Variable {
    uintptr_t address = 0, table = 0, setter = 0, unsetter = 0, getter = 0;
    size_t getter_slot = 0;
    Kind kind = Kind::Float;
};
inline const char* Bind(uintptr_t address, Variable* out, bool write) {
    Variable value;
    value.address = address;
    if (!address) return "Not registered";
    if (!Read(address, &value.table, sizeof(value.table)) || !Slot(address, 0x18, true)) return "CVar interface unavailable";
    int types = 0;
    constexpr Kind kinds[]{Kind::Boolean, Kind::Integer, Kind::Float, Kind::String};
    for (size_t i = 0; i < std::size(kinds); ++i) {
        const auto method = Slot(address, 0x38 + 8 * i, true);
        if (!method) return "CVar type check unavailable";
        if (Matches(method, {0xb0,0x01,0xc3})) {
            value.kind = kinds[i];
            value.getter_slot = 0x98 + 8 * i;
            ++types;
        } else if (!Matches(method, {0x32,0xc0,0xc3})) return "Unrecognized CVar type check";
    }
    if (types != 1) return types ? "Ambiguous CVar type" : "No native CVar type reported";
    if (value.kind == Kind::String && !Matches(engine::bindings.release_string, {0x48,0x85,0xc9,0x74,0x2e,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9}))
        return "CVar string allocator unavailable";
    value.getter = Slot(address, value.getter_slot, true);
    if (!value.getter && value.kind == Kind::Boolean) {
        // IConsoleVariable also exposes GetInt on bool variables. Keep the bool value constraints.
        value.getter_slot = 0xa0;
        value.getter = Slot(address, value.getter_slot, true);
    }
    if (!value.getter) return "CVar value getter unavailable";
    if (write) {
        value.setter = Slot(address, 0x88);
        if (!value.setter) return "CVar setter unavailable";
        value.unsetter = Slot(address, 0x90);
    }
    *out = value;
    return nullptr;
}
// Only borrow the instance delivered by this dispatch. Confirm named lookup
// with distinct typed variables and a negative control before accepting edits.
inline bool ResolveLookup(uintptr_t instance) {
    manager = instance;
    std::array<uintptr_t, 64> table{};
    for (size_t i = 0; i < table.size(); ++i) {
        table[i] = Slot(instance, i*sizeof(uintptr_t));
        if (!table[i]) break;
    }
    lookup_slot = engine::ConsoleLookupSlot(table, engine::bindings.sinks, [](uintptr_t method) {
        uint32_t next = 0;
        if (Matches(method, {0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x01,0xff,0x90}))
            Read(method+11, &next, sizeof(next));
        return next;
    });
    lookup = lookup_slot ? table[lookup_slot / sizeof(uintptr_t)] : 0;
    if (!LookupValid() || Find(L"rats.silverpalace.unregistered")) return false;
    uintptr_t first = 0;
    for (auto name : {L"r.Color.OutputSaturation", L"r.Color.OutputContrast", L"r.ScreenPercentage", L"r.Tonemapper.Sharpen"}) {
        Variable variable;
        if (Bind(Find(name), &variable, false) || variable.kind != Kind::Float) continue;
        if (first && first != variable.address) return true;
        first = variable.address;
    }
    return false;
}
inline bool Validate(const Variable& variable, uint32_t* flags) {
    uintptr_t table = 0;
    return Read(variable.address, &table, sizeof(table)) && table == variable.table
        && variable.getter && Slot(variable.address, variable.getter_slot, true) == variable.getter
        && (!variable.setter || Slot(variable.address, 0x88) == variable.setter)
        && (!variable.unsetter || Slot(variable.address, 0x90) == variable.unsetter)
        && Read(variable.address + 0x18, flags, sizeof(*flags)) && !CVarRestriction(*flags);
}
inline bool Utf8(const wchar_t* data, int length, std::string* out) {
    out->clear();
    if (!length) return true;
    const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, data, length, nullptr, 0, nullptr, nullptr);
    if (size <= 0 || size > 65535) return false;
    out->resize(size);
    return WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, data, length, out->data(), size, nullptr, nullptr) == size;
}
inline bool ReadValue(const Variable& variable, double* value, uint32_t* flags) {
    if (!Validate(variable, flags)) return false;
    if (variable.kind == Kind::Float) *value = reinterpret_cast<float (*)(uintptr_t)>(variable.getter)(variable.address);
    else if (variable.getter_slot == 0xa0) {
        const int result = reinterpret_cast<int (*)(uintptr_t)>(variable.getter)(variable.address);
        if (variable.kind == Kind::Boolean && result != 0 && result != 1) return false;
        *value = result;
    }
    else if (variable.kind == Kind::Boolean) *value = reinterpret_cast<bool (*)(uintptr_t)>(variable.getter)(variable.address) ? 1 : 0;
    else return false;
    return std::isfinite(*value);
}
inline bool ReadValue(const Variable& variable, std::string* value, uint32_t* flags) {
    if (!Validate(variable, flags) || variable.kind != Kind::String) return false;
    struct String { uintptr_t data; int32_t count, capacity; } string{};
    // MS x64 hidden FString return pointer follows the instance pointer.
    reinterpret_cast<void (*)(uintptr_t, String*)>(variable.getter)(variable.address, &string);
    bool valid = string.count >= 0 && string.count <= 65536 && string.capacity >= string.count;
    if (valid && string.count) {
        std::wstring text(string.count, L'\0');
        valid = Read(string.data, text.data(), text.size() * sizeof(wchar_t)) && text.back() == L'\0'
            && Utf8(text.data(), string.count - 1, value);
    } else value->clear();
    // Matching engine allocator, also used to destroy the registration's FString.
    if (string.data) reinterpret_cast<void (*)(uintptr_t)>(engine::bindings.release_string)(string.data);
    return valid;
}
inline void Set(const Variable& variable, const std::string& value, uint32_t priority) {
    const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.c_str(), -1, nullptr, 0);
    if (length <= 0) return;
    std::wstring wide(length, L'\0');
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.c_str(), -1, wide.data(), length))
        reinterpret_cast<void (*)(uintptr_t, const wchar_t*, uint32_t, uint64_t)>(variable.setter)(variable.address, wide.c_str(), priority, 0);
}
inline void Set(const Variable& variable, double value, uint32_t priority) {
    wchar_t text[48]{};
    swprintf_s(text, L"%.17g", value);
    reinterpret_cast<void (*)(uintptr_t, const wchar_t*, uint32_t, uint64_t)>(variable.setter)(variable.address, text, priority, 0);
}
inline void Unset(const Variable& variable, uint32_t priority) {
    reinterpret_cast<void (*)(uintptr_t, uint32_t, uint64_t)>(variable.unsetter)(variable.address, priority, 0);
}
inline std::string Help(const Variable& variable) {
    const auto method = Slot(variable.address, 8, true);
    if (!method) return {};
    const auto address = reinterpret_cast<uintptr_t (*)(uintptr_t)>(method)(variable.address);
    if (!address || address % alignof(wchar_t)) return {};
    std::wstring text;
    wchar_t buffer[128];
    while (text.size() < 65535) {
        // Never require the page after the terminator to be readable.
        const auto cursor = address + text.size() * sizeof(wchar_t);
        const auto count = std::min({std::size(buffer), 65535 - text.size(), (4096 - (cursor & 4095)) / sizeof(wchar_t)});
        if (!Read(cursor, buffer, count * sizeof(wchar_t))) return {};
        auto* end = std::find(buffer, buffer + count, L'\0');
        text.append(buffer, end);
        if (end != buffer + count) {
            std::string result;
            return Utf8(text.data(), static_cast<int>(text.size()), &result) ? result : std::string{};
        }
    }
    return {};
}
}
