#include <cassert>
#include <cstdint>
#include <vector>
#include <unordered_set>
using ULONGLONG = unsigned long long;
ULONGLONG GetTickCount64() { return 1000; }
struct Binding { uint32_t renderer, source, filtered, proxy, model, bones; bool applied, owns_offscreen_update; };
struct Seen { uint32_t renderer, mesh, bones, model; bool owns_offscreen_update; };
struct Pending { uint32_t mesh; };
struct Candidate { uint32_t mesh, renderer, model, bones; };
std::vector<Binding> bindings;
std::vector<Seen> seen, rejected;
std::vector<Pending> pending;
std::vector<Candidate> candidates;
std::vector<uint32_t> recent_models, captures;
uint32_t session_model = 0;
ULONGLONG last_scan = 1, settling_until = 0;
bool started = true, reset_failed = false, refuse_restore = false;
std::unordered_set<uint32_t> roots;
int destroyed = 0;
void gc_free(uint32_t root) { assert(roots.erase(root)==1); }
void* gc_target(uint32_t root) { assert(roots.contains(root)); return reinterpret_cast<void*>(uintptr_t(root)); }
bool NativeAlive(uint32_t root) { return root && roots.contains(root); }
void Destroy(void*, float) { ++destroyed; }
void* resolve(const char*) { return reinterpret_cast<void*>(&Destroy); }
void RestoreBinding(Binding* b) { if(refuse_restore) throw 1; b->applied = b->owns_offscreen_update = false; }
void UpdateSkinningPolicy(uint32_t, bool, bool* owned) { *owned = false; }
#include "../../camera/mesh/camera_mesh_reset.hpp"
int main() {
  for(uint32_t i=1;i<=23;++i) roots.insert(i);
  bindings.push_back({1,2,3,4,5,6,true,true});
  seen.push_back({7,8,9,10,true});
  rejected.push_back({11,12,13,14,false});
  pending.push_back({15});
  candidates.push_back({16,17,18,19});
  recent_models={20,21,22}; session_model=23;
  refuse_restore=true;
  assert(!ResetTarget(true) && bindings[0].applied && roots.size()==23);
  refuse_restore=false; reset_failed=false;
  assert(ResetTarget(true));
  assert(bindings.size()==1 && !bindings[0].applied && !bindings[0].owns_offscreen_update);
  assert(!seen[0].owns_offscreen_update && destroyed==0);
  assert(pending.empty() && candidates.empty() && !session_model && !started);
  assert(roots.size()==17); // All detached cache roots remain, all queued work is released.
  assert(ResetTarget(false));
  assert(bindings.empty() && seen.empty() && rejected.empty() && recent_models.empty());
  assert(roots.empty() && destroyed==1);
}
