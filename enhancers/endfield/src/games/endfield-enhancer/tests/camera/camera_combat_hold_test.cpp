#include <cassert>
#include "../../camera/camera_transition.hpp"

int main() {
  endfield::camera::CombatCameraHold hold;
  assert(!hold.Attack(false, true)); // Enter a tool without attacking.
  assert(!hold.Attack(true, true)); // Throw/spray is not a combat attack.
  assert(!hold.Attack(true, false)); // Finish the throw after its UI closes.
  assert(!hold.Attack(false, false));
  assert(hold.Attack(true, false)); // The next ordinary attack still switches.
  assert(!hold.Update(true, false, 2.f, 1.));
  assert(hold.Update(true, true, 2.f, 2.));
  assert(hold.Update(true, false, 2.f, 3.));
  assert(hold.Update(true, false, 2.f, 4.99));
  assert(!hold.Update(true, false, 2.f, 5.));
  // Another attack/fight during the wait starts a fresh delay when it ends.
  assert(hold.Update(true, true, 2.f, 6.));
  assert(hold.Update(true, false, 2.f, 7.));
  assert(hold.Update(true, true, 2.f, 8.));
  assert(hold.Update(true, false, 2.f, 9.));
  assert(hold.Update(true, false, 2.f, 10.));
  assert(!hold.Update(true, false, 2.f, 11.));
  // Zero delay retains the existing behavior; disabling cancels pending waits.
  assert(hold.Update(true, true, 0.f, 12.));
  assert(!hold.Update(true, false, 0.f, 12.1));
  assert(hold.Update(true, true, 30.f, 13.));
  assert(!hold.Update(false, false, 30.f, 14.));
  assert(!hold.Update(true, false, 30.f, 15.));
  // Changing the delay takes effect on the pending return too.
  assert(hold.Update(true, true, 30.f, 16.));
  assert(hold.Update(true, false, 30.f, 17.));
  assert(!hold.Update(true, false, 0.f, 17.));
}
