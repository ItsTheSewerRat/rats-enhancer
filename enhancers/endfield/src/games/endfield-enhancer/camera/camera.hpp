#pragma once

#include <intrin.h>
#include <algorithm>
#include <array>
#include <cstdio>
#include <cwctype>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>
#include "../core/native_hooks.hpp"
#include "../core/native_resolver.hpp"
#include "../core/runtime_status.hpp"
#include "../ui/tool_reticle.hpp"
#include "../ui/world_freeze.hpp"
#include "./mesh/camera_mesh.hpp"

#include "../world/npc_distance.hpp"
#include "../world/uncensor.hpp"
#include "./camera_bookmark_model.hpp"
#include "./camera_collision_distance.hpp"
#include "./camera_free_pose.hpp"
#include "./camera_isometric.hpp"
#include "./camera_lens_state.hpp"
#include "./camera_math.hpp"
#include "./camera_state_layout.hpp"
#include "./camera_tool_aim_math.hpp"
#include "./camera_transition.hpp"

namespace endfield::camera {
inline std::atomic_bool allocation_failed = false;
inline float height_enabled = 0.f, horizontal_enabled = 0.f, distance_enabled = 0.f;
inline float pitch_enabled = 0.f, yaw_enabled = 0.f, roll_enabled = 0.f, zoom_limit_enabled = 0.f;
inline float height = 0.f, horizontal = 0.f, distance = 0.f;
inline float pitch = 0.f, yaw = 0.f, roll = 0.f, fov = 60.f, zoom_limit = 1.f;
inline float isometric = 0.f, isometric_mode = 0.f, isometric_angle = 55.f;
inline float isometric_distance = 8.f, isometric_fov = 45.f, isometric_side = 0.f;
inline float isometric_conversation_transition = 0.f, isometric_labels = 0.f;
inline float camera_collision = 0.f;
inline float collision_overhead_height = 2.5f;
inline float collision_recovery_delay = 3.f;
inline float top_down_angle = 90.f, top_down_distance = 8.f, top_down_fov = 45.f, top_down_side = 0.f;
inline float first_person = 0.f, eye_height = 0.05f, eye_forward = 0.03f, first_person_fov = 90.f;
inline float fov_override = 0.f, first_person_fov_override = 0.f;
inline float extend_look_range = 0.f;
inline float first_person_movement = 0.f;
inline float third_person_in_combat = 0.f, smooth_transition = 0.f, combat_view = 0.f;
inline float combat_return_delay = 3.f, combat_return_delay_enabled = 0.f, combat_on_attack = 0.f;
inline float side_look_limit = 60.f;
inline float first_person_dialogue = 0.f;
inline float animation_facing = 0.f;
inline float animation_motion = 35.f;
inline bool unavailable = false;
inline float hide_head = 0.f, fill_neck_hole = 0.f;
inline float efmi_compatibility = 0.f;
inline std::atomic_int status = 0;
inline std::atomic<ULONGLONG> isometric_scroll_stamp{0};
inline std::atomic<ULONGLONG> isometric_gameplay_stamp{0};

namespace detail {
using namespace enhancer::detail;
struct Values {
  bool enabled, gameplay, photo, first_person, hide_head, fill_neck_hole;
  float height, horizontal, distance, pitch, yaw, roll, fov, zoom_limit, eye_height, eye_forward;
  float look_up_range, look_down_range, first_person_fov;
  bool first_person_movement;
  float side_look_limit;
  bool first_person_dialogue;
  bool body_facing, head_facing, realism;
  float animation_motion;
  bool fov_override, first_person_fov_override;
  bool third_person_in_combat, smooth_transition;
  bool efmi_compatibility;
  float combat_return_delay;
  bool combat_on_attack;
  bool isometric;
  bool isometric_conversation_transition, isometric_labels, isometric_arpg;
  float isometric_angle, isometric_distance, isometric_fov, isometric_side;
  bool camera_collision;
  float collision_overhead_height, collision_recovery_delay;
};
inline Values values{}, combat_values{};
inline SRWLOCK values_lock = SRWLOCK_INIT;
inline bool installed = false;
inline uint32_t installed_hooks = 0;
inline uint32_t last_requested_hooks = 0;
inline std::atomic_bool cleanup_requested = false, cleanup_ready = false;
using PushState = void (*)(void*, void*, MethodInfo*);
using GetFloat = float (*)(void*, MethodInfo*);
inline PushState push_state = nullptr;
inline GetFloat param_max = nullptr, body_max = nullptr;
inline std::array<void*, 23> entries{};
inline std::array<std::array<uint8_t, 16>, 23> patched{};
inline void (*static_get)(void*, void*) = nullptr;
inline void* (*object_class)(void*) = nullptr;
inline uint32_t (*gc_new)(void*, bool) = nullptr;
inline void (*gc_free)(uint32_t) = nullptr;
inline void* (*gc_target)(uint32_t) = nullptr;
inline int32_t (*string_length)(void*) = nullptr;
inline const wchar_t* (*string_chars)(void*) = nullptr;
inline void* (*head_path_string)(const char*) = nullptr;
inline void (*position_injected)(void*, Vec3*) = nullptr;
inline void* manager_field = nullptr;
inline void* photo_class = nullptr;
inline void* level_class = nullptr;
inline void* free_class = nullptr;
inline Il2CppMethod controller_method = nullptr, brain_method = nullptr;
inline Il2CppMethod character_method = nullptr, model_method = nullptr, model_go_method = nullptr;
inline Il2CppMethod transform_method = nullptr, child_count_method = nullptr, child_method = nullptr, name_method = nullptr;
inline Il2CppMethod head_path_method = nullptr;
inline size_t native_first_person = 0, param_controller = 0;
inline uint32_t head_root = 0, model_root = 0;
inline ULONGLONG retry_head_after = 0;
inline Il2CppMethod is_in_fight = nullptr;
inline std::atomic_bool combat_suppressed{false};
inline PerspectiveTransition perspective;
inline IsometricOrbit isometric_orbit;
inline IsometricHandoff isometric_handoff;
inline GameplayHandoff gameplay_handoff;
inline std::atomic_bool gameplay_handoff_live{false};
inline std::atomic_int gameplay_handoff_mode{0};
inline std::atomic_bool perspective_visible{false};
inline CombatCameraHold combat_hold;
inline HeadVisibility head_visibility;
inline void* perspective_controller = nullptr;
template <typename T>
inline T Read(const void* state, size_t offset);
#include "./camera_efmi.hpp"

inline Values ReadValues(bool configured = false) {
  // Stop active camera callbacks immediately, including an outgoing first-person transition.
  if (!compatibility::Allowed(compatibility::Feature::Camera)) return {};
  AcquireSRWLockShared(&values_lock);
  Values result = !configured && values.third_person_in_combat && combat_suppressed.load(std::memory_order_relaxed)
                      ? combat_values
                      : values;
  ReleaseSRWLockShared(&values_lock);
  return result;
}
inline void* Invoke(Il2CppMethod method, void* object, void** args = nullptr) {
  if (!method) return nullptr;
  void* exception = nullptr;
  void* result = runtime_invoke(method, object, args, &exception);
  return exception ? nullptr : result;
}
inline uint32_t FindHead(void* go);
#include "./camera_dialogue.hpp"

inline void* Context(const Values& v, void** manager = nullptr) {
  if ((!v.enabled && !v.first_person) || shutting_down.load(std::memory_order_relaxed)) return nullptr;
  void* instance = nullptr;
  static_get(manager_field, &instance);
  if (!instance) return nullptr;
  void* controller = Invoke(controller_method, instance);
  if (!controller) return nullptr;
  if (manager) *manager = instance;
  void* klass = object_class(controller);
  if (!((klass == photo_class && v.photo) || ((klass == level_class || klass == free_class) && (v.gameplay || v.first_person))
        || (v.first_person && v.first_person_dialogue && dialogue::Eligible(controller)))) return nullptr;
  return controller;
}
namespace motion {
inline void Reset();
}
#include "./camera_head.hpp"

template <typename T>
inline T Read(const void* state, size_t offset) {
  T result;
  std::memcpy(&result, static_cast<const uint8_t*>(state) + offset, sizeof(T));
  return result;
}
template <typename T>
inline void Write(void* state, size_t offset, T value) {
  std::memcpy(static_cast<uint8_t*>(state) + offset, &value, sizeof(T));
}

// These headers share declarations in dependency order.
// clang-format off
#include "./camera_components.hpp"
#include "./mesh/camera_mesh_runtime.hpp"
#include "./camera_movement.hpp"
#include "./camera_fov.hpp"
namespace freecam {
inline void Maintain();
}
namespace native_obstruction {
inline bool Release();
}
#include "./camera_motion.hpp"
#include "./camera_control_axes.hpp"
#include "./camera_bookmarks.hpp"
namespace isometric_input { inline bool BlockAction(void*, bool); }
namespace tool_aim { inline bool DispatchInput(void*, bool, bool, MethodInfo*, bool (*)(void*, bool, bool, MethodInfo*)); }
#include "./camera_free.hpp"
#include "./camera_labels.hpp"
#include "./camera_conversation_pose.hpp"
#include "./camera_isometric_input.hpp"
#include "./camera_isometric_actions.hpp"
#include "./camera_lens_probe.hpp"
#include "./camera_native_obstruction.hpp"
#include "./camera_collision.hpp"
#include "./camera_auto_yaw.hpp"
#include "./camera_native_aim.hpp"
#include "./camera_tool_state.hpp"
#include "./camera_tool_aim.hpp"
#include "./camera_entry_facing.hpp"

// clang-format on
inline void HookedPush(void* brain, void* state, MethodInfo* method) {
  lens_probe::geometry_readback::Poll();
  efmi::Restore();
  efmi::requested = false;
  motion::RestoreControlView();
  Values v = ReadValues(true);
  if (!v.third_person_in_combat) {
    combat_hold = {};
    combat_suppressed.store(false, std::memory_order_relaxed);
  }
  isometric_scroll_stamp.store(0, std::memory_order_release);
  isometric_gameplay_stamp.store(0, std::memory_order_release);
  if (cleanup_requested.load(std::memory_order_acquire)) {
    const bool tool_cursor_restored = tool_state::ReleaseCursor();
    const bool native_obstruction_restored = native_obstruction::Release();
    collision::Reset();
    freecam::Release();
    movement::Release();
    head_visibility = {};
    mesh_runtime::UpdateBinding(false);
    ReleaseHead();
    dialogue::ResetView();
    if (!v.first_person) perspective = {};
    isometric_orbit = {};
    isometric_handoff = {};
    lens_probe::requested.store(false);
    perspective_controller = nullptr;
    uncensor::force_body_visible.store(false);
    // Detached clones are inert cache data. Restore all renderer state and
    // cancel work now; retain the cache only while head hiding stays enabled.
    const bool mesh_reset = mesh_runtime::ResetTarget(v.hide_head && !v.efmi_compatibility
                                                      && !shutting_down.load());
    const bool mesh_restored = mesh_reset && std::none_of(mesh_runtime::bindings.begin(), mesh_runtime::bindings.end(), [](const auto& b) { return b.applied || b.owns_offscreen_update; })
                               && std::none_of(mesh_runtime::seen.begin(), mesh_runtime::seen.end(), [](const auto& item) { return item.owns_offscreen_update; });
    cleanup_ready.store(tool_cursor_restored && native_obstruction_restored && mesh_restored && !lens_probe::geometry_readback::active.load(std::memory_order_acquire) && !motion::lens_occlusion_owned && !movement::attached && !freecam::active.load() && !freecam::owns_mask && !freecam::owns_movement_limit, std::memory_order_release);
    perspective_visible.store(false, std::memory_order_release);
    // Restore only the removed consumer. The retained camera controls must
    // still render their FoV and offsets during the detach handshake.
    if (!v.enabled && !v.first_person) {
      push_state(brain, state, method);
      return;
    }
  }
  void* manager = nullptr;
  Values context_values = v;
  // Finish an outgoing flight even when both user camera toggles are now Off.
  context_values.first_person |= v.smooth_transition && perspective.progress > 0.f;
  context_values.enabled |= gameplay_handoff_live.load() || gameplay_handoff_mode.load() >= 2;
  void* controller = Context(context_values, &manager);
  freecam::Maintain();
  tool_state::Update(controller && (v.isometric || v.first_person || v.third_person_in_combat) && !cleanup_requested.load()
                         && !freecam::active.load() && !freecam::requested.load(),
                     tool_aim::resolved && isometric_input::ready.load());
  native_obstruction::Release();
  motion::RestoreLensOcclusion();
  if (!controller && v.isometric && v.isometric_conversation_transition && state && manager
      && Invoke(brain_method, manager) == brain) {
    void* pending = Invoke(controller_method, manager);
    if (pending && dialogue::Eligible(pending, false)) {
      FreeCameraView native{Read<Vec3>(state, state_layout::POSITION) + Read<Vec3>(state, state_layout::POSITION_CORRECTION),
                            Read<Quat>(state, state_layout::ORIENTATION) * Read<Quat>(state, state_layout::ORIENTATION_CORRECTION)};
      float native_fov = Read<float>(state, state_layout::FOV);
      if (ConversationPose(pending, &native, &native_fov)) {
        isometric_handoff.Apply(true, true, movement::ClockSeconds(), &native, &native_fov);
        alignas(16) std::array<uint8_t, state_layout::SIZE> blended;
        std::memcpy(blended.data(), state, blended.size());
        Write(blended.data(), state_layout::POSITION, native.position);
        Write(blended.data(), state_layout::ORIENTATION, native.rotation);
        Write(blended.data(), state_layout::POSITION_CORRECTION, Vec3{});
        Write(blended.data(), state_layout::ORIENTATION_CORRECTION, Quat{0, 0, 0, 1});
        Write(blended.data(), state_layout::FOV, native_fov);
        motion::captured_frame = -1;
        push_state(brain, blended.data(), method);
        return;
      }
    }
  }
  if (!controller) {
    gameplay_handoff = {};
    gameplay_handoff_live.store(false);
    gameplay_handoff_mode.store(0);
    isometric_orbit = {};
    isometric_handoff = {};
    combat_hold = {};
    perspective.Suspend();
    perspective_controller = nullptr;
    combat_suppressed.store(false, std::memory_order_relaxed);
    void* pending = manager ? Invoke(controller_method, manager) : nullptr;
    if (!pending || object_class(pending) != dialogue::controller_class
        || !v.first_person || !v.first_person_dialogue)
      dialogue::ResetView();
    movement::Update(false, {});
    head_visibility = {};
    mesh_runtime::UpdateBinding(false);
    if (head_root || model_root) ReleaseHead();
    uncensor::force_body_visible.store(false, std::memory_order_relaxed);
    status.store(0, std::memory_order_relaxed);
    perspective_visible.store(false, std::memory_order_release);

    push_state(brain, state, method);
    return;
  }
  if (!state || Invoke(brain_method, manager) != brain) {
    perspective_visible.store(false, std::memory_order_release);

    push_state(brain, state, method);
    return;
  }

  if (!v.gameplay && object_class(controller) != photo_class) {
    v.height = v.horizontal = v.distance = 0.f;
    v.pitch = v.yaw = v.roll = 0.f;
    v.fov_override = false;
  }

  alignas(16) std::array<uint8_t, state_layout::SIZE> copy;
  std::memcpy(copy.data(), state, copy.size());
  Vec3 position = Read<Vec3>(state, state_layout::POSITION);
  const Vec3 correction = Read<Vec3>(state, state_layout::POSITION_CORRECTION);
  Quat orientation = Read<Quat>(state, state_layout::ORIENTATION);
  const Quat rotation_correction = Read<Quat>(state, state_layout::ORIENTATION_CORRECTION);
  const bool conversation = object_class(controller) == dialogue::controller_class;
  if (!Finite(position) || !Finite(correction) || !Unit(orientation) || !Unit(rotation_correction)) {
    combat_hold = {};
    perspective.Suspend();
    freecam::requested.store(false);
    freecam::Release();
    dialogue::ResetView();
    movement::Update(false, {});
    head_visibility = {};
    mesh_runtime::UpdateBinding(false);
    if (head_root || model_root) ReleaseHead();
    uncensor::force_body_visible.store(false, std::memory_order_relaxed);
    status.store(3, std::memory_order_relaxed);
    perspective_visible.store(false, std::memory_order_release);

    push_state(brain, state, method);
    return;
  }
  if (freecam::Apply(brain, state, method)) {
    gameplay_handoff = {};
    gameplay_handoff_live.store(false);
    gameplay_handoff_mode.store(0);
    isometric_orbit = {};
    isometric_handoff = {};
    combat_hold = {};
    perspective.Suspend();
    perspective_controller = nullptr;
    combat_suppressed.store(false, std::memory_order_relaxed);
    perspective_visible.store(false, std::memory_order_release);
    return;
  }
  if (perspective_controller != controller) {
    perspective.Suspend();
    perspective_controller = controller;
  }
  bool in_combat = false;
  const bool combat_camera = v.third_person_in_combat
                             && (object_class(controller) == level_class || object_class(controller) == free_class);
  if (combat_camera) {
    // Failed queries keep the camera outside the character until a valid state returns.
    void* result = Invoke(is_in_fight, nullptr);
    in_combat = !result || *static_cast<bool*>(object_unbox(result));
    if (v.combat_on_attack && !in_combat) {
      movement::Root player(Invoke(movement::player_controller, nullptr));
      void* attack = player.Get() ? Invoke(movement::casting_attack, player.Get()) : nullptr;
      movement::Root entity(Invoke(character_method, nullptr));
      movement::Root ability(entity.Get() ? Invoke(movement::ability_component, entity.Get()) : nullptr);
      void* skill = ability.Get() ? Invoke(movement::in_skill, ability.Get()) : nullptr;
      const bool performing = (attack && *static_cast<bool*>(object_unbox(attack)))
                              || (skill && *static_cast<bool*>(object_unbox(skill)));
      // Throw mode can close before its skill animation finishes. Retain the
      // tool classification until that skill ends; genuine battle state above
      // still controls the normal combat camera.
      in_combat = combat_hold.Attack(performing, tool_state::throw_active || tool_state::spray_active);
    }
  }
  in_combat = combat_hold.Update(combat_camera, in_combat, v.combat_return_delay, movement::ClockSeconds());
  combat_suppressed.store(in_combat, std::memory_order_relaxed);
  v = ReadValues();
  if (v.isometric) perspective.Suspend();
  const bool want_first_person = v.first_person;
  const bool native_photo_first_person = v.first_person && object_class(controller) == photo_class
                                         && Read<bool>(controller, native_first_person);
  const uint32_t previous_model = model_root;
  void* first_person_head = (want_first_person || (v.smooth_transition && perspective.progress > 0.f))
                                    && !native_photo_first_person
                                ? Head(controller)
                                : nullptr;
  Vec3 eyes{};
  if (first_person_head) position_injected(first_person_head, &eyes);
  const bool valid_first_person = first_person_head && Finite(eyes);
  if (previous_model != model_root) {
    perspective.entry = {};
    // A character swap changes the live eye target, not the selected perspective.
    if (perspective.progress == 1.f) perspective.entry.Capture(0.f, 0.f, 1.f);
  }
  // Complete preparation before submitting this camera frame, so newly prepared
  // head meshes cannot appear one piece at a time across successive frames.
  if (want_first_person && valid_first_person && v.hide_head && !v.efmi_compatibility
      && (installed_hooks & (1u << 8))) {
    static int prepared_frame = -1;
    void* frame = Invoke(motion::frame_number, nullptr);
    const int current_frame = frame ? *static_cast<int*>(object_unbox(frame)) : -1;
    if (current_frame >= 0 && current_frame != prepared_frame) {
      prepared_frame = current_frame;
      mesh_runtime::Start(v.fill_neck_hole);
      while (!mesh_runtime::candidates.empty()) mesh_runtime::PollOne();
    }
  }
  const float first_person_blend = perspective.Update(want_first_person,
                                                      v.smooth_transition && !conversation
                                                          && gameplay_handoff.mode < 2 && gameplay_handoff.started < 0.,
                                                      movement::ClockSeconds(), valid_first_person);
  perspective_visible.store(first_person_blend > 0.f, std::memory_order_release);
  const bool gameplay_entry = want_first_person && valid_first_person
                              && (object_class(controller) == level_class || object_class(controller) == free_class);
  if (gameplay_entry) {
    if (dialogue::was_conversation)
      perspective.entry.Capture(0.f, 0.f, 1.f);
    else
      entry_facing::Apply(controller, first_person_blend, v.yaw, eyes, &orientation, &position, correction, rotation_correction);
  }
  const Quat third_person_view = AxisAngle({0, 1, 0}, v.yaw) * orientation
                                 * rotation_correction * AxisAngle({1, 0, 0}, v.pitch);
  const Vec3 third_person_position = position + Vec3{0, v.height, 0}
                                     + Rotate(third_person_view, {1, 0, 0}) * v.horizontal
                                     + Rotate(third_person_view, {0, 0, 1}) * -v.distance;
  if (conversation && !valid_first_person) {
    movement::Release();
    head_visibility = {};
    mesh_runtime::UpdateBinding(false);
    ReleaseHead();
    uncensor::force_body_visible.store(false, std::memory_order_relaxed);

    push_state(brain, state, method);
    return;
  }
  orientation = AxisAngle({0, 1, 0}, v.yaw) * orientation;
  const float extra_pitch = valid_first_person && (want_first_person || first_person_blend > 0.f)
                                ? ExpandLookPitch(orientation * rotation_correction, v.look_up_range, v.look_down_range)
                                : 0.f;
  Quat adjusted_correction = rotation_correction * AxisAngle({1, 0, 0}, v.pitch + extra_pitch);
  const bool restored_dialogue_view = !conversation && want_first_person && valid_first_person && v.first_person_dialogue
                                      && (object_class(controller) == level_class || object_class(controller) == free_class)
                                      && dialogue::HoldExitView(controller, brain, v.pitch, v.look_up_range, v.look_down_range);
  if (conversation || restored_dialogue_view) {
    orientation = conversation && dialogue::focus_started ? dialogue::focus_view : dialogue::saved_view;
    adjusted_correction = {0, 0, 0, 1};
  }
  if (conversation) {
    dialogue::was_conversation = true;
  }
  Quat view = orientation * adjusted_correction;
  Vec3 right = Rotate(view, {1, 0, 0});
  Vec3 forward = Rotate(view, {0, 0, 1});
  bool first_person_active = false;
  if (want_first_person || first_person_blend > 0.f) {
    if (native_photo_first_person) {
      status.store(4, std::memory_order_relaxed);
    } else if (first_person_head) {
      if (valid_first_person) {
        const float length = std::hypot(forward.x, forward.z);
        const Vec3 planar = length > 0.001f ? Vec3{forward.x / length, 0, forward.z / length} : Vec3{0, 0, 1};
        position = eyes + Vec3{-correction.x, v.eye_height - correction.y, -correction.z}
                   + planar * v.eye_forward;
        Write(copy.data(), state_layout::NEAR_CLIP, Read<float>(state, state_layout::NEAR_CLIP) * (1.f - first_person_blend) + .03f * first_person_blend);
        first_person_active = true;
        status.store(2, std::memory_order_relaxed);
      }
    } else {
      status.store(5, std::memory_order_relaxed);
    }
  } else {
    if (head_root || model_root) ReleaseHead();
    status.store(1, std::memory_order_relaxed);
  }
  movement::Update((first_person_active && want_first_person && first_person_blend == 1.f
                    && (!gameplay_entry || (perspective.entry.captured && std::abs(perspective.entry.Pending(1.f)) < .001f))
                    && v.first_person_movement && !conversation)
                       && object_class(controller) != photo_class,
                   forward, v.side_look_limit);
  if (first_person_active && want_first_person && !conversation && !restored_dialogue_view
      && (object_class(controller) == level_class || object_class(controller) == free_class)
      && motion::AlignInteraction(controller, &view)) {
    orientation = view;
    adjusted_correction = {0, 0, 0, 1};
    right = Rotate(view, {1, 0, 0});
    forward = Rotate(view, {0, 0, 1});
  }
  if (first_person_active) {
    position_injected(first_person_head, &eyes);
    if (Finite(eyes)) {
      const float length = std::hypot(forward.x, forward.z);
      const Vec3 planar = length > .001f ? Vec3{forward.x / length, 0, forward.z / length} : Vec3{0, 0, 1};
      position = eyes + Vec3{-correction.x, v.eye_height - correction.y, -correction.z} + planar * v.eye_forward;
    }
  }
  uncensor::force_body_visible.store(first_person_active, std::memory_order_relaxed);
  position = position + Vec3{0, v.height, 0} + right * v.horizontal;
  if (!first_person_active) position = position + forward * -v.distance;
  if (conversation && first_person_active) {
    view = dialogue::Focus(controller, position + correction, GetTickCount64() * .001);
    orientation = view;
  }
  Write(copy.data(), state_layout::POSITION, position);
  Write(copy.data(), state_layout::ORIENTATION, orientation);
  Write(copy.data(), state_layout::ORIENTATION_CORRECTION, adjusted_correction);
  Write(copy.data(), state_layout::DUTCH, Read<float>(state, state_layout::DUTCH) + v.roll);
  const float eye_fov = first_person_active && v.first_person_fov_override
                            ? projection::FirstPersonVertical(brain, v.first_person_fov, Read<float>(state, state_layout::FOV))
                            : Read<float>(state, state_layout::FOV);
  if (first_person_active ? v.first_person_fov_override : v.fov_override)
    Write(copy.data(), state_layout::FOV, first_person_active ? eye_fov : v.fov);
  if (first_person_active && first_person_blend < 1.f) {
    Write(copy.data(), state_layout::POSITION, third_person_position * (1.f - first_person_blend) + position * first_person_blend);
    Write(copy.data(), state_layout::ORIENTATION, BlendRotation(third_person_view, orientation * adjusted_correction, first_person_blend));
    Write(copy.data(), state_layout::ORIENTATION_CORRECTION, Quat{0, 0, 0, 1});
    const float third_fov = v.fov_override ? v.fov : Read<float>(state, state_layout::FOV);
    Write(copy.data(), state_layout::FOV, third_fov + (eye_fov - third_fov) * first_person_blend);
  }
  // Use the final blended camera position, including its position correction,
  // rather than the requested perspective or a fixed transition percentage.
  const Vec3 head_delta = Read<Vec3>(copy.data(), state_layout::POSITION) + correction + eyes * -1.f;
  const bool hide_near_head = head_visibility.Update(first_person_active && v.hide_head,
                                                     std::hypot(head_delta.x, head_delta.y, head_delta.z), Read<float>(copy.data(), state_layout::NEAR_CLIP));
  mesh_runtime::UpdateBinding(hide_near_head && !v.efmi_compatibility);
  efmi::requested = hide_near_head && v.efmi_compatibility;
  if (!conversation && !restored_dialogue_view) {
    dialogue::have_view = first_person_active && want_first_person && v.first_person_dialogue
                          && (object_class(controller) == level_class || object_class(controller) == free_class);
    if (dialogue::have_view) {
      dialogue::saved_view = view;
      dialogue::CaptureAngles(controller);
    } else {
      dialogue::ResetView();
    }
  }

  if (!v.isometric) {
    isometric_orbit = {};
    isometric_handoff = {};
  }
  bool isometric_applied = false;
  Vec3 collision_target{};
  FreeCameraView isometric_view{};
  if (v.isometric && !tool_state::special_active
      && (object_class(controller) == level_class || object_class(controller) == free_class)) {
    // Read the live character through the already-resolved managed APIs. Never
    // retain scene pointers or modify the native controller's authored state.
    try {
      movement::Root entity(movement::Call(character_method));
      movement::Root model(entity.Get() ? movement::Call(model_method, entity.Get()) : nullptr);
      movement::Root go(model.Get() ? movement::Call(model_go_method, model.Get()) : nullptr);
      movement::Root transform(go.Get() ? movement::Call(transform_method, go.Get()) : nullptr);
      if (transform.Get() && movement::Alive(transform.Get())) {
        Vec3 target{};
        position_injected(transform.Get(), &target);
        if (Finite(target)) {
          isometric_orbit.Update(v.isometric_angle, v.isometric_distance, v.isometric_side, movement::ClockSeconds());
          const auto pose = IsometricPose(target + Vec3{0, 1, 0},
                                          isometric_orbit.angle, isometric_orbit.distance, isometric_orbit.side);
          auto adjusted = AdjustFreeCamera(pose.position, pose.rotation, v.height, v.horizontal,
                                           v.distance, v.pitch, v.yaw, v.roll);
          lens_probe::Inspect(adjusted.position, target + Vec3{0, 1, 0}, transform.Get());
          collision_target = target + Vec3{0, 1, 0};
          float adjusted_fov = v.isometric_fov;
          isometric_handoff.Apply(false, v.isometric_conversation_transition, movement::ClockSeconds(), &adjusted, &adjusted_fov);
          Write(copy.data(), state_layout::POSITION, adjusted.position);
          Write(copy.data(), state_layout::ORIENTATION, adjusted.rotation);
          Write(copy.data(), state_layout::POSITION_CORRECTION, Vec3{});
          Write(copy.data(), state_layout::ORIENTATION_CORRECTION, Quat{0, 0, 0, 1});
          Write(copy.data(), state_layout::DUTCH, 0.f);
          Write(copy.data(), state_layout::FOV, adjusted_fov);
          isometric_view = adjusted;
          isometric_applied = true;
          isometric_gameplay_stamp.store(GetTickCount64(), std::memory_order_release);
          // Menu cursors must keep their wheel input. Resolve this read-only
          // query only while the isometric gameplay camera is actually applied.
          void* cursor = class_from_name(FindImage("UnityEngine.CoreModule"), "UnityEngine", "Cursor");
          if (!movement::Value<bool>(freecam::look::Method(cursor, "get_visible", 2, true), nullptr))
            isometric_scroll_stamp.store(GetTickCount64(), std::memory_order_release);
        }
      }
    } catch (...) {
      // Scene transitions can temporarily remove the character; use the normal view.
    }
  }
  if (!conversation && (object_class(controller) == level_class || object_class(controller) == free_class)) {
    const double now = movement::ClockSeconds();
    if (!gameplay_handoff.valid || now < gameplay_handoff.sampled || now - gameplay_handoff.sampled > .5) {
      gameplay_handoff = {};
      FreeCameraView native{Read<Vec3>(state, state_layout::POSITION) + Read<Vec3>(state, state_layout::POSITION_CORRECTION),
                            Read<Quat>(state, state_layout::ORIENTATION) * Read<Quat>(state, state_layout::ORIENTATION_CORRECTION)};
      float native_fov = Read<float>(state, state_layout::FOV);
      gameplay_handoff.Apply(0, now, &native, &native_fov);
    }
    FreeCameraView final_view{Read<Vec3>(copy.data(), state_layout::POSITION) + Read<Vec3>(copy.data(), state_layout::POSITION_CORRECTION),
                              Read<Quat>(copy.data(), state_layout::ORIENTATION) * Read<Quat>(copy.data(), state_layout::ORIENTATION_CORRECTION)};
    float final_fov = Read<float>(copy.data(), state_layout::FOV);
    const bool blending = gameplay_handoff.Apply(isometric_applied   ? (v.isometric_arpg ? 3 : 2)
                                                 : want_first_person ? 1
                                                                     : 0,
                                                 now, &final_view, &final_fov);
    gameplay_handoff_live.store(blending);
    gameplay_handoff_mode.store(gameplay_handoff.mode);
    if (blending || isometric_applied) {
      Write(copy.data(), state_layout::POSITION, final_view.position);
      Write(copy.data(), state_layout::ORIENTATION, final_view.rotation);
      Write(copy.data(), state_layout::POSITION_CORRECTION, Vec3{});
      Write(copy.data(), state_layout::ORIENTATION_CORRECTION, Quat{0, 0, 0, 1});
      Write(copy.data(), state_layout::FOV, final_fov);
      if (isometric_applied) isometric_view = final_view;
    }
  }
  // Apply after both handoffs so no blend can smooth through an obstruction.
  if (isometric_applied && v.camera_collision && !freecam::active.load()) {
    collision::Apply(collision_target, v.collision_overhead_height, v.collision_recovery_delay, &isometric_view);
    // Exit flights start from the displayed, collision-adjusted pose.
    gameplay_handoff.previous = isometric_view;
    Write(copy.data(), state_layout::POSITION, isometric_view.position);
    Write(copy.data(), state_layout::POSITION_CORRECTION, Vec3{});
  } else
    collision::Reset();
  // Shader lens development is paused; publish no active obstruction view.
  lens::Publish({});
  push_state(brain, copy.data(), method);
  motion::Capture(brain, isometric_applied || (first_person_active && first_person_blend == 1.f && want_first_person && gameplay_handoff.started < 0.), conversation || restored_dialogue_view,
                  isometric_applied ? IsometricControlView(isometric_view.rotation)
                                    : view * AxisAngle({0, 0, 1}, Read<float>(copy.data(), state_layout::DUTCH)),
                  isometric_applied ? &isometric_view : nullptr);
  if (motion::camera_root) motion::Apply(gc_target(motion::camera_root));
  efmi::Apply();
}
inline float HookedParamMax(void* param, MethodInfo* method) {
  const float original = param_max(param, method);
  Values v = ReadValues();
  v.first_person = false;
  void* controller = Context(v);
  return controller && Read<void*>(param, param_controller) == controller
                 && std::isfinite(original) && original > 0.f
             ? original * v.zoom_limit
             : original;
}
inline float HookedBodyMax(void* body, MethodInfo* method) {
  const float original = body_max(body, method);
  Values v = ReadValues();
  v.first_person = false;
  return Context(v) && std::isfinite(original) && original > 0.f ? original * v.zoom_limit : original;
}

inline bool UpdateHooks(uint32_t desired) {
  if ((desired & (15u << 18)) && !(installed_hooks & (15u << 18))) {
    if (tool_aim::Resolve()) {
      entries[18] = reinterpret_cast<void*>(tool_aim::update[0]);
      entries[19] = reinterpret_cast<void*>(tool_aim::update[1]);
      entries[20] = reinterpret_cast<void*>(tool_aim::screen_ray);
      entries[21] = reinterpret_cast<void*>(tool_aim::native_cursor_visible);
    } else {
      desired &= ~(15u << 18);
      static bool reported = false;
      if (!reported) Log(reshade::log::level::warning, "Endfield enhancer: tool targeting API unavailable; keeping native aim");
      reported = true;
    }
  }
  if ((desired & (1u << 22)) && !(installed_hooks & (1u << 22))) {
    if (tool_aim::Resolve() && tool_aim::distance_guard)
      entries[22] = reinterpret_cast<void*>(tool_aim::distance_guard);
    else
      desired &= ~(1u << 22);
  }
  if ((desired & (1u << 17)) && !(installed_hooks & (1u << 17))) {
    const auto module = GetModuleHandleW(L"GameAssembly.dll");
    const auto method = FindMethod(FindImage("Gameplay.Beyond.dll"), "Beyond.Gameplay.Core", "PlayerController", "get_moveAxis", 0);
    const void* (*return_type)(Il2CppMethod) = nullptr;
    void* (*type_class)(const void*) = nullptr;
    int32_t (*value_size)(void*, uint32_t*) = nullptr;
    uint32_t (*flags)(Il2CppMethod, uint32_t*) = nullptr;
    uint32_t alignment = 0;
    if (!method || !ResolveExport(module, "il2cpp_method_get_return_type", &return_type)
        || !ResolveExport(module, "il2cpp_class_from_type", &type_class)
        || !ResolveExport(module, "il2cpp_class_value_size", &value_size)
        || !ResolveExport(module, "il2cpp_method_get_flags", &flags)
        || (flags(method, nullptr) & 0x10)
        || type_class(return_type(method)) != class_from_name(FindImage("UnityEngine.CoreModule.dll"), "UnityEngine", "Vector2")
        || value_size(type_class(return_type(method)), &alignment) != sizeof(movement::MoveAxes)
        || !compatibility::ExecutableTarget(module, NativePointer(method))) return false;
    entries[17] = NativePointer(method);
    control_axes::get_axes = reinterpret_cast<control_axes::GetAxes>(entries[17]);
  }
  if ((desired & (1u << 16)) && !(installed_hooks & (1u << 16))) {
    if (!native_obstruction::Resolve()) {
      Log(reshade::log::level::warning, "Endfield native obstruction: native trace hook unavailable");
      return false;
    }
    entries[16] = reinterpret_cast<void*>(native_obstruction::trace);
  }
  if ((desired & (7u << 13)) && !(installed_hooks & (7u << 13))) {
    if (!isometric_input::Resolve()) {
      desired &= ~(7u << 13);
      static bool reported = false;
      if (!reported) Log(reshade::log::level::warning, "Endfield enhancer: native isometric key filtering unavailable");
      reported = true;
    } else
      for (size_t i = 0; i < 3; ++i) entries[13 + i] = reinterpret_cast<void*>(isometric_input::query[i]);
  }
  if ((desired & (1u << 12)) && !(installed_hooks & (1u << 12))) {
    if (labels::Resolve())
      entries[12] = reinterpret_cast<void*>(labels::update);
    else {
      desired &= ~(1u << 12);
      static bool reported = false;
      if (!reported) Log(reshade::log::level::warning, "Endfield enhancer: native head-label API unavailable");
      reported = true;
    }
  }
  for (size_t i = 9; i < 12; ++i) {
    if (!(desired & (1u << i)) || (installed_hooks & (1u << i))) continue;
    const char* name = i == 9 ? "_RealTriggerCallback" : i == 10 ? "Beyond.Input.IBindingView.OnInputKeyDown"
                                                                 : "Beyond.Input.IBindingView.OnInputKeyUp";
    const auto method = FindMethod(FindImage(i == 9 ? "Input.Beyond.dll" : "UI.Beyond.dll"),
                                   i == 9 ? "Beyond.Input" : "Beyond.UI", i == 9 ? "InputBindingInfo" : "UIButton", name, i == 9 ? 2 : 1);
    const void* (*return_type)(Il2CppMethod) = nullptr;
    const void* (*parameter_type)(Il2CppMethod, uint32_t) = nullptr;
    int (*type_kind)(const void*) = nullptr;
    uint32_t (*flags)(Il2CppMethod, uint32_t*) = nullptr;
    const auto module = GetModuleHandleW(L"GameAssembly.dll");
    if (!method || !ResolveExport(module, "il2cpp_method_get_return_type", &return_type)
        || !ResolveExport(module, "il2cpp_method_get_param", &parameter_type)
        || !ResolveExport(module, "il2cpp_type_get_type", &type_kind)
        || !ResolveExport(module, "il2cpp_method_get_flags", &flags)
        || (flags(method, nullptr) & 0x10) || type_kind(return_type(method)) != (i == 9 ? 2 : 1)
        || type_kind(parameter_type(method, 0)) != 2
        || (i == 9 && type_kind(parameter_type(method, 1)) != 2)
        || !compatibility::ExecutableTarget(module, NativePointer(method))) {
      freecam::requested.store(false);
      Log(reshade::log::level::warning, (std::string("Endfield enhancer: freecam input method unavailable: ") + name).c_str());
      return false;
    }
    entries[i] = NativePointer(method);
    if (i == 9)
      freecam::trigger_callback = reinterpret_cast<freecam::TriggerCallback>(entries[i]);
    else
      freecam::key_feedback[i - 10] = reinterpret_cast<freecam::KeyFeedback>(entries[i]);
  }
  if ((desired & (1u << 8)) && !(installed_hooks & (1u << 8))) {
    if (!mesh_runtime::ResolveCloneAwake()) {
      mesh_runtime::clone_unavailable = true;
      desired &= ~(1u << 8);
    } else {
      entries[8] = reinterpret_cast<void*>(mesh_runtime::native_awake);
    }
  }
  if (desired == installed_hooks) return true;
  for (size_t i = 0; i < entries.size(); ++i)
    if ((installed_hooks & (1u << i)) && std::memcmp(entries[i], patched[i].data(), patched[i].size())) return false;
  if (!native_hooks::Update("Camera hook selection", [&]() -> LONG {
        LONG result = NO_ERROR;
        if (result == NO_ERROR && ((desired ^ installed_hooks) & (1u << 0)))
          result = (desired & (1u << 0)) ? native_hooks::Attach(&push_state, HookedPush) : native_hooks::Detach(&push_state, HookedPush);
        if (result == NO_ERROR && ((desired ^ installed_hooks) & (1u << 1)))
          result = (desired & (1u << 1)) ? native_hooks::Attach(&param_max, HookedParamMax) : native_hooks::Detach(&param_max, HookedParamMax);
        if (result == NO_ERROR && ((desired ^ installed_hooks) & (1u << 2)))
          result = (desired & (1u << 2)) ? native_hooks::Attach(&body_max, HookedBodyMax) : native_hooks::Detach(&body_max, HookedBodyMax);
        if (result == NO_ERROR && ((desired ^ installed_hooks) & (1u << 3)))
          result = (desired & (1u << 3)) ? native_hooks::Attach(&motion::tail_tick, motion::HookedTailTick) : native_hooks::Detach(&motion::tail_tick, motion::HookedTailTick);
        if (result == NO_ERROR && ((desired ^ installed_hooks) & (1u << 4)))
          result = (desired & (1u << 4)) ? native_hooks::Attach(&motion::input_tick, motion::HookedInputTick) : native_hooks::Detach(&motion::input_tick, motion::HookedInputTick);
        if (result == NO_ERROR && ((desired ^ installed_hooks) & (1u << 5)))
          result = (desired & (1u << 5)) ? native_hooks::Attach(&auto_yaw::module_need, auto_yaw::HookedModule) : native_hooks::Detach(&auto_yaw::module_need, auto_yaw::HookedModule);
        if (result == NO_ERROR && ((desired ^ installed_hooks) & (1u << 6)))
          result = (desired & (1u << 6)) ? native_hooks::Attach(&auto_yaw::legacy_need, auto_yaw::HookedLegacy) : native_hooks::Detach(&auto_yaw::legacy_need, auto_yaw::HookedLegacy);
        if (result == NO_ERROR && ((desired ^ installed_hooks) & (1u << 7)))
          result = (desired & (1u << 7)) ? native_hooks::Attach(&native_aim::update, native_aim::HookedUpdate) : native_hooks::Detach(&native_aim::update, native_aim::HookedUpdate);
        if (result == NO_ERROR && ((desired ^ installed_hooks) & (1u << 8)))
          result = (desired & (1u << 8)) ? native_hooks::Attach(&mesh_runtime::native_awake, mesh_runtime::HookedMeshAwake)
                                         : native_hooks::Detach(&mesh_runtime::native_awake, mesh_runtime::HookedMeshAwake);
        if (result == NO_ERROR && ((desired ^ installed_hooks) & (1u << 9)))
          result = (desired & (1u << 9)) ? native_hooks::Attach(&freecam::trigger_callback, freecam::HookedTriggerCallback)
                                         : native_hooks::Detach(&freecam::trigger_callback, freecam::HookedTriggerCallback);
        if (result == NO_ERROR && ((desired ^ installed_hooks) & (1u << 10)))
          result = (desired & (1u << 10)) ? native_hooks::Attach(&freecam::key_feedback[0], freecam::HookedKeyFeedback<0>)
                                          : native_hooks::Detach(&freecam::key_feedback[0], freecam::HookedKeyFeedback<0>);
        if (result == NO_ERROR && ((desired ^ installed_hooks) & (1u << 11)))
          result = (desired & (1u << 11)) ? native_hooks::Attach(&freecam::key_feedback[1], freecam::HookedKeyFeedback<1>)
                                          : native_hooks::Detach(&freecam::key_feedback[1], freecam::HookedKeyFeedback<1>);
        if (result == NO_ERROR && ((desired ^ installed_hooks) & (1u << 12)))
          result = (desired & (1u << 12)) ? native_hooks::Attach(&labels::update, labels::HookedUpdate)
                                          : native_hooks::Detach(&labels::update, labels::HookedUpdate);
        if (result == NO_ERROR && ((desired ^ installed_hooks) & (1u << 13)))
          result = (desired & (1u << 13)) ? native_hooks::Attach(&isometric_input::query[0], isometric_input::HookedKey<0>) : native_hooks::Detach(&isometric_input::query[0], isometric_input::HookedKey<0>);
        if (result == NO_ERROR && ((desired ^ installed_hooks) & (1u << 14)))
          result = (desired & (1u << 14)) ? native_hooks::Attach(&isometric_input::query[1], isometric_input::HookedKey<1>) : native_hooks::Detach(&isometric_input::query[1], isometric_input::HookedKey<1>);
        if (result == NO_ERROR && ((desired ^ installed_hooks) & (1u << 15)))
          result = (desired & (1u << 15)) ? native_hooks::Attach(&isometric_input::query[2], isometric_input::HookedKey<2>) : native_hooks::Detach(&isometric_input::query[2], isometric_input::HookedKey<2>);
        if (result == NO_ERROR && ((desired ^ installed_hooks) & (1u << 16)))
          result = (desired & (1u << 16)) ? native_hooks::Attach(&native_obstruction::trace, native_obstruction::HookedTrace)
                                          : native_hooks::Detach(&native_obstruction::trace, native_obstruction::HookedTrace);
        if (result == NO_ERROR && ((desired ^ installed_hooks) & (1u << 17)))
          result = (desired & (1u << 17)) ? native_hooks::Attach(&control_axes::get_axes, control_axes::HookedGetAxes)
                                          : native_hooks::Detach(&control_axes::get_axes, control_axes::HookedGetAxes);
        if (result == NO_ERROR && ((desired ^ installed_hooks) & (1u << 18)))
          result = (desired & (1u << 18)) ? native_hooks::Attach(&tool_aim::update[0], tool_aim::HookedUpdate<0>)
                                          : native_hooks::Detach(&tool_aim::update[0], tool_aim::HookedUpdate<0>);
        if (result == NO_ERROR && ((desired ^ installed_hooks) & (1u << 19)))
          result = (desired & (1u << 19)) ? native_hooks::Attach(&tool_aim::update[1], tool_aim::HookedUpdate<1>)
                                          : native_hooks::Detach(&tool_aim::update[1], tool_aim::HookedUpdate<1>);
        if (result == NO_ERROR && ((desired ^ installed_hooks) & (1u << 20)))
          result = (desired & (1u << 20)) ? native_hooks::Attach(&tool_aim::screen_ray, tool_aim::HookedScreenRay)
                                          : native_hooks::Detach(&tool_aim::screen_ray, tool_aim::HookedScreenRay);
        if (result == NO_ERROR && ((desired ^ installed_hooks) & (1u << 22)))
          result = (desired & (1u << 22)) ? native_hooks::Attach(&tool_aim::distance_guard, tool_aim::HookedDistanceGuard)
                                          : native_hooks::Detach(&tool_aim::distance_guard, tool_aim::HookedDistanceGuard);
        if (result == NO_ERROR && ((desired ^ installed_hooks) & (1u << 21)))
          result = (desired & (1u << 21)) ? native_hooks::Attach(&tool_aim::native_cursor_visible, tool_aim::HookedCursorVisible)
                                          : native_hooks::Detach(&tool_aim::native_cursor_visible, tool_aim::HookedCursorVisible);
        return result;
      })) return false;
  installed_hooks = desired;
  isometric_input::ready.store((desired & (7u << 9)) == (7u << 9) && isometric_input::actions_resolved);
  installed = desired != 0;
  for (size_t i = 0; i < entries.size(); ++i)
    if (desired & (1u << i)) std::memcpy(patched[i].data(), entries[i], patched[i].size());
  return true;
}

inline bool Resolve() {
  if (!compatibility::Require(compatibility::Feature::Camera)) return false;
  const auto refuse = [](const char* check, int line) {
    std::ostringstream message;
    message << "Endfield camera resolver: " << check << " (camera.hpp:" << line << ")";
    Log(reshade::log::level::warning, message.str().c_str());
    return false;
  };
  HMODULE module = GetModuleHandleW(L"GameAssembly.dll");
  using ValueSize = int32_t (*)(void*, uint32_t*);
  ValueSize value_size = nullptr;
  const void* (*return_type)(Il2CppMethod) = nullptr;
  void* (*class_from_type)(const void*) = nullptr;
  uint32_t (*method_flags)(Il2CppMethod, uint32_t*) = nullptr;
  int (*field_flags)(void*) = nullptr;
  ResolveICall icall = nullptr;
  if (!ResolveExport(module, "il2cpp_field_static_get_value", &static_get)
      || !ResolveExport(module, "il2cpp_object_get_class", &object_class)
      || !ResolveExport(module, "il2cpp_gchandle_new", &gc_new)
      || !ResolveExport(module, "il2cpp_gchandle_free", &gc_free)
      || !ResolveExport(module, "il2cpp_gchandle_get_target", &gc_target)
      || !ResolveExport(module, "il2cpp_string_length", &string_length)
      || !ResolveExport(module, "il2cpp_string_chars", &string_chars)
      || !ResolveExport(module, "il2cpp_class_value_size", &value_size)
      || !ResolveExport(module, "il2cpp_method_get_return_type", &return_type)
      || !ResolveExport(module, "il2cpp_class_from_type", &class_from_type)
      || !ResolveExport(module, "il2cpp_method_get_flags", &method_flags)
      || !ResolveExport(module, "il2cpp_field_get_flags", &field_flags)
      || !ResolveExport(module, "il2cpp_resolve_icall", &icall)) return refuse("required IL2CPP export missing", __LINE__);
  position_injected = reinterpret_cast<decltype(position_injected)>(icall("UnityEngine.Transform::get_position_Injected(UnityEngine.Vector3&)"));
  const auto game = FindImage("Gameplay.Beyond.dll");
  const auto cine = FindImage("Cinemachine.dll");
  const auto unity = FindImage("UnityEngine.CoreModule.dll");
  if (!game || !cine || !unity || !position_injected) return refuse("camera assembly or Transform position API missing", __LINE__);
  if (!projection::Resolve(unity, cine, class_from_type, return_type, method_flags))
    Log(reshade::log::level::warning, "Endfield enhancer: first-person FOV conversion unavailable; keeping native FOV.");
  is_in_fight = FindMethod(game, "Beyond.Gameplay", "GlobalTagUtils", "IsInFight", 0);
  if (is_in_fight) {
    void* result_class = class_from_type(return_type(is_in_fight));
    uint32_t alignment = 0;
    if (!(method_flags(is_in_fight, nullptr) & 0x10) || !result_class
        || value_size(result_class, &alignment) != 1) is_in_fight = nullptr;
  }
  if (!is_in_fight)
    Log(reshade::log::level::warning, "Endfield enhancer: combat state API unavailable; keeping the configured combat view while enabled.");
  dialogue::available = dialogue::Resolve(game, field_flags, class_from_type, return_type);
  if (!dialogue::available)
    Log(reshade::log::level::warning, "Endfield enhancer: first-person conversation API resolution failed");
  auto state_class = class_from_name(cine, "Cinemachine", "CameraState");
  auto lens_class = class_from_name(cine, "Cinemachine", "LensSettings");
  auto param_class = class_from_name(game, "Beyond.Gameplay.View", "CameraControlParam");
  auto instance_class = class_from_name(game, "Beyond.Gameplay", "GameInstance");
  photo_class = class_from_name(game, "Beyond.Gameplay.View", "SnapshotCameraController");
  level_class = class_from_name(game, "Beyond.Gameplay.View", "LevelCameraController");
  free_class = class_from_name(game, "Beyond.Gameplay.View", "LevelFreeLookCameraController");
  if (!state_class || !lens_class || !param_class || !instance_class || !photo_class || !level_class || !free_class) return refuse("camera class missing", __LINE__);
  uint32_t alignment = 0;
  if (value_size(state_class, &alignment) != state_layout::SIZE) return refuse("CameraState size mismatch", __LINE__);

  for (const auto& field : std::array<std::pair<const char*, size_t>, 5>{{{"Lens", state_layout::LENS + 0x10}, {"RawPosition", state_layout::POSITION + 0x10}, {"RawOrientation", state_layout::ORIENTATION + 0x10}, {"PositionCorrection", state_layout::POSITION_CORRECTION + 0x10}, {"OrientationCorrection", state_layout::ORIENTATION_CORRECTION + 0x10}}}) {
    void* info = class_get_field_from_name(state_class, field.first);
    if (!info || field_get_offset(info) != field.second) {
      std::ostringstream message;
      message << "Endfield camera field: " << field.first << ", expected " << field.second
              << ", observed " << (info ? static_cast<int64_t>(field_get_offset(info)) : -1);
      Log(reshade::log::level::warning, message.str().c_str());
      return refuse("CameraState field offset mismatch", __LINE__);
    }
  }
  for (const auto& field : std::array<std::pair<const char*, size_t>, 3>{{{"FieldOfView", 0x10}, {"NearClipPlane", 0x18}, {"Dutch", 0x20}}}) {
    void* info = class_get_field_from_name(lens_class, field.first);
    if (!info || field_get_offset(info) != field.second) {
      std::ostringstream message;
      message << "Endfield camera field: " << field.first << ", expected " << field.second
              << ", observed " << (info ? static_cast<int64_t>(field_get_offset(info)) : -1);
      Log(reshade::log::level::warning, message.str().c_str());
      return refuse("LensSettings field offset mismatch", __LINE__);
    }
  }
  manager_field = class_get_field_from_name(instance_class, "cameraManager");
  void* first = class_get_field_from_name(photo_class, "<isFirstPerson>k__BackingField");
  void* owner = class_get_field_from_name(param_class, "<controller>k__BackingField");
  if (!manager_field || !(field_flags(manager_field) & 0x10) || !first || !owner) return refuse("camera manager, first-person or controller field missing", __LINE__);
  native_first_person = field_get_offset(first);
  param_controller = field_get_offset(owner);
  if (param_controller != 0x10 || native_first_person < 0x10 || native_first_person > 0x400) return refuse("controller or first-person field offset mismatch", __LINE__);
  controller_method = FindMethod(game, "Beyond.Gameplay.View", "CameraManager", "get_curActiveController", 0);
  brain_method = FindMethod(game, "Beyond.Gameplay.View", "CameraManager", "get_cinemachineBrainCpt", 0);
  character_method = FindMethod(game, "Beyond.Gameplay.Core", "PlayerController", "GetMainCharacter", 0);
  model_method = FindMethod(game, "Beyond.Gameplay.Core", "Entity", "get_modelCom", 0);
  model_go_method = FindMethod(game, "Beyond.Gameplay.View", "BaseModelComponent", "GetModelGo", 0);
  transform_method = FindMethod(unity, "UnityEngine", "GameObject", "get_transform", 0);
  child_count_method = FindMethod(unity, "UnityEngine", "Transform", "get_childCount", 0);
  child_method = FindMethod(unity, "UnityEngine", "Transform", "GetChild", 1);
  name_method = FindMethod(unity, "UnityEngine", "Object", "get_name", 0);
  head_path_method = FindMethod(unity, "UnityEngine", "Transform", "Find", 1);
  if (!head_path_method || !ResolveExport(GetModuleHandleW(L"GameAssembly.dll"), "il2cpp_string_new", &head_path_string)) return refuse("Transform.Find or string allocation API missing", __LINE__);
  if (!controller_method || !brain_method || !character_method || !model_method || !model_go_method
      || !transform_method || !child_count_method || !child_method || !name_method) return refuse("required camera/model/transform method missing or ambiguous", __LINE__);
  if (!(method_flags(character_method, nullptr) & 0x10)
      || class_from_type(return_type(character_method)) != class_from_name(game, "Beyond.Gameplay.Core", "Entity")
      || class_from_type(return_type(model_go_method)) != class_from_name(unity, "UnityEngine", "GameObject")) return refuse("character/model getter signature mismatch", __LINE__);
  auto* push = static_cast<MethodInfo*>(FindMethod(cine, "Cinemachine", "CinemachineBrain", "PushStateToUnityCamera", 1));
  auto* max = static_cast<MethodInfo*>(FindMethod(game, "Beyond.Gameplay.View", "CameraControlParam", "get_maxZoom", 0));
  auto* body = static_cast<MethodInfo*>(FindMethod(game, "Beyond.Gameplay.View", "Dynamic3rdPersonFollow", "get_ZoomScaleMax", 0));
  if (!push || !max || !body) return refuse("camera push or zoom method missing or ambiguous", __LINE__);
  auto* tail_tick = static_cast<MethodInfo*>(FindMethod(game, "Beyond.Gameplay.View", "CameraManager", "TailLateTick", 1));
  auto* input_tick = static_cast<MethodInfo*>(FindMethod(game, "Beyond.Gameplay.View", "CameraManager", "Tick", 1));
  const void* (*parameter_type)(Il2CppMethod, uint32_t) = nullptr;
  if (!ResolveExport(module, "il2cpp_method_get_param", &parameter_type)) return refuse("method parameter metadata API missing", __LINE__);
  for (auto* tick : {tail_tick, input_tick})
    if (!tick || (method_flags(tick, nullptr) & 0x10)
        || class_from_type(parameter_type(tick, 0)) != class_from_name(FindImage("mscorlib.dll"), "System", "Single")
        || class_from_type(return_type(tick)) != class_from_name(FindImage("mscorlib.dll"), "System", "Void")) return refuse("camera Tick/TailLateTick signature mismatch", __LINE__);
  auto* module_yaw = static_cast<MethodInfo*>(FindMethod(game, "Beyond.Gameplay.View", "CameraControlAutoYaw", "_NeedAutoYaw", 1));
  auto* legacy_yaw = static_cast<MethodInfo*>(FindMethod(game, "Beyond.Gameplay.View", "LevelFreeLookCameraController", "_NeedAutoYaw", 1));
  for (auto* yaw : {module_yaw, legacy_yaw})
    if (!yaw || (method_flags(yaw, nullptr) & 0x10)
        || class_from_type(parameter_type(yaw, 0)) != class_from_name(game, "Beyond.Gameplay.Core", "Entity")
        || class_from_type(return_type(yaw)) != class_from_name(FindImage("mscorlib.dll"), "System", "Boolean")) return refuse("automatic yaw method signature mismatch", __LINE__);
  auto* aim = static_cast<MethodInfo*>(FindMethod(game, "Beyond.Gameplay.View", "CharacterAnimationBlackboard", "_UpdateLookatParameter", 2));
  if (!aim || (method_flags(aim, nullptr) & 0x10)
      || class_from_type(parameter_type(aim, 0)) != class_from_name(FindImage("mscorlib.dll"), "System", "Single")
      || class_from_type(return_type(aim)) != class_from_name(FindImage("mscorlib.dll"), "System", "Void")) return refuse("look-at method signature mismatch", __LINE__);
  void* temp_class = class_from_type(parameter_type(aim, 1));
  void* aim_camera = temp_class ? class_get_field_from_name(temp_class, "cameraForward") : nullptr;
  void* aim_entity = temp_class ? class_get_field_from_name(temp_class, "entityForward") : nullptr;
  void* aim_right = temp_class ? class_get_field_from_name(temp_class, "entityRight") : nullptr;
  uint32_t temp_alignment = 0;
  if (!aim_camera || !aim_entity || !aim_right || value_size(temp_class, &temp_alignment) != 0x5c
      || field_get_offset(aim_camera) != 0x60 || field_get_offset(aim_entity) != 0x48
      || field_get_offset(aim_right) != 0x54) return refuse("look-at parameter layout mismatch", __LINE__);
  entries = {NativePointer(push), NativePointer(max), NativePointer(body), NativePointer(tail_tick), NativePointer(input_tick), NativePointer(module_yaw), NativePointer(legacy_yaw), NativePointer(aim)};
  for (size_t i = 0; i < 8; ++i)
    if (!compatibility::Target(compatibility::Feature::Camera, module, entries[i])) return refuse("hook target outside executable memory", __LINE__);
  if (!movement::Resolve(game, value_size, class_from_type)) return refuse("movement resolver failed", __LINE__);
  if (!motion::Resolve(unity, cine, icall)) return refuse("camera motion resolver failed", __LINE__);
  efmi::get_scale = reinterpret_cast<decltype(efmi::get_scale)>(icall("UnityEngine.Transform::get_localScale_Injected"));
  efmi::set_scale = reinterpret_cast<decltype(efmi::set_scale)>(icall("UnityEngine.Transform::set_localScale_Injected"));
  if (!efmi::get_scale || !efmi::set_scale)
    Log(reshade::log::level::warning, "Endfield enhancer: EFMI head hiding unavailable; transform scale API missing");
  freecam::available.store(freecam::Resolve(game, value_size, class_from_type, return_type, method_flags));
  if (!freecam::available.load())
    Log(reshade::log::level::warning, "Endfield enhancer: free camera input API unsupported; free camera disabled");
  native_aim::update = reinterpret_cast<native_aim::Update>(entries[7]);
  auto_yaw::module_need = reinterpret_cast<auto_yaw::NeedYaw>(entries[5]);
  auto_yaw::legacy_need = reinterpret_cast<auto_yaw::NeedYaw>(entries[6]);
  motion::tail_tick = reinterpret_cast<motion::CameraTick>(entries[3]);
  motion::input_tick = reinterpret_cast<motion::CameraTick>(entries[4]);
  push_state = reinterpret_cast<PushState>(entries[0]);
  param_max = reinterpret_cast<GetFloat>(entries[1]);
  body_max = reinterpret_cast<GetFloat>(entries[2]);
  return true;
}
}  // namespace detail

inline void OnPresent() {
  using namespace detail;
  const auto clamp = [](float value, float low, float high, float fallback = 0.f) {
    return std::isfinite(value) ? std::clamp(value, low, high) : fallback;
  };

  const bool top_down = isometric_mode < .5f;
  const bool fp_active = first_person >= .5f && isometric < .5f;
  const int target_view = static_cast<int>(clamp(combat_view, 0, 3));
  const bool combat_enabled = third_person_in_combat >= .5f;
  const bool needs_fp = fp_active || (combat_enabled && target_view == 1);
  const bool needs_isometric = isometric >= .5f || (combat_enabled && target_view >= 2);
  const bool enabled = combat_enabled || isometric >= .5f || fov_override >= .5f || zoom_limit_enabled >= .5f
                       || height_enabled >= .5f || horizontal_enabled >= .5f || distance_enabled >= .5f
                       || pitch_enabled >= .5f || yaw_enabled >= .5f || roll_enabled >= .5f
                       || freecam::requested.load();
  fov = fov >= 20.f ? clamp(fov, 20, 120, 60) : 60.f;
  AcquireSRWLockExclusive(&values_lock);
  values = {enabled && !unavailable, true, true, fp_active && !unavailable, hide_head >= 0.5f, fill_neck_hole >= 0.5f,
            height_enabled >= .5f ? clamp(height, -10, 10) : 0.f, horizontal_enabled >= .5f ? clamp(horizontal, -10, 10) : 0.f, distance_enabled >= .5f ? clamp(distance, -10, 50) : 0.f,
            pitch_enabled >= .5f ? clamp(pitch, -89, 89) : 0.f, yaw_enabled >= .5f ? clamp(yaw, -180, 180) : 0.f, roll_enabled >= .5f ? clamp(roll, -180, 180) : 0.f,
            fov, zoom_limit_enabled >= .5f ? clamp(zoom_limit, 1, 5, 1) : 1.f,
            clamp(eye_height, -0.5f, 0.5f, 0.05f), clamp(eye_forward, 0, 0.5f, 0.03f),
            extend_look_range >= 0.5f ? 1.10f : 1.f, extend_look_range >= 0.5f ? 1.50f : 1.f,
            clamp(first_person_fov, 20, 120, 90), first_person_movement >= 0.5f,
            clamp(side_look_limit, 0, 90, 60), first_person_dialogue >= .5f,
            animation_facing >= .5f && animation_facing < 1.5f,
            animation_facing >= 1.5f && animation_facing < 2.5f,
            animation_facing >= 2.5f, clamp(animation_motion, 0, 100, 35) * .01f,
            fov_override >= .5f, first_person_fov_override >= .5f,
            third_person_in_combat >= .5f, smooth_transition >= .5f, efmi_compatibility >= .5f,
            combat_return_delay_enabled >= .5f ? clamp(combat_return_delay, 1, 6, 3) : 0.f, combat_on_attack >= .5f,
            isometric >= .5f && !unavailable, isometric_conversation_transition >= .5f, isometric_labels >= .5f, !top_down, top_down ? clamp(top_down_angle, 60, 90, 90) : clamp(isometric_angle, 20, 80, 55),
            clamp(top_down ? top_down_distance : isometric_distance, 3, 60, 8),
            clamp(top_down ? top_down_fov : isometric_fov, 20, 90, 45),
            clamp(top_down ? top_down_side : isometric_side, -180, 180), camera_collision >= .5f,
            clamp(collision_overhead_height, 0.f, 20.f, 2.5f),
            clamp(collision_recovery_delay, 0.f, 5.f, 3.f)};
  combat_values = values;
  combat_values.first_person = target_view == 1 && !unavailable;
  combat_values.isometric = target_view >= 2 && !unavailable;
  combat_values.isometric_arpg = target_view == 3;
  combat_values.isometric_angle = target_view == 2 ? clamp(top_down_angle, 60, 90, 90) : clamp(isometric_angle, 20, 80, 55);
  combat_values.isometric_distance = clamp(target_view == 2 ? top_down_distance : isometric_distance, 3, 60, 8);
  combat_values.isometric_fov = clamp(target_view == 2 ? top_down_fov : isometric_fov, 20, 90, 45);
  combat_values.isometric_side = clamp(target_view == 2 ? top_down_side : isometric_side, -180, 180);
  // Each view uses its own saved profile; temporary switches never change preferences.
  for (auto* profile : {&values, &combat_values}) {
    if (!profile->enabled || profile->first_person || profile->isometric) {
      profile->height = profile->horizontal = profile->distance = 0.f;
      profile->pitch = profile->yaw = profile->roll = 0.f;
    }
    if (!profile->enabled) profile->zoom_limit = 1.f;
  }
  ReleaseSRWLockExclusive(&values_lock);
  if (unavailable || shutting_down.load(std::memory_order_relaxed)) return;
  uint32_t desired = enabled || fp_active || freecam::requested.load() || lens_probe::geometry_readback::active.load(std::memory_order_acquire) ? 1u : 0u;
  if (zoom_limit_enabled >= .5f && zoom_limit != 1.f) desired |= (1u << 1) | (1u << 2);
  if (needs_fp || needs_isometric || freecam::requested.load()) desired |= (1u << 3) | (1u << 4);
  if (needs_isometric) desired |= 1u << 17;
  if (needs_fp || needs_isometric) desired |= 15u << 18;
  if (needs_fp) desired |= 1u << 22;
  // Share the existing action callbacks; leave low-level KeyboardHandler hooks disabled.
  if (installed && needs_isometric) {
    try {
      if (isometric_input::ResolveActions()) {
        desired |= 7u << 9;
        isometric_input::ready.store((installed_hooks & (7u << 9)) == (7u << 9));
      }
    } catch (...) {
      // Startup dependencies can be absent; retry while the mode is enabled.
    }
  }
  if (needs_isometric && isometric_labels >= .5f) desired |= 1u << 12;
  if (freecam::requested.load()) desired |= (1u << 9) | (1u << 10) | (1u << 11);
  if (needs_fp && first_person_movement >= .5f) desired |= (1u << 5) | (1u << 6) | (1u << 7);
  if (needs_fp && hide_head >= .5f && efmi_compatibility < .5f
      && !mesh_runtime::clone_unavailable) desired |= 1u << 8;
  const bool newly_requested = (desired & ~last_requested_hooks) != 0;
  last_requested_hooks = desired;
  if (installed) {
    if (desired == installed_hooks) {
      cleanup_requested.store(false, std::memory_order_release);
      cleanup_ready.store(false);
      return;
    }
    // Adding hooks does not require restoring an existing consumer's state.
    if ((installed_hooks & ~desired) == 0) {
      if (UpdateHooks(desired)) {
        cleanup_requested.store(false, std::memory_order_release);
        cleanup_ready.store(false);
      }
      return;
    }
    // The user's smooth exit is still an active camera operation. Finish it
    // before requesting restoration and detaching its hooks.
    const int requested_mode = combat_enabled && combat_suppressed.load() ? target_view
                               : isometric >= .5f                         ? (top_down ? 2 : 3)
                               : fp_active                                ? 1
                                                                          : 0;
    const int rendered_mode = gameplay_handoff_mode.load();
    if (gameplay_handoff_live.load(std::memory_order_acquire)
        || (rendered_mode != requested_mode && (rendered_mode >= 2 || requested_mode >= 2))
        || (requested_mode != 1 && smooth_transition >= .5f
            && perspective_visible.load(std::memory_order_acquire))) {
      cleanup_requested.store(false, std::memory_order_release);
      cleanup_ready.store(false);
      return;
    }
    cleanup_requested.store(true, std::memory_order_release);
    if (!cleanup_ready.load(std::memory_order_acquire)) return;
    if (!UpdateHooks(desired)) return;
    cleanup_ready.store(false);
    cleanup_requested.store(false, std::memory_order_release);
    return;
  }
  if (!desired) return;
  if (!newly_requested && present_count != 1 && present_count % 120 != 0) return;
  if (!compatibility::Allowed(compatibility::Feature::Camera) || !ResolveApi() || !FindImage("Gameplay.Beyond.dll")) return;
  const bool resolved = compatibility::Validate(compatibility::Feature::Camera, Resolve);
  if (!resolved || !UpdateHooks(desired)) {
    allocation_failed.store(resolved && native_hooks::last_error == ERROR_NOT_ENOUGH_MEMORY);
    if (resolved) compatibility::Activated(compatibility::Feature::Camera, false);
    unavailable = true;
    AcquireSRWLockExclusive(&values_lock);
    values.enabled = false;
    values.first_person = false;
    ReleaseSRWLockExclusive(&values_lock);
    Log(reshade::log::level::warning, resolved
                                          ? "Endfield enhancer: Camera hook installation failed; camera controls disabled."
                                          : "Endfield enhancer: Camera methods or layout unsupported; camera hooks refused.");
    return;
  }
  for (size_t i = 0; i < entries.size(); ++i)
    if (entries[i]) std::memcpy(patched[i].data(), entries[i], patched[i].size());
  installed = true;
  compatibility::Activated(compatibility::Feature::Camera, true);
  Log(reshade::log::level::info, "Endfield enhancer: Camera controls installed.");
}
inline void Shutdown() {
  lens::Publish({});
  using namespace detail;
  if (movement::game_thread.load() == GetCurrentThreadId()) collision::Reset();
  freecam::requested.store(false);
  freecam::StopMouse();
  if (movement::game_thread.load() == GetCurrentThreadId())
    freecam::Release();
  else if (freecam::active.load())
    Log(reshade::log::level::warning, "Endfield enhancer: disable free camera before hot-unloading on another thread");
  AcquireSRWLockExclusive(&values_lock);
  values.enabled = false;
  values.first_person = false;
  ReleaseSRWLockExclusive(&values_lock);
  uncensor::force_body_visible.store(false, std::memory_order_relaxed);
  if (!installed) return;

  if (movement::game_thread.load() == GetCurrentThreadId())
    movement::Release();
  else if (movement::attached)
    Log(reshade::log::level::warning, "Endfield enhancer: off-thread unload with first-person facing active; disable First Person and Camera Controls before hot-unloading.");
  for (size_t i = 0; i < entries.size(); ++i) {
    if ((installed_hooks & (1u << i)) && std::memcmp(entries[i], patched[i].data(), patched[i].size())) {
      Log(reshade::log::level::error, "Endfield enhancer: Camera hook changed; refusing to overwrite another patch.");
      return;
    }
  }
  if (UpdateHooks(0)) {
    installed = false;
    gameplay_handoff = {};
    gameplay_handoff_live.store(false);
    gameplay_handoff_mode.store(0);
    perspective = {};
    isometric_orbit = {};
    isometric_handoff = {};
    perspective_visible.store(false, std::memory_order_release);
    perspective_controller = nullptr;
    combat_suppressed.store(false, std::memory_order_relaxed);
    ReleaseHead();
    dialogue::ResetView();
  } else
    Log(reshade::log::level::error, "Endfield enhancer: Camera hook detach failed.");
}
}  // namespace endfield::camera
