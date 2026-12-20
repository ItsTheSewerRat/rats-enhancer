// SPDX-License-Identifier: MIT
namespace camera_controls {
constexpr char key[] = "Camera.DisableCharacterDithering";
bool enabled = false;
std::unique_ptr<ui_capture::Session> session;
camera::FadeOverride fade;
camera::MaterialDither material;
camera::MeshDither meshes;
camera::PedestrianFade pedestrians;
camera::PedestrianFade groups{camera::PedestrianFade::Kind::Groups};
camera::DitherMethod setter;
std::unique_ptr<ui_capture::Session> pedestrian_scan;
ULONGLONG next_check = 0, next_mesh = 0, next_pedestrian_scan = 0;
std::string status = "Off";

namespace third {
extern std::unique_ptr<ui_capture::Session> session;
extern bool controlled;
bool Active();
void Tick(bool running);
const char* BindPass(const camera::PlayerView::PitchEdit& target);
}

// Only the game thread owns transition state. The render thread just changes
// the requested options under the existing settings lock.
thread_local camera::Transition blend;
ULONGLONG blend_until = 0;
std::optional<bool> combat;
ui_capture::Identity combat_role{}, combat_camera{};
ULONGLONG next_combat = 0;

void ObserveCombat(ui_capture::Session& s, ULONGLONG now) {
    if (combat_camera != s.Camera()) {
        combat_camera = s.Camera();
        combat_role = {};
        combat.reset();
        next_combat = 0;
    }
    if (now < next_combat) return;
    auto& getter = widget_controls::fight_getter;
    if (!getter) getter = ui_widgets::NativeGetter(engine::bindings.in_fight, true);
    if (!getter) { next_combat = now + 2000; return; }
    if (!combat_role.address) camera::PlayerView::RefreshObjects(s);
    combat_role = camera::PlayerView::RoleManager(s, combat_role);
    if (combat_role.address) combat = reinterpret_cast<bool (*)(uintptr_t)>(getter)(combat_role.address);
    else { combat.reset(); next_combat = now + 500; }
}

namespace view {
bool enabled = false, failed = false, releasing = false, fresh = false;
std::unique_ptr<ui_capture::Session> session;
camera::FirstPerson modifier;
camera::PlayerView player;
camera::FirstPerson::Settings settings;
thread_local bool mounted = false;
ULONGLONG last_ride = 0;
bool Active() { return mounted || modifier.Active(); }
ULONGLONG next_check = 0;
std::string status = "Off";

void Load(const char* section) {
    rats::config::Get(section, camera::FirstPerson::key, enabled);
    rats::config::Get(section, camera::FirstPerson::fov_key, settings.fov);
    settings.Clamp();
}

void Tick(bool running) {
    const bool requested = running && enabled;
    if (!requested && !Active() && !player.HasOverrides()) {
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
        if (status != message) runtime_log.push_back("First person: " + message);
        status = message;
    };
    const bool retired = session && session->Done() && !session->CameraCurrent();
    const bool changed = requested && Active() && !retired && !failed && !releasing
        && (player.mount != camera::PlayerView::Riding(*session, player.event, engine::bindings) || !player.Current(*session));
    const bool drift = requested && Active() && !retired && !changed && !failed && !releasing
        && player.CheckNeck(*session);
    const bool reconfigure = drift || (Active() && modifier.settings.fov != settings.fov);
    if (retired || changed || !requested || failed || releasing || reconfigure) {
        mounted = false;
        last_ride = 0;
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
            // A character or camera transition can reject a modifier while
            // leaving the camera system itself alive. Retry after rollback.
            failed = false;
            report("Waiting for gameplay camera modifiers");
            next_check = now + 2000;
            return;
        }
    }
    if (mounted) {
        if (last_ride && now - last_ride < 500) {
            player.HideHead(*session);
            report("Mounted first person");
        } else {
            player.RestoreHead(*session);
            report("Waiting for mounted camera pass");
        }
        next_check = now + 250;
        return;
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
    player.mount = camera::PlayerView::Riding(*session, reinterpret_cast<camera::PlayerView::Event>(modifier.dispatch), engine::bindings);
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
    if (player.mount.rider.address) {
        const auto* error = player.Tilt(*session, player.actor, 0.);
        if (!error) error = third::BindPass(player.pitch);
        mounted = !error;
        report(error ? error : "Waiting for mounted camera pass");
        next_check = now + 250;
        return;
    }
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
        report(releasing ? "Camera restoration pending" : "Waiting for gameplay camera modifiers");
    } else {
        player.HideHead(*session);
        report(player.follow_neck ? "Neck camera" : "Head camera");
    }
    next_check = now + 250;
}
}

