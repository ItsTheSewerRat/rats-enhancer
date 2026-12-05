#pragma once

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace renodx::mods::native_menu {

inline std::string Hex(const std::string_view value) {
  constexpr char digits[] = "0123456789abcdef";
  std::string result;
  result.reserve(value.size() * 2);
  for (const unsigned char byte : value) {
    result += digits[byte >> 4];
    result += digits[byte & 15];
  }
  return result;
}

// This is the renderer-independent row contract. The Endfield backend supports
// text, toggle, number, choice, key and action; extensions can add named kinds.
struct Row {
  std::string id = {};
  std::string page = {};
  std::string section = {};
  std::string label = {};
  std::string kind = "text";
  double value = 0;
  double min = 0;
  double max = 1;
  double step = 1;
  std::string display = {};
  std::string tip = {};
  bool enabled = true;
  bool reset = false;
  std::vector<std::string> options = {};
  double default_value = 0;
  std::function<void(double)> set = {};
  // Auxiliary rows belong to a popup/extension, outside the searchable list.
  bool auxiliary = false;
  bool initially_expanded = true;
};

class Menu {
 public:
  explicit Menu(std::vector<std::string> pages) : pages_(std::move(pages)) {
    if (pages_.empty()) throw std::invalid_argument("A menu needs at least one page");
    for (const auto& page : pages_) {
      if (page.empty() || page.find_first_of("\r\n") != std::string::npos || !page_ids_.insert(page).second) throw std::invalid_argument("Menu page IDs must be unique and nonempty");
    }
    selected_page = pages_.front();
  }

  std::string selected_page;
  std::string search_query;
  bool visible = false;
  uint64_t acknowledged_edit = 0;

  // Build a complete snapshot before dispatching another event batch. Replacing
  // the registries ensures removed/disabled controls cannot keep stale callbacks.
  void BeginRows() {
    rows_.clear();
    ids_.clear();
    enabled_ids_.clear();
    emitted_sections_.clear();
    edits_.clear();
    resetters_.clear();
  }

  void Add(const Row& row) {
    if (!page_ids_.contains(row.page)) throw std::invalid_argument("Unknown menu page");
    if (row.page != selected_page) return;
    if (row.id.empty() || !ids_.insert(row.id).second) throw std::invalid_argument("Menu row IDs must be unique and nonempty");
    if (row.kind.empty() || row.kind.find_first_not_of("abcdefghijklmnopqrstuvwxyz_") != std::string::npos)
      throw std::invalid_argument("Invalid menu control kind");
    if (!std::isfinite(row.value) || !std::isfinite(row.min) || !std::isfinite(row.max)
        || !std::isfinite(row.step) || !std::isfinite(row.default_value) || row.min > row.max)
      throw std::invalid_argument("Invalid menu numeric range");
    if (row.kind == "number" && row.step <= 0) throw std::invalid_argument("Numeric steps must be positive");
    if (row.kind == "choice" && row.options.empty()) throw std::invalid_argument("Choices need options");
    if (row.enabled) enabled_ids_.insert(row.id);
    const auto wire = Hex(row.id);
    if (row.set && row.enabled) {
      edits_[wire] = [row](const std::string& input) {
        double parsed = 0;
        const auto result = std::from_chars(input.data(), input.data() + input.size(), parsed);
        if (result.ec != std::errc{} || result.ptr != input.data() + input.size() || !std::isfinite(parsed)
            || parsed < row.min || parsed > row.max) return;
        if (row.kind == "toggle" || row.kind == "choice") {
          if (parsed != std::round(parsed)) return;
        }
        if (row.kind == "toggle" && parsed != 0 && parsed != 1) return;
        if (row.kind == "choice" && (parsed < 0 || parsed >= row.options.size())) return;
        row.set(parsed);
      };
      if (row.reset) resetters_[wire] = [row] { row.set(row.default_value); };
    }
    if (row.auxiliary) {
      Append(row, wire);
      return;
    }
    std::string match = row.section + " " + row.label;
    std::transform(match.begin(), match.end(), match.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (!search_query.empty() && match.find(search_query) == std::string::npos) return;
    if (!row.section.empty()) {
      const auto section = Hex(row.page + "/" + row.section);
      auto [expanded, inserted] = expanded_sections_.try_emplace(section, row.initially_expanded);
      if (emitted_sections_.insert(section).second) {
        Append(Row{.page = row.page, .label = row.section, .kind = "section", .value = expanded->second ? 1. : 0.}, "section:" + section);
      }
      if (!expanded->second && search_query.empty()) return;
    }
    Append(row, wire);
  }

  // Call after Add for a key/action/custom control. IDs are caller-facing, not hex.
  void OnAction(const std::string& id, std::function<void(const std::string&)> action) {
    if (enabled_ids_.contains(id)) edits_[Hex(id)] = std::move(action);
  }

  void OnReset(const std::string& id, std::function<void()> reset) {
    if (enabled_ids_.contains(id)) resetters_[Hex(id)] = std::move(reset);
  }

  bool Dispatch(const std::string& payload) {
    std::istringstream input(payload);
    std::string line;
    if (!std::getline(input, line) || (line != "0" && line != "1")) return false;
    visible = line == "1";
    bool changed = false;
    while (std::getline(input, line)) {
      std::istringstream action(line);
      uint64_t sequence = 0;
      std::string id, value;
      if (!(action >> sequence >> id) || sequence <= acknowledged_edit) continue;
      std::getline(action >> std::ws, value);
      if (id == "@page") {
        if (page_ids_.contains(value)) {
          selected_page = value;
          // An event from a previous page must never mutate its old controls.
          edits_.clear();
          resetters_.clear();
        }
      } else if (id == "@section") {
        const auto split = value.find(' ');
        if (split != std::string::npos && expanded_sections_.contains(value.substr(0, split)))
          expanded_sections_[value.substr(0, split)] = value.substr(split + 1) == "1";
      } else if (id == "@search") {
        search_query = value;
        std::transform(search_query.begin(), search_query.end(), search_query.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
      } else if (id == "@reset_all") {
        if (value == selected_page)
          for (const auto& [key, reset] : resetters_) reset();
      } else if (value == "reset") {
        if (const auto found = resetters_.find(id); found != resetters_.end()) found->second();
      } else if (const auto found = edits_.find(id); found != edits_.end()) {
        found->second(value);
      }
      acknowledged_edit = sequence;
      changed = true;
    }
    return changed;
  }

  [[nodiscard]] std::string Rows() const { return "{" + rows_ + "}"; }

 private:
  // to_chars is locale independent and preserves small fractional settings.
  static std::string Number(double value) {
    if (!std::isfinite(value)) throw std::invalid_argument("Menu numbers must be finite");
    char buffer[64];
    const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
    if (result.ec != std::errc{}) throw std::invalid_argument("Menu number cannot be encoded");
    return {buffer, result.ptr};
  }

  void Append(const Row& row, const std::string& wire) {
    rows_ += "{id='" + wire + "',page='" + Hex(row.page) + "',section='',label='" + Hex(row.label)
             + "',kind='" + row.kind + "',value=" + Number(row.value) + ",min=" + Number(row.min)
             + ",max=" + Number(row.max) + ",step=" + Number(row.step) + ",reset=" + (row.reset ? "true" : "false")
             + ",auxiliary=" + (row.auxiliary ? "true" : "false") + ",display='" + Hex(row.display) + "',tip='" + Hex(row.tip) + "',enabled=" + (row.enabled ? "true" : "false") + ",options={";
    for (const auto& option : row.options) rows_ += "'" + Hex(option) + "',";
    rows_ += "}},";
  }

  std::vector<std::string> pages_;
  std::set<std::string> page_ids_, ids_, enabled_ids_, emitted_sections_;
  std::map<std::string, bool> expanded_sections_;
  std::map<std::string, std::function<void(const std::string&)>> edits_;
  std::map<std::string, std::function<void()>> resetters_;
  std::string rows_;
};
}  // namespace renodx::mods::native_menu
