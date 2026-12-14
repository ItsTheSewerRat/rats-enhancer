// SPDX-License-Identifier: MIT
#pragma once
#include <Windows.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <span>
#include <string_view>
#include <vector>

namespace silverpalace::engine {
struct Range {
    uintptr_t begin = 0, end = 0;
    bool Contains(uintptr_t p, size_t size = 1) const {
        return p >= begin && p < end && size <= end - p;
    }
};
// Startup and the recurring engine tick dispatch the same sink from
// different call sites. Cache validation, never require the first caller.
struct Dispatch {
    DWORD thread = 0;
    uintptr_t caller = 0, manager = 0;
    bool updating = false;

    template<class Verify>
    bool Accept(DWORD current, uintptr_t site, uintptr_t instance, Verify verify) {
        if (updating || !site || !instance || (thread && current != thread)) return false;
        if (site == caller && instance == manager) return true;
        if (!verify()) return false;
        thread = current;
        caller = site;
        manager = instance;
        return true;
    }
};
// The console lookup delegates to the next virtual overload. Only accept
// one such contract on this manager after the verified sink entry.
template<class Lookup>
size_t ConsoleLookupSlot(std::span<const uintptr_t> table, uintptr_t sink, Lookup delegates_to) {
    if (!sink) return 0;
    bool seen = false;
    size_t result = 0;
    for (size_t i = 0; i + 1 < table.size() && table[i]; ++i) {
        if (table[i] == sink) {
            if (seen) return 0;
            seen = true;
        } else if (seen && table[i+1] && delegates_to(table[i]) == (i+1)*sizeof(uintptr_t)) {
            if (result) return 0;
            result = i*sizeof(uintptr_t);
        }
    }
    return result;
}
struct Bindings {
    Range code, data;
    uintptr_t tls_index = 0, sinks = 0, predicate = 0, release_string = 0;
    uintptr_t get_opacity = 0, set_opacity = 0, visibility = 0;
    uintptr_t hover = 0, focus = 0, descendants = 0;
    uintptr_t paint_geometry = 0;
    std::vector<uintptr_t> navigation, in_fight, ignore_dither;
    uint8_t dither_reason = 0;
    uintptr_t lua_hover = 0, lua_keyboard = 0, lua_capture = 0;

    // Unwind entries delimit compiler-generated function fragments. Only use
    // unique candidates, then check their actual instructions before use.
    void Functions(uintptr_t base, std::span<const RUNTIME_FUNCTION> entries) {
        const auto length = [&](size_t i) { return entries[i].EndAddress - entries[i].BeginAddress; };
        unsigned predicates = 0, releases = 0, callbacks = 0;
        for (size_t i = 3; i + 1 < entries.size(); ++i) {
            const auto address = base + entries[i].BeginAddress;
            if (!code.Contains(address, length(i))) continue;
            if (length(i) == 0x40 && length(i-1) == 0x68 && length(i+1) == 0x53)
                predicate = ++predicates == 1 ? address : 0;
            if (length(i) == 0x34 && length(i-3) == 0x12 && length(i-2) == 0x3f && length(i-1) == 1 && length(i+1) == 0x55)
                release_string = ++releases == 1 ? address : 0;
            if (length(i) == 0x12 && length(i-2) == 0x1d && length(i-1) == 0x1d && length(i+1) == 0x47)
                sinks = ++callbacks == 1 ? address : 0;
        }
    }

