#include <cassert>
#include "../../camera/camera_free_pose.hpp"
using namespace endfield::camera;
int main() {
  const Vec3 position{3, 4, 5};
  const Quat navigation = AxisAngle({0,1,0}, 30) * AxisAngle({1,0,0}, -20) * AxisAngle({0,0,1}, 12);
  const auto adjusted = AdjustFreeCamera(position, navigation, 2, 3, 4, 17, 90, 35);
  const auto restored = RemoveFreeCameraAdjustments(adjusted.position, adjusted.rotation, 2, 3, 4, 17, 90, 35);
  assert(std::abs(restored.position.x-position.x) < .0001f && std::abs(restored.position.y-position.y) < .0001f && std::abs(restored.position.z-position.z) < .0001f);
  const Vec3 forward = Rotate(navigation,{0,0,1});
  const Vec3 recovered = Rotate(restored.rotation,{0,0,1});
  assert(std::abs(forward.x-recovered.x) < .0001f && std::abs(forward.y-recovered.y) < .0001f);
  const auto neutral = AdjustFreeCamera(position,navigation,0,0,0,0,0,0);
  assert(neutral.position.x==3 && neutral.position.y==4 && neutral.position.z==5);
  // Applying presentation settings cannot mutate the navigation orientation or origin.
  assert(position.x==3 && std::abs(Rotate(navigation,{0,0,1}).x-forward.x)<.0001f);
}
