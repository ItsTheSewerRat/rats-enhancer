// SPDX-License-Identifier: MIT
#pragma once
#include "../cvars/console.hpp"
#include "target.hpp"

namespace silverpalace::ui_hide {
class NativeTarget : public Target {
public:
    explicit NativeTarget(const ui_capture::RootBinding& binding) : Target(console::Read, binding), binding_(binding) {}
    explicit NativeTarget(const ui_capture::WidgetBinding& binding) : Target(console::Read, binding), binding_(binding.root) {
        binding_.widget = binding.widget; binding_.widget_header = binding.header;
    }
    const char* error = "UI setter bindings unavailable";
    bool Prepare() {
        // These contracts were followed from named UWidget reflection and Lua
        // wrappers in the same hash-verified executable as the CVar interface.
        // A zero serial means no weak reference has been assigned yet. Plain
        // panels/images still have a live object slot and an owned widget-tree
        // path, both revalidated by Target; do not reject those visual targets.
        if (binding_.case_names || binding_.main_widget_offset != 0x68
            || binding_.visibility_offset != 0xef || binding_.opacity_offset != 0xf0) {
            error = "UI property layout differs from the verified setter layout"; return false;
        }
        if (!console::Matches(console::image + 0x3712ecc, {0x48,0x8b,0xcf,0xe8,0x9c,0x57,0xfe,0xff})
            || !console::Matches(console::image + 0x6756683, {0x48,0x8b,0xcb,0xf2,0x0f,0x5a,0xc8,0xe8,0xe1,0x1f,0xfa,0xfc})
            || !console::Matches(console::image + 0x3716508, {0x48,0x8b,0xcf,0x48,0x8b,0x07,0xff,0x90,0xc8,0x02,0,0})
            || !console::Matches(console::image + 0x67553f9, {0x4c,0x8b,0x03,0x0f,0xb6,0xd0,0x48,0x8b,0xcb,0x41,0xff,0x90,0xc8,0x02,0,0})
            || !console::Matches(console::image + 0x3708f8e, {0xe8,0x5d,0x28,0xfd,0xff})
            || !console::Matches(console::image + 0x36db7f0, {0x40,0x53,0x48,0x83,0xec,0x40,0x48,0x8d,0x54,0x24,0x20,0x0f,0x29,0x74,0x24,0x30})
            || !OpacitySetterMatches()) {
            error = "Named UI setter/getter code did not match"; return false;
        }
        visibility_setter_ = console::Slot(Address(), 0x2c8);
        if (!visibility_setter_ || !OwnsRoot()) { error = "Live main-widget visibility slot unavailable"; return false; }
        prepared_ = true;
        State state{};
        if (Read(&state) != Access::Live) { prepared_ = false; return false; }
        return true;
    }
    uintptr_t VisibilitySetter() const { return visibility_setter_; }
    Access Read(State* state) {
        const auto access = Target::Read(state);
        if (access != Access::Live) return access;
        if (!prepared_) return Access::Unreadable;
        // The native getter reads Slate opacity when Slate exists, falling back
        // to the UObject field otherwise. Require agreement before taking ownership.
        const auto opacity = reinterpret_cast<float (*)(uintptr_t)>(console::image + 0x36db7f0)(Address());
        if (!std::isfinite(opacity) || opacity != state->opacity) {
            error = "UObject and native opacity readback differ"; return Access::Unreadable;
        }
        return Access::Live;
    }
    bool SetOpacity(float value) {
        State state{};
        if (!prepared_ || Target::Read(&state) != Access::Live || !OpacitySetterMatches()) return false;
        reinterpret_cast<void (*)(uintptr_t, float)>(console::image + 0x36f8670)(Address(), value);
        return true;
    }
    bool SetVisibility(uint8_t value) {
        State state{};
        if (!prepared_ || value > 4 || Target::Read(&state) != Access::Live
            || console::Slot(Address(), 0x2c8) != visibility_setter_) return false;
        reinterpret_cast<void (*)(uintptr_t, uint8_t)>(visibility_setter_)(Address(), value);
        return true;
    }
private:
    ui_capture::RootBinding binding_;
    uintptr_t visibility_setter_ = 0;
    bool prepared_ = false;
    static bool OpacitySetterMatches() {
        // UWidget::SetRenderOpacity(this, float in XMM1), including its UObject
        // store and call that obtains the Slate widget. No property writes here.
        return console::Matches(console::image + 0x36f8670,
            {0x48,0x83,0xec,0x48,0x0f,0x29,0x74,0x24,0x30,0x48,0x8d,0x54,0x24,0x20,0x0f,0x28,0xf1,
             0xf3,0x0f,0x11,0xb1,0xf0,0,0,0,0xe8,0x12,0xfa,0xfd,0xff});
    }
};
}
