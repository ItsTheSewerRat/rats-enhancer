// SPDX-License-Identifier: MIT
#pragma once
#include <Windows.h>
#include <algorithm>
#include <array>
#include <bitset>
#include <cstdint>
#include <map>
#include <string>
#include <vector>
namespace rats::cvars::hotkeys {
struct Binding {
  int id;
  uint32_t chord;
  std::string label;
};
using Bindings = std::vector<Binding>;

// Keep the previous binding live until the user accepts a shared shortcut.
// The host supplies its own action IDs (-1 is a valid whole-UI action).
struct Capture {
  int id = -2, frame = 0;
  uint32_t pending = 0;
  std::vector<std::string> owners;

  bool Active() const { return id != -2; }
  void Cancel() { *this = {}; }
  void Begin(int target, int start_frame) {
    Cancel();
    id = target;
    frame = start_frame;
  }
  template<class Save>
  void Offer(uint32_t chord, const Bindings& bindings, Save save) {
    if (!Active() || pending) return;
    if (chord) for (const auto& binding : bindings) {
      if (binding.chord != chord) continue;
      if (binding.id == id) { Cancel(); return; }
      owners.push_back(binding.label);
    }
    if (owners.empty()) {
      save(id, chord);
      Cancel();
    } else pending = chord;
  }
  template<class Save>
  void Confirm(Save save) {
    if (Active() && pending) save(id, pending);
    Cancel();
  }
};

// Low byte: virtual key. Modifier bits: Ctrl, Alt, Shift.
inline bool Valid(uint32_t chord, bool allow_mouse=false) {
  const auto key=chord&255;
  return !chord || (!(chord&~0x7FFu) && ((key>=8 && key<255 && key!=16 && key!=17 && key!=18
      && key!=91 && key!=92 && (key<160 || key>165)) || (allow_mouse && (key==1 || key==2 || key==4 || key==5 || key==6))));
}
template<class Runtime>
uint32_t Modifiers(Runtime* runtime) {
  return (runtime->is_key_down(VK_CONTROL) ? 256u : 0u)
       | (runtime->is_key_down(VK_MENU) ? 512u : 0u)
       | (runtime->is_key_down(VK_SHIFT) ? 1024u : 0u);
}

using Presses = std::bitset<2048>;

inline Presses Pressed(const std::array<bool,256>& down, const std::array<bool,256>& before) {
  Presses pressed;
  const auto modifiers = (down[VK_CONTROL] ? 256u : 0u) | (down[VK_MENU] ? 512u : 0u) | (down[VK_SHIFT] ? 1024u : 0u);
  for (unsigned key = 8; key < 255; ++key)
    if (down[key] && !before[key] && Valid(key)) pressed.set(key | modifiers);
  return pressed;
}
}
