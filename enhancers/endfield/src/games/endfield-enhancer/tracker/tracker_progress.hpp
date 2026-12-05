#pragma once

#include "./tracker_model.hpp"

namespace endfield::tracker {
struct Progress {
  int64_t reset = 0;
  bool eligible = false, complete = false, observed = false;
  double previous = 0, capacity = 0, spent = 0, goal = 0;
  int state = 7;
  bool full_seen = false, skipped = false;
  int64_t promoted_day = 0;
};

// All inputs come from a fresh account snapshot. Completion latches until its
// server reset, except a user changing the harvesting goal deliberately rechecks it.
inline int64_t ResetFor(const Row& row, const Snapshot& source) {
  if ((row.group == "events" || row.group == "echoes") && row.next_time > 0) return row.next_time;
  if (row.group == "battlepass") return source.battle_pass_end;
  return row.group == "weekly" ? source.weekly_reset : source.daily_reset;
}

inline bool InDeadlineWindow(const Row& row, const Snapshot& source, int weekly_days, int pass_days, int echoes_days = 1, int event_days = 0) {
  if (!IsWeeklyGroup(row.group) && row.group != "battlepass" && row.group != "events") return false;
  if (row.group == "battlepass" && (row.id == "level" || row.id == "repeat")) return false;
  const int days = row.group == "events" ? event_days : row.group == "echoes" ? echoes_days : row.group == "weekly" ? weekly_days : pass_days;
  const int64_t deadline = IsWeeklyGroup(row.group) ? ResetFor(row, source)
      : row.next_time > 0 ? row.next_time : source.battle_pass_end;
  return days > 0 && deadline > source.server_time && deadline-source.server_time <= static_cast<int64_t>(days)*86400;
}

inline bool FarmNeedsInteraction(const Row& row, bool replant = true) {
  return row.state == 4 || (row.state == 6 && replant);
}

inline bool FarmDailyDue(const Row& row, int64_t reset, bool replant = true) {
  if (row.state == 6 && !replant) return false;
  return FarmNeedsInteraction(row, replant) || (row.next_time > 0 && row.next_time < reset);
}

inline void Observe(const Row& row, int64_t reset, int muck_goal, Progress* progress, bool shops_full_only = false, bool monitoring_full_only = false, bool farm_replant = true) {
  if (progress->reset != reset) *progress = Progress{.reset = reset};
  if (row.state == 7 || row.target <= 0) return;
  if (row.group == "harvesting" && progress->goal != muck_goal) {
    progress->complete = false;
    progress->goal = muck_goal;
  }
  if (row.group == "weekly" && row.id == "boosters") {
    progress->eligible |= row.current > 0;
    progress->complete = progress->eligible && row.current == 0;
  } else if (row.group == "battlepass") {
    progress->eligible = row.id != "level" && row.id != "repeat";
    progress->complete = row.state == 2 || row.state == 3;
  } else if (row.group == "gathering") {
    progress->eligible |= row.current >= row.target;
    progress->complete |= progress->eligible && row.current == 0;
  } else if (row.group == "recycling") {
    progress->eligible |= row.state == 4;
    progress->complete |= progress->eligible && progress->observed && progress->state == 4 && row.state == 5;
  } else if (row.group == "farms") {
    // Remember the first harvest through cultivation/planting and watering.
    // Later crops do not reopen a completed server day.
    if (progress->observed && progress->state == 4 && progress->previous == 0 && row.state != 4)
      progress->spent = 1;
    const bool was_actionable = progress->state == 4 || progress->state == 6;
    progress->complete |= progress->observed && was_actionable && !FarmNeedsInteraction(row, farm_replant)
        && (progress->spent > 0 || progress->state == 6 || !FarmDailyDue(row, reset, farm_replant));
    progress->eligible = progress->complete || FarmDailyDue(row, reset, farm_replant);
    progress->previous = row.order;
  } else if (row.group == "monitoring") {
    // current includes accepted missions; accepting is not completion.
    // refill is the number currently available to accept.
    progress->full_seen |= row.refill >= row.target;
    progress->eligible = monitoring_full_only ? progress->full_seen : (progress->eligible || row.current > 0);
    progress->complete |= progress->eligible && row.current == 0;
  } else if (row.group == "cabins") {
    progress->eligible = true;
    // A drop in uncollected output proves a collection; an empty cabin at
    // startup does not. Keep the once-daily result after production resumes.
    progress->complete |= progress->observed && row.current < progress->previous;
    progress->previous = row.current;
  } else if (row.group == "growth") {
    const bool due = row.state == 4 || row.state == 6 || (row.next_time > 0 && row.next_time < reset);
    // Complete after the first harvest and replant, even if another crop
    // becomes ready today. Keep that result until the server reset.
    progress->complete |= progress->observed && (progress->state == 4 || progress->state == 6)
        && row.state == 5;
    progress->eligible = progress->complete || due;
  } else if (row.group == "reception") {
    progress->eligible = true;
    // An exchange underway satisfies today's visit; retain its countdown.
    // Settling a ready exchange also satisfies the day.
    progress->complete |= row.state == 5 || (progress->observed && progress->state == 4 && row.state != 4);
  } else {
    progress->eligible = true;
    if (row.group == "resources") progress->complete |= row.current < 80;
    else if (row.group == "settlements") {
      // Low funds carried over from yesterday are only a baseline. Require
      // a new observed spend in this reset period, with unchanged capacity.
      if (progress->observed && progress->capacity == row.target && row.current < progress->previous) {
        progress->spent += progress->previous - row.current;
        progress->complete |= row.current / row.target < .1;
      }
      progress->previous = row.current;
      progress->capacity = row.target;
    }
    else if (row.group == "shops") {
      progress->full_seen |= row.current >= row.target;
      progress->eligible = !shops_full_only || progress->full_seen;
      if (progress->observed && progress->capacity == row.target)
        progress->spent += std::max(0., progress->previous - row.current);
      // A depleted balance can predate tracker startup. Reserving room for
      // the next live refill is also sufficient; do not require witnessed buys.
      // Headroom alone is not latched: the server may apply its daily refill
      // after the reset clock advances. Observed purchases remain day-scoped.
      progress->complete = row.current == 0 || (row.refill > 0
          && (progress->spent >= row.refill || row.target - row.current >= row.refill));
      progress->previous = row.current;
      progress->capacity = row.target;
    } else if (row.group == "credits" || row.group == "daily") progress->complete = row.state == 2;
    else if (row.group == "harvesting") progress->complete = row.current >= muck_goal;
    else if (row.group == "swordmancy") {
      // Only successful battle notifications count. Accumulate their session
      // counter into the saved daily total; a restarted listener begins at zero.
      if (row.current < progress->previous) progress->previous = 0;
      progress->spent = std::min(row.target, progress->spent + std::max(0., row.current - progress->previous));
      progress->previous = row.current;
      progress->complete = progress->spent >= row.target;
    }
    else if (row.group == "depots") {
      if (row.id == "jobs") progress->complete = row.current >= row.target && (row.state == 3 || row.state == 2);
      else progress->complete |= row.state == 3 || row.state == 2;
    }
    // Server-owned daily/weekly totals can arrive after the clock rollover.
    // Always follow their latest value instead of latching the old value.
    else progress->complete = row.current >= row.target;
  }
  if (progress->skipped) { progress->eligible = true; progress->complete = true; }
  progress->state = row.state;
  progress->observed = true;
}
}
