// SPDX-License-Identifier: MIT
#pragma once
#include <array>
#include <cstdint>
namespace rats::cvars::hotkeys {
// Low byte: virtual key. Modifier bits: Ctrl, Alt, Shift.
inline bool Valid(uint32_t chord) {
  const auto key=chord&255;
  return !chord || (!(chord&~0x7FFu) && key>=8 && key<255 && key!=16 && key!=17 && key!=18
      && key!=91 && key!=92 && (key<160 || key>165));
}
inline uint32_t Chord(unsigned key,const std::array<bool,256>& down) {
  return key|(down[17]?256u:0u)|(down[18]?512u:0u)|(down[16]?1024u:0u);
}
inline bool Pressed(uint32_t chord,const std::array<bool,256>& down,const std::array<bool,256>& before) {
  return chord && Valid(chord) && down[chord&255] && !before[chord&255] && Chord(chord&255,down)==chord;
}
}
