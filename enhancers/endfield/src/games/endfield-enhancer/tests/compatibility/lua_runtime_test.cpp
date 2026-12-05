#define NOMINMAX
#include "../../ui/ui_visibility.hpp"
#include "../../camera/camera.hpp"
#include "../../camera/puzzle_phase_transition.hpp"
#include "../../core/hook_recovery.hpp"
#include <iostream>
#include <stdexcept>

extern "C" __declspec(dllexport) const char* const NAME = "Enhancer safeguard tests";

// Supply the ReShade host exports used by callbacks in this standalone process.
extern "C" __declspec(dllexport) bool ReShadeGetConfigValue(
    void*, reshade::api::effect_runtime*, const char*, const char*, char*, size_t*) {
  return false;
}

extern "C" __declspec(dllexport) void ReShadeLogMessage(void*, int, const char* message) {
  std::cerr << message << '\n';
}
extern "C" __declspec(dllexport) void ReShadeSetConfigValue(
    void*, reshade::api::effect_runtime*, const char*, const char*, const char*) {}

#define CHECK(condition) do { if (!(condition)) throw std::runtime_error(#condition); } while (false)

int main() {
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
  reshade::internal::get_reshade_module_handle(GetModuleHandleW(nullptr));
  using namespace endfield;
  using compatibility::Feature;
  try {
    {
      static unsigned resolve_calls = 0;
      enhancer::detail::api_ready = true;
      enhancer::detail::thread_attached = true;
      enhancer::detail::domain_get = []() -> void* { ++resolve_calls; return nullptr; };
      lod::requested.store(true);
      ui_visibility::OnPresent();
      CHECK(resolve_calls > 0 && !ui_visibility::unavailable.load());
      const auto first_attempt = resolve_calls;
      ui_visibility::OnPresent();
      CHECK(resolve_calls == first_attempt);
      lod::requested.store(false);
      lod::detail::force_lod_dirty.store(true);
      ui_visibility::OnPresent();
      CHECK(resolve_calls == first_attempt && !lod::detail::force_lod_dirty.load());
      enhancer::detail::api_ready = false;
      enhancer::detail::thread_attached = false;
      enhancer::detail::domain_get = nullptr;
    }
    // Capture is opt-in, bounded, and does not carry late scopes into a new run.
    {
      namespace capture=performance_capture;
      auto& counter=capture::counters[static_cast<size_t>(capture::Job::UiBridge)];
      { const capture::Measure idle(capture::Job::UiBridge); }
      CHECK(counter.count.load()==0);
      capture::requested=true;capture::Poll(nullptr);
      CHECK(capture::active.load()!=0);
      { const capture::Measure sample(capture::Job::UiBridge);Sleep(2); }
      CHECK(counter.count.load()==1 && counter.peak.load()>=1000 && counter.slow.load()==1);
      auto late=std::make_unique<capture::Measure>(capture::Job::UiBridge);
      capture::deadline=capture::Clock::now();capture::Poll(nullptr);
      CHECK(capture::active.load()==0);
      capture::requested=true;capture::Poll(nullptr);late.reset();
      CHECK(counter.count.load()==0);
      capture::deadline=capture::Clock::now();capture::Poll(nullptr);
    }
    // Per-element rules inherit live group changes, but an explicit override is
    // independent. Notification reveal must never leak into unsupported widgets.
    {
      ui_visibility::AutoHideElement group{"test", "test", 128, false};
      ui_visibility::HudElement button{"test", "test", 128, "MainHud", ""};
      CHECK(!ui_visibility::EffectiveRule(button,group).auto_hide);
      group.settings.auto_hide=true;
      group.settings.reveal_notification=true;
      group.settings.reveal_group_hover=true;
      group.settings.idle_seconds=27;
      CHECK(ui_visibility::EffectiveRule(button,group).auto_hide);
      CHECK(ui_visibility::EffectiveRule(button,group).idle_seconds==27);
      CHECK(ui_visibility::EffectiveRule(button,group).reveal_group_hover);
      CHECK(ui_visibility::RuleSpec(group.settings,128,true).find("revealGroupHover=true")!=std::string::npos);
      CHECK(ui_visibility::RuleSpec(group.settings,128,true).find("revealNotification=true")!=std::string::npos);
      CHECK(ui_visibility::RuleSpec(group.settings,128,false).find("revealNotification=false")!=std::string::npos);
      CHECK(ui_visibility::detail::VisibilityUpdateScript(1024,"nil").find("pcall(s.set,1024,nil)")!=std::string::npos);
      CHECK(ui_visibility::detail::VisibilityUpdateScript(1024,"{detailed=true}").find("pcall(s.set,1024,{detailed=true})")!=std::string::npos);
      button.settings.override_group=true;
      group.settings.hidden=true;
      CHECK(!ui_visibility::EffectiveRule(button,group).hidden);
      CHECK(!ui_visibility::EffectiveRule(button,group).auto_hide);
      button.settings.override_group=false;
      CHECK(ui_visibility::EffectiveRule(button,group).hidden);
      CHECK(ui_visibility::LegacyGroupHide(128)==&ui_visibility::hide_menu_buttons);
      CHECK(ui_visibility::LegacyGroupHide(4096)==nullptr);
      button.id="UID";group.settings.hidden=false;
      ui_visibility::hide_uid=1.f;
      CHECK(ui_visibility::EffectiveRule(button,group).hidden);
      button.settings.override_group=true;
      CHECK(!ui_visibility::EffectiveRule(button,group).hidden);
      ui_visibility::hide_uid=0.f;
      // An old utility Hide can coexist with all-new wheel defaults disabled.
      // Clearing it must update the serialized Setting cache and its binding,
      // without changing another element's independently saved Hide choice.
      group.settings={};button.settings={};button.id="UtilityButton";
      renodx::utils::settings::Setting wheel_hide{
          .key="HideUtilityWheel",.binding=&ui_visibility::hide_utility,
          .value_type=renodx::utils::settings::SettingValueType::INTEGER};
      renodx::utils::settings::Setting uid_hide{
          .key="HideUID",.binding=&ui_visibility::hide_uid,
          .value_type=renodx::utils::settings::SettingValueType::INTEGER};
      renodx::utils::settings::Settings legacy_settings{&wheel_hide,&uid_hide};
      auto* original_settings=renodx::utils::settings::settings;
      renodx::utils::settings::settings=&legacy_settings;
      wheel_hide.Set(1.f)->Write();uid_hide.Set(1.f)->Write();
      CHECK(!group.settings.hidden && !group.settings.auto_hide);
      CHECK(ui_visibility::EffectiveRule(button,group).hidden);
      ui_visibility::ClearLegacyElementHide(button);
      CHECK(wheel_hide.GetValue()==0.f && ui_visibility::hide_utility==0.f);
      CHECK(!ui_visibility::EffectiveRule(button,group).hidden);
      CHECK(uid_hide.GetValue()==1.f && ui_visibility::hide_uid==1.f);
      renodx::utils::settings::settings=original_settings;
      ui_visibility::hide_uid=0.f;
    }
    CHECK(puzzle_phase_transition::enabled == 0.f);
    puzzle_phase_transition::OnPresent();
    CHECK(!puzzle_phase_transition::installed && !puzzle_phase_transition::active.load());
    CHECK(!puzzle_phase_transition::TrySkip(nullptr));
    // Ownership conflicts leave cleanup pending and never overwrite the entry.
    std::array<uint8_t, 32> foreign_entry{};
    foreign_entry[0] = 1;
    puzzle_phase_transition::entry = foreign_entry.data();
    puzzle_phase_transition::installed = true;
    puzzle_phase_transition::active.store(true);
    puzzle_phase_transition::Shutdown();
    CHECK(puzzle_phase_transition::installed && puzzle_phase_transition::unavailable);
    CHECK(!puzzle_phase_transition::active.load() && foreign_entry[0] == 1);
    puzzle_phase_transition::installed = false;
    puzzle_phase_transition::unavailable = false;
    puzzle_phase_transition::entry = nullptr;
    // Standard cap values must not activate limiting or Streamline hooks.
    CHECK(enhancer::fps_limit == 120.f && enhancer::frame_generation_fps_limit == 240.f);
    CHECK(enhancer::background_fps_limit == 60.f);
    CHECK(enhancer::GetActiveFpsLimit(true) == 0.f);
    CHECK(enhancer::GetActiveFpsLimit(false) == 0.f);
    CHECK(!enhancer::TryInstallStreamlineHook(nullptr));
    enhancer::fps_limit_enabled = 1.f;
    CHECK(enhancer::GetActiveFpsLimit(true) == 120.f);
    enhancer::fps_limit_enabled = 0.f;
    enhancer::background_fps_limit_enabled = 1.f;
    CHECK(enhancer::GetActiveFpsLimit(false) == 60.f);
    enhancer::background_fps_limit_enabled = 0.f;
    enhancer::detail::frame_generation_presenting.store(true);
    enhancer::detail::frame_generation_paused.store(false);
    CHECK(enhancer::GetActiveFpsLimit(true) == 0.f);
    enhancer::frame_generation_fps_limit_enabled = 1.f;
    CHECK(enhancer::GetActiveFpsLimit(true) == 240.f);
    enhancer::frame_generation_fps_limit_enabled = 0.f;
    enhancer::detail::frame_generation_presenting.store(false);
    static int game_ticks = 0, managed_calls = 0;
    ui_visibility::detail::tick = [](void*, float, enhancer::detail::MethodInfo*) { ++game_ticks; };
    enhancer::detail::runtime_invoke = [](auto, void*, void**, void**) -> void* { ++managed_calls; return nullptr; };
    CHECK(tracker::enabled == 0.f && !tracker::track_in_background);
    CHECK(utility_wheel::enabled == 0.f);
    utility_wheel::tools_page = 0.f;
    utility_wheel::page_order = 5.f;
    utility_wheel::remember_page = 0.f;
    utility_wheel::PublishConfiguration();
    CHECK(utility_wheel::configuration.load() == (6u | (5u << 3)));
    CHECK(utility_wheel::UpdateScript().find("local page_mask=6;local page_order=5;local remember_page=false") != std::string::npos);
    utility_wheel::page_order = std::numeric_limits<float>::quiet_NaN();
    utility_wheel::PublishConfiguration();
    CHECK(utility_wheel::configuration.load() == 6u);
    utility_wheel::tools_page = utility_wheel::remember_page = 1.f;
    utility_wheel::page_order = 0.f;
    utility_wheel::PublishConfiguration();
    CHECK(utility_wheel::configuration.load() == (7u | 64u));
    ui_visibility::OnPresent();
    CHECK(!ui_visibility::detail::installed && !ui_visibility::unavailable.load());
    // An unchanged disabled configuration must not allocate/replace the full
    // serialized catalog at the next render-thread polling interval.
    const auto* published_config=ui_visibility::auto_hide_spec.data();
    Sleep(260);
    ui_visibility::OnPresent();
    CHECK(ui_visibility::auto_hide_spec.data()==published_config);
    CHECK(!tracker::requested.load() && !utility_wheel::requested.load());
    CHECK(managed_calls == 0);
    tracker::hud_action = "queued navigation";
    tracker::hud_command = "must never execute";
    ui_visibility::detail::tracker_scan_pending = true;
    ui_visibility::detail::HookedTick(nullptr, 0.f, nullptr);
    CHECK(game_ticks == 1 && managed_calls == 0);
    CHECK(tracker::hud_action.empty() && tracker::hud_command.empty());
    CHECK(!ui_visibility::detail::tracker_scan_pending);
    CHECK(ui_visibility::detail::idle_ready.load());
    // Saved numeric camera values remain inert until their own switch is enabled.
    camera::height = 2.f;
    camera::zoom_limit = 3.f;
    camera::OnPresent();
    CHECK(camera::detail::last_requested_hooks == 0);
    CHECK(camera::camera_collision == 0.f && !camera::detail::ReadValues().camera_collision);
    CHECK(camera::collision_overhead_height == 2.5f);
    CHECK(camera::collision_recovery_delay == 3.f);
    CHECK(camera::isometric_distance == 8.f && camera::top_down_distance == 8.f);
    CHECK(!camera::detail::collision::sphere_cast);
    CHECK(camera::detail::ReadValues().height == 0.f && camera::detail::ReadValues().zoom_limit == 1.f);
    camera::height_enabled = 1.f;
    camera::OnPresent();
    CHECK(camera::detail::last_requested_hooks == 1);
    CHECK(camera::detail::ReadValues().height == 2.f);
    camera::horizontal_enabled = camera::distance_enabled = 1.f;
    camera::pitch_enabled = camera::yaw_enabled = camera::roll_enabled = 1.f;
    camera::horizontal = 3.f; camera::distance = 4.f;
    camera::pitch = 5.f; camera::yaw = 6.f; camera::roll = 7.f;
    for (int mode = 1; mode <= 3; ++mode) {
      camera::first_person = mode == 1 ? 1.f : 0.f;
      camera::isometric = mode >= 2 ? 1.f : 0.f;
      camera::isometric_mode = mode == 3 ? 1.f : 0.f;
      camera::OnPresent();
      const auto special = camera::detail::ReadValues();
      CHECK(special.height == 0 && special.horizontal == 0 && special.distance == 0);
      CHECK(special.pitch == 0 && special.yaw == 0 && special.roll == 0);
      CHECK(special.eye_height == .05f && special.isometric_distance == 8.f);
    }
    // Every source/destination pair preserves preferences and restores the source.
    camera::third_person_in_combat = 1.f;
    camera::first_person_movement = 1.f;
    camera::top_down_distance = 9.f;
    camera::isometric_distance = 12.f;
    for (int source = 0; source < 4; ++source) {
      for (int destination = 0; destination < 4; ++destination) {
        camera::first_person = source == 1;
        camera::isometric = source >= 2;
        camera::isometric_mode = source == 3;
        camera::combat_view = static_cast<float>(destination);
        camera::OnPresent();
        camera::detail::combat_suppressed = true;
        const auto combat = camera::detail::ReadValues();
        const auto configured = camera::detail::ReadValues(true);
        CHECK(combat.first_person == (destination == 1));
        CHECK(combat.isometric == (destination >= 2));
        CHECK(combat.isometric_arpg == (destination == 3));
        CHECK(combat.height == (destination == 0 ? 2.f : 0.f));
        CHECK(combat.first_person_movement);
        CHECK(configured.first_person == (source == 1));
        CHECK(configured.isometric == (source >= 2));
        if (destination >= 2) CHECK(combat.isometric_distance == (destination == 2 ? 9.f : 12.f));
        if (source == 1 || destination == 1) CHECK(camera::detail::last_requested_hooks & (1u << 22));
        if (source >= 2 || destination >= 2) CHECK(camera::detail::last_requested_hooks & (1u << 17));
        camera::detail::combat_suppressed = false;
        CHECK(camera::detail::ReadValues().first_person == configured.first_person);
        CHECK(camera::detail::ReadValues().isometric == configured.isometric);
      }
    }
    camera::third_person_in_combat = camera::combat_view = camera::first_person_movement = 0.f;
    camera::isometric_distance = camera::top_down_distance = 8.f;
    camera::first_person = camera::isometric = camera::isometric_mode = 0.f;
    camera::OnPresent();
    const auto restored_offsets = camera::detail::ReadValues();
    CHECK(restored_offsets.height == 2 && restored_offsets.horizontal == 3 && restored_offsets.distance == 4);
    CHECK(restored_offsets.pitch == 5 && restored_offsets.yaw == 6 && restored_offsets.roll == 7);
    camera::horizontal_enabled = camera::distance_enabled = 0.f;
    camera::pitch_enabled = camera::yaw_enabled = camera::roll_enabled = 0.f;
    camera::height_enabled = 0.f;
    camera::zoom_limit_enabled = 1.f;
    camera::OnPresent();
    CHECK(camera::detail::last_requested_hooks == 7);
    CHECK(camera::detail::ReadValues().height == 0.f && camera::detail::ReadValues().zoom_limit == 3.f);
    camera::zoom_limit_enabled = 0.f;
    camera::detail::freecam::requested = true;
    camera::OnPresent();
    CHECK(camera::detail::last_requested_hooks == (1u | (1u << 3) | (1u << 4) | (1u << 9) | (1u << 10) | (1u << 11)));
    CHECK(camera::detail::ReadValues().enabled);
    camera::detail::freecam::requested = false;
    camera::OnPresent();
    CHECK(camera::detail::last_requested_hooks == 0);
    camera::detail::gc_target = [](uint32_t) -> void* { return nullptr; };
    camera::detail::push_state = [](void*, void*, enhancer::detail::MethodInfo*) {};
    camera::detail::cleanup_requested.store(true);
    camera::detail::combat_hold.active = true;
    camera::detail::combat_suppressed = true;
    camera::detail::freecam::owns_mask = true;
    camera::detail::HookedPush(nullptr, nullptr, nullptr);
    CHECK(!camera::detail::combat_hold.active && !camera::detail::combat_suppressed.load());
    CHECK(!camera::detail::cleanup_ready.load()); // A failed input-mask restoration retains cleanup.
    camera::detail::freecam::owns_mask = false;
    camera::detail::HookedPush(nullptr, nullptr, nullptr);
    CHECK(camera::detail::cleanup_ready.load());
    camera::detail::cleanup_requested.store(false);
    // Disabling first person must finish its outgoing blend before cleanup.
    camera::detail::installed = true;
    camera::detail::installed_hooks = 1u | (1u << 3) | (1u << 4);
    camera::first_person = 0.f;
    camera::fov_override = 0.f;
    camera::smooth_transition = 1.f;
    camera::detail::perspective_visible.store(true);
    camera::OnPresent();
    CHECK(!camera::detail::cleanup_requested.load());
    CHECK(!camera::detail::cleanup_ready.load());
    camera::detail::perspective_visible.store(false);
    camera::OnPresent();
    CHECK(camera::detail::cleanup_requested.load());
    // Disabling smoothing requests cleanup even with a visible first-person view.
    camera::detail::cleanup_requested.store(false);
    camera::detail::perspective_visible.store(true);
    camera::smooth_transition = 0.f;
    camera::OnPresent();
    CHECK(camera::detail::cleanup_requested.load());
    camera::detail::installed = false;
    camera::detail::installed_hooks = 0;
    camera::detail::cleanup_requested.store(false);
    camera::detail::perspective_visible.store(false);
    tracker::enabled = 1.f;
    tracker::track_in_background = true;

    // Camera position and orientation load together, never movement preferences.
    namespace saved_camera = camera::detail::bookmarks;
    camera::Vec3 saved_position{1, 2, 3};
    float saved_yaw = 4, saved_pitch = 5, saved_roll = 6;
    camera::detail::freecam::movement_mode = 2;
    camera::detail::freecam::hold_right_mouse = 1;
    camera::detail::freecam::speed = 17;
    saved_camera::payload = {};
    saved_camera::payload.name = "Test";
    saved_camera::payload.parts = 3;
    saved_camera::payload.pose = {{10, 20, 30}, 40, 50, 60};
    saved_camera::command = saved_camera::Command::Load;
    saved_camera::Tick(&saved_position, &saved_yaw, &saved_pitch, &saved_roll);
    CHECK(saved_camera::command == saved_camera::Command::Done);
    CHECK(saved_position.x == 10 && saved_position.y == 20 && saved_position.z == 30);
    CHECK(saved_yaw == 40 && saved_pitch == 50 && saved_roll == 60);
    saved_camera::payload.parts = 3;
    saved_camera::payload.pose.position = {99, 99, 99};
    saved_camera::command = saved_camera::Command::Load;
    saved_camera::Tick(&saved_position, &saved_yaw, &saved_pitch, &saved_roll);
    CHECK(saved_position.x == 99 && saved_yaw == 40 && saved_pitch == 50 && saved_roll == 60);
    CHECK(camera::detail::freecam::movement_mode == 2 && camera::detail::freecam::hold_right_mouse == 1
          && camera::detail::freecam::speed == 17);
    saved_camera::command = saved_camera::Command::Capture;
    saved_camera::Cancel();
    CHECK(saved_camera::command == saved_camera::Command::Failed);
    saved_camera::command = saved_camera::Command::Idle;

    // A UI script failure must leave the shared bridge and other consumers usable.
    compatibility::Reject(Feature::Ui, "Test UI script failure");
    CHECK(!compatibility::Allowed(Feature::Ui));
    CHECK(compatibility::Allowed(Feature::LuaBridge));
    CHECK(compatibility::Allowed(Feature::Tracker));
    CHECK(compatibility::Allowed(Feature::Facilities));
    CHECK(compatibility::Allowed(Feature::UtilityWheel));
    CHECK(compatibility::Allowed(Feature::FieldPlayer));
    compatibility::Reject(Feature::FieldPlayer, "Test player script failure");
    CHECK(compatibility::Allowed(Feature::LuaBridge) && compatibility::Allowed(Feature::Tracker));
    CHECK(!ui_visibility::unavailable.load());

    // A failed bridge blocks its consumers immediately, without changing user preferences.
    compatibility::Reject(Feature::LuaBridge, "Test bridge failure");
    tracker::requested.store(true);
    ui_visibility::detail::HookedTick(nullptr, 0.f, nullptr);
    CHECK(game_ticks == 2 && managed_calls == 0 && !tracker::requested.load());
    CHECK(tracker::enabled == 1.f && tracker::track_in_background);
    // Exercise actual readback lifecycle with mock engine callbacks. Pending
    // requests retain both roots; GPU errors and disposal failures never drop
    // ownership early or read invalid/expired request bytes.
    namespace readback = camera::detail::lens_probe::geometry_readback;
    static bool readback_done = false, readback_error = true, dispose_fails = true;
    static int roots_freed = 0, disposals = 0, reads = 0;
    const auto saved_target = camera::detail::gc_target;
    const auto saved_free = camera::detail::gc_free;
    const auto saved_invoke = camera::detail::runtime_invoke;
    const auto saved_dispose = camera::detail::mesh_runtime::mesh_buffer_dispose;
    camera::detail::gc_target = [](uint32_t handle) -> void* { return reinterpret_cast<void*>(static_cast<uintptr_t>(handle)); };
    camera::detail::gc_free = [](uint32_t) { ++roots_freed; };
    camera::detail::runtime_invoke = [](auto, void*, void**, void** exception) -> void* {
      ++disposals;
      if (dispose_fails) *exception = reinterpret_cast<void*>(1);
      return nullptr;
    };
    camera::detail::mesh_runtime::mesh_buffer_dispose = reinterpret_cast<enhancer::detail::Il2CppMethod>(1);
    readback::is_done = [](void*) { return readback_done; };
    readback::has_error = [](void*) { return readback_error; };
    readback::layer_count = [](void*) { return 1; };
    readback::layer_size = [](void*) { return 8; };
    readback::data_raw = [](void*, int) -> void* { ++reads; return nullptr; };
    readback::pending.emplace_back();
    readback::pending.back().mesh.handle = 1;
    readback::pending.back().buffer.handle = 2;
    readback::pending.back().submitted = true;
    readback::pending.back().serial = GetTickCount64();
    readback::Poll();
    CHECK(readback::active.load() && roots_freed == 0 && disposals == 0);
    readback_done = true;
    readback::Poll();
    CHECK(readback::pending.front().consumed && roots_freed == 0 && reads == 0);
    readback::Poll();
    CHECK(readback::active.load() && roots_freed == 0 && disposals == 1);
    dispose_fails = false;
    readback::Poll();
    CHECK(!readback::active.load() && roots_freed == 2 && disposals == 2);
    readback_error = false;
    readback::pending.emplace_back();
    readback::pending.back().submitted = true;
    readback::pending.back().bytes = 16; // Returned eight bytes must be rejected.
    readback::Poll();
    CHECK(readback::active.load() && reads == 0);
    readback::Poll();
    CHECK(!readback::active.load() && readback::pending.empty());
    camera::detail::gc_target = saved_target;
    camera::detail::gc_free = saved_free;
    camera::detail::runtime_invoke = saved_invoke;
    camera::detail::mesh_runtime::mesh_buffer_dispose = saved_dispose;
    // Render-time transform and matrix must agree for transform-based culling;
    // the next input tick restores horizontal controls. First person is separate.
    static camera::Quat transform_rotation{};
    static std::array<float, 16> render_matrix{};
    static int matrix_resets = 0;
    camera::detail::motion::set_view_matrix = reinterpret_cast<enhancer::detail::Il2CppMethod>(1);
    camera::detail::motion::reset_view_matrix = reinterpret_cast<enhancer::detail::Il2CppMethod>(2);
    camera::detail::movement::component_transform = reinterpret_cast<enhancer::detail::Il2CppMethod>(3);
    camera::detail::runtime_invoke = [](auto method, void*, void** args, void**) -> void* {
      if (method == camera::detail::motion::set_view_matrix)
        std::memcpy(render_matrix.data(), args[0], sizeof(render_matrix));
      if (method == camera::detail::motion::reset_view_matrix) ++matrix_resets;
      return reinterpret_cast<void*>(4);
    };
    camera::detail::gc_target = [](uint32_t) -> void* { return reinterpret_cast<void*>(4); };
    camera::detail::motion::camera_root = 1;
    camera::detail::motion::set_position = [](void*, const camera::Vec3*) {};
    camera::detail::motion::set_rotation = [](void*, const camera::Quat* value) { transform_rotation = *value; };
    camera::detail::motion::input_view = {0, 0, 0, 1};
    const auto tilted = camera::AxisAngle({1, 0, 0}, 55);
    camera::detail::motion::isometric_capture = true;
    camera::detail::motion::ApplyView(reinterpret_cast<void*>(4), {0, 20, -20}, tilted);
    CHECK(std::abs(transform_rotation.x - tilted.x) < .00001f);
    const auto forward = camera::Rotate(transform_rotation, {0, 0, 1});
    CHECK(std::abs(render_matrix[2] + forward.x) < .00001f);
    CHECK(std::abs(render_matrix[6] + forward.y) < .00001f);
    CHECK(std::abs(render_matrix[10] + forward.z) < .00001f);
    camera::detail::motion::RestoreControlView();
    CHECK(transform_rotation.x == 0 && transform_rotation.w == 1 && matrix_resets == 1);
    CHECK(!camera::detail::motion::wrote_view && !camera::detail::motion::wrote_isometric_rotation);
    camera::detail::motion::isometric_capture = false;
    camera::detail::motion::ApplyView(reinterpret_cast<void*>(4), {0, 1, 0}, tilted);
    CHECK(transform_rotation.x == 0 && transform_rotation.w == 1);
    camera::detail::motion::RestoreControlView();
    camera::detail::motion::camera_root = 0;
    // Alt's visible cursor must not disable rotation's native-action suppression.
    // Wheel input remains reserved for cursor/UI use independently.
    namespace iso = camera::detail::isometric_input;
    camera::detail::values.isometric = true;
    camera::detail::cleanup_requested = false;
    camera::isometric_scroll_stamp = 0;
    camera::isometric_gameplay_stamp = GetTickCount64();
    iso::allowed = true;
    iso::actions_resolved = true;
    iso::left_binding = 'Q' | 1024;
    iso::right_binding = 'E' | 1024;
    iso::modifiers = 1024;
    iso::native_keys['Q'] = 113;
    iso::native_keys['E'] = 101;
    iso::input_instance = reinterpret_cast<enhancer::detail::Il2CppMethod>(11);
    iso::using_controller = reinterpret_cast<enhancer::detail::Il2CppMethod>(12);
    iso::action_key = reinterpret_cast<enhancer::detail::Il2CppMethod>(13);
    iso::field_object = [](void*, void*) -> void* { return reinterpret_cast<void*>(4); };
    camera::detail::string_length = [](void*) { return 1; };
    camera::detail::gc_new = [](void*, bool) -> uint32_t { return 1; };
    camera::detail::gc_free = [](uint32_t) {};
    camera::detail::object_unbox = [](void* object) { return object; };
    camera::detail::runtime_invoke = [](auto method, void*, void**, void**) -> void* {
      static bool controller = false;
      static int key = 113;
      if (method == iso::using_controller) return &controller;
      if (method == iso::action_key) return &key;
      return reinterpret_cast<void*>(4);
    };
    CHECK(iso::BlockAction(reinterpret_cast<void*>(4), false));
    iso::modifiers = 0;
    CHECK(!iso::BlockAction(reinterpret_cast<void*>(4), false)); // Plain Q stays native.
    iso::modifiers = 1024;
    camera::isometric_gameplay_stamp = 0;
    CHECK(!iso::BlockAction(reinterpret_cast<void*>(4), false)); // No active gameplay view.
    camera::isometric_gameplay_stamp = GetTickCount64();
    camera::detail::values.isometric = false;
    CHECK(!iso::BlockAction(reinterpret_cast<void*>(4), false));
    // Explicit retry only unlocks rolled-back allocation failures. It must not
    // clear unrelated contract/script refusals or change saved feature choices.
    compatibility::Reject(Feature::Ui, "unrelated script failure");
    compatibility::Activated(Feature::LuaBridge, false);
    compatibility::Activated(Feature::Camera, false);
    compatibility::Activated(Feature::PuzzlePhaseTransition, false);
    ui_visibility::hide_map = 1.f;
    ui_visibility::unavailable = true;
    camera::unavailable = true;
    puzzle_phase_transition::unavailable = true;
    uncensor::unavailable = true;
    shared_facilities::combat::failed = true;
    ui_visibility::allocation_failed = true;
    camera::allocation_failed = true;
    puzzle_phase_transition::allocation_failed = true;
    shared_facilities::combat::allocation_failed = true;
    CHECK(hook_recovery::Available());
    hook_recovery::Retry();
    CHECK(!hook_recovery::Available());
    CHECK(!ui_visibility::unavailable && !camera::unavailable && !puzzle_phase_transition::unavailable);
    CHECK(!shared_facilities::combat::failed);
    CHECK(uncensor::unavailable); // No allocation-failure record: do not unlock.
    CHECK(!compatibility::Allowed(Feature::Ui));
    CHECK(compatibility::Allowed(Feature::LuaBridge) && compatibility::Allowed(Feature::Camera));
    CHECK(ui_visibility::hide_map == 1.f);
    uncensor::allocation_failed = true;
    hook_recovery::Retry();
    CHECK(!uncensor::unavailable);
    camera::allocation_failed = true;
    camera::unavailable = true;
    compatibility::Reject(Feature::Camera, "later contract mismatch");
    hook_recovery::Retry();
    CHECK(camera::unavailable && !compatibility::Allowed(Feature::Camera));
    std::cout << "Passed Lua/camera runtime gates and asynchronous readback ownership checks\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "FAIL: " << error.what() << '\n';
    return 1;
  }
}
