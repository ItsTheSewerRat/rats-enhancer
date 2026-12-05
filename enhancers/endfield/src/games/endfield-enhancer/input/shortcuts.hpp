#pragma once

#include "../ui/localization/localization.hpp"

#include "../tracker/tracker.hpp"
#include "../audio/field_player.hpp"
#include "../ui/utility_wheel.hpp"

namespace endfield::shortcuts {
using renodx::utils::settings::Setting;
inline Setting* capturing = nullptr;
inline int capture_frame = 0;
inline int capture_started = 0;
inline std::string message;
inline Setting* message_owner = nullptr;
inline constexpr size_t global_shortcut_count = 26;
inline constexpr const char* keys[] = {"ShortcutFreeCamera", "ShortcutHideUI", "ShortcutFirstPerson",
                                       "ShortcutHideUID", "ShortcutHideLatencyBar", "ShortcutHidePing", "ShortcutHideQuestLog",
                                       "ShortcutHideMap", "ShortcutHideMapButtons", "ShortcutHideMenuButtons", "ShortcutHideUtilityWheel", "ShortcutHideLowEnergy", "ShortcutTracker", "ShortcutFieldPlayerHidden",
                                       "ShortcutWorldFreeze", "ShortcutPlayerNext", "ShortcutPlayerPrevious", "ShortcutPlayerPause",
                                       "ShortcutIsometric", "ShortcutIsometricMode", "ShortcutIsometricLeft", "ShortcutIsometricRight", "ShortcutIsometricUp", "ShortcutIsometricDown",
                                       "ShortcutUtilityWheelPage", "ShortcutFreeCameraFreeze",
                                       "ShortcutFreeExit", "ShortcutFreeForward", "ShortcutFreeBackward", "ShortcutFreeLeft", "ShortcutFreeRight",
                                       "ShortcutFreeDown", "ShortcutFreeUp", "ShortcutFreeBoost", "ShortcutFreeSlow"};

inline Setting* Create(const char* key, float default_key, const char* label, const char* section) {
  return new Setting{.key = key, .value_type = renodx::utils::settings::SettingValueType::INTEGER, .default_value = default_key, .label = label, .section = section, .max = 2047.f};
}

inline bool Conflicts(const Setting* setting, const Setting* other, int binding) {
  if (!binding || !other || other == setting || other->value_as_int != binding) return false;
  if (setting->section == other->section) return setting->section != "UI Keybinds";

  return !(setting->section == "Freecam Keybinds" && setting->key != "ShortcutFreeCamera" && setting->key != "ShortcutFreeCameraFreeze")
         && !(other->section == "Freecam Keybinds" && other->key != "ShortcutFreeCamera" && other->key != "ShortcutFreeCameraFreeze");
}

#include "./shortcut_input.hpp"

inline std::string Name(int binding) {
  if (!(binding & 255)) return "Unbound";
  std::string result;
  if (binding & 256) result += "Ctrl + ";
  if (binding & 512) result += "Shift + ";
  if (binding & 1024) result += "Alt + ";
  switch (binding & 255) {
    case VK_LBUTTON:  return result + "Left Mouse";
    case VK_RBUTTON:  return result + "Right Mouse";
    case VK_MBUTTON:  return result + "Middle Mouse";
    case VK_XBUTTON1: return result + "Mouse 4";
    case VK_XBUTTON2: return result + "Mouse 5";
  }
  wchar_t name[64]{};
  UINT scan = MapVirtualKeyW(binding & 255, MAPVK_VK_TO_VSC);
  if ((binding & 255) >= VK_PRIOR && (binding & 255) <= VK_DOWN) scan |= 0x100;
  if ((binding & 255) == VK_INSERT || (binding & 255) == VK_DELETE) scan |= 0x100;
  if (const int length = GetKeyNameTextW(static_cast<LONG>(scan << 16), name, static_cast<int>(std::size(name))); length > 0) {
    const int bytes = WideCharToMultiByte(CP_UTF8, 0, name, length, nullptr, 0, nullptr, nullptr);
    if (bytes > 0) {
      const size_t start = result.size();
      result.resize(start + bytes);
      WideCharToMultiByte(CP_UTF8, 0, name, length, result.data() + start, bytes, nullptr, nullptr);
      return result;
    }
  }
  result += "Key " + std::to_string(binding & 255);
  return result;
}

inline bool Draw(Setting* setting) {
  bool changed = false;
  ImGui::PushID(setting->key.c_str());
  if (ImGui::Button((endfield::localization::Message(capturing == setting ? "Press a key..." : Name(setting->value_as_int)) + "###binding").c_str(), ImVec2(180, 0))) {
    capturing = setting;
    capture_started = ImGui::GetFrameCount();
    message.clear();
  }
  ImGui::SameLine();
  ImGui::TextUnformatted(endfield::localization::Translate(setting->label));
  ImGui::SameLine();
  if (ImGui::SmallButton(endfield::localization::Label("Clear").c_str())) {
    setting->Set(0)->Write();
    capturing = nullptr;
    message.clear();
    changed = true;
  }
  ImGui::SameLine();
  if (ImGui::SmallButton(endfield::localization::Label("Reset").c_str())) {
    bool conflict = false;
    for (const char* key : keys) {
      auto* other = renodx::utils::settings::FindSetting(key);
      if (Conflicts(setting, other, static_cast<int>(setting->default_value))) conflict = true;
    }
    if (conflict) {
      message_owner = setting;
      message = "That shortcut is already assigned. Clear its other binding first.";
    } else {
      setting->Set(setting->default_value)->Write();
      capturing = nullptr;
      message.clear();
      changed = true;
    }
  }
  if (capturing == setting) {
    capture_frame = ImGui::GetFrameCount();
    ImGui::SetNextFrameWantCaptureKeyboard(true);
    ImGui::TextWrapped("%s", endfield::localization::Translate("Press a key or mouse button. Tap and release a modifier to bind it alone. Escape cancels; Delete clears."));
  }
  if (message_owner == setting && !message.empty()) ImGui::TextWrapped("%s", endfield::localization::Translate(message));
  ImGui::PopID();
  return changed;
}

inline void Set(Setting* setting, float value) {
  if (!setting || (setting->is_enabled && !setting->is_enabled())) return;
  const float previous = setting->GetValue();
  setting->Set(value);
  setting->on_change();
  {
    const std::unique_lock lock(renodx::utils::mutex::global_mutex);
    setting->Write();
  }
  setting->on_change_value(previous, value);
}

inline void OnFrame(reshade::api::effect_runtime* runtime) {
  using namespace renodx::utils::settings;
  const bool focused = runtime->get_hwnd() == GetForegroundWindow();
  if (!focused || (capturing && ImGui::GetFrameCount() > capture_frame + 1)) {
    capturing = nullptr;
    message.clear();
  }
  int modifiers = (runtime->is_key_down(VK_CONTROL) ? 256 : 0)
                  | (runtime->is_key_down(VK_SHIFT) ? 512 : 0)
                  | (runtime->is_key_down(VK_MENU) ? 1024 : 0);
  namespace iso_input = camera::detail::isometric_input;
  iso_input::allowed.store(focused && !capturing && !field_player::editing.load()
      && !ImGui::GetIO().WantCaptureKeyboard && !ImGui::GetIO().WantCaptureMouse);
  iso_input::modifiers.store(modifiers);
  iso_input::left_binding.store(renodx::utils::settings::FindSetting("ShortcutIsometricLeft")->value_as_int);
  iso_input::right_binding.store(renodx::utils::settings::FindSetting("ShortcutIsometricRight")->value_as_int);
  const bool was_capturing = capturing != nullptr;
  if (capturing && ImGui::GetFrameCount() > capture_started) {
    runtime->block_input_next_frame();
    for (int key = 1; key < 256; ++key) {
      if (key == VK_CANCEL || (key >= VK_LSHIFT && key <= VK_RMENU)) continue;
      const bool modifier = key == VK_SHIFT || key == VK_CONTROL || key == VK_MENU;
      if (modifier ? !runtime->is_key_released(key) : !Matches(runtime, key | modifiers, modifiers, true)) continue;
      if (key == VK_ESCAPE) {
        capturing = nullptr;
        message.clear();
        break;
      }
      if (key == VK_LWIN || key == VK_RWIN) continue;
      const int binding = key == VK_DELETE ? 0 : key | modifiers;
      bool conflict = false;
      for (const char* name : keys) {
        auto* other = FindSetting(name);
        if (Conflicts(capturing, other, binding)) conflict = true;
      }
      if (conflict) {
        message_owner = capturing;
        message = "That shortcut is already assigned. Choose another key combination.";
      } else {
        Set(capturing, static_cast<float>(binding));
        capturing = nullptr;
        message.clear();
        SaveSettings();
        SaveGlobalSettings();
      }
      break;
    }
  } else if (!capturing && !field_player::editing.load() && focused && !runtime->is_key_down(VK_LWIN) && !runtime->is_key_down(VK_RWIN)
             && !ImGui::GetIO().WantCaptureKeyboard && !ImGui::GetIO().WantCaptureMouse) {
    bool settings_changed = false;
    const auto active_view = camera::detail::ReadValues();
    const auto scroll_stamp = camera::isometric_scroll_stamp.load(std::memory_order_acquire);
    const auto gameplay_stamp = camera::isometric_gameplay_stamp.load(std::memory_order_acquire);
    if (active_view.isometric && !camera::detail::freecam::requested.load()
        && !camera::detail::freecam::active.load() && scroll_stamp && GetTickCount64() - scroll_stamp < 250) {
      int16_t wheel = 0;
      runtime->get_mouse_cursor_position(nullptr, nullptr, &wheel);
      if (wheel) {
        auto* distance = FindSetting(!active_view.isometric_arpg ? "CameraTopDownDistance" : "CameraIsometricDistance");
        if (distance) {
          const float value = std::clamp(distance->GetValue() - static_cast<float>(wheel), 3.f, 60.f);
          if (value != distance->GetValue()) {
            Set(distance, value);
            settings_changed = true;
          }
        }
      }
    }
    for (size_t i = 0; i < global_shortcut_count; ++i) {
      auto* binding = FindSetting(keys[i]);
      if (!binding || !Pressed(runtime, binding->value_as_int, modifiers, camera::detail::freecam::active.load())) continue;
      bool consumed = false;
      if (camera::detail::freecam::active.load()) {
        for (size_t j = global_shortcut_count; j < std::size(keys); ++j) {
          auto* control = FindSetting(keys[j]);
          if (control && (control->value_as_int & 255) == (binding->value_as_int & 255)
              && (j == global_shortcut_count
                      ? Pressed(runtime, control->value_as_int, modifiers, true)
                      : Matches(runtime, control->value_as_int, modifiers, false))) consumed = true;
        }
      }
      if (consumed) continue;
      if (i == 0) {
        namespace freecam = camera::detail::freecam;
        if (!camera::unavailable) freecam::requested.store(!freecam::requested.load());
      } else if (binding->key == "ShortcutFreeCameraFreeze") {
        if (!camera::unavailable && !ui_visibility::unavailable.load()
            && compatibility::Allowed(compatibility::Feature::Camera)
            && compatibility::Allowed(compatibility::Feature::LuaBridge)) world_freeze::ToggleWithFreecam();
      } else if (binding->key == "ShortcutWorldFreeze") {
        namespace freecam = camera::detail::freecam;
        if (freecam::active.load() && freecam::requested.load()) {
          const bool enabled = !world_freeze::requested.load();
          world_freeze::status.store(enabled ? 1 : 4);
          world_freeze::requested.store(enabled);
        }
      } else if (binding->section == "Field Player Keybinds") {
        if (field_player::requested.load()) {
          int idle = 0;
          field_player::control.compare_exchange_strong(idle, binding->key == "ShortcutPlayerNext" ? 1
              : binding->key == "ShortcutPlayerPrevious" ? 2 : 3);
        }
      } else if (binding->section == "Isometric Keybinds") {
        const auto& key = binding->key;
        const bool toggle = key == "ShortcutIsometric";
        const bool mode = key == "ShortcutIsometricMode";
        const bool side = key == "ShortcutIsometricLeft" || key == "ShortcutIsometricRight";
        // Alt exposes the native cursor. Rotation must not inherit the wheel
        // gate, which deliberately leaves visible-cursor scrolling to UI.
        if (side && (!gameplay_stamp || GetTickCount64() - gameplay_stamp >= 250)) continue;
        if (side && !camera::detail::isometric_input::ready.load()) continue;
        if (toggle || ((mode ? camera::isometric >= .5f : active_view.isometric) && !camera::detail::freecam::active.load())) {
          const bool top_down = !active_view.isometric_arpg;
          auto* target = FindSetting(toggle ? "CameraIsometric" : mode ? "CameraIsometricMode"
                                    : side ? (top_down ? "CameraTopDownSide" : "CameraIsometricSide")
                                           : (top_down ? "CameraTopDownAngle" : "CameraIsometricAngle"));
          if (target) {
            float value = target->GetValue();
            if (toggle || mode) value = value >= .5f ? 0.f : 1.f;
            else if (side) value = std::remainder(value + (key == "ShortcutIsometricLeft" ? 45.f : -45.f), 360.f);
            else value = std::clamp(value + (key == "ShortcutIsometricUp" ? 5.f : -5.f), top_down ? 60.f : 20.f, top_down ? 90.f : 80.f);
            Set(target, value);
            settings_changed = true;
          }
        }
      } else if (binding->key == "ShortcutUtilityWheelPage") {
        if (utility_wheel::enabled >= .5f && utility_wheel::requested.load(std::memory_order_acquire)) {
          utility_wheel::next_page_request.store(GetTickCount64(), std::memory_order_release);
        }
      } else if (binding->key == "ShortcutTracker") {
        auto* target = FindSetting("ActivityTrackerEnabled");
        if (target && (!target->is_enabled || target->is_enabled())) {
          Set(target, target->GetValue() >= .5f ? 0.f : 1.f);
          settings_changed = true;
        }

      } else {
        auto* target = FindSetting(i == 2 ? "CameraFirstPerson" : binding->key.substr(sizeof("Shortcut") - 1));
        if (target && (!target->is_enabled || target->is_enabled())) {
          if (i == 2 && target->GetValue() < .5f) {
            camera::detail::freecam::requested.store(false);
          }
          Set(target, target->GetValue() >= .5f ? 0.f : 1.f);
          settings_changed = true;
        }
      }
      if (binding->section != "UI Keybinds") break;
    }
    if (settings_changed) {
      SaveSettings();
      SaveGlobalSettings();
    }
  }
  camera::detail::freecam::Controls controls;
  bool* actions[] = {&controls.exit, &controls.forward, &controls.backward, &controls.left, &controls.right,
                     &controls.down, &controls.up, &controls.boost, &controls.slow};
  for (size_t i = 0; i < std::size(actions); ++i) {
    auto* binding = FindSetting(keys[i + global_shortcut_count]);
    *actions[i] = binding && (i == 0
                                 ? Pressed(runtime, binding->value_as_int, modifiers, camera::detail::freecam::active.load())
                                 : Matches(runtime, binding->value_as_int, modifiers, false));
  }
  camera::detail::freecam::OnFrame(runtime, controls, !was_capturing);
}
}
