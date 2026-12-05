#define NOMINMAX
#include <Windows.h>
#include <algorithm>
#include <atomic>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>
#include <array>
#include "../../camera/camera_math.hpp"
namespace reshade::log {
enum class level { info };
}
namespace endfield::camera::detail {
using Il2CppMethod = void*;
using Il2CppImage = void*;
inline void Log(reshade::log::level, const char*) {}
inline void* FindImage(const char*) { return nullptr; }
inline void* FindMethod(void*, const char*, const char*, const char*, int) { return nullptr; }
inline void* class_from_name(void*, const char*, const char*) { return nullptr; }
inline void* class_get_field_from_name(void*, const char*) { return nullptr; }
inline size_t field_get_offset(void*) { return 0; }
template <class T>
bool ResolveExport(HMODULE, const char*, T*) { return false; }
template <class T>
T Read(const void* p, size_t offset) {
  T v;
  std::memcpy(&v, static_cast<const char*>(p) + offset, sizeof(v));
  return v;
}
inline std::unordered_map<uint32_t, void*> roots;
inline uint32_t next_root = 1;
inline uint32_t gc_new(void* p, bool) {
  roots[next_root] = p;
  return next_root++;
}
inline void gc_free(uint32_t id) { roots.erase(id); }
inline void* gc_target(uint32_t id) { return roots.at(id); }
inline void* object_unbox(void* p) { return p; }
inline void* object_class(void*) { return reinterpret_cast<void*>(99); }
inline int string_length(void*) { return 0; }
inline const wchar_t* string_chars(void*) { return L""; }
struct Transform {
  Quat local{0, 0, 0, 1};
  Transform* parent = nullptr;
  bool alive = true;
} model, skeleton;
inline int entity, component, animator, input, rotator;
inline int facing_writes = 0;
inline void* input_pointer = &input;
inline Vec3 move{};
inline Vec3 native_velocity{};
inline bool missing_root = false, throw_set = false;
inline bool scripted = false, animated = false, blocked_move = false;
inline bool skill_active = false, attack_active = false;
inline bool rotating = false, camera_locked = false;
struct State { uint32_t hash; float phase; } anim_state{0xab63503b,1.35f}, next_anim_state{};
inline bool in_transition = false, exists = true;
inline int play_count = 0;
struct TestEffect { void* target; int id; };
inline std::vector<TestEffect*> registry, scratch_list;
struct TestBuckets { char header[32]{}; void* items[1]{&component}; } test_buckets;
inline int refresh_count=0;
enum Method { Character = 1,
              Ability, InSkill, CastingAttack, IsRotating, CameraLocked, Started,
              Released,
              Paused,
              Cinematic,
              Component,
              Animator,
              TransformGet,
              Find,
              Parent,
              AliveMethod,
              Local,
              World,
              SetLocal,
              SetWorld,
              Movement,
              Manual, BaseController, ScriptControlled, AnimatedMove, BlockMovement,
              CurrentState, NextState, Transitioning, StateHash, StateTime, HasState, Play, PlayerController, RawAxes, EffectId,
              Registry, ListCtor, ListCount, ListItem, ListClear, Refresh, EffectName, Rotator, EntityRotation, SetFacing, Velocity };
inline Il2CppMethod Id(Method id) { return reinterpret_cast<void*>(uintptr_t(id)); }
inline Il2CppMethod character_method = Id(Character);
inline Quat WorldOf(Transform* t) { return t->parent ? WorldOf(t->parent) * t->local : t->local; }
inline void* runtime_invoke(Il2CppMethod method, void* object, void** args, void** exception) {
  static bool yes = true, no = false;
  static Quat rotation;
  auto* t = static_cast<Transform*>(object);
  switch (static_cast<Method>(reinterpret_cast<uintptr_t>(method))) {
    case Rotator: assert(object == &entity); return &rotator;
    case EntityRotation: assert(object == &entity); return &model.local;
    case SetFacing:
      assert(object == &rotator);
      model.local = *static_cast<Quat*>(args[0]);
      ++facing_writes;
      return nullptr;
    case Character:    return &entity;
    case Ability:      return &component;
    case InSkill:      return &skill_active;
    case CastingAttack: return &attack_active;
    case IsRotating: return &rotating;
    case CameraLocked: return &camera_locked;
    case Started:      return &yes;
    case Released:
    case Paused:
    case Cinematic:    return &no;
    case Component:    return &component;
    case Animator:     return &animator;
    case TransformGet: return &model;
    case Find:         assert(object == &model); return missing_root ? nullptr : &skeleton;
    case Parent:       return t->parent;
    case AliveMethod:  return &static_cast<Transform*>(args[0])->alive;
    case Local:        return &t->local;
    case World:        rotation = WorldOf(t); return &rotation;
    case SetLocal:
    case SetWorld:
      if (throw_set) {
        *exception = &entity;
        return nullptr;
      }
      // Any attempted write to the Animator/model transform is a test failure.
      assert(t == &skeleton);
      rotation = *static_cast<Quat*>(args[0]);
      if (method == Id(SetWorld)) {
        auto p = WorldOf(t->parent);
        rotation = Quat{-p.x, -p.y, -p.z, p.w} * rotation;
      }
      t->local = rotation;
      return nullptr;
    case Movement: return &input_pointer;
    case Velocity: return &native_velocity;
    case Manual:   return &move;
    case BaseController: return &entity;
    case ScriptControlled: return &scripted;
    case AnimatedMove: return &animated;
    case BlockMovement: return &blocked_move;
    case PlayerController: return &entity;
    case EffectId: return &static_cast<TestEffect*>(object)->id;
    case Registry:
      assert(*static_cast<void**>(args[2])==&scratch_list);
      scratch_list=registry;
      return nullptr;
    case ListCtor: return nullptr;
    case ListCount: { static int count; count=int(registry.size()); return &count; }
    case ListItem: return registry.at(*static_cast<int*>(args[0]));
    case ListClear: scratch_list.clear(); return nullptr;
    case Refresh: ++refresh_count; return nullptr;
    case EffectName: return nullptr;
    case RawAxes: { static float axes[2]; axes[0]=move.x; axes[1]=move.z; return axes; }
    case CurrentState: return &anim_state;
    case NextState: return &next_anim_state;
    case Transitioning: return &in_transition;
    case StateHash: return &static_cast<State*>(object)->hash;
    case StateTime: return &static_cast<State*>(object)->phase;
    case HasState: return &exists;
    case Play:
      assert(*static_cast<int*>(args[2]) == 0);
      assert(*static_cast<float*>(args[1]) == .15f);
      anim_state = {*static_cast<uint32_t*>(args[0]),*static_cast<float*>(args[3])};
      in_transition = false;
      ++play_count;
      return nullptr;
  }
  return nullptr;
}
#include "../../camera/camera_movement.hpp"
}  // namespace endfield::camera::detail
int main() {
  using namespace endfield::camera;
  using namespace endfield::camera::detail;
  movement::base_controller = Id(BaseController);
  movement::locomotion::current_state=Id(CurrentState); movement::locomotion::next_state=Id(NextState);
  movement::locomotion::transitioning=Id(Transitioning); movement::locomotion::state_hash=Id(StateHash);
  movement::ability_component = Id(Ability);
  movement::in_skill = Id(InSkill);
  movement::casting_attack = Id(CastingAttack);
  movement::is_rotating = Id(IsRotating);
  movement::lock_to_camera = Id(CameraLocked);
  movement::player_controller=Id(PlayerController); movement::raw_move_axis=Id(RawAxes);
  movement::script_controlled = Id(ScriptControlled);
  movement::animated_move = Id(AnimatedMove);
  movement::block_movement = Id(BlockMovement);
  movement::character_controller_class = reinterpret_cast<void*>(99);
  movement::assignable = [](void* a,void* b) { return a==b; };
  for (float yaw : {-180.f,-90.f,0.f,45.f,179.f})
    for (float pitch : {-85.f,0.f,85.f})
      for (float roll : {-120.f,0.f,90.f}) {
        const Quat expected = AxisAngle({0,1,0},yaw)*AxisAngle({1,0,0},pitch)*AxisAngle({0,0,1},roll);
        Quat actual{};
        assert(FacingRotation(Rotate(expected,{0,0,3}),Rotate(expected,{0,2,0}),&actual));
        assert(movement::SameRotation(actual,expected));
        // A differently oriented bone's bind axes must cancel its rest pose.
        const Quat rest = AxisAngle({0,0,1},90)*AxisAngle({1,0,0},-45);
        const Quat inverse{-rest.x,-rest.y,-rest.z,rest.w};
        assert(FacingRotation(Rotate(expected*rest,Rotate(inverse,{0,0,1})),
                              Rotate(expected*rest,Rotate(inverse,{0,1,0})),&actual));
        assert(movement::SameRotation(actual,expected));
      }
  Quat invalid{};
  assert(!FacingRotation({0,0,0},{0,1,0},&invalid));
  assert(!FacingRotation({0,0,1},{0,0,1},&invalid));
  // Animation must remain relative to body heading, independent of the idle
  // look limit or sidestep heading. Input yaw and pitch remain fully present.
  const Quat local_animation = AxisAngle({0,1,0},8)*AxisAngle({1,0,0},-5)*AxisAngle({0,0,1},3);
  for (float body_yaw : {-179.f,-60.f,0.f,45.f,179.f}) {
    const Quat animated_bone = AxisAngle({0,1,0},body_yaw)*local_animation;
    const Quat offset = AxisAngle({0,1,0},-body_yaw)*animated_bone;
    assert(movement::SameRotation(offset,local_animation));
    for (float mouse_yaw : {-90.f,0.f,90.f}) {
      const Quat input_view = AxisAngle({0,1,0},mouse_yaw)*AxisAngle({1,0,0},25);
      assert(movement::SameRotation(input_view*BlendRotation({0,0,0,1},offset,0),input_view));
      assert(movement::SameRotation(input_view*BlendRotation({0,0,0,1},offset,1),input_view*local_animation));
    }
  }
  const Quat opposite{-local_animation.x,-local_animation.y,-local_animation.z,-local_animation.w};
  assert(movement::SameRotation(BlendRotation(local_animation,opposite,.5f),local_animation));
  assert(std::abs(LateralFacingYaw({1, 0, 0}, {0, 0, 1}) - 45) < .001f);
  assert(std::abs(LateralFacingYaw({-1, 0, 0}, {0, 0, 1}) + 45) < .001f);
  for (float drift : {-.05f,-.00001f,.00001f,.05f}) {
    assert(LateralFacingYaw({1,0,drift},{0,0,1})>44.f);
    assert(LateralFacingYaw({-1,0,drift},{0,0,1})<-44.f);
  }
  assert(LateralFacingYaw({0, 0, -1}, {0, 0, 1}) == 0);
  assert(LateralFacingYaw({.00001f, 0, -1}, {0, 0, 1}) == 0);
  for (float camera_yaw : {0.f, 70.f, 179.f, -179.f}) {
    for (float drift : {-20.f, -5.f, -.1f, .1f, 5.f, 20.f}) {
      const Vec3 view = Rotate(AxisAngle({0, 1, 0}, camera_yaw), {0, 0, 1});
      const Vec3 backward = Rotate(AxisAngle({0, 1, 0}, camera_yaw + drift), {0, 0, -1});
      assert(LateralFacingYaw(backward, view) == 0);
      assert(LateralFacingYaw(backward * .15f, view) == 0);
    }
  }
  assert(LateralFacingYaw({-1, 0, -1}, {0, 0, 1}) == 45);
  assert(LateralFacingYaw({1, 0, -1}, {0, 0, 1}) == -45);
  // The same opposite facing must hold with a rotated camera.
  assert(LateralFacingYaw({-1, 0, -1}, {1, 0, 0}) == -45);
  assert(LateralFacingYaw({-1, 0, 1}, {1, 0, 0}) == 45);
  assert(LateralFacingYaw({-1, 0, 0}, {1, 0, 0}) == 0);
  assert(std::abs(LateralFacingYaw({1, 0, 1}, {0, 0, 1}) - 31.819805f) < .001f);
  assert(std::abs(LateralFacingYaw({0, 0, -1}, {1, 0, 0}) - 45) < .001f);
  assert(LateralFacingYaw({}, {0, 0, 1}) == 0);
  using namespace movement;
  get_rotator = Id(Rotator); entity_rotation = Id(EntityRotation); set_facing = Id(SetFacing);
  started = Id(Started);
  released = Id(Released);
  paused = Id(Paused);
  cinematic = Id(Cinematic);
  get_component = Id(Component);
  get_animator = Id(Animator);
  component_transform = Id(TransformGet);
  find_transform = Id(Find);
  parent_transform = Id(Parent);
  object_alive = Id(AliveMethod);
  local_rotation = Id(Local);
  world_rotation = Id(World);
  set_local_rotation = Id(SetLocal);
  set_world_rotation = Id(SetWorld);
  get_movement = Id(Movement);
  velocity_method = Id(Velocity);
  input_offset = 0;
  new_string = [](const char*) -> void* { return &input; };
  skeleton.parent = &model;
  // Stationary combat must not be turned toward the view, including repeated
  // skill frames and movement keys held during a cast. Normal controls resume afterward.
  for (bool attack : {false, true}) {
    model.local = AxisAngle({0, 1, 0}, 90);
    skill_active = !attack;
    attack_active = attack;
    const int writes_before = facing_writes;
    for (Vec3 axes : {Vec3{}, Vec3{1, 0, 0}, Vec3{0, 0, 1}}) {
      move = axes;
      Update(true, {0, 0, 1});
      assert(attached == (std::hypot(axes.x, axes.z) > .01f) && facing_writes == writes_before);
      assert(SameRotation(model.local, AxisAngle({0, 1, 0}, 90)));
      Release();
      assert(SameRotation(skeleton.local, {0, 0, 0, 1}));
    }
    skill_active = attack_active = false;
  }
  // Native rotation ownership remains authoritative even with skill flags false.
  // Montage states must not blanket-disable battle movement or its transitions.
  for (uint32_t montage : {0xF6710A99u, 0x81763A0Fu, 0xEBF7A80Fu, 0x9CF09899u,
                           0x1F16FD35u, 0x6811CDA3u, 0xE91F8737u, 0xDEADBEEFu}) {
    for (int phase = 0; phase < 3; ++phase) {
      rotating = camera_locked = false;
      anim_state.hash = 0xAB63503B;
      in_transition = false;
      move = {1, 0, 0};
      Update(true, {0, 0, 1});
      assert(attached);
      const int writes_before = facing_writes;
      anim_state.hash = phase == 0 ? 0x8B6E090F : montage;
      next_anim_state.hash = phase == 0 ? montage : 0x8B6E090F;
      in_transition = phase != 1;
      rotating = phase != 2;
      camera_locked = phase == 2;
      const Quat native_facing = model.local;
      for (Vec3 axes : {Vec3{}, Vec3{1, 0, 0}}) {
        move = axes;
        Update(true, {0, 0, -1}, 0);
        assert(attached == (rotating || std::hypot(axes.x, axes.z) > .01f) && facing_writes == writes_before);
        assert(SameRotation(model.local, native_facing));
        Release();
        assert(SameRotation(skeleton.local, {0, 0, 0, 1}));
      }
    }
  }
  anim_state.hash = 0xAB63503B;
  rotating = camera_locked = false;
  // A native turn after the camera tick must not leak into the rendered pose.
  // Refresh is idempotent and leaves animation timing and simulation facing alone.
  for (float native_yaw : {-179.f, -90.f, 0.f, 90.f, 179.f, 180.f}) {
    Release();
    skeleton.local = {0, 0, 0, 1};
    move = {0, 0, -1};
    Update(true, {0, 0, 1});
    const float smoothed_yaw = held_yaw, smoothing_time = turn_time;
    const int writes_before = facing_writes, plays_before = play_count;
    const State state_before = anim_state;
    model.local = AxisAngle({0, 1, 0}, native_yaw);
    skeleton.local = AxisAngle({1, 0, 0}, 12);
    for (int refresh = 0; refresh < 3; ++refresh) {
      RefreshVisualFacing();
      const Vec3 forward = Rotate(WorldOf(&skeleton), {0, 0, 1});
      assert(std::abs(std::remainder(std::atan2(forward.x, forward.z) * 57.295779513f - smoothed_yaw, 360.f)) < .001f);
      assert(SameRotation(model.local, AxisAngle({0, 1, 0}, native_yaw)));
      assert(held_yaw == smoothed_yaw && turn_time == smoothing_time);
      assert(anim_state.hash == state_before.hash && anim_state.phase == state_before.phase);
      assert(facing_writes == writes_before && play_count == plays_before);
    }
    Release();
    assert(SameRotation(skeleton.local, AxisAngle({1, 0, 0}, 12)));
  }
  skeleton.local = {0, 0, 0, 1};
  in_transition = false;
  move = {};
  model.local = AxisAngle({0, 1, 0}, 90);
  Update(true, {0, 0, 1});
  assert(attached);
  assert(SameRotation(WorldOf(&skeleton), {0, 0, 0, 1}));
  assert(SameRotation(model.local, {0, 0, 0, 1}));
  assert(facing_writes == 1);
  // Standing facing uses the native setter to align the model and skeleton.
  model.local = AxisAngle({0, 1, 0}, -60);
  Update(true, {0, 0, 1});
  assert(SameRotation(WorldOf(&skeleton), {0, 0, 0, 1}));
  assert(SameRotation(model.local, {0, 0, 0, 1}));
  // Idle free look holds world heading even if native model rotation changes.
  move = {};
  Update(true, Rotate(AxisAngle({0, 1, 0}, 40), {0, 0, 1}));
  assert(SameRotation(WorldOf(&skeleton), {0, 0, 0, 1}));
  Update(true, Rotate(AxisAngle({0, 1, 0}, 80), {0, 0, 1}));
  assert(SameRotation(WorldOf(&skeleton), AxisAngle({0, 1, 0}, 20)));
  Update(true, Rotate(AxisAngle({0, 1, 0}, -50), {0, 0, 1}));
  assert(SameRotation(WorldOf(&skeleton), AxisAngle({0, 1, 0}, 10)));
  Update(true, Rotate(AxisAngle({0, 1, 0}, 40), {0, 0, 1}), 15);
  assert(SameRotation(WorldOf(&skeleton), AxisAngle({0, 1, 0}, 25)));
  Update(true, Rotate(AxisAngle({0, 1, 0}, 170), {0, 0, 1}), 0);
  Update(true, Rotate(AxisAngle({0, 1, 0}, -170), {0, 0, 1}));
  assert(SameRotation(WorldOf(&skeleton), AxisAngle({0, 1, 0}, 170)));
  // Standing turns survive disable. Authored animation and model-bound props
  // inherit the same native heading, including yaw across the +/-180 seam.
  assert(SameRotation(model.local, AxisAngle({0, 1, 0}, 170)));
  const int standing_writes = facing_writes;
  skeleton.local = AxisAngle({0, 1, 0}, 12);
  Update(true, Rotate(AxisAngle({0, 1, 0}, -170), {0, 0, 1}));
  assert(facing_writes == standing_writes); // Free look doesn't restart native turning.
  assert(SameRotation(skeleton.local, AxisAngle({0, 1, 0}, 12)));
  assert(SameRotation(WorldOf(&skeleton), AxisAngle({0, 1, 0}, 182)));
  Update(false, {});
  assert(!attached);
  assert(SameRotation(model.local, AxisAngle({0, 1, 0}, 170)));
  assert(SameRotation(skeleton.local, AxisAngle({0, 1, 0}, 12)));
  skeleton.local = {0, 0, 0, 1};
  Update(true, {0, 0, 1});
  // Preserve a sidestep heading on key release, then smoothly resume movement.
  held_yaw = 45;
  rotating = true;
  const int before_stop = facing_writes;
  for (int frame = 0; frame < 12; ++frame) {
    Update(true, {0, 0, 1});
    assert(attached && held_yaw == 45 && facing_writes == before_stop);
    assert(SameRotation(WorldOf(&skeleton), AxisAngle({0, 1, 0}, 45)));
  }
  rotating = false;
  Update(true, {0, 0, 1});
  assert(SameRotation(WorldOf(&skeleton), AxisAngle({0, 1, 0}, 45)));
  const int before_moving_writes = facing_writes;
  move = {0, 0, 1};
  facing_time = ClockSeconds() - .1;
  Update(true, {0, 0, 1});
  assert(held_yaw > 0 && held_yaw < 45);
  // Straight backward must settle centered after either idle look edge,
  // regardless of the configured standing limit or previous turn side.
  for (float limit : {15.f, 60.f, 90.f}) {
    for (float side : {-1.f, 1.f}) {
      held_yaw = lateral_yaw = side * limit;
      move = {.08f * side, 0, -1};
      for (int frame = 0; frame < 12; ++frame) {
        facing_time = ClockSeconds() - .1;
        Update(true, {0, 0, 1}, limit);
      }
      assert(std::abs(held_yaw) < .001f);
      assert(SameRotation(WorldOf(&skeleton), {0, 0, 0, 1}));
    }
  }
  // Reversals follow new input immediately at both walking/running magnitudes.
  for (float speed : {.5f, 1.f}) {
    move = {-speed,0,0};
    lateral_yaw = lateral_target = -45.f;
    turn_velocity = turn_start_velocity = 0.f;
    move = {speed,0,0};
    facing_time = ClockSeconds()-.03;
    Update(true,{0,0,1});
    assert(lateral_yaw > -45.f && lateral_yaw < -40.f && locomotion::reversed);
    turn_time=.145f;
    facing_time=ClockSeconds()-.03;
    Update(true,{0,0,1});
    assert(std::abs(lateral_yaw)<1.f);
    // A rapid reversal preserves both angle and speed at the retarget instant.
    const float midpoint_yaw=lateral_yaw, midpoint_velocity=turn_velocity;
    move={-speed,0,0};
    facing_time=ClockSeconds()+1.;
    Update(true,{0,0,1});
    assert(std::abs(lateral_yaw-midpoint_yaw)<.001f);
    assert(std::abs(turn_velocity-midpoint_velocity)<.001f);
    move={speed,0,0};
    facing_time=ClockSeconds()+1.;
    Update(true,{0,0,1});
    for (int frame=0;frame<18;++frame) { facing_time=ClockSeconds()-.03; Update(true,{0,0,1}); }
    assert(lateral_yaw>44.9f);
    move = {-speed,0,0};
    facing_time = ClockSeconds()-.03;
    Update(true,{0,0,1});
    assert(lateral_yaw > -45.f && lateral_yaw < 44.9f);
  }
  assert(facing_writes == before_moving_writes); // Moving/dodge reference is not committed.
  // Moving visual offsets must not be applied a second time on key release.
  const float stopped_yaw = held_yaw;
  move = {};
  const int braking_writes = facing_writes;
  const Quat braking_heading = model.local;
  for (Vec3 direction : {Vec3{1, 0, 0}, Vec3{-1, 0, 0}, Vec3{0, 0, -1}}) {
    native_velocity = direction;
    Update(true, {0, 0, 1});
    assert(attached && moving_visual && facing_writes == braking_writes);
    assert(SameRotation(model.local, braking_heading));
    assert(std::abs(held_yaw - stopped_yaw) < .001f);
  }
  native_velocity = {};
  Update(true, {0, 0, 1});
  assert(facing_writes == braking_writes); // One quiet frame is not idle yet.
  settling_until = 0;
  facing_time = ClockSeconds() - .016;
  Update(true, {0, 0, 1});
  assert(moving_visual && !SameRotation(model.local, AxisAngle({0, 1, 0}, stopped_yaw)));
  assert(SameRotation(WorldOf(&skeleton), AxisAngle({0, 1, 0}, stopped_yaw)));
  for (int frame = 0; frame < 100 && moving_visual; ++frame) {
    facing_time = ClockSeconds() - .016;
    Update(true, {0, 0, 1});
    assert(SameRotation(WorldOf(&skeleton), AxisAngle({0, 1, 0}, stopped_yaw)));
  }
  assert(!moving_visual);
  assert(SameRotation(model.local, AxisAngle({0, 1, 0}, stopped_yaw)));
  assert(SameRotation(skeleton.local, {0, 0, 0, 1}));
  Update(false, {});
  assert(SameRotation(WorldOf(&skeleton), AxisAngle({0, 1, 0}, stopped_yaw)));
  move = {1, 0, 0};
  Update(true, {0, 0, 1});
  locomotion::current_state=Id(CurrentState); locomotion::next_state=Id(NextState);
  locomotion::transitioning=Id(Transitioning); locomotion::state_hash=Id(StateHash);
  locomotion::state_time=Id(StateTime); locomotion::has_state=Id(HasState); locomotion::play=Id(Play);
  locomotion::reversed = true;
  // Interrupt an active pivot once, keeping phase. No replay of an ongoing loop.
  // Known starts map to their locomotion loops. Stops, dodges and unknown
  // interactions have no loop replacement; querying the mapping never plays.
  for (uint32_t hash : {0x3f8c1615u, 0x20aa1594u, 0xf1f9ddafu, 0x3c78ae5du,
                        0xf819e853u, 0xab07520au, 0xe99ba972u, 0x6cfe7533u}) {
    assert(locomotion::LoopForState(hash) != 0);
  }
  for (uint32_t hash : {0x20899d2eu,
                        0x678210bdu, 0x8b6e090fu, 0x12345678u}) {
    anim_state={hash, .1f}; in_transition=false;
    assert(locomotion::LoopForState(hash) == 0);
  }
  assert(play_count == 0);
  anim_state={0xb40c082a,1.35f};
  locomotion::InterruptTurn(&animator);
  assert(play_count==1 && anim_state.hash==0xab63503b && std::abs(anim_state.phase-.35f)<.001f);
  locomotion::InterruptTurn(&animator);
  assert(play_count==1);
  // Cancel a pending turn before it takes over the running loop.
  anim_state={0x7b6c66f0,.6f}; next_anim_state={0xf1f9ddaf,0}; in_transition=true;
  locomotion::InterruptTurn(&animator);
  assert(play_count==2 && anim_state.hash==0x7b6c66f0 && !in_transition);
  // Our short blend is not restarted; an older native blend to the same loop
  // is replaced rather than retaining its original long duration.
  anim_state={0xf1f9ddaf,.6f}; next_anim_state={0x7b6c66f0,.6f}; in_transition=true;
  locomotion::InterruptTurn(&animator);
  assert(play_count==2);
  locomotion::blend_target=0;
  locomotion::InterruptTurn(&animator);
  assert(play_count==3);
  // A pending dodge or an unknown/current interaction must never be replaced.
  next_anim_state={0x678210bd,0}; in_transition=true;
  locomotion::InterruptTurn(&animator);
  anim_state={0x678210bd,.4f}; in_transition=false;
  locomotion::InterruptTurn(&animator);
  anim_state={0xb40c082a,.4f}; exists=false;
  locomotion::InterruptTurn(&animator);
  exists=true; locomotion::reversed=false;
  locomotion::InterruptTurn(&animator);
  assert(play_count==3);
  locomotion::play=nullptr;
  locomotion::play=nullptr;
  Release();
  assert(!attached);
  assert(held_yaw == 0);
  assert(SameRotation(skeleton.local, {0, 0, 0, 1}));
  Update(true, {0, 0, 1});
  skeleton.local = AxisAngle({0, 1, 0}, 15);
  Release();
  assert(SameRotation(skeleton.local, AxisAngle({0, 1, 0}, 15)));
  skeleton.local = {0, 0, 0, 1};
  Update(true, {0, 0, 1});
  throw_set = true;
  assert(!RestoreVisual());
  assert(attached);
  throw_set = false;
  assert(RestoreVisual());
  missing_root = true;
  Update(true, {0, 0, 1});
  assert(!attached);
  missing_root = false;
  Update(true, {0, 0, 1});
  Update(false, {});
  assert(!attached);
  assert(roots.empty());
  move = {};
  for (bool* lock : {&scripted,&animated,&blocked_move}) {
    // Reproduce the captured skill: input is zero, movement is blocked, and
    // native character rotation follows the camera. Never feed the body back
    // into AlignInteraction, including when only the camera-lock flag remains.
    for (bool* combat : {&skill_active, &attack_active, &camera_locked}) {
      *lock = true;
      *combat = true;
      const int writes_before = facing_writes;
      for (int frame = 0; frame < 24; ++frame) {
        Update(true, Rotate(AxisAngle({0, 1, 0}, float(frame * 10)), {0, 0, 1}));
        assert(!attached && !interaction_alignment);
        assert(facing_writes == writes_before);
      }
      *combat = false;
      *lock = false;
    }
    Update(true,{0,0,1});
    assert(attached);
    const float saved_yaw = held_yaw;
    assert(RestoreSimulationPose());
    assert(attached && held_yaw == saved_yaw);
    assert(SameRotation(skeleton.local,original_visual));
    Update(true,{0,0,1});
    assert(attached);
    const int before_lock_writes = facing_writes;
    *lock = true;
    Update(true,{0,0,1});
    assert(!attached && roots.empty());
    assert(facing_writes == before_lock_writes);
    assert(interaction_alignment == (lock != &animated));
    // The interaction's own pose must survive while control is locked.
    skeleton.local = AxisAngle({0,1,0},80);
    Update(true,{0,0,1});
    assert(SameRotation(skeleton.local,AxisAngle({0,1,0},80)));
    *lock = false;
    Update(true,{0,0,1});
    assert(attached);
    Release();
    assert(roots.empty());
    skeleton.local = {0,0,0,1};
  }
  // Mouse look must respect the limit as soon as movement keys are released,
  // without redirecting the native braking displacement.
  for (Vec3 input_direction : {Vec3{0,0,1}, Vec3{0,0,-1}, Vec3{1,0,0}, Vec3{-1,0,0}}) {
    for (float limit : {15.f, 60.f, 90.f}) {
      Release();
      model.local = skeleton.local = {0,0,0,1};
      move = input_direction;
      for (int frame=0; frame<15; ++frame) {
        facing_time=ClockSeconds()-.03;
        Update(true,{0,0,1},limit);
      }
      move = {};
      native_velocity = {0,0,1};
      const Quat native_heading = model.local;
      const int before_braking = facing_writes;
      for (float yaw : {0.f, 30.f, 70.f, 110.f, 160.f, -170.f}) {
        facing_time=ClockSeconds()-.016;
        Update(true,Rotate(AxisAngle({0,1,0},yaw),{0,0,1}),limit);
        assert(std::abs(std::remainder(yaw-held_yaw,360.f)) <= limit+.001f);
        assert(facing_writes==before_braking && SameRotation(model.local,native_heading));
        assert(SameRotation(WorldOf(&skeleton),AxisAngle({0,1,0},held_yaw)));
      }
      const float final_heading = held_yaw;
      native_velocity = {};
      settling_until=0;
      for (int frame=0; frame<120; ++frame) {
        facing_time=ClockSeconds()-.016;
        Update(true,Rotate(AxisAngle({0,1,0},-170.f),{0,0,1}),limit);
        assert(SameRotation(WorldOf(&skeleton),AxisAngle({0,1,0},final_heading)));
      }
      assert(!moving_visual);
      Release();
    }
  }
  // Effects following the main transform redirect to the visual skeleton.
  // Existing bone and world-space attachments are not changed.
  effects::get_field=[](void* owner,void*,void* output) { *static_cast<void**>(output)=static_cast<TestEffect*>(owner)->target; };
  effects::set_object_field=[](void* owner,void*,void* input) { static_cast<TestEffect*>(owner)->target=input; };
  effects::instance_id=Id(EffectId);
  visual_transform=Root(&skeleton);
  Transform bone; bone.parent=&skeleton;
  Transform prop; prop.parent=&bone;
  Transform unrelated;
  assert(effects::FollowsSkeleton(&skeleton));
  assert(effects::FollowsSkeleton(&bone));
  assert(effects::FollowsSkeleton(&prop));
  assert(!effects::FollowsSkeleton(&model));
  assert(!effects::FollowsSkeleton(&unrelated));
  assert(!effects::FollowsSkeleton(nullptr));
  TestEffect effect{&model,1}, on_bone{&bone,2}, world{nullptr,3};
  void* field=reinterpret_cast<void*>(1);
  effects::Redirect(&effect,field,&model,1);
  effects::Redirect(&on_bone,field,&model,2);
  effects::Redirect(&world,field,&model,3);
  assert(effect.target==&skeleton && on_bone.target==&bone && !world.target);
  assert(effects::bindings.size()==1);
  effects::Restore();
  assert(effect.target==&model);
  effects::Redirect(&effect,field,&model,1);
  effect.target=&bone;
  effects::Restore();
  assert(effect.target==&bone);
  effect.target=&model;
  effects::Redirect(&effect,field,&model,1);
  effect.id=2;
  effects::Restore();
  assert(effect.target==&skeleton); // Pool reuse invalidated our ownership.
  visual_transform=Root();
  assert(roots.empty());
  // Discover followers from the native registry even with no Animator
  // behaviours. Refresh hand/prop attachments, leave world effects alone,
  // and pick up an effect spawned after the previous frame.
  visual_transform=Root(&skeleton);
  effect={&model,4};
  registry={&effect,&on_bone,&world};
  effects::get_field=[](void* owner,void*,void* output) {
    if (owner==&entity) { *static_cast<void**>(output)=&test_buckets; return; }
    if (owner==&component) { *static_cast<void**>(output)=&registry; return; }
    *static_cast<void**>(output)=static_cast<TestEffect*>(owner)->target;
  };
  effects::get_static=[](void*,void* output) { *static_cast<void**>(output)=&entity; };
  effects::manager_class=reinterpret_cast<void*>(99);
  effects::buckets_field=effects::list_field=field;
  effects::buckets_class=effects::bucket_class=effects::list_class=reinterpret_cast<void*>(99);
  effects::array_length=[](void*) -> uintptr_t { return 1; };
  effects::list_count=Id(ListCount);
  effects::list_item=Id(ListItem);
  effects::refresh_method=Id(Refresh);
  effects::instance_class=reinterpret_cast<void*>(99);
  effects::target_field=effects::target_rotation_field=field;
  effects::Update(&animator,&model);
  assert(refresh_count==2 && effect.target==&skeleton && on_bone.target==&bone && !world.target);
  assert(scratch_list.empty());
  TestEffect new_prop{&prop,5};
  registry.push_back(&new_prop);
  effects::Update(&animator,&model);
  assert(refresh_count==5 && new_prop.target==&prop);
  effects::manager_class=reinterpret_cast<void*>(100);
  effects::Update(&animator,&model);
  assert(refresh_count==5 && scratch_list.empty()); // Wrong manager type fails closed.
  effects::get_static=[](void*,void* output) { *static_cast<void**>(output)=nullptr; };
  effects::Update(&animator,&model);
  assert(refresh_count==5 && scratch_list.empty()); // Not initialized during loading.
  effects::Restore();
  assert(effect.target==&model);
  visual_transform=Root();
  assert(roots.empty());
}
