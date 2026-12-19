// SPDX-License-Identifier: MIT
namespace third {
using Modifier = camera::ThirdPerson;
Modifier modifier;
Modifier::Settings settings, applied;
bool enabled = false, zoom_ready = false;
std::unique_ptr<ui_capture::Session> session;
camera::PlayerView player;
ui_capture::Identity pawn{};
double last_zoom = -1;
ULONGLONG next_check = 0, next_player = 0;
const char* status = "Off";

void Config(const char* section, bool save) {
    const auto value = [&](const char* key, auto& field) {
        if (save) rats::config::Set(section, key, field);
        else rats::config::Get(section, key, field);
    };
    value(Modifier::key, enabled);
    value("Camera.ThirdPerson.NativeDuringCombat", settings.native_combat);
    value("Camera.ThirdPerson.FOV.Enabled", settings.fov_enabled);
    value("Camera.ThirdPerson.FOV", settings.fov);
    value("Camera.ThirdPerson.PreventSprintZoom", settings.prevent_sprint);
    value(Modifier::unlock_key, settings.unlock_pitch);
    value("Camera.ThirdPerson.Tilt", settings.tilt);
    value("Camera.ThirdPerson.Distance", settings.distance);
    value("Camera.ThirdPerson.Framing", settings.framing);
    for (const auto& axis : Modifier::axes) {
        auto& range = settings.*axis.field;
        value(axis.close_key, range.close);
        value(axis.distant_key, range.distant);
    }
    Modifier::Clamp(&settings);
}

bool Active() { return modifier.Active() || !player.edits.empty(); }
std::unique_ptr<ui_capture::Session> refresh;
ui_capture::Identity refreshed{};
const char* sprint_status = nullptr;

// This pass runs on the game thread after native modifiers and before
// the camera manager blends and publishes the view. Never edit a cached frame.
using CameraPass = void (*)(uintptr_t, float, uintptr_t);
CameraPass native_pass = nullptr;
uintptr_t pass_table = 0;
const char* pass_error = nullptr;
ULONGLONG last_tilt = 0;
// Only the game thread that prepared a view has a tilt edit to apply.
thread_local bool tilt_active = false;

void FinishView(uintptr_t manager, float dt, uintptr_t pov) {
    native_pass(manager, dt, pov);
    if ((!tilt_active && !view::mounted) || !runtime_active.load()) return;
    engine::ReadScope reads;
    if (!engine::IsGameThread() || GetCurrentThreadId() != dispatch.thread) return;
    if (view::mounted) {
        if (view::session && view::player.RideView(*view::session, manager, pov, view::modifier.settings))
            view::last_ride = GetTickCount64();
    } else if (session && player.pitch.Apply(*session, manager, pov)) last_tilt = GetTickCount64();
}

const char* BindPass(const camera::PlayerView::PitchEdit& target) {
    uintptr_t table = 0;
    if (!engine::Read(target.owner.address, &table, sizeof(table)) || !table)
        return "Camera manager unavailable";
    if (pass_table == table) return pass_error;
    if (native_pass) return "Camera pass unavailable on a different manager";
    pass_table = table;
    auto* method = reinterpret_cast<void*>(Modifier::FindModifierPass(table, target.list));
    if (!method) return pass_error = "Camera modifier pass not recognized";
    // The existing engine callback owns MinHook and the addon's pinned lifetime.
    void* original = nullptr;
    auto result = MH_CreateHook(method, reinterpret_cast<void*>(&FinishView), &original);
    if (result == MH_OK) {
        native_pass = reinterpret_cast<CameraPass>(original);
        result = MH_EnableHook(method);
        if (result != MH_OK) {
            MH_RemoveHook(method);
            native_pass = nullptr;
        }
    }
    return pass_error = result == MH_OK ? nullptr : MH_StatusToString(result);
}

void Tick(bool running) {
    auto wanted = settings.Gameplay(enabled);
    const bool requested = running && wanted.Enabled();
    if (!requested && !session) return;
    const auto now = GetTickCount64();
    if (requested && now < next_check) return;
    tilt_active = false;
    player.pitch = {};
    next_check = now + 1000;
    const bool retired = session && session->Done() && !session->CameraCurrent();
    if (!requested || retired) {
        if (!player.Detach(*session)
            || (!retired && modifier.Active() && !modifier.Release(*session))) {
            status = "Camera restoration pending";
            return;
        }
        refresh.reset();
        refreshed = {};
        sprint_status = nullptr;
        session.reset();
        modifier = {};
        player = {};
        pawn = {};
        status = requested ? "Waiting for gameplay camera" : "Off";
        next_player = 0;
        if (!requested) next_check = 0;
        return;
    }
    if (!session) {
        session = CreateWidgetSession(false);
        if (!session) { status = "Waiting for camera data"; return; }
        const auto* cached = view::session ? view::session.get() : camera_controls::session.get();
        session->BeginCameraBinding(cached ? cached : ui_binding_capture.get(), true);
        status = "Finding gameplay camera";
    }
    auto& s = *session;
    if (!s.Done()) s.Step();
    if (!s.Done()) { next_check = 0; return; }
    if (!s.ViewCurrent()) {
        if (!Active()) { session.reset(); modifier = {}; player = {}; pawn = {}; next_player = 0; }
        status = "Waiting for gameplay camera";
        return;
    }
    if (!modifier.dispatch) {
        uint32_t flags = 0;
        if (const auto error = modifier.Prepare(s, engine::bindings, &flags, {.native_combat = wanted.native_combat}, 0)) { status = error; return; }
        if (const auto error = modifier.Bind(s.Camera().address, s.View(ui_capture::Session::Start).address, flags)) {
            status = error;
            return;
        }
        zoom_ready = modifier.ZoomSignature(s, engine::bindings, flags);
    }
    if (now >= next_player || refresh || (!wanted.prevent_sprint && !player.edits.empty())) {
        const auto current = camera::PlayerView::ControllerPawn(s);
        const bool changed = current.address != pawn.address || current.serial != pawn.serial;
        if (!player.edits.empty() && (changed || !wanted.prevent_sprint || !player.Current(s)) && !player.Detach(s)) {
            status = "Sprint zoom restoration pending";
            return;
        }
        if (changed && modifier.Active() && !modifier.Release(s)) {
            status = "Camera restoration pending";
            last_zoom = -1;
            return;
        }
        if (changed) {
            modifier.scroll = {};
            refresh.reset();
            refreshed = {};
        }
        pawn = current;
        sprint_status = nullptr;
        if (!wanted.prevent_sprint) refresh.reset();
        if (pawn.address && wanted.prevent_sprint && player.edits.empty()) {
            if (!refresh) {
                sprint_status = player.Bind(s, modifier, true);
                if (!sprint_status && !player.Attach(s, {}, true)) sprint_status = "Sprint camera profile unavailable";
                if (sprint_status && !player.edits.empty()) sprint_status = "Sprint profile readback failed";
                if (sprint_status && player.edits.empty() && !refreshed.address) {
                    refresh = CreateWidgetSession(false);
                    if (refresh) {
                        refreshed = pawn;
                        refresh->BeginCameraBinding(&s, true, false);
                    }
                }
            }
            if (refresh) {
                sprint_status = "Refreshing sprint camera profile";
                refresh->Step();
                if (refresh->Done()) {
                    if (refresh->ViewCurrent() && refresh->Camera().address == s.Camera().address
                        && refresh->Camera().serial == s.Camera().serial) {
                        s.RefreshPlayerObjects(*refresh);
                    }
                    refresh.reset();
                }
            }
        }
        next_player = now + 250;
    }
    if (!pawn.address) { status = "Waiting for the local player"; return; }
    double zoom = 0;
    const char* message = "Camera overrides active";
    if (wanted.NeedsZoom()) {
        std::optional<float> sample;
        if (zoom_ready && player.FindNames(s, true)) sample = modifier.Zoom(s, player.names[camera::PlayerView::Ground]);
        if (sample) zoom = modifier.scroll.Sample(*sample, Modifier::Scroll::Clock::now());
        else {
            modifier.scroll = {};
            // Fixed controls and FOV remain independent of the optional zoom getter.
            if (wanted.length.close != wanted.length.distant) wanted.distance = false;
            if (wanted.height.close != wanted.height.distant || wanted.side.close != wanted.side.distant) wanted.framing = false;
            if (wanted.pitch.close != wanted.pitch.distant) wanted.tilt = false;
            message = zoom_ready ? "Waiting for gameplay zoom" : "Gameplay zoom unavailable";
        }
    } else modifier.scroll = {};
    double pitch = wanted.Tilting() ? wanted.pitch.At(zoom) : 0.;
    if (pitch && wanted.native_combat) {
        const auto role = ui_binding_capture ? ui_binding_capture->RoleManager() : std::nullopt;
        if (!role || !widget_controls::fight_getter) { pitch = 0.; message = "View tilt waiting for combat state"; }
        else if (reinterpret_cast<bool (*)(uintptr_t)>(widget_controls::fight_getter)(role->address)) pitch = 0.;
    }
    const auto previous_route = player.tilt_route;
    const auto previous_type = player.tilt_type;
    const auto* tilt_error = player.Tilt(s, pawn, pitch);
    if (!tilt_error && player.pitch.address) tilt_error = BindPass(player.pitch);
    if (tilt_error) {
        message = tilt_error;
        player.pitch = {};
    }
    if (!player.pitch.address || previous_route != player.tilt_route || previous_type != player.tilt_type) {
        last_tilt = 0;
    }
    if (player.pitch.address) {
        tilt_active = true;
        if (!last_tilt || now-last_tilt > 500) message = "View tilt waiting for local camera pass";
    }
    if (!modifier.Active() || !wanted.SameModifier(applied, zoom, last_zoom)) {
        if (modifier.Active() && !modifier.Release(s)) { status = "Camera restoration pending"; last_zoom = -1; return; }
        if (wanted.UsesModifier()) {
            uint32_t flags = 0;
            if (const auto error = modifier.Prepare(s, engine::bindings, &flags, wanted, zoom)) { status = error; return; }
            if (!modifier.Apply(s)) { status = "Camera rejected a modifier"; last_zoom = -1; return; }
            applied = wanted;
            last_zoom = zoom;
        }
    }
    status = sprint_status ? sprint_status : message;
    next_check = wanted.NeedsZoom() || wanted.Tilting() || refresh ? 0 : now + 250;
}
}
