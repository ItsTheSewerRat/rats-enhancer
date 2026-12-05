"""Exercise production menu/shortcut commits and obstruction callbacks with real locks."""
from pathlib import Path
import re
import subprocess

root = Path('src/games/endfield-enhancer')
addon = (root / 'addon.cpp').read_text()
menu = (root / 'ui/menu.hpp').read_text()
shortcuts = (root / 'input/shortcuts.hpp').read_text()
commit = menu.split('  if (changed) {', 1)[1].split('\n  ImGui::EndDisabled();', 1)[0]
setter = shortcuts.split('inline void Set(Setting* setting, float value) {', 1)[1].split('\ninline void OnFrame', 1)[0]
callbacks = []
for key in ['CameraNativeObstruction', 'CameraLensEnabled']:
    block = addon.split('.key = "' + key + '",', 1)[1].split('\n    },', 1)[0]
    match = re.search(r'\.on_change_value = (\[\]\(float, float current\) \{.*?\}(?=,\s*\.is_visible))', block, re.S)
    assert match, key
    callbacks.append(match[1])

source = r'''
#include <array>
#include <cassert>
#include <functional>
#include <mutex>
#include <shared_mutex>
#include <string>
namespace renodx::utils::mutex { inline std::shared_mutex global_mutex; }
namespace endfield::camera::lens {
inline std::mutex mutex;
inline int clears = 0;
inline void Publish(const std::array<float, 20>&) {
  std::lock_guard lock(mutex);
  ++clears;
}
}
namespace renodx::utils::settings {
struct Setting {
  float value = 0;
  float* binding;
  std::function<bool()> is_enabled = [] { return true; };
  std::function<void()> on_change = [] {};
  std::function<void(float, float)> on_change_value = [](float, float) {};
  float GetValue() const { return value; }
  Setting* Set(float v) { value = v; return this; }
  void Write() { *binding = value; }
};
inline float native_value = 0, lens_value = 0;
inline Setting native{.binding = &native_value}, lens{.binding = &lens_value};
inline Setting* FindSetting(const std::string& key) {
  if (key == "CameraNativeObstruction") return &native;
  if (key == "CameraLensEnabled") return &lens;
  return nullptr;
}
}
namespace endfield::shortcuts {
using renodx::utils::settings::Setting;
inline void Set(Setting* setting, float value) {
''' + setter + r'''
}
void MenuSet(renodx::utils::settings::Setting* setting, float value) {
  const float previous = setting->GetValue();
  setting->Set(value);
  setting->on_change();
  if (true) {
''' + commit + r'''
}
int main() {
  using namespace renodx::utils::settings;
  native.on_change_value = ''' + callbacks[0] + r''';
  lens.on_change_value = ''' + callbacks[1] + r''';
  for (auto set : {MenuSet, endfield::shortcuts::Set}) {
    for (int i = 0; i < 100; ++i) {
      set(&native, 1); assert(native_value == 1 && lens_value == 0);
      set(&lens, 1); assert(native_value == 0 && lens_value == 1);
      set(&native, 1); assert(native_value == 1 && lens_value == 0);
      set(&native, 0); set(&lens, 0);
      assert(native_value == 0 && lens_value == 0);
    }
    native.Set(1)->Write(); lens.Set(1)->Write();
    set(&native, 1); assert(native_value == 1 && lens_value == 0);
    native.Set(1)->Write(); lens.Set(1)->Write();
    set(&lens, 1); assert(native_value == 0 && lens_value == 1);
    set(&native, 0); set(&lens, 0);
  }
  assert(endfield::camera::lens::clears > 0);
}
'''
out = Path('build/endfield-tests')
out.mkdir(exist_ok=True)
cpp = out / 'obstruction_callbacks_test.cpp'
cpp.write_text(source)
exe = out / 'obstruction_callbacks_test.exe'
subprocess.run(['clang-cl', '/nologo', '/std:c++20', '/EHsc', '/O2', '/MT', str(cpp),
                '/Fo' + str(out / 'obstruction_callbacks_test.obj'), '/Fe' + str(exe)], check=True)
subprocess.run([str(exe)], check=True, timeout=10)
print('PASS obstruction callbacks: menu and shortcut toggles, reset, saved-state recovery')
