// SPDX-License-Identifier: MIT
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "../bindings.hpp"
#include <cassert>
#include <cstdio>

using namespace silverpalace::engine;

// Optional offline check. Map as data only, never load or run client code.
void CheckFile(const wchar_t* path) {
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    assert(file != INVALID_HANDLE_VALUE);
    HANDLE section = CreateFileMappingW(file, nullptr, PAGE_READONLY | SEC_IMAGE_NO_EXECUTE, 0, 0, nullptr);
    assert(section);
    const auto bytes = static_cast<const unsigned char*>(MapViewOfFile(section, FILE_MAP_READ, 0, 0, 0));
    assert(bytes);
    const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(bytes);
    const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(bytes + dos->e_lfanew);
    const auto base = nt->OptionalHeader.ImageBase;
    const Range range{base, base + nt->OptionalHeader.SizeOfImage};
    const auto read = [&](uintptr_t address, void* dest, size_t count) {
        if (!range.Contains(address, count)) return false;
        SIZE_T copied = 0;
        return ReadProcessMemory(GetCurrentProcess(), bytes + (address-base), dest, count, &copied) && copied == count;
    };
    const auto result = Discover(base, read, [](uintptr_t) { return false; });
    unsigned tables = 0;
    uintptr_t lookup = 0;
    for (auto i = result.data.begin + 80; i + 112 < result.data.end; i += 8) {
        const auto candidate = reinterpret_cast<const uintptr_t*>(bytes + (i-base));
        if (*candidate == result.sinks && candidate[5] == candidate[7] && candidate[7] == candidate[9]) {
            ++tables;
            lookup = candidate[13];
        }
    }
    std::printf("TLS=%llx sinks=%llx tables=%u lookup=%llx thread=%llx free=%llx opacity=%llx/%llx visibility=%llx hover=%llx focus=%llx/%llx navigation=%llx lua=%llx/%llx\n",
        result.tls_index, result.sinks, tables, lookup, result.predicate, result.release_string, result.get_opacity,
        result.set_opacity, result.visibility, result.hover, result.focus, result.descendants, result.navigation, result.lua_hover, result.lua_keyboard);
    std::fflush(stdout);
    assert(result.tls_index && result.sinks && tables == 1 && result.code.Contains(lookup) && result.predicate && result.release_string);
    assert(result.get_opacity && result.set_opacity && result.visibility && result.hover && result.focus && result.descendants
        && result.navigation && result.lua_hover && result.lua_keyboard);
    UnmapViewOfFile(bytes);
    CloseHandle(section);
    CloseHandle(file);
}
int wmain(int argc, wchar_t** argv) {
    for (int i = 1; i < argc; ++i) CheckFile(argv[i]);
    for (uintptr_t base : {0x140000000ull, 0x7ff100000000ull}) {
        std::array<uintptr_t, 40> methods;
        methods.fill(base+80);
        methods[9] = base+20;
        methods[19] = base+40;
        const auto lookup = [&](uintptr_t p) { return p == base+40 ? 20u*8 : p == base+48 ? 23u*8 : 0u; };
        assert(ConsoleLookupSlot(methods, base+20, lookup) == 19*8);
        assert(!ConsoleLookupSlot(methods, base+16, lookup));
        methods[22] = base+48;
        assert(!ConsoleLookupSlot(methods, base+20, lookup));
        methods[19] = base+80;
        assert(ConsoleLookupSlot(methods, base+20, lookup) == 22*8);
        Dispatch dispatch;
        unsigned checks = 0;
        const auto valid = [&] { ++checks; return true; };
        assert(dispatch.Accept(1, base+10, base+80, valid)); // Startup.
        assert(!dispatch.Accept(2, base+20, base+80, valid));
        assert(!dispatch.Accept(1, base+20, base+80, [] { return false; }));
        assert(dispatch.Accept(1, base+30, base+80, valid)); // Recurring tick.
        assert(dispatch.Accept(1, base+30, base+80, valid));
        assert(checks == 2);
        dispatch.updating = true;
        assert(!dispatch.Accept(1, base+30, base+80, valid));
        dispatch.updating = false;
        assert(!dispatch.Accept(1, base+30, base+90, [] { return false; }));
        assert(dispatch.Accept(1, base+30, base+90, valid));
        assert(checks == 3);

        Bindings result{};
        result.code = {base, base+4096};
        std::array<uintptr_t, 128> words{};
        result.data = {base+8192, base+8192+sizeof(words)};
        auto name = [&](size_t i, const char* text) {
            words[i] = result.data.begin + 512 + 32*i;
            std::memcpy(reinterpret_cast<char*>(words.data()) + 512 + 32*i, text, std::strlen(text)+1);
            words[i+1] = base + 16*i;
        };
        name(0, "IsInViewport"); name(2, "IsRendered"); name(4, "IsVisible");
        name(6, "K2_AddFieldValueChangedDelegate"); name(8, "SetVisibility");
        name(10, "GetRenderOpacity"); name(12, "RemoveFromParent"); name(14, "SetRenderOpacity");
        result.Registrations(words, [](uintptr_t) { return false; });
        assert(!result.hover && !result.sinks && result.visibility == words[9] && result.set_opacity == words[15]);
        words[9] = 0; // Visibility unavailable. Opacity must still resolve.
        result.Registrations(words, [](uintptr_t) { return false; });
        assert(!result.visibility && result.get_opacity && result.set_opacity);
        words[9] = base+128;
        words[10] = result.data.end - 1;
        result.Registrations(words, [](uintptr_t) { return false; });
        assert(!result.get_opacity && result.visibility && result.set_opacity);
        words[32+10] = base+256;
        words[32+15] = words[32+17] = words[32+19] = base+512;
        words[32+14] = base+16; words[32+16] = base+32; words[32+18] = base+48;
        result.Registrations(words, [](uintptr_t) { return true; });
        assert(result.sinks == base+256 && !words[32+23]); // No lookup slot.
    }
}
