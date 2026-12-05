#include <array>
#include <cstdio>
namespace reshade::log { enum class level { info }; }
#include <cassert>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace test {
inline void Log(reshade::log::level,const char*) {}
struct Object { std::array<uint8_t, 0x40> bytes{}; };
inline std::array<Object, 9> objects;
inline uint32_t model_root = 5;
inline void* gc_target(uint32_t root) { return root ? &objects.at(root) : nullptr; }
template<class T> T Read(void* object, size_t offset) {
  T result; std::memcpy(&result, static_cast<uint8_t*>(object)+offset, sizeof(T)); return result;
}
inline uintptr_t array_length(void*) { return 1; }
inline void* resolve(const char* name) {
  // localBounds is inherited from Renderer in this game, not declared on SkinnedMeshRenderer.
  if(std::strcmp(name,"UnityEngine.SkinnedMeshRenderer::get_localBounds_Injected")==0)return nullptr;
  return reinterpret_cast<void*>(uintptr_t(1));
}
#include "../../camera/mesh/camera_mesh_binding.hpp"
inline void* visible;
inline void* shadow;
inline void* palette;
inline int writes,policy_writes;
inline bool offscreen;
void Reset() {
  seen.clear();
  for(auto& object:objects) {
    object.bytes.fill(0);
    void* native=&object;
    std::memcpy(object.bytes.data()+0x10,&native,sizeof(native));
  }
  void* bone=&objects[8];
  std::memcpy(objects[6].bytes.data()+0x20,&bone,sizeof(bone));
  std::memcpy(objects[7].bytes.data()+0x20,&bone,sizeof(bone));
  offscreen=false;policy_writes=0;
  get_update_offscreen=[](void*){return offscreen;};
  set_update_offscreen=[](void*,bool value){offscreen=value;++policy_writes;};
  get_shared=[](void*) { return visible; };
  set_shared=[](void*,void* value) { visible=value; ++writes; };
  get_proxy=[](void*) { return shadow; };
  set_proxy=[](void*,void* value) { shadow=value; ++writes; };
  get_bones_array=[](void*) { return palette; };
  visible=gc_target(2); shadow=nullptr; palette=gc_target(7); writes=0;
  bindings={{1,2,3,0,5,false,false,6}};
  bindings[0].has_visible_triangles=true;
}
}
int main() {
  using namespace test;
  assert(PrepareBinding());
  Reset();
  UpdateBinding(true);
  assert(visible==gc_target(3)&&shadow==gc_target(2)&&bindings[0].applied);
  assert(offscreen&&policy_writes==1);
  writes=0; UpdateBinding(true); assert(writes==0&&!bindings[0].failed);
  // A new rig can keep the filtered mesh assigned. Retire it this frame.
  void* changed=gc_target(4);
  std::memcpy(objects[7].bytes.data()+0x20,&changed,sizeof(changed));
  UpdateBinding(true);
  assert(visible==gc_target(2)&&shadow==nullptr&&bindings[0].failed&&!bindings[0].applied);
  Reset(); UpdateBinding(true);
  visible=gc_target(2); UpdateBinding(true);
  assert(visible==gc_target(3)&&!bindings[0].failed);
  UpdateBinding(false);
  assert(visible==gc_target(2)&&shadow==nullptr&&!bindings[0].applied);
  assert(!offscreen&&policy_writes==2);
  Reset(); UpdateBinding(true);
  set_shared=[](void*,void*) { throw std::runtime_error("temporary cleanup failure"); };
  UpdateBinding(false);
  assert(bindings[0].failed && bindings[0].applied);
  set_shared=[](void*,void* value) { visible=value; ++writes; };
  UpdateBinding(false);
  assert(!bindings[0].applied && visible==gc_target(2) && shadow==nullptr);
  Reset();bindings[0].has_visible_triangles=false;UpdateBinding(true);
  assert(!offscreen&&policy_writes==0);UpdateBinding(false);
  Reset(); offscreen=true;UpdateBinding(true);UpdateBinding(false);
  assert(offscreen&&policy_writes==0); // Preserve an already enabled native setting.
  Reset();UpdateBinding(true);offscreen=false;UpdateBinding(false);
  assert(!offscreen&&policy_writes==1); // A later engine change already restored it.
  Reset(); UpdateBinding(true);
  visible=gc_target(4); UpdateBinding(true);
  assert(visible==gc_target(4)&&bindings[0].failed&&!offscreen);
  // An unmodified glove is covered without any mesh/proxy assignment.
  Reset();bindings.clear();seen={{1,2,6,5}};
  UpdateBinding(true);assert(offscreen&&writes==0&&policy_writes==1);
  UpdateBinding(true);assert(writes==0&&policy_writes==1);
  UpdateBinding(false);assert(!offscreen&&writes==0&&policy_writes==2);
  UpdateBinding(true);model_root=4;UpdateBinding(true);
  assert(!offscreen&&writes==0);model_root=5;
  UpdateBinding(true);visible=gc_target(4);UpdateBinding(true);
  assert(!offscreen&&writes==0); // Pooled renderer now owns a different mesh.
  visible=gc_target(2);offscreen=true;UpdateBinding(true);UpdateBinding(false);
  assert(offscreen); // Preserve its native setting.
  offscreen=false;UpdateBinding(true);
  void* invalid_bone=gc_target(4);
  std::memcpy(objects[7].bytes.data()+0x20,&invalid_bone,sizeof(invalid_bone));
  UpdateBinding(true);assert(!offscreen&&writes==0);

}