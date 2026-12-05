#define NOMINMAX
#include <Windows.h>
#include <array>
#include <atomic>
#include <cassert>
#include <cstring>
#include <map>
#include <stdexcept>
#include <vector>
#include "../../camera/camera_free_pose.hpp"
#include "../../camera/camera_math.hpp"
#include "../../camera/camera_state_layout.hpp"
#include "../../ui/world_freeze.hpp"

namespace reshade {
namespace log {
enum class level { info,
                   warning };
}
namespace api {
struct effect_runtime {
  void* window = nullptr;
  bool right_mouse = false;
  void* get_hwnd() { return window; }
  bool is_key_pressed(int) { return false; }
  bool is_key_down(int) { return false; }
  bool is_mouse_button_down(int button) {
    assert(button == 1);
    return right_mouse;
  }
  void block_input_next_frame() {}
};
}  // namespace api
}  // namespace reshade
struct ImVec2 {
  float x = 0, y = 0;
};
namespace ImGui {
struct IO {
  bool WantCaptureKeyboard = false, WantCaptureMouse = false;
  ImVec2 MouseDelta{};
};
inline IO& GetIO() {
  static IO io;
  return io;
}
}  // namespace ImGui
namespace endfield::runtime_status {
inline HMODULE addon_module = nullptr;
}
namespace endfield::camera::detail {
using Il2CppMethod = void*;
using Il2CppImage = void*;
struct MethodInfo {};
struct Values {
  float height = 0, horizontal = 0, distance = 0, pitch = 0, yaw = 0, roll = 0;
  bool enabled = true, gameplay = true, first_person = false;
  float first_person_fov = 65, fov = 60;
  bool fov_override = true, first_person_fov_override = true;
};
inline Values settings;
inline Values ReadValues() { return settings; }
inline int tokens[26];
inline void* level_class = &tokens[0];
inline void* free_class = &tokens[1];
inline void* photo_class = &tokens[25];
inline void* current_class = level_class;
inline void* Context(const Values& v) { return v.enabled ? current_class : nullptr; }
inline void* object_class(void* object) { return object; }
inline void* object_unbox(void* object) { return object; }
inline void static_get(void*, void* out) { *static_cast<void**>(out) = nullptr; }
inline void Log(reshade::log::level, const char*) {}
inline int root_count = 0;
inline uint32_t gc_new(void*, bool) {
  ++root_count;
  return 1;
}
inline void* gc_target(uint32_t root) { return root ? &tokens[2] : nullptr; }
inline void gc_free(uint32_t) { --root_count; }
inline Il2CppMethod FindMethod(Il2CppImage, const char*, const char*, const char* name, int) {
  if (!std::strcmp(name, "get_playerController")) return &tokens[3];
  if (!std::strcmp(name, "AddActionEnableMask")) return &tokens[4];
  if (!std::strcmp(name, "RemoveActionEnableMask")) return &tokens[5];
  if (!std::strcmp(name, "get_playerActionEnableMask")) return &tokens[6];
  if (!std::strcmp(name, "LimitMoveAxis")) return &tokens[20];
  if (!std::strcmp(name, "RemoveLimitMoveAxis")) return &tokens[21];
  if (!std::strcmp(name, "get_limitInputX")) return &tokens[22];
  if (!std::strcmp(name, "get_limitInputY")) return &tokens[23];
  return nullptr;
}
inline Il2CppImage FindImage(const char*) { return &tokens[7]; }
inline void* class_from_name(Il2CppImage, const char*, const char* name) {
  if (!std::strcmp(name, "PlayerController")) return &tokens[2];
  if (!std::strcmp(name, "UInt32")) return &tokens[10];
  if (!std::strcmp(name, "Int32")) return &tokens[11];
  if (!std::strcmp(name, "Vector2")) return &tokens[24];
  if (!std::strcmp(name, "Boolean")) return &tokens[12];
  return nullptr;
}
inline bool unsigned_handle = true;
inline const void* Parameter(Il2CppMethod method, uint32_t index) {
  if (method == &tokens[20]) return index < 2 ? &tokens[12] : &tokens[24];
  if (method == &tokens[21]) return &tokens[10];
  return method == &tokens[4] ? &tokens[13] : &tokens[unsigned_handle ? 10 : 11];
}
inline bool ResolveExport(HMODULE, const char*, const void* (**parameter)(Il2CppMethod, uint32_t)) {
  *parameter = Parameter;
  return true;
}
template <class T>
bool ResolveExport(HMODULE, const char*, T*) { return false; }
inline Il2CppMethod FindUniqueMethod(void*, const char*, int) { return nullptr; }
inline const void* ReturnType(Il2CppMethod method) {
  if (method == &tokens[20]) return &tokens[10];
  if (method == &tokens[21] || method == &tokens[22] || method == &tokens[23]) return &tokens[12];
  if (method == &tokens[3]) return &tokens[2];
  if (method == &tokens[4]) return &tokens[unsigned_handle ? 10 : 11];
  return method == &tokens[5] ? &tokens[12] : &tokens[13];
}
inline void* ClassFromType(const void* type) { return const_cast<void*>(type); }
inline int32_t ValueSize(void* type, uint32_t*) { return type == &tokens[24] ? 8 : type == &tokens[13] ? 4
                                                                                                       : 0; }
inline uint32_t MethodFlags(Il2CppMethod method, uint32_t*) { return method == &tokens[3] ? 0x10 : 0; }
inline void* Invoke(Il2CppMethod, void*) { return nullptr; }
inline void position_injected(void*, Vec3*) {}
template <class T>
T Read(void* state, size_t offset) {
  T result;
  std::memcpy(&result, static_cast<char*>(state) + offset, sizeof(T));
  return result;
}
template <class T>
void Write(void* state, size_t offset, T value) {
  std::memcpy(static_cast<char*>(state) + offset, &value, sizeof(T));
}
inline std::array<uint8_t, state_layout::SIZE> submitted;
inline int submissions = 0;
inline void push_state(void*, void* state, MethodInfo*) {
  std::memcpy(submitted.data(), state, submitted.size());
  ++submissions;
}
inline std::map<int32_t, int32_t> masks{{99, 7}};
inline int32_t next_handle = 100, result = 0;
inline bool fail_remove = false, fail_add = false;
inline int adds = 0, removes = 0;
inline int mouse_frame = 1, axis_reads = 0;
inline float axis_delta = 2.f;
inline uint32_t movement_owner = 0;
inline bool movement_limited = false, fail_limit_remove = false;
inline int limit_adds = 0;
namespace movement {
inline std::atomic<DWORD> game_thread{0};
inline Il2CppMethod component_transform = nullptr, world_rotation = nullptr;
inline double clock = 1;
inline double ClockSeconds() { return clock; }
inline void Release() {}
inline void* Call(Il2CppMethod method, void* = nullptr, void** args = nullptr) {
  if (method == &tokens[20]) {
    assert(*static_cast<bool*>(args[0]) && *static_cast<bool*>(args[1]));
    for (int i : {2, 3}) {
      auto range = static_cast<float*>(args[i]);
      assert(range[0] == 0.f && range[1] == 0.f);
    }
    ++limit_adds;
    movement_owner = next_handle++;
    movement_limited = true;
    return &movement_owner;
  }
  if (method == &tokens[21]) {
    if (fail_limit_remove) throw std::runtime_error("limit removal failed");
    if (movement_owner == *static_cast<uint32_t*>(args[0])) {
      movement_owner = 0;
      movement_limited = false;
    }
    return &movement_limited;
  }
  if (method == &tokens[22] || method == &tokens[23]) return &movement_limited;
  if (method == &tokens[15]) return &mouse_frame;
  if (method == &tokens[16]) return &tokens[18];
  if (method == &tokens[17]) {
    ++axis_reads;
    return &axis_delta;
  }
  if (method == &tokens[3]) return &tokens[2];
  if (method == &tokens[4]) {
    if (fail_add) throw std::runtime_error("add failed");
    ++adds;
    result = next_handle++;
    masks[result] = *static_cast<int32_t*>(args[0]);
    return &result;
  }
  if (method == &tokens[5]) {
    if (fail_remove) throw std::runtime_error("remove failed");
    ++removes;
    masks.erase(*static_cast<int32_t*>(args[0]));
    return nullptr;
  }
  if (method == &tokens[6]) {
    result = -1;
    for (auto [id, mask] : masks) result &= mask;
    return &result;
  }
  return nullptr;
}
template <class T>
T Value(Il2CppMethod method, void* object, void** args = nullptr) { return *static_cast<T*>(Call(method, object, args)); }
}  // namespace movement
namespace motion {
inline Il2CppMethod output_camera = nullptr;
}
namespace mesh_runtime {
inline void UpdateBinding(bool) {}
}  // namespace mesh_runtime
namespace dialogue {
inline void ResetView() {}
}  // namespace dialogue
namespace uncensor {
inline std::atomic_bool force_body_visible{false};
}
inline void ReleaseHead() {}
inline HWND TestForegroundWindow() { return reinterpret_cast<HWND>(1); }
#define GetForegroundWindow TestForegroundWindow
namespace bookmarks {
inline void Cancel() {}
inline void Tick(Vec3*, float*, float*, float*) {}
}  // namespace bookmarks
namespace isometric_input {
inline bool block_action = false;
inline bool BlockAction(void*, bool) { return block_action; }
}  // namespace isometric_input
namespace projection {
inline float FirstPersonVertical(void*, float horizontal, float fallback) {
  assert(fallback == 72.f);
  return horizontal / 2.f;
}
}  // namespace projection
namespace tool_aim {
inline bool DispatchInput(void* b, bool repeat, bool delay, MethodInfo* m, bool (*f)(void*, bool, bool, MethodInfo*)) { return f(b, repeat, delay, m); }
}  // namespace tool_aim
#include "../../camera/camera_free.hpp"
}  // namespace endfield::camera::detail

