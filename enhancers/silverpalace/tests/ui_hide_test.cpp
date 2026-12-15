// SPDX-License-Identifier: MIT
#include "../ui/hide.hpp"
#include <cassert>
#include <iostream>
#include <limits>
namespace ui = silverpalace::ui_hide;
struct Widget {
    ui::State state{4, 0.625f};
    ui::Access access = ui::Access::Live;
    bool owner = true, reject_opacity = false, reject_visibility = false, fail_read_after_opacity = false;
    unsigned writes = 0;
    bool OwnsRoot() const { return owner && access == ui::Access::Live; }
    ui::Access Read(ui::State* output) { if (access == ui::Access::Live) *output = state; return access; }
    bool SetOpacity(float value) {
        ++writes; if (reject_opacity || access != ui::Access::Live) return false;
        state.opacity = value;
        if (fail_read_after_opacity) { fail_read_after_opacity = false; access = ui::Access::Unreadable; }
        return true;
    }
    bool SetVisibility(uint8_t value) { ++writes; if (reject_visibility || access != ui::Access::Live) return false; state.visibility = value; return true; }
};
int main() {
    for (bool visibility : {false, true}) {
        Widget widget; ui::Override test;
        widget.reject_opacity = visibility;
        widget.reject_visibility = !visibility;
        assert(!test.Begin(&widget, false, false) && !test.started && !widget.writes);
        assert(test.Begin(&widget, visibility, !visibility));
        assert(widget.writes == 1 && test.Maintain(&widget) && widget.writes == 1);
        assert(widget.state.visibility == (visibility ? 2 : 4));
        assert(widget.state.opacity == (visibility ? .625f : 0.f));
        widget.state = {3, .375f};
        assert(test.Maintain(&widget) && widget.writes == 2);
        assert(test.Restore(&widget) && widget.writes == 3 && !test.PendingRestore());
        assert((widget.state == ui::State{3, .375f}));
    }
    // A delayed setter must restore the live baseline at acquisition.
    for (bool visibility : {false, true}) {
        Widget widget; ui::Override test;
        assert(test.Begin(&widget, visibility, !visibility));
        if (visibility) widget.state.opacity = .3f;
        else widget.state.visibility = 3;
        assert(test.Maintain(&widget, true) && (widget.state == ui::State{2, 0.f}));
        assert(test.Restore(&widget) && test.restored);
        assert(widget.state.visibility == (visibility ? 4 : 3));
        assert(widget.state.opacity == (visibility ? .3f : .625f));
    }
    // Non-default original values and already-hidden states survive round trips.
    for (uint8_t visibility = 0; visibility < 5; ++visibility) for (float opacity : {0.f, 0.625f, 1.f}) {
        Widget widget; widget.state = {visibility, opacity}; const auto original = widget.state;
        ui::Override test;
        assert(test.Begin(&widget));
        assert((widget.state == ui::State{2, 0.f}) && test.Maintain(&widget));
        const auto writes = widget.writes;
        assert(!test.Begin(&widget) && widget.writes == writes);
        assert(test.Restore(&widget) && test.restored && widget.state == original && !test.PendingRestore());
        assert(test.Restore(&widget) && widget.writes <= writes + 2);
    }
    // Failure after the first setter rolls back only acquired state.
    for (bool reject_first : {false, true}) {
        Widget widget; widget.reject_opacity = reject_first; widget.reject_visibility = !reject_first;
        const auto original = widget.state;
        ui::Override test;
        assert(!test.Begin(&widget));
        assert(test.Restore(&widget) && test.restored && widget.state == original);
    }
    // A newer game change wins, while the other owned field is restored.
    {
        Widget widget; widget.fail_read_after_opacity = true; ui::Override test;
        assert(!test.Begin(&widget) && test.PendingRestore());
        assert(!test.Restore(&widget) && test.PendingRestore());
        widget.access = ui::Access::Live;
        assert(test.Restore(&widget) && test.restored && widget.state.opacity == .625f && widget.state.visibility == 4);
    }
    for (bool opacity : {false, true}) {
        Widget widget; ui::Override test;
        assert(test.Begin(&widget));
        if (opacity) widget.state.opacity = .3f; else widget.state.visibility = 3;
        assert(test.Restore(&widget) && !test.restored);
        assert(widget.state.opacity == (opacity ? .3f : .625f));
        assert(widget.state.visibility == (opacity ? 4 : 3));
    }
    // A maintained hide follows new game intent without writing on unchanged frames.
    {
        Widget widget; ui::Override test;
        assert(test.Begin(&widget));
        const auto writes = widget.writes;
        for (unsigned frame = 0; frame < 300; ++frame) assert(test.Maintain(&widget));
        assert(widget.writes == writes);
        widget.state = {3, .375f};
        assert(test.Maintain(&widget) && (widget.state == ui::State{2, 0.f}));
        assert(test.Restore(&widget) && test.restored && (widget.state == ui::State{3, .375f}));
    }
    // Ownership changes restore the old object, never acquire a replacement.
    {
        Widget widget; ui::Override test;
        assert(test.Begin(&widget)); widget.owner = false;
        assert(!test.Maintain(&widget) && test.Restore(&widget) && test.restored);
    }
    // Unreadable state / failed restoration remain retryable without claiming success.
    {
        Widget widget; ui::Override test;
        assert(test.Begin(&widget)); widget.access = ui::Access::Unreadable;
        assert(!test.Restore(&widget) && test.PendingRestore() && !test.restored);
        widget.access = ui::Access::Live; widget.reject_visibility = true;
        assert(!test.Restore(&widget) && test.PendingRestore());
        widget.reject_visibility = false; widget.reject_opacity = true;
        assert(!test.Restore(&widget) && test.PendingRestore());
        widget.reject_opacity = false;
        assert(test.Restore(&widget) && test.restored);
    }
    {
        Widget widget; ui::Override test;
        assert(test.Begin(&widget)); widget.access = ui::Access::Retired;
        const auto writes = widget.writes;
        assert(test.Restore(&widget) && !test.restored && !test.PendingRestore() && writes == widget.writes);
    }
    for (auto invalid : {ui::State{5,1.f}, ui::State{4,std::numeric_limits<float>::quiet_NaN()}}) {
        Widget widget; widget.state = invalid; ui::Override test;
        assert(!test.Begin(&widget) && !test.started && widget.writes == 0);
    }
    std::cout << "UI hide transaction: readback, rollback, exact restore, replacement and ownership conflict PASS\n";
}
