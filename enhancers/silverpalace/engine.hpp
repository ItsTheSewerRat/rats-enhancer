// SPDX-License-Identifier: MIT
#pragma once
#include "bindings.hpp"
#include <intrin.h>
#include <initializer_list>

namespace silverpalace::engine {
inline uintptr_t image = 0;
inline Bindings bindings;
inline const char* error = "Waiting for the engine";

inline bool Read(uintptr_t address, void* output, size_t count) {
    MEMORY_BASIC_INFORMATION region{};
    if (!address || !VirtualQuery(reinterpret_cast<const void*>(address), &region, sizeof(region))
        || region.State != MEM_COMMIT || (region.Protect & (PAGE_GUARD | PAGE_NOACCESS))
        || !(region.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY))
        || count > region.RegionSize - (address - reinterpret_cast<uintptr_t>(region.BaseAddress))) return false;
    SIZE_T copied = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address), output, count, &copied) && copied == count;
}
inline bool Matches(uintptr_t address, std::initializer_list<unsigned char> expected) {
    std::array<unsigned char, 96> actual{};
    return expected.size() <= actual.size() && Read(address, actual.data(), expected.size())
        && std::equal(expected.begin(), expected.end(), actual.begin());
}
inline uintptr_t Slot(uintptr_t object, size_t offset) {
    uintptr_t table = 0, method = 0;
    MEMORY_BASIC_INFORMATION region{};
    if (!Read(object, &table, sizeof(table)) || !bindings.data.Contains(table + offset, sizeof(method))
        || !Read(table + offset, &method, sizeof(method)) || !bindings.code.Contains(method)
        || !VirtualQuery(reinterpret_cast<void*>(method), &region, sizeof(region)) || region.State != MEM_COMMIT
        || (region.Protect & (PAGE_GUARD | PAGE_NOACCESS))
        || !(region.Protect & (PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY))) return 0;
    return method;
}

inline bool ConsoleManager(uintptr_t manager) {
    if (!bindings.sinks) return false;
    for (size_t index = 0; index < 64; ++index) {
        const auto method = Slot(manager, index*sizeof(uintptr_t));
        if (!method) return false;
        if (method == bindings.sinks) return true;
    }
    return false;
}
inline uintptr_t DirectCall(uintptr_t instruction) {
    int32_t displacement = 0;
    if (!bindings.code.Contains(instruction, 5) || !Matches(instruction, {0xe8})
        || !Read(instruction+1, &displacement, sizeof(displacement))) return 0;
    const auto target = instruction + 5 + displacement;
    return bindings.code.Contains(target) ? target : 0;
}
inline bool ValidateEngine() {
    image = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    const auto sink = [](uintptr_t p) {
        return Matches(p, {0x40,0x57,0x48,0x83,0xec,0x20,0x80,0xb9,0x70,0x01,0,0,0,0x48,0x8b,0xf9});
    };
    if (!bindings.sinks || !bindings.predicate || !bindings.tls_index)
        bindings = Discover(image, [](uintptr_t address, void* dest, size_t count) {
            // A PE section may span many memory regions with different protections.
            if (count < 4096) return Read(address, dest, count);
            bool any = false;
            for (size_t offset = 0; offset < count;) {
                MEMORY_BASIC_INFORMATION region{};
                if (!VirtualQuery(reinterpret_cast<const void*>(address + offset), &region, sizeof(region))) return false;
                const auto n = std::min(count - offset, region.RegionSize - (address + offset - reinterpret_cast<uintptr_t>(region.BaseAddress)));
                if (!n) return false;
                auto* out = static_cast<unsigned char*>(dest) + offset;
                if (Read(address + offset, out, n)) any = true;
                else std::memset(out, 0, n);
                offset += n;
            }
            return any;
        }, sink);
    error = "Engine callback unavailable";
    if (!bindings.sinks || !sink(bindings.sinks)) return false;
    error = "GameThread identity unavailable";
    if (!bindings.tls_index || !bindings.predicate || !Matches(bindings.predicate, {0x48,0x83,0xec,0x28,0x80,0x3d})
        || !Matches(bindings.predicate+10, {0,0x74,0x2c})) return false;
    return true;
}
inline bool IsGameThread() {
    DWORD index = 0;
    uintptr_t block = 0;
    uint32_t tag = 0;
    return Read(bindings.tls_index, &index, sizeof(index)) && index < 4096
        && Read(__readgsqword(0x58) + index * sizeof(uintptr_t), &block, sizeof(block))
        && Read(block + 0xb00, &tag, sizeof(tag)) && tag == 2
        && reinterpret_cast<bool (*)()>(bindings.predicate)();
}
}
