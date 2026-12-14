// SPDX-License-Identifier: MIT
#pragma once
#include "../engine.hpp"
#include "target.hpp"

namespace silverpalace::ui_hide {
class NativeTarget : public Target {
public:
    explicit NativeTarget(const ui_capture::RootBinding& binding) : Target(engine::Read, binding), binding_(binding) {}
    explicit NativeTarget(const ui_capture::WidgetBinding& binding) : Target(engine::Read, binding), binding_(binding.root) {
        binding_.widget = binding.widget; binding_.widget_header = binding.header;
    }
    const char* error = "UI setter bindings unavailable";
    bool Prepare() {
        // A zero serial means no weak reference has been assigned yet. Plain
        // panels/images still have a live object slot and an owned widget-tree
        // path, both revalidated by Target; do not reject those visual targets.
        if (!OwnsRoot()) { error = "Widget owner unavailable"; return false; }
        const auto& api = engine::bindings;
        getter_ = engine::DirectCall(api.get_opacity + 0x1e);
        setter_ = engine::DirectCall(api.set_opacity + 0x6f);
        if (!getter_ || !setter_ || !engine::Matches(api.set_opacity + 0x6c, {0x48,0x8b,0xcf})
            || !engine::Matches(getter_, {0x40,0x53,0x48,0x83,0xec,0x40,0x48,0x8d,0x54,0x24,0x20,0x0f,0x29,0x74,0x24,0x30})
            || !OpacitySetterMatches()) getter_ = setter_ = 0;
        // The named exec wrapper supplies the virtual dispatch slot.
        if (engine::Matches(api.visibility + 0x68, {0x48,0x8b,0xcf,0x48,0x8b,0x07,0xff,0x90})
            && engine::Read(api.visibility + 0x70, &visibility_slot_, sizeof(visibility_slot_))
            && visibility_slot_ >= 0x100 && visibility_slot_ <= 0x800 && visibility_slot_ % sizeof(uintptr_t) == 0)
            visibility_setter_ = engine::Slot(Address(), visibility_slot_);
        if (!visibility_setter_ && !setter_) return false;
        prepared_ = true;
        State state{};
        if (Read(&state) != Access::Live) { prepared_ = false; return false; }
        return true;
    }
    bool HasOpacity() const { return setter_ != 0; }
    uintptr_t VisibilitySetter() const { return visibility_setter_; }
    Access Read(State* state) {
        const auto access = Target::Read(state);
        if (access != Access::Live) return access;
        if (!prepared_) return Access::Unreadable;
        if (!getter_) return Access::Live;
        // The native getter reads Slate opacity when Slate exists, falling back
        // to the UObject field otherwise. Require agreement before taking ownership.
        const auto opacity = reinterpret_cast<float (*)(uintptr_t)>(getter_)(Address());
        if (!std::isfinite(opacity) || opacity != state->opacity) {
            error = "UObject and native opacity readback differ"; return Access::Unreadable;
        }
        return Access::Live;
    }
    bool SetOpacity(float value) {
        State state{};
        if (!prepared_ || !setter_ || Target::Read(&state) != Access::Live || !OpacitySetterMatches()) return false;
        reinterpret_cast<void (*)(uintptr_t, float)>(setter_)(Address(), value);
        return true;
    }
    bool SetVisibility(uint8_t value) {
        State state{};
        if (!prepared_ || !visibility_setter_ || value > 4 || Target::Read(&state) != Access::Live
            || engine::Slot(Address(), visibility_slot_) != visibility_setter_) return false;
        reinterpret_cast<void (*)(uintptr_t, uint8_t)>(visibility_setter_)(Address(), value);
        return true;
    }
private:
    ui_capture::RootBinding binding_;
    uint32_t visibility_slot_ = 0;
    uintptr_t visibility_setter_ = 0;
    bool prepared_ = false;
    uintptr_t getter_ = 0, setter_ = 0;
    bool OpacityOffsetMatches() const {
        int32_t offset = 0;
        return engine::Read(setter_ + 21, &offset, sizeof(offset)) && offset == binding_.opacity_offset;
    }
    bool OpacitySetterMatches() const {
        // UWidget::SetRenderOpacity(this, float in XMM1), including its UObject
        // store and call that obtains the Slate widget. No property writes here.
        return engine::Matches(setter_,
            {0x48,0x83,0xec,0x48,0x0f,0x29,0x74,0x24,0x30,0x48,0x8d,0x54,0x24,0x20,0x0f,0x28,0xf1,
             0xf3,0x0f,0x11,0xb1}) && engine::DirectCall(setter_ + 25) && OpacityOffsetMatches();
    }
};
}
