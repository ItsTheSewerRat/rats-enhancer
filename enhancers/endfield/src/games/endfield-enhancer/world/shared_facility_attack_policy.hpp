#pragma once

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <string_view>
#include <utility>
#include <vector>

namespace endfield::shared_facilities::combat {
struct World {
  uintptr_t entities = 0;
  uintptr_t types = 0;
  bool operator==(const World&) const = default;
};
static_assert(sizeof(World) == 16);

struct Snapshot {
  World world;
  uint64_t expires = 0;
  std::vector<uint64_t> entities;

  bool Blocks(uint64_t entity, World current, uint64_t now) const {
    return world.entities && world.types && world == current && now < expires
           && std::binary_search(entities.begin(), entities.end(), entity);
  }
};

// Lua sends the two UInt32 entity fields separately. Never round a UInt64 ID
// through a Lua floating-point number, and never publish partially parsed data.
inline bool ParseEntities(std::string_view text, std::vector<uint64_t>* entities) {
  std::vector<uint64_t> parsed;
  while (!text.empty()) {
    uint32_t index = 0, version = 0;
    auto first = std::from_chars(text.data(), text.data() + text.size(), index);
    if (first.ec != std::errc{} || first.ptr == text.data() + text.size() || *first.ptr != ':') return false;
    auto second = std::from_chars(first.ptr + 1, text.data() + text.size(), version);
    if (second.ec != std::errc{} || !index || !version || parsed.size() >= 8192) return false;
    parsed.push_back((uint64_t{version} << 32) | index);
    if (second.ptr == text.data() + text.size()) break;
    if (*second.ptr != ',' || second.ptr + 1 == text.data() + text.size()) return false;
    text.remove_prefix(second.ptr + 1 - text.data());
  }
  std::sort(parsed.begin(), parsed.end());
  parsed.erase(std::unique(parsed.begin(), parsed.end()), parsed.end());
  *entities = std::move(parsed);
  return true;
}
}  // namespace endfield::shared_facilities::combat
