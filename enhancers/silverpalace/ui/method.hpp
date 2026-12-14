// SPDX-License-Identifier: MIT
#pragma once
#include "../engine.hpp"
#include <hde64.h>

namespace silverpalace::ui_hide {
// Read exactly one registered Unreal method. The Windows unwind entry
// supplies the extent, including when compiler padding changes between builds.
struct WidgetMethod {
    static constexpr size_t limit = 1024;
    std::array<unsigned char, limit + 16> bytes{};
    size_t size = 0;
    uintptr_t address = 0;

    bool Load(uintptr_t method) {
        size = 0;
        if (!engine::bindings.code.Contains(method)) return false;
        DWORD64 base = 0;
        const auto entry = RtlLookupFunctionEntry(method, &base, nullptr);
        if (!entry || base != engine::image || base + entry->BeginAddress != method
            || entry->EndAddress <= entry->BeginAddress) return false;
        const size_t count = entry->EndAddress - entry->BeginAddress;
        if (count > limit || !engine::bindings.code.Contains(method, count)
            || !engine::Read(method, bytes.data(), count)) return false;
        size = count;
        address = method;
        return true;
    }
    bool At(size_t i, std::initializer_list<unsigned char> expected) const {
        return i <= size && expected.size() <= size - i && std::equal(expected.begin(), expected.end(), bytes.begin()+i);
    }
    // Only consider complete instructions. Reject ambiguous implementations.
    template<class Match> uintptr_t Unique(Match match) const {
        uintptr_t found = 0;
        for (size_t i = 0; i < size;) {
            hde64s op{};
            const auto length = hde64_disasm(bytes.data()+i, &op);
            if (!length || (op.flags & F_ERROR) || length > size-i) return 0;
            if (const auto value = match(i, op)) {
                if (found) return 0;
                found = value;
            }
            i += length;
        }
        return found;
    }
    uintptr_t Direct(size_t i, const hde64s& op) const {
        if (op.opcode != 0xe8 || op.len != 5) return 0;
        const auto target = address + i + op.len + static_cast<int32_t>(op.imm.imm32);
        return engine::bindings.code.Contains(target) ? target : 0;
    }
    // SetRenderOpacity has one this-forwarding call to a setter whose
    // first float store must target the reflected RenderOpacity property.
    // The wrapper can also contain unrelated FFrame argument handling.
    template<class Verify> uintptr_t OpacitySetter(Verify verify) const {
        uintptr_t found = 0;
        for (size_t i = 0; i + 8 <= size; ++i) {
            if (!At(i, {0x48,0x8b,0xcf,0xe8})) continue;
            int32_t relative = 0;
            std::memcpy(&relative, bytes.data()+i+4, sizeof(relative));
            const auto target = address + i + 8 + relative;
            if (!engine::bindings.code.Contains(target) || !verify(target)) continue;
            if (found) return 0;
            found = target;
        }
        return found;
    }
    bool StoresOpacity(int32_t field) const {
        if (field <= 0 || !address) return false;
        // Only decode the prefix through the first store and Slate call.
        // Later implementation details are unrelated to the setter contract.
        for (size_t i = 0; i < size;) {
            hde64s op{};
            const auto length = hde64_disasm(bytes.data()+i, &op);
            if (!length || (op.flags & F_ERROR) || length > size-i) return false;
            if (At(i, {0xf3,0x0f,0x11,0xb1})) {
                if (i < 3 || !At(i-3, {0x0f,0x28,0xf1}) || length != 8
                    || static_cast<int32_t>(op.disp.disp32) != field || i+length+5 > size) return false;
                hde64s call{};
                hde64_disasm(bytes.data()+i+length, &call);
                return Direct(i+length, call) != 0;
            }
            if (op.opcode == 0xe8 || op.opcode == 0xc3 || op.opcode == 0xe9 || op.opcode == 0xeb) return false;
            i += length;
        }
        return false;
    }
    uint32_t VisibilitySlot() const {
        return static_cast<uint32_t>(Unique([&](size_t i, const hde64s& op) -> uintptr_t {
            // SetVisibility loads this and its vtable immediately before dispatch.
            if (i < 6 || !At(i-6, {0x48,0x8b,0xcf,0x48,0x8b,0x07}) || !At(i, {0xff,0x90})) return 0;
            const auto slot = op.disp.disp32;
            return slot >= 0x100 && slot <= 0x800 && slot % sizeof(uintptr_t) == 0 ? slot : 0;
        }));
    }
    uintptr_t Getter(bool boolean) const {
        // UFunction advance of FFrame::Code followed by the sole getter call.
        // Match the declared output type at the result store.
        return Unique([&](size_t i, const hde64s& op) -> uintptr_t {
            if (i < 24 || !At(i-24, {0x48,0x8b,0x42,0x20,0x45,0x33,0xc9,0x48,0x85,0xc0,0x49,0x8b,0xd8,
                0x41,0x0f,0x95,0xc1,0x4c,0x03,0xc8,0x4c,0x89,0x4a,0x20})) return 0;
            if (boolean ? !At(i+op.len, {0x88,0x03}) : !At(i+op.len, {0x48,0x89,0x03})) return 0;
            return Direct(i, op);
        });
    }
};
}
