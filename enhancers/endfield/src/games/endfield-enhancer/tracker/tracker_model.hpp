#pragma once

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <map>
#include <locale>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace endfield::tracker {
inline constexpr std::array kGroups = {"daily", "weekly", "resources", "battlepass", "depots", "settlements", "shops", "recycling", "gathering", "farms", "credits", "harvesting", "swordmancy", "archery", "cabins", "reception", "growth", "monitoring", "dailyquests", "events", "echoes"};
inline constexpr std::array kGroupLabels = {"Daily", "Weekly", "Sanity", "Protocol Pass", "Depot Jobs and Deliveries", "Settlement Trades", "Elastic Goods", "Recycling Stations", "Rare Gathering Nodes", "Eco-Farms", "Daily Credits", "Daily Harvesting", "Trial of Swordmancy", "Archery Range", "Manufacturing Cabins", "Reception Room", "Growth Chamber", "Environment Monitoring", "Daily Quest", "Events (Beta)", "Echoes of War"};
inline constexpr std::array<size_t, kGroups.size()> kDisplayOrder = {0, 2, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 17, 14, 15, 16, 18, 1, 20, 3, 19};
inline bool IsWeeklyGroup(std::string_view group) { return group == "weekly" || group == "echoes"; }
struct Row {
  std::string group, id, name;
  double current = 0, target = 0;
  int state = 0;  // 0 progress, 1 claimable, 2 claimed, 3 complete, 4 ready, 5 recovering, 6 idle, 7 unknown, 8 delivering.
  int64_t next_time = 0;
  double refill = 0;
  int order = 0;
  std::string region;
};
struct Snapshot {
  std::string account;
  int64_t server_time = 0, daily_reset = 0, weekly_reset = 0, battle_pass_end = 0;
  uint64_t received = 0;
  std::vector<Row> rows, details;
  std::map<std::string, double> provider_ms;
  std::set<std::string> errors;
  std::map<std::string, std::string> error_details, regions;
};

inline bool DecodeHex(const std::string& input, std::string* output) {
  if (input.empty() || input.size() % 2 || input.size() > 16384) return false;
  output->clear();
  for (size_t i = 0; i < input.size(); i += 2) {
    unsigned value = 0;
    const auto result = std::from_chars(input.data() + i, input.data() + i + 2, value, 16);
    if (result.ec != std::errc{} || result.ptr != input.data() + i + 2 || value == 0) return false;
    output->push_back(static_cast<char>(value));
  }
  return true;
}

