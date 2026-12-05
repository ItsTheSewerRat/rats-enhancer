#include <Windows.h>

#include "../../world/lod.hpp"
#include <cassert>
#include <string>
static int level = 2, calls = 0, enables = 0, disables = 0;
static void* pipeline = reinterpret_cast<void*>(1);
static bool missing_method = false, fail_call = false;
static std::string messages;
extern "C" __declspec(dllexport) void ReShadeLogMessage(void*, int, const char* text) { messages += text; }
int main() {
  reshade::internal::get_reshade_module_handle(GetModuleHandleW(nullptr));
  using namespace endfield::lod;
  using namespace endfield::lod::detail;
  for (int i = 0; i < 100; ++i) OnPresent();
  assert(calls == 0 && !force_lod_dirty);
  endfield::lod::detail::api_ready = true;
  endfield::enhancer::detail::thread_attached = true;
  get_maximum_lod_level = reinterpret_cast<void*>(3);
  set_maximum_lod_level = reinterpret_cast<void*>(4);
  current_pipeline_field = reinterpret_cast<void*>(7);
  field_static_get_value = [](void*, void* output) { ++calls; *static_cast<void**>(output) = pipeline; };
  object_get_class = [](void* object) { return object; };
  class_get_method_from_name = [](void*, const char* name, int) -> void* {
    if (missing_method) return nullptr;
    return reinterpret_cast<void*>(std::strcmp(name, "EnableForceLOD0") == 0 ? 5 : 6);
  };
  object_unbox = [](void* object) { return object; };
  runtime_invoke = [](void* method, void*, void** args, void** exception) -> void* {
    ++calls;
    if (method == reinterpret_cast<void*>(3)) return &level;
    if (fail_call) {
      *exception = reinterpret_cast<void*>(1);
      return nullptr;
    }
    if (method == reinterpret_cast<void*>(4))
      level = *static_cast<int*>(args[0]);
    else if (method == reinterpret_cast<void*>(5))
      ++enables;
    else if (method == reinterpret_cast<void*>(6))
      ++disables;
    return nullptr;
  };
  requested = true;
  missing_method = true;
  OnPresent();
  assert(level == 2 && !maximum_lod_captured && force_lod_dirty);
  assert(messages.find("EnableForceLOD0") != std::string::npos);
  auto before = calls;
  OnPresent();
  assert(calls == before);
  missing_method = false;
  next_check = 0;
  OnPresent();
  assert(level == 0 && original_maximum_lod == 2 && force_lod0_applied && enables == 1);
  for (int i = 0; i < 10; ++i) {
    next_check = 0;
    OnPresent();
  }
  assert(enables == 1);
  OnRendererReset();
  OnPresent();
  assert(enables == 2);
  pipeline = reinterpret_cast<void*>(2);
  next_check = 0;
  OnPresent();
  assert(enables == 3 && pipeline_object == pipeline);
  level = 3;
  next_check = 0;
  OnPresent();
  assert(level == 0 && original_maximum_lod == 2 && enables == 3);
  requested = false;
  pipeline = nullptr;
  OnPresent();
  assert(force_lod_dirty && force_lod0_applied && maximum_lod_captured);
  pipeline = reinterpret_cast<void*>(2);
  next_check = 0;
  fail_call = true;
  OnPresent();
  assert(force_lod_dirty && maximum_lod_captured);
  fail_call = false;
  next_check = 0;
  OnPresent();
  assert(level == 2 && !force_lod_dirty && !force_lod0_applied && !maximum_lod_captured);
  before = calls;
  for (int i = 0; i < 100; ++i) OnPresent();
  assert(calls == before);
  requested = true;
  OnPresent();
  assert(level == 0);
  level = 4;
  requested = false;
  OnPresent();
  assert(level == 4 && !maximum_lod_captured);
  requested = true;
  pipeline = nullptr;
  OnPresent();
  assert(force_lod_dirty && !maximum_lod_captured);
  requested = false;
  OnPresent();
  before = calls;
  OnPresent();
  assert(calls == before && !force_lod_dirty);
}
