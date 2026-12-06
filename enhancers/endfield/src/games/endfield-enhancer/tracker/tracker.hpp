#pragma once

#include "../ui/localization/localization.hpp"

#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <tuple>
#include <renodx/src/utils/icons.hpp>
#include "./tracker_progress.hpp"
#include "./tracker_performance.hpp"
#include "./tracker_preferences.hpp"
#include "./tracker_format.hpp"
#include "./tracker_script.hpp"
#include "./tracker_hud_script.hpp"
#include "./tracker_hud_transport.hpp"
#include "../ui/ui_auto_hide.hpp"
#include "../core/performance_capture.hpp"
#include "../compatibility/compatibility.hpp"

namespace endfield::tracker {
inline float enabled = 0.f;
inline std::atomic_bool requested = false;
inline std::atomic_bool reset_only = false, hud_asleep = false;
inline bool track_in_background = false, pause_when_done = false;
inline std::mutex snapshot_mutex;
inline std::shared_ptr<const Snapshot> snapshot = std::make_shared<Snapshot>();
inline std::string diagnostic = "Waiting for the Lua bridge to start.";
inline bool filter_regions = true;
inline ui_auto_hide::Settings auto_hide_settings;
inline int category = 0;
inline int muck_goal = 1;
inline bool shops_full_only = false;
inline bool farm_replant = true;
inline bool monitoring_full_only = false;
inline bool archery_menu = false;
inline bool compact_mode = false, activity_effects = true, keep_updated_first = true;
inline int weekly_daily_days = 1, pass_daily_days = 1, echoes_daily_days = 1, event_daily_days = 0;
inline bool weekly_deadline_details = true, pass_deadline_details = true;
inline float opacity = .85f, scale = 1.f, background_fade = 100.f;
inline std::string hud_command, hud_action;
inline std::optional<HudPacket> hud_packet;
inline GlobalPreference global_preferences;
inline std::array<CategoryPreference, kGroups.size()> category_preferences;
inline std::map<std::string, Progress> progress;
inline std::string progress_account;
inline std::array<performance::Counter, kGroups.size()> provider_timing;

inline std::map<std::string, Preference> preferences;
inline std::map<std::string, Preference> region_preferences;
inline constexpr const char* kConfig = "EndfieldTracker";

inline void Suspend() {
  requested.store(false, std::memory_order_release);
  reset_only.store(false);
  hud_asleep.store(false);
  const std::lock_guard lock(snapshot_mutex);
  hud_command.clear();
  hud_packet.reset();
  hud_action.clear();
  if (!snapshot->account.empty() || !snapshot->rows.empty()) snapshot = std::make_shared<Snapshot>();
  diagnostic = compatibility::Read(compatibility::Feature::Tracker).reason;
}

inline void Publish(const std::string& payload, std::string error = {}) {
  const performance::Measure timing(performance::Job::Publish);
  auto next = std::make_shared<Snapshot>();
  if (error.empty()) {
    if (payload.empty()) error = "Game data is not available in the Lua environment yet.";
    else Parse(payload, GetTickCount64(), next.get(), &error);
  }
  if (error.empty()) compatibility::Activated(compatibility::Feature::Tracker, true);
  else compatibility::Set(compatibility::Feature::Tracker, compatibility::Stage::Waiting, "Waiting for game data");
  for (const auto& [group, ms] : next->provider_ms) {
    const auto index = std::find(kGroups.begin(), kGroups.end(), group) - kGroups.begin();
    if (index < kGroups.size()) {
      provider_timing[index].Add(static_cast<uint64_t>(ms * 1000));
      static_assert(kGroups.size() <= performance_capture::providers.size());
      if (performance_capture::active.load(std::memory_order_relaxed))
        performance_capture::providers[index].Add(static_cast<uint64_t>(ms * 1000));
    }
  }
  const std::lock_guard lock(snapshot_mutex);
  for (const auto& [group, detail] : next->error_details) {
    const auto previous = snapshot->error_details.find(group);
    if (previous == snapshot->error_details.end() || previous->second != detail)
      reshade::log::message(reshade::log::level::warning,
          ("Endfield tracker: " + group + ": " + detail).c_str());
  }
  if (diagnostic != error) {
    diagnostic = std::move(error);
    reshade::log::message(reshade::log::level::info,
        ("Endfield tracker: " + (diagnostic.empty() ? "receiving game snapshots" : diagnostic)).c_str());
  }
  snapshot = std::move(next);  // Empty/invalid payload clears the previous account immediately.
}

inline void LoadPreferences() {
  static bool loaded = false;
  if (loaded) return;
  loaded = true;
  ui_auto_hide::Load(&auto_hide_settings, kConfig);
  reshade::get_config_value(nullptr,kConfig,"TrackInBackground",track_in_background);
  reshade::get_config_value(nullptr,kConfig,"PauseWhenDone",pause_when_done);
  reshade::get_config_value(nullptr, kConfig, "ElasticFullOnly", shops_full_only);
  reshade::get_config_value(nullptr, kConfig, "FarmReplantDaily", farm_replant);
  reshade::get_config_value(nullptr, kConfig, "MonitoringFullOnly", monitoring_full_only);
  reshade::get_config_value(nullptr, kConfig, "ArcheryMenu", archery_menu);
  reshade::get_config_value(nullptr, kConfig, "CompactMode", compact_mode);
  reshade::get_config_value(nullptr, kConfig, "ActivityEffects", activity_effects);
  reshade::get_config_value(nullptr, kConfig, "KeepUpdatedFirst", keep_updated_first);
  reshade::get_config_value(nullptr, kConfig, "WeeklyDailyDays", weekly_daily_days);
  reshade::get_config_value(nullptr, kConfig, "PassDailyDays", pass_daily_days);
  reshade::get_config_value(nullptr, kConfig, "WeeklyDeadlineDetails", weekly_deadline_details);
  reshade::get_config_value(nullptr, kConfig, "PassDeadlineDetails", pass_deadline_details);
  reshade::get_config_value(nullptr, kConfig, "EchoesDailyDays", echoes_daily_days);
  reshade::get_config_value(nullptr, kConfig, "EventDailyDays", event_daily_days);
  event_daily_days=std::clamp(event_daily_days,0,60);
  echoes_daily_days=std::clamp(echoes_daily_days,0,60);
  weekly_daily_days=std::clamp(weekly_daily_days,0,7);
  pass_daily_days=std::clamp(pass_daily_days,0,60);
  reshade::get_config_value(nullptr, kConfig, "FilterRegions", filter_regions);
  reshade::get_config_value(nullptr, kConfig, "Category", category);
  reshade::get_config_value(nullptr, kConfig, "MuckGoal", muck_goal);
  muck_goal = std::clamp(muck_goal, 1, 1000000);
  reshade::get_config_value(nullptr, kConfig, "Opacity", opacity);
  reshade::get_config_value(nullptr, kConfig, "BackgroundFadeWidth", background_fade);
  reshade::get_config_value(nullptr, kConfig, "Scale", scale);
  reshade::get_config_value(nullptr, kConfig, "TrackingMaster", global_preferences.tracking);
  global_preferences.hide = false; // The Activity Record switch owns global visibility.
  reshade::get_config_value(nullptr, kConfig, "DetailsDefault", global_preferences.details);
  for (size_t i = 0; i < kGroups.size(); ++i) {
    auto& preference = category_preferences[i];
    preference.details = global_preferences.details ? 1 : 0;
    preference.count = std::string_view(kGroups[i]) != "battlepass";
    reshade::get_config_value(nullptr, kConfig, (std::string(kGroups[i]) + "_enabled").c_str(), preference.enabled);
    reshade::get_config_value(nullptr, kConfig, (std::string(kGroups[i]) + "_count").c_str(), preference.count);
    reshade::get_config_value(nullptr, kConfig, (std::string(kGroups[i]) + "_hide_complete").c_str(), preference.hide_complete);
    bool old_details = false;
    if (reshade::get_config_value(nullptr, kConfig, (std::string(kGroups[i]) + "_details").c_str(), old_details) && old_details) preference.details = 1;
    reshade::get_config_value(nullptr, kConfig, (std::string(kGroups[i]) + "_detail_mode").c_str(), preference.details);
    preference.details = preference.details < 0 ? (global_preferences.details ? 1 : 0) : std::min(preference.details, 1);
    if (std::string_view(kGroups[i])=="battlepass") {
      // Older builds inherited this from global details without offering a
      // category checkbox. Mission expansion now requires explicit opt-in.
      preference.details=0;
      reshade::get_config_value(nullptr,kConfig,"battlepass_mission_detail_mode",preference.details);
    }
  }
  category = std::clamp(category, 0, static_cast<int>(kGroups.size()));
  background_fade = std::isfinite(background_fade) ? std::clamp(background_fade, 0.f, 100.f) : 100.f;
  opacity = std::isfinite(opacity) ? std::clamp(opacity, .2f, 1.f) : .85f;
  scale = std::isfinite(scale) ? std::clamp(scale, .7f, 1.6f) : 1.f;
}

inline std::string PreferenceKey(const Row& row) {
  std::string key = row.group + "_";
  for (unsigned char c : row.id) {
    key += "0123456789abcdef"[c >> 4];
    key += "0123456789abcdef"[c & 15];
  }
  return key;
}

// Region preferences are bulk defaults; individual overrides remain independent.
inline Preference& RegionPreference(const Row& row) {
  const auto key = PreferenceKey(Row{.group=row.group, .id="region:" + row.region});
  auto [entry, added] = region_preferences.try_emplace(key);
  if (added) {
    const size_t group=std::find(kGroups.begin(),kGroups.end(),row.group)-kGroups.begin();
    entry->second.flags = (category_preferences[group].count ? 0 : 2) | (category_preferences[group].enabled ? 0 : 1);
    bool legacy = true;
    if (reshade::get_config_value(nullptr, kConfig, key.c_str(), legacy) && !legacy) entry->second.flags=3;
    reshade::get_config_value(nullptr, kConfig, (key + "_flags").c_str(), entry->second.flags);
  }
  return entry->second;
}

inline Preference EffectivePreference(const Row& row) {
  const auto found = preferences.find(PreferenceKey(row));
  return found != preferences.end() ? found->second : Preference{};
}

// The same bulk operation serves global, category, and regional controls.
inline void SetSelection(const Snapshot& source, int mask, bool set, std::string_view group = {}, std::string_view region = {}) {
  if (region.empty()) {
    for (size_t i=0; i<kGroups.size(); ++i) {
      if (!group.empty() && group != kGroups[i]) continue;
      if (mask == 2) category_preferences[i].count = !set;
      else category_preferences[i].enabled = !set;
      reshade::set_config_value(nullptr, kConfig, (std::string(kGroups[i]) + (mask == 2 ? "_count" : "_enabled")).c_str(), !set);
    }
    if (group.empty() && mask == 2) {
      global_preferences.tracking = !set;
      reshade::set_config_value(nullptr, kConfig, "TrackingMaster", !set);
    }
  }
  // Include known objectives and region defaults that are temporarily absent.
  if (region.empty()) {
    for (auto& [key, item] : preferences) {
      if (!group.empty() && !key.starts_with(std::string(group) + "_")) continue;
      SetPreferenceFlag(&item, mask, set);
      reshade::set_config_value(nullptr, kConfig, key.c_str(), item.flags);
    }
    for (auto& [key, item] : region_preferences) {
      if (!group.empty() && !key.starts_with(std::string(group) + "_")) continue;
      SetPreferenceFlag(&item, mask, set);
      reshade::set_config_value(nullptr, kConfig, (key + "_flags").c_str(), item.flags);
    }
  }
  for (const auto& row : source.rows) {
    if ((!group.empty() && row.group != group) || (!region.empty() && row.region != region)) continue;
    const auto key=PreferenceKey(row);
    auto& item=preferences[key];
    SetPreferenceFlag(&item,mask,set);
    reshade::set_config_value(nullptr,kConfig,key.c_str(),item.flags);
    if (!row.region.empty()) {
      auto& defaults=RegionPreference(row);
      SetPreferenceFlag(&defaults,mask,set);
      reshade::set_config_value(nullptr,kConfig,(PreferenceKey(Row{.group=row.group,.id="region:"+row.region})+"_flags").c_str(),defaults.flags);
    }
  }
}

inline void DrawRegionControls(const Snapshot& source, std::string_view group = {}) {
  std::set<std::string> regions;
  for (const auto& row : source.rows)
    if ((group.empty() || row.group == group) && !row.region.empty()) regions.insert(row.region);
  if (regions.empty() || !ImGui::BeginCombo(localization::Label("Regions").c_str(), localization::Translate(group.empty() ? "All Sections" : "This Section"))) return;
  bool all_tracked=true, all_hidden=true;
  for (const auto& row : source.rows) {
    if ((!group.empty() && row.group != group) || row.region.empty()) continue;
    const auto item=EffectivePreference(row);
    all_tracked &= !(item.flags&2); all_hidden &= (item.flags&1)!=0;
  }
  if (ImGui::Checkbox(localization::Label("Tracking All Regions").c_str(), &all_tracked))
    for (const auto& region : regions) SetSelection(source,2,!all_tracked,group,region);
  ImGui::SameLine();
  if (ImGui::Checkbox(localization::Label("Hide All Regions").c_str(), &all_hidden))
    for (const auto& region : regions) SetSelection(source,1,all_hidden,group,region);
  for (const auto& region : regions) {
    ImGui::PushID(region.c_str());
    ImGui::Separator();
    const auto name=source.regions.find(region);
    ImGui::TextUnformatted(name == source.regions.end() ? region.c_str() : name->second.c_str());
    bool tracked=true, hidden=true;
    for (const auto& row : source.rows) {
      if ((!group.empty() && row.group != group) || row.region != region) continue;
      const auto item=EffectivePreference(row);
      tracked &= !(item.flags&2); hidden &= (item.flags&1)!=0;
    }
    if (ImGui::Checkbox(localization::Label("Tracking").c_str(), &tracked)) SetSelection(source,2,!tracked,group,region);
    ImGui::SameLine();
    if (ImGui::Checkbox(localization::Label("Hide").c_str(), &hidden)) SetSelection(source,1,hidden,group,region);
    ImGui::PopID();
  }
  ImGui::EndCombo();
}

inline std::string ProgressKey(const Row& row) {
  uint64_t account_hash = 14695981039346656037ull;
  for (unsigned char c : progress_account) { account_hash ^= c; account_hash *= 1099511628211ull; }
  return std::to_string(account_hash) + "_" + PreferenceKey(row) + (row.group == "settlements" ? "_trade_v2" : row.group == "swordmancy" ? "_clears_v1" : "");
}

inline double DisplayCurrent(const Row& row) {
  if (row.group != "swordmancy") return row.current;
  const auto found = progress.find(PreferenceKey(row));
  return found == progress.end() ? 0 : found->second.spent;
}

inline void SaveProgress(const Row& row, const Progress& value) {
  std::ostringstream saved;
  saved.imbue(std::locale::classic());
  saved.precision(17);
  saved << value.reset << ' ' << value.eligible << ' ' << value.complete << ' ' << value.observed
        << ' ' << value.previous << ' ' << value.capacity << ' ' << value.spent << ' ' << value.goal << ' ' << value.state
        << ' ' << value.full_seen << ' ' << value.skipped << ' ' << value.promoted_day;
  reshade::set_config_value(nullptr, "EndfieldTrackerProgress", ProgressKey(row).c_str(), saved.str().c_str());
}

inline bool CanSkipToday(const Row& row) {
  return row.group == "shops" || (row.group == "reception" && row.state == 0 && row.current < row.target);
}

inline void SkipToday(const Row& row, const Snapshot& source, bool skip) {
  if ((row.group != "shops" && row.group != "reception") || (skip && !CanSkipToday(row))
      || source.account != progress_account || !Fresh(source, GetTickCount64())) return;
  auto& value = progress[PreferenceKey(row)];
  if (value.reset != source.daily_reset) value = Progress{.reset=source.daily_reset};
  if (!skip && value.skipped && row.group == "reception") value.complete = false;
  value.skipped = skip;
  Observe(row, source.daily_reset, muck_goal, &value, shops_full_only);
  SaveProgress(row, value);
}

// Called even with the HUD hidden, so observations do not depend on an open panel.
inline void UpdateProgress() {
  std::shared_ptr<const Snapshot> source;
  {
    const std::lock_guard lock(snapshot_mutex);
    source = snapshot;
  }
  static std::shared_ptr<const Snapshot> previous;
  if (source == previous || !Fresh(*source, GetTickCount64())) return;
  const performance::Measure timing(performance::Job::Progress);
  previous = source;
  if (progress_account != source->account) {
    progress.clear();
    progress_account = source->account;
  }
  for (const auto& row : source->rows) {
    const auto key = PreferenceKey(row);
    auto [preference, added] = preferences.try_emplace(key);
    if (added) {
      const size_t group=std::find(kGroups.begin(),kGroups.end(),row.group)-kGroups.begin();
      const int region_flags=row.region.empty() ? 0 : RegionPreference(row).flags;
      preference->second.flags=row.region.empty() ? ((category_preferences[group].count ? 0 : 2) | (category_preferences[group].enabled ? 0 : 1)) : region_flags;
      const bool saved_preference=reshade::get_config_value(nullptr, kConfig, key.c_str(), preference->second.flags);
      bool migrated = false;
      reshade::get_config_value(nullptr, kConfig, (key + "_separate_visibility").c_str(), migrated);
      if (!migrated) {
        if (saved_preference && (preference->second.flags & 2)) preference->second.flags |= 1;
        reshade::set_config_value(nullptr, kConfig, key.c_str(), preference->second.flags);
        reshade::set_config_value(nullptr, kConfig, (key + "_separate_visibility").c_str(), true);
      }
      bool hide_migrated=false;
      reshade::get_config_value(nullptr,kConfig,(key+"_bulk_hide").c_str(),hide_migrated);
      if (!hide_migrated) {
        if (!category_preferences[group].enabled) preference->second.flags |= 1;
        reshade::set_config_value(nullptr,kConfig,key.c_str(),preference->second.flags);
        reshade::set_config_value(nullptr,kConfig,(key+"_bulk_hide").c_str(),true);
      }
      bool bulk_migrated=false;
      reshade::get_config_value(nullptr,kConfig,(key+"_bulk_selection").c_str(),bulk_migrated);
      if (!bulk_migrated) {
        if (saved_preference) {
          preference->second.flags |= region_flags;
          if (!global_preferences.tracking || !category_preferences[group].count) preference->second.flags |= 2;
        }
        reshade::set_config_value(nullptr,kConfig,key.c_str(),preference->second.flags);
        reshade::set_config_value(nullptr,kConfig,(key+"_bulk_selection").c_str(),true);
      }
    }
    if (source->account.empty()) continue;
    // Old settlement completions had no evidence of a trade that day.
    const auto saved_key = ProgressKey(row);
    auto [entry, inserted] = progress.try_emplace(key);
    if (inserted) {
      char saved[512]{};
      size_t length = sizeof(saved);
      if (reshade::get_config_value(nullptr, "EndfieldTrackerProgress", saved_key.c_str(), saved, &length)) {
        std::istringstream input(saved);
        input.imbue(std::locale::classic());
        Progress restored;
        if (input >> restored.reset >> restored.eligible >> restored.complete >> restored.observed
            >> restored.previous >> restored.capacity >> restored.spent >> restored.goal >> restored.state
            && std::isfinite(restored.previous) && std::isfinite(restored.capacity)
            && std::isfinite(restored.spent) && restored.spent >= 0 && std::isfinite(restored.goal))
        {
          input >> restored.full_seen >> restored.skipped >> restored.promoted_day; // Optional fields from older saves.
          entry->second = restored;
          if (row.group == "swordmancy") entry->second.previous = 0; // Lua's session counter restarts with the game.
        }
      }
    }
    const auto old = entry->second;
    // Observation is independent of visibility and inclusion in totals.
    Observe(row, ResetFor(row, *source), muck_goal, &entry->second, shops_full_only, monitoring_full_only, farm_replant);
    if (InDeadlineWindow(row,*source,weekly_daily_days,pass_daily_days,echoes_daily_days,event_daily_days) && entry->second.eligible && !entry->second.complete)
      entry->second.promoted_day=source->daily_reset;
    const auto& value = entry->second;
    if (old.reset != value.reset || old.eligible != value.eligible || old.complete != value.complete
        || old.observed != value.observed || old.previous != value.previous || old.capacity != value.capacity
        || old.spent != value.spent || old.goal != value.goal || old.state != value.state
        || old.full_seen != value.full_seen || old.skipped != value.skipped || old.promoted_day != value.promoted_day) {
      SaveProgress(row, value);
    }
  }
}

inline bool IsPromoted(const Row& row, const Snapshot& source) {
  const auto found=progress.find(PreferenceKey(row));
  return InDeadlineWindow(row,source,weekly_daily_days,pass_daily_days,echoes_daily_days,event_daily_days) && found!=progress.end()
      && found->second.promoted_day==source.daily_reset;
}

inline bool CountsDaily(const Row& row, const Snapshot& source) {
  if (row.group=="events") return IsPromoted(row,source);
  if (IsWeeklyGroup(row.group) || row.group=="battlepass") return IsPromoted(row,source);
  const size_t group=std::find(kGroups.begin(),kGroups.end(),row.group)-kGroups.begin();
  return IsTracked(global_preferences,category_preferences[group],EffectivePreference(row));
}

struct CategoryStatus { int tracked = 0, due = 0, done = 0; bool complete = false, unknown = false; };
struct Summary {
  std::array<CategoryStatus, kGroups.size()> status{};
  std::array<int, 2> total{}, complete{};
};
inline Summary Summarize(const Snapshot& current) {
  Summary result;
  std::array<CategoryStatus,kGroups.size()> daily{};
  for (const auto& row : current.rows) {
    if (row.group=="battlepass" && (row.id=="level" || row.id=="repeat")) continue;
    const size_t group=std::find(kGroups.begin(),kGroups.end(),row.group)-kGroups.begin();
    const auto found=progress.find(PreferenceKey(row));
    const auto observe=[&](CategoryStatus* value) {
      ++value->tracked;
      value->unknown |= row.state==7 || row.target<=0;
      if (found!=progress.end() && found->second.reset==ResetFor(row,current) && found->second.eligible) {
        ++value->due;
        if (found->second.complete) ++value->done;
      }
    };
    if (IsTracked(global_preferences,category_preferences[group],EffectivePreference(row)) || IsPromoted(row,current)) observe(&result.status[group]);
    if (CountsDaily(row,current)) observe(&daily[group]);
  }
  for (size_t i=0;i<kGroups.size();++i) {
    auto& value=result.status[i];
    value.complete=value.due>0 && value.done==value.due && !value.unknown && !current.errors.contains(kGroups[i]);
    if (daily[i].due>0) {
      ++result.total[0];
      if (daily[i].done==daily[i].due && !daily[i].unknown && !current.errors.contains(kGroups[i])) ++result.complete[0];
    }
    if (IsWeeklyGroup(kGroups[i]) && value.due>0) {
      ++result.total[1];
      if (value.complete) ++result.complete[1];
    }
  }
  return result;
}

inline const char* FarmStatus(const Row& row) {
  if (row.order == 3) return "Auto-Watering";
  if (row.order == 1) return "Needs Water";
  if (row.state == 6) return row.order == 2 ? "Needs Cultivation" : "Needs Planting";
  return row.state == 4 ? "Harvestable" : row.state == 5 ? "Growing" : "Idle";
}

inline const char* DijiangStatus(const Row& row) {
  if (row.group == "reception") {
    return row.state == 4 ? "Collect exchange rewards" : row.state == 5 ? "Exchange in progress"
        : row.state == 1 ? "Ready to start exchange" : "Missing clues";
  }
  return row.state == 4 ? "Collectable" : row.state == 6 ? (row.group == "growth" ? "Needs Planting" : "Idle")
      : row.next_time > 0 ? (row.group == "growth" ? "Growing" : "Producing") : "Paused";
}

inline std::string CompletionLabel(const Row& row, const Snapshot& source) {
  if ((row.group == "events" || row.group == "battlepass") && !IsPromoted(row,source)) return "";
  const size_t group = std::find(kGroups.begin(), kGroups.end(), row.group) - kGroups.begin();
  if (!CountsDaily(row,source) && !IsTracked(global_preferences, category_preferences[group], EffectivePreference(row))) return "";
  const std::string period = IsWeeklyGroup(row.group) && !IsPromoted(row,source) ? "Weekly" : "Daily";
  const auto found = progress.find(PreferenceKey(row));
  if (row.state == 7 || found == progress.end() || found->second.reset != ResetFor(row, source)) return period + " Unknown";
  if (found->second.skipped) return period + " Skipped";
  if (!found->second.eligible) return "Not Due";
  if (found->second.complete) return period + " Done";
  return found->second.eligible ? period + " Pending" : "Not Due";
}

inline void DrawRows(bool configure) {
  UpdateProgress();
  std::shared_ptr<const Snapshot> source;
  std::string error;
  {
    const std::lock_guard lock(snapshot_mutex);
    source = snapshot;
    error = diagnostic;
  }
  const auto& current = *source;
  const auto now = GetTickCount64();
  if (!Fresh(current, now)) {
    ImGui::TextWrapped("%s", localization::Message(error.empty() ? "Game updates stopped or the server reset is pending." : error).c_str());
    return;
  }
  const int64_t server_now = current.server_time + (now - current.received) / 1000;
  for (const auto& timer : {std::pair{"Daily reset", current.daily_reset}, std::pair{"Weekly reset", current.weekly_reset},
                            std::pair{"Version", current.battle_pass_end}}) {
    if (timer.second == 0) { ImGui::TextDisabled(localization::Translate("%s: unavailable"), localization::Translate(timer.first)); continue; }
    const auto remaining = std::max<int64_t>(0, timer.second - server_now);
    if (std::string_view(timer.first) == "Daily reset")
      ImGui::Text(localization::Translate("%s: %02lldh %02lldm"), localization::Translate(timer.first), remaining / 3600, remaining / 60 % 60);
    else ImGui::Text(localization::Translate("%s: %lldd %02lld:%02lld:%02lld"), localization::Translate(timer.first), remaining / 86400,
                    remaining / 3600 % 24, remaining / 60 % 60, remaining % 60);
  }
  const auto summary = Summarize(current);
  const auto& status = summary.status;
  const auto& total = summary.total;
  const auto& complete = summary.complete;
  ImGui::Text(localization::Translate("Daily: %d / %d tracked activities complete"), complete[0], total[0]);
  ImGui::Text(localization::Translate("Weekly: %d / %d tracked activities complete"), complete[1], total[1]);
  if (current.account.empty()) ImGui::TextDisabled("%s", localization::Translate("Waiting for account identity to track completion"));
  if (configure && ImGui::CollapsingHeader(localization::Label("Completion Debug").c_str())) {
    static bool show_all = false;
    ImGui::Checkbox(localization::Label("Include incomplete and excluded categories").c_str(), &show_all);
    ImGui::SetItemTooltip("%s", localization::Translate("Include categories outside the completed daily total."));
    constexpr const char* rules[] = {
        "Final Daily Activity reward claimed; completed unclaimed missions count toward displayed points.", "Weekly routine reaches its target.",
        "Sanity was below 80 at least once this server day; completion stays until reset.",
        "Protocol Pass missions and claimable rewards count near their configured deadlines.",
        "Daily job goal reached and selected deliveries completed.",
        "Each selected settlement had an observed trade this server day leaving funds below 10%; completion clears at daily reset.",
        "Each region used one refill of allowance, is empty, or has room for the next refill.",
        "Stations observed ready this server day were collected (ready changed to cooldown).",
        "Nodes observed at full capacity this server day were fully collected.",
        "Complete once per day after harvesting and any required replanting.",
        "The game reports the daily credit reward claimed.",
        "Collect Muck to reach your goal.",
        "Clear the trial to reach the daily goal. Abandoning does not count.",
        "Earn all three stars in the highest unlocked Archery tier; lower tiers are included automatically.",
        "An output collection was observed in each selected manufacturing cabin this server day.",
        "A clue exchange is underway, its reward collection was observed, or missing clues were skipped today.",
        "Harvest and replant once per day. Later harvests do not reopen the daily.",
        "Monitoring becomes due with one available mission or all slots available, according to its setting. Complete all outstanding missions; accepting alone does not count.",
        "Complete the current daily world quest.",
        "Event timers and supported objectives; no inferred event-wide completion.",
        "Earn all three stars in each fight of the current cycle."};
    static_assert(std::size(rules) == kGroups.size());
    int shown = 0;
    for (const size_t group : kDisplayOrder) {
      if (IsWeeklyGroup(kGroups[group]) || group == 3) continue;
      const auto& state = status[group];
      const auto& settings = category_preferences[group];
      const bool counted = state.due > 0;
      if (!show_all && !(counted && state.complete)) continue;
      ++shown;
      ImGui::PushID(static_cast<int>(group));
      ImGui::Separator();
      ImGui::Text(localization::Translate("%s - %s"), localization::Translate(kGroupLabels[group]), localization::Translate(!counted ? "EXCLUDED" : state.complete ? "COMPLETE (+1 daily)" : "INCOMPLETE"));
      ImGui::SetItemTooltip("%s", localization::Translate(rules[group]));
      ImGui::Text(localization::Translate("Due items: %d; completed: %d"), state.due, state.done);
      if (settings.hide_complete && state.complete)
        ImGui::TextDisabled("%s", localization::Translate("Hidden on HUD"));
      if (state.unknown || current.errors.contains(kGroups[group])) ImGui::TextDisabled("%s", localization::Translate("Waiting for game data"));
      if (ImGui::TreeNode(localization::Label("Inspect item values").c_str())) {
        for (const auto& row : current.rows) {
          if (row.group != kGroups[group]) continue;
          const auto key = PreferenceKey(row);
          const auto found = progress.find(key);
          const bool tracked = IsTracked(global_preferences, settings, EffectivePreference(row));
          ImGui::TextWrapped("%s%s", localization::Message(row.name).c_str(), tracked ? "" : localization::Translate(" [excluded from total]"));
          ImGui::Text(localization::Translate("Current: %s / %s; game state: %d"), CompactNumber(DisplayCurrent(row)).c_str(),
                      CompactNumber(row.group == "harvesting" ? static_cast<double>(muck_goal) : row.target).c_str(), row.state);
          if (found == progress.end()) ImGui::TextDisabled("%s", localization::Translate("No saved observation yet."));
          else {
            const auto& value = found->second;
            const bool this_period = value.reset == current.daily_reset;
            ImGui::Text(localization::Translate("Due: %s; complete: %s; current reset: %s"), localization::Translate(value.eligible ? "yes" : "no"),
                        localization::Translate(value.complete ? "yes" : "no"), localization::Translate(this_period ? "yes" : "NO (excluded)"));
            ImGui::TextDisabled(localization::Translate("Saved reset: %lld; expected: %lld"), value.reset, current.daily_reset);
            if (row.group == "settlements")
              ImGui::Text(localization::Translate("Funds spent observed this day: %s; below 10%% now: %s"), CompactNumber(value.spent).c_str(), localization::Translate(row.current / row.target < .1 ? "yes" : "no"));
            if (row.group == "shops")
              ImGui::Text(localization::Translate("Observed allowance used: %s; refill: %s; free capacity: %s"), CompactNumber(value.spent).c_str(), CompactNumber(row.refill).c_str(), CompactNumber(row.target - row.current).c_str());
          }
        }
        ImGui::TreePop();
      }
      ImGui::PopID();
    }
    if (!shown) ImGui::TextDisabled("%s", localization::Translate("No counted daily categories are complete."));
  }

  for (const size_t group : kDisplayOrder) {
    if (category != 0 && category != static_cast<int>(group + 1)) continue;
    auto& settings = category_preferences[group];
    if (!configure && (!status[group].tracked
        || (settings.hide_complete && status[group].complete))) continue;
    ImGui::PushID(kGroups[group]);
    if (!ImGui::CollapsingHeader(localization::Label(kGroupLabels[group]).c_str())) {
      ImGui::PopID(); continue;
    }
    if (configure) {
      bool all_tracked=std::all_of(current.rows.begin(),current.rows.end(),[&](const Row& row) {
        return row.group != kGroups[group] || !(EffectivePreference(row).flags&2);
      });
      if (ImGui::Checkbox(localization::Label("Tracking").c_str(), &all_tracked)) SetSelection(current,2,!all_tracked,kGroups[group]);
      switch (group) {
        case 1: ImGui::SetItemTooltip("%s", localization::Translate("Includes Sanity Boosters expiring this week.")); break;
        case 2: ImGui::SetItemTooltip("%s", localization::Translate("Get Sanity below 80 once today.")); break;
        case 5: ImGui::SetItemTooltip("%s", localization::Translate("Trade today, leaving under one tenth of the funds.")); break;
        case 6: ImGui::SetItemTooltip("%s", localization::Translate("Use one refill or leave room for the next.")); break;
        case 8: ImGui::SetItemTooltip("%s", localization::Translate("Fully collect nodes seen at capacity.")); break;
        case 9: ImGui::SetItemTooltip("%s", localization::Translate("Includes manual work and harvests due before reset.")); break;
        case 12: ImGui::SetItemTooltip("%s", localization::Translate("Use all reward attempts. Free trials do not count.")); break;
        default: ImGui::SetItemTooltip("%s", localization::Translate("Include this section in completion totals.")); break;
      }
      ImGui::SameLine();
      bool hidden = std::all_of(current.rows.begin(), current.rows.end(), [&](const Row& row) {
        return row.group != kGroups[group] || (EffectivePreference(row).flags & 1);
      });
      if (ImGui::Checkbox(localization::Label("Hide").c_str(), &hidden)) SetSelection(current,1,hidden,kGroups[group]);
      ImGui::SameLine();
      if (ImGui::Checkbox(localization::Label("Hide When Complete").c_str(), &settings.hide_complete))
        reshade::set_config_value(nullptr, kConfig, (std::string(kGroups[group]) + "_hide_complete").c_str(), settings.hide_complete);
      bool detail = ShowDetails(settings, {});
      if ((group < 2 || group == 3 || group == 4 || group == 7 || group == 8 || group == 9 || std::string_view(kGroups[group]) == "events") && ImGui::Checkbox(localization::Label("Show Details").c_str(), &detail)) {
        settings.details = detail ? 1 : 0;
        reshade::set_config_value(nullptr, kConfig, (std::string(kGroups[group]) + (group==3 ? "_mission_detail_mode" : "_detail_mode")).c_str(), settings.details);
        for (auto& [key, item] : preferences) {
          if (!key.starts_with(std::string(kGroups[group]) + "_")) continue;
          SetDetails(detail, &item);
          reshade::set_config_value(nullptr, kConfig, key.c_str(), item.flags);
        }
      }
      if (std::string_view(kGroups[group]) == "archery") {
        int destination = archery_menu ? 1 : 0;
        const char* destinations[] = {localization::Translate("Map marker"), localization::Translate("Daily training menu")};
        if (ImGui::Combo(localization::Label("Click Destination").c_str(), &destination, destinations, 2)) {
          archery_menu = destination == 1;
          reshade::set_config_value(nullptr, kConfig, "ArcheryMenu", archery_menu);
        }
      }
      if (IsWeeklyGroup(kGroups[group]) || group == 3 || std::string_view(kGroups[group]) == "events") {
        const bool events = std::string_view(kGroups[group]) == "events";
        const bool echoes = std::string_view(kGroups[group]) == "echoes";
        int* days=events ? &event_daily_days : echoes ? &echoes_daily_days : group==1 ? &weekly_daily_days : &pass_daily_days;
        if (ImGui::SliderInt((echoes ? localization::Label("Daily Before Cycle End") : localization::Label("Daily Before Deadline")).c_str(),days,0,group==1?7:60))
          reshade::set_config_value(nullptr,kConfig,events ? "EventDailyDays" : echoes ? "EchoesDailyDays" : group==1 ? "WeeklyDailyDays" : "PassDailyDays",*days);
        ImGui::SetItemTooltip("%s", localization::Translate(echoes
            ? "Days before the current Echoes cycle ends to count unfinished fights as dailies. 0 disables."
            : "Days before reset to count unfinished entries as dailies. 0 disables."));
        if (!echoes && !events) {
          bool* details=group==1 ? &weekly_deadline_details : &pass_deadline_details;
          if (ImGui::Checkbox(localization::Label("Show Details Near Deadline").c_str(),details))
            reshade::set_config_value(nullptr,kConfig,group==1?"WeeklyDeadlineDetails":"PassDeadlineDetails",*details);
          ImGui::SetItemTooltip("%s", localization::Translate("Expand missing missions during the selected deadline window."));
        }
      }
      if (group == 9 && ImGui::Checkbox(localization::Label("Count Replanting as Daily").c_str(), &farm_replant)) {
        reshade::set_config_value(nullptr, kConfig, "FarmReplantDaily", farm_replant);
        reset_only.store(false);hud_asleep.store(false);
        Publish("", "Refreshing Eco-Farm tracking.");
      }
      if (group == 6 && ImGui::Checkbox(localization::Label("Daily Only at Allowance Cap").c_str(), &shops_full_only))
        reshade::set_config_value(nullptr, kConfig, "ElasticFullOnly", shops_full_only);
      if (std::string_view(kGroups[group]) == "monitoring") {
        int mode = monitoring_full_only ? 1 : 0;
        const char* modes[] = {localization::Translate("One mission available"), localization::Translate("All slots available")};
        if (ImGui::Combo(localization::Label("Counts as Daily").c_str(), &mode, modes, 2)) {
          monitoring_full_only = mode == 1;
          reshade::set_config_value(nullptr, kConfig, "MonitoringFullOnly", monitoring_full_only);
        }
      }
    }
    if (configure) DrawRegionControls(current,kGroups[group]);
    if (status[group].complete) ImGui::TextDisabled("%s", localization::Translate("Complete for this reset period"));
    else if (!status[group].due && status[group].tracked) ImGui::TextDisabled("%s", localization::Translate("No activity due yet"));
    if (current.errors.contains(kGroups[group])) {
      ImGui::TextDisabled("%s", localization::Translate("Waiting for game data"));
      if (configure && current.error_details.contains(kGroups[group])) ImGui::TextWrapped("%s", localization::Message(current.error_details.at(kGroups[group])).c_str());
    }
    for (const auto& row : current.rows) {
      if (row.group != kGroups[group]) continue;
      if (configure && filter_regions && !row.region.empty()
          && std::all_of(current.rows.begin(),current.rows.end(),[&](const Row& item) {
            return item.group != row.group || item.region != row.region || (EffectivePreference(item).flags&3)==3;
          })) continue;
      const auto key = PreferenceKey(row);
      auto& preference = preferences[key];
      if (!configure && IsHidden(global_preferences, settings, preference)) continue;
      ImGui::PushID(key.c_str());
      ImGui::Spacing();
      ImGui::Separator();
      ImGui::TextWrapped("%s", localization::Message(row.name).c_str());
      if (configure) {
        ImGui::SameLine();
        bool tracked = !(preference.flags & 2);
        if (ImGui::Checkbox(localization::Label("Tracking").c_str(), &tracked)) {
          SetPreferenceFlag(&preference,2,!tracked);
          reshade::set_config_value(nullptr, kConfig, key.c_str(), preference.flags);
        }
        ImGui::SameLine();
        bool hidden = (preference.flags & 1) != 0;
        if (ImGui::Checkbox(localization::Label("Hide").c_str(), &hidden)) {
          SetPreferenceFlag(&preference,1,hidden);
          reshade::set_config_value(nullptr, kConfig, key.c_str(), preference.flags);
        }
        bool detail = ShowDetails(settings, preference);
        if (((group == 0 && !row.id.starts_with("dailyquest:")) || (group == 1 && row.id != "boosters") || group == 4 || group == 7 || group == 8 || group == 9 || std::string_view(kGroups[group]) == "events")
            && ImGui::Checkbox(localization::Label("Show Details").c_str(), &detail)) {
          SetDetails(detail, &preference);
          reshade::set_config_value(nullptr, kConfig, key.c_str(), preference.flags);
        }
        if (row.group == "harvesting" && row.id == "muck") {
          ImGui::SameLine(); ImGui::SetNextItemWidth(110);
          if (ImGui::InputInt(localization::Label("Goal").c_str(), &muck_goal)) {
            muck_goal = std::clamp(muck_goal, 1, 1000000);
            reshade::set_config_value(nullptr, kConfig, "MuckGoal", muck_goal);
          }
        }
      }
      if (configure && (row.group == "shops" || row.group == "reception")) {
        ImGui::SameLine();
        const auto found = progress.find(key);
        const bool skipped = found != progress.end() && found->second.reset == current.daily_reset && found->second.skipped;
        if ((skipped || CanSkipToday(row)) && ImGui::SmallButton(localization::Label(skipped ? "Undo skip" : "Skip today").c_str())) SkipToday(row, current, !skipped);
      }
      const double target = row.group == "harvesting" ? muck_goal : row.target;
      if (row.group == "events") {
        const auto remaining = std::max<int64_t>(0, row.next_time - server_now);
        ImGui::TextDisabled("%s", localization::Format("Ends in {0}d {1}h", {std::to_string(remaining / 86400), std::to_string(remaining / 3600 % 24)}).c_str());
        if (ShowDetails(settings, preference)) {
          for (const auto& detail : current.details) {
            if (detail.group != row.group || !detail.id.starts_with(row.id + ":")) continue;
            if (detail.state == 7) ImGui::TextDisabled("%s", localization::Message(detail.name).c_str());
            else ImGui::TextWrapped("%s: %s / %s%s", localization::Message(detail.name).c_str(),
                CompactNumber(detail.current).c_str(), CompactNumber(detail.target).c_str(), detail.state == 1 ? localization::Translate(" - Claim") : "");
          }
        }
      } else if (target <= 0 || row.state == 7) ImGui::TextDisabled("%s", localization::Translate("Unavailable / not synchronized"));
      else {
        if (row.group == "battlepass" && row.id.starts_with("missions:")) ImGui::Text("%.1f%%", row.current);
        else if (row.group == "farms") ImGui::TextUnformatted(localization::Translate(FarmStatus(row)));
        else if (row.group == "monitoring")
          ImGui::Text(localization::Translate("%s unfinished / %s slots; %s available, %d in progress"), CompactNumber(DisplayCurrent(row)).c_str(),
                      CompactNumber(row.target).c_str(), CompactNumber(row.refill).c_str(), row.order);
        else if (row.group == "cabins" || row.group == "reception" || row.group == "growth")
          ImGui::Text("%s: %s", localization::Message(row.name).c_str(), localization::Translate(DijiangStatus(row)));
        else if (row.group == "weekly" && row.id == "boosters") ImGui::Text(localization::Translate("%s remaining this week"), CompactNumber(DisplayCurrent(row)).c_str());
        else ImGui::Text("%s / %s", CompactNumber(DisplayCurrent(row)).c_str(), CompactNumber(target).c_str());
        if (const auto label = CompletionLabel(row, current); !label.empty()) ImGui::TextDisabled("%s", localization::Message(label).c_str());
        if (row.group == "shops") {
          if (const auto found = progress.find(key); found != progress.end())
            ImGui::TextDisabled(localization::Translate("Allowance used: %s / %s"), CompactNumber(found->second.spent).c_str(), CompactNumber(row.refill).c_str());
        }
        if (row.group == "farms" && row.next_time > 0) {
          ImGui::TextDisabled("%s", FarmHarvestText(row, current.server_time, server_now).c_str());
        } else if (row.next_time > 0) {
          const auto remaining = std::max<int64_t>(0, row.next_time - server_now);
          if (remaining == 0) ImGui::TextDisabled("%s", localization::Translate("Waiting for game refresh"));
          else ImGui::TextDisabled(localization::Translate("%s in %lld:%02lld:%02lld"), localization::Translate(group == 2 ? "At capacity" : (row.group == "settlements" ? "Capped" : row.id == "boosters" ? "Expires" : row.group == "farms" ? "Estimated Harvest" : "Next refresh")), remaining / 3600, remaining / 60 % 60, remaining % 60);
        }
        if (group != 2 && group != 9 && row.id != "boosters") ImGui::ProgressBar(static_cast<float>(std::clamp(DisplayCurrent(row) / target, 0., 1.)), ImVec2(-1, 5), "");
      }
      ImGui::PopID();
    }
    ImGui::PopID();
  }
}

inline void DrawSettings() {
  LoadPreferences();
  UpdateProgress();
  std::shared_ptr<const Snapshot> selection_source;
  { const std::lock_guard lock(snapshot_mutex); selection_source=snapshot; }
  bool all_tracked=std::all_of(selection_source->rows.begin(),selection_source->rows.end(),[](const Row& row) {
    return !(EffectivePreference(row).flags&2);
  });
  if (ImGui::Checkbox(localization::Label("Tracking").c_str(), &all_tracked)) SetSelection(*selection_source,2,!all_tracked);
  ImGui::SetItemTooltip("%s", localization::Translate("Include activities in completion totals."));
  DrawRegionControls(*selection_source);
  if (ImGui::Checkbox(localization::Label("Filter Hidden and Untracked Regions").c_str(), &filter_regions))
    reshade::set_config_value(nullptr,kConfig,"FilterRegions",filter_regions);

  if (ImGui::Checkbox(localization::Label("Show Details (All)").c_str(), &global_preferences.details)) {
    reshade::set_config_value(nullptr, kConfig, "DetailsDefault", global_preferences.details);
    for (size_t i = 0; i < kGroups.size(); ++i) {
      category_preferences[i].details = global_preferences.details ? 1 : 0;
      reshade::set_config_value(nullptr, kConfig, (std::string(kGroups[i]) + (i==3 ? "_mission_detail_mode" : "_detail_mode")).c_str(), category_preferences[i].details);
    }
    for (auto& [key, item] : preferences) {
      SetDetails(global_preferences.details, &item);
      reshade::set_config_value(nullptr, kConfig, key.c_str(), item.flags);
    }
  }

  if (ImGui::BeginCombo(localization::Label("View").c_str(), localization::Translate(category == 0 ? "All sections" : kGroupLabels[category - 1]))) {
    for (size_t i = 0; i <= kGroups.size(); ++i) {
      if (ImGui::Selectable(localization::Label(i == 0 ? "All sections" : kGroupLabels[i - 1]).c_str(), category == static_cast<int>(i))) {
        category = static_cast<int>(i);
        reshade::set_config_value(nullptr, kConfig, "Category", category);
      }
    }
    ImGui::EndCombo();
  }
  if (ImGui::Checkbox(localization::Label("Track While Off").c_str(), &track_in_background))
    reshade::set_config_value(nullptr,kConfig,"TrackInBackground",track_in_background);
  ImGui::SetItemTooltip("%s", localization::Translate("Keep collecting progress while Activity Record is off."));
  if (ImGui::Checkbox(localization::Label("Pause When Dailies Are Done").c_str(), &pause_when_done)) {
    reshade::set_config_value(nullptr,kConfig,"PauseWhenDone",pause_when_done);
    reset_only.store(false);hud_asleep.store(false);
    Publish("","Refreshing Activity Record after changing pause settings.");
  }
  ImGui::SetItemTooltip("%s", localization::Translate("Pause until reset after completion effects. New activities wait until then."));
  if (reset_only.load()) ImGui::TextDisabled("%s", localization::Translate("Paused until daily reset"));
  if (ImGui::Checkbox(localization::Label("Compact Mode").c_str(), &compact_mode)) reshade::set_config_value(nullptr, kConfig, "CompactMode", compact_mode);
  if (ImGui::Checkbox(localization::Label("Activity Animations").c_str(), &activity_effects)) reshade::set_config_value(nullptr, kConfig, "ActivityEffects", activity_effects);
  if (ImGui::Checkbox(localization::Label("Keep Active Category at Top").c_str(), &keep_updated_first))
    reshade::set_config_value(nullptr, kConfig, "KeepUpdatedFirst", keep_updated_first);
  ImGui::SetItemTooltip("%s", localization::Translate("Keep updated categories at the top after their effects finish."));
  for (const auto& option : {std::tuple{"HUD Opacity", "Opacity", &opacity, .2f, 1.f, .85f},
                             std::tuple{"Fade Width", "BackgroundFadeWidth", &background_fade, 0.f, 100.f, 100.f},
                             std::tuple{"HUD Text Scale", "Scale", &scale, .7f, 1.6f, 1.f}}) {
    const auto& [label, key, value, minimum, maximum, default_value] = option;
    ImGui::PushID(key);
    if (ImGui::BeginTable("Value", 3, ImGuiTableFlags_SizingStretchProp)) {
      ImGui::TableSetupColumn("Label", ImGuiTableColumnFlags_WidthFixed,
                              ImGui::CalcTextSize(localization::Translate("HUD Text Scale")).x + ImGui::GetStyle().ItemInnerSpacing.x);
      ImGui::TableSetupColumn("Slider", ImGuiTableColumnFlags_WidthStretch);
      ImGui::TableSetupColumn("Reset", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight());
      ImGui::TableNextRow();
      ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(localization::Translate(label));
      ImGui::TableNextColumn(); ImGui::SetNextItemWidth(-1.f);
      if (ImGui::SliderFloat("##value", value, minimum, maximum, value == &background_fade ? "%.0f%%" : "%.3f", ImGuiSliderFlags_AlwaysClamp)) reshade::set_config_value(nullptr,kConfig,key,*value);
      ImGui::TableNextColumn();
      ImGui::BeginDisabled(*value == default_value);
      if (ImGui::Button(renodx::utils::icons::View(renodx::utils::icons::UNDO), ImVec2(ImGui::GetFrameHeight(), 0.f))) {
        *value = default_value;
        reshade::set_config_value(nullptr,kConfig,key,*value);
      }
      ImGui::SetItemTooltip("%s", localization::Translate("Restore default"));
      ImGui::EndDisabled();
      ImGui::EndTable();
    }
    ImGui::PopID();
  }
  DrawRows(true);
}

using localization::HexText;

inline std::string HudLink(const std::string& group, const std::string& id, const std::string& label) {
  if (group == "harvesting") return localization::Message(label);
  return "<link=\"open:" + group + ":" + HexText(id) + "\">" + localization::Message(label) + "</link>";
}

inline bool HudRowHidden(const Row& row, const Snapshot& source, const CategoryPreference& settings) {
  if (IsHidden(global_preferences, settings, EffectivePreference(row))) return true;
  if (row.group == "farms") {
    if (row.state == 6 && !farm_replant) return true;
    const auto found = progress.find(PreferenceKey(row));
    const bool complete = found != progress.end() && found->second.reset == source.daily_reset && found->second.complete;
    return complete ? settings.hide_complete : !FarmDailyDue(row, source.daily_reset, farm_replant);
  }
  if (row.group == "cabins" || row.group == "reception" || row.group == "growth") {
    const auto found = progress.find(PreferenceKey(row));
    return settings.hide_complete && found != progress.end() && found->second.reset == source.daily_reset && found->second.complete;
  }
  if (row.group == "gathering") {
    const auto found = progress.find(PreferenceKey(row));
    return row.state != 7 && row.target > 0 && found != progress.end()
        && found->second.reset == source.daily_reset
        && (!found->second.eligible || (settings.hide_complete && found->second.complete));
  }
  if (IsWeeklyGroup(row.group) && settings.hide_complete) {
    const auto found = progress.find(PreferenceKey(row));
    return found != progress.end() && found->second.reset == ResetFor(row, source)
        && (found->second.complete || (row.id == "boosters" && !found->second.eligible));
  }
  if (row.group != "shops") {
    const auto found = progress.find(PreferenceKey(row));
    return settings.hide_complete && found != progress.end() && found->second.reset == ResetFor(row, source)
        && found->second.complete;
  }
  const auto found = progress.find(PreferenceKey(row));
  if (found == progress.end() || found->second.reset != source.daily_reset) return shops_full_only;
  return (shops_full_only && !found->second.eligible) || (settings.hide_complete && found->second.complete);
}

inline void DrawHud() {
  if (!compatibility::Require(compatibility::Feature::Tracker)) { Suspend(); return; }
  LoadPreferences();
  UpdateProgress();
  {
    std::string action;
    std::shared_ptr<const Snapshot> current;
    { const std::lock_guard lock(snapshot_mutex); action.swap(hud_action); current = snapshot; }
    if (action=="~sleep" && reset_only.load()) hud_asleep.store(true);
    if (!action.empty() && action.size() < 2048 && Fresh(*current, GetTickCount64())) {
      std::istringstream input(action);
      std::string account, key;
      int64_t reset = 0;
      if (input >> account >> reset >> key && account == HexText(current->account) && reset == current->daily_reset)
        for (const auto& row : current->rows)
          if (CanSkipToday(row) && PreferenceKey(row) == key) SkipToday(row, *current, true);
    }
  }
  static uint64_t next_update = 0;
  const auto now = GetTickCount64();
  if (now < next_update) return;
  const performance::Measure timing(performance::Job::Compose);
  next_update = now + 500;
  std::shared_ptr<const Snapshot> source;
  {
    const std::lock_guard lock(snapshot_mutex);
    source = snapshot;
  }
  if (pause_when_done && !reset_only.load() && (enabled>=.5f || track_in_background) && Fresh(*source,now)) {
    const auto summary=Summarize(*source);
    if (source->errors.empty() && summary.total[0]>0 && summary.complete[0]==summary.total[0]) reset_only.store(true);
  }
  const bool preserve_effects = enabled >= .5f && !hud_asleep.load() && activity_effects;
  std::string command = std::string("local spec={show=false,preserveEffects=")
      + (preserve_effects ? "true" : "false") + "}\n";
  std::optional<HudPacket> packet;
  const bool active = !global_preferences.hide && enabled >= .5f && !hud_asleep.load()
      && (Fresh(*source, now) || (reset_only.load() && !source->account.empty()));
  static bool was_active = false, was_preserving = false;
  if (!active && !was_active && preserve_effects == was_preserving) return;
  was_active = active;
  was_preserving = preserve_effects;
  if (active) {
    const auto summary = Summarize(*source);
    const int64_t server_now = source->server_time + (now - source->received) / 1000;
    std::string timers, body;
    std::map<std::string, std::pair<std::string, std::string>> growth_presentation;
    int lines = 0;
    for (const auto& timer : {std::pair{"DAILY", source->daily_reset}, std::pair{"WEEKLY", source->weekly_reset}, std::pair{"VERSION", source->battle_pass_end}}) {
      std::string value;
      const auto remaining = std::max<int64_t>(0, timer.second - server_now);
      if (timer.second && std::string_view(timer.first) == "DAILY")
        value = localization::Printf("%s  %02lldh %02lldm", localization::Translate(timer.first), remaining / 3600, remaining / 60 % 60);
      else if (timer.second) value = localization::Printf("%s  %lldd %02lld:%02lld", localization::Translate(timer.first), remaining / 86400, remaining / 3600 % 24, remaining / 60 % 60);
      else value = localization::Printf("%s  --", localization::Translate(timer.first));
      if (!timers.empty()) timers += "\n";
      timers += value;
    }
    // Resolve tracking ownership once per row, not on every category/band pass.
    std::map<const Row*,size_t> display_bands;
    for (const auto* rows : {&source->rows,&source->details}) {
      for (const auto& row : *rows) {
        Row owner=row;
        if (row.group=="daily" && !row.id.starts_with("dailyquest:")) owner.id="activation";
        else if (row.group=="weekly") {
          for (const auto& parent : source->rows)
            if (parent.group==row.group && row.id.starts_with(parent.id+":")) { owner=parent;break; }
        }
        const auto actual=std::find_if(source->rows.begin(),source->rows.end(),[&](const Row& value) {
          return value.group==owner.group && value.id==owner.id;
        });
        const bool tracked=CountsDaily(actual==source->rows.end()?owner:*actual,*source);
        display_bands.emplace(&row,!tracked ? 2u : row.group=="farms" && !FarmNeedsInteraction(row,farm_replant) ? 1u : 0u);
      }
    }
    // Tracked activities first, then their growing farms, then excluded items.
    // Partition rows as well as categories so per-item tracking is respected.
    for (size_t display = 0; display < kDisplayOrder.size()*3; ++display) {
      const size_t band = display/kDisplayOrder.size();
      const size_t group = kDisplayOrder[display%kDisplayOrder.size()];
      const bool pending_farms = band == 1;
      const auto in_section = [&](const Row& row) {
        if (row.group != kGroups[group]) return false;
        return band == display_bands.at(&row);
      };
      const auto& settings = category_preferences[group];
      const auto& state = summary.status[group];
      if (IsHidden(global_preferences, settings, {}) || (band < 2 && settings.hide_complete && state.complete
          && std::string_view(kGroups[group]) != "growth")) continue;
      if (std::none_of(source->rows.begin(), source->rows.end(), [&](const Row& row) {
            return in_section(row) && !(row.group == "battlepass" && (row.id == "level" || row.id == "repeat"))
                && !HudRowHidden(row, *source, settings);
          })) continue;
      if (!body.empty()) body += "<line-height=12>\n</line-height>";
      body += "<color=#FFF000>" + HudLink(kGroups[group], "", kGroupLabels[group]) + "</color>\n";
      ++lines;
      if (std::string_view(kGroups[group]) == "echoes") {
        for (const auto& cycle : source->details) {
          if (cycle.group != "echoes" || !cycle.id.ends_with(":cycle")) continue;
          const auto left = std::max<int64_t>(0, cycle.next_time - server_now);
          body += "<line-height=18><size=12>" + localization::Message(cycle.name) + "  |  "
              + localization::Format("Next cycle: {0}d {1}h", {std::to_string(left / 86400), std::to_string(left / 3600 % 24)}) + "</size></line-height>\n";
          ++lines;
        }
      }
      double current = 0, maximum = 0;
      int ready = 0;
      struct HudEntry { const Row* row; std::string name; int count = 1; std::vector<std::string> keys; };
      std::vector<HudEntry> entries;
      for (const auto& row : source->rows) {
        if (!in_section(row) || HudRowHidden(row, *source, settings)) continue;
        std::string name = row.name;
        if (row.group == "growth") {
          // Group only presentation. Stable slot IDs still own daily progress,
          // preferences and harvest observations.
          if (const auto slot = name.find(" / Slot "); slot != std::string::npos) {
            const auto crop = name.find(" - ", slot);
            name.erase(slot, crop == std::string::npos ? std::string::npos : crop-slot);
          }
          const auto found = std::find_if(entries.begin(), entries.end(), [&](const HudEntry& entry) {
            return entry.name == name && entry.row->state == row.state && entry.row->next_time == row.next_time
                && CompletionLabel(*entry.row, *source) == CompletionLabel(row, *source);
          });
          if (found != entries.end()) { ++found->count; found->keys.push_back(PreferenceKey(row)); continue; }
        }
        entries.push_back({&row, std::move(name), 1, {PreferenceKey(row)}});
      }
      for (const auto& entry : entries) {
        const auto& row = *entry.row;
        if (row.group == "growth")
          for (const auto& key : entry.keys)
            growth_presentation[key] = {localization::Format("Growth Chamber: {0}", {localization::Message(entry.name)}), "open:growth:" + HexText(row.id)};
        if (group == 1 && row.id == "boosters") {
          body += "<size=15><b>" + HudLink(row.group, row.id, "Weekly Sanity Boosters") + "</b>  " + localization::Format("{0} remaining", {CompactNumber(DisplayCurrent(row))}) + "</size>\n";
          if (row.next_time > server_now) {
            const auto left = row.next_time - server_now;
            body += "<size=12>" + localization::Format("Expires in {0}d {1}h", {std::to_string(left / 86400), std::to_string(left / 3600 % 24)}) + "</size>\n";
          }
          if (const auto label = CompletionLabel(row, *source); !label.empty()) body += "<size=12>" + localization::Message(label) + "</size>\n";
          lines += 3;
          continue;
        }
        if (row.group == "echoes" || row.id.starts_with("dailyquest:")) {
          body += ActivityDetailText(HudLink(row.group, row.id, row.name), row.current, row.target, false, compact_mode);
          ++lines;
          continue;
        }
        if (IsWeeklyGroup(row.group)) {
          body += "<size=15><b>" + HudLink(row.group, row.id, row.name) + "</b>  " + CompactNumber(DisplayCurrent(row)) + " / " + CompactNumber(row.target) + "</size>\n";
          if (const auto label = CompletionLabel(row, *source); !label.empty()) body += "<size=12>" + localization::Message(label) + "</size>\n";
          lines += 2;
          continue;
        }
        if (!row.id.starts_with("dailyquest:")) {
          current += DisplayCurrent(row);
          maximum += row.group == "harvesting" ? muck_goal : row.target;
        }
        if (row.state == 4 || row.state == 1) ++ready;
        if (row.group == "events" || row.group == "dailyquests" || row.id.starts_with("dailyquest:")) {
          body += "<line-height=20><size=14><b>" + HudLink(row.group, row.id, row.name) + "</b></size></line-height>\n";
          if (row.group == "dailyquests" || row.id.starts_with("dailyquest:") || IsPromoted(row, *source)) body += "<size=12>" + localization::Message(CompletionLabel(row, *source)) + "</size>\n";
          if (row.next_time > server_now) {
            const auto left = row.next_time - server_now;
            body += "<line-height=18><size=12>" + localization::Format("Ends in {0}d {1}h", {std::to_string(left / 86400), std::to_string(left / 3600 % 24)}) + "</size></line-height>\n";
          }
          if (row.group == "events" && row.refill > server_now) {
            const auto left = static_cast<int64_t>(row.refill) - server_now;
            body += "<line-height=18><size=12>" + localization::Format("Shop closes in {0}d {1}h", {std::to_string(left / 86400), std::to_string(left / 3600 % 24)}) + "</size></line-height>\n";
            ++lines;
          }
          lines += 2;
          if (row.group == "events" && ShowDetails(settings, EffectivePreference(row))) {
            for (const auto& task : source->details) {
              if (task.group != row.group || !task.id.starts_with(row.id + ":") || (settings.hide_complete && task.state == 2)) continue;
              body += task.state == 7 ? std::string("<size=12>") + localization::Message(task.name) + "</size>\n"
                  : ActivityDetailText(localization::Message(task.name), task.current, task.target, task.state == 1, compact_mode);
              ++lines;
            }
          }
        } else if (row.group == "monitoring") {
          body += "<size=15><b>" + HudLink(row.group, row.id, row.name) + "</b></size>\n<size=14>"
              + localization::Format("{0} / {1} remaining", {CompactNumber(DisplayCurrent(row)), CompactNumber(row.target)});
          if (row.refill > 0) body += "  ·  " + localization::Format("{0} to accept", {CompactNumber(row.refill)});
          if (row.next_time > 0) {
            const auto left = std::max<int64_t>(0, row.next_time-server_now);
            body += "\n" + localization::Format("Next mission: {0}h {1}m", {std::to_string(left/3600), std::to_string(left/60%60)});
            ++lines;
          }
          body += "</size>\n<size=12>" + localization::Message(CompletionLabel(row, *source)) + "</size>\n";
          lines += 3;
          for (const auto& mission : source->details) {
            if (mission.group != "monitoring" || !mission.id.starts_with(row.id + ":")) continue;
            body += "<size=13>" + HudLink(mission.group, mission.id, mission.name) + "</size>\n";
            ++lines;
          }
        } else if (row.group == "archery" || row.group == "cabins" || row.group == "reception" || row.group == "growth") {
          body += "<size=15><b>" + HudLink(row.group, row.id,
              row.group == "growth" ? entry.name + " x" + std::to_string(entry.count) : entry.name) + "</b></size>\n<size=14>";
          if (row.group == "archery") body += localization::Format("Highest Tier: {0} / {1} stars", {CompactNumber(DisplayCurrent(row)), CompactNumber(row.target)});
          else {
            body += localization::Translate(DijiangStatus(row));
            if (row.group == "cabins") body += " | " + localization::Format("{0} available", {CompactNumber(DisplayCurrent(row))});
            if (row.group == "reception" && row.state != 5 && row.state != 4)
              body += " | " + localization::Format("{0} / {1} clues", {CompactNumber(DisplayCurrent(row)), CompactNumber(row.target)});
            if (row.next_time > 0) {
              const auto left = std::max<int64_t>(0, row.next_time-server_now);
              body += " | " + localization::Format("{0}h {1}m", {std::to_string(left/3600), std::to_string(left/60%60)});
            }
          }
          body += "</size>\n<size=12>" + localization::Message(CompletionLabel(row, *source));
          if (CanSkipToday(row) && !progress[PreferenceKey(row)].complete)
            body += "  <link=\"" + PreferenceKey(row) + "\"><color=#FFF000>" + std::string(localization::Translate("[Skip today]")) + "</color></link>";
          body += "</size>\n";
          lines += 3;
        } else if (row.group == "battlepass") {
          if (row.id == "level" || row.id == "repeat") continue; // Header owns this progression.
          std::string value;
          if (row.id=="rewards") value = localization::Printf("%s Claimable",CompactNumber(DisplayCurrent(row)).c_str());
          else if (row.id.starts_with("missions:")) value = localization::Printf("%.1f%% Complete%s", row.current, row.state==1 ? localization::Translate(" - Claim") : "");
          else value = localization::Printf("  %s / %s", CompactNumber(DisplayCurrent(row)).c_str(), CompactNumber(row.target).c_str());
          body += "<line-height=6>\n</line-height><size=15><b>" + HudLink(row.group,row.id,row.name) + "</b></size>"
              + (compact_mode ? "  <size=12>" : "\n<size=13>") + "<color=#AAB5BD>" + value + "</color></size>\n";
          if (const auto label = CompletionLabel(row, *source); !label.empty()) body += "<size=12>" + localization::Message(label) + "</size>\n";
          lines += 2;
          if (row.id.starts_with("missions:") && ShowMissionDetails(settings,pass_deadline_details,InDeadlineWindow(row,*source,weekly_daily_days,pass_daily_days,echoes_daily_days,event_daily_days))) {
            for (const auto& task : source->details) {
              if (task.group!="battlepass" || !task.id.starts_with(row.id+":") || task.state==2) continue;
              body += MissionDetailText(HudLink(row.group,row.id,task.name),task.current,task.target,task.state==1,compact_mode);
              lines += compact_mode ? 1 : 2;
            }
          }
        } else if (group == 5 || group == 6) {
          std::string value;
          const auto remaining = std::max<int64_t>(0, row.next_time - server_now);
          std::string name = row.name;
          if (!ShowDetails(settings, EffectivePreference(row))) {
            if (const auto suffix = name.find(" - "); suffix != std::string::npos) name.resize(suffix);
          }
          body += "<line-height=8>\n</line-height><size=15><b>" + HudLink(row.group, row.id, name) + "</b></size>\n";
          if (row.next_time > 0)
            value = localization::Printf("%s / %s  |  %s %lldh %02lldm", CompactNumber(DisplayCurrent(row)).c_str(), CompactNumber(row.target).c_str(),
                          group == 5 ? localization::Translate("Cap") : localization::Translate("Refill"), remaining / 3600, remaining / 60 % 60);
          else value = localization::Printf("%s / %s", CompactNumber(DisplayCurrent(row)).c_str(), CompactNumber(row.target).c_str());
          body += "<size=14><color=#CDD0D4>" + value + "</color></size>\n";
          if (const auto label = CompletionLabel(row, *source); !label.empty()) {
            body += "<size=12>" + localization::Message(label);
            if (group == 6 && !progress[PreferenceKey(row)].complete)
              body += "  <link=\"" + PreferenceKey(row) + "\"><color=#FFF000>" + std::string(localization::Translate("[Skip today]")) + "</color></link>";
            body += "</size>\n";
          }
          lines += 3;
        }
      }
      if (group < 13 && std::string_view(kGroups[group]) != "battlepass" && group != 1 && group != 5 && group != 6) {
        std::string value;
        if (group == 0 || group == 1 || group == 2 || group == 5 || group == 6 || group == 10 || group == 11 || group == 12)
          value = localization::Printf("%s / %s", CompactNumber(current).c_str(), CompactNumber(maximum).c_str());
        else value = localization::Printf("%d Ready / %d %s", ready, state.done,
                           (group == 7 || group == 8) ? localization::Translate("Collected") : localization::Translate("Completed"));
        if (group == 11) value = localization::Printf("%s / %s Muck", CompactNumber(current).c_str(), CompactNumber(muck_goal).c_str());
        body += pending_farms ? localization::Translate("Harvest later today") : value;
        if (group == 0) body += state.complete ? localization::Translate("  Completed") : current >= maximum && maximum > 0 ? localization::Translate("  Claim") : localization::Translate("  In Progress");
        else if (group == 10 || group == 11 || group == 12) body += current >= maximum && maximum > 0 ? localization::Translate("  Completed") : localization::Translate("  In Progress");
        if (group == 2) {
          for (const auto& row : source->rows) {
            if (row.group != "resources" || IsHidden(global_preferences, settings, EffectivePreference(row))) continue;
            const auto remaining = std::max<int64_t>(0, row.next_time-server_now);
            if (row.current >= row.target) body += localization::Translate(" | Full");
            else if (row.next_time > 0) {
              value = localization::Printf(" | Full %lldh %02lldm",remaining/3600,remaining/60%60);
              body += value;
            }
          }
        }
        body += "\n";
        ++lines;
        if (state.tracked) {
          body += "<size=12>" + localization::Message(std::string(group == 1 ? "Weekly " : "Daily ")
              + (state.complete ? "Done" : state.due ? "Pending" : "Not Due")) + "</size>\n";
          ++lines;
        }
      }
      if (!(group < 2 && state.complete)) {
        const auto& detail_rows = group < 2 ? source->details : source->rows;
        for (const auto& row : detail_rows) {
          if (group < 2 && (row.state == 2 || row.state == 3 || (row.target > 0 && row.current >= row.target))) continue;
          if (row.id.starts_with("milestones:") || !in_section(row) || (group >= 2 && IsHidden(global_preferences, settings, EffectivePreference(row)))) continue;
          Row owner = row;
          if (group == 0 && !row.id.starts_with("dailyquest:")) owner.id = "activation";
          else if (group == 1) {
            const auto found=std::find_if(source->rows.begin(),source->rows.end(),[&](const Row& item){return item.group=="weekly" && row.id.starts_with(item.id + ":");});
            if (found!=source->rows.end()) owner=*found;
          }
          if (HudRowHidden(owner, *source, settings)
              || !(group==1 ? ShowMissionDetails(settings,weekly_deadline_details,InDeadlineWindow(owner,*source,weekly_daily_days,pass_daily_days,echoes_daily_days,event_daily_days)) : ShowDetails(settings,EffectivePreference(owner)))) continue;
          if (group == 2 || group == 3 || group == 5 || group == 6 || group >= 10) continue; // Already itemized above.
          if (group==1) {
            body += MissionDetailText(HudLink(owner.group,owner.id,row.name),row.current,row.target,false,compact_mode);
            lines += compact_mode ? 1 : 2;
            continue;
          }
          std::string value;
          const char* status = row.state == 4 ? localization::Translate("Ready") : row.state == 5 ? localization::Translate("Recovering") : row.state == 6 ? localization::Translate("Idle")
              : row.state == 8 ? localization::Translate("Delivering") : row.state == 7 ? localization::Translate("Unavailable") : localization::Translate("In Progress");
          if (row.state == 2 || row.state == 3) status = (group == 7 || group == 8) ? localization::Translate("Collected") : localization::Translate("Completed");
          if (group >= 2) {
            const auto found = progress.find(PreferenceKey(row));
            if (found != progress.end() && found->second.complete) status = (group == 7 || group == 8) ? localization::Translate("Collected") : localization::Translate("Completed");
          }
          if (group == 9) status = localization::Translate(FarmStatus(row));
          value = localization::Printf("%s / %s  %s", CompactNumber(DisplayCurrent(row)).c_str(),
                        CompactNumber(group == 11 ? static_cast<double>(muck_goal) : row.target).c_str(), status);
          if (group == 4 && row.id == "jobs")
            value = localization::Printf("%s / %s Delivered%s", CompactNumber(DisplayCurrent(row)).c_str(),
                          CompactNumber(row.target).c_str(), row.order == 1 ? localization::Translate(" | Pick Up Package")
                              : row.order == 2 ? localization::Translate(" | Delivering") : row.order == 3 ? localization::Translate(" | Expired") : "");
          if (group == 9) value = localization::Printf("%s", status);
          body += "<line-height=8>\n</line-height><size=15><b>" + HudLink(row.group, row.id, group == 11 ? "Muck Collection" : row.name)
              + "</b>\n<color=#CDD0D4>" + value;
          if (group == 9 && row.next_time > 0) body += " | " + FarmHarvestText(row, source->server_time, server_now);
          else if (row.next_time > server_now) {
            const auto remaining = row.next_time - server_now;
            value = localization::Printf(" | %lldh %02lldm", remaining / 3600, remaining / 60 % 60);
            body += value;
          }
          body += "</color></size>\n";
          if (group >= 2) {
            if (const auto label = CompletionLabel(row, *source); !label.empty()) body += "<size=12>" + localization::Message(label) + "</size>\n";
          }
          lines += 3;
        }
      }
    }
    int milestones = 0, milestones_max = 0;
    for (const auto& row : source->details) {
      if (row.group == "weekly" && row.id.starts_with("milestones:")) {
        // Link to the routine's tracking selection, not a separate detail toggle.
        Row routine{.group="weekly", .id=row.id.substr(11)};
        if (preferences[PreferenceKey(routine)].flags & 2) continue;
        milestones += static_cast<int>(row.current);
        milestones_max += static_cast<int>(row.target);
      }
    }
    for (const auto& row : source->rows) {
      if (!IsWeeklyGroup(row.group) || !IsTracked(global_preferences, category_preferences[std::find(kGroups.begin(), kGroups.end(), row.group) - kGroups.begin()], EffectivePreference(row))) continue;
      if (std::any_of(source->details.begin(), source->details.end(), [&](const Row& detail) {
            return detail.group == "weekly" && detail.id == "milestones:" + row.id;
          })) continue;
      const auto found = progress.find(PreferenceKey(row));
      if (found == progress.end() || found->second.reset != ResetFor(row, *source) || !found->second.eligible) continue;
      ++milestones_max;
      if (found->second.complete) ++milestones;
    }
    if (!lines) {
      bool tracked = false, unavailable = false;
      for (size_t group = 0; group < kGroups.size(); ++group) {
        const auto& state = summary.status[group];
        tracked |= state.tracked > 0;
        unavailable |= state.tracked > 0 && (state.unknown || source->errors.contains(kGroups[group]));
      }
      // Visibility preferences do not change completion, including hidden weekly milestones.
      if (unavailable) body = localization::Translate("TRACKED ACTIVITY STATUS UNAVAILABLE");
      else if (summary.complete != summary.total || milestones < milestones_max) body = localization::Translate("UNFINISHED ACTIVITIES HIDDEN");
      else if (summary.total[0] + summary.total[1] > 0) body = localization::Translate("ALL TRACKED ACTIVITIES COMPLETE");
      else body = tracked ? localization::Translate("NO TRACKED ACTIVITIES DUE") : localization::Translate("NO ACTIVITIES TRACKED");
      lines = 1;
    }
    char spec[512];
    std::string totals = HudLink("daily", "", localization::Format("DAILY  {0} / {1}", {std::to_string(summary.complete[0]), std::to_string(summary.total[0])}))
        + "     " + HudLink("weekly", "", localization::Format("WEEKLY  {0} / {1}", {std::to_string(milestones), std::to_string(milestones_max)}));
    if (!IsHidden(global_preferences, category_preferences[3], {})) {
      const Row* rewards = nullptr;
      const Row* level = nullptr;
      for (const auto& row : source->rows) {
        if (row.group != "battlepass" || IsHidden(global_preferences, category_preferences[3], EffectivePreference(row))) continue;
        if (row.id == "level") level = &row;
        if (row.id == "rewards") rewards = &row;
      }
      if (level) {
        totals += "\n" + HudLink("battlepass", "", "PROTOCOL PASS") + "  " + CompactNumber(level->current) + " / " + CompactNumber(level->target);
        if (rewards) totals += "\n<size=13>" + HudLink("battlepass","rewards",localization::Format("{0} Rewards Claimable", {CompactNumber(rewards->current)})) + "</size>";
      } else if (rewards) totals += "\n" + HudLink("battlepass", "", "PROTOCOL PASS") + "  " + localization::Format("{0} Claimable", {CompactNumber(rewards->current)});
    }
    uint32_t change_token = 2166136261u;
    for (const auto& row : source->rows) {
      const size_t group = std::find(kGroups.begin(), kGroups.end(), row.group) - kGroups.begin();
      if (IsHidden(global_preferences, category_preferences[group], EffectivePreference(row))) continue;
      // Exclude countdowns and localized names containing live timer strings.
      for (unsigned char c : row.group + row.id + std::to_string(DisplayCurrent(row)) + ":" + std::to_string(row.target) + ":" + std::to_string(row.state)
          + ((row.group == "depots" || row.group == "swordmancy") ? ":" + std::to_string(row.order) + ":" + CompactNumber(row.refill) : ""))
        change_token = (change_token ^ c) * 16777619u;
    }
    std::snprintf(spec, sizeof(spec), "for k,v in pairs({show=true,scale=%d/1000,opacity=%d/1000,backgroundFade=%d/1000,rows=%d,autoHide=%s,idle=%d,revealHover=%s,revealProgress=%s,revealMenus=%s,change=%u,hideCombat=%s,revealCombat=%s,hideDijiang=%s,hideOutside=%s,hideAic=%s,dailiesDone=%s,",
                  static_cast<int>(scale * 1000), static_cast<int>(opacity * 1000), static_cast<int>(background_fade * 10), lines,
                  auto_hide_settings.auto_hide ? "true" : "false", auto_hide_settings.idle_seconds, auto_hide_settings.reveal_hover ? "true" : "false",
                  auto_hide_settings.reveal_progress ? "true" : "false", auto_hide_settings.reveal_menus ? "true" : "false", change_token, auto_hide_settings.hide_combat ? "true" : "false", auto_hide_settings.reveal_combat ? "true" : "false", auto_hide_settings.hide_dijiang ? "true" : "false",
                  auto_hide_settings.hide_outside ? "true" : "false", auto_hide_settings.hide_aic ? "true" : "false",
                  auto_hide_settings.hide_dailies_done && summary.total[0] > 0 && summary.complete[0] == summary.total[0] ? "true" : "false");
    std::string activities = "{";
    for (const auto& row : source->rows) {
      const size_t group = std::find(kGroups.begin(), kGroups.end(), row.group) - kGroups.begin();
      if (!CountsDaily(row,*source)
          || IsHidden(global_preferences, category_preferences[group], EffectivePreference(row))
          ) continue;
      const auto found = progress.find(PreferenceKey(row));
      if (found == progress.end() || row.state == 7 || found->second.reset != ResetFor(row,*source)) continue;
      std::string name = row.name;
      std::string link = "open:" + row.group + ":" + HexText(row.id);
      if (row.group == "harvesting") name = localization::Format("Muck Collection: {0} / {1}", {CompactNumber(DisplayCurrent(row)), CompactNumber(muck_goal)});
      else if (row.group == "depots" && row.id != "jobs") name = localization::Format("Depot Job: {0}", {localization::Message(name)});
      else if (row.group == "settlements") name = localization::Format("Settlement Trade: {0}", {localization::Message(name)});
      else if (row.group == "shops") name = localization::Format("Elastic Goods: {0}", {localization::Message(name)});
      else if (row.group == "battlepass") name = localization::Format("Protocol Pass: {0}", {localization::Message(name)});
      else if (row.group == "cabins") name = localization::Format("Cabin Collection: {0}", {localization::Message(name)});
      else if (row.group == "reception") name = localization::Format("Reception Room: {0}", {localization::Message(name)});
      else if (row.group == "farms") name = localization::Format("Eco-Farm: {0}", {localization::Message(name)});
      else if (row.group == "monitoring") name = localization::Format("Monitoring: {0}", {localization::Message(name)});
      else if (row.group == "growth") {
        if (const auto found = growth_presentation.find(PreferenceKey(row)); found != growth_presentation.end()) {
          name = found->second.first;
          link = found->second.second;
        } else name = localization::Format("Growth Chamber: {0}", {localization::Message(name)});
      }
      activities += "{key='" + PreferenceKey(row) + "',name='" + HexText(localization::Message(name)) + "',section='open:" + row.group + ":',link='" + link
          + "',kind='" + row.group + "',objective='" + HexText(row.id)
          + "',amount=" + std::to_string(DisplayCurrent(row)) + ",goal=" + std::to_string(row.group == "harvesting" ? static_cast<double>(muck_goal) : row.target)
          + ",countText='" + CompactNumber(DisplayCurrent(row)) + " / " + CompactNumber(row.group == "harvesting" ? static_cast<double>(muck_goal) : row.target) + "'"
          + ",state=" + std::to_string(row.state) + ",step=" + std::to_string(row.order) + ",secondary=" + std::to_string(row.refill)
          + ",skipped=" + (found->second.skipped ? "true" : "false")
          + ",abandons=" + (row.group == "swordmancy" ? std::to_string(static_cast<int>(row.refill)) : "0")
          + ",revision='" + std::to_string(row.state) + ":" + std::to_string(row.order) + ":"
          + ((row.group == "daily" || row.group == "weekly" || row.group == "depots" || row.group == "battlepass"
              || row.group == "archery" || row.group == "swordmancy" || row.group == "harvesting") ? CompactNumber(DisplayCurrent(row)) : "")
          + "',deliveries=" + (row.group == "depots" ? CompactNumber(row.refill) : "0")
          + (row.group == "depots" && row.id == "jobs"
              ? ",deliveryStage=" + std::to_string(row.order) + ",deliveredCount=" + std::to_string(static_cast<int>(row.current))
                    + ",deliveryGoal=" + std::to_string(static_cast<int>(row.target)) : "")
          + ",liveName=" + (row.group == "harvesting" ? "true" : "false")
          + ",merge=" + (row.group == "growth" ? "true" : "false")
          + ",done=" + (found->second.complete ? "true" : "false") + ",due=" + (found->second.eligible ? "true" : "false") + "},";
    }
    activities += "}";
    static int translated_language = -1;
    static std::string translations;
    const int selected_language = localization::LanguageIndex();
    if (translated_language != selected_language) {
      translations = localization::LuaTable(localization::lua_hud_keys, selected_language);
      translated_language = selected_language;
    }
    packet.emplace();
    (*packet)[0] = std::string(spec) + "keepUpdated=" + (keep_updated_first ? "true" : "false") + ",pauseAfterDone=" + (reset_only.load() ? "true" : "false") + ",compact=" + (compact_mode ? "true" : "false") + ",effects=" + (activity_effects ? "true" : "false") + ",archeryMenu=" + (archery_menu ? "true" : "false") + ",account='" + HexText(source->account) + "',reset=" + std::to_string(source->daily_reset) + "}) do spec[k]=v end\n";
    (*packet)[1] = "spec.activities=" + activities + ";spec.activitiesChanged=true\n";
    (*packet)[2] = "spec.timers='" + HexText(timers) + "'\n";
    (*packet)[3] = "spec.totals='" + HexText(totals) + "'\n";
    (*packet)[4] = "spec.body='" + HexText(body) + "'\n";
    (*packet)[5] = "spec.language=" + std::to_string(selected_language) + ";spec.translations=" + translations + "\n";
  }
  const std::lock_guard lock(snapshot_mutex);
  hud_command = packet ? std::string{} : std::move(command) + kHudApplyScript;
  hud_packet = std::move(packet);
}
}
