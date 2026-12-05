#pragma once
#include <filesystem>
#include <fstream>
#include "localization/localization.hpp"
#include "camera_tags.hpp"

namespace endfield::camera_saves {
namespace bridge = camera::detail::bookmarks;
namespace freecam = camera::detail::freecam;
inline std::vector<camera::bookmarks::Saved> saves;
inline std::filesystem::path path;
inline bool initialized = false, file_error = false;
inline int selected = -1;
inline char name[128]{};
inline bool relative = false, include_offsets = true, include_rotation_settings = true, include_fov = true;
inline camera::bookmarks::SettingsSession settings_session;
inline char custom_tags[512]{}, search[128]{}, edit_tags[512]{};
inline int coordinate_filter = 0;
inline std::vector<camera::bookmarks::Tag> tag_filters;
inline void CustomTags(const char* text, std::vector<camera::bookmarks::Tag>* tags) {
  std::string input(text);
  size_t start = 0;
  while (start < input.size()) {
    const auto end = input.find(',', start);
    std::string value = input.substr(start, end == std::string::npos ? end : end - start);
    const auto first = value.find_first_not_of(" \t");
    if (first != std::string::npos) {
      value = value.substr(first, value.find_last_not_of(" \t") - first + 1);
      camera::bookmarks::Tag tag{0, value};
      if (std::find(tags->begin(), tags->end(), tag) == tags->end()) tags->push_back(std::move(tag));
    }
    if (end == std::string::npos) break;
    start = end + 1;
  }
}
inline std::string TagLabel(const camera::bookmarks::Tag& tag) {
  if (tag.kind == 1) return localization::Format("Character: {0}", {tag.name});
  if (tag.kind == 2) return localization::Format("Map: {0}", {tag.name});
  return tag.name;
}
inline std::string SaveLabel(const camera::bookmarks::Saved& saved) {
  std::string label = saved.name;
  for (const auto& tag : saved.tags) label += "  [" + TagLabel(tag) + "]";
  return label;
}
inline int message = 0;
inline ULONGLONG submitted = 0;
inline constexpr const char* offset_keys[]{"CameraHeight", "CameraHorizontal", "CameraDistance", "CameraPitch", "CameraYaw", "CameraRoll",
    "CameraHeightEnabled", "CameraHorizontalEnabled", "CameraDistanceEnabled", "CameraPitchEnabled", "CameraYawEnabled", "CameraRollEnabled",
    "CameraFOV", "CameraFirstPersonFOV", "CameraFOVOverride", "CameraFirstPersonFOVOverride"};

inline bool Persist(const std::vector<camera::bookmarks::Saved>& updated) {
  try {
    const auto temporary = path.wstring() + L".tmp";
    std::ofstream out(std::filesystem::path(temporary), std::ios::trunc);
    out.imbue(std::locale::classic());
    camera::bookmarks::Write(out, updated);
    out.close();
    if (!out || !MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return false;
    saves = updated;
    return true;
  } catch (...) { return false; }
}
inline void Poll() {
  if ((!freecam::requested.load() || !freecam::active.load()) && settings_session.parts) {
    for (size_t i = 0; i < std::size(offset_keys); ++i)
      if (settings_session.parts & camera::bookmarks::SettingsPart(i))
        renodx::utils::settings::UpdateSetting(offset_keys[i], settings_session.original[i]);
    settings_session = {};
    renodx::utils::settings::SaveSettings();
  }
  int tag_state = camera_tags::state.load(std::memory_order_acquire);
  if (tag_state == 3 || tag_state == 4) {
    if (tag_state == 3 && freecam::active.load()) {
      bridge::payload.tags.push_back({bridge::payload.relative ? 1u : 2u, camera_tags::name});
      submitted = GetTickCount64();
      bridge::command.store(bridge::Command::Capture, std::memory_order_release);
    } else message = 6;
    camera_tags::state.store(0, std::memory_order_release);
  } else if (tag_state == 1 && GetTickCount64() - submitted > 5000) {
    camera_tags::state.compare_exchange_strong(tag_state, 4, std::memory_order_acq_rel);
  }
  auto command = bridge::command.load(std::memory_order_acquire);
  if (command == bridge::Command::Done) {
    if (bridge::loading) {
      if (!freecam::requested.load() || !freecam::active.load()) {
        bridge::command.store(bridge::Command::Idle, std::memory_order_release);
        message = 3;
        return;
      }
      std::array<float, 16> current{};
      for (size_t i = 0; i < std::size(offset_keys); ++i)
        if (auto* setting = renodx::utils::settings::FindSetting(offset_keys[i])) current[i] = setting->GetValue();
      // Omitted groups also change their enable switches, so restore all groups on exit.
      settings_session.Remember(current, 28u);
      const auto setup = camera::bookmarks::PresetSettings(bridge::payload, current);
      for (size_t i = 0; i < std::size(offset_keys); ++i) {
        auto* setting = renodx::utils::settings::FindSetting(offset_keys[i]);
        if (setting) renodx::utils::settings::UpdateSetting(offset_keys[i], std::clamp(setup[i], setting->min, setting->GetMax()));
      }
      message = 2;
    } else {
      auto updated = saves;
      updated.push_back(bridge::payload);
      if (Persist(updated)) { selected = static_cast<int>(saves.size()) - 1; message = 1; }
      else message = 4;
    }
    bridge::command.store(bridge::Command::Idle, std::memory_order_release);
  } else if (command == bridge::Command::Failed) {
    message = 3;
    bridge::command.store(bridge::Command::Idle, std::memory_order_release);
  } else if ((command == bridge::Command::Capture || command == bridge::Command::Load || command == bridge::Command::Processing)
             && GetTickCount64() - submitted > 5000) {
    // Cancel an unclaimed command, but never race an in-flight game callback.
    if (command != bridge::Command::Processing)
      bridge::command.compare_exchange_strong(command, bridge::Command::Failed, std::memory_order_acq_rel);
    message = 5;
  }
}
inline bool Draw() {
  if (!initialized) {
    initialized = true;
    try {
      wchar_t module[MAX_PATH]{};
      const DWORD length = GetModuleFileNameW(runtime_status::addon_module, module, MAX_PATH);
      if (!length || length >= MAX_PATH) throw std::runtime_error("Camera save path unavailable");
      path = std::filesystem::path(module).parent_path() / L"endfield-camera-positions.txt";
      if (std::filesystem::exists(path)) {
        if (std::filesystem::file_size(path) > 1048576) throw std::runtime_error("Camera save file too large");
        std::ifstream in(path);
        in.imbue(std::locale::classic());
        if (!camera::bookmarks::Read(in, &saves)) throw std::runtime_error("Invalid camera save file");
      }
      if (!saves.empty()) selected = 0;
    } catch (...) { file_error = true; }
  }
  Poll();
  if (file_error) {
    ImGui::TextWrapped("%s", localization::Translate("Could not read saved camera positions. The file has not been changed."));
    return false;
  }
  const bool busy = bridge::command.load(std::memory_order_acquire) != bridge::Command::Idle || camera_tags::state.load() != 0;
  ImGui::BeginDisabled(busy);
  ImGui::InputText(localization::Label("Camera Save Name").c_str(), name, sizeof(name));
  if (ImGui::RadioButton(localization::Label("World Coordinates").c_str(), !relative)) relative = false;
  ImGui::SameLine();
  if (ImGui::RadioButton(localization::Label("Character Coordinates").c_str(), relative)) relative = true;
  ImGui::SetItemTooltip("%s", localization::Translate("Relative to the character's position and facing when loaded."));
  ImGui::Checkbox(localization::Label("Save Position Offsets").c_str(), &include_offsets);
  ImGui::SameLine();
  ImGui::Checkbox(localization::Label("Save Rotation Settings").c_str(), &include_rotation_settings);
  ImGui::SetItemTooltip("%s", localization::Translate("Include pitch, yaw and roll overrides. Camera orientation is always saved."));
  ImGui::Checkbox(localization::Label("Save Field of View").c_str(), &include_fov);
  ImGui::InputText(localization::Label("Custom Tags").c_str(), custom_tags, sizeof(custom_tags));
  ImGui::SetItemTooltip("%s", localization::Translate("Separate tags with commas. The character or map tag is added automatically."));
  bool duplicate = false;
  for (const auto& saved : saves) if (saved.name == name) duplicate = true;
  ImGui::BeginDisabled(!freecam::active.load() || !name[0] || duplicate || saves.size() >= 128);
  if (ImGui::Button(localization::Label("Save Camera Position").c_str())) {
    bridge::payload = {};
    bridge::payload.name = name;
    bridge::payload.relative = relative;
    bridge::payload.parts = 3u | (unsigned(include_offsets) << 2) | (unsigned(include_rotation_settings) << 3) | (unsigned(include_fov) << 4);
    CustomTags(custom_tags, &bridge::payload.tags);
    for (size_t i = 0; i < std::size(offset_keys); ++i)
      if (auto* setting = renodx::utils::settings::FindSetting(offset_keys[i])) bridge::payload.offsets[i] = setting->GetValue();
    bridge::loading = false;
    submitted = GetTickCount64();
    message = 0;
    if (camera::bookmarks::Valid(bridge::payload) && bridge::payload.tags.size() < 16) {
      camera_tags::relative = relative;
      camera_tags::state.store(1, std::memory_order_release);
    } else message = 7;
  }
  ImGui::EndDisabled();
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ImGui::SetTooltip("%s", localization::Translate("Save the active freecam view under a unique name."));
  ImGui::Separator();
  ImGui::InputText(localization::Label("Search Camera Saves").c_str(), search, sizeof(search));
  if (ImGui::RadioButton(localization::Label("All Coordinates").c_str(), coordinate_filter == 0)) coordinate_filter = 0;
  ImGui::SameLine();
  if (ImGui::RadioButton(localization::Label("World Only").c_str(), coordinate_filter == 1)) coordinate_filter = 1;
  ImGui::SameLine();
  if (ImGui::RadioButton(localization::Label("Character Only").c_str(), coordinate_filter == 2)) coordinate_filter = 2;
  if (ImGui::BeginCombo(localization::Label("Filter Tags").c_str(), localization::Translate(tag_filters.empty() ? "All Tags" : "Selected Tags"))) {
    std::vector<camera::bookmarks::Tag> available;
    for (const auto& saved : saves)
      for (const auto& tag : saved.tags)
        if (std::find(available.begin(), available.end(), tag) == available.end()) available.push_back(tag);
    std::sort(available.begin(), available.end(), [](const auto& a, const auto& b) { return a.kind != b.kind ? a.kind < b.kind : a.name < b.name; });
    for (size_t i = 0; i < available.size(); ++i) {
      auto found = std::find(tag_filters.begin(), tag_filters.end(), available[i]);
      bool checked = found != tag_filters.end();
      ImGui::PushID(static_cast<int>(i));
      if (ImGui::Checkbox(TagLabel(available[i]).c_str(), &checked)) {
        if (checked) tag_filters.push_back(available[i]);
        else tag_filters.erase(found);
      }
      ImGui::PopID();
    }
    ImGui::EndCombo();
  }
  ImGui::SetItemTooltip("%s", localization::Translate("Show saves matching every selected tag."));
  for (const auto& tag : tag_filters) ImGui::TextUnformatted(TagLabel(tag).c_str());
  if (ImGui::Button(localization::Label("Clear Filters").c_str())) { tag_filters.clear(); search[0] = 0; coordinate_filter = 0; }
  if (ImGui::BeginListBox(localization::Label("Saved Camera Positions").c_str(), ImVec2(-1, ImGui::GetTextLineHeightWithSpacing() * 6))) {
    bool any = false;
    for (size_t i = 0; i < saves.size(); ++i) {
      if (!camera::bookmarks::Matches(saves[i], coordinate_filter, search, tag_filters)) continue;
      any = true;
      ImGui::PushID(static_cast<int>(i));
      if (ImGui::Selectable(SaveLabel(saves[i]).c_str(), selected == static_cast<int>(i))) selected = static_cast<int>(i);
      ImGui::SetItemTooltip("%s", SaveLabel(saves[i]).c_str());
      ImGui::PopID();
    }
    if (!any) ImGui::TextUnformatted(localization::Translate("No matching camera saves."));
    ImGui::EndListBox();
  }
  if (selected >= 0 && camera::bookmarks::Matches(saves[selected], coordinate_filter, search, tag_filters)) {
    const auto saved = saves[selected];
    ImGui::TextUnformatted(localization::Translate(saved.relative ? "Character Coordinates" : "World Coordinates"));
    if (saved.parts & 1u) ImGui::Text("%s", localization::Printf("Position: %.2f, %.2f, %.2f m", saved.pose.position.x, saved.pose.position.y, saved.pose.position.z).c_str());
    if (saved.parts & 2u) ImGui::Text("%s", localization::Printf("Rotation: %.1f, %.1f, %.1f degrees", saved.pose.pitch, saved.pose.yaw, saved.pose.roll).c_str());
    if (saved.parts & 4u) ImGui::TextUnformatted(localization::Translate("Includes position offsets and their toggles."));
    if (saved.parts & 8u) ImGui::TextUnformatted(localization::Translate("Includes rotation settings and their toggles."));
    if (saved.parts & 16u) ImGui::TextUnformatted(localization::Translate("Includes field of view and its toggles."));
    if (ImGui::Button(localization::Label("Edit Tags").c_str())) {
      std::string text;
      for (const auto& tag : saved.tags) if (tag.kind == 0) { if (!text.empty()) text += ", "; text += tag.name; }
      std::snprintf(edit_tags, sizeof(edit_tags), "%s", text.c_str());
      ImGui::OpenPopup("edit-camera-tags");
    }
    if (ImGui::BeginPopup("edit-camera-tags")) {
      ImGui::InputText(localization::Label("Custom Tags").c_str(), edit_tags, sizeof(edit_tags));
      if (ImGui::Button(localization::Label("Apply Tags").c_str())) {
        auto updated = saves;
        auto& tags = updated[selected].tags;
        std::erase_if(tags, [](const auto& tag) { return tag.kind == 0; });
        CustomTags(edit_tags, &tags);
        if (!camera::bookmarks::Valid(updated[selected])) message = 7;
        else if (!Persist(updated)) message = 4;
        ImGui::CloseCurrentPopup();
      }
      ImGui::EndPopup();
    }
    ImGui::BeginDisabled(camera::unavailable);
    if (ImGui::Button(localization::Label("Load Camera Position").c_str())) {
      bridge::payload = saved;
      bridge::loading = true;
      submitted = GetTickCount64();
      message = 0;
      freecam::requested.store(true);
      bridge::command.store(bridge::Command::Load, std::memory_order_release);
    }
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("%s", localization::Translate("Load into freecam. Saved settings revert on exit; movement controls stay unchanged."));
    ImGui::SameLine();
    if (ImGui::Button(localization::Label("Delete Camera Position").c_str())) ImGui::OpenPopup("delete-camera-save");
    if (ImGui::BeginPopup("delete-camera-save")) {
      ImGui::TextUnformatted(saved.name.c_str());
      if (ImGui::Button(localization::Label("Confirm Delete").c_str())) {
        auto updated = saves;
        updated.erase(updated.begin() + selected);
        if (Persist(updated)) { selected = saves.empty() ? -1 : 0; message = 0; }
        else message = 4;
        ImGui::CloseCurrentPopup();
      }
      ImGui::EndPopup();
    }
  }
  ImGui::EndDisabled();
  switch (message) {
    case 1: ImGui::TextUnformatted(localization::Translate("Camera position saved.")); break;
    case 2: ImGui::TextUnformatted(localization::Translate("Camera position loaded.")); break;
    case 3: ImGui::TextWrapped("%s", localization::Translate("Camera operation failed. Check that freecam and the character are available.")); break;
    case 4: ImGui::TextWrapped("%s", localization::Translate("Could not write camera positions. Existing saves were preserved.")); break;
    case 6: ImGui::TextWrapped("%s", localization::Translate("Could not read the character or map name. Try saving again in gameplay.")); break;
    case 7: ImGui::TextWrapped("%s", localization::Translate("Use up to 15 short custom tags.")); break;
    case 5: ImGui::TextUnformatted(localization::Translate("Waiting for the game camera. Exit freecam to cancel.")); break;
  }
  return false;
}
}