#include "third_person.inl"

// Compare applied modes, not button requests or scroll samples. A failed
// acquisition must not animate an unrelated camera or restart every tick.
struct ViewState {
    enum Mode { Native, Third, First } mode = Native;
    ui_capture::Identity camera{}, pawn{}, horse{};
    bool indoors = false, fight = false;
    std::array<bool, 6> overrides{};
    bool operator==(const ViewState&) const = default;
} previous_view;

void UpdateTransition(bool running, ULONGLONG now) {
    if (!running) {
        previous_view = {};
        blend = {};
        combat.reset();
        next_combat = 0;
        return;
    }
    if (blend.Active() && now >= blend_until) blend = {};
    const bool first = view::Active() && !view::releasing && !view::failed;
    const bool third_person = third::controlled && third::pawn.address;
    ViewState current{};
    if (first || third_person) {
        auto& s = first ? *view::session : *third::session;
        if (!first) current.overrides = third::overrides;
        else ObserveCombat(s, now);
        current.mode = first ? ViewState::First : ViewState::Third;
        current.camera = s.Camera();
        current.pawn = first ? view::player.actor : third::pawn;
        current.horse = first ? view::player.mount.horse : third::mount.horse;
        current.indoors = first ? camera::PlayerView::IndoorActive(s, view::player.event, engine::bindings) : third::indoors;
        current.fight = combat.value_or(false);
    }
    if (current != previous_view) {
        blend = {};
        const auto& route = current.mode == ViewState::Native ? previous_view : current;
        auto* s = route.mode == ViewState::First ? view::session.get() : third::session.get();
        const bool same_eyes = first && previous_view.mode == ViewState::First && previous_view.pawn == current.pawn
            && previous_view.horse == current.horse;
        if (!same_eyes && s && s->Done() && s->Camera() == route.camera && s->CameraCurrent()
            && (!previous_view.camera.address || previous_view.camera == route.camera)) {
            camera::PlayerView local;
            local.mount.horse = route.horse;
            if (route.horse.address) local.mount.rider = route.pawn;
            if (!local.Tilt(*s, route.pawn, 0., true) && !third::BindPass(local.pitch)
                && blend.Begin(*s, local.pitch)) {
                // Respond promptly to a manual switch. Keep the extra time
                // for a frontal orbit and the normal rider/character blends.
                if (first && previous_view.mode != ViewState::First && !current.horse.address) blend.duration = .14;
                blend_until = now + 600;
            }
        }
        previous_view = current;
    }
}

