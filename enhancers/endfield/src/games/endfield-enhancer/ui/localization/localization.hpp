#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <initializer_list>
#include <iterator>
#include <string>
#include <string_view>

#include "catalogs.generated.hpp"

namespace endfield::localization {
// Persisted by the ordinary enhancer settings system. Catalog order is stable.
inline float language = 0.f;
// UI writes the ordinary binding; the game-thread wheel consumes this snapshot.
inline std::atomic_int native_language = 0;

inline int LanguageIndex() {
  return language >= 0.f && language < std::size(catalogs) ? static_cast<int>(language) : 0;
}

inline const char* Translate(const char* english, float selected) {
  if (english == nullptr || !(selected >= 1.f && selected < std::size(catalogs))) return english;
  const auto& catalog = catalogs[static_cast<size_t>(selected)];
  const auto* end = catalog.entries + catalog.size;
  const auto* entry = std::lower_bound(catalog.entries, end, std::string_view(english),
      [](const Entry& candidate, std::string_view key) { return candidate.english < key; });
  return entry != end && entry->english == english ? entry->translated : english;
}

inline const char* Translate(const char* english) { return Translate(english, language); }

inline const char* Translate(const std::string& english) { return Translate(english.c_str()); }

// Size after translation so long UTF-8 messages cannot be clipped mid-codepoint.
template <typename... Args>
inline std::string Printf(const char* english, Args... args) {
  const char* translated = Translate(english);
  const int size = std::snprintf(nullptr, 0, translated, args...);
  if (size < 0) return english;
  std::string result(static_cast<size_t>(size), '\0');
  std::snprintf(result.data(), result.size() + 1, translated, args...);
  return result;
}

inline std::string HexText(std::string_view value) {
  std::string result;
  result.reserve(value.size() * 2);
  for (const unsigned char c : value) {
    result += "0123456789abcdef"[c >> 4];
    result += "0123456789abcdef"[c & 15];
  }
  return result;
}

// Bridge text is inert hex data. Quotes, newlines, and non-ASCII values can never
// escape into executable Lua. Only the keys used by that renderer are sent.
template <size_t N>
inline std::string LuaTable(const char* const (&keys)[N], int selected) {
  std::string table = "{";
  for (const char* key : keys) {
    table += "['" + HexText(key) + "']='" + HexText(Translate(key, static_cast<float>(selected))) + "',";
  }
  return table + "}";
}

// Numbered fields permit translators to reorder values without interpreting them
// as printf directives, Lua code, or translation keys.
inline std::string Format(const char* english, std::initializer_list<std::string_view> values) {
  const std::string_view pattern(Translate(english));
  std::string result;
  for (size_t i = 0; i < pattern.size(); ++i) {
    if (pattern[i] == '{' && i + 2 < pattern.size() && pattern[i + 2] == '}'
        && pattern[i + 1] >= '0' && pattern[i + 1] <= '9'
        && static_cast<size_t>(pattern[i + 1] - '0') < values.size()) {
      result += *(values.begin() + pattern[i + 1] - '0');
      i += 2;
    } else result += pattern[i];
  }
  return result;
}

// Canonical diagnostics and sampler names remain English internally. Translate
// only exact, registered message shapes at presentation, never substring-replace
// arbitrary user names, native identifiers, paths, or serialized state.
inline std::string Message(std::string_view english, unsigned depth = 0) {
  std::string source(english);
  const char* exact = Translate(source);
  if (exact != source.c_str() || LanguageIndex() == 0 || depth >= 16) return exact;
  for (const auto* pattern : message_patterns) {
    std::array<std::string, 10> fields;
    std::string_view remaining = english;
    std::string_view shape(pattern);
    bool matched = true;
    while (!shape.empty()) {
      const size_t field = shape.find('{');
      const auto prefix = shape.substr(0, field);
      if (!remaining.starts_with(prefix)) { matched = false; break; }
      remaining.remove_prefix(prefix.size());
      if (field == std::string_view::npos) { shape = {}; break; }
      shape.remove_prefix(field);
      const size_t index = shape[1] - '0'; // Validated by the catalog generator.
      shape.remove_prefix(3);
      const auto delimiter = shape.substr(0, shape.find('{'));
      const size_t length = delimiter.empty() ? remaining.size() : remaining.find(delimiter);
      if (length == std::string_view::npos) { matched = false; break; }
      fields[index] = Message(remaining.substr(0, length), depth + 1);
      remaining.remove_prefix(length);
    }
    if (matched && remaining.empty())
      return Format(pattern, {fields[0], fields[1], fields[2], fields[3], fields[4], fields[5], fields[6], fields[7], fields[8], fields[9]});
  }
  return source;
}

// Keep widget identity independent of the displayed language, including existing
// ##/### suffixes. Do not use this for text or printf format strings.
inline std::string Label(const char* english) {
  const std::string_view source(english);
  const auto suffix = source.find("###");
  const auto hidden = source.find("##");
  return std::string(Translate(std::string(source.substr(0, hidden)))) + "###"
         + std::string(suffix == std::string_view::npos ? source : source.substr(suffix + 3));
}
}
