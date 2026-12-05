#include <atomic>
#include <cassert>
#include <iostream>
#include "../../ui/world_freeze.hpp"
namespace endfield::camera::detail::freecam {
std::atomic_bool requested{false}, active{false};
}
int main() {
  namespace freeze = endfield::world_freeze;
  namespace camera = endfield::camera::detail::freecam;
  freeze::ToggleWithFreecam();
  assert(camera::requested && freeze::pending_freecam && !freeze::requested);
  freeze::EnforceFreecam();
  assert(freeze::pending_freecam && !freeze::requested); // Startup does not freeze gameplay early.
  camera::active = true;
  freeze::EnforceFreecam();
  assert(!freeze::pending_freecam && freeze::requested);
  freeze::live = true;
  freeze::ToggleWithFreecam();
  assert(!camera::requested && !freeze::requested && freeze::status == 4);
  assert(freeze::live); // Native cleanup owns acknowledgement.
  freeze::live = false;
  camera::active = false;
  freeze::ToggleWithFreecam();
  freeze::ToggleWithFreecam();
  assert(!camera::requested && !freeze::pending_freecam);
  freeze::EnforceFreecam();
  assert(!freeze::requested);
  freeze::ToggleWithFreecam();
  camera::requested = false; // Rejected startup or normal exit shortcut.
  freeze::EnforceFreecam();
  assert(!freeze::pending_freecam && !freeze::requested);
  freeze::ToggleWithFreecam();
  freeze::EnforceFreecam(false); // Camera/bridge unavailable.
  assert(!freeze::pending_freecam && !freeze::requested);
  camera::active = true;
  camera::requested = true;
  freeze::ToggleWithFreecam(); // Existing ordinary freecam: add freeze.
  freeze::EnforceFreecam();
  assert(camera::requested && freeze::requested);
  camera::active = false; // Lost gameplay context.
  freeze::EnforceFreecam();
  assert(!freeze::requested);
  std::cout << "Passed combined freecam/freeze startup, toggle, rejection and cleanup requests\n";
}
