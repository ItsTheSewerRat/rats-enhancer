#define NOMINMAX
#include <Windows.h>
#include <array>
#include <cassert>

namespace reshade::api {
struct effect_runtime {
  std::array<bool, 256> pressed{}, down{};
  bool is_key_pressed(int key) { return pressed[key]; }
  bool is_key_down(int key) { return down[key]; }
};
}
namespace renodx::utils::settings {
struct Setting { int value_as_int = 0; } bindings[4];
inline Setting* FindSetting(const char* key) {
  const int index = key[0] - '0';
  return index >= 0 && index < 4 ? &bindings[index] : nullptr;
}
}
namespace endfield::shortcuts {
inline constexpr size_t global_shortcut_count = 3;
inline constexpr const char* keys[] = {"0", "1", "2", "3"};
#include "../../input/shortcut_input.hpp"
}

int main() {
  using namespace endfield::shortcuts;
  using namespace renodx::utils::settings;
  reshade::api::effect_runtime runtime;
  for (int key : {'Q', 'E'}) {
    runtime.pressed[key] = runtime.down[key] = true;
    assert(!Pressed(&runtime, key | 1024, 0, false));
    assert(!Matches(&runtime, key | 1024, 0, false));
    assert(Pressed(&runtime, key | 1024, 1024, false));
    assert(!Pressed(&runtime, key | 1024, 1024 | 256, false));
  }
  runtime.pressed['F'] = runtime.down['F'] = true;
  bindings[0].value_as_int = 'F';
  for (int modifiers : {0, 256, 512, 1024, 256 | 512 | 1024})
    assert(Pressed(&runtime, 'F', modifiers, false));
  assert(!Matches(&runtime, 'F', 512, true)); // Capture still distinguishes Shift+F.

  bindings[1].value_as_int = 'F' | 512;
  assert(!Pressed(&runtime, 'F', 512, false));
  assert(Pressed(&runtime, 'F' | 512, 512, false));
  assert(Pressed(&runtime, 'F', 256, false));
  assert(!Pressed(&runtime, 'F' | 512, 0, false));
  assert(!Pressed(&runtime, 'F', 256 | 512, false)); // Do not fall through a reserved chord.
  bindings[2].value_as_int = 'F' | 256 | 512;
  assert(Pressed(&runtime, bindings[2].value_as_int, 256 | 512, false));
  assert(!Pressed(&runtime, bindings[1].value_as_int, 256 | 512, false));

  bindings[1].value_as_int = bindings[2].value_as_int = 0;
  bindings[3].value_as_int = 'F' | 512;
  assert(Pressed(&runtime, 'F', 512, false)); // Inactive freecam does not reserve keys.
  assert(!Pressed(&runtime, 'F', 512, true));
  assert(Pressed(&runtime, 'F' | 512, 512, true));

  runtime.pressed['F'] = false;
  assert(!Pressed(&runtime, 'F', 512, false)); // Holding cannot retrigger a toggle.
  assert(Matches(&runtime, 'F', 512, false)); // Continuous movement still accepts modifiers.
  assert(Matches(&runtime, 'F' | 512, 256 | 512, false));
  assert(!Matches(&runtime, 'F' | 512, 256, false));
  assert(!Pressed(&runtime, 0, 0, false));

  runtime.pressed[VK_SHIFT] = runtime.down[VK_SHIFT] = true;
  assert(Pressed(&runtime, VK_SHIFT, 512, false));
  assert(Pressed(&runtime, VK_SHIFT, 256 | 512, false));
  bindings[1].value_as_int = VK_SHIFT | 256;
  assert(!Pressed(&runtime, VK_SHIFT, 256 | 512, false));
  assert(Pressed(&runtime, VK_SHIFT | 256, 256 | 512, false));

  runtime.down[VK_CONTROL] = true;
  assert(Matches(&runtime, VK_CONTROL, 256, false));
  assert(Matches(&runtime, VK_CONTROL, 256 | 512, false));
  assert(Matches(&runtime, 'F', 256, false));

  runtime.pressed[VK_XBUTTON1] = runtime.down[VK_XBUTTON1] = true;
  assert(Pressed(&runtime, VK_XBUTTON1, 512, false));
}
