// SPDX-License-Identifier: MIT
#pragma once
#include "method.hpp"
#include "target.hpp"

namespace silverpalace::ui_hide {
class NativeTarget : public Target {
public:
    explicit NativeTarget(const ui_capture::RootBinding& binding) : Target(engine::Read, binding), binding_(binding) {}
    explicit NativeTarget(const ui_capture::WidgetBinding& binding) : Target(engine::Read, binding), binding_(binding.root) {
        binding_.widget = binding.widget; binding_.widget_header = binding.header;
    }
    const char* error = "UI setter bindings unavailable";
    const char* opacity_status = "unavailable";
    const char* visibility_status = "unavailable";
    std::string BindingStatus() const {
        return std::string("visibility=") + visibility_status + " opacity=" + opacity_status;
    }
    // Never discard a working setter or change its identity while restoring
    // an override. Probe again only for partial targets.
    bool RefreshMissing() {
        if (visibility_setter_ && setter_) return false;
        auto candidate = *this;
        if (!candidate.Prepare() || !candidate.visibility_setter_ || !candidate.setter_
            || (visibility_setter_ && candidate.visibility_setter_ != visibility_setter_)
            || (setter_ && candidate.setter_ != setter_)) {
            if (!visibility_setter_) visibility_status = candidate.visibility_status;
            if (!setter_) opacity_status = candidate.opacity_status;
            return false;
        }
        *this = std::move(candidate);
        return true;
    }
    bool Prepare() {
        // A zero serial means no weak reference has been assigned yet. Plain
        // panels/images still have a live object slot and an owned widget-tree
        // path, both revalidated by Target; do not reject those visual targets.
        if (!OwnsRoot()) { error = "Widget owner unavailable"; return false; }
        const auto& api = engine::bindings;
        // Target::Read already reads the reflected UWidget.RenderOpacity.
        // A missing Slate getter must not invalidate an independent setter.
        WidgetMethod method;
        getter_ = method.Load(api.get_opacity) ? method.Unique([&](size_t i, const hde64s& op) -> uintptr_t {
            const auto target = method.Direct(i, op);
            return target && engine::Matches(target, {0x40,0x53,0x48,0x83,0xec,0x40,0x48,0x8d,0x54,0x24,0x20,0x0f,0x29,0x74,0x24,0x30})
                ? target : 0;
        }) : 0;
        const bool wrapper = method.Load(api.set_opacity);
        bool has_candidate = false;
        setter_ = wrapper ? method.OpacitySetter([&](uintptr_t target) {
            has_candidate = true;
            return OpacitySetterMatches(target);
        }) : 0;
        if (!setter_) getter_ = 0;
        opacity_status = !api.set_opacity ? "setter registration missing" : !wrapper ? "setter wrapper unreadable"
            : !has_candidate ? "setter call unavailable" : !setter_ ? "setter field validation failed or ambiguous"
            : getter_ ? "resolved (native and reflected readback)" : "resolved (reflected readback)";
        visibility_slot_ = method.Load(api.visibility) ? method.VisibilitySlot() : 0;
        visibility_setter_ = visibility_slot_ ? engine::Slot(Address(), visibility_slot_) : 0;
        visibility_status = !api.visibility ? "registration missing" : !visibility_slot_ ? "wrapper validation failed"
            : visibility_setter_ ? "resolved" : "virtual method unavailable";
        if (!visibility_setter_ && !setter_) return false;
        prepared_ = true;
        State state{};
        if (Read(&state) != Access::Live) {
            prepared_ = false;
            if (getter_) opacity_status = "live readback unavailable";
            return false;
        }
        return true;
    }
    bool HasOpacity() const { return setter_ != 0; }
    uintptr_t VisibilitySetter() const { return visibility_setter_; }
    Access Read(State* state) {
        const auto access = Target::Read(state);
        if (access != Access::Live) return access;
        if (!prepared_) return Access::Unreadable;
        if (!std::isfinite(state->opacity) || state->opacity < 0.f || state->opacity > 1.f) {
            error = "Reflected opacity outside supported range"; return Access::Unreadable;
        }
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
        if (!prepared_ || !setter_ || Target::Read(&state) != Access::Live || !OpacitySetterMatches(setter_)) return false;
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
    bool OpacitySetterMatches(uintptr_t setter) const {
        WidgetMethod body;
        body.address = setter;
        body.size = 64;
        return engine::bindings.code.Contains(setter, body.size) && engine::Read(setter, body.bytes.data(), body.size)
            && body.StoresOpacity(binding_.opacity_offset);
    }
};
}
