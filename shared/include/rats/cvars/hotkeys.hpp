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

// Games can opt into a non-blocking notice when a shortcut has other owners.
// The host supplies its own action IDs (-1 is a valid whole-UI action).
struct Capture {
  bool warn_only = false;
  int id = -2, frame = 0, warning_id = -2;
  uint32_t pending = 0;
  std::vector<std::string> owners;

  bool Active() const { return id != -2; }
  void Cancel() {
    id = warning_id = -2;
    frame = pending = 0;
    owners.clear();
  }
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
    if (!owners.empty() && !warn_only) {
      pending = chord;
      return;
    }
    save(id, chord);
    if (!owners.empty()) warning_id = id;
    id = -2;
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

// Rebuild on settings changes. Poll each bound key once, even when multiple
// actions use it or it has different bindings with and without modifiers.
class Shortcuts {
  std::vector<uint32_t> keys;
  Presses bound;
public:
  void Add(uint32_t chord, bool allow_mouse = false) {
    if (!chord || !Valid(chord, allow_mouse) || bound[chord]) return;
    const auto key = chord & 255u;
    if (std::find(keys.begin(), keys.end(), key) == keys.end()) keys.push_back(key);
    bound.set(chord);
  }

  template<class Runtime>
  Presses Pressed(Runtime* runtime) const {
    Presses pressed;
    uint32_t modifiers = 0;
    bool sampled = false;
    for (const auto key : keys) {
      if (!runtime->is_key_pressed(key)) continue;
      if (!sampled) {
        if (runtime->is_key_down(VK_LWIN) || runtime->is_key_down(VK_RWIN)) return pressed;
        modifiers = Modifiers(runtime);
        sampled = true;
      }
      if (bound[key | modifiers]) {
        pressed.set(key | modifiers);
      } else if (bound[key]) {
        // A plain binding tolerates extra modifiers unless a shortcut
        // reserves a subset of the held modifiers (as in Endfield).
        auto subset = modifiers;
        while (subset && !bound[key | subset]) subset = (subset - 1) & modifiers;
        if (!subset) pressed.set(key);
      }
    }
    return pressed;
  }
};
}
