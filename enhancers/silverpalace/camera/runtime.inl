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
std::unique_ptr<ui_capture::Session> session, refreshing;
camera::FirstPerson modifier;
camera::PlayerView player;
std::vector<camera::PreviousView> previous;
ULONGLONG next_restore = 0;
camera::FirstPerson::Settings settings;
bool routed = false;
bool NativeCombat() { return !routed && settings.native_combat; }
thread_local bool mounted = false, look_active = false, body_requested = false;
thread_local int self_shadows = 2;
std::atomic<int> body_status{0};
int last_body_status = 0;
const char* BodyIssue(int code) {
    switch (code) {
        case -1: return "Waiting for the local avatar";
        case -2: return "Avatar parts unavailable";
        case -3: return "Body copy unavailable";
        case -4: return "Body pose unavailable";
        case -5: return "Shadow mesh unavailable";
        case -6: return "Player view exclusion unavailable";
        case -7: return "Restoring player meshes";
        case -8: return "Waiting for the local rider";
        default: return nullptr;
    }
}
bool leaving = false, entering = false, indoors = false;
bool refresh_mount = false;
thread_local ULONGLONG dismount_until = 0;
ui_capture::Identity dismount_actor{};
ULONGLONG last_ride = 0, last_player_view = 0;
bool Active() { return mounted || modifier.Active(); }
ULONGLONG next_check = 0, next_maintenance = 0, next_warm = 0, wait_until = 0;
std::string status = "Off";

void Load(const char* section) {
    rats::config::Get(section, camera::FirstPerson::key, enabled);
    rats::config::Get(section, camera::FirstPerson::fov_key, settings.fov);
    if (!rats::config::Get(section, camera::FirstPerson::shadows_key, settings.self_shadows)) {
        bool legacy = true;
        rats::config::Get(section, "Camera.FirstPerson.HairAccessoryShadows", legacy);
        settings.self_shadows = legacy ? 2 : 1;
    }
    rats::config::Get(section, camera::FirstPerson::combat_key, settings.native_combat);
    settings.Clamp();
}

void report(const std::string& message) {
    if (status != message) runtime_log.push_back("First person: " + message);
    status = message;
}

const char* BindLook() {
    const auto* error = player.Tilt(*session, player.actor, 0., true);
    if (!error) error = third::BindPass(player.pitch);
    look_active = !error;
    if (!player.mount.rider.address)
        report(error ? error : !player.movement.tps ? "Body rotation unavailable"
            : player.anchor == player.names[camera::PlayerView::Neck] ? "Neck camera" : "Head camera");
    return error;
}

