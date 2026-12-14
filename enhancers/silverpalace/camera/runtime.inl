// SPDX-License-Identifier: MIT
namespace camera_controls {
bool requested = false;
std::unique_ptr<ui_capture::Session> session;
camera::FadeOverride fade;
camera::DitherMethod setter;
ULONGLONG next_check = 0;
std::string status = "Off";

void Tick() {
    const bool running = runtime_active.load();
    if (!running) requested = false;
    if (!requested && !fade.active) {
        if (!running || (session && !session->Done())) {
            session.reset();
            status = "Off";
        }
        return;
    }
    const auto now = GetTickCount64();
    if (requested && now < next_check) return;
    const auto report = [](const char* message) {
        status = message;
        widget_capture_log.push_back("Camera dither: " + status);
    };
    if (requested && !fade.active && session && session->Done() && !session->CameraFunctionCurrent())
        session.reset();
    if (!session) {
        setter = {};
        session = CreateWidgetSession(false);
        if (!session) {
            requested = false;
            report("Reflection unavailable");
            return;
        }
        session->BeginCameraBinding(ui_binding_capture.get());
        status = "Finding camera system...";
    }
    if (!session->Done()) {
        session->Step();
        if (!session->Done()) return;
    }
    if (!session->CameraCurrent()) {
        if (fade.active) report("Previous camera retired");
        fade = {};
        session.reset();
        status = requested ? "Waiting for active camera" : "Off";
        next_check = now + 2000;
        return;
    }
    if (requested == fade.active) { next_check = now + 500; return; }
    if (requested && !setter.dispatch) {
        if (const auto error = setter.Resolve(*session)) {
            report(error);
            requested = false;
            session.reset();
            return;
        }
    }
    if (!fade.Update(*session, requested, setter)) {
        report(fade.status);
        fade = {};
        requested = false;
        session.reset();
        return;
    }
    report(fade.status);
    next_check = requested ? now + 500 : 0;
}
}
