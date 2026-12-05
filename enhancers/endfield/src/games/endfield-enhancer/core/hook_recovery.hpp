#pragma once

#include <atomic>
#include <string_view>
#include "../camera/camera.hpp"
#include "../camera/puzzle_phase_transition.hpp"
#include "../ui/ui_visibility.hpp"
#include "../world/uncensor.hpp"
#include "../world/shared_facility_combat.hpp"

namespace endfield::hook_recovery {
inline std::atomic_bool requested = false;

inline bool Available() {
  return ui_visibility::allocation_failed.load() || camera::allocation_failed.load()
      || puzzle_phase_transition::allocation_failed.load() || uncensor::allocation_failed.load()
      || shared_facilities::combat::allocation_failed.load();
}

// Render-thread action only. Allocation failures have already been rolled back.
// Clear only their install latches; every normal resolver/ownership check runs
// again. Contract mismatches, script errors and failed detach remain untouched.
inline void Retry() {
  using compatibility::Feature;
  const auto retry = [](Feature feature, std::atomic_bool* pending) {
    if (!pending->exchange(false)) return false;
    const std::lock_guard lock(compatibility::mutex);
    const auto index = static_cast<size_t>(feature);
    auto& result = compatibility::results[index];
    // Do not override a later, unrelated refusal even if an old retry flag exists.
    if (compatibility::revoked[index].load()
        && (result.stage != compatibility::Stage::Failed || std::string_view(result.reason) != "Feature installation failed")) return false;
    compatibility::revoked[index].store(false, std::memory_order_release);
    result = {compatibility::Stage::Validated, "Ready to initialize"};
    return true;
  };
  if (retry(Feature::LuaBridge, &ui_visibility::allocation_failed)) {
    ui_visibility::unavailable.store(false);
  }
  if (retry(Feature::Camera, &camera::allocation_failed)) {
    camera::unavailable = false;
  }
  if (retry(Feature::PuzzlePhaseTransition, &puzzle_phase_transition::allocation_failed)) {
    puzzle_phase_transition::unavailable = false;
  }
  if (retry(Feature::Uncensor, &uncensor::allocation_failed)) {
    uncensor::unavailable = false;
  }
  if (retry(Feature::FacilityCombat, &shared_facilities::combat::allocation_failed)) {
    shared_facilities::combat::failed = false;
  }
}
}