void Tick() {
    const bool running = runtime_active.load();
    const auto now = GetTickCount64();
    if (!running || view::enabled) third::Tick(false);
    if (!third::Active()) view::Tick(running);
    if (running && !view::enabled) third::Tick(!view::Active() && !view::player.HasOverrides());
    UpdateTransition(running, now);
    // Runtime teardown releases the active override without changing the saved choice.
    const bool requested = running && enabled;
    const bool clear = !fade.active && !material.active && meshes.edits.empty() && pedestrians.edits.empty() && groups.edits.empty();
    if (!requested || !session) {
        pedestrian_scan.reset();
        next_pedestrian_scan = 0;
    } else if (pedestrian_scan) {
        // Refresh stale login identities incrementally, leaving both active
        // overrides and their original values owned by the current session.
        pedestrian_scan->Step(std::chrono::microseconds(400));
        if (pedestrian_scan->Done()) {
            session->RefreshPlayerObjects(*pedestrian_scan);
            pedestrian_scan.reset();
            next_pedestrian_scan = now + 30000;
            next_check = 0;
        }
    }
    if (!requested && clear) {
        if (!running || (session && !session->Done())) {
            session.reset();
            next_check = 0;
            status = "Off";
        }
        return;
    }
    if (requested && now < next_check) return;
    const auto report = [](const std::string& message) {
        if (status == message) return;
        status = message;
        runtime_log.push_back("Camera dither: " + status);
    };
    if (requested && clear && session && session->Done() && !session->CameraFunctionCurrent())
        session.reset();
    if (!session) {
        setter = {};
        meshes = {};
        next_mesh = 0;
        pedestrians = {};
        groups = {camera::PedestrianFade::Kind::Groups};
        session = CreateWidgetSession(false);
        if (!session) {
            next_check = now + 2000;
            report("Waiting for camera data");
            return;
        }
        const auto* cached = view::session && view::session->Done() && view::session->CameraFunctionCurrent()
            ? view::session.get() : ui_binding_capture.get();
        session->BeginCameraBinding(cached);
        status = "Finding camera system...";
    }
    if (!session->Done()) {
        session->Step();
        if (!session->Done()) return;
    }
    const bool current = session->CameraCurrent();
    const bool first_person = view::Active();
    if (requested && current && !setter.dispatch) {
        if (const auto error = setter.Resolve(*session)) {
            report(error);
            next_check = now + 10000;
            session.reset();
            return;
        }
    }
    if (requested && current && !meshes.method.address && now >= next_mesh) {
        meshes.Resolve(*session, engine::bindings);
        next_mesh = now + 2000;
    }
    const auto event = reinterpret_cast<camera::PlayerView::Event>(setter.dispatch);
    const auto write_radius = [](uintptr_t address, float value) {
        if (!camera::PlayerView::Writable(address, sizeof(value))) return false;
        std::memcpy(reinterpret_cast<void*>(address), &value, sizeof(value));
        return true;
    };
    const auto restore = [&] {
        const bool released = material.Update(*session, engine::bindings, false, event);
        const bool restored = pedestrians.Update(*session, false, write_radius);
        const bool restored_groups = groups.Update(*session, false, write_radius);
        return meshes.Update(*session, {}, false, event) && restored && restored_groups && released;
    };
    if ((!requested || !current) && !restore()) {
        report("Restoring character dithering");
        next_check = now + 500;
        return;
    }
    if (!current) {
        pedestrian_scan.reset();
        if (fade.active) report("Previous camera retired");
        fade = {};
        session.reset();
        status = requested ? "Waiting for active camera" : "Off";
        next_check = now + 2000;
        return;
    }
    ui_capture::Identity pawn{};
    if (requested) {
        const auto mount = view::mounted ? view::player.mount : camera::PlayerView::Riding(*session, event, engine::bindings);
        pawn = mount.state.address ? mount.rider : camera::PlayerView::ControllerPawn(*session);
        // Read any pending body/arm targets before the camera consumes the ignore request.
        meshes.Update(*session, pawn, true, event);
    }
    if (!fade.Update(*session, requested, setter, pawn, first_person, now)) {
        report(fade.status);
        if (!restore()) return;
        fade = {};
        next_check = now + 2000;
        session.reset();
        return;
    }
    const bool walkers = requested && pedestrians.Update(*session, true, write_radius);
    const bool crowds = requested && groups.Update(*session, true, write_radius);
    if (requested) {
        const bool materials = material.Update(*session, engine::bindings, pawn.address || material.active, event);
        std::string state = "Camera override active";
        if (!pawn.address) state += ", waiting for character";
        if (!materials) state += ", waiting for materials";
        if (meshes.issue) state += std::string(", waiting for mesh ") + meshes.issue;
        if (walkers && crowds) {
            pedestrian_scan.reset();
            next_pedestrian_scan = 0;
        } else if (pawn.address && !pedestrian_scan && now >= next_pedestrian_scan) {
            pedestrian_scan = CreateWidgetSession(false);
            if (pedestrian_scan) pedestrian_scan->BeginCameraBinding(session.get(), false, false);
            else next_pedestrian_scan = now + 2000;
        }
        state += walkers ? ", walkers active" : std::string(", waiting for ") + pedestrians.waiting;
        state += crowds ? ", stationary groups active" : std::string(", waiting for ") + groups.waiting;
        report(state);
    } else report(fade.status);
    next_check = requested ? now + 250 : 0;
}
}
