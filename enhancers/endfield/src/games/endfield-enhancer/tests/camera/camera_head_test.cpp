#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cwctype>
#include <string>
#include <vector>
using ULONGLONG = unsigned long long;
static ULONGLONG now = 1000, retry_head_after = 0;
ULONGLONG GetTickCount64() { return now; }
static int model, other_model, head, path, controller;
static void* current_model = &model;
static bool available = false;
static int searches = 0;
static std::vector<void*> roots(1);
uint32_t gc_new(void* p, bool) { roots.push_back(p); return uint32_t(roots.size()-1); }
void* gc_target(uint32_t root) { return roots.at(root); }
void gc_free(uint32_t root) { assert(roots.at(root)); roots[root] = nullptr; }
static uint32_t head_root = 0, model_root = 0;
namespace efmi { bool requested = false; void Restore() {} }
namespace motion { void Reset() {} }
namespace dialogue { void* Character(void*) { return current_model; } }
enum { model_method, model_go_method, transform_method, head_path_method, name_method, child_count_method, child_method };
void* MakeString(const char*) { return &path; }
void* (*head_path_string)(const char*) = MakeString;
const wchar_t* string_chars(void*) { return L"root"; }
int string_length(void*) { return 4; }
void* Invoke(int method, void* object, void** = nullptr) {
  static int zero = 0;
  if (method == head_path_method) { ++searches; return available ? &head : nullptr; }
  if (method == child_count_method) return &zero;
  return object;
}
void* object_unbox(void* p) { return p; }
uint32_t FindHead(void*);
#include "../../camera/camera_head.hpp"
int main() {
  assert(!Head(&controller) && searches == 1);
  available = true;
  // Retry depends on elapsed time, not reaching 120 camera callbacks.
  now += 99;
  for (int i=0;i<150;++i) assert(!Head(&controller));
  assert(searches == 1);
  ++now;
  assert(Head(&controller) == &head && searches == 2);
  assert(Head(&controller) == &head && searches == 2);
  ReleaseHead();
  available = false;
  assert(!Head(&controller) && searches == 3);
  current_model = &other_model;
  available = true;
  assert(Head(&controller) == &head && searches == 4); // New models retry immediately.
  ReleaseHead();
  assert(std::all_of(roots.begin(), roots.end(), [](void* p) { return !p; }));
}
