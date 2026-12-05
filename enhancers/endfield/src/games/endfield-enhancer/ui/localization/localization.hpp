#pragma once
#include <string>
namespace endfield::localization {
inline const char* Translate(const char* text) { return text; }
inline const char* Translate(const std::string& text) { return text.c_str(); }
inline std::string Message(const std::string& text) { return text; }
inline std::string Label(const char* text) { return text; }
}  // namespace endfield::localization
