#include "../../camera/puzzle_phase_transition_match.hpp"
#include <array>
#include <cassert>

int main() {
  using namespace endfield::puzzle_phase_transition;
  const MethodRange interrupt{0x1000, 0x1200}, state{0x3000, 0x3100};
  std::array<void*, 3> frames{reinterpret_cast<void*>(0x1100), reinterpret_cast<void*>(0x3050), nullptr};
  assert(IsPuzzlePhaseTransition(10, u"f4334871", 0, interrupt, state, frames));
  assert(!IsPuzzlePhaseTransition(11, u"f4334871", 0, interrupt, state, frames));
  assert(!IsPuzzlePhaseTransition(10, u"unrelated", 0, interrupt, state, frames));
  for (unsigned stage = 1; stage < 4; ++stage)
    assert(!IsPuzzlePhaseTransition(10, u"f4334871", stage, interrupt, state, frames));
  frames[1] = reinterpret_cast<void*>(0x3101);
  assert(!IsPuzzlePhaseTransition(10, u"f4334871", 0, interrupt, state, frames));
  assert(!interrupt.ContainsReturn(0x1000));
  assert(interrupt.ContainsReturn(0x1200));
  assert(!MethodRange{}.ContainsReturn(1));
  // Module relocation changes no classification when resolved ranges move too.
  frames = {reinterpret_cast<void*>(0x51100), reinterpret_cast<void*>(0x53050), nullptr};
  assert(IsPuzzlePhaseTransition(10, u"f4334871", 0, {0x51000, 0x51200}, {0x53000, 0x53100}, frames));
}