// Warm the reflection tables and player components during loading. Only
// getters run here. Profile and view body changes require activation.
bool Prepare(ULONGLONG now, bool warming, const camera::PlayerView::Mount* ride = nullptr) {
    auto& next = warming ? next_warm : next_check;
    if (!session) {
        refreshing.reset();
        const auto& dither = camera_controls::session;
        if (warming && !wait_until) wait_until = now + 1500;
        if (warming && now < wait_until && ((camera_controls::enabled && (!dither || !dither->Done()))
            || (third::session && !third::session->Done()) || (ui_binding_capture && !ui_binding_capture->Done()))) {
            next = now + 100;
            return false;
        }
        session = CreateWidgetSession(false);
        if (!session) {
            if (!warming) report("Waiting for camera data");
            next = now + 2000;
            return false;
        }
        const auto* cached = third::session && third::session->Done() && third::session->ViewCurrent() ? third::session.get()
            : dither && dither->Done() && dither->ViewCurrent() ? dither.get() : ui_binding_capture.get();
        session->BeginCameraBinding(cached, true, !fresh);
        fresh = false;
        if (!warming) status = "Finding gameplay camera...";
    }
    if (!session->Done()) {
        session->Step(std::chrono::microseconds(warming ? 700 : 3000));
        if (!session->Done()) return false;
        // A title-screen binding may predate the district's system managers.
        // Share the completed scan without taking either session's ownership.
        if (session->ViewCurrent()) {
            if (camera_controls::session && camera_controls::session->Done()) {
                camera_controls::session->RefreshPlayerObjects(*session);
                next_mesh = 0;
            }
            if (third::session && third::session->Done() && !third::Active())
                third::session->RefreshPlayerObjects(*session);
        }
    }
    if (!session->ViewCurrent()) {
        if (!warming) report("Waiting for active gameplay camera");
        session.reset();
        next = now + (warming ? 2000 : 250);
        return false;
    }
    // Keep using the live camera while a title-screen cache catches up.
    // The pawn's direct properties can become available on the very next tick.
    if (refreshing) {
        refreshing->Step(std::chrono::microseconds(warming ? 700 : 2000));
        if (refreshing->Done()) {
            if (refreshing->ViewCurrent()) session->RefreshPlayerObjects(*refreshing);
            refreshing.reset();
        }
    }
    if (!player.FindNames(*session, false, std::chrono::microseconds(warming ? 500 : 2000))) return false;
    if (warming) {
        const auto pawn = camera::PlayerView::ControllerPawn(*session);
        if (!pawn.address || (player.actor == pawn && player.body.address && !player.issue && player.Current(*session))) {
            next = now + 500;
            return false;
        }
    }
    modifier.settings = settings;
    modifier.settings.native_combat = NativeCombat();
    if (const auto error = modifier.Resolve(*session)) {
        if (!warming) report(error);
        player = {};
        session.reset();
        next = now + 5000;
        return false;
    }
    player.mount = ride ? *ride : camera::PlayerView::Riding(*session,
        reinterpret_cast<camera::PlayerView::Event>(modifier.dispatch), engine::bindings);
    player.issue = player.Bind(*session, modifier);
    if (std::any_of(previous.begin(), previous.end(), [](const auto& old) { return old.player.actor == player.actor; })) {
        report("Restoring returning character");
        next = now + 80;
        return false;
    }
    if (!player.issue) refreshing.reset();
    if (!refreshing && player.NeedsPlayerRefresh()) {
        refreshing = CreateWidgetSession(false);
        if (refreshing) {
            if (!warming) report("Refreshing player camera components");
            refreshing->BeginCameraBinding(session.get(), true, false);
        } else player.refreshed_for = {};
    }
    if (refreshing) return false;
    if (warming) next = now + 200;
    else if (player.issue) {
        report(player.issue);
        next = now + 80;
    }
    return !player.issue;
}

