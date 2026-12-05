#include <cassert>
#include <cstdint>
#include <cstring>
#include <limits>
#include <unordered_map>
#include "../../camera/camera_math.hpp"

namespace endfield::camera::detail {
struct Head {
  uint8_t managed[16]{};
  void* native = this;
  Vec3 scale{1, 2, 3};
};
inline std::unordered_map<uint32_t, void*> roots;
inline uint32_t next_root = 0, head_root = 0;
inline uint32_t gc_new(void* object, bool) { roots[++next_root] = object; return next_root; }
inline void* gc_target(uint32_t root) { return roots.at(root); }
inline void gc_free(uint32_t root) { assert(roots.erase(root) == 1); }
template <typename T> T Read(void* object, size_t offset) {
  T result;
  std::memcpy(&result, static_cast<uint8_t*>(object) + offset, sizeof(result));
  return result;
}
#include "../../camera/camera_efmi.hpp"
}

int main() {
  using namespace endfield::camera;
  using namespace endfield::camera::detail;
  efmi::get_scale = [](void* object, Vec3* scale) { *scale = static_cast<Head*>(object)->scale; };
  efmi::set_scale = [](void* object, const Vec3* scale) { static_cast<Head*>(object)->scale = *scale; };
  Head first, second;
  head_root = gc_new(&first, false);
  efmi::Apply();
  assert(first.scale.x == 1 && roots.size() == 1);
  efmi::requested = true;
  efmi::Apply();
  assert(first.scale.x == .001f && first.scale.y == .002f);
  efmi::Apply(); // Repeated camera pushes must not accumulate scale.
  assert(first.scale.x == .001f && roots.size() == 2);
  efmi::Restore();
  assert(first.scale.x == 1 && first.scale.y == 2 && first.scale.z == 3);
  assert(roots.size() == 1);
  first.scale = {2, 3, 4}; // A newly animated pose is captured each frame.
  efmi::Apply();
  efmi::requested = false;
  efmi::Apply();
  assert(first.scale.x == 2 && first.scale.y == 3);
  efmi::requested = true;
  efmi::Apply();
  first.scale = {5, 6, 7}; // Another writer owns this pose now.
  efmi::Restore();
  assert(first.scale.x == 5 && first.scale.y == 6);
  efmi::Apply();
  gc_free(head_root);
  head_root = gc_new(&second, false);
  efmi::Apply(); // Character switch restores the old rooted head first.
  assert(first.scale.x == 5 && second.scale.x == .001f && roots.size() == 2);
  second.native = nullptr; // Destroyed Unity object must not receive a setter.
  efmi::Restore();
  assert(second.scale.x == .001f && roots.size() == 1);
  efmi::Apply();
  assert(roots.size() == 1);
  second.native = &second;
  second.scale.x = std::numeric_limits<float>::quiet_NaN();
  efmi::Apply();
  assert(roots.size() == 1);
  gc_free(head_root);
  head_root = 0;
  efmi::Apply();
  efmi::Restore();
  assert(roots.empty());
}
