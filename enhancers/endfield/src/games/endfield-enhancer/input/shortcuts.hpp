#pragma once

#include <unordered_map>
#include <vector>

#include <renodx/src/utils/settings.hpp>
#include "../ui/localization/localization.hpp"

namespace endfield::shortcuts {
using renodx::utils::settings::Setting;
static Setting* capturing = nullptr;
static int capture_frame = 0;
static int capture_started = 0;
inline std::vector<std::string> keys;
inline std::vector<Setting*> bindings;
inline std::unordered_map<Setting*, std::function<void()>> actions;
inline Setting* Create(const std::string& key, float default_key, const std::string& label, const char* section) {
  keys.push_back(key);
  auto* setting = new Setting{.key = key, .value_type = renodx::utils::settings::SettingValueType::INTEGER, .default_value = default_key, .label = label, .section = section, .max = 2047.f};
  bindings.push_back(setting);
  return setting;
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

inline Setting* FindBinding(const float* target) {
  if (!target || !renodx::utils::settings::settings) return nullptr;
  for (const auto* setting : *renodx::utils::settings::settings) {
    if (setting->binding == target)
      return renodx::utils::settings::FindSetting("Shortcut" + setting->key);
  }
  return nullptr;
}

// Register the remaining binary feature controls using their existing setting keys.
inline void InitializeFeatureBindings() {
  auto* settings = renodx::utils::settings::settings;
  const auto count = settings->size();
  for (size_t i = 0; i < count; ++i) {
    const auto* target = (*settings)[i];
    if (!target->binding || target->labels.size() != 2 || FindBinding(target->binding)) continue;
    settings->push_back(Create("Shortcut" + target->key, 0, "Toggle " + target->label, "Feature Shortcuts"));
  }
}

inline void DrawBinding(Setting* setting) {
  bool changed = false;
  ImGui::PushID(setting->key.c_str());
  if (ImGui::Button((endfield::localization::Message(setting->value_as_int ? Name(setting->value_as_int) : "Bind") + "###binding").c_str(), ImVec2(-1, 0)))
    ImGui::OpenPopup("shortcut");
  ImGui::SetItemTooltip("%s: %s", endfield::localization::Translate(setting->label), Name(setting->value_as_int).c_str());
  if (ImGui::BeginPopup("shortcut")) {
    ImGui::TextUnformatted(endfield::localization::Message(Name(setting->value_as_int)).c_str());
    if (capturing == setting) {
      capture_frame = ImGui::GetFrameCount();
      ImGui::SetNextFrameWantCaptureKeyboard(true);
      ImGui::TextWrapped("%s", endfield::localization::Translate("Press a key or mouse button. Tap and release a modifier to bind it alone. Escape cancels; Delete clears."));
      if (ImGui::Button(endfield::localization::Label("Cancel").c_str())) capturing = nullptr;
    } else if (ImGui::Button(endfield::localization::Label("Set hotkey").c_str())) {
      capturing = setting;
      capture_frame = capture_started = ImGui::GetFrameCount();
    }
    ImGui::SameLine();
    if (ImGui::Button(endfield::localization::Label("Clear").c_str())) {
      setting->Set(0)->Write();
      capturing = nullptr;
      changed = true;
      ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button(endfield::localization::Label("Reset").c_str())) {
      setting->Set(setting->default_value)->Write();
      capturing = nullptr;
      changed = true;
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
  } else if (capturing == setting) {
    capturing = nullptr;
  }
  ImGui::PopID();
  if (changed) {
    renodx::utils::settings::SaveSettings();
    renodx::utils::settings::SaveGlobalSettings();
  }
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
  if (!capturing) {
    bool assigned = false;
    for (const auto* binding : bindings) assigned |= binding->value_as_int != 0;
    if (!assigned) return;
  }
  const bool focused = runtime->get_hwnd() == GetForegroundWindow();
  if (!focused || (capturing && ImGui::GetFrameCount() > capture_frame + 1)) {
    capturing = nullptr;
  }
  int modifiers = (runtime->is_key_down(VK_CONTROL) ? 256 : 0)
                  | (runtime->is_key_down(VK_SHIFT) ? 512 : 0)
                  | (runtime->is_key_down(VK_MENU) ? 1024 : 0);
  if (capturing && ImGui::GetFrameCount() > capture_started) {
    runtime->block_input_next_frame();
    for (int key = 1; key < 256; ++key) {
      if (key == VK_CANCEL || (key >= VK_LSHIFT && key <= VK_RMENU)) continue;
      const bool modifier = key == VK_SHIFT || key == VK_CONTROL || key == VK_MENU;
      if (modifier ? !runtime->is_key_released(key) : !Matches(runtime, key | modifiers, modifiers, true)) continue;
      if (key == VK_ESCAPE) {
        capturing = nullptr;
        break;
      }
      if (key == VK_LWIN || key == VK_RWIN) continue;
      int binding_modifiers = modifiers;
      if (key == VK_CONTROL) binding_modifiers &= ~256;
      if (key == VK_SHIFT) binding_modifiers &= ~512;
      if (key == VK_MENU) binding_modifiers &= ~1024;
      const int binding = (key == VK_DELETE ? 0 : key | binding_modifiers);
      Set(capturing, static_cast<float>(binding));
      capturing = nullptr;
      SaveSettings();
      SaveGlobalSettings();
      break;
    }
  } else if (!capturing && focused && !runtime->is_key_down(VK_LWIN) && !runtime->is_key_down(VK_RWIN)
             && !ImGui::GetIO().WantCaptureKeyboard && !ImGui::GetIO().WantCaptureMouse) {
    bool changed = false;
    for (auto* binding : bindings) {
      if (!Pressed(runtime, binding->value_as_int, modifiers)) continue;
      if (const auto action = actions.find(binding); action != actions.end()) {
        action->second();
        continue;
      }
      auto* target = FindSetting(binding->key.substr(sizeof("Shortcut") - 1));
      if (!target || (target->is_enabled && !target->is_enabled())) continue;
      Set(target, target->GetValue() >= .5f ? 0.f : 1.f);
      changed = true;
    }
    if (changed) {
      SaveSettings();
      SaveGlobalSettings();
    }
  }
}
}  // namespace endfield::shortcuts
