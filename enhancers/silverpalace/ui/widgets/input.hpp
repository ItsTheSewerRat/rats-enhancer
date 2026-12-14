// SPDX-License-Identifier: MIT
#pragma once
#include "../native.hpp"
#include "bool_call.hpp"

namespace silverpalace::ui_widgets {
// The named UWidget registration table supplies the zero-argument bool wrappers.
// Resolve their this-only native call, never call a guessed UObject vtable slot
// or synthesize an FFrame. Re-resolve on each supported executable launch.
class BoolGetter {
public:
    bool ResolveLua(uintptr_t wrapper, uintptr_t peer) {
        std::array<unsigned char, 160> code{}, other{};
        if (!wrapper || !peer || !engine::Read(wrapper, code.data(), code.size())
            || !engine::Read(peer, other.data(), other.size())) return false;
        const auto& code_range = engine::bindings.code;
        const auto call = FindLuaBoolCall(code, wrapper, other, peer, code_range.begin, code_range.end);
        if (!call) return false;
        address_ = call->address; slot_ = call->slot; ready_ = true;
        return true;
    }
    bool Resolve(uintptr_t wrapper) {
        if (!wrapper) return false;
        const auto wrapper_rva = wrapper - engine::image;
        std::array<unsigned char, 512> code{};
        IMAGE_DOS_HEADER dos{}; IMAGE_NT_HEADERS64 nt{};
        if (!engine::Read(engine::image, &dos, sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE
            || dos.e_lfanew < 0 || dos.e_lfanew > 0x1000
            || !engine::Read(engine::image + dos.e_lfanew, &nt, sizeof(nt))) return false;
        const auto directory = nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
        size_t low = 0, high = directory.Size / sizeof(RUNTIME_FUNCTION), size = 0;
        while (low < high) {
            const auto middle = low + (high - low) / 2;
            RUNTIME_FUNCTION entry{};
            if (!engine::Read(engine::image + directory.VirtualAddress + middle * sizeof(entry), &entry, sizeof(entry))) return false;
            if (entry.BeginAddress < wrapper_rva) low = middle + 1;
            else if (entry.BeginAddress > wrapper_rva) high = middle;
            else { size = entry.EndAddress - entry.BeginAddress; break; }
        }
        if (!size || size > code.size() || !engine::Read(wrapper, code.data(), size)) return false;
        const auto call = FindBoolCall(std::span(code.data(), size), wrapper);
        ready_ = call && (call->slot || engine::bindings.code.Contains(call->address));
        if (ready_) { address_ = call->address; slot_ = call->slot; }
        return ready_;
    }
    bool Ready() const { return ready_; }
    bool Read(uintptr_t widget) const {
        if (!ready_) return false;
        const auto method = slot_ ? engine::Slot(widget, slot_) : address_;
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
        const auto& api = engine::bindings;
        if (!hovered.Ready()) hovered.Resolve(api.hover);
        if (!hovered.Ready() && !hovered.ResolveLua(api.lua_hover, api.lua_keyboard)) hovered.ResolveLua(api.lua_hover, api.lua_capture);
        if (!focused.Ready()) focused.Resolve(api.focus);
        if (!descendants.Ready()) descendants.Resolve(api.descendants);
        if (!keyboard.Ready() && !keyboard.ResolveLua(api.lua_keyboard, api.lua_hover)) keyboard.ResolveLua(api.lua_keyboard, api.lua_capture);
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
        const auto wrapper = engine::bindings.navigation;
        getter_ = engine::DirectCall(wrapper + 30);
        ready_ = getter_ && engine::Matches(wrapper, {0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x42,0x20,0x45,0x33,0xc9,
                0x48,0x85,0xc0,0x49,0x8b,0xd8,0x41,0x0f,0x95,0xc1,0x4c,0x03,0xc8,0x4c,0x89,0x4a,0x20})
            && engine::Matches(wrapper+35, {0x48,0x89,0x03,0x48,0x83,0xc4,0x20,0x5b,0xc3});
        return ready_;
    }
    bool Ready() const { return ready_; }
    uintptr_t Read(uintptr_t manager) const {
        return ready_ ? reinterpret_cast<uintptr_t (*)(uintptr_t)>(getter_)(manager) : 0;
    }
private:
    uintptr_t getter_ = 0;
    bool ready_ = false;
};
}
