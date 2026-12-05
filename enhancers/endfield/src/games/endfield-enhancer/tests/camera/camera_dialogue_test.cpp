#define NOMINMAX
#include <Windows.h>
#include <cassert>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include "../../camera/camera_math.hpp"
namespace reshade::log { enum class level { info, warning }; }

namespace endfield::camera::detail {
inline void Log(reshade::log::level, const char*) {}
using Il2CppMethod = void*;
using Il2CppImage = void*;
inline int manager, controller, klass, extra;
inline int gameplay_character, dialogue_character, replacement_character;
inline void* selected_character = nullptr;
inline Il2CppMethod character_method = reinterpret_cast<void*>(20);
inline int param, other_param;
inline void* current_param = &param;
inline void* rooted_param = nullptr;
inline float angle_h = 30.f, angle_v = .4f;
inline int writes = 0;
inline bool fail_vertical_once = false;
inline bool blending = false;
inline float blend_elapsed = .1f, blend_length = 1.5f;
inline int blend_writes = 0;
inline int outer_blend;
inline float outer_elapsed = .2f, outer_duration = 2.f;
inline void* outer_target = &extra;
inline int outer_writes = 0;
inline int stack, frame, source_blend, stack_count = 1;
inline float source_elapsed = .2f;
inline std::unordered_map<uint32_t, void*> roots;
inline uint32_t next_root = 0;
inline uint32_t gc_new(void* p, bool) {
  if (p == &param || p == &other_param) rooted_param = p;
  roots[++next_root] = p;
  return next_root;
}
inline void* gc_target(uint32_t root) { return roots.at(root); }
inline void gc_free(uint32_t root) {
  if (roots.at(root) == rooted_param) rooted_param = nullptr;
  roots.erase(root);
}
inline int npc, another_npc, npc_model, new_npc_model, npc_head;
inline void* interacting_npc = &npc;
inline void* current_npc_model = &npc_model;
inline bool head_ready = true;
inline float evaluated_pitch = 0.f, curve_value = .25f;
inline Vec3 npc_position{3, 2, 3};
inline Il2CppMethod model_method = reinterpret_cast<void*>(21), model_go_method = reinterpret_cast<void*>(22);
inline uint32_t FindHead(void*) { return head_ready ? gc_new(&npc_head, false) : 0; }
inline void position_injected(void* head, Vec3* out) { assert(head == &npc_head); *out = npc_position; }
inline int type = 1;
inline bool active = true, pending = false, has_timeline = false, exception = false;
inline std::wstring chat = L"npc_chat", current = L"npc_chat";
inline void* object_class(void*) { return &klass; }
inline void static_get(void*, void* out) { *static_cast<void**>(out) = &manager; }
inline int string_length(void* p) { return static_cast<std::wstring*>(p)->size(); }
inline const wchar_t* string_chars(void* p) { return static_cast<std::wstring*>(p)->data(); }
inline void* object_unbox(void* p) { return p; }
inline void* class_from_name(void*, const char*, const char*) { return nullptr; }
inline size_t field_get_offset(void*) { return 0; }
inline void* class_get_field_from_name(void*, const char*) { return nullptr; }
inline void* FindImage(const char*) { return nullptr; }
inline void* FindMethod(void*, const char*, const char*, const char*, int) { return nullptr; }
template <typename T> bool ResolveExport(HMODULE, const char*, T*) { return false; }
inline void* runtime_invoke(void* method, void* object, void** args, void** error) {
  if (exception) { *error = &extra; return nullptr; }
  switch (reinterpret_cast<uintptr_t>(method)) {
    case 1: return &active;
    case 2: return &pending;
    case 3: return has_timeline ? &extra : nullptr;
    case 4: return &controller;
    case 5: return &current;
    case 6: return current_param;
    case 7: return &angle_h;
    case 8: return &angle_v;
    case 11: return blending ? &extra : nullptr;
    case 14: return blending ? &outer_blend : nullptr;
    case 18: return &stack_count;
    case 19: assert(*static_cast<int*>(args[0]) == 0); return &frame;
    case 20: return &gameplay_character;
    case 21: assert(object == &npc); return current_npc_model;
    case 22: return object;
    case 23: return interacting_npc;
    case 24: return &npc_model;
    case 25: evaluated_pitch = *static_cast<float*>(args[0]); return &curve_value;
    case 9:
    case 10:
      assert(!*static_cast<bool*>(args[1]));
      if (reinterpret_cast<uintptr_t>(method) == 10 && fail_vertical_once) {
        fail_vertical_once = false;
        *error = &extra;
        return nullptr;
      }
      (reinterpret_cast<uintptr_t>(method) == 9 ? angle_h : angle_v) = *static_cast<float*>(args[0]);
      ++writes;
      return nullptr;
  }
  return nullptr;
}
inline void* Invoke(void* method, void* object, void** args = nullptr) {
  void* error = nullptr;
  void* result = runtime_invoke(method, object, args, &error);
  return error ? nullptr : result;
}
#include "../../camera/camera_dialogue.hpp"
}

