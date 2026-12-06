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
  settings->loaded = true;
  const auto read = [&](const char* key, auto& value) {
    reshade::get_config_value(nullptr, config, (std::string(prefix) + key).c_str(), value);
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
    settings->hide_combat = false;
    reshade::set_config_value(nullptr, config, (std::string(prefix) + "HideCombat").c_str(), false);
  }
  settings->idle_seconds = std::clamp(settings->idle_seconds, 3, 300);
}
inline void Save(const Settings& settings, const char* config, const char* prefix) {
  const auto write = [&](const char* key, auto value) {
    reshade::set_config_value(nullptr, config, (std::string(prefix) + key).c_str(), value);
  };
  write("AutoHide", settings.auto_hide);
  write("Hidden", settings.hidden);
  write("Transparency", settings.transparency);
  write("OverrideGroup", settings.override_group);
  write("RevealNotification", settings.reveal_notification);
  write("IdleSeconds", settings.idle_seconds);
  write("RevealHover", settings.reveal_hover);
  write("RevealGroupHover", settings.reveal_group_hover);
  write("RevealProgress", settings.reveal_progress);
  write("RevealMenus", settings.reveal_menus);
  write("RevealCombat", settings.reveal_combat);
  write("HideCombat", settings.hide_combat);
  write("HideAicMode", settings.hide_aic);
  write("HideDijiang", settings.hide_dijiang);
  write("HideOutsideOverworld", settings.hide_outside);
  write("HideDailiesDone", settings.hide_dailies_done);
}
}  // namespace endfield::ui_auto_hide
