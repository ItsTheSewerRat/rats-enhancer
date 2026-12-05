#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <string>

#include "../../../utils/settings.hpp"
#include "localization/localization.hpp"
#include "../input/shortcuts.hpp"

namespace endfield::menu {

// Navigation and compact controls follow the reworked WuWa Enhancer menu.
inline ImVec4 TintColor(ImGuiCol style, uint32_t tint) {
  const ImVec4 accent(((tint >> 16) & 255) / 255.f, ((tint >> 8) & 255) / 255.f, (tint & 255) / 255.f, 1.f);
  auto color = ImGui::GetStyleColorVec4(style);
  float hue, saturation, value, accent_hue, accent_saturation, accent_value;
  ImGui::ColorConvertRGBtoHSV(accent.x, accent.y, accent.z, accent_hue, accent_saturation, accent_value);
  ImGui::ColorConvertRGBtoHSV(color.x, color.y, color.z, hue, saturation, value);
  ImGui::ColorConvertHSVtoRGB(accent_hue, saturation, value, color.x, color.y, color.z);
  return color;
}

inline void DrawLink(const char* label, const char* url, uint32_t color, int remaining) {
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 5.f);
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.f);
  ImGui::PushStyleColor(ImGuiCol_Border, TintColor(ImGuiCol_SliderGrab, color));
  ImGui::PushStyleColor(ImGuiCol_Button, TintColor(ImGuiCol_Button, color));
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, TintColor(ImGuiCol_ButtonHovered, color));
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, TintColor(ImGuiCol_ButtonActive, color));
  const float width = std::max(1.f, (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x * (remaining - 1)) / remaining);
  if (ImGui::Button(localization::Label(label).c_str(), ImVec2(width, ImGui::GetFrameHeight() + 12.f)))
    ShellExecuteA(nullptr, "open", url, nullptr, nullptr, SW_SHOWNORMAL);
  ImGui::SetItemTooltip("%s", url);
  ImGui::PopStyleColor(4);
  ImGui::PopStyleVar(2);
}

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

inline void Draw(const renodx::utils::settings::Settings& settings) {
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
  constexpr const char* pages[] = {"System & About", "UI", "Graphics", "Entities", "Patches"};
  constexpr uint32_t page_colors[] = {0xA6B1C2, 0x4EA8DE, 0x77B99A, 0xD8B46A, 0xAE91D5};
  constexpr struct {
    const char* name;
    int page;
  } sections[] = {
      {"Runtime Information", 0},
      {"About", 0},
      {"Links", 0},
      {"Ambient Occlusion", 2},
      {"Screen Space Reflections", 2},
      {"Geometry", 2},
      {"Depth of Field", 2},
      {"Shared Facilities", 3},
      {"UI Visibility", 1},
      {"Uncensor", 4},
        {"Camera", 4}};

  ImGui::PushID("EndfieldEnhancerMenu");
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 2.f);
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.f, 2.f));
  ImGui::SetNextItemWidth(-1.f);
  ImGui::InputTextWithHint("##search", localization::Translate("Search all settings..."), search, IM_ARRAYSIZE(search));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.f);
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.f, 3.f));
  ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(.5f, .5f));
  std::array<float, std::size(pages)> widths;
  const float spacing = ImGui::GetStyle().ItemInnerSpacing.x;
  const float available_width = std::max(1.f, ImGui::GetContentRegionAvail().x);
  float minimum_width = spacing * (std::size(pages) - 1);
  for (size_t i = 0; i < std::size(pages); ++i) {
    widths[i] = ImGui::CalcTextSize(localization::Translate(pages[i])).x + ImGui::GetStyle().FramePadding.x * 2.f;
    minimum_width += widths[i];
  }
  if (search[0] != 0) {
    if (ImGui::SmallButton(localization::Label("Clear search").c_str())) search[0] = 0;
  } else {
    const bool overflow = minimum_width > available_width;
    const float extra_width = std::max(0.f, available_width - minimum_width) / std::size(pages);
    const float height = ImGui::GetFrameHeight() + (overflow ? ImGui::GetStyle().ScrollbarSize : 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 0.f);
    ImGui::SetNextWindowContentSize(ImVec2(std::max(minimum_width, available_width), ImGui::GetFrameHeight()));
    if (ImGui::BeginChild("Pages", ImVec2(available_width, height), ImGuiChildFlags_None,
            ImGuiWindowFlags_NoBackground | (overflow ? ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_AlwaysHorizontalScrollbar : ImGuiWindowFlags_NoScrollbar))) {
      if (!overflow) ImGui::SetScrollX(0.f);
      for (int i = 0; i < static_cast<int>(std::size(pages)); ++i) {
        if (i != 0) ImGui::SameLine(0.f, spacing);
        ImGui::PushStyleColor(ImGuiCol_Button, TintColor(page == i ? ImGuiCol_TabSelected : ImGuiCol_Tab, page_colors[i]));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, TintColor(ImGuiCol_TabHovered, page_colors[i]));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, TintColor(ImGuiCol_TabSelected, page_colors[i]));
        if (ImGui::Button(localization::Label(pages[i]).c_str(), ImVec2(widths[i] + extra_width, ImGui::GetFrameHeight()))) page = i;
        ImGui::PopStyleColor(3);
      }
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
  }
  ImGui::PopStyleVar(3);
  ImGui::Spacing();
  const auto in_section = [](const renodx::utils::settings::Setting* setting, const char* section) {
    return setting->section == section;
  };
  bool changed = false;
  bool found = false;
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
      ImGui::PushStyleColor(color, TintColor(color, page_colors[section.page]));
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
  ImGui::PopStyleVar(2);
  ImGui::PopID();
}

}  // namespace endfield::menu