    // UWidget and UINavigationManager registrations are pairs of name and
    // function pointers. Identify the owner by neighboring registrations.
    template<class Check>
    void Registrations(std::span<const uintptr_t> words, Check check, std::span<const RUNTIME_FUNCTION> functions = {}, uintptr_t base = 0) {
        const auto named = [&](size_t i, std::string_view name) {
            return i < words.size() && words.size()-i >= 2 && data.Contains(words[i], name.size()+1)
                && words[i]-data.begin + name.size()+1 <= words.size_bytes()
                && std::memcmp(reinterpret_cast<const char*>(words.data()) + (words[i]-data.begin),
                               name.data(), name.size()+1) == 0;
        };
        unsigned widgets = 0, lua = 0, tables = 0;
        navigation.clear(); in_fight.clear(); ignore_dither.clear();
        dither_reason = 0;
        uintptr_t callback = 0;
        for (size_t i = 0; i + 3 < words.size(); ++i) {
            // The console manager shares one implementation across three
            // alternating overloads. Its sink dispatch is independent of Find.
            if (i + 20 < words.size() && code.Contains(words[i+10]) && code.Contains(words[i+15])
                && words[i+15] == words[i+17] && words[i+17] == words[i+19]
                && words[i+14] != words[i+15] && words[i+16] != words[i+18]
                && code.Contains(words[i+14]) && code.Contains(words[i+16]) && code.Contains(words[i+18])
                && check(words[i+10]))
                callback = ++tables == 1 ? words[i+10] : 0;
            if (!data.Contains(words[i])) continue;
            // Keep the camera override independent of dialogue and homestead.
            if (words[i+1] && words[i+1] <= 255 && !(words[i+1] & (words[i+1]-1))
                && named(i, "ECameraIgnoreDitherReason::CameraDebugger"))
                dither_reason = static_cast<uint8_t>(words[i+1]);
            if (!code.Contains(words[i+1]) && words[i+1]) continue;
            const auto nearby = [&](std::string_view name) {
                for (size_t distance = 2; distance <= 32; distance += 2) {
                    if ((i >= distance && named(i-distance, name)) || named(i+distance, name)) return true;
                }
                return false;
            };
            const bool fight = named(i, "IsInFight") && nearby("IsRoleManagerFsmActivated") && nearby("IsRoleManagerReady");
            const bool focus_widget = named(i, "GetCurrentFocusWidget") && nearby("HandleVirtualCursorBeforeTravel");
            const bool dither = named(i, "SetIgnoreDither") && nearby("ResetStrafeCameraOnVehicle")
                && nearby("StopStateEntryPointModify");
            if (code.Contains(words[i+1]) && (fight || focus_widget || dither)) {
                // Constructors and exec methods can share names. Keep the
                // candidates until their return contracts can be checked.
                const auto rva = words[i+1] - base;
                const auto it = std::lower_bound(functions.begin(), functions.end(), rva,
                    [](const auto& entry, uintptr_t key) { return entry.BeginAddress < key; });
                if (it != functions.end() && it->BeginAddress == rva && it->EndAddress > rva)
                    (dither ? ignore_dither : fight ? in_fight : navigation).push_back(words[i+1]);
            }
            const bool native = named(i, "IsInViewport") && nearby("IsRendered") && nearby("IsVisible")
                && nearby("K2_AddFieldValueChangedDelegate") && nearby("RemoveFromParent")
                && !nearby("OnPointerEvent__DelegateSignature") && !nearby("OnReply__DelegateSignature");
            const bool script = named(i, "IsVisible") && nearby("GetRenderOpacity") && nearby("ForceVolatile")
                && !nearby("K2_AddFieldValueChangedDelegate");
            if (!native && !script) continue;
            const bool unique = native ? ++widgets == 1 : ++lua == 1;
            const auto method = [&](std::string_view name) -> uintptr_t {
                if (!unique) return 0;
                uintptr_t result = 0;
                for (int j = -1; j <= 1; j += 2) {
                    for (int k = j; k >= -64 && k <= 64; k += j) {
                        const auto index = i + k*2;
                        if (index >= words.size()-1 || !data.Contains(words[index])) break;
                        if (!code.Contains(words[index+1])) continue;
                        if (named(index, name)) {
                            if (result) return 0;
                            result = words[index+1];
                        }
                    }
                }
                return result;
            };
            if (native) {
                paint_geometry = method("GetPaintSpaceGeometry");
                get_opacity = method("GetRenderOpacity"); set_opacity = method("SetRenderOpacity");
                visibility = method("SetVisibility"); hover = method("IsHovered");
                focus = method("HasAnyUserFocus"); descendants = method("HasFocusedDescendants");
            } else {
                lua_hover = method("IsHovered"); lua_keyboard = method("HasKeyboardFocus"); lua_capture = method("HasMouseCapture");
            }
        }
        if (tables) sinks = callback;
    }
};

template<class Reader, class Check>
Bindings Discover(uintptr_t image, Reader read, Check check) {
    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS64 nt{};
    if (!read(image, &dos, sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew < 0 || dos.e_lfanew > 0x1000
        || !read(image + dos.e_lfanew, &nt, sizeof(nt)) || nt.Signature != IMAGE_NT_SIGNATURE
        || nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC || nt.FileHeader.NumberOfSections > 64) return {};
    Bindings result;
    const Range module{image, image + nt.OptionalHeader.SizeOfImage};
    const auto sections = image + dos.e_lfanew + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) + nt.FileHeader.SizeOfOptionalHeader;
    for (unsigned i = 0; i < nt.FileHeader.NumberOfSections; ++i) {
        IMAGE_SECTION_HEADER section{};
        if (!read(sections + i*sizeof(section), &section, sizeof(section))) return {};
        const auto address = image + section.VirtualAddress;
        const auto size = section.Misc.VirtualSize;
        if (!module.Contains(address, size) || !(section.Characteristics & IMAGE_SCN_MEM_READ)
            || (section.Characteristics & IMAGE_SCN_MEM_WRITE)) continue;
        auto& range = (section.Characteristics & IMAGE_SCN_MEM_EXECUTE) ? result.code : result.data;
        if (size > range.end-range.begin) range = {address, address+size};
    }
    const auto tls = nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_TLS];
    IMAGE_TLS_DIRECTORY64 directory{};
    if (module.Contains(image + tls.VirtualAddress, sizeof(directory))
        && read(image + tls.VirtualAddress, &directory, sizeof(directory)) && module.Contains(directory.AddressOfIndex, sizeof(DWORD)))
        result.tls_index = directory.AddressOfIndex;
    std::vector<RUNTIME_FUNCTION> entries;
    const auto exceptions = nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
    if (exceptions.Size && exceptions.Size <= 32*1024*1024 && exceptions.Size % sizeof(RUNTIME_FUNCTION) == 0
        && module.Contains(image + exceptions.VirtualAddress, exceptions.Size)) {
        entries.resize(exceptions.Size/sizeof(RUNTIME_FUNCTION));
        if (read(image + exceptions.VirtualAddress, entries.data(), exceptions.Size)) result.Functions(image, entries);
        else entries.clear();
    }
    const auto size = result.data.end - result.data.begin;
    if (size && size <= 128*1024*1024) {
        std::vector<uintptr_t> words(size/sizeof(uintptr_t));
        if (read(result.data.begin, words.data(), words.size()*sizeof(uintptr_t))) result.Registrations(words, check, entries, image);
    }
    return result;
}
}
