#pragma once

#include <cstdint>
#include <span>
#include <string_view>

namespace endfield::puzzle_phase_transition {
struct MethodRange {
  uintptr_t begin = 0, end = 0;
  bool ContainsReturn(uintptr_t address) const {
    return begin != 0 && address > begin && address <= end;
  }
};

inline bool IsPuzzlePhaseTransition(int id, std::u16string_view uid, unsigned stage,
                                    MethodRange interrupt, MethodRange state_change,
                                    std::span<void* const> stack) {
  if (id != 10 || uid != u"f4334871" || stage != 0) return false;
  bool found_interrupt = false, found_state = false;
  for (const auto frame : stack) {
    found_interrupt |= interrupt.ContainsReturn(reinterpret_cast<uintptr_t>(frame));
    found_state |= state_change.ContainsReturn(reinterpret_cast<uintptr_t>(frame));
  }
  return found_interrupt && found_state;
}
}  // namespace endfield::puzzle_phase_transition
