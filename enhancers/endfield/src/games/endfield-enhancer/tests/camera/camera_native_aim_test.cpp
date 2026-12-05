#include <array>
#include <cassert>
#include <cstring>
#include <type_traits>
#include "../../camera/camera_math.hpp"
using namespace endfield::camera;
struct MethodInfo {};
struct Values { bool first_person = true, first_person_movement = true; } values;
int character, board, component, ability, player, rotator;
int character_method = 1, head_root = 1;
bool context = true, combat = false;
Values ReadValues() { return values; }
void* Context(const Values&) { return context ? &character : nullptr; }
namespace movement {
struct Root { void* p; explicit Root(void* v = nullptr) : p(v) {} void* Get() const { return p; } };
inline Root visual_entity(&character);
inline bool attached = true, moving_visual = true;
inline int get_component = 2, ability_component = 4, player_controller = 5, get_rotator = 6;
inline int in_skill = 7, casting_attack = 8, lock_to_camera = 9;
inline int raw_move_axis = 10;
struct MoveAxes { float x, y; } axes{};
inline double now = 10;
double ClockSeconds() { return now; }
template<class T> T Value(int, void*) {
  if constexpr (std::is_same_v<T, bool>) return combat;
  else return axes;
}
}
namespace motion { inline int get_blackboard = 3; inline Quat input_view{0, 0, 0, 1}; }
void* Invoke(int method, void*) {
  switch (method) {
    case 1: return &character;
    case 2: return &component;
    case 3: return &board;
    case 4: return &ability;
    case 5: return &player;
    case 6: return &rotator;
  }
  return nullptr;
}
template<class T> T Read(const void* p, size_t offset) { T v; std::memcpy(&v, static_cast<const char*>(p) + offset, sizeof(v)); return v; }
template<class T> void Write(void* p, size_t offset, T v) { std::memcpy(static_cast<char*>(p) + offset, &v, sizeof(v)); }
#include "../../camera/camera_native_aim.hpp"
std::array<unsigned char, 0x5c> input, observed;
int calls = 0;
void* seen = nullptr;
int main() {
  for (size_t i = 0; i < input.size(); ++i) input[i] = static_cast<unsigned char>(i);
  Write(input.data(), 0x38, Vec3{1, 0, 0});
  Write(input.data(), 0x44, Vec3{0, 0, -1});
  Write(input.data(), 0x50, Vec3{0, 0, 1});
  const auto original = input;
  native_aim::update = [](void*, float, void* data, MethodInfo*) {
    ++calls; seen = data;
    if (data) std::memcpy(observed.data(), data, observed.size());
  };
  for (int i = 0; i < 60; ++i) {
    movement::now += 1. / 60;
    native_aim::HookedUpdate(&board, 1.f / 60, input.data(), nullptr);
    assert(input == original);
    assert(std::memcmp(input.data(), observed.data(), 0x38) == 0);
  }
  assert(calls == 60 && native_aim::weight > .99f);
  movement::moving_visual = false;
  const float previous = native_aim::weight;
  movement::now += 1. / 60;
  native_aim::HookedUpdate(&board, 1.f / 60, input.data(), nullptr);
  assert(native_aim::weight < previous && native_aim::weight > .8f);
  for (int i = 0; i < 90; ++i) {
    movement::now += 1. / 60;
    native_aim::HookedUpdate(&board, 1.f / 60, input.data(), nullptr);
  }
  assert(native_aim::weight < .001f && seen == input.data());
  native_aim::weight = 1.f; combat = true;
  native_aim::HookedUpdate(&board, .016f, input.data(), nullptr);
  assert(native_aim::weight == 0 && seen == input.data());
  combat = false; values.first_person = false; native_aim::weight = 1.f;
  native_aim::HookedUpdate(&board, .016f, input.data(), nullptr);
  assert(native_aim::weight == 0 && seen == input.data());
  values.first_person = true;
  native_aim::HookedUpdate(&player, .016f, input.data(), nullptr);
  assert(seen == input.data() && input == original);
  // Input must reach the correction before the later camera tick sets moving_visual.
  for (auto axes : {movement::MoveAxes{-1, 0}, movement::MoveAxes{1, 0}, movement::MoveAxes{0, -1}}) {
    movement::axes = axes;
    movement::moving_visual = false;
    native_aim::weight = 0.f;
    native_aim::HookedUpdate(&board, 0.f, input.data(), nullptr);
    assert(native_aim::weight == 1.f && seen != input.data());
    const Vec3 camera = Read<Vec3>(observed.data(), 0x50);
    assert(std::abs(camera.x - axes.x) < .00001f && std::abs(camera.z - axes.y) < .00001f);
    const Vec3 facing = Read<Vec3>(observed.data(), 0x38);
    const Vec3 right = Read<Vec3>(observed.data(), 0x44);
    assert(std::abs(facing.x - axes.x) < .00001f && std::abs(facing.z - axes.y) < .00001f);
    assert(std::abs(right.x - axes.y) < .00001f && std::abs(right.z + axes.x) < .00001f);
    assert(input == original && std::memcmp(input.data(), observed.data(), 0x38) == 0);
  }
}
