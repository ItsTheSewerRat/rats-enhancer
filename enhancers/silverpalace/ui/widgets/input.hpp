// SPDX-License-Identifier: MIT
#pragma once
#include "../native.hpp"
#include "bool_call.hpp"
#include "geometry.hpp"

namespace silverpalace::ui_widgets {
// The named UWidget registration table supplies the zero-argument bool wrappers.
// Resolve their this-only native call, never call a guessed UObject vtable slot
// or synthesize an FFrame. Re-resolve on each supported executable launch.
class BoolGetter {
public:
    bool ResolveLua(uintptr_t wrapper, uintptr_t peer) {
        ui_hide::WidgetMethod code, other;
        if (!code.Load(wrapper) || !other.Load(peer)) return false;
        const auto& code_range = engine::bindings.code;
        const auto call = FindLuaBoolCall(std::span(code.bytes.data(), code.size), wrapper,
            std::span(other.bytes.data(), other.size), peer, code_range.begin, code_range.end);
        if (!call) return false;
        address_ = call->address; slot_ = call->slot; ready_ = true;
        return true;
    }
    bool Resolve(uintptr_t wrapper) {
        ui_hide::WidgetMethod method;
        if (!method.Load(wrapper)) return false;
        const auto call = FindBoolCall(std::span(method.bytes.data(), method.size), wrapper);
        ready_ = call && (call->slot || engine::bindings.code.Contains(call->address));
        if (ready_) { address_ = call->address; slot_ = call->slot; }
        return ready_;
    }
    bool Ready() const { return ready_; }
    bool Read(uintptr_t widget) const {
        if (!ready_) return false;
        const auto method = slot_ ? engine::Slot(widget, slot_, true) : address_;
        return method && reinterpret_cast<bool (*)(uintptr_t)>(method)(widget);
    }
private:
    uintptr_t address_ = 0;
    uint32_t slot_ = 0;
    bool ready_ = false;
};
// Passive UMG widgets can be hit-test invisible. Read their painted bounds
// without changing hit testing or retaining a Slate pointer between frames.
struct PaintBounds {
    uint32_t cached = 0, geometry = 0;
    bool Resolve() {
        const auto wrapper = engine::bindings.paint_geometry;
        ui_hide::WidgetMethod method;
        if (!method.Load(wrapper)) return false;
        const auto widget = method.Unique([&](size_t i, const hde64s& op) -> uintptr_t {
            if (i < 5 || !method.At(i-5, {0x48,0x8d,0x54,0x24,0x20})) return 0;
            const auto target = method.Direct(i, op);
            return target && engine::Matches(target, {0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x83,0xb9}) ? target : 0;
        });
        const auto paint = method.Unique([&](size_t i, const hde64s& op) -> uintptr_t {
            const auto target = method.Direct(i, op);
            return target && engine::Matches(target, {0x48,0x8d,0x81}) && engine::Matches(target+7, {0xc3}) ? target : 0;
        });
        uint32_t slot = 0, offset = 0;
        if (!widget || !paint || !engine::Read(widget + 9, &slot, sizeof(slot)) || slot < 40 || slot > 4096 || slot % 8
            || !engine::Read(paint + 3, &offset, sizeof(offset)) || offset < 8 || offset > 4096 || offset % 4) return false;
        cached = slot;
        geometry = offset;
        return true;
    }
    bool Contains(uintptr_t address, const POINT& point) const {
        uintptr_t weak[2]{};
        int32_t references = 0;
        PaintGeometry bounds{};
        return cached && engine::Read(address + cached, weak, sizeof(weak))
            && ui_capture::Pointer(weak[0]) && ui_capture::Pointer(weak[1])
            && engine::Read(weak[1] + 8, &references, sizeof(references)) && references > 0
            && engine::Read(weak[0] + geometry, &bounds, sizeof(bounds))
            && bounds.Contains(static_cast<float>(point.x), static_cast<float>(point.y));
    }
};
struct Input {
    PaintBounds bounds;
    BoolGetter hovered, focused, descendants, keyboard;
    bool attempted = false;
    void Resolve() {
        attempted = true;
        const auto& api = engine::bindings;
        if (!bounds.cached) bounds.Resolve();
        if (!hovered.Ready()) hovered.Resolve(api.hover);
        if (!hovered.Ready() && !hovered.ResolveLua(api.lua_hover, api.lua_keyboard)) hovered.ResolveLua(api.lua_hover, api.lua_capture);
        if (!focused.Ready()) focused.Resolve(api.focus);
        if (!descendants.Ready()) descendants.Resolve(api.descendants);
        if (!keyboard.Ready() && !keyboard.ResolveLua(api.lua_keyboard, api.lua_hover)) keyboard.ResolveLua(api.lua_keyboard, api.lua_capture);
    }
    bool HoverReady() const { return hovered.Ready() || bounds.cached; }
    bool FocusReady() const { return (focused.Ready() && descendants.Ready()) || keyboard.Ready(); }
    bool Focus(uintptr_t widget) const {
        return (focused.Ready() ? focused.Read(widget) : keyboard.Read(widget))
            || (descendants.Ready() && descendants.Read(widget));
    }
};

// Both zero-argument exec wrappers advance the FFrame and pass this to a
// direct native getter. Distinguish the pointer and bool return conventions.
inline uintptr_t NativeGetter(std::span<const uintptr_t> wrappers, bool boolean) {
    uintptr_t result = 0;
    ui_hide::WidgetMethod method;
    for (auto wrapper : wrappers) {
        if (!method.Load(wrapper)) continue;
        const auto getter = method.Getter(boolean);
        if (!getter) continue;
        if (result && result != getter) return 0;
        result = getter;
    }
    return result;
}
class NavigationInput {
public:
    bool Resolve() {
        getter_ = NativeGetter(engine::bindings.navigation, false);
        ready_ = getter_ != 0;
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
