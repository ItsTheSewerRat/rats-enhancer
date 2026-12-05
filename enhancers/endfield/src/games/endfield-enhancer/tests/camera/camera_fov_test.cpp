#define NOMINMAX
#include <Windows.h>
#include <cassert>
#include <cmath>
#include <cstring>
#include <limits>
#include <stdexcept>
using Il2CppMethod = void*;
using Il2CppImage = void*;
static int camera_type, single_type, other_type, brain, camera;
struct Method { void* result; unsigned flags; };
static Method output{&camera_type, 0}, aspect{&single_type, 0}, convert{&single_type, 0x10};
static bool missing = false, wrong_parameter = false, fail_call = false, no_camera = false;
static float ratio = 16.f / 9.f;
static int roots = 0, conversions = 0;
void* FindImage(const char*) { return &camera_type; }
void* class_from_name(void*, const char*, const char* name) {
  return !std::strcmp(name, "Single") ? &single_type : &camera_type;
}
void* FindMethod(void*, const char*, const char*, const char* name, int) {
  if (missing) return nullptr;
  if (!std::strcmp(name, "get_OutputCamera")) return &output;
  return !std::strcmp(name, "get_aspect") ? &aspect : &convert;
}
const void* Parameter(void*, uint32_t) { return wrong_parameter ? &other_type : &single_type; }
const void* Result(void* m) { return static_cast<Method*>(m)->result; }
void* Type(const void* t) { return const_cast<void*>(t); }
uint32_t Flags(void* m, uint32_t*) { return static_cast<Method*>(m)->flags; }
template<class T> bool ResolveExport(HMODULE, const char*, T* value) {
  *value = reinterpret_cast<T>(Parameter); return true;
}
namespace movement {
struct Root {
  void* object;
  explicit Root(void* p) : object(p) { if (object) ++roots; }
  ~Root() { if (object) --roots; }
  void* Get() const { return object; }
};
void* Call(void* m, void* object) {
  if (fail_call) throw std::runtime_error("unavailable");
  assert(m == &output && object == &brain);
  return no_camera ? nullptr : &camera;
}
template<class T> T Value(void* m, void* object, void** args = nullptr) {
  if (m == &aspect) { assert(object == &camera); return ratio; }
  assert(m == &convert && !object && args);
  ++conversions;
  return std::atan(std::tan(*static_cast<float*>(args[0]) * 0.00872664626f)
                   / *static_cast<float*>(args[1])) * 114.591559f;
}
}
#include "../../camera/camera_fov.hpp"
int main() {
  assert(projection::Resolve(nullptr, nullptr, Type, Result, Flags));
  assert(std::abs(projection::FirstPersonVertical(&brain, 90.f, 60.f) - 58.7155f) < .001f);
  ratio = 32.f / 9.f;
  assert(std::abs(projection::FirstPersonVertical(&brain, 90.f, 60.f) - 31.4173f) < .001f);
  ratio = 1.f;
  assert(std::abs(projection::FirstPersonVertical(&brain, 90.f, 60.f) - 90.f) < .001f);
  for (float invalid : {0.f, -1.f, std::numeric_limits<float>::quiet_NaN()}) {
    ratio = invalid;
    assert(projection::FirstPersonVertical(&brain, 90.f, 61.f) == 61.f);
  }
  assert(conversions == 3 && roots == 0);
  fail_call = true;
  assert(projection::FirstPersonVertical(&brain, 90.f, 62.f) == 62.f && roots == 0);
  fail_call = false; no_camera = true;
  assert(projection::FirstPersonVertical(&brain, 90.f, 63.f) == 63.f && roots == 0);
  assert(projection::FirstPersonVertical(nullptr, 90.f, 64.f) == 64.f);
  missing = true;
  assert(!projection::Resolve(nullptr, nullptr, Type, Result, Flags));
  assert(projection::FirstPersonVertical(&brain, 90.f, 65.f) == 65.f);
  missing = false; wrong_parameter = true;
  assert(!projection::Resolve(nullptr, nullptr, Type, Result, Flags));
  wrong_parameter = false; convert.flags = 0;
  assert(!projection::Resolve(nullptr, nullptr, Type, Result, Flags));
  convert.flags = 0x10; aspect.result = &other_type;
  assert(!projection::Resolve(nullptr, nullptr, Type, Result, Flags));
}
