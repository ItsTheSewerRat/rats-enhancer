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

constexpr const char* activities[]{"Default", "Walking", "Jogging", "Running", "Combat"};
constexpr const char* modes[]{"Use default", "Game camera", "Third person", "First person"};
using Route = Modifier::Route;
std::array<Route, 5> routes{};
bool dynamic = false;
Modifier::Activity activity;
std::atomic<bool> remove_bars{};
std::atomic<int> bars_status{};
int selected = 0;
constexpr char bars_key[] = "Camera.Cutscene.RemoveSideBars";

void Select(ULONGLONG now, bool running) {
    const int next = activity.Select(now, running && dynamic && !view::enabled);
    if (selected == next) return;
    selected = next;
    next_check = view::next_check = 0;
}

void Config(const char* section, bool save, size_t edited = 0) {
    const auto field = [&](const char* key, auto& item) {
        if (save) rats::config::Set(section, key, item);
        else rats::config::Get(section, key, item);
    };
    if (!save) {
        field(Modifier::key, enabled);
        field(Modifier::unlock_key, settings.unlock_pitch);
        field(Modifier::dynamic_key, dynamic);
        bool bars = false;
        field(bars_key, bars);
        remove_bars = bars;
    }
    for (size_t i = 0; i < routes.size(); ++i) {
        if (save && i != edited) continue;
        const auto prefix = i ? std::string("Camera.Dynamic.") + activities[i] + "." : std::string{};
        auto& cfg = i ? routes[i].custom : settings;
        const auto value = [&](const char* key, auto& item) { field((prefix + key).c_str(), item); };
        if (i) {
            value("Mode", routes[i].mode);
            routes[i].mode = std::clamp(routes[i].mode, 0, int(Route::First));
            if (!save) cfg = settings;
        }
        if (!i) value("Camera.ThirdPerson.NativeDuringCombat", cfg.native_combat);
        value("Camera.ThirdPerson.FOV.Enabled", cfg.fov_enabled);
        value("Camera.ThirdPerson.FOV", cfg.fov);
        value("Camera.ThirdPerson.PreventSprintZoom", cfg.prevent_sprint);
        value("Camera.ThirdPerson.Tilt", cfg.tilt);
        value("Camera.ThirdPerson.Distance", cfg.distance);
        value("Camera.ThirdPerson.Framing", cfg.framing);
        for (const auto& axis : Modifier::axes) {
            auto& range = cfg.*axis.field;
            value(axis.close_key, range.close);
            value(axis.distant_key, range.distant);
        }
        Modifier::Clamp(&cfg);
    }
}