int main() {
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
  using namespace endfield::camera;
  using namespace endfield::camera::detail;
  assert(freecam::Resolve(FindImage("Gameplay.Beyond.dll"), ValueSize, ClassFromType, ReturnType, MethodFlags));
  unsigned_handle = false;
  assert(!freecam::Resolve(FindImage("Gameplay.Beyond.dll"), ValueSize, ClassFromType, ReturnType, MethodFlags));
  unsigned_handle = true;
  freecam::player_controller = &tokens[3];
  freecam::add_mask = &tokens[4];
  freecam::remove_mask = &tokens[5];
  freecam::get_mask = &tokens[6];
  static int native_callbacks = 0;
  freecam::trigger_callback = [](void*, bool repeat, bool delay, MethodInfo*) { ++native_callbacks; assert(repeat && !delay); return true; };
  assert(freecam::HookedTriggerCallback(nullptr, true, false, nullptr));
  assert(native_callbacks == 1);
  freecam::requested = true;
  assert(!freecam::HookedTriggerCallback(nullptr, true, false, nullptr));
  assert(native_callbacks == 1);
  freecam::active = true;
  freecam::requested = false;
  freecam::HookedTriggerCallback(nullptr, true, false, nullptr);
  assert(native_callbacks == 1);  // Suppression persists through exit cleanup.
  freecam::active = false;
  freecam::HookedTriggerCallback(nullptr, true, false, nullptr);
  assert(native_callbacks == 2);
  isometric_input::block_action = true;
  freecam::HookedTriggerCallback(nullptr, true, false, nullptr);
  assert(native_callbacks == 2);
  isometric_input::block_action = false;
  static int feedback_events = 0;
  freecam::key_feedback[0] = [](void*, bool, MethodInfo*) { ++feedback_events; };
  freecam::key_feedback[1] = freecam::key_feedback[0];
  freecam::requested = true;
  freecam::HookedKeyFeedback<0>(nullptr, true, nullptr);
  freecam::HookedKeyFeedback<1>(nullptr, false, nullptr);
  assert(feedback_events == 0);
  freecam::requested = false;
  freecam::HookedKeyFeedback<0>(nullptr, true, nullptr);
  freecam::HookedKeyFeedback<1>(nullptr, false, nullptr);
  assert(feedback_events == 2);
  freecam::available = true;
  std::array<uint8_t, state_layout::SIZE> state{};
  Write(state.data(), state_layout::POSITION, Vec3{1, 2, 3});
  Write(state.data(), state_layout::POSITION_CORRECTION, Vec3{.5f, 0, 0});
  Write(state.data(), state_layout::ORIENTATION, Quat{0, 0, 0, 1});
  Write(state.data(), state_layout::ORIENTATION_CORRECTION, Quat{0, 0, 0, 1});
  Write(state.data(), state_layout::FOV, 72.f);
  const auto original = state;
  assert(!freecam::Apply(nullptr, state.data(), nullptr));
  assert(adds == 0 && submissions == 0);
  freecam::requested = true;
  assert(freecam::Apply(nullptr, state.data(), nullptr));
  assert(freecam::active && adds == 1 && root_count == 1 && masks.size() == 2);
  assert(movement_limited && freecam::owns_movement_limit && limit_adds == 1);
  assert(state == original);
  assert(Read<Vec3>(submitted.data(), state_layout::POSITION).x == 1.5f);
  assert(Read<Vec3>(submitted.data(), state_layout::POSITION_CORRECTION).x == 0.f);
  assert(freecam::Apply(nullptr, state.data(), nullptr));
  assert(limit_adds == 1);
  assert(adds == 1);  // Repeated pushes never allocate another mask.
  assert(Read<float>(submitted.data(), state_layout::FOV) == 60.f);
  settings.fov = 90.f;
  assert(freecam::Apply(nullptr, state.data(), nullptr));
  assert(Read<float>(submitted.data(), state_layout::FOV) == 90.f);
  settings.fov_override = false;
  assert(freecam::Apply(nullptr, state.data(), nullptr));
  assert(Read<float>(submitted.data(), state_layout::FOV) == 72.f);
  settings.first_person = true;
  settings.first_person_fov = 80.f;
  assert(freecam::Apply(nullptr, state.data(), nullptr));
  assert(Read<float>(submitted.data(), state_layout::FOV) == 40.f);
  settings.first_person_fov = 100.f;
  assert(freecam::Apply(nullptr, state.data(), nullptr));
  assert(Read<float>(submitted.data(), state_layout::FOV) == 50.f);
  settings.first_person_fov_override = false;
  assert(freecam::Apply(nullptr, state.data(), nullptr));
  assert(Read<float>(submitted.data(), state_layout::FOV) == 72.f);
  settings.first_person = false;
  settings.fov_override = true;
  assert(freecam::Apply(nullptr, state.data(), nullptr));
  assert(Read<float>(submitted.data(), state_layout::FOV) == 90.f && adds == 1);
  // Offset settings affect the submitted camera, not navigation coordinates or movement axes.
  const Vec3 navigation_position = freecam::position;
  settings.height = 2;
  settings.horizontal = 3;
  settings.distance = 4;
  settings.yaw = 90;
  settings.pitch = 15;
  settings.roll = 30;
  assert(freecam::Apply(nullptr, state.data(), nullptr));
  const auto expected_view = AdjustFreeCamera(navigation_position, {0, 0, 0, 1}, 2, 3, 4, 15, 90, 30);
  const auto actual_view = Read<Vec3>(submitted.data(), state_layout::POSITION);
  assert(std::abs(actual_view.x - expected_view.position.x) < .0001f && std::abs(actual_view.z - expected_view.position.z) < .0001f);
  assert(freecam::heading == 0 && freecam::elevation == 0 && freecam::position.x == navigation_position.x);
  freecam::input.move = {0, 0, 1};
  freecam::input.speed = 1;
  freecam::input.stamp = GetTickCount64();
  movement::clock += .05;
  assert(freecam::Apply(nullptr, state.data(), nullptr));
  assert(std::abs(freecam::position.z - navigation_position.z - .05f) < .0001f && freecam::position.x == navigation_position.x);
  freecam::position = navigation_position;
  freecam::input = {};
  settings.height = settings.horizontal = settings.distance = settings.pitch = settings.yaw = settings.roll = 0;
  // Native mouse deltas are consumed once per game frame, never once per camera push.
  freecam::mouse_axis = &tokens[17];
  freecam::mouse_frame = &tokens[15];
  freecam::input_manager_instance = &tokens[16];
  freecam::input_manager_class = &tokens[18];
  freecam::read_mouse = true;
  freecam::input.stamp = GetTickCount64();
  assert(freecam::Apply(nullptr, state.data(), nullptr));
  assert(freecam::heading == 0.f);  // Discard entry-frame movement.
  assert(freecam::Apply(nullptr, state.data(), nullptr));
  assert(freecam::heading == 0.f && axis_reads == 2);
  freecam::read_mouse = false;
  ++mouse_frame;
  assert(freecam::Apply(nullptr, state.data(), nullptr));
  assert(axis_reads == 2 && freecam::last_mouse_frame == -1);
  freecam::input.move = {1, 1, 1};
  freecam::input.speed = 5;
  freecam::input.stamp = GetTickCount64();
  movement::clock += .05;
  assert(freecam::Apply(nullptr, state.data(), nullptr));
  const Vec3 moved = Read<Vec3>(submitted.data(), state_layout::POSITION);
  assert(std::abs(std::sqrt((moved.x - 1.5f) * (moved.x - 1.5f) + (moved.y - 2) * (moved.y - 2) + (moved.z - 3) * (moved.z - 3)) - .25f) < .0001f);
  // Camera pitch distinguishes mixed/world/camera-relative travel.
  freecam::heading = 90.f;
  freecam::elevation = 45.f;
  freecam::input.move = {0, 1, 0};
  freecam::input.speed = 1.f;
  for (int mode = 0; mode < 3; ++mode) {
    freecam::input.movement_mode = mode;
    const Vec3 before = freecam::position;
    movement::clock += .05;
    assert(freecam::Apply(nullptr, state.data(), nullptr));
    const Vec3 delta = freecam::position + before * -1.f;
    assert(std::abs(delta.y - (mode == 2 ? .03535534f : .05f)) < .00001f);
    assert(std::abs(delta.x - (mode == 2 ? .03535534f : 0.f)) < .00001f);
  }
  freecam::input.move = {0, 0, 1};
  freecam::input.movement_mode = 1;
  const Vec3 before_world = freecam::position;
  movement::clock += .05;
  assert(freecam::Apply(nullptr, state.data(), nullptr));
  assert(std::abs(freecam::position.x - before_world.x - .05f) < .00001f);
  assert(std::abs(freecam::position.z - before_world.z) < .00001f && freecam::position.y == before_world.y);
  reshade::api::effect_runtime look_runtime;
  look_runtime.window = GetForegroundWindow();
  freecam::Controls look_controls;
  look_controls.forward = true;
  look_controls.slow = true;
  freecam::OnFrame(&look_runtime, look_controls);
  assert(freecam::input.speed == freecam::speed * .25f);
  look_controls.boost = true;
  freecam::OnFrame(&look_runtime, look_controls);
  assert(freecam::input.speed == freecam::speed * .25f);
  look_controls.slow = false;
  freecam::OnFrame(&look_runtime, look_controls);
  assert(freecam::input.speed == freecam::speed * 4.f);
  look_controls.boost = false;
  freecam::OnFrame(&look_runtime, look_controls);
  assert(freecam::input.speed == freecam::speed);
  freecam::hold_right_mouse = 1.f;
  freecam::OnFrame(&look_runtime, look_controls);
  assert(!freecam::read_mouse && freecam::input.move.z == 1.f);
  look_runtime.right_mouse = true;
  freecam::OnFrame(&look_runtime, look_controls);
  assert(freecam::read_mouse);
  look_runtime.right_mouse = false;
  freecam::OnFrame(&look_runtime, look_controls);
  assert(!freecam::read_mouse && freecam::requested);
  freecam::hold_right_mouse = 0.f;
  freecam::OnFrame(&look_runtime, look_controls);
  assert(freecam::read_mouse);
  freecam::requested = false;
  fail_remove = true;
  freecam::Maintain();
  assert(!freecam::active && freecam::owns_mask && root_count == 1);
  assert(!movement_limited && !freecam::owns_movement_limit);
  fail_remove = false;
  freecam::Maintain();
  freecam::Maintain();
  assert(!freecam::owns_mask && root_count == 0 && masks.size() == 1 && masks.at(99) == 7 && removes == 1);
  freecam::requested = true;
  fail_add = true;
  assert(!freecam::Apply(nullptr, state.data(), nullptr));
  assert(!freecam::requested && root_count == 0 && masks.size() == 1);
  fail_add = false;
  freecam::requested = true;
  assert(freecam::Apply(nullptr, state.data(), nullptr));
  current_class = photo_class;
  freecam::Maintain();
  assert(freecam::requested && freecam::active);
  assert(freecam::Apply(nullptr, state.data(), nullptr));
  freecam::requested = false;
  freecam::Maintain();
  assert(!freecam::active && root_count == 0 && !freecam::owns_movement_limit);
  freecam::requested = true;
  freecam::Maintain();
  assert(freecam::requested);
  assert(freecam::Apply(nullptr, state.data(), nullptr));
  current_class = &tokens[9];  // A cutscene or another unsupported camera takes over.
  freecam::Maintain();
  assert(!freecam::requested && !freecam::active && root_count == 0 && masks.size() == 1);
  assert(state == original);
  current_class = level_class;
  freecam::requested = true;
  assert(freecam::Apply(nullptr, state.data(), nullptr));
  reshade::api::effect_runtime runtime;
  freecam::Controls controls;
  controls.forward = true;
  controls.exit = true;
  freecam::OnFrame(&runtime, controls);  // No foreground game window: pause, do not exit.
  assert(freecam::requested && freecam::active && !freecam::read_mouse);
  assert(freecam::input.move.z == 0.f);
  ImGui::GetIO().WantCaptureKeyboard = ImGui::GetIO().WantCaptureMouse = true;
  freecam::OnFrame(&runtime, controls, false);
  assert(freecam::requested && freecam::active && !freecam::read_mouse);
  freecam::requested = false;
  fail_limit_remove = true;
  freecam::Maintain();
  assert(freecam::owns_movement_limit && freecam::owns_mask && root_count == 1);
  fail_limit_remove = false;
  movement_owner = 999;  // Another system replaces our limit during cleanup.
  freecam::Maintain();
  assert(!freecam::owns_movement_limit && root_count == 0 && movement_owner == 999 && movement_limited);
  freecam::requested = true;
  assert(!freecam::Apply(nullptr, state.data(), nullptr));  // Preserve an existing owner's limit.
  assert(movement_owner == 999 && movement_limited && root_count == 0 && masks.size() == 1);
  // Freeze cannot survive freecam exit or a request that has not become active.
  endfield::world_freeze::requested = true;
  endfield::world_freeze::live = true;
  freecam::requested = true;
  freecam::active = true;
  endfield::world_freeze::EnforceFreecam();
  assert(endfield::world_freeze::requested);
  freecam::Release();
  assert(!endfield::world_freeze::requested && endfield::world_freeze::live);
  assert(endfield::world_freeze::status == 4);
  endfield::world_freeze::live = false;
  endfield::world_freeze::requested = true;
  endfield::world_freeze::EnforceFreecam();
  assert(!endfield::world_freeze::requested);
  freecam::active = true;
  freecam::requested = false;
  endfield::world_freeze::requested = true;
  endfield::world_freeze::EnforceFreecam();
  assert(!endfield::world_freeze::requested);
}
