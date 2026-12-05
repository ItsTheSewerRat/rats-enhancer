#include <cassert>
#include <set>
#include "../addon.cpp"
#include "ssr_device_mock.hpp"

static std::map<std::string, std::string> saved;
extern "C" __declspec(dllexport) void ReShadeLogMessage(void*, int, const char*) {}
extern "C" __declspec(dllexport) void ReShadeRegisterEvent(reshade::addon_event, void*) {}
extern "C" __declspec(dllexport) void ReShadeUnregisterEvent(reshade::addon_event, void*) {}
extern "C" __declspec(dllexport) bool ReShadeGetConfigValue(void*, reshade::api::effect_runtime*, const char*, const char*, char*, size_t*) { return false; }
extern "C" __declspec(dllexport) void ReShadeSetConfigValue(void*, reshade::api::effect_runtime*, const char*, const char* key, const char* value) { saved[key] = value; }

int main() {
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
  reshade::internal::get_reshade_module_handle(GetModuleHandleW(nullptr));
  renodx::utils::settings::settings = &settings;
  for (auto* setting : settings) setting->Set(setting->default_value)->Write();
  using namespace endfield::ui_visibility;
  InitializeShortcuts();
  const auto count = settings.size();
  InitializeShortcuts();
  assert(count == settings.size());
  std::set<std::string> unique;
  for (const auto& key : endfield::shortcuts::keys) assert(unique.insert(key).second);
  for (auto& group : auto_hide_elements) assert(group.shortcut && endfield::shortcuts::actions.contains(group.shortcut));
  for (auto& item : hud_elements) assert(item.shortcut && endfield::shortcuts::actions.contains(item.shortcut));
  assert(endfield::shortcuts::bindings.size() == std::size(auto_hide_elements) + std::size(hud_elements) + 2);

  endfield::shortcuts::InitializeFeatureBindings();
  const auto feature_count = settings.size();
  endfield::shortcuts::InitializeFeatureBindings();
  assert(settings.size() == feature_count);
  ssr_test::Device feature_device;
  overlay_device = &feature_device;
  unsigned features = 0;
  for (auto* target : settings) {
    if (!target->binding || target->labels.size() != 2 || target->section == "UI Visibility") continue;
    auto* binding = endfield::shortcuts::FindBinding(target->binding);
    assert(binding && binding->key == "Shortcut" + target->key);
    ++features;
    // Renderer-dependent Improved SSR remains unavailable without its addon.
    if (target->is_enabled && !target->is_enabled()) continue;
    endfield::shortcuts::Set(target, 1.f);
    assert(target->GetValue() == 1.f && *target->binding == 1.f);
    endfield::shortcuts::Set(target, 0.f);
    assert(target->GetValue() == 0.f && *target->binding == 0.f);
  }
  assert(features == 10);
  overlay_device = nullptr;
  saved.clear();
  auto& group = auto_hide_elements[2];  // Map Buttons.
  auto& item = hud_elements[0];        // Their backgrounds.
  auto& sibling = hud_elements[5];
  assert(item.group == group.bit && sibling.group == group.bit);
  group.settings.loaded = true;
  group.settings.auto_hide = true;
  group.settings.transparency = 37;
  group.settings.idle_seconds = 27;
  assert(EffectiveRule(item, group).transparency == 37);
  item.settings = group.settings;
  item.settings.override_group = true;
  item.settings.transparency = 80;
  const auto configured_group = group.settings, configured_item = item.settings;

  group.observed.store(1);
  endfield::shortcuts::actions.at(group.shortcut)();
  assert(group.hotkey_override == 0 && !EffectiveRule(group).auto_hide);
  assert(!EffectiveRule(item, group).hidden && !EffectiveRule(item, group).auto_hide);
  assert(EffectiveRule(item, group).transparency == 80 && EffectiveRule(sibling, group).transparency == 37);
  endfield::shortcuts::actions.at(group.shortcut)();
  assert(group.hotkey_override == 1 && EffectiveRule(item, group).hidden);
  endfield::shortcuts::actions.at(item.shortcut)();
  assert(item.hotkey_override == 0 && !EffectiveRule(item, group).hidden);
  assert(EffectiveRule(sibling, group).hidden);
  endfield::shortcuts::actions.at(group.shortcut)();
  assert(item.hotkey_override == -1 && group.hotkey_override == 0);
  assert(group.settings == configured_group && item.settings == configured_item);
  assert(saved.empty()); // Hotkeys do not replace persisted hide/auto-hide/opacity rules.
  ResumeRules(nullptr, &group);
  assert(EffectiveRule(item, group).auto_hide && EffectiveRule(item, group).transparency == 80);
  group.observed.store(0);
  endfield::shortcuts::actions.at(group.shortcut)();
  assert(group.hotkey_override == 1); // A currently revealed auto-hide rule toggles to Hide.
  item.settings.transparency = 65;
  SaveRule(&item, &group);
  assert(group.hotkey_override == -1 && item.hotkey_override == -1);
  assert(saved["UiAutoHideElementMapFrameTransparency"] == "65");
  item.settings.override_group = false;
  SaveRule(&item, &group);
  assert(EffectiveRule(item, group).transparency == 37);

  for (auto& entry : hud_elements) if (std::string_view(entry.id) == "UID") {
    auto& account = auto_hide_elements[8];
    account.settings.loaded = true;
    account.settings.transparency = 23;
    renodx::utils::settings::FindSetting("HideUID")->Set(1)->Write();
    LoadElementRule(&entry, account);
    assert(entry.settings.override_group && entry.settings.hidden && entry.settings.transparency == 23);
    assert(hide_uid == 0.f && saved["HideUID"] == "0");
    assert(entry.shortcut == renodx::utils::settings::FindSetting("ShortcutHideUID"));
    entry.observed.store(1);
    endfield::shortcuts::actions.at(entry.shortcut)();
    assert(!EffectiveRule(entry, account).hidden && EffectiveRule(entry, account).transparency == 23);
  }
  auto& quest = auto_hide_elements[0];
  renodx::utils::settings::FindSetting("HideQuestLog")->Set(1)->Write();
  quest.settings.loaded = true;
  quest.hotkey_override = 0;
  quest.settings.transparency = 55;
  ssr_test::Device device;
  ssr_test::Queue queue;
  queue.owner = &device;
  OnPresent(&queue, nullptr, nullptr, nullptr, 0, nullptr);
  assert(quest.settings.hidden && !EffectiveRule(quest).hidden);
  assert(auto_hide_spec.find("[16]={idle=15,transparency=55,hidden=false,autoHide=false") != std::string::npos);
  assert((detail::requested.load() & (2 | 4 | 8 | 16 | 32 | 64 | 128 | 256)) == 0);
  std::puts("PASS inherited/independent transparency, temporary group/element hotkeys, resume, migration and native rule publication");
}
