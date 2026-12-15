// SPDX-License-Identifier: MIT
#pragma once
#include "../hide.hpp"

namespace silverpalace::ui_hide {
// Hard hide owns visibility and opacity. Auto-hide only owns opacity, leaving
// Slate hit-testing, navigation and native notifications intact.
class WidgetOverride {
public:
    State original{}, current{}, applied{};
    bool started = false, restored = false;
    const char* status = "Game default";
    bool PendingRestore() const { return visibility_ || opacity_; }
    bool AutoHidden() const {
        return started && !visibility_ && opacity_ && applied.opacity == 0.f && current.opacity == 0.f;
    }
    State GameState(State live) const {
        if (visibility_ && live.visibility == applied.visibility) live.visibility = original.visibility;
        if (opacity_ && live.opacity == applied.opacity) live.opacity = original.opacity;
        return live;
    }
    template<class Backend> bool Apply(Backend* backend, bool hard_hide, float opacity_scale) {
        restored = false;
        // A fully revealed auto-hide rule owns neither property. Let the
        // game manage it until the next hide, then sample a fresh baseline.
        if (!hard_hide && opacity_scale == 1.f && !PendingRestore()) {
            started = false;
            status = "Shown";
            return true;
        }
        if (!backend->OwnsRoot() || backend->Read(&current) != Access::Live) { status = "Widget unavailable; restoring"; return false; }
        if (current.visibility > 4 || !std::isfinite(current.opacity) || current.opacity < 0.f || current.opacity > 1.f) return false;
        if (!started) { original = applied = current; started = true; }
        // Game changes observed while owned become the new baseline. Never
        // replace a game-hidden widget with Visible just to reveal an override.
        if (!visibility_ || current.visibility != applied.visibility) original.visibility = current.visibility;
        if (!opacity_ || current.opacity != applied.opacity) original.opacity = current.opacity;
        const State desired{hard_hide && original.visibility != 1 && original.visibility != 2 ? uint8_t{2} : original.visibility, original.opacity * opacity_scale};
        if (current.visibility != desired.visibility) {
            visibility_ = true; applied.visibility = desired.visibility;
            if (!backend->SetVisibility(desired.visibility) || backend->Read(&current) != Access::Live
                || current.visibility != desired.visibility) { status = "Visibility readback failed; restoring"; return false; }
        }
        visibility_ = desired.visibility != original.visibility;
        // Visibility notifications can change opacity; respect that new intent.
        if (!opacity_ || current.opacity != applied.opacity) original.opacity = current.opacity;
        const float opacity = original.opacity * opacity_scale;
        if (current.opacity != opacity) {
            opacity_ = true; applied.opacity = opacity;
            if (!backend->SetOpacity(opacity) || backend->Read(&current) != Access::Live || current.opacity != opacity) {
                status = "Opacity readback failed; restoring"; return false;
            }
        }
        opacity_ = opacity != original.opacity;
        status = hard_hide || opacity_scale == 0.f ? "Hidden; readback verified" : "Shown; readback verified";
        return true;
    }
    template<class Backend> bool Restore(Backend* backend) {
        const auto access = backend->Read(&current);
        if (access == Access::Retired) { visibility_ = opacity_ = started = restored = false; status = "Widget retired"; return true; }
        if (access != Access::Live) { status = "Restoration pending: widget unreadable"; return false; }
        if (visibility_) {
            if (current.visibility == applied.visibility && current.visibility != original.visibility) {
                if (!backend->SetVisibility(original.visibility) || backend->Read(&current) != Access::Live
                    || current.visibility != original.visibility) { status = "Visibility restoration pending"; return false; }
            }
            visibility_ = false;
        }
        if (backend->Read(&current) != Access::Live) { status = "Restoration pending: widget unreadable"; return false; }
        if (opacity_) {
            if (current.opacity == applied.opacity && current.opacity != original.opacity) {
                if (!backend->SetOpacity(original.opacity) || backend->Read(&current) != Access::Live
                    || current.opacity != original.opacity) { status = "Opacity restoration pending"; return false; }
            }
            opacity_ = false;
        }
        restored = current == original;
        status = restored ? "Restored; original visibility and opacity verified" : "Restored; newer game state preserved";
        started = false;
        return true;
    }
private:
    bool visibility_ = false, opacity_ = false;
};
}
