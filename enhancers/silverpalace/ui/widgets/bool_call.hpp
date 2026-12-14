// SPDX-License-Identifier: MIT
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <optional>
#include <span>

namespace silverpalace::ui_widgets {
struct BoolCall { uintptr_t address = 0; uint32_t slot = 0; };
// Same-build UWidget Lua bool wrappers: convert argument 1 to UObject, check
// UWidget's class and live-object flags, call a this-only method, then pass AL
// to lua_pushboolean. The Lua wrapper is inspected, never invoked by the addon.
inline std::optional<BoolCall> FindLuaBoolCall(std::span<const unsigned char> code, uintptr_t wrapper,
        std::span<const unsigned char> peer, uintptr_t peer_address, uintptr_t begin, uintptr_t limit) {
    const auto matches = [&](size_t offset, std::initializer_list<unsigned char> bytes) {
        return offset <= code.size() && bytes.size() <= code.size() - offset
            && std::equal(bytes.begin(), bytes.end(), code.begin() + offset);
    };
    const auto target = [&](std::span<const unsigned char> bytes, uintptr_t start, size_t offset) -> uintptr_t {
        if (offset + 5 > bytes.size() || bytes[offset] != 0xe8) return 0;
        int32_t displacement = 0; std::memcpy(&displacement, bytes.data() + offset + 1, 4);
        const auto address = start + offset + 5 + displacement;
        return address >= begin && address < limit ? address : 0;
    };
    // The conversion block can move independently in each Lua wrapper.
    // Match its argument setup and verify all three shared callees.
    const auto conversion = [](std::span<const unsigned char> bytes) -> std::optional<size_t> {
        constexpr std::array<unsigned char, 13> args{0x41,0xb0,0x01,0x48,0x89,0x7c,0x24,0x30,0xba,0x01,0,0,0};
        const auto first = std::search(bytes.begin(), bytes.end(), args.begin(), args.end());
        if (first == bytes.end() || std::search(first+1, bytes.end(), args.begin(), args.end()) != bytes.end()) return {};
        return static_cast<size_t>(first - bytes.begin()) + args.size();
    };
    const auto self = conversion(code), other = conversion(peer);
    if (!self || !other) return {};
    const auto shared = [&](size_t left, size_t right) {
        const auto address = target(code, wrapper, left);
        return address && address == target(peer, peer_address, right);
    };
    if (!matches(0, {0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9})
        || !shared(9, 9) || !shared(*self, *other)
        || !matches(*self+5, {0x48,0x8b,0xf8,0x48,0x85,0xc0,0x74})
        || !shared(*self+13, *other+13)
        || !matches(*self+18, {0x48,0x8b,0x4f,0x10,0x48,0x83,0xc0,0x30,0x48,0x63,0x50,0x08,0x3b,0x51,0x38,0x7f})
        || !matches(*self+35, {0x48,0x8b,0x49,0x30,0x48,0x39,0x04,0xd1,0x75})
        || !matches(*self+45, {0x8b,0x4f,0x08,0xc1,0xe9,0x1e,0xf6,0xd1,0xf6,0xc1,0x01,0x74})) return std::nullopt;
    const auto invoke = *self+58;
    BoolCall call; size_t end = 0;
    if (matches(invoke, {0x48,0x8b,0x17,0x48,0x8b,0xcf,0xff,0x92}) && code.size() >= invoke+12) {
        std::memcpy(&call.slot, code.data()+invoke+8, 4); end = invoke+12;
        if (call.slot < 0x100 || call.slot > 0x800 || call.slot % 8) return std::nullopt;
    } else if (matches(invoke, {0x48,0x8b,0xcf,0xe8})) {
        call.address = target(code, wrapper, invoke+3);
        if (!call.address) return std::nullopt;
        end = invoke+8;
    } else return std::nullopt;
    if (!matches(end, {0x0f,0xb6,0xd0,0x48,0x8b,0xcb}) || !target(code, wrapper, end + 6)) return std::nullopt;
    return call;
}
// Used only for named, zero-parameter UWidget bool exec functions. The caller
// supplies exactly one function's unwind-table extent, never adjacent code.
inline std::optional<BoolCall> FindBoolCall(std::span<const unsigned char> code, uintptr_t wrapper) {
    std::optional<BoolCall> found;
    unsigned matches = 0;
    for (size_t i = 3; i + 7 < code.size(); ++i) {
        if ((code[i] != 0x48 && code[i] != 0x49) || code[i+1] != 0x8b || (code[i+2] & 0xf8) != 0xc8) continue;
        const unsigned self = (code[i+2] & 7) + (code[i] == 0x49 ? 8 : 0);
        if (self != 3 && self != 5 && self != 6 && self != 7 && self < 12) continue;
        const std::array<unsigned char,3> saved_self{static_cast<unsigned char>(0x48 | (self >= 8 ? 4 : 0)), 0x8b,
            static_cast<unsigned char>(0xc1 | ((self & 7) << 3))};
        if (std::search(code.begin(), code.begin()+i, saved_self.begin(), saved_self.end()) == code.begin()+i) continue;
        BoolCall call; size_t end = i + 3;
        if (end + 5 <= code.size() && code[end] == 0xe8) {
            int32_t displacement = 0; std::memcpy(&displacement, code.data()+end+1, 4);
            end += 5; call.address = wrapper + end + displacement;
        } else {
            // Load the vtable through this or its saved register, then call a
            // constant slot. No register-indirect or computed calls admitted.
            if (end + 5 > code.size() || (code[end] != 0x48 && code[end] != 0x49) || code[end+1] != 0x8b) continue;
            const unsigned table_self = (code[end+2] & 7) + (code[end] == 0x49 ? 8 : 0);
            if ((code[end+2] & 0xf8) || (table_self != 1 && table_self != self)) continue;
            end += 3;
            if (end + 6 <= code.size() && code[end] == 0xff && code[end+1] == 0x90) {
                std::memcpy(&call.slot, code.data()+end+2, 4); end += 6;
            } else if (end + 3 <= code.size() && code[end] == 0xff && code[end+1] == 0x50) {
                call.slot = code[end+2]; end += 3;
            } else continue;
            if (call.slot < 0x100 || call.slot > 0x800 || call.slot % 8) continue;
        }
        unsigned extension = 0;
        if (end < code.size() && code[end] == 0x41) { extension = 8; ++end; }
        if (end+2 > code.size() || code[end] != 0x88 || (code[end+1] & 0xf8)) continue;
        const unsigned result = (code[end+1] & 7) + extension;
        if (result != 3 && result != 6 && result != 7 && result < 12) continue;
        const std::array<unsigned char,3> saved_result{static_cast<unsigned char>(0x49 | (result >= 8 ? 4 : 0)), 0x8b,
            static_cast<unsigned char>(0xc0 | ((result & 7) << 3))};
        if (result == self || std::search(code.begin(), code.begin()+i, saved_result.begin(), saved_result.end()) == code.begin()+i) continue;
        found = call; ++matches;
    }
    return matches == 1 ? found : std::nullopt;
}
}
