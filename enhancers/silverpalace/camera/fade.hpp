// SPDX-License-Identifier: MIT
#pragma once
#include "../ui/capture.hpp"

namespace silverpalace::camera {
// The renderer-facing request belongs to the active camera. It is independent
// of the player pawn, crowds, plot handles and the camera's trace settings.
struct FadeOverride {
    bool active = false;
    const char* status = "Off";

    template<class SetDither>
    bool Update(ui_capture::Session& session, bool enable, const SetDither& set) {
        if (!session.CameraCurrent()) {
            status = active ? "Previous camera retired" : "No unique active camera";
            active = false;
            return false;
        }
        if (active == enable) return true;
        if (!session.CameraSignature()) {
            status = "Camera dither function no longer valid";
            return false;
        }
        set(session.Camera().address, session.CameraFunction().address, enable);
        active = enable;
        status = enable ? "Camera dither suppression requested" : "Camera dither override released";
        return true;
    }
};
}