void Tick(bool running) {
    const auto now = GetTickCount64();
    self_shadows = settings.self_shadows;
    // Keep polling the live role even while the first-person profile is detached.
    const bool observe = running && (enabled || routed) && NativeCombat() && session && session->Done() && session->CameraCurrent();
    if (observe) ObserveCombat(*session, now);
    const bool suspended = observe && settings.UseGameCamera(combat);
    const bool requested = running && (enabled || routed) && !suspended;
    const char* inactive = !suspended ? "Off" : combat ? "Game camera in combat" : "Waiting for combat state";
    body_requested = requested;
    if (!requested) dismount_until = 0;
    if (!previous.empty() && session && session->Done() && (!running || now >= next_restore)) {
        std::erase_if(previous, [&](auto& old) { return old.Restore(*session); });
        next_restore = now + 200;
    }
    if (leaving && !releasing) {
        if (running && !requested && blend.Active() && blend.elapsed < .14
            && blend.NearHead(*session, player, 30., blend.travelled < 30.)) return;
        player.ReleaseViewBody();
        leaving = false;
    }
    if (!requested && !Active() && !player.HasOverrides()) {
        if (failed || status != inactive || (!running && session)) {
            // Toggling off during acquisition must not discard the warm
            // session. Prepare continues it and revalidates the live pawn.
            if (!running || failed) {
                fresh = running && player.issue;
                refreshing.reset();
                session.reset();
                player = {};
            }
            failed = releasing = false;
            next_check = 0;
            status = inactive;
        }
        if (running && now >= next_warm) Prepare(now, true);
        return;
    }
    if (!refresh_mount && now < next_check && (requested || releasing)) return;
    refresh_mount = false;
    const bool retired = session && session->Done() && !session->CameraCurrent();
    const bool check_owner = requested && Active() && !retired && !failed && !releasing;
    const auto ride = check_owner ? camera::PlayerView::Riding(*session, player.event, engine::bindings)
                                  : camera::PlayerView::Mount{};
    if (check_owner && mounted && !ride.state.address) {
        if (!dismount_until) {
            dismount_actor = player.actor;
            dismount_until = now + 1500;
        }
        const auto pawn = camera::PlayerView::ControllerPawn(*session);
        if (now < dismount_until && (!pawn.address || pawn == player.mount.horse)) {
            next_check = now + 10;
            return;
        }
    }
    bool changed = check_owner && (player.mount != ride || !player.Current(*session));
    if (retired || (dismount_until && now >= dismount_until)) dismount_until = 0;
    const bool maintain = now >= next_maintenance;
    const bool reconfigure = Active() && (modifier.settings.fov != settings.fov
        || (!mounted && modifier.settings.native_combat != NativeCombat()));
    if (retired || changed || !requested || failed || releasing || reconfigure) {
        // Keep the first-person body for the first few centimetres of a pullback.
        leaving = running && !requested && !retired && Active() && !failed && !releasing;
        entering = false;
        mounted = look_active = false;
        player.gameplay_until = 0;
        last_ride = last_player_view = 0;
        body_status = last_body_status = 0;
        // Revert the local profile before removing the modifiers that refresh it.
        releasing = !(leaving ? player.Detach(*session) : player.Restore(*session));
        const bool held = !retired && modifier.Active() && !modifier.Release(*session, player.proxy);
        releasing |= held;
        if (running && !retired && releasing
            && camera::PreviousView::Separate(player, modifier, camera::PlayerView::ControllerPawn(*session))) {
            previous.push_back({session->Camera(), std::move(player), std::move(modifier)});
            player = {};
            player.names = previous.back().player.names;
            player.previous_pool = previous.back().player.previous_pool;
            player.buffer = std::move(previous.back().player.buffer);
            modifier = {};
            changed = true;
            leaving = releasing = false;
        }
        if (releasing) {
            report(held ? "Camera modifier release pending" : !player.edits.empty()
                ? "Camera profile restoration pending" : "Body rotation restoration pending");
            next_check = now + 150;
            return;
        }
        if (retired || changed || !requested) {
            modifier = {};
            fresh = retired;
            if (retired || !running || failed || (!leaving && !session->ViewCurrent())) {
                player = {};
                session.reset();
            }
            failed = false;
            report(requested ? "Waiting for active character" : inactive);
            next_check = 0;
            // Rebind a different character or mount in the same game tick.
            if (!requested || !changed || !session) return;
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
    if (maintain) {
        next_maintenance = now + 250;
        const int result = body_status.load();
        if (result && result != last_body_status) {
            last_body_status = result;
            if (const auto* issue = BodyIssue(result)) runtime_log.emplace_back(std::string("First person: ") + issue);
            else runtime_log.emplace_back("First person: separate body, " + std::to_string(result) + " shadow meshes");
        }
    }
    if (mounted) {
        if (last_ride && now - last_ride < 500) {
            if (maintain && !entering) player.BindViewBody(*session);
            report("Mounted first person");
        } else {
            player.ReleaseViewBody();
            report("Waiting for mounted camera pass");
        }
        next_check = now + 80;
        return;
    }
    if (modifier.Active()) {
        if (!look_active || !player.pitch.Matches(*session, player.pitch.owner.address, player.pitch.pov)) {
            if (BindLook()) player.ResetFacing(*session);
        }
        indoors = camera::PlayerView::IndoorActive(*session, player.event, engine::bindings);
        if (maintain && !entering) player.BindViewBody(*session);
        next_check = now + 80;
        return;
    }
    if (!Prepare(now, false, check_owner ? &ride : nullptr)) return;
    // Prepare may just have resolved a new camera during an ongoing fight.
    if (NativeCombat() && !observe) {
        ObserveCombat(*session, now);
        if (settings.UseGameCamera(combat)) return;
    }
    // Keep the existing third-person view during name/component discovery.
    // Only hand over the profile once the new character is ready to bind.
    third::Tick(false);
    if (third::controlled || third::Active()) {
        report("Waiting for third-person camera restoration");
        next_check = now + 80;
        return;
    }
    indoors = !player.mount.rider.address && camera::PlayerView::IndoorActive(*session, player.event, engine::bindings);
    player.FitCamera(*session, &modifier.settings);
    if (player.actor != dismount_actor || player.mount.rider.address) dismount_until = 0;
    if (player.mount.rider.address) {
        const auto* error = BindLook();
        mounted = !error;
        entering = mounted;
        report(error ? error : "Waiting for mounted camera pass");
        next_check = now + (mounted ? 80 : 250);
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
        if (player.Restore(*session)) {
            report(error);
            player = {};
            session.reset();
            next_check = now + 5000;
        }
        else { failed = releasing = true; report("Camera restoration pending"); }
        return;
    }
    failed = !modifier.Apply(*session);
    if (failed) {
        releasing = !player.Restore(*session) || modifier.Active();
        report(releasing ? "Camera restoration pending" : "Waiting for gameplay camera modifiers");
    } else {
        entering = true;
        player.BindMovement(*session, engine::bindings);
        BindLook();
    }
    next_check = now + (failed ? 250 : 80);
}
}

#include "third_person.inl"

// Compare applied modes, not button requests or scroll samples. A failed
// acquisition must not animate an unrelated camera or restart every tick.
struct ViewState {
    enum Mode { Native, Third, First } mode = Native;
    ui_capture::Identity camera{}, pawn{}, horse{};
    bool indoors = false, fight = false;
    int activity = 0;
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
        if (!first) {
            current.overrides = third::overrides;
            if (third::routes[third::selected].mode == third::Route::Custom) current.activity = third::selected;
        }
        else if (!view::NativeCombat()) ObserveCombat(s, now);
        current.mode = first ? ViewState::First : ViewState::Third;
        current.camera = s.Camera();
        current.pawn = first ? view::player.actor : third::pawn;
        current.horse = first ? view::player.mount.horse : third::mount.horse;
        current.indoors = first ? view::indoors : third::indoors;
        current.fight = combat.value_or(false);
    }
    if (current != previous_view) {
        blend = {};
        const auto& route = current.mode == ViewState::Native ? previous_view : current;
        auto* s = route.mode == ViewState::First ? view::session.get() : third::session.get();
        const bool same_eyes = first && previous_view.mode == ViewState::First && previous_view.pawn == current.pawn
            && previous_view.horse == current.horse;
        if (!same_eyes && !(first && view::dismount_until) && s && s->Done() && s->Camera() == route.camera && s->CameraCurrent()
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
    if (first && view::entering && (!view::mounted || view::last_ride)
        && (!blend.Active() || blend.elapsed >= blend.duration - .03
            || blend.NearHead(*view::session, view::player, 36., blend.started && blend.remaining <= 36.))) {
        view::player.BindViewBody(*view::session);
        view::entering = false;
    }
}

void Tick() {
    const bool running = runtime_active.load();
    const auto now = GetTickCount64();
    third::Select(now, running);
    view::routed = third::routes[third::selected].mode == third::Route::First;
    const bool first = view::enabled || view::routed;
    if (!running) third::Tick(false);
    else if (first && (third::controlled || third::Active())) third::Tick(!view::NativeCombat());
    view::Tick(running);
    // A combat handoff goes straight to vanilla, even with third-person overrides saved.
    if (running && !first) third::Tick(!view::Active() && (view::leaving || !view::player.HasOverrides()));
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
