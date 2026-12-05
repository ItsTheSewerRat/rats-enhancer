// Display-only localization. Engine identifiers and saved configuration remain unchanged.
#pragma once
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

namespace wuwa::i18n {
inline bool chinese = false; // Menu thread only; no work in native feature hooks.
struct TranslationEntry {
  uint64_t hash;
  std::string_view english;
  const char* translated;
  const char* label;
};
#include "wuwa_generated/zh_cn_table.hpp"

constexpr uint64_t Hash(std::string_view text) {
  uint64_t result = 14695981039346656037ULL;
  for (unsigned char c : text) result = (result ^ c) * 1099511628211ULL;
  return result;
}
inline const TranslationEntry* Lookup(std::string_view text) {
  const auto hash = Hash(text);
  const auto* row = std::lower_bound(std::begin(kChinese), std::end(kChinese), hash,
      [](const TranslationEntry& entry, uint64_t value) { return entry.hash < value; });
  for (; row != std::end(kChinese) && row->hash == hash; ++row)
    if (row->english == text) return row;
  return nullptr;
}
inline const char* Tr(const char* text) {
  if (chinese && text) if (const auto* row = Lookup(text)) return row->translated;
  return text;
}
inline const char* Label(const char* text) {
  if (chinese && text && text[0] != '#') if (const auto* row = Lookup(text)) return row->label;
  return text;
}
template<size_t N> const char* Items(const char (&text)[N]) {
  if (chinese) if (const auto* row = Lookup({text, N - 1})) return row->translated;
  return text;
}
inline bool Contains(std::string_view text, std::string_view query) {
  return std::search(text.begin(), text.end(), query.begin(), query.end(),
      [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); }) != text.end();
}
inline bool Matches(std::string_view text, std::string_view query) {
  if (query.empty() || Contains(text, query)) return true;
  if (!chinese) return false;
  // Search phrases are English keyword collections, not persisted localized names.
  // Scan translations only when the query changes, not once per setting per frame.
  static std::string previous;
  static std::vector<std::string_view> matches;
  if (previous != query) {
    previous = query;
    matches.clear();
    for (const auto& row : kChinese)
      if (row.english.find('\0') == row.english.npos && Contains(row.translated, query)) matches.push_back(row.english);
  }
  for (auto match : matches) if (Contains(text, match)) return true;
  return false;
}
inline bool SimplifiedTag(std::string_view tag) {
  while (!tag.empty() && std::isspace(static_cast<unsigned char>(tag.front()))) tag.remove_prefix(1);
  while (!tag.empty() && std::isspace(static_cast<unsigned char>(tag.back()))) tag.remove_suffix(1);
  for (std::string_view prefix : {"zh", "zh-CN", "zh_CN", "zh-SG", "zh_SG", "zh-Hans", "zh_Hans"}) {
    if (tag.size() < prefix.size() || !Contains(tag.substr(0, prefix.size()), prefix)) continue;
    if (tag.size() == prefix.size()) return true;
    if (prefix.size() > 2 && (tag[prefix.size()] == '-' || tag[prefix.size()] == '_')) return true;
  }
  return false;
}
} // namespace wuwa::i18n
