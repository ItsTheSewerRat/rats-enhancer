// SPDX-License-Identifier: MIT
#pragma once
#include "../ui/capture.hpp"

namespace silverpalace::camera {
// The renderer-facing request belongs to the active camera. It is independent
// of the player pawn, crowds, plot handles and the camera's trace settings.
struct FadeOverride {
    bool active = false, first_person = false;
    ui_capture::Identity pawn{};
    uint64_t renew_at = 0;
    bool Matches(const ui_capture::Identity& current, bool view, uint64_t now) const {
        return active && pawn == current && first_person == view && now < renew_at;
    }
    const char* status = "Off";

    template<class SetDither>
    bool Update(ui_capture::Session& session, bool enable, const SetDither& set,
                const ui_capture::Identity& current = {}, bool view = false, uint64_t now = 0) {
        if (!session.CameraCurrent()) {
            status = active ? "Previous camera retired" : "No unique active camera";
            active = false;
            return false;
        }
        // Camera state can reset without replacing the pawn or the camera.
        // Renew only our own reason, never clear other camera state.
        if (enable ? Matches(current, view, now) : !active) return true;
        if (!session.CameraSignature()) {
            status = "Camera dither function no longer valid";
            return false;
        }
        set(session.Camera().address, session.CameraFunction().address, enable);
        pawn = current;
        first_person = view;
        active = enable;
        renew_at = enable ? now + 2000 : 0;
        status = enable ? "Camera dither suppression requested" : "Camera dither override released";
        return true;
    }
};
}
