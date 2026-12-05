#pragma once

namespace freecam {
#include "camera_free_look.hpp"
inline std::atomic_bool requested{false}, active{false}, available{false};
using TriggerCallback = bool (*)(void*, bool, bool, MethodInfo*);
inline TriggerCallback trigger_callback = nullptr;
inline bool HookedTriggerCallback(void* binding, bool is_repeat, bool allow_failure_delay, MethodInfo* method) {
  // Native key-state tracking still runs; only game action callbacks are suppressed.
  if (requested.load() || active.load() || isometric_input::BlockAction(binding, false)) return false;
  return tool_aim::DispatchInput(binding, is_repeat, allow_failure_delay, method, trigger_callback);
}
using KeyFeedback = void (*)(void*, bool, MethodInfo*);
inline std::array<KeyFeedback, 2> key_feedback{};
template <size_t Index>
inline void HookedKeyFeedback(void* button, bool action_trigger, MethodInfo* method) {
  if (requested.load() || active.load() || isometric_input::BlockAction(button, true)) return;
  key_feedback[Index](button, action_trigger, method);
}
inline float speed = 5.f;
inline float movement_mode = 0.f, hold_right_mouse = 0.f;
inline Il2CppMethod player_controller, add_mask, remove_mask, get_mask;
inline uint32_t player_root = 0;
inline Il2CppMethod limit_move, remove_limit_move, limit_x, limit_y;
inline uint32_t movement_handle = 0;
inline bool owns_movement_limit = false;
inline uint32_t mask_handle = 0;
inline bool owns_mask = false;
inline Vec3 position{};
inline float heading = 0.f, elevation = 0.f, reference_pitch = 0.f, bank = 0.f;
inline double last_tick = 0;
inline std::atomic_bool read_mouse = false;
inline SRWLOCK cursor_clip_lock = SRWLOCK_INIT;
inline bool cursor_clipped = false;
inline RECT cursor_clip_rect{};
inline Il2CppMethod mouse_axis = nullptr, mouse_frame = nullptr, input_manager_instance = nullptr;
inline void* input_manager_class = nullptr;
inline uint32_t mouse_x_root = 0, mouse_y_root = 0;
inline int32_t last_mouse_frame = -1;

inline void UpdateCursorClip(HWND window, bool confine) {
  AcquireSRWLockExclusive(&cursor_clip_lock);
  RECT current{};
  const bool have_current = GetClipCursor(&current) != FALSE;
  const bool owns_current = cursor_clipped && have_current && EqualRect(&current, &cursor_clip_rect);
  RECT client{};
  POINT origin{}, corner{};
  bool valid = confine && window && GetForegroundWindow() == window && !IsIconic(window)
               && GetClientRect(window, &client) && client.right > 0 && client.bottom > 0;
  if (valid) {
    corner = {client.right, client.bottom};
    valid = ClientToScreen(window, &origin) && ClientToScreen(window, &corner);
  }
  if (valid) {
    const RECT desired{origin.x, origin.y, corner.x, corner.y};
    if (ClipCursor(&desired)) {
      cursor_clip_rect = desired;
      cursor_clipped = true;
    }
  } else {
    // Release only our confinement, without overwriting another owner's rectangle.
    if (!owns_current || ClipCursor(nullptr)) cursor_clipped = false;
  }
  ReleaseSRWLockExclusive(&cursor_clip_lock);
}

inline void StopMouse() {
  read_mouse = false;
  UpdateCursorClip(nullptr, false);
}
struct Input {
  Vec3 move{};
  float yaw = 0.f, pitch = 0.f, speed = 5.f;
  int movement_mode = 0;
  ULONGLONG stamp = 0;
};
inline Input input;
inline SRWLOCK input_lock = SRWLOCK_INIT;

inline void Release() {
  bookmarks::Cancel();
  StopMouse();
  active.store(false);
  world_freeze::EnforceFreecam();
  last_tick = 0;
  look::bindings.clear();
  look::data_manager_field = nullptr;
  if (mouse_x_root) gc_free(mouse_x_root);
  if (mouse_y_root) gc_free(mouse_y_root);
  mouse_x_root = mouse_y_root = 0;
  mouse_axis = mouse_frame = input_manager_instance = nullptr;
  input_manager_class = nullptr;
  last_mouse_frame = -1;
  if (owns_movement_limit) {
    try {
      void* args[]{&movement_handle};
      // The native remover verifies the handle; a newer owner's limit stays intact.
      movement::Call(remove_limit_move, gc_target(player_root), args);
      owns_movement_limit = false;
    } catch (...) {
      return;
    }
  }
  if (owns_mask) {
    try {
      void* args[]{&mask_handle};

      movement::Call(remove_mask, gc_target(player_root), args);
      owns_mask = false;
    } catch (...) {
      return;
    }
  }
  if (player_root) gc_free(player_root);
  player_root = 0;
}

inline void Maintain() {
  if (!requested.load() && !player_root) return;
  movement::game_thread = GetCurrentThreadId();
  const Values settings = ReadValues();
  void* controller = settings.enabled ? Context(settings) : nullptr;
  if (!requested.load() || !available.load() || !controller
      || (object_class(controller) != level_class && object_class(controller) != free_class
          && object_class(controller) != photo_class)) {
    requested.store(false);
    Release();
  }
}

inline bool Apply(void* brain, void* state, MethodInfo* method) {
  if (!requested.load() || !available.load()) return false;
  if ((owns_mask || owns_movement_limit) && !active.load()) {
    requested.store(false);
    Release();
    return false;
  }
  try {
    void* player = movement::Call(player_controller);
    if (!player || (player_root && gc_target(player_root) != player)) {
      requested.store(false);
      Release();
      return false;
    }
    if (!active.load()) {
      position = Read<Vec3>(state, state_layout::POSITION) + Read<Vec3>(state, state_layout::POSITION_CORRECTION);
      Quat rotation = Read<Quat>(state, state_layout::ORIENTATION) * Read<Quat>(state, state_layout::ORIENTATION_CORRECTION);
      void* camera = Invoke(motion::output_camera, brain);
      void* transform = camera ? Invoke(movement::component_transform, camera) : nullptr;
      if (transform) {
        position_injected(transform, &position);
        rotation = movement::Value<Quat>(movement::world_rotation, transform);
      }
      if (!Finite(position) || !Unit(rotation)) throw std::runtime_error("Invalid camera pose");
      const Values adjustments = ReadValues();
      const auto base = RemoveFreeCameraAdjustments(position, rotation, adjustments.height, adjustments.horizontal, adjustments.distance,
                                                    adjustments.pitch, adjustments.yaw, adjustments.roll);
      position = base.position;
      rotation = base.rotation;
      const Vec3 forward = Rotate(rotation, {0, 0, 1});
      heading = std::atan2(forward.x, forward.z) * 57.295779513f;
      elevation = std::clamp(-std::atan2(forward.y, std::hypot(forward.x, forward.z)) * 57.295779513f, -89.f, 89.f);
      reference_pitch = elevation;
      const Quat upright = AxisAngle({0, 1, 0}, heading) * AxisAngle({1, 0, 0}, elevation);
      const Vec3 up = Rotate(Quat{-upright.x, -upright.y, -upright.z, upright.w} * rotation, {0, 1, 0});
      bank = std::atan2(-up.x, up.y) * 57.295779513f;
      player_root = gc_new(player, false);
      if (!player_root) throw std::runtime_error("Unable to root player controller");
      int32_t mask = 0;
      void* args[]{&mask};
      void* result = movement::Call(add_mask, gc_target(player_root), args);
      if (!result) throw std::runtime_error("Missing input mask handle");
      mask_handle = *static_cast<uint32_t*>(object_unbox(result));
      owns_mask = true;
      if (movement::Value<int32_t>(get_mask, gc_target(player_root)) != 0)
        throw std::runtime_error("Player input mask was not applied");
      if (movement::Value<bool>(limit_x, player) || movement::Value<bool>(limit_y, player))
        throw std::runtime_error("Another system owns the player movement limit");
      bool limit = true;
      std::array<float, 2> range{0.f, 0.f};
      void* limit_args[]{&limit, &limit, &range, &range};
      void* limit_result = movement::Call(limit_move, player, limit_args);
      if (!limit_result) throw std::runtime_error("Missing movement limit handle");
      movement_handle = *static_cast<uint32_t*>(object_unbox(limit_result));
      owns_movement_limit = true;
      if (!movement::Value<bool>(limit_x, player) || !movement::Value<bool>(limit_y, player))
        throw std::runtime_error("Player movement limit was not applied");
      movement::Release();
      mesh_runtime::UpdateBinding(false);
      ReleaseHead();
      dialogue::ResetView();
      uncensor::force_body_visible.store(false, std::memory_order_relaxed);
      AcquireSRWLockExclusive(&input_lock);
      input = {};
      ReleaseSRWLockExclusive(&input_lock);
      active.store(true);
    }
    AcquireSRWLockExclusive(&input_lock);
    Input sample = input;
    input.yaw = input.pitch = 0.f;
    ReleaseSRWLockExclusive(&input_lock);
    if (read_mouse.load() && GetTickCount64() - sample.stamp < 250) {
      if (!mouse_axis) {
        const auto input_image = FindImage("Input.Beyond.dll");
        const auto core = FindImage("UnityEngine.CoreModule.dll");
        input_manager_class = input_image ? class_from_name(input_image, "Beyond.Input", "InputManager") : nullptr;
        const auto axis = FindUniqueMethod(input_manager_class, "GetAxis", 1);
        const auto frame = FindMethod(core, "UnityEngine", "Time", "get_frameCount", 0);
        void* (*string_new)(const char*) = nullptr;
        const void* (*parameter)(Il2CppMethod, uint32_t) = nullptr;
        const void* (*result_type)(Il2CppMethod) = nullptr;
        int (*type_kind)(const void*) = nullptr;
        uint32_t (*flags)(Il2CppMethod, uint32_t*) = nullptr;
        void* (*parent)(void*) = nullptr;
        HMODULE module = GetModuleHandleW(L"GameAssembly.dll");
        if (!axis || !frame || !ResolveExport(module, "il2cpp_class_get_parent", &parent)
            || !ResolveExport(module, "il2cpp_string_new", &string_new)
            || !ResolveExport(module, "il2cpp_method_get_param", &parameter)
            || !ResolveExport(module, "il2cpp_method_get_return_type", &result_type)
            || !ResolveExport(module, "il2cpp_type_get_type", &type_kind)
            || !ResolveExport(module, "il2cpp_method_get_flags", &flags)
            || (flags(axis, nullptr) & 0x10) || !(flags(frame, nullptr) & 0x10)
            || type_kind(parameter(axis, 0)) != 14 || type_kind(result_type(axis)) != 12
            || type_kind(result_type(frame)) != 8)
          throw std::runtime_error("Native mouse input API unavailable");
        for (void* type = input_manager_class; type; type = parent(type)) {
          input_manager_instance = FindUniqueMethod(type, "get_instance", 0);
          if (input_manager_instance) break;
        }
        if (!input_manager_instance || !(flags(input_manager_instance, nullptr) & 0x10))
          throw std::runtime_error("Native input manager instance unavailable");
        mouse_x_root = gc_new(string_new("Mouse X"), false);
        mouse_y_root = gc_new(string_new("Mouse Y"), false);
        if (!mouse_x_root || !mouse_y_root) throw std::runtime_error("Unable to root mouse axes");
        mouse_axis = axis;
        mouse_frame = frame;
      }
      const int32_t frame = movement::Value<int32_t>(mouse_frame, nullptr);
      if (frame != last_mouse_frame) {
        void* x_args[]{gc_target(mouse_x_root)};
        void* y_args[]{gc_target(mouse_y_root)};
        void* manager = movement::Call(input_manager_instance);
        if (!manager || object_class(manager) != input_manager_class)
          throw std::runtime_error("Unexpected native input manager instance");
        const float x = movement::Value<float>(mouse_axis, manager, x_args);
        const float y = movement::Value<float>(mouse_axis, manager, y_args);
        if (!std::isfinite(x) || !std::isfinite(y)) throw std::runtime_error("Invalid relative mouse input");
        if (last_mouse_frame >= 0) {
          const Vec3 delta = look::Sample(Context(ReadValues()), x, y, reference_pitch);
          if (!Finite(delta)) throw std::runtime_error("Invalid native look scaling");
          sample.yaw = delta.x;
          sample.pitch = delta.y;
        }
        last_mouse_frame = frame;
      }
    } else {
      last_mouse_frame = -1;
    }
    const double now = movement::ClockSeconds();
    const float dt = last_tick ? std::clamp(float(now - last_tick), 0.f, .05f) : 0.f;
    last_tick = now;
    if (GetTickCount64() - sample.stamp < 250) {
      heading = std::remainder(heading + sample.yaw, 360.f);
      elevation = std::clamp(elevation + sample.pitch, -89.f, 89.f);
      const Quat view = AxisAngle({0, 1, 0}, heading) * AxisAngle({1, 0, 0}, elevation) * AxisAngle({0, 0, 1}, bank);
      Vec3 direction;
      switch (sample.movement_mode) {
        case 1:  direction = Rotate(AxisAngle({0, 1, 0}, heading), sample.move); break;
        case 2:  direction = Rotate(view, sample.move); break;
        default: direction = Rotate(view, {sample.move.x, 0, sample.move.z}) + Vec3{0, sample.move.y, 0}; break;
      }
      const float length = std::sqrt(direction.x * direction.x + direction.y * direction.y + direction.z * direction.z);
      if (length > 1.f) direction = direction * (1.f / length);
      position = position + direction * (sample.speed * dt);
    }
    bookmarks::Tick(&position, &heading, &elevation, &bank);
    alignas(16) std::array<uint8_t, state_layout::SIZE> copy;
    std::memcpy(copy.data(), state, copy.size());
    const Values settings = ReadValues();
    const auto view = AdjustFreeCamera(position, AxisAngle({0, 1, 0}, heading) * AxisAngle({1, 0, 0}, elevation) * AxisAngle({0, 0, 1}, bank),
                                       settings.height, settings.horizontal, settings.distance, settings.pitch, settings.yaw, settings.roll);
    Write(copy.data(), state_layout::POSITION, view.position);
    Write(copy.data(), state_layout::ORIENTATION, view.rotation);
    Write(copy.data(), state_layout::POSITION_CORRECTION, Vec3{});
    Write(copy.data(), state_layout::ORIENTATION_CORRECTION, Quat{0, 0, 0, 1});
    if (settings.first_person ? settings.first_person_fov_override : settings.fov_override)
      Write(copy.data(), state_layout::FOV, settings.first_person ? projection::FirstPersonVertical(brain, settings.first_person_fov, Read<float>(state, state_layout::FOV)) : settings.fov);
    Write(copy.data(), state_layout::DUTCH, 0.f);
    push_state(brain, copy.data(), method);
    return true;
  } catch (const std::exception& error) {
    Log(reshade::log::level::warning, (std::string("Endfield enhancer: free camera stopped: ") + error.what()).c_str());
  } catch (...) {
    Log(reshade::log::level::warning, "Endfield enhancer: free camera refused a pose or managed input operation");
  }
  requested.store(false);
  Release();
  return false;
}

inline bool Resolve(Il2CppImage game, int32_t (*value_size)(void*, uint32_t*),
                    void* (*class_from_type)(const void*), const void* (*return_type)(Il2CppMethod),
                    uint32_t (*method_flags)(Il2CppMethod, uint32_t*)) {
  player_controller = FindMethod(game, "Beyond.Gameplay", "GameInstance", "get_playerController", 0);
  add_mask = FindMethod(game, "Beyond.Gameplay.Core", "PlayerController", "AddActionEnableMask", 1);
  remove_mask = FindMethod(game, "Beyond.Gameplay.Core", "PlayerController", "RemoveActionEnableMask", 1);
  get_mask = FindMethod(game, "Beyond.Gameplay.Core", "PlayerController", "get_playerActionEnableMask", 0);
  limit_move = FindMethod(game, "Beyond.Gameplay.Core", "PlayerController", "LimitMoveAxis", 4);
  remove_limit_move = FindMethod(game, "Beyond.Gameplay.Core", "PlayerController", "RemoveLimitMoveAxis", 1);
  limit_x = FindMethod(game, "Beyond.Gameplay.Core", "PlayerController", "get_limitInputX", 0);
  limit_y = FindMethod(game, "Beyond.Gameplay.Core", "PlayerController", "get_limitInputY", 0);
  const void* (*parameter)(Il2CppMethod, uint32_t) = nullptr;
  if (!limit_move || !remove_limit_move || !limit_x || !limit_y || !player_controller || !add_mask || !remove_mask || !get_mask
      || !ResolveExport(GetModuleHandleW(L"GameAssembly.dll"), "il2cpp_method_get_param", &parameter)) return false;
  auto system = FindImage("mscorlib.dll");
  uint32_t alignment = 0;
  void* boolean = class_from_name(system, "System", "Boolean");
  void* vector = class_from_name(FindImage("UnityEngine.CoreModule.dll"), "UnityEngine", "Vector2");
  if (!boolean || !vector || value_size(vector, &alignment) != 8) return false;
  for (auto method : {limit_move, remove_limit_move, limit_x, limit_y})
    if (method_flags(method, nullptr) & 0x10) return false;
  if (class_from_type(return_type(limit_move)) != class_from_name(system, "System", "UInt32")
      || class_from_type(parameter(remove_limit_move, 0)) != class_from_name(system, "System", "UInt32")
      || class_from_type(return_type(remove_limit_move)) != boolean
      || class_from_type(return_type(limit_x)) != boolean || class_from_type(return_type(limit_y)) != boolean
      || class_from_type(parameter(limit_move, 0)) != boolean || class_from_type(parameter(limit_move, 1)) != boolean
      || class_from_type(parameter(limit_move, 2)) != vector || class_from_type(parameter(limit_move, 3)) != vector) return false;
  return (method_flags(player_controller, nullptr) & 0x10)
         && !(method_flags(add_mask, nullptr) & 0x10) && !(method_flags(remove_mask, nullptr) & 0x10)
         && class_from_type(return_type(player_controller)) == class_from_name(game, "Beyond.Gameplay.Core", "PlayerController")
         && class_from_type(return_type(add_mask)) == class_from_name(system, "System", "UInt32")
         && class_from_type(parameter(remove_mask, 0)) == class_from_name(system, "System", "UInt32")
         && class_from_type(return_type(remove_mask)) == class_from_name(system, "System", "Boolean")
         && class_from_type(parameter(add_mask, 0)) == class_from_type(return_type(get_mask))
         && value_size(class_from_type(parameter(add_mask, 0)), &alignment) == 4;
}

struct Controls {
  bool exit = false, forward = false, backward = false, left = false, right = false;
  bool down = false, up = false, boost = false, slow = false;
};
inline void OnFrame(reshade::api::effect_runtime* runtime, const Controls& controls, bool allow_input = true) {
  const bool focused = runtime->get_hwnd() == GetForegroundWindow();
  if (active.load() && !available.load()) requested.store(false);
  if (focused && allow_input && !ImGui::GetIO().WantCaptureKeyboard && controls.exit) requested.store(false);
  Input sample;
  sample.stamp = GetTickCount64();
  sample.movement_mode = std::isfinite(movement_mode) ? static_cast<int>(std::clamp(movement_mode, 0.f, 2.f)) : 0;
  const bool looking = focused && requested.load() && active.load() && allow_input
                       && !ImGui::GetIO().WantCaptureKeyboard && !ImGui::GetIO().WantCaptureMouse
                       && (hold_right_mouse < .5f || runtime->is_mouse_button_down(1));
  UpdateCursorClip(static_cast<HWND>(runtime->get_hwnd()), looking);
  read_mouse.store(looking);
  if (focused && requested.load() && active.load()) {
    if (allow_input && !ImGui::GetIO().WantCaptureKeyboard && !ImGui::GetIO().WantCaptureMouse) {
      sample.move = {float(controls.right) - float(controls.left),
                     float(controls.up) - float(controls.down),
                     float(controls.forward) - float(controls.backward)};
      sample.speed = std::isfinite(speed) ? std::clamp(speed, .1f, 50.f) : 5.f;
      if (controls.slow)
        sample.speed *= .25f;
      else if (controls.boost)
        sample.speed *= 4.f;
    }
  }
  AcquireSRWLockExclusive(&input_lock);
  sample.yaw += input.yaw;
  sample.pitch += input.pitch;
  input = sample;
  ReleaseSRWLockExclusive(&input_lock);
}
}  // namespace freecam
