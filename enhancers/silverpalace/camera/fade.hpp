// SPDX-License-Identifier: MIT
#pragma once
#include "../ui/capture.hpp"

namespace silverpalace::camera {
// The renderer-facing request belongs to the active camera. It is independent
// of the player pawn, crowds, plot handles and the camera's trace settings.
struct FadeOverride {
    bool active = false, first_person = false;
    ui_capture::Identity pawn{};
    bool Matches(const ui_capture::Identity& current, bool view) const {
        return pawn.address == current.address && pawn.serial == current.serial && first_person == view;
    }
    const char* status = "Off";

    template<class SetDither>
    bool Update(ui_capture::Session& session, bool enable, const SetDither& set,
                const ui_capture::Identity& current = {}, bool view = false) {
        if (!session.CameraCurrent()) {
            status = active ? "Previous camera retired" : "No unique active camera";
            active = false;
            return false;
        }
        // The same camera object can outlive a lobby, a character swap and
        // a camera profile change. Renew our own reason once per transition.
        if (active == enable && (!enable || Matches(current, view))) return true;
        if (!session.CameraSignature()) {
            status = "Camera dither function no longer valid";
            return false;
        }
        set(session.Camera().address, session.CameraFunction().address, enable);
        pawn = current;
        first_person = view;
        active = enable;
        status = enable ? "Camera dither suppression requested" : "Camera dither override released";
        return true;
    }
};
}
