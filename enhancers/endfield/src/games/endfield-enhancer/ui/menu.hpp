#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <string>

#include <renodx/src/utils/settings.hpp>
#include <rats/overlay.hpp>
#include <rats/addon.hpp>
#include "localization/localization.hpp"
#include "../input/shortcuts.hpp"

namespace endfield::menu {

inline bool DrawResetCircle() {
  const float size = ImGui::GetFrameHeight();
  const ImVec2 origin = ImGui::GetCursorScreenPos();
  const bool clicked = ImGui::InvisibleButton("Reset value", ImVec2(size, size));
  ImGui::SetItemTooltip("%s", localization::Translate("Restore default"));
  auto* draw = ImGui::GetWindowDrawList();
  const ImVec2 center(origin.x + size * .5f, origin.y + size * .5f);
  const float radius = size * .23f;
  const ImU32 color = ImGui::GetColorU32(ImGui::IsItemHovered() ? ImGuiCol_Text : ImGuiCol_TextDisabled);
  draw->PathArcTo(center, radius, .6f, 5.5f, 16);
  draw->PathStroke(color, 0, 1.5f);
  const ImVec2 tip(center.x + radius * .71f, center.y - radius * .71f);
  draw->AddTriangleFilled(tip, ImVec2(tip.x - size * .17f, tip.y), ImVec2(tip.x, tip.y - size * .17f), color);
  return clicked;
}

inline bool DrawSetting(renodx::utils::settings::Setting* setting) {
  if (setting->key.starts_with("Shortcut")) return false;
  using renodx::utils::settings::SettingValueType;
  if (setting->value_type == SettingValueType::CUSTOM) {
    ImGui::PushID(setting->key.c_str());
    ImGui::BeginDisabled(setting->is_enabled && !setting->is_enabled());
    const bool changed = setting->on_draw();
    ImGui::EndDisabled();
    ImGui::PopID();
    return changed;
  }
  if (setting->value_type == SettingValueType::TEXT) {
    if (setting->tint) ImGui::PushStyleColor(ImGuiCol_Text, renodx::utils::settings::ImVec4FromHex(*setting->tint));
    ImGui::TextWrapped("%s", localization::Message(setting->label).c_str());
    if (setting->tint) ImGui::PopStyleColor();
    return false;
  }

  bool changed = false;
  const float previous = setting->GetValue();
  auto* binding = shortcuts::FindBinding(setting->binding);
  ImGui::PushID(setting->key.c_str());
  ImGui::BeginDisabled(setting->is_enabled && !setting->is_enabled());
  if (ImGui::BeginTable("control", binding ? 3 : 2, ImGuiTableFlags_SizingStretchProp)) {
    ImGui::TableSetupColumn("Setting", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("Reset", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight());
    if (binding) ImGui::TableSetupColumn("Shortcut", ImGuiTableColumnFlags_WidthFixed, 96.f);
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    if (setting->labels.size() == 2 && setting->labels[0] == "Off" && setting->labels[1] == "On") {
      bool enabled = setting->value_as_int != 0;
      if (ImGui::Checkbox(localization::Label(setting->label.c_str()).c_str(), &enabled)) {
        setting->Set(enabled ? 1.f : 0.f);
        changed = true;
      }
    } else {
      ImGui::SetNextItemWidth(std::max(1.f, ImGui::GetContentRegionAvail().x * .52f));
      if (!setting->labels.empty()) {
        changed = ImGui::SliderInt(localization::Label(setting->label.c_str()).c_str(), &setting->value_as_int, 0,
            static_cast<int>(setting->labels.size()) - 1,
            localization::Translate(setting->labels[std::clamp(setting->value_as_int, 0, static_cast<int>(setting->labels.size()) - 1)]),
            ImGuiSliderFlags_NoInput);
      } else if (setting->value_type == SettingValueType::INTEGER) {
        changed = ImGui::SliderInt(localization::Label(setting->label.c_str()).c_str(), &setting->value_as_int,
            static_cast<int>(setting->min), static_cast<int>(setting->GetMax()), localization::Translate(setting->format), ImGuiSliderFlags_AlwaysClamp);
      } else {
        changed = ImGui::SliderFloat(localization::Label(setting->label.c_str()).c_str(), &setting->value,
            setting->min, setting->max, localization::Translate(setting->format),
            ImGuiSliderFlags_AlwaysClamp | (setting->is_logarithmic ? ImGuiSliderFlags_Logarithmic : 0));
      }
    }
    if (changed) setting->on_change();
    if (!setting->tooltip.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
      ImGui::SetTooltip("%s", localization::Translate(setting->tooltip));
    ImGui::TableNextColumn();
    if (setting->can_reset) {
      ImGui::BeginDisabled(setting->GetValue() == setting->default_value);
      if (DrawResetCircle()) {
        setting->Set(setting->default_value);
        setting->on_change();
        changed = true;
      }
      ImGui::EndDisabled();
    }
    if (binding) {
      ImGui::TableNextColumn();
      shortcuts::DrawBinding(binding);
    }
    ImGui::EndTable();
  }
  if (changed) {
    {
      const std::unique_lock lock(renodx::utils::mutex::global_mutex);
      setting->Write();
    }
    setting->on_change_value(previous, setting->GetValue());
  }
  ImGui::EndDisabled();
  ImGui::PopID();
  return changed;
}

inline void Draw(reshade::api::effect_runtime* runtime, const renodx::utils::settings::Settings& settings) {
  static char search[128] = {};
  const auto matches = [&](const std::string& text) {
    return search[0] == 0 || std::search(text.begin(), text.end(), std::begin(search), std::begin(search) + std::char_traits<char>::length(search), [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); }) != text.end();
  };
  const auto matches_setting = [&](const auto* setting) {
    return matches(setting->label + " " + setting->section + " " + setting->tooltip + " " + setting->key)
           || matches(localization::Message(setting->label) + " "
                      + localization::Translate(setting->section) + " " + localization::Message(setting->tooltip));
  };
  static int page = 0;
  const rats::ui::Page pages[] = {
      {localization::Translate("System & About"), 0xA6B1C2},
      {localization::Translate("UI"), 0x4EA8DE},
      {localization::Translate("Graphics"), 0x77B99A},
      {localization::Translate("Entities"), 0xD8B46A},
      {localization::Translate("Patches"), 0xAE91D5}};
  constexpr struct {
    const char* name;
    int page;
  } sections[] = {
      {"Frame Rate", 2},
      {"Ambient Occlusion", 2},
      {"Screen Space Reflections", 2},
      {"Geometry", 2},
      {"Depth of Field", 2},
      {"Shared Facilities", 3},
      {"UI Visibility", 1},
      {"Uncensor", 4},
        {"Camera", 4}};

  rats::ui::Frame frame;
  rats::ui::Navigation(page, search, pages, localization::Translate("Search all settings..."), localization::Translate("Clear search"));
  ImGui::Spacing();
  const auto in_section = [](const renodx::utils::settings::Setting* setting, const char* section) {
    return setting->section == section;
  };
  bool changed = false;
  bool found = false;
  if (page == 0 || search[0]) {
    rats::ui::SystemExtensions extra;
    extra.translate = localization::Translate;
    extra.component_rows = [] {
      rats::ui::CopyableRow("RenoDX Endfield", rats::ui::LoadedVersion(endfield::RendererAddon()).c_str());
      rats::ui::CopyableRow("Streamline", rats::ui::LoadedVersion(GetModuleHandleW(L"sl.interposer.dll")).c_str());
      rats::ui::CopyableRow("NVIDIA DLSS", rats::ui::LoadedVersion(GetModuleHandleW(L"nvngx_dlss.dll")).c_str());
    };
    extra.credit_rows = [] {
      rats::ui::CopyableRow("RankFTW", localization::Translate("ReLimiter"));
      rats::ui::CopyableRow("EightySixK", localization::Translate("Original FPS Unlocker and Graphical Enhancement Tool"));
    };
    extra.runtime_search = "RenoDX Endfield Streamline NVIDIA DLSS";
    extra.after_about = [] { ImGui::TextWrapped("Built %s at %s", __DATE__, __TIME__); };
    extra.credit_search = "RankFTW ReLimiter EightySixK FPS Unlocker";
    found = rats::ui::SystemPage(runtime, search, extra);
  }
  for (const auto& section : sections) {
    if (search[0] == 0 && section.page != page) continue;
    bool has_match = false;
    for (auto* setting : settings) {
      if (!in_section(setting, section.name) || (setting->is_visible && !setting->is_visible())) continue;
      if (matches_setting(setting)) {
        has_match = true;
        break;
      }
    }
    if (!has_match) continue;
    found = true;
    ImGui::PushID(search[0] != 0 ? "search" : "page");
    for (const auto color : {ImGuiCol_FrameBg, ImGuiCol_FrameBgHovered, ImGuiCol_FrameBgActive,
             ImGuiCol_CheckMark, ImGuiCol_SliderGrab, ImGuiCol_SliderGrabActive,
             ImGuiCol_Header, ImGuiCol_HeaderHovered, ImGuiCol_HeaderActive})
      ImGui::PushStyleColor(color, rats::ui::TintColor(color, pages[section.page].tint));
    ImGui::SeparatorText(localization::Translate(section.name));
    for (auto* setting : settings) {
      if (!in_section(setting, section.name) || (setting->is_visible && !setting->is_visible())) continue;
      if (matches_setting(setting)) changed |= DrawSetting(setting);
    }
    ImGui::Spacing();
    ImGui::PopStyleColor(9);
    ImGui::PopID();
  }
  if (!found) ImGui::TextWrapped("%s", localization::Translate("No matching settings. Try minimap, reflections or facilities."));
  if (changed) {
    renodx::utils::settings::SaveSettings();
    renodx::utils::settings::SaveGlobalSettings();
  }
}

}  // namespace endfield::menu