int main() {
  using namespace endfield::camera::detail;
  dialogue::available = dialogue::have_view = true;
  dialogue::controller_class = &klass;
  dialogue::normal_type = 1;
  dialogue::type_field = reinterpret_cast<void*>(1);
  dialogue::main_entity_field = reinterpret_cast<void*>(2);
  dialogue::playing = reinterpret_cast<void*>(1);
  dialogue::preparing = reinterpret_cast<void*>(2);
  dialogue::timeline = reinterpret_cast<void*>(3);
  dialogue::interact_controller = reinterpret_cast<void*>(4);
  dialogue::field_get = [](void*, void* field, void* out) {
    if (field == dialogue::type_field) *static_cast<int*>(out) = type;
    else if (field == dialogue::main_entity_field) *static_cast<void**>(out) = selected_character;
    else assert(false); // No optional extra chat context is read.
  };
  assert(dialogue::Eligible(&controller));

  assert(dialogue::Character(&controller) == &gameplay_character);
  selected_character = &dialogue_character;
  assert(dialogue::Character(&controller) == &dialogue_character);
  selected_character = &replacement_character;
  assert(dialogue::Character(&controller) == &replacement_character);
  // Leaving the dialogue camera must restore the gameplay character even
  // while the manager still retains its dialogue actor.
  assert(dialogue::Character(&extra) == &gameplay_character);
  dialogue::available = false;
  assert(dialogue::Character(&controller) == &gameplay_character);
  dialogue::available = true;
  selected_character = nullptr;
  assert(dialogue::Character(&controller) == &gameplay_character);

  dialogue::interact_npc = reinterpret_cast<void*>(23);
  dialogue::npc_model = reinterpret_cast<void*>(21);
  dialogue::npc_model_go = reinterpret_cast<void*>(27);
  dialogue::virtual_method = [](void* model, void* method) -> void* {
    assert(model == current_npc_model && method == reinterpret_cast<void*>(27));
    return reinterpret_cast<void*>(22);
  };
  dialogue::saved_view = {0, 0, 0, 1};
  head_ready = false;
  assert(dialogue::Focus(&controller, {0, 1, 0}, 1.).w == 1.f);
  assert(!dialogue::focus_started);
  head_ready = true;
  assert(dialogue::Focus(&controller, {0, 1, 0}, 5.).w == 1.f);
  const auto halfway = Rotate(dialogue::Focus(&controller, {0, 1, 0}, 5.325), {0, 0, 1});
  assert(halfway.x > 0.f && halfway.x < .68f);
  interacting_npc = &another_npc; // Retain the original participant.
  const auto focused = Rotate(dialogue::Focus(&controller, {0, 1, 0}, 5.65), {0, 0, 1});
  assert(std::abs(focused.x - 3.f/std::sqrt(19.f)) < .0001f);
  assert(std::abs(focused.y - 1.f/std::sqrt(19.f)) < .0001f);
  current_npc_model = &new_npc_model;
  npc_position = {-3, 3, 4};
  const auto moved = Rotate(dialogue::Focus(&controller, {0, 2, 0}, 6.), {0, 0, 1});
  assert(moved.x < 0.f && moved.y > 0.f);
  assert(gc_target(dialogue::focus_model_root) == &new_npc_model);
  npc_position = {0, 2, 0}; // Degenerate target preserves a valid view.
  assert(Unit(dialogue::Focus(&controller, {0, 2, 0}, 7.)));
  dialogue::ResetFocus();
  assert(roots.empty() && !dialogue::focus_started);

  type = 2;
  assert(!dialogue::Eligible(&controller));
  type = 1;
  has_timeline = true;
  assert(!dialogue::Eligible(&controller));
  has_timeline = false;
  pending = true;
  active = false;
  assert(dialogue::Eligible(&controller));
  has_timeline = true;
  assert(!dialogue::Eligible(&controller));
  has_timeline = false;
  pending = false;
  active = false;
  assert(!dialogue::Eligible(&controller));
  active = true;
  exception = true;
  assert(!dialogue::Eligible(&controller));
  exception = false;
  chat.clear();
  assert(dialogue::Eligible(&controller));
  dialogue::have_view = false;
  assert(!dialogue::Eligible(&controller));
  dialogue::have_view = true;
  dialogue::controller_class = &extra;
  assert(!dialogue::Eligible(&controller));
  dialogue::camera_param = reinterpret_cast<void*>(6);
  dialogue::horizontal = reinterpret_cast<void*>(7);
  dialogue::vertical = reinterpret_cast<void*>(8);
  dialogue::set_horizontal = reinterpret_cast<void*>(9);
  dialogue::set_vertical = reinterpret_cast<void*>(10);
  dialogue::camera_config = reinterpret_cast<void*>(24);
  dialogue::evaluate_curve = reinterpret_cast<void*>(25);
  dialogue::pitch_to_vertical = reinterpret_cast<void*>(26);
  dialogue::field_get = [](void*, void* field, void* out) {
    assert(field == dialogue::pitch_to_vertical);
    *static_cast<void**>(out) = &npc_model;
  };
  dialogue::CaptureAngles(&controller);
  dialogue::saved_view = {0, 0, 0, 1};
  dialogue::focus_view = endfield::camera::AxisAngle({0, 1, 0}, 60.f) * endfield::camera::AxisAngle({1, 0, 0}, -24.f);
  dialogue::focus_started = dialogue::was_conversation = true;
  assert(dialogue::RestoreAngles(&controller, 2.f, 1.3f, 1.f));
  assert(std::abs(angle_h - 90.f) < .001f && angle_v == curve_value);
  assert(std::abs(evaluated_pitch + 20.f) < .001f);
  assert(!dialogue::focus_started && Unit(dialogue::saved_view));
  assert(Rotate(dialogue::saved_view, {0, 0, 1}).x > .7f);
  assert(!dialogue::RestoreAngles(&controller));
  dialogue::ResetView();
  dialogue::have_view = true;
  angle_h = 30.f; angle_v = .4f; writes = 0;
  dialogue::CaptureAngles(&controller);
  dialogue::was_conversation = true;
  angle_h = -120.f;
  angle_v = .8f;
  assert(dialogue::RestoreAngles(&controller));
  assert(angle_h == 30.f && angle_v == .4f && writes == 2);
  assert(!dialogue::RestoreAngles(&controller));
  assert(writes == 2);
  dialogue::was_conversation = true;
  current_param = &other_param;
  assert(!dialogue::RestoreAngles(&controller));
  assert(!rooted_param && !dialogue::have_view && writes == 2);
  current_param = &param;
  dialogue::have_view = true;
  dialogue::CaptureAngles(&controller);
  dialogue::was_conversation = true;
  angle_h = 100.f;
  angle_v = .9f;
  fail_vertical_once = true;
  assert(!dialogue::RestoreAngles(&controller));
  assert(angle_h == 100.f && angle_v == .9f && !rooted_param);
  dialogue::level_camera = reinterpret_cast<void*>(11);
  dialogue::level_camera_class = &klass;
  dialogue::transition_time = reinterpret_cast<void*>(12);
  dialogue::input_lock_time = reinterpret_cast<void*>(13);
  dialogue::active_blend = reinterpret_cast<void*>(14);
  dialogue::blend_class = &klass;
  dialogue::blend_time = reinterpret_cast<void*>(15);
  dialogue::blend_duration = reinterpret_cast<void*>(16);
  dialogue::blend_target = reinterpret_cast<void*>(17);
  dialogue::frame_count = reinterpret_cast<void*>(18);
  dialogue::frame_item = reinterpret_cast<void*>(19);
  dialogue::frame_class = &klass;
  dialogue::frame_stack = reinterpret_cast<void*>(20);
  dialogue::frame_blend = reinterpret_cast<void*>(21);
  dialogue::field_get = [](void* object, void* field, void* out) {
    if (field == dialogue::transition_time) *static_cast<float*>(out) = blend_elapsed;
    else if (field == dialogue::input_lock_time) *static_cast<float*>(out) = blend_length;
    else if (field == dialogue::blend_time) *static_cast<float*>(out) = object == &source_blend ? source_elapsed : outer_elapsed;
    else if (field == dialogue::blend_duration) *static_cast<float*>(out) = outer_duration;
    else if (field == dialogue::blend_target) *static_cast<void**>(out) = outer_target;
    else if (field == dialogue::frame_stack) *static_cast<void**>(out) = &stack;
    else if (field == dialogue::frame_blend) *static_cast<void**>(out) = &source_blend;
    else assert(false);
  };
  dialogue::field_set = [](void* object, void* field, void* value) {
    if (field == dialogue::blend_time) {
      if (object == &source_blend) { source_elapsed = *static_cast<float*>(value); return; }
      outer_elapsed = *static_cast<float*>(value);
      ++outer_writes;
      return;
    }
    assert(field == dialogue::transition_time || field == dialogue::input_lock_time);
    (field == dialogue::transition_time ? blend_elapsed : blend_length) = *static_cast<float*>(value);
    ++blend_writes;
  };
  dialogue::have_view = true;
  dialogue::CaptureAngles(&controller);
  dialogue::was_conversation = true;
  angle_h = -50.f;
  blending = true;
  const int before_exit = writes;
  assert(dialogue::HoldExitView(&controller, &manager));
  assert(angle_h == 100.f && writes == before_exit + 2);
  assert(blend_elapsed == 0.f && blend_length == 0.f && blend_writes == 2);
  assert(outer_elapsed == outer_duration && outer_writes == 1);
  assert(source_elapsed == outer_duration);
  // Native ComputeCurrentBlend rebuilds the output from the stored source.
  // A correction to only the output would be lost at this point.
  outer_elapsed = source_elapsed;
  assert(outer_elapsed == outer_duration);
  for (int frame = 0; frame < 120; ++frame)
    assert(!dialogue::HoldExitView(&controller, &manager));
  assert(writes == before_exit + 2); // Restore once, not every blended frame.
  angle_h = 110.f; // Mouse input after exit must not be overwritten.
  assert(!dialogue::HoldExitView(&controller, &manager));
  assert(angle_h == 110.f && outer_writes == 1);
  dialogue::was_conversation = true;
  outer_target = &other_param;
  outer_elapsed = .3f;
  assert(dialogue::HoldExitView(&controller, &manager));
  assert(outer_elapsed == .3f && outer_writes == 1); // Never end an unrelated blend.
  blending = false;
  assert(!dialogue::HoldExitView(&controller, &manager));
  dialogue::ResetView();
  assert(!rooted_param && blend_writes == 4);
}
