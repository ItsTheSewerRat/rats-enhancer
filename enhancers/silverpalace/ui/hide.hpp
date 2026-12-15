// SPDX-License-Identifier: MIT
#pragma once
#include <cmath>
#include <cstdint>

namespace silverpalace::ui_hide {
struct State {
    uint8_t visibility = 0;
    float opacity = 1.f;
    bool operator==(const State&) const = default;
};
enum class Access { Live, Unreadable, Retired };

// One main-widget ownership period. Requested settings live separately; this
// state follows one object's lifetime and preserves observed game-side changes.
class Override {
public:
    State original{}, current{};
    bool started = false, active = false, restored = false;
    const char* status = "Ready";
    bool PendingRestore() const { return own_visibility_ || own_opacity_; }

    template<class Backend> bool Begin(Backend* backend, bool visibility = true, bool opacity = true) {
        if (started || PendingRestore()) return false;
        if (!visibility && !opacity) { status = "Neither visibility nor opacity available"; return false; }
        use_visibility_ = visibility;
        use_opacity_ = opacity;
        if (!backend->OwnsRoot() || backend->Read(&current) != Access::Live
            || current.visibility > 4 || !std::isfinite(current.opacity) || current.opacity < 0.f || current.opacity > 1.f) {
            status = "Main-widget identity or original state unavailable"; return false;
        }
        original = current;
        started = true;
        // Acquire only the fields supported by this widget for this transaction.
        if (use_opacity_) {
            own_opacity_ = original.opacity != 0.f;
            if ((own_opacity_ && !backend->SetOpacity(0.f)) || backend->Read(&current) != Access::Live || current.opacity != 0.f) {
                status = "Opacity setter failed; restoration required"; return false;
            }
        }
        if (!backend->OwnsRoot()) { status = "Main widget replaced; restoration required"; return false; }
        own_visibility_ = use_visibility_ && original.visibility != 2;
        if ((own_visibility_ && !backend->SetVisibility(2)) || backend->Read(&current) != Access::Live || !Hidden()) {
            status = "Hide UI readback failed; restoration required"; return false;
        }
        active = true;
        status = !use_visibility_ ? "Hidden by opacity only; input remains active"
            : !use_opacity_ ? "Hidden by visibility only; readback verified" : "Hidden; native state readback verified";
        return true;
    }

    template<class Backend> bool Maintain(Backend* backend, bool both_resolved = false) {
        if (!active) return false;
        if (!backend->OwnsRoot()) { status = "Main widget replaced; restoring the previous widget"; return false; }
        if (backend->Read(&current) != Access::Live) { status = "Widget state unavailable; restoration pending"; return false; }
        if (current.visibility > 4 || !std::isfinite(current.opacity) || current.opacity < 0.f || current.opacity > 1.f) {
            status = "Widget state outside supported range; restoration pending"; return false;
        }
        if (both_resolved) {
            // Snapshot the newly acquired field now. The game may have
            // changed it since Begin. Keep the owned field's baseline.
            if (!use_visibility_) original.visibility = current.visibility;
            if (!use_opacity_) original.opacity = current.opacity;
            use_visibility_ = use_opacity_ = true;
            status = "Hidden; native state readback verified";
        }
        if (Hidden()) return true;
        // Keep the latest observed game intent for release, then maintain the
        // requested hide. Unchanged frames invoke no setters.
        if (use_opacity_ && current.opacity != 0.f) {
            original.opacity = current.opacity;
            own_opacity_ = true;
            if (!backend->SetOpacity(0.f)) { status = "Opacity update failed; restoration pending"; return false; }
        }
        if (use_visibility_ && current.visibility != 2) {
            original.visibility = current.visibility;
            own_visibility_ = true;
            if (!backend->SetVisibility(2)) { status = "Visibility update failed; restoration pending"; return false; }
        }
        if (backend->Read(&current) != Access::Live || !Hidden()) {
            status = "Hide UI readback failed; restoration pending"; return false;
        }
        return true;
    }

    template<class Backend> bool Restore(Backend* backend) {
        active = false;
        const auto read = backend->Read(&current);
        if (read == Access::Retired) {
            own_visibility_ = own_opacity_ = false;
            status = "Original widget retired; no live state to restore"; return true;
        }
        if (read != Access::Live) { status = "Restoration pending: widget read unavailable"; return false; }
        if (own_visibility_) {
            if (current.visibility == original.visibility) own_visibility_ = false;
            else if (current.visibility != 2) { own_visibility_ = false; conflict_ = true; }
            else {
                if (!backend->SetVisibility(original.visibility) || backend->Read(&current) != Access::Live
                    || current.visibility != original.visibility) { status = "Visibility restoration failed; retry pending"; return false; }
                own_visibility_ = false;
            }
        }
        // Re-read after the visibility setter; it can notify game-side listeners.
        if (backend->Read(&current) != Access::Live) { status = "Restoration pending: widget read unavailable"; return false; }
        if (own_opacity_) {
            if (current.opacity == original.opacity) own_opacity_ = false;
            else if (current.opacity != 0.f) { own_opacity_ = false; conflict_ = true; }
            else {
                if (!backend->SetOpacity(original.opacity) || backend->Read(&current) != Access::Live
                    || current.opacity != original.opacity) { status = "Opacity restoration failed; retry pending"; return false; }
                own_opacity_ = false;
            }
        }
        if (backend->Read(&current) != Access::Live) { status = "Restoration pending: final read unavailable"; return false; }
        restored = !conflict_ && current == original;
        status = restored ? "Restored; original visibility and opacity verified"
            : "Shown; newer game state preserved";
        return true;
    }
private:
    bool use_visibility_ = false, use_opacity_ = false;
    bool Hidden() const {
        return (!use_visibility_ || current.visibility == 2) && (!use_opacity_ || current.opacity == 0.f);
    }
    bool own_visibility_ = false, own_opacity_ = false, conflict_ = false;
};
}
