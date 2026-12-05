#pragma once

#include <algorithm>
#include <cctype>
#include <string>

#include "../../../utils/settings.hpp"
#include "localization/localization.hpp"

namespace endfield::menu {

inline bool DrawSetting(renodx::utils::settings::Setting* setting) {
  if (setting->key.starts_with("Shortcut")) return shortcuts::Draw(setting);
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
  bool override_changed = false;
  auto* inline_toggle = (setting->key == "CameraFOV" || setting->key == "CameraFirstPersonFOV")
                            ? renodx::utils::settings::FindSetting(setting->key + "Override")
                        : (setting->key == "FPSLimit" || setting->key == "FrameGenerationFPSLimit" || setting->key == "BackgroundFPSLimit")
                            ? renodx::utils::settings::FindSetting(setting->key + "Enabled")
                        : setting->key == "CameraCombatReturnDelay"
                            ? renodx::utils::settings::FindSetting("CameraCombatReturnDelayEnabled")
                        : setting->key == "CameraZoomLimit" || setting->key == "CameraHeight"
                                || setting->key == "CameraHorizontal" || setting->key == "CameraDistance"
                                || setting->key == "CameraPitch" || setting->key == "CameraYaw" || setting->key == "CameraRoll"
                            ? renodx::utils::settings::FindSetting(setting->key + "Enabled")
                            : nullptr;
  const float previous = setting->GetValue();
  ImGui::PushID(setting->key.c_str());
  ImGui::BeginDisabled(setting->is_enabled && !setting->is_enabled());
  if (ImGui::BeginTable("control", 3, ImGuiTableFlags_SizingStretchProp)) {
    ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.58f);
    ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 0.42f);
    ImGui::TableSetupColumn("Reset", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight());
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    if (inline_toggle) {
      bool enabled = inline_toggle->GetValue() >= .5f;
      if (ImGui::Checkbox("##override", &enabled)) {
        const std::unique_lock lock(renodx::utils::mutex::global_mutex);
        inline_toggle->Set(enabled ? 1.f : 0.f)->Write();
        override_changed = true;
      }
      ImGui::SetItemTooltip("%s", localization::Translate(setting->key == "CameraCombatReturnDelay"
                                                              ? "Delay returning to the selected gameplay view. Uncheck to return immediately."
                                                          : setting->key.ends_with("FPSLimit")
                                                              ? "Enable FPS limit."
                                                          : setting->key == "CameraFOV" || setting->key == "CameraFirstPersonFOV"
                                                              ? "Override field of view. Uncheck to use the game's native FoV."
                                                              : "Enable this camera override."));
      ImGui::SameLine();
    }
    ImGui::BeginDisabled(inline_toggle && inline_toggle->GetValue() < .5f);
    ImGui::SetNextItemWidth(-1.f);
    if (!setting->labels.empty()) {
      float required_width = 0.f;
      for (const auto& label : setting->labels) {
        required_width = std::max(required_width, ImGui::CalcTextSize(localization::Translate(label)).x + ImGui::GetStyle().FramePadding.x * 2.f);
      }
      const float width = ImGui::GetContentRegionAvail().x;
      const float spacing = ImGui::GetStyle().ItemSpacing.x;
      const float button_width = (width - spacing * (setting->labels.size() - 1)) / setting->labels.size();
      if ((setting->labels.size() == 2 && setting->labels[0] == "Off" && setting->labels[1] == "On")
          || button_width >= required_width) {
        for (int i = 0; i < static_cast<int>(setting->labels.size()); ++i) {
          if (i != 0) ImGui::SameLine();
          ImGui::PushID(i);
          ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(
                                                     setting->value_as_int == i ? ImGuiCol_SliderGrabActive : ImGuiCol_FrameBg));
          if (ImGui::Button(localization::Label(setting->labels[i].c_str()).c_str(), ImVec2(button_width, 0.f))) {
            changed = setting->value_as_int != i;
            setting->Set(static_cast<float>(i));
          }
          ImGui::PopStyleColor();
          ImGui::PopID();
        }
      } else if (ImGui::BeginCombo("##value", localization::Translate(setting->labels[std::clamp(setting->value_as_int, 0, static_cast<int>(setting->labels.size()) - 1)]))) {
        for (int i = 0; i < static_cast<int>(setting->labels.size()); ++i) {
          if (ImGui::Selectable(localization::Label(setting->labels[i].c_str()).c_str(), setting->value_as_int == i)) {
            changed = setting->value_as_int != i;
            setting->Set(static_cast<float>(i));
          }
        }
        ImGui::EndCombo();
      }
    } else if (setting->value_type == SettingValueType::INTEGER) {
      changed = ImGui::SliderInt("##value", &setting->value_as_int, static_cast<int>(setting->min), static_cast<int>(setting->GetMax()), localization::Translate(setting->format), ImGuiSliderFlags_AlwaysClamp);
    } else {
      changed = ImGui::SliderFloat("##value", &setting->value, setting->min, setting->max, localization::Translate(setting->format),
                                   ImGuiSliderFlags_AlwaysClamp | (setting->is_logarithmic ? ImGuiSliderFlags_Logarithmic : 0));
    }
    ImGui::EndDisabled();
    if (changed) setting->on_change();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    ImGui::TextWrapped("%s", localization::Translate(setting->label));
    if (!setting->tooltip.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
      ImGui::SetTooltip("%s", localization::Translate(setting->tooltip));
    }
    ImGui::TableNextColumn();
    if (setting->can_reset) {
      ImGui::BeginDisabled(setting->GetValue() == setting->default_value
                           && (!inline_toggle || inline_toggle->GetValue() == inline_toggle->default_value));
      if (ImGui::Button(renodx::utils::icons::View(renodx::utils::icons::UNDO), ImVec2(ImGui::GetFrameHeight(), 0.f))) {
        setting->Set(setting->default_value);
        setting->on_change();
        if (inline_toggle) {
          const std::unique_lock lock(renodx::utils::mutex::global_mutex);
          inline_toggle->Set(inline_toggle->default_value)->Write();
          override_changed = true;
        }
        changed = true;
      }
      ImGui::SetItemTooltip("%s", localization::Translate("Restore default"));
      ImGui::EndDisabled();
    }
    ImGui::EndTable();
  }
  if (changed) {
    {
      const std::unique_lock lock(renodx::utils::mutex::global_mutex);
      setting->Write();
    }
    // Cross-setting callbacks acquire this mutex through shortcuts::Set.
    setting->on_change_value(previous, setting->GetValue());
  }
  ImGui::EndDisabled();
  ImGui::PopID();
  return changed || override_changed;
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
  constexpr const char* pages[] = {"System", "FPS Limiter", "Graphics", "Entities", "Patches", "Camera", "UI", "Keybinds", "Activity Record"};
  constexpr const char* descriptions[] = {
      "Runtime information and addon credits.",
      "Unlock FPS and adjust frame limits.",
      "Adjust rendering quality.",
      "Adjust entity population and visibility.",
      "Puzzle camera and character visibility options.",
      "Adjust camera and first person settings.",
      "Configure the utility wheel and game UI visibility.",
      "Customize keyboard shortcuts.",
      "Configure automatic activity tracking and server reset timers."};
  constexpr struct {
    const char* name;
    int page;
    bool advanced;
  } sections[] = {
      {"About", 0, true},
      {"Runtime Information", 0, false},
      {"Activity Record", 8, false},
      {"Gameplay View", 5, false},
      {"Camera Controls", 5, false},
      {"Saved Camera Positions", 5, false},
      {"Freecam Keybinds", 7, false},
      {"UI Keybinds", 7, false},
      {"Field Player Keybinds", 7, false},
      {"Isometric Keybinds", 7, false},
      {"First Person Keybinds", 7, false},
      {"Camera Position", 5, false},
      {"Camera Rotation", 5, false},
      {"FPS Limit", 1, false},
      {"Ambient Occlusion", 2, false},
      {"Screen Space Reflections", 2, false},
      {"Geometry", 2, false},
      {"Depth of Field", 2, false},
      {"Entity Population & Distance", 3, false},
      {"Shared Facilities", 3, false},
      {"NPC Culling", 3, true},
      {"NPC Loading", 3, true},
      {"NPC Unloading (Experimental)", 3, true},
      {"UI Visibility", 6, false},
      {"Utility Wheel", 6, false},
      {"Field Player MK-I", 6, false},
      {"Puzzle Phase Transition", 4, false},
      {"Uncensor", 4, false}};

  ImGui::PushID("EndfieldEnhancerMenu");
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 2.f);
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.f, 4.f));
  ImGui::SetNextItemWidth(-1.f);
  ImGui::InputTextWithHint("##search", localization::Translate("Search all settings..."), search, IM_ARRAYSIZE(search));
  if (search[0] != 0) {
    if (ImGui::SmallButton(localization::Label("Clear search").c_str())) search[0] = 0;
  } else {
    if (ImGui::BeginTabBar("Pages", ImGuiTabBarFlags_FittingPolicyScroll)) {
      for (int i = 0; i < static_cast<int>(std::size(pages)); ++i) {
        if (ImGui::BeginTabItem(localization::Label(pages[i]).c_str())) {
          page = i;
          ImGui::EndTabItem();
        }
      }
      ImGui::EndTabBar();
    }
    ImGui::TextWrapped("%s", localization::Translate(descriptions[page]));
  }
  // Language is a System preference, independent of feature compatibility gates.
  if (auto* language = renodx::utils::settings::FindSetting("Language"); language && page == 0 && search[0] == 0) {
    ImGui::Spacing();
    ImGui::SetNextItemWidth(std::min(300.f, ImGui::GetContentRegionAvail().x * .6f));
    if (ImGui::BeginCombo("Language / EN / ZH", localization::catalogs[std::clamp(language->value_as_int, 0, static_cast<int>(std::size(localization::catalogs)) - 1)].name)) {
      for (int i = 0; i < static_cast<int>(std::size(localization::catalogs)); ++i) {
        if (ImGui::Selectable(localization::catalogs[i].name, language->value_as_int == i)) {
          {
            const std::unique_lock lock(renodx::utils::mutex::global_mutex);
            language->Set(static_cast<float>(i))->Write();
          }
          localization::native_language.store(localization::LanguageIndex(), std::memory_order_relaxed);
          renodx::utils::settings::SaveSettings();
          renodx::utils::settings::SaveGlobalSettings();
        }
      }
      ImGui::EndCombo();
    }
    if (localization::language == 1.f && !ImGui::GetFont()->IsGlyphInFont(0x4e2d)) {
      ImGui::TextWrapped("Chinese font missing: in ReShade Settings, select Chinese as the overlay language or choose a Chinese-capable Global font (for example Windows/Fonts/msyh.ttc). You can switch back to English above.");
    }
  }
  ImGui::Spacing();
  const auto in_section = [](const renodx::utils::settings::Setting* setting, const char* section) {
    if (setting->section == section) return true;
    if (std::string_view(section) != "Gameplay View") return false;
    if (camera::isometric >= .5f)
      return setting->section == "Isometric" || setting->section == (camera::isometric_mode < .5f ? "Top Down" : "ARPG");
    return camera::first_person >= .5f && setting->section == "First Person";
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
    if (search[0] != 0) ImGui::SetNextItemOpen(true, ImGuiCond_Always);
    if (ImGui::CollapsingHeader(localization::Label(section.name).c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
      for (auto* setting : settings) {
        if (!in_section(setting, section.name) || (setting->is_visible && !setting->is_visible())) continue;
        if (!matches_setting(setting)) continue;
        ImGui::BeginDisabled(false);
        changed |= DrawSetting(setting);
        ImGui::EndDisabled();
      }
      ImGui::Spacing();
    }
    ImGui::PopID();
  }
  if (!found) ImGui::TextWrapped("%s", localization::Translate("No matching settings. Try FPS, reflections, NPC or photo."));
  if (changed) {
    renodx::utils::settings::SaveSettings();
    renodx::utils::settings::SaveGlobalSettings();
  }
  ImGui::PopStyleVar(2);
  ImGui::PopID();
}

}  // namespace endfield::menu