// Parse into a temporary so malformed/partial snapshots never become live data.
inline bool Parse(const std::string& input, uint64_t received, Snapshot* output, std::string* error = nullptr) {
  if (error) *error = "Snapshot exceeds the size limit.";
  if (input.size() > 256 * 1024) return false;
  if (error) *error = "Invalid snapshot clock or reset timestamps.";
  Snapshot next;
  std::istringstream stream(input);
  std::string line, type, extra;
  if (!std::getline(stream, line)) return false;
  std::istringstream header(line);
  header.imbue(std::locale::classic());
  if (!(header >> type >> next.server_time >> next.daily_reset >> next.weekly_reset) || type != "T"
      || header >> extra || next.server_time <= 0 || next.daily_reset <= next.server_time
      || next.weekly_reset <= next.server_time || next.daily_reset - next.server_time > 86400
      || next.weekly_reset - next.server_time > 7 * 86400) return false;
  std::set<std::string> ids;
  std::map<std::string, std::string> row_regions;
  std::set<std::string> invalid_groups;
  size_t line_number = 1;
  while (std::getline(stream, line)) {
    ++line_number;
    if (error) *error = "Invalid snapshot row at line " + std::to_string(line_number) + ".";
    std::istringstream fields(line);
    fields.imbue(std::locale::classic());
    Row row;
    if (!(fields >> type >> row.group)) return false;
    if (type == "A") {
      if (!next.account.empty() || row.group.size() > 256 || !DecodeHex(row.group, &next.account) || fields >> extra) return false;
      continue;
    }
    if (std::find(kGroups.begin(), kGroups.end(), row.group) == kGroups.end()) return false;
    if (type == "P") {
      double ms = 0;
      if (!(fields >> ms) || fields >> extra || !std::isfinite(ms) || ms < 0 || ms > 60000) return false;
      next.provider_ms[row.group] += ms;
      continue;
    }
    if (type == "G") {
      std::string id, region, name;
      if (!(fields >> id >> region >> name) || fields >> extra || !DecodeHex(id, &row.id)
          || !DecodeHex(region, &row.region) || !DecodeHex(name, &row.name)) return false;
      row_regions[row.group + ":" + row.id] = row.region;
      next.regions[row.region] = row.name;
      continue;
    }
    if (type == "C") {
      if (row.group != "battlepass" || next.battle_pass_end != 0
          || !(fields >> next.battle_pass_end) || next.battle_pass_end <= 0 || fields >> extra) return false;
      continue;
    }
    if (type == "E") {
      if (fields >> extra) {
        if (!DecodeHex(extra, &next.error_details[row.group]) || fields >> extra) return false;
      }
      next.errors.insert(row.group);
      continue;
    }
    std::string id, name;
    std::string reason;
    if ((type != "R" && type != "D") || !(fields >> id >> name >> row.current >> row.target >> row.state >> row.next_time))
      reason = "Malformed numeric fields: " + line.substr(std::min(line.size(), 5 + row.group.size() + id.size() + name.size()), 128);
    else if (!DecodeHex(id, &row.id) || !DecodeHex(name, &row.name)) reason = "Invalid activity ID or label encoding";
    else if (!std::isfinite(row.current) || !std::isfinite(row.target) || row.current < 0 || row.target < 0
        || row.state < 0 || row.state > 8 || row.next_time < 0) reason = "Activity value outside valid range";
    fields >> std::ws;
    if (!fields.eof() && (!(fields >> row.refill) || !std::isfinite(row.refill) || row.refill < 0))
      reason = "Invalid refill amount";
    fields >> std::ws;
    if (!fields.eof() && (!(fields >> row.order) || fields >> extra)) reason = "Invalid display order";
    if (!reason.empty()) {
      invalid_groups.insert(row.group);
      next.error_details[row.group] = reason + " at snapshot line " + std::to_string(line_number);
      continue;
    }
    if (!ids.insert(type + ":" + row.group + ":" + row.id).second) {
      invalid_groups.insert(row.group);
      next.error_details[row.group] = "Duplicate activity identity at snapshot line " + std::to_string(line_number);
      continue;
    }
    if (next.rows.size() + next.details.size() >= 2048) return false;
    (type == "D" ? next.details : next.rows).push_back(std::move(row));
  }
  // A provider is atomic: do not show partial totals, but retain independent providers.
  next.errors.insert(invalid_groups.begin(), invalid_groups.end());
  std::erase_if(next.rows, [&](const Row& row) { return next.errors.contains(row.group); });
  std::erase_if(next.details, [&](const Row& row) { return next.errors.contains(row.group); });
  std::sort(next.details.begin(), next.details.end(), [](const Row& a, const Row& b) {
    if (a.group != b.group) return a.group < b.group;
    if (a.group == "events") {
      const int a_rank = a.id.find(":medal:") != std::string::npos ? 0 : a.id.find(":trimmed:") != std::string::npos ? 1 : 2;
      const int b_rank = b.id.find(":medal:") != std::string::npos ? 0 : b.id.find(":trimmed:") != std::string::npos ? 1 : 2;
      if (a_rank != b_rank) return a_rank < b_rank;
    }
    return a.id < b.id;
  });
  std::sort(next.rows.begin(), next.rows.end(), [](const Row& a, const Row& b) {
    if (a.group != b.group) return a.group < b.group;
    if (a.group == "weekly" && (a.id == "boosters") != (b.id == "boosters")) return b.id == "boosters";
    if (a.group == "battlepass") {
      const bool am = a.id.starts_with("missions:"), bm = b.id.starts_with("missions:");
      if (am != bm) return !am;
      if (am && a.order != b.order) return a.order < b.order;
    }
    return a.id < b.id;
  });
  for (auto& row : next.rows) {
    if (const auto found = row_regions.find(row.group + ":" + row.id); found != row_regions.end()) row.region = found->second;
  }
  next.received = received;
  *output = std::move(next);
  if (error) error->clear();
  return true;
}

inline bool Fresh(const Snapshot& snapshot, uint64_t now) {
  return snapshot.server_time > 0 && now >= snapshot.received && now - snapshot.received < 5000
         && snapshot.server_time + static_cast<int64_t>((now - snapshot.received) / 1000) < snapshot.daily_reset
         && snapshot.server_time + static_cast<int64_t>((now - snapshot.received) / 1000) < snapshot.weekly_reset;
}
}
