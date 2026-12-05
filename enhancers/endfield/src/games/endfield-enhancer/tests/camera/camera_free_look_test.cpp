#define NOMINMAX
#include <Windows.h>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <vector>
using Il2CppMethod = void*;
struct Vec3 { float x, y, z; };
inline int token, level_token, photo_token, curve_token;
inline void* photo_class = &photo_token;
inline void* level_class = &level_token;
inline void* object_class(void* object) { return object == photo_class || object == &curve_token ? object : &token; }
inline void* FindImage(const char*) { return &token; }
inline void* class_from_name(void*, const char*, const char*) { return &token; }
inline Il2CppMethod FindUniqueMethod(void*, const char*, int) { return nullptr; }
inline int field_flags = 0x10;
inline bool have_data = true;
inline void* Field(void*, const char* name) { assert(!std::strcmp(name, "dataManager") || !std::strcmp(name, "pitchToVerticalValue")); return &token; }
inline int FieldFlags(void*) { return field_flags; }
inline void static_get(void* field, void* out) { assert(field == &token); *static_cast<void**>(out) = have_data ? &token : nullptr; }
inline bool ResolveExport(HMODULE, const char*, void* (**out)(void*, const char*)) { *out = Field; return true; }
inline bool ResolveExport(HMODULE, const char*, int (**out)(void*)) { *out = FieldFlags; return true; }
inline void* FieldValue(void*, void*) { return &curve_token; }
inline bool ResolveExport(HMODULE, const char*, void* (**out)(void*, void*)) { *out = FieldValue; return true; }
template<class T> bool ResolveExport(HMODULE, const char*, T*) { return false; }
inline int width = 1920, height = 1080;
inline float speed_x = 2.f, speed_y = 3.f, pitch_slope = .01f;
inline bool reverse_x = false, reverse_y = false;
namespace movement {
inline void* Call(Il2CppMethod, void* = nullptr, void** = nullptr) { return &token; }
template<class T> T Value(Il2CppMethod method, void*, void** args = nullptr) {
  const char* name = static_cast<const char*>(method);
  if (!std::strcmp(name, "get_width")) return T(width);
  if (!std::strcmp(name, "get_height")) return T(height);
  if (!std::strcmp(name, "get_controllerCachedCameraSpeedX")) return T(speed_x);
  if (!std::strcmp(name, "get_controllerCachedCameraSpeedY")) return T(speed_y);
  if (!std::strcmp(name, "get_controllerCachedCameraReverseX")) return T(reverse_x);
  if (!std::strcmp(name, "get_controllerCachedCameraReverseY")) return T(reverse_y);
  if (!std::strcmp(name, "get_unscaledDeltaTime")) return T(.016f);
  if (!std::strcmp(name, "get_speedMinThreshold")) return T(1.f);
  if (!std::strcmp(name, "Evaluate")) return T(*static_cast<float*>(args[0]));
  if (!std::strcmp(name, "PhotoPitchCurve")) return T(*static_cast<float*>(args[0]) * pitch_slope);
  if (!std::strcmp(name, "GetVerticalValueByPitch")) return T(*static_cast<float*>(args[0]) * pitch_slope);
  return T(1.f);
}
}
#include "../../camera/camera_free_look.hpp"
int main() {
  for (const char* name : {"get_width", "get_height", "get_gameplayCameraSetting", "get_currentConfig",
       "get_controllerCachedCameraSpeedX", "get_controllerCachedCameraSpeedY", "get_controllerCachedCameraReverseX",
       "get_controllerCachedCameraReverseY", "get_cameraSettingControlSpeedXCurve", "get_cameraSettingControlSpeedYCurve",
       "Evaluate", "get_unscaledDeltaTime", "get_yAccelerationConfig", "get_speedMinThreshold", "get_freeLookVirtualCamera",
       "GetVerticalValueByPitch", "get_xDragSpeed", "get_yDragSpeed"})
    look::bindings.push_back({&token, name, const_cast<char*>(name)});
  field_flags = 0;
  bool invalid_field = false;
  try { look::Sample(&token, 2.f, 2.f, 0.f); } catch (const std::runtime_error&) { invalid_field = true; }
  assert(invalid_field && !look::data_manager_field);
  field_flags = 0x10;
  have_data = false;
  bool missing_data = false;
  try { look::Sample(&token, 2.f, 2.f, 0.f); } catch (const std::runtime_error&) { missing_data = true; }
  assert(missing_data);
  have_data = true;
  const Vec3 initial = look::Sample(&token, 2.f, 2.f, 0.f);
  assert(std::abs(initial.x - .675f) < .00001f);
  assert(std::abs(initial.y + .35f) < .00001f);
  speed_x *= 2;
  speed_y *= 3;
  const Vec3 changed = look::Sample(&token, 2.f, 2.f, 0.f);
  assert(std::abs(changed.x - initial.x * 2) < .00001f);
  assert(std::abs(changed.y - initial.y * 3) < .00001f);
  reverse_x = reverse_y = true;
  const Vec3 reversed = look::Sample(&token, 2.f, 2.f, 0.f);
  assert(std::abs(reversed.x + changed.x) < .00001f && std::abs(reversed.y + changed.y) < .00001f);
  width *= 2; height *= 2;
  const Vec3 resized = look::Sample(&token, 2.f, 2.f, 0.f);
  assert(std::abs(resized.x - reversed.x * .5f) < .00001f && std::abs(resized.y - reversed.y * .5f) < .00001f);
  look::bindings.push_back({photo_class, "get_currentConfig", const_cast<char*>("get_currentConfig")});
  look::bindings.push_back({photo_class, "get_config", const_cast<char*>("get_config")});
  look::bindings.push_back({&curve_token, "Evaluate", const_cast<char*>("PhotoPitchCurve")});
  const Vec3 photo = look::Sample(photo_class, 2.f, 2.f, 0.f);
  assert(std::abs(photo.x - resized.x) < .00001f && std::abs(photo.y - resized.y) < .00001f);
  pitch_slope = 0;
  bool rejected = false;
  try { look::Sample(&token, 2.f, 2.f, 0.f); } catch (const std::runtime_error&) { rejected = true; }
  assert(rejected);
}
