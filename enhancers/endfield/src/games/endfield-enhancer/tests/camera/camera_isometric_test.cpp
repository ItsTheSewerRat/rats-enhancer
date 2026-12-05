#include <cassert>
#include "../../camera/camera_isometric.hpp"
using namespace endfield::camera;
int main() {
  for (int from = 0; from < 4; ++from) for (int to = 0; to < 4; ++to) {
    if (from == to || (from < 2 && to < 2)) continue;
    GameplayHandoff transition;
    FreeCameraView source{{2, 3, 4}, AxisAngle({1, 0, 0}, 90)};
    float lens = 45;
    transition.Apply(from, 1, &source, &lens);
    FreeCameraView destination{{20, 30, 40}, {0, 0, 0, 1}};
    lens = 60;
    assert(transition.Apply(to, 1.1, &destination, &lens));
    assert(destination.position.x == 2 && lens == 45);
    destination = {{20, 30, 40}, {0, 0, 0, 1}}; lens = 60;
    assert(transition.Apply(to, 1.3, &destination, &lens));
    assert(std::abs(destination.position.x - 11) < .001f && std::abs(lens - 52.5f) < .001f);
    destination = {{20, 30, 40}, {0, 0, 0, 1}}; lens = 60;
    assert(!transition.Apply(to, 1.51, &destination, &lens));
    assert(destination.position.x == 20 && lens == 60);
    // Reversing mid-flight starts at the last displayed pose, not a mode origin.
    transition.Apply(from, 1.6, &source, &lens);
    const auto displayed = source;
    destination = {{20, 30, 40}, {0, 0, 0, 1}};
    transition.Apply(to, 1.7, &destination, &lens);
    assert(destination.position.x == displayed.position.x);
  }
  IsometricOrbit a, b;
  a.Update(55, 18, 170, 1); b.Update(55, 18, 170, 1);
  for (int i = 1; i <= 60; ++i) a.Update(55, 8, -170, 1. + i / 60.);
  for (int i = 1; i <= 120; ++i) b.Update(55, 8, -170, 1. + i / 120.);
  assert(std::abs(a.distance - b.distance) < .0001f);
  assert(std::abs(std::remainder(a.side - b.side, 360.f)) < .0001f);
  a.Update(55, 18, 170, 4); // Resuming after a pause must not replay an old flight.
  assert(a.distance == 18 && a.side == 170);
  IsometricOrbit top_down;
  top_down.Update(90, 18, 0, 1);
  top_down.Update(90, 12, 45, 1. + 1. / 60.);
  assert(top_down.angle == 90 && top_down.distance > 12 && top_down.distance < 18);
  assert(top_down.side > 0 && top_down.side < 45);
  for (int i = 2; i <= 60; ++i) top_down.Update(90, 12, 45, 1. + i / 60.);
  assert(std::abs(top_down.side - 45) < .001f && std::abs(top_down.distance - 12) < .001f);
  IsometricHandoff handoff;
  FreeCameraView pose{{0,20,0}, AxisAngle({1,0,0},90)};
  float fov = 45;
  handoff.Apply(false,true,1,&pose,&fov);
  pose = {{0,2,0}, {0,0,0,1}}; fov = 60;
  handoff.Apply(true,true,2,&pose,&fov);
  assert(pose.position.y == 20 && fov == 45);
  pose = {{0,2,0}, {0,0,0,1}}; fov = 60;
  handoff.Apply(true,true,2.2,&pose,&fov);
  assert(std::abs(pose.position.y - 11) < .001f && Unit(pose.rotation));
  pose = {{0,2,0}, {0,0,0,1}}; fov = 60;
  handoff.Apply(true,true,2.5,&pose,&fov);
  assert(pose.position.y == 2 && fov == 60);
  pose = {{0,20,0}, AxisAngle({1,0,0},90)}; fov = 45;
  handoff.Apply(false,false,3,&pose,&fov);
  assert(pose.position.y == 20 && fov == 45);
  const Vec3 target{12, 4, -8};
  for (float heading : {-170.f, 0.f, 45.f, 90.f, 160.f}) {
    for (float angle : {55.f, 75.f, 90.f}) {
      const auto pose = IsometricPose(target, angle, 18, heading);
      assert(Unit(pose.rotation) && Finite(pose.position));
      const Vec3 hit = pose.position + Rotate(pose.rotation, {0,0,18});
      assert(std::hypot(hit.x-target.x,hit.y-target.y,hit.z-target.z)<.0001f);
      const Quat control = IsometricControlView(pose.rotation);
      const Vec3 forward = Rotate(control,{0,0,1});
      const Vec3 right = Rotate(control,{1,0,0});
      const Vec3 screen_right = Rotate(pose.rotation,{1,0,0});
      const Vec3 expected_forward = Rotate(AxisAngle({0,1,0},heading),{0,0,1});
      // Both movement axes remain unit-length on the ground at a 90-degree view.
      assert(std::abs(std::hypot(forward.x,forward.z)-1)<.0001f && std::abs(forward.y)<.0001f);
      assert(std::hypot(forward.x-expected_forward.x,forward.z-expected_forward.z)<.0001f);
      assert(std::hypot(right.x-screen_right.x,right.z-screen_right.z)<.0001f);
      if (angle == 90.f) {
        assert(std::abs(pose.position.y-target.y-18)<.0001f);
        assert(std::hypot(pose.position.x-target.x,pose.position.z-target.z)<.0001f);
      } else assert(pose.position.y>target.y && std::hypot(pose.position.x-target.x,pose.position.z-target.z)>1);
    }
  }
}
