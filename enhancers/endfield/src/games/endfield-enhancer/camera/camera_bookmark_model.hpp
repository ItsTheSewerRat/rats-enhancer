#pragma once
#include <array>
#include <cctype>
#include <iomanip>
#include <istream>
#include <ostream>
#include <string>
#include <vector>
#include "camera_math.hpp"

namespace endfield::camera::bookmarks {
struct Pose {
  Vec3 position{};
  float yaw = 0, pitch = 0, roll = 0;
};
struct Tag {
  unsigned kind = 0; // Custom, character, map.
  std::string name;
  bool operator==(const Tag&) const = default;
};
struct Saved {
  std::string name;
  bool relative = false;
  unsigned parts = 31; // Pose always included; optional position offsets and rotation settings.
  Pose pose;
  std::array<float, 16> offsets{0,0,0,0,0,0,0,0,0,0,0,0,60,60,0,0};
  std::vector<Tag> tags;
};
inline bool Valid(const Saved& saved) {
  if (saved.name.empty() || saved.name.size() > 127 || saved.name.find_first_of("\r\n") != std::string::npos
      || (saved.parts & 3u) != 3u || (saved.parts & ~31u) || !Finite(saved.pose.position)
      || !std::isfinite(saved.pose.yaw) || !std::isfinite(saved.pose.pitch) || !std::isfinite(saved.pose.roll)
      || std::abs(saved.pose.pitch) > 89.f) return false;
  for (size_t i = 0; i < saved.offsets.size(); ++i)
    if (!std::isfinite(saved.offsets[i]) || (((i >= 6 && i < 12) || i >= 14) && saved.offsets[i] != 0.f && saved.offsets[i] != 1.f)) return false;
  if (saved.offsets[12] < 20 || saved.offsets[12] > 120 || saved.offsets[13] < 20 || saved.offsets[13] > 120) return false;
  if (saved.tags.size() > 16) return false;
  for (const auto& tag : saved.tags)
    if (tag.kind > 2 || tag.name.empty() || tag.name.size() > 127 || tag.name.find_first_of("\r\n") != std::string::npos) return false;
  return true;
}
inline unsigned SettingsPart(size_t index) { return index >= 12 ? 16u : (index % 6 < 3 ? 4u : 8u); }
// A preset is a complete override selection: omitted groups are disabled.
inline std::array<float, 16> PresetSettings(const Saved& saved, const std::array<float, 16>& current) {
  auto result = current;
  for (size_t i = 0; i < result.size(); ++i) {
    if (saved.parts & SettingsPart(i)) result[i] = saved.offsets[i];
    else if ((i >= 6 && i < 12) || i >= 14) result[i] = 0.f;
  }
  return result;
}
struct SettingsSession {
  std::array<float, 16> original{};
  unsigned parts = 0;
  void Remember(const std::array<float, 16>& current, unsigned included) {
    if (!parts) original = current;
    parts |= included & 28u;
  }
};
inline bool Matches(const Saved& saved, int coordinate_filter, const std::string& search, const std::vector<Tag>& filters) {
  if ((coordinate_filter == 1 && saved.relative) || (coordinate_filter == 2 && !saved.relative)) return false;
  for (const auto& tag : filters)
    if (std::find(saved.tags.begin(), saved.tags.end(), tag) == saved.tags.end()) return false;
  std::string text = saved.name;
  for (const auto& tag : saved.tags) text += " " + tag.name;
  auto lower = [](unsigned char c) { return static_cast<char>(std::tolower(c)); };
  std::transform(text.begin(), text.end(), text.begin(), lower);
  std::string needle = search;
  std::transform(needle.begin(), needle.end(), needle.begin(), lower);
  return text.find(needle) != std::string::npos;
}
// Character space follows horizontal facing, preserving the world's vertical axis.
inline Pose Relative(Pose pose, Vec3 origin, float yaw) {
  pose.position = Rotate(AxisAngle({0, 1, 0}, -yaw), pose.position + origin * -1.f);
  pose.yaw = std::remainder(pose.yaw - yaw, 360.f);
  return pose;
}
inline Pose World(Pose pose, Vec3 origin, float yaw) {
  pose.position = origin + Rotate(AxisAngle({0, 1, 0}, yaw), pose.position);
  pose.yaw = std::remainder(pose.yaw + yaw, 360.f);
  return pose;
}
inline void Write(std::ostream& out, const std::vector<Saved>& saves) {
  out << "ENDFIELD_CAMERAS 3 " << saves.size() << '\n' << std::setprecision(9);
  for (const auto& saved : saves) {
    out << std::quoted(saved.name) << ' ' << saved.relative << ' ' << saved.parts << ' '
        << saved.pose.position.x << ' ' << saved.pose.position.y << ' ' << saved.pose.position.z << ' '
        << saved.pose.yaw << ' ' << saved.pose.pitch << ' ' << saved.pose.roll;
    for (float value : saved.offsets) out << ' ' << value;
    out << ' ' << saved.tags.size();
    for (const auto& tag : saved.tags) out << ' ' << tag.kind << ' ' << std::quoted(tag.name);
    out << '\n';
  }
}
inline bool Read(std::istream& in, std::vector<Saved>* saves) {
  std::string magic;
  unsigned version = 0, count = 0;
  if (!(in >> magic >> version >> count) || magic != "ENDFIELD_CAMERAS" || (version < 1 || version > 3) || count > 128) return false;
  std::vector<Saved> result;
  for (unsigned i = 0; i < count; ++i) {
    Saved saved;
    if (!(in >> std::quoted(saved.name) >> saved.relative >> saved.parts
             >> saved.pose.position.x >> saved.pose.position.y >> saved.pose.position.z
             >> saved.pose.yaw >> saved.pose.pitch >> saved.pose.roll)) return false;
    for (size_t j = 0; j < (version < 3 ? 12u : saved.offsets.size()); ++j) if (!(in >> saved.offsets[j])) return false;
    if (version == 2 && (saved.parts & ~15u)) return false;
    if (version == 1) {
      if (!saved.parts || (saved.parts & ~7u)) return false;
      saved.parts = 3u | ((saved.parts & 4u) ? 12u : 0u);
    } else {
      unsigned tags = 0;
      if (!(in >> tags) || tags > 16) return false;
      for (unsigned j = 0; j < tags; ++j) {
        Tag tag;
        if (!(in >> tag.kind >> std::quoted(tag.name))) return false;
        saved.tags.push_back(std::move(tag));
      }
    }
    if (!Valid(saved)) return false;
    result.push_back(std::move(saved));
  }
  in >> std::ws;
  if (!in.eof()) return false;
  *saves = std::move(result);
  return true;
}
}
