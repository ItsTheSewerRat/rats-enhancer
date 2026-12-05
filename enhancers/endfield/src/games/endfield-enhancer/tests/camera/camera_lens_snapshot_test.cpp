#include <Windows.h>
#include <algorithm>
#include <atomic>
#include <cassert>
#include <thread>
#include "../../camera/camera_lens_state.hpp"

int main() {
  namespace lens = endfield::camera::lens;
  std::array<float, 48> input{}, output{};
  input.fill(7.f);
  lens::Publish(input);
  assert(!lens::Read(nullptr, 48));
  assert(!lens::Read(output.data(), 40));  // An older probe cannot ignore selection.
  assert(lens::Read(output.data(), 48) && output == input);
  lens::sampled = GetTickCount64() - 201;
  assert(lens::Read(output.data(), 48) && output[0] == 0.f);
  std::atomic_bool done = false;
  std::thread writer([&] {
    for (int i = 1; i <= 10000; ++i) {
      input.fill(static_cast<float>(i));
      lens::Publish(input);
    }
    done.store(true);
  });
  do {
    assert(lens::Read(output.data(), 48));
    // A game-thread publish must never mix a pose and another character volume.
    for (size_t i = 2; i < output.size(); ++i) assert(output[i] == output[1]);
  } while (!done.load());
  writer.join();
  lens::Publish({});
  assert(lens::Read(output.data(), 48));
  for (float value : output) assert(value == 0.f);
}
