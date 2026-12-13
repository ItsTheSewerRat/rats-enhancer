#pragma once

#include <istream>
#include <optional>
#include <string>
#include <string_view>

namespace endfield::fps {
struct Registrations {
  bool production = false;
  bool debug = false;

  void Observe(std::string_view line) {
    constexpr std::string_view added = "Registered add-on \"";
    constexpr std::string_view removed = "Unregistered add-on \"";
    const auto info = line.find("| INFO  | ");
    if (info == line.npos) return;
    line.remove_prefix(info + sizeof("| INFO  | ") - 1);
    const bool registered = line.starts_with(added);
    if (!registered && !line.starts_with(removed)) return;
    line.remove_prefix(registered ? added.size() : removed.size());
    const auto quote = line.find('"');
    if (quote == line.npos) return;
    const auto name = line.substr(0, quote);
    if (name == "RenoDX: Arknights Endfield") production = registered;
    if (name == "RenoDX: Arknights Endfield (Shader Debug)") debug = registered;
  }
};

struct SessionLog {
  Registrations registrations;
  std::streamoff offset = 0;

  bool Read(std::istream& log, std::string_view marker) {
    if (!log.seekg(offset)) return false;
    auto state = registrations;
    bool matched = marker.empty();
    std::string line;
    auto next = offset;
    while (std::getline(log, line) && !log.eof()) {
      if (!matched && line.find(marker) != line.npos) matched = true;
      state.Observe(line);
      next += static_cast<std::streamoff>(line.size() + 1);
    }
    if (!matched || log.bad()) return false;
    registrations = state;
    offset = next;
    return true;
  }
};

struct Override {
  int target;
  std::optional<int> original;

  bool Update(int current, bool enable, auto write) {
    if (current != target) original.reset();
    if (enable && current != target) {
      if (!write(target)) return false;
      original = current;
    } else if (!enable && original) {
      if (!write(*original)) return false;
      original.reset();
    }
    return true;
  }
};
}  // namespace endfield::fps
