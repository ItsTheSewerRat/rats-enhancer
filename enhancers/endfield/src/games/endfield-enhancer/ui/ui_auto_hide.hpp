#pragma once

#include "localization/localization.hpp"

#include <algorithm>
#include <renodx/src/utils/settings.hpp>

namespace endfield::ui_auto_hide {
// Each UI element owns its settings and storage section. The native renderer
// consumes these rules on the game thread; this editor has no visibility gate.
struct Settings {
  bool loaded = false;
  bool auto_hide = false, reveal_hover = true, reveal_progress = false, reveal_menus = false;
  int idle_seconds = 15;
  int transparency = 0;
  bool hide_combat = false, hide_dijiang = false, hide_outside = false, hide_aic = false;
  bool hide_dailies_done = false, reveal_combat = false;
  bool hidden = false, override_group = false, reveal_notification = false;
  bool reveal_group_hover = false;
  bool operator==(const Settings&) const = default;
};
inline void Load(Settings* settings, const char* config, const char* prefix = "") {
  if (settings->loaded) return;
  settings->loaded=true;
  const auto read = [&](const char* key, auto& value) {
    reshade::get_config_value(nullptr, config, (std::string(prefix)+key).c_str(), value);
  };
  read("AutoHide", settings->auto_hide);
  read("Hidden", settings->hidden);
  read("Transparency", settings->transparency);
  settings->transparency = std::clamp(settings->transparency, 0, 100);
  read("OverrideGroup", settings->override_group);
  read("RevealNotification", settings->reveal_notification);
  read("RevealHover", settings->reveal_hover);
  read("RevealGroupHover", settings->reveal_group_hover);
  read("RevealProgress", settings->reveal_progress);
  read("RevealMenus", settings->reveal_menus);
  read("IdleSeconds", settings->idle_seconds);
  read("HideCombat", settings->hide_combat);
  read("HideAicMode", settings->hide_aic);
  read("HideDijiang", settings->hide_dijiang);
  read("HideOutsideOverworld", settings->hide_outside);
  read("HideDailiesDone", settings->hide_dailies_done);
  read("RevealCombat", settings->reveal_combat);
  // Repair conflicting settings from earlier builds; keep one editable option.
  if (settings->hide_combat && settings->reveal_combat) {
    settings->hide_combat=false;
    reshade::set_config_value(nullptr,config,(std::string(prefix)+"HideCombat").c_str(),false);
  }
  settings->idle_seconds=std::clamp(settings->idle_seconds,3,300);
}
inline void Save(const Settings& settings, const char* config, const char* prefix) {
  const auto write = [&](const char* key, auto value) {
    reshade::set_config_value(nullptr,config,(std::string(prefix)+key).c_str(),value);
  };
  write("AutoHide",settings.auto_hide);
  write("Hidden",settings.hidden);
  write("Transparency", settings.transparency);
  write("OverrideGroup",settings.override_group);
  write("RevealNotification",settings.reveal_notification);
  write("IdleSeconds",settings.idle_seconds);
  write("RevealHover",settings.reveal_hover);
  write("RevealGroupHover",settings.reveal_group_hover);
  write("RevealProgress",settings.reveal_progress);
  write("RevealMenus",settings.reveal_menus);
  write("RevealCombat",settings.reveal_combat);
  write("HideCombat",settings.hide_combat);
  write("HideAicMode",settings.hide_aic);
  write("HideDijiang",settings.hide_dijiang);
  write("HideOutsideOverworld",settings.hide_outside);
  write("HideDailiesDone",settings.hide_dailies_done);
}
inline void Draw(Settings* settings, const char* config, bool activity_progress = false,
                 const char* prefix = "", bool quest_progress = false, bool combat_reveal = false, bool context_only = false) {
  Load(settings,config,prefix);
  const auto save = [&](const char* key, auto value) {
    reshade::set_config_value(nullptr, config, (std::string(prefix)+key).c_str(), value);
  };
  ImGui::PushID(config);
  ImGui::PushID(prefix);
  ImGui::BeginDisabled(settings->reveal_combat);
  if (ImGui::Checkbox(endfield::localization::Label("Hide during combat").c_str(), &settings->hide_combat))
    save("HideCombat", settings->hide_combat);
  ImGui::EndDisabled();
  if (ImGui::Checkbox(endfield::localization::Label("Hide in AIC Mode").c_str(), &settings->hide_aic))
    save("HideAicMode", settings->hide_aic);
  if (ImGui::Checkbox(endfield::localization::Label("Hide on Dijiang").c_str(), &settings->hide_dijiang))
    save("HideDijiang", settings->hide_dijiang);
  if (ImGui::Checkbox(endfield::localization::Label("Hide outside the overworld").c_str(), &settings->hide_outside))
    save("HideOutsideOverworld", settings->hide_outside);
  if (activity_progress && ImGui::Checkbox(endfield::localization::Label("Hide When Dailies Are Done").c_str(), &settings->hide_dailies_done))
    save("HideDailiesDone", settings->hide_dailies_done);
  if (!context_only) {
  if (ImGui::Checkbox(endfield::localization::Label("Auto-hide after idle timeout").c_str(), &settings->auto_hide))
    save("AutoHide", settings->auto_hide);
  if (ImGui::SliderInt(endfield::localization::Label("Auto-hide delay (seconds)").c_str(), &settings->idle_seconds, 3, 300))
    save("IdleSeconds", settings->idle_seconds);
  if (ImGui::Checkbox(endfield::localization::Label("Reappear on hover").c_str(), &settings->reveal_hover))
    save("RevealHover", settings->reveal_hover);
  }
  if ((activity_progress || quest_progress) && ImGui::Checkbox(endfield::localization::Label("Reappear on progress changes").c_str(), &settings->reveal_progress))
    save("RevealProgress", settings->reveal_progress);
  if (ImGui::Checkbox(endfield::localization::Label("Reappear when returning from menus").c_str(), &settings->reveal_menus))
    save("RevealMenus", settings->reveal_menus);
  ImGui::BeginDisabled(settings->hide_combat);
  if (combat_reveal && ImGui::Checkbox(endfield::localization::Label("Reappear during combat").c_str(), &settings->reveal_combat))
    save("RevealCombat",settings->reveal_combat);
  ImGui::EndDisabled();
  ImGui::PopID();
  ImGui::PopID();
}
}
