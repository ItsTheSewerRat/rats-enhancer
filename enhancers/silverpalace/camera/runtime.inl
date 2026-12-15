// SPDX-License-Identifier: MIT
namespace camera_controls {
constexpr char key[] = "Camera.DisableCharacterDithering";
bool enabled = false;
std::unique_ptr<ui_capture::Session> session;
camera::FadeOverride fade;
camera::DitherMethod setter;
bool sample_suppression = false;
ULONGLONG next_check = 0;
std::string status = "Off";

namespace view {
bool enabled = false, failed = false, releasing = false, fresh = false;
std::unique_ptr<ui_capture::Session> session;
camera::FirstPerson modifier;
camera::PlayerView player;
camera::FirstPerson::Settings settings;
ULONGLONG next_check = 0;
std::string status = "Off";

void Load(const char* section) {
    rats::config::Get(section, camera::FirstPerson::key, enabled);
    rats::config::Get(section, camera::FirstPerson::fov_key, settings.fov);
    settings.Clamp();
}

void Tick(bool running) {
    const bool requested = running && enabled;
    if (!requested && !modifier.Active() && !player.HasOverrides()) {
        if (failed || status != "Off" || (!running && session)) {
            if (!running || failed || player.issue || (session && !session->Done())) {
                fresh = running && player.issue;
                session.reset();
                player = {};
            }
            failed = releasing = false;
            next_check = 0;
            status = "Off";
        }
        return;
    }
    const auto now = GetTickCount64();
    if (now < next_check && (running || releasing)) return;
    const auto report = [](const std::string& message) {
        if (status != message) widget_capture_log.push_back("First person: " + message);
        status = message;
    };
    const bool retired = session && session->Done() && !session->CameraCurrent();
    const bool changed = modifier.Active() && !retired && !failed && !releasing && !player.Current(*session);
    const bool drift = requested && modifier.Active() && !retired && !changed && !failed && !releasing
        && player.CheckNeck(*session);
    const bool reconfigure = drift || (modifier.Active() && modifier.settings.fov != settings.fov);
    if (retired || changed || !requested || failed || releasing || reconfigure) {
        // Revert the local profile before removing the modifiers that refresh it.
        releasing = !player.Restore(*session);
        if (!retired && modifier.Active() && !modifier.Release(*session)) releasing = true;
        if (releasing) {
            report("Camera restoration pending");
            next_check = now + 2000;
            return;
        }
        if (retired || changed || !requested) {
            modifier = {};
            fresh = retired;
            if (retired || !running || failed || !session->ViewCurrent()) {
                player = {};
                session.reset();
            }
            failed = false;
            report(requested ? "Waiting for active character" : "Off");
            next_check = 0;
            return;
        }
        if (failed) {
            report("Camera rejected a modifier. Toggle off to retry.");
            next_check = now + 1000;
            return;
        }
    }
    if (modifier.Active()) {
        player.HideHead(*session);
        next_check = now + 250;
        return;
    }
    if (!session) {
        session = CreateWidgetSession(false);
        if (!session) { report("Waiting for camera data"); next_check = now + 2000; return; }
        const auto& dither = camera_controls::session;
        const auto* cached = dither && dither->Done() && dither->ViewCurrent() ? dither.get() : ui_binding_capture.get();
        session->BeginCameraBinding(cached, true, !fresh);
        fresh = false;
        status = "Finding gameplay camera...";
    }
    if (!session->Done()) {
        session->Step();
        if (!session->Done()) return;
    }
    if (!session->ViewCurrent()) {
        report("Waiting for active gameplay camera");
        session.reset();
        next_check = now + 5000;
        return;
    }
    if (!player.FindNames(*session)) return;
    modifier.settings = settings;
    const auto retry = [&](const char* error) {
        report(error);
        player = {};
        session.reset();
        next_check = now + 5000;
    };
    if (const auto error = modifier.Resolve(*session)) { retry(error); return; }
    player.issue = player.Bind(*session, modifier);
    if (player.NeedsPlayerRefresh()) {
        auto updated = CreateWidgetSession(false);
        if (updated) {
            report("Refreshing player camera components");
            updated->BeginCameraBinding(session.get(), true, false);
            session = std::move(updated);
            return;
        }
        player.refreshed_for = {};
    }
    if (player.issue) {
        report(player.issue);
        next_check = now + 250;
        return;
    }
    player.FitCamera(*session, &modifier.settings);
    if (!player.Attach(*session, modifier.settings)) {
        releasing = !player.Restore(*session);
        report(releasing ? "Camera restoration pending" : "Waiting for character camera profile");
        next_check = now + 500;
        return;
    }
    uint32_t flags = 0;
    if (const auto error = modifier.Prepare(*session, engine::bindings, &flags)) {
        if (player.Restore(*session)) retry(error);
        else { failed = releasing = true; report("Camera restoration pending"); }
        return;
    }
    failed = !modifier.Apply(*session);
    if (failed) {
        releasing = !player.Restore(*session) || modifier.Active();
        report(releasing ? "Camera restoration pending" : "Camera rejected a modifier. Toggle off to retry.");
    } else {
        player.HideHead(*session);
        report(player.follow_neck ? "Neck camera" : "Head camera");
    }
    next_check = now + 250;
}
}

void Tick() {
    const bool running = runtime_active.load();
    view::Tick(running);
    // Runtime teardown releases the active override without changing the saved choice.
    const bool requested = running && enabled;
    if (!requested && !fade.active) {
        if (!running || (session && !session->Done())) {
            session.reset();
            next_check = 0;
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
            next_check = now + 2000;
            report("Waiting for camera data");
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
    const auto pawn = camera::PlayerView::ControllerPawn(*session);
    const bool first_person = view::modifier.Active();
    if (requested && fade.active && fade.Matches(pawn, first_person)) {
        if (sample_suppression) {
            widget_capture_log.push_back("Camera dither after suppression: " + camera::PlayerView::DitherTargets(*session));
            sample_suppression = false;
        }
        next_check = now + 500;
        return;
    }
    if (requested && !setter.dispatch) {
        if (const auto error = setter.Resolve(*session)) {
            report(error);
            next_check = now + 10000;
            session.reset();
            return;
        }
    }
    const auto targets = camera::PlayerView::DitherTargets(*session);
    widget_capture_log.push_back(std::string("Camera dither before ") + (requested ? "suppression: " : "release: ") + targets);
    if (!fade.Update(*session, requested, setter, pawn, first_person)) {
        report(fade.status);
        fade = {};
        next_check = now + 2000;
        session.reset();
        return;
    }
    sample_suppression = requested;
    report(fade.status);
    next_check = requested ? now + 500 : 0;
}
}
