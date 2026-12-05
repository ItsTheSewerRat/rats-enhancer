#include <cassert>
#include "../../camera/camera_transition.hpp"

using endfield::camera::PerspectiveTransition;

int main() {
  endfield::camera::HeadVisibility head;
  assert(!head.Update(true, 2.f, .03f)); // Third-person endpoint remains visible.
  assert(!head.Update(true, .4f, .03f));
  assert(head.Update(true, .27f, .03f)); // Hide before the camera enters the head.
  assert(head.Update(true, .30f, .03f)); // Small movement cannot chatter.
  assert(!head.Update(true, .34f, .03f)); // Restore once the camera is clear.
  assert(head.Update(true, 0.f, .03f)); // Instant first-person entry.
  assert(!head.Update(false, 0.f, .03f)); // Disable clears retained state.
  assert(head.Update(true, .4f, .2f)); // Near plane contributes to clearance.

  // Both toggle paths reach exact endpoints, independently of frame rate.
  for (int fps : {30, 60, 144}) {
    PerspectiveTransition flight;
    double now = 1.;
    assert(flight.Update(false, true, now) == 0.f);
    float previous = 0.f;
    for (int i = 0; i < fps; ++i) {
      now += 1. / fps;
      const float value = flight.Update(true, true, now);
      assert(value >= previous && value <= 1.f);
      previous = value;
    }
    assert(previous == 1.f);
    for (int i = 0; i < fps; ++i) {
      now += 1. / fps;
      const float value = flight.Update(false, true, now);
      assert(value <= previous && value >= 0.f);
      previous = value;
    }
    assert(previous == 0.f);
  }
  PerspectiveTransition flight;
  flight.Update(false, true, 1.);
  flight.Update(true, true, 1.1);
  const float halfway = flight.Update(true, true, 1.2);
  assert(std::abs(halfway - .5f) < .0001f);
  // A reversal starts at the current point, including repeated calls in a frame.
  assert(flight.Update(false, true, 1.2) == halfway);
  assert(flight.Update(false, true, 1.21) < halfway);
  assert(flight.Update(true, false, 1.22) == 1.f);
  assert(flight.Update(false, false, 1.23) == 0.f);
  // A replacement character's missing head must not restart completed first person.
  flight.Update(true, false, 2.);
  assert(flight.Update(true, true, 2.01, false) == 0.f);
  assert(flight.progress == 1.f);
  assert(flight.Update(true, true, 2.02, false) == 0.f);
  assert(flight.Update(true, true, 2.03) == 1.f);
  // A swap during entry preserves progress, without accumulating time in the gap.
  flight = {};
  flight.Update(true, true, 3.);
  flight.Update(true, true, 3.1);
  const float before_swap = flight.progress;
  flight.Update(true, true, 5., false);
  assert(flight.progress == before_swap);
  flight.Update(true, true, 5.01);
  assert(flight.progress > before_swap && flight.progress < before_swap + .03f);
  // Turning first person off while the target is missing cancels the retained entry.
  flight.Update(false, true, 5.02, false);
  assert(flight.progress == 0.f && !flight.entry.captured);
  assert(flight.Update(true, true, 5.02) == 0.f);
  flight = {};
  assert(flight.Update(true, true, 100.) == 0.f);
  assert(flight.Update(true, true, 200.) < .2f); // No post-pause jump to the head.

  // Conversation/controller gaps must not create another third-to-first flight.
  flight.Update(true, false, 201.);
  flight.Suspend();
  flight.Suspend();
  assert(flight.Update(true, true, 210.) == 1.f);
  assert(flight.entry.captured && flight.entry.Pending(1.f) == 0.f);
  // A handoff during entry finishes the requested perspective immediately.
  flight = {};
  flight.Update(true, true, 211.);
  flight.Update(true, true, 211.1);
  flight.Suspend();
  assert(flight.Update(true, true, 212.) == 1.f);
  // Combat suppression / an explicit toggle still animates in either direction.
  assert(flight.Update(false, true, 212.1) > 0.f);
  assert(flight.progress < 1.f);
  flight.Suspend();
  assert(flight.Update(false, true, 213.) == 0.f);
  assert(flight.Update(true, true, 213.1) > 0.f);
  assert(flight.progress < 1.f);
}
