// SPDX-License-Identifier: MIT
#pragma once
#include "ui_native.hpp"
#include "widget_bool_call.hpp"

namespace silverpalace::ui_widgets {
// The named UWidget registration table supplies the zero-argument bool wrappers.
// Resolve their this-only native call, never call a guessed UObject vtable slot
// or synthesize an FFrame. Re-resolve on each supported executable launch.
class BoolGetter {
public:
    bool ResolveLua(uintptr_t registration, const char* name, uintptr_t wrapper_rva) {
        std::array<uintptr_t, 2> pair{};
        std::array<char, 64> text{};
        std::array<unsigned char, 160> code{};
        if (!console::Read(console::image + registration, pair.data(), sizeof(pair)) || pair[1] != console::image + wrapper_rva
            || !console::Read(pair[0], text.data(), std::strlen(name) + 1) || std::strcmp(text.data(), name)
            || !console::Read(pair[1], code.data(), code.size())) return false;
        const auto call = FindLuaBoolCall(code, pair[1], console::image);
        if (!call) return false;
        address_ = call->address; slot_ = call->slot; ready_ = true;
        return true;
    }
    bool Resolve(uintptr_t registration, const char* name, uintptr_t wrapper_rva) {
        ready_ = false; address_ = 0; slot_ = 0;
        std::array<uintptr_t, 2> pair{};
        std::array<char, 64> text{};
        std::array<unsigned char, 512> code{};
        if (!console::Read(console::image + registration, pair.data(), sizeof(pair)) || pair[1] != console::image + wrapper_rva
            || !console::Read(pair[0], text.data(), std::strlen(name) + 1) || std::strcmp(text.data(), name)) return false;
        IMAGE_DOS_HEADER dos{}; IMAGE_NT_HEADERS64 nt{};
        if (!console::Read(console::image, &dos, sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE
            || dos.e_lfanew < 0 || dos.e_lfanew > 0x1000
            || !console::Read(console::image + dos.e_lfanew, &nt, sizeof(nt))) return false;
        const auto directory = nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
        size_t low = 0, high = directory.Size / sizeof(RUNTIME_FUNCTION), size = 0;
        while (low < high) {
            const auto middle = low + (high - low) / 2;
            RUNTIME_FUNCTION entry{};
            if (!console::Read(console::image + directory.VirtualAddress + middle * sizeof(entry), &entry, sizeof(entry))) return false;
            if (entry.BeginAddress < wrapper_rva) low = middle + 1;
            else if (entry.BeginAddress > wrapper_rva) high = middle;
            else { size = entry.EndAddress - entry.BeginAddress; break; }
        }
        if (!size || size > code.size() || !console::Read(pair[1], code.data(), size)) return false;
        const auto call = FindBoolCall(std::span(code.data(), size), pair[1]);
        ready_ = call && (call->slot || (call->address > console::image + 0x1000 && call->address < console::image + 0x915726c));
        if (ready_) { address_ = call->address; slot_ = call->slot; }
        return ready_;
    }
    bool Ready() const { return ready_; }
    bool Read(uintptr_t widget) const {
        if (!ready_) return false;
        const auto method = slot_ ? console::Slot(widget, slot_) : address_;
        return method && reinterpret_cast<bool (*)(uintptr_t)>(method)(widget);
    }
private:
    uintptr_t address_ = 0;
    uint32_t slot_ = 0;
    bool ready_ = false;
};
struct Input {
    BoolGetter hovered, focused, descendants, keyboard;
    bool attempted = false;
    void Resolve() {
        attempted = true;
        if (!hovered.Ready()) hovered.Resolve(0x9962970, "IsHovered", 0x370a300);
        if (!hovered.Ready()) hovered.ResolveLua(0xacbeff0, "IsHovered", 0x6756850);
        if (!focused.Ready()) focused.Resolve(0x99628f0, "HasAnyUserFocus", 0x3709840);
        if (!descendants.Ready()) descendants.Resolve(0x9962900, "HasFocusedDescendants", 0x3709a50);
        if (!keyboard.Ready()) keyboard.ResolveLua(0xacbf000, "HasKeyboardFocus", 0x6756940);
    }
    bool HoverReady() const { return hovered.Ready(); }
    bool FocusReady() const { return (focused.Ready() && descendants.Ready()) || keyboard.Ready(); }
    bool Focus(uintptr_t widget) const {
        return (focused.Ready() ? focused.Read(widget) : keyboard.Read(widget))
            || (descendants.Ready() && descendants.Read(widget));
    }
};

class NavigationInput {
public:
    bool Resolve() {
        std::array<uintptr_t, 2> pair{}; std::array<char, 32> name{};
        // UINavigationManager::execGetCurrentFocusWidget advances an empty
        // FFrame, leaves this in RCX, calls its native getter and stores RAX to
        // the UObject return parameter. Verified in the running client.
        ready_ = console::Read(console::image + 0xa2b6dc0, pair.data(), sizeof(pair))
            && pair[1] == console::image + 0x5160970
            && console::Read(pair[0], name.data(), sizeof("GetCurrentFocusWidget"))
            && !std::strcmp(name.data(), "GetCurrentFocusWidget")
            && console::Matches(pair[1], {0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x42,0x20,0x45,0x33,0xc9,
                0x48,0x85,0xc0,0x49,0x8b,0xd8,0x41,0x0f,0x95,0xc1,0x4c,0x03,0xc8,0x4c,0x89,0x4a,0x20,
                0xe8,0x7d,0x85,0x02,0,0x48,0x89,0x03,0x48,0x83,0xc4,0x20,0x5b,0xc3});
        return ready_;
    }
    bool Ready() const { return ready_; }
    uintptr_t Read(uintptr_t manager) const {
        return ready_ ? reinterpret_cast<uintptr_t (*)(uintptr_t)>(console::image + 0x5188f10)(manager) : 0;
    }
private:
    bool ready_ = false;
};
}