bool Active() { return modifier.Active() || !player.edits.empty(); }
std::unique_ptr<ui_capture::Session> refresh;
ui_capture::Identity refreshed{};
const char* profile_status = nullptr;
camera::PlayerView::ThirdProfile profile;
bool indoors = false;
bool controlled = false;
std::array<bool, 6> overrides{};
camera::PlayerView::Mount mount{};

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
    if ((!tilt_active && !view::look_active && !blend.Active()) || !runtime_active.load()) return;
    engine::ReadScope reads;
    if (!engine::IsGameThread() || GetCurrentThreadId() != dispatch.thread) return;
    if (view::look_active && view::session) {
        const auto& pitch = view::player.pitch;
        const auto now = GetTickCount64();
        const bool bridging = now < view::dismount_until && view::player.actor == view::dismount_actor;
        if (manager == pitch.owner.address && pov == pitch.pending && pov) {
            // Correct the incoming rider view without advancing the handoff twice.
            view::player.ApplyView(*view::session, manager, pov, view::modifier.settings, dt, view::mounted || bridging);
        } else if (manager == pitch.owner.address && pov == pitch.pov) {
            bool local = view::player.ApplyView(*view::session, manager, pov, view::modifier.settings, dt, !view::mounted && bridging);
            if (!view::mounted) {
                if (local && (bridging || view::player.movement.landing > 0)) blend = {};
            } else if (local) {
                view::last_ride = now;
            } else {
                // Never use the temporary third-person POV as a blend target.
                view::refresh_mount = true;
                if (bridging || (view::last_ride && now - view::last_ride < 100)) {
                    local = view::player.ApplyView(*view::session, manager, pov, view::modifier.settings, dt, true);
                    if (local) blend = {};
                }
            }
            view::last_player_view = local ? now : 0;
        }
    }
    if (!view::look_active && tilt_active && session) {
        if (profile.center && !mount.state.address && !combat.value_or(false))
            player.CenterView(*session, manager, pov, dt);
        if (player.pitch.degrees && player.pitch.Apply(*session, manager, pov)) last_tilt = GetTickCount64();
    }
    if (blend.Active()) {
        const auto valid = [](const auto& source) {
            return source && source->Done() && source->Camera() == blend.camera;
        };
        if (GetTickCount64() >= blend_until) blend = {};
        else if (controlled && valid(session)) blend.Apply(*session, manager, pov, dt);
        else if (valid(view::session)) blend.Apply(*view::session, manager, pov, dt);
        else if (valid(session)) blend.Apply(*session, manager, pov, dt);
        else blend = {};
    }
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
    auto wanted = routes[selected].Resolve(settings, enabled);
    const bool requested = running && wanted.Enabled();
    if (!requested && (!session || (!controlled && !Active() && session->Done() && runtime_active.load()))) return;
    const auto now = GetTickCount64();
    const auto previous_combat = combat;
    if (requested && controlled && session) ObserveCombat(*session, now);
    if (requested && now < next_check && combat == previous_combat) return;
    tilt_active = false;
    player.pitch = {};
    next_check = now + 1000;
    const bool retired = session && session->Done() && !session->CameraCurrent();
    if (!requested || retired) {
        if (!player.Detach(*session)
            || (!retired && modifier.Active() && !modifier.Release(*session, player.proxy))) {
            status = "Camera restoration pending";
            return;
        }
        refresh.reset();
        refreshed = {};
        profile_status = nullptr;
        profile = {};
        indoors = false;
        controlled = false;
        mount = {};
        // A completed session can validate the blend back to vanilla and
        // supply the next camera mode without another object scan.
        if (retired || !runtime_active.load() || !session->Done() || !session->ViewCurrent()) session.reset();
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
        const auto* cached = view::session && view::session->Done() && view::session->ViewCurrent()
            ? view::session.get() : camera_controls::session.get();
        session->BeginCameraBinding(cached ? cached : ui_binding_capture.get(), true);
        player.names = view::player.names;
        player.previous_pool = view::player.previous_pool;
        status = "Finding gameplay camera";
    }
    auto& s = *session;
    if (!s.Done()) s.Step();
    if (!s.Done()) { next_check = 0; return; }
    if (!s.ViewCurrent()) {
        if (!Active()) { session.reset(); modifier = {}; player = {}; pawn = {}; next_player = 0; controlled = false; }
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
    if (!controlled) ObserveCombat(s, now);
    if (now >= next_player || refresh || wanted.Profile(indoors) != profile) {
        const auto current = camera::PlayerView::ControllerPawn(s);
        mount = camera::PlayerView::Riding(s, reinterpret_cast<Modifier::ProcessEvent>(modifier.dispatch), engine::bindings);
        const bool changed = current.address != pawn.address || current.serial != pawn.serial;
        const bool inside = current.address && camera::PlayerView::IndoorActive(s,
            reinterpret_cast<Modifier::ProcessEvent>(modifier.dispatch), engine::bindings);
        const auto next = wanted.Profile(inside);
        if (changed || next != profile || ((player.framing.ready || !player.edits.empty()) && !player.Current(s))) {
            if (!player.Detach(s)) {
                status = "Camera profile restoration pending";
                return;
            }
            player.framing = {};
        }
        if ((changed || inside) && modifier.Active() && !modifier.Release(s, player.proxy)) {
            status = "Camera restoration pending";
            last_zoom = -1;
            return;
        }
        if (changed || indoors != inside) {
            modifier.scroll = {};
            refresh.reset();
            refreshed = {};
        }
        pawn = current;
        indoors = inside;
        profile = next;
        profile_status = nullptr;
        const bool need_profile = profile.sprint || profile.indoor || (profile.center && !mount.state.address);
        if (!need_profile) refresh.reset();
        if (pawn.address && need_profile && player.edits.empty() && !player.framing.ready) {
            if (!refresh) {
                profile_status = player.Bind(s, modifier, true);
                if (!profile_status && !player.Attach(s, {}, &profile)) {
                    player.framing = {};
                    profile_status = indoors ? "Indoor camera profile unavailable"
                        : profile.sprint ? "Sprint camera profile unavailable" : "Camera centering unavailable";
                }
                if (profile_status && !player.edits.empty()) profile_status = "Camera profile readback failed";
                if (profile_status && player.edits.empty() && !refreshed.address) {
                    refresh = CreateWidgetSession(false);
                    if (refresh) {
                        refreshed = pawn;
                        refresh->BeginCameraBinding(&s, true, false);
                    }
                }
            }
            if (refresh) {
                profile_status = "Refreshing camera profile";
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
        next_player = refresh ? now : now + 80;
    }
    if (!pawn.address) { status = "Waiting for the local player"; next_check = now + 80; return; }
    double zoom = 0;
    const char* message = indoors ? "Indoor camera overrides active" : "Camera overrides active";
    // Indoor distance and framing interpolate in the profile itself. Only
    // the final view tilt needs a separate sample of the Interior channel.
    const bool sample_zoom = wanted.NeedsZoom() && (!indoors || (wanted.tilt && wanted.pitch.close != wanted.pitch.distant));
    if (sample_zoom) {
        std::optional<float> sample;
        if (zoom_ready && indoors && !profile_status) sample = modifier.Zoom(s, player.indoor_zoom);
        if (zoom_ready && !indoors && player.FindNames(s, true)) sample = modifier.Zoom(s, player.names[camera::PlayerView::Ground]);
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
        if (!combat) { pitch = 0.; message = "View tilt waiting for combat state"; }
        else if (*combat) pitch = 0.;
    }
    const auto previous_route = player.tilt_route;
    const auto previous_type = player.tilt_type;
    const bool center = profile.center && player.framing.ready && !mount.state.address && !combat.value_or(false);
    const auto* tilt_error = player.Tilt(s, pawn, pitch, center);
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
        if (pitch && (!last_tilt || now-last_tilt > 500)) message = "View tilt waiting for local camera pass";
    }
    if (!indoors && (!modifier.Active() || !wanted.SameModifier(applied, zoom, last_zoom))) {
        if (modifier.Active() && !modifier.Release(s)) { status = "Camera restoration pending"; last_zoom = -1; return; }
        if (wanted.UsesModifier()) {
            uint32_t flags = 0;
            if (const auto error = modifier.Prepare(s, engine::bindings, &flags, wanted, zoom)) { status = error; return; }
            if (!modifier.Apply(s)) { status = "Camera rejected a modifier"; last_zoom = -1; return; }
            applied = wanted;
            last_zoom = zoom;
        }
    }
    status = profile_status ? profile_status : message;
    overrides = {wanted.distance, wanted.framing, wanted.fov_enabled, wanted.Tilting(), wanted.prevent_sprint, wanted.native_combat};
    controlled = true;
    next_check = sample_zoom || wanted.Tilting() || refresh ? 0 : now + 80;
}
}
