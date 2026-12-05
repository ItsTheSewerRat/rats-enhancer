#pragma once

namespace endfield::tracker {
struct GlobalPreference { bool tracking = true, hide = false, details = false; };
struct CategoryPreference { bool enabled = true, count = true, hide_complete = true; int details = 0; };
// 1 hidden, 2 excluded from completion, 4 details on, 8 details off.
struct Preference { int flags = 0; };
inline void SetPreferenceFlag(Preference* item, int mask, bool set) {
  item->flags = set ? item->flags | mask : item->flags & ~mask;
}
inline bool IsTracked(const GlobalPreference& global, const CategoryPreference& category, const Preference& item) {
  // Global/category tracking values are bulk-edit defaults, never parent gates.
  return !(item.flags & 2);
}
inline bool IsHidden(const GlobalPreference& global, const CategoryPreference& category, const Preference& item) {
  // Parent values are bulk defaults; an individual override always wins.
  return (item.flags & 1) != 0;
}
inline void SetDetails(bool value, Preference* item) {
  item->flags = (item->flags & ~12) | (value ? 4 : 8);
}
inline bool ShowDetails(const CategoryPreference& category, const Preference& item) {
  if (item.flags & 8) return false;
  if (item.flags & 4) return true;
  return category.details != 0;
}
// Weekly/pass expansion is a category policy; legacy item detail flags must
// not turn a collapsed mission list into an always-expanded list.
inline bool ShowMissionDetails(const CategoryPreference& category, bool expand_near_deadline, bool near_deadline) {
  return ShowDetails(category,{}) || (expand_near_deadline && near_deadline);
}

}
