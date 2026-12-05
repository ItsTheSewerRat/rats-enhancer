#define NOMINMAX
#include "../../core/native_resolver.hpp"
#include <cassert>
#include <stdexcept>
namespace compatibility = endfield::compatibility;
namespace native_resolver = endfield::native_resolver;
template<class T> bool ResolveExport(HMODULE, const char*, T*) { return false; }
void* (*resolve)(const char*) = nullptr;
void* FindImage(const char*) { return nullptr; }
void* class_from_name(void*, const char*, const char*) { return nullptr; }
void* class_get_field_from_name(void*, const char*) { return nullptr; }
size_t field_get_offset(void*) { return 0; }
bool MeshFailure(const char*) { return false; }
static void* test_return = nullptr;
#define _ReturnAddress() test_return
#include "../../camera/mesh/camera_mesh_clone.hpp"
#undef _ReturnAddress
static int ordinary_calls = 0;
void Awake(void*) { ++ordinary_calls; }
int main() {
  int source = 0, clone = 0, other = 0, caller = 0;
  native_awake = Awake;
  clone_awake_return = &caller;
  test_return = &caller;
  HookedMeshAwake(&clone);
  assert(ordinary_calls == 1); // No active clone: never suppress initialization.
  {
    CloneAwakeScope scope(&source);
    HookedMeshAwake(&source);
    assert(ordinary_calls == 2 && !scope.deferred);
    test_return = nullptr;
    HookedMeshAwake(&clone);
    assert(ordinary_calls == 3 && !scope.deferred);
    test_return = &caller;
    HookedMeshAwake(&clone);
    assert(ordinary_calls == 3 && scope.deferred == &clone && !scope.unexpected);
    bool rejected = false;
    try { CloneAwakeScope nested(&source); } catch (const std::runtime_error&) { rejected = true; }
    assert(rejected && CloneAwakeScope::current == &scope);
    HookedMeshAwake(&other);
    assert(scope.unexpected); // Caller must reject an ambiguous clone result.
  }
  assert(!CloneAwakeScope::current);
  HookedMeshAwake(&clone);
  assert(ordinary_calls == 4);
}
