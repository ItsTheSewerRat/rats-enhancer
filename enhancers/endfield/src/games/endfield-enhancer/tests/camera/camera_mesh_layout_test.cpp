#include <cassert>
#include "../../camera/mesh/camera_mesh.hpp"

int main() {
  using namespace endfield::camera::mesh;
  using endfield::camera::mesh::CanDecodeHeadVertices;
  std::array<std::array<int, 4>, 3> layout{{{0, 0, 3, 0}, {12, 4, 4, 1}, {13, 6, 4, 1}}};
  assert(CanDecodeHeadVertices(layout, false));
  // Cloth LODs missing skin attributes must be rejected before GPU capture.
  assert(!CanDecodeHeadVertices(std::span(layout).first(1), false));
  for (int i = 0; i < 3; ++i) {
    auto missing = layout;
    missing[i][0] = 7;
    assert(!CanDecodeHeadVertices(missing, false));
    assert(CanDecodeHeadVertices(missing, true)); // Whole-head hiding needs no weight decoding.
  }
  layout[1][1] = 0;
  layout[2][1] = 10;
  assert(CanDecodeHeadVertices(layout, false));
  layout[2][2] = 2;
  assert(!CanDecodeHeadVertices(layout, false));
  layout[2][2] = 4;
  layout[1][1] = 9;
  assert(!CanDecodeHeadVertices(layout, false));
}
