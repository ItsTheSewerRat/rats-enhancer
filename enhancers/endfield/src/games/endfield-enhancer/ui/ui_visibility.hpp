#pragma once
#include <cctype>
#include "../camera/mouse_smoothing.hpp"
#include "../input/shortcuts.hpp"
#include "../world/lod.hpp"
#include "../world/shared_facilities.hpp"
#include "ui_auto_hide.hpp"
#include "ui_visibility_elements.hpp"
#include "ui_visibility_script.hpp"
namespace endfield::ui_visibility {
inline std::atomic_bool allocation_failed = false;
inline float hide_all = 0.f, hide_uid = 0.f, hide_bar = 0.f, hide_ping = 0.f;
inline float hide_quest = 0.f, hide_map = 0.f, hide_map_buttons = 0.f, hide_menu_buttons = 0.f, hide_utility = 0.f;
inline float hide_low_energy = 0.f;
inline std::atomic_bool unavailable = false;

inline std::atomic_int status = 0;
struct AutoHideElement {
  const char* label;
  const char* prefix;
  uint32_t bit;
  bool combat;
  ui_auto_hide::Settings settings;
  int hotkey_override = -1;
  std::atomic_int observed = -1;
  renodx::utils::settings::Setting* shortcut = nullptr;
};
inline std::array<AutoHideElement, 9> auto_hide_elements = {{
    {"Quest Log", "UiAutoHideQuest", 16, true},
    {"Minimap", "UiAutoHideMap", 32, true},
    {"Map Buttons", "UiAutoHideMapButtons", 64, false},
    {"Menu Buttons", "UiAutoHideMenuButtons", 128, false},
    {"Dialogue / Story Controls", "UiAutoHideDialogue", 2048, false},
    {"Utility Wheel", "UiAutoHideWheel", 256, true},
    {"Combat HUD", "UiAutoHideCombat", 4096, true},
    {"Team List", "UiAutoHideTeam", 8192, true},
    {"Connection / Account", "UiAutoHideStatus", 16384, false},
}};
inline bool dialogue_top_gradient = false, dialogue_bottom_gradient = false;
inline bool dialogue_gradients_loaded = false;
inline std::atomic_bool rules_dirty = true;
inline std::mutex auto_hide_mutex;
inline std::string auto_hide_spec = "{}";
// Existing keys remain authoritative for the original group Hide shortcuts.
inline float* LegacyGroupHide(uint32_t bit) {
  switch (bit) {
    case 16:  return &hide_quest;
    case 32:  return &hide_map;
    case 64:  return &hide_map_buttons;
    case 128: return &hide_menu_buttons;
    default:  return nullptr;
  }
}
inline float* LegacyElementHide(const HudElement& item) {
  if (std::string_view(item.id) == "UID") return &hide_uid;
  if (std::string_view(item.id) == "LatencyBar") return &hide_bar;
  if (std::string_view(item.id) == "Ping") return &hide_ping;
  if (std::string_view(item.id) == "UtilityButton") return &hide_utility;
  return nullptr;
}
inline void ClearLegacyElementHide(const HudElement& item) {
  if (auto* legacy = LegacyElementHide(item)) {
    const std::unique_lock lock(renodx::utils::mutex::global_mutex);
    for (auto* setting : *renodx::utils::settings::settings) {
      if (setting->binding == legacy) setting->Set(0.f)->Write();
    }
    renodx::utils::settings::SaveSettings();
  }
}
inline ui_auto_hide::Settings ApplyHotkey(const ui_auto_hide::Settings& configured, int override_mode) {
  auto rule = configured;
  if (override_mode >= 0) {
    rule.hidden = override_mode == 1;
    rule.auto_hide = rule.hide_combat = rule.hide_aic = rule.hide_dijiang = rule.hide_outside = false;
  }
  return rule;
}
inline ui_auto_hide::Settings EffectiveRule(const AutoHideElement& group) {
  return ApplyHotkey(group.settings, group.hotkey_override);
}
inline ui_auto_hide::Settings EffectiveRule(const HudElement& item, const AutoHideElement& group) {
  auto rule = item.settings.override_group ? item.settings : group.settings;
  if (!item.settings.override_group) {
    if (auto* legacy = LegacyElementHide(item)) rule.hidden |= *legacy >= .5f;
  }
  return ApplyHotkey(rule, item.hotkey_override >= 0 ? item.hotkey_override : group.hotkey_override);
}

inline void ResumeRules(HudElement* item, AutoHideElement* group) {
  group->hotkey_override = -1;
  group->observed.store(-1);
  if (item) {
    item->hotkey_override = -1;
    item->observed.store(-1);
  } else {
    for (auto& child : hud_elements) if (child.group == group->bit) {
      child.hotkey_override = -1;
      child.observed.store(-1);
    }
  }
  rules_dirty.store(true);
}

inline void LoadElementRule(HudElement* item, const AutoHideElement& group) {
  ui_auto_hide::Load(&item->settings, "endfield-enhancer-mini", (std::string("UiAutoHideElement") + item->id).c_str());
  if (item->legacy_migrated) return;
  item->legacy_migrated = true;
  if (auto* legacy = LegacyElementHide(*item); legacy && *legacy >= .5f) {
    // Fold the old independent Hide switch into the same editable rule.
    if (!item->settings.override_group) {
      item->settings = group.settings;
      item->settings.override_group = true;
      item->settings.hidden = true;
      item->settings.auto_hide = false;
      ui_auto_hide::Save(item->settings, "endfield-enhancer-mini", (std::string("UiAutoHideElement") + item->id).c_str());
    }
    ClearLegacyElementHide(*item);
  }
}

inline void SaveRule(HudElement* item, AutoHideElement* group) {
  ResumeRules(item, group);
  ui_auto_hide::Save(item ? item->settings : group->settings, "endfield-enhancer-mini",
      item ? (std::string("UiAutoHideElement") + item->id).c_str() : group->prefix);
  if (!item) {
    if (auto* legacy = LegacyGroupHide(group->bit)) {
      const std::unique_lock lock(renodx::utils::mutex::global_mutex);
      for (auto* setting : *renodx::utils::settings::settings)
        if (setting->binding == legacy) setting->Set(group->settings.hidden ? 1.f : 0.f)->Write();
      renodx::utils::settings::SaveSettings();
    }
  }
}

inline void InitializeShortcuts() {
  static bool initialized = false;
  if (initialized) return;
  initialized = true;
  for (auto& group : auto_hide_elements) {
    group.shortcut = shortcuts::FindBinding(LegacyGroupHide(group.bit));
    if (!group.shortcut) {
      group.shortcut = shortcuts::Create(std::string("Shortcut") + group.prefix + "Hidden", 0,
          std::string("Toggle ") + group.label, "HUD Shortcuts");
      renodx::utils::settings::settings->push_back(group.shortcut);
    }
    shortcuts::actions[group.shortcut] = [&group] {
      if (unavailable.load()) return;
      const bool hidden = group.hotkey_override >= 0 ? group.hotkey_override == 1
          : group.observed.load() >= 0 ? group.observed.load() == 1 : group.settings.hidden || group.settings.auto_hide;
      for (auto& child : hud_elements) if (child.group == group.bit) child.hotkey_override = -1;
      group.hotkey_override = hidden ? 0 : 1;
      rules_dirty.store(true);
    };
    for (auto& item : hud_elements) {
      if (item.group != group.bit) continue;
      item.shortcut = shortcuts::FindBinding(LegacyElementHide(item));
      if (!item.shortcut) {
        item.shortcut = shortcuts::Create(std::string("ShortcutUiAutoHideElement") + item.id + "Hidden", 0,
            std::string("Toggle ") + item.label, "HUD Shortcuts");
        renodx::utils::settings::settings->push_back(item.shortcut);
      }
      shortcuts::actions[item.shortcut] = [&item, &group] {
        if (unavailable.load()) return;
        const auto rule = EffectiveRule(item, group);
        const bool hidden = item.hotkey_override >= 0 || group.hotkey_override >= 0 ? rule.hidden
            : item.observed.load() >= 0 ? item.observed.load() == 1 : rule.hidden || rule.auto_hide;
        item.hotkey_override = hidden ? 0 : 1;
        rules_dirty.store(true);
      };
    }
  }
}
inline void DrawAutoHide() {
  rules_dirty.store(true);
  static int selected_group = 0, selected_element = -1;
  static char filter[128] = {};
  ImGui::SetNextItemWidth(std::max(1.f, ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(localization::Translate("HUD group")).x - ImGui::GetStyle().ItemInnerSpacing.x));
  if (ImGui::BeginCombo(localization::Label("HUD group").c_str(), localization::Translate(auto_hide_elements[selected_group].label))) {
    for (int i = 0; i < static_cast<int>(auto_hide_elements.size()); ++i) {
      if (ImGui::Selectable(localization::Label(auto_hide_elements[i].label).c_str(), i == selected_group)) {
        selected_group = i;
        selected_element = -1;
      }
    }
    ImGui::EndCombo();
  }
  auto& group = auto_hide_elements[selected_group];
  ui_auto_hide::Load(&group.settings, "endfield-enhancer-mini", group.prefix);
  if (auto* legacy = LegacyGroupHide(group.bit)) group.settings.hidden = *legacy >= .5f;
  for (auto& element : hud_elements) {
    if (element.group == group.bit) LoadElementRule(&element, group);
  }
  ImGui::SetNextItemWidth(-1.f);
  ImGui::InputTextWithHint("##HudFilter", localization::Translate("Filter elements"), filter, sizeof(filter));
  std::string query = filter;
  std::transform(query.begin(), query.end(), query.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
  if (ImGui::BeginTable("HudElements", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_ScrollY, ImVec2(0, ImGui::GetTextLineHeightWithSpacing() * 8))) {
    ImGui::TableSetupColumn(localization::Translate("Element"), ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn(localization::Translate("Rule"), ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 14);
    ImGui::TableHeadersRow();
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    if (ImGui::Selectable(localization::Label("Group defaults").c_str(), selected_element < 0, ImGuiSelectableFlags_SpanAllColumns)) selected_element = -1;
    ImGui::TableNextColumn();
    const auto effective = EffectiveRule(group);
    ImGui::TextUnformatted(localization::Translate(
        effective.hidden ? "Hidden"
        : effective.auto_hide ? "Auto-hide"
        : (effective.hide_combat || effective.hide_aic || effective.hide_dijiang || effective.hide_outside) ? "Context rules"
        : effective.transparency > 0 ? "Transparency"
        : "Game default"));
    for (int i = 0; i < static_cast<int>(std::size(hud_elements)); ++i) {
      auto& item = hud_elements[i];
      if (item.group != group.bit) continue;
      std::string text = std::string(item.label) + " " + localization::Translate(item.label);
      std::transform(text.begin(), text.end(), text.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
      if (text.find(query) == std::string::npos) continue;
      LoadElementRule(&item, group);
      ImGui::PushID(item.id);
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      if (ImGui::Selectable(localization::Label(item.label).c_str(), selected_element == i, ImGuiSelectableFlags_SpanAllColumns)) selected_element = i;
      ImGui::TableNextColumn();
      const auto effective = EffectiveRule(item, group);
      ImGui::TextUnformatted(localization::Translate(
          effective.hidden ? "Hidden"
          : effective.auto_hide ? "Auto-hide"
          : (effective.hide_combat || effective.hide_aic || effective.hide_dijiang || effective.hide_outside) ? "Context rules"
          : effective.transparency > 0 ? "Transparency"
          : "Game default"));
      if (!item.settings.override_group) {
        ImGui::SameLine();
        ImGui::TextDisabled("%s", localization::Translate("(inherited)"));
      }
      ImGui::PopID();
    }
    ImGui::EndTable();
  }
  auto* item = selected_element < 0 ? nullptr : &hud_elements[selected_element];
  auto inherited = group.settings;
  const std::string prefix = item ? std::string("UiAutoHideElement") + item->id : group.prefix;
  ImGui::PushID(prefix.c_str());
  if (auto* binding = item ? item->shortcut : group.shortcut) {
    if (ImGui::BeginTable("HudRuleShortcut", 2, ImGuiTableFlags_SizingStretchProp)) {
      ImGui::TableSetupColumn("Rule", ImGuiTableColumnFlags_WidthStretch);
      ImGui::TableSetupColumn("Shortcut", ImGuiTableColumnFlags_WidthFixed, 96.f);
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::SeparatorText(localization::Translate(item ? item->label : "Group defaults"));
      ImGui::TableNextColumn();
      shortcuts::DrawBinding(binding);
      ImGui::EndTable();
    }
  } else {
    ImGui::SeparatorText(localization::Translate(item ? item->label : "Group defaults"));
  }
  bool changed = false;
  if (item && ImGui::Checkbox(localization::Label("Override group settings").c_str(), &item->settings.override_group)) {
    if (item->settings.override_group) {
      item->settings = group.settings;
      item->settings.override_group = true;
    }
    changed = true;
  }
  auto& rule = item ? (item->settings.override_group ? item->settings : inherited) : group.settings;
  ImGui::BeginDisabled(item && !item->settings.override_group);
  ImGui::SetNextItemWidth(std::max(1.f, ImGui::GetContentRegionAvail().x * .52f));
  changed |= ImGui::SliderInt(localization::Label("Transparency").c_str(), &rule.transparency, 0, 100, "%d%%", ImGuiSliderFlags_AlwaysClamp);
  ImGui::SetItemTooltip("%s", localization::Translate("Transparency when shown, including automatic reveals. 0 is the original opacity; 100 is invisible."));
  if (ImGui::Checkbox(localization::Label("Hide").c_str(), &rule.hidden)) {
    if (rule.hidden) rule.auto_hide = false;
    changed = true;
  }
  ImGui::BeginDisabled(rule.hidden);
  bool automatic = rule.auto_hide && !rule.hidden;
  if (ImGui::Checkbox(localization::Label("Auto-hide").c_str(), &automatic)) {
    rule.auto_hide = automatic;
    changed = true;
  }
  ImGui::SetItemTooltip("%s", localization::Translate("Hide again after the reveal delay."));
  if (automatic) {
    ImGui::SetNextItemWidth(std::max(1.f, ImGui::GetContentRegionAvail().x * .52f));
    changed |= ImGui::SliderInt(localization::Label("Hide delay (seconds)").c_str(), &rule.idle_seconds, 3, 300);
    changed |= ImGui::Checkbox(localization::Label("Reveal on hover").c_str(), &rule.reveal_hover);
    if (rule.reveal_hover && group.bit != 16 && group.bit != 32)
      changed |= ImGui::Checkbox(localization::Label("Reveal group on hover").c_str(), &rule.reveal_group_hover);
    if ((item && item->notification) || (!item && (group.bit == 64 || group.bit == 128)))
      changed |= ImGui::Checkbox(localization::Label("Reveal on notification").c_str(), &rule.reveal_notification);
    if (group.bit == 16)
      changed |= ImGui::Checkbox(localization::Label("Reveal on quest update").c_str(), &rule.reveal_progress);
    ImGui::BeginDisabled(rule.hide_combat);
    if (group.combat) changed |= ImGui::Checkbox(localization::Label("Reveal in combat").c_str(), &rule.reveal_combat);
    ImGui::EndDisabled();
    changed |= ImGui::Checkbox(localization::Label("Reveal after menus").c_str(), &rule.reveal_menus);
  }
  if (ImGui::TreeNode(localization::Label("Context hiding").c_str())) {
    ImGui::BeginDisabled(rule.reveal_combat);
    changed |= ImGui::Checkbox(localization::Label("Hide during combat").c_str(), &rule.hide_combat);
    ImGui::EndDisabled();
    changed |= ImGui::Checkbox(localization::Label("Hide in AIC Mode").c_str(), &rule.hide_aic);
    changed |= ImGui::Checkbox(localization::Label("Hide on Dijiang").c_str(), &rule.hide_dijiang);
    changed |= ImGui::Checkbox(localization::Label("Hide outside the overworld").c_str(), &rule.hide_outside);
    ImGui::TreePop();
  }
  ImGui::EndDisabled();
  ImGui::EndDisabled();
  if (changed) SaveRule(item, &group);
  const int override_mode = item && item->hotkey_override >= 0 ? item->hotkey_override : group.hotkey_override;
  if (override_mode >= 0) {
    ImGui::TextDisabled("%s", localization::Translate(override_mode == 1 ? "Hotkey override: Hidden" : "Hotkey override: Shown"));
    ImGui::SameLine();
    if (ImGui::SmallButton(localization::Label("Resume configured rules").c_str())) ResumeRules(item, &group);
  } else if (item && !item->settings.override_group) {
    ImGui::TextDisabled("%s", localization::Translate("Using group settings, including transparency."));
  }
  if (!item && group.bit == 2048) {
    if (ImGui::Checkbox(localization::Label("Hide Top Gradient").c_str(), &dialogue_top_gradient))
      reshade::set_config_value(nullptr, "endfield-enhancer-mini", "UiAutoHideDialogueTopGradient", dialogue_top_gradient);
    if (ImGui::Checkbox(localization::Label("Hide Bottom Gradient").c_str(), &dialogue_bottom_gradient))
      reshade::set_config_value(nullptr, "endfield-enhancer-mini", "UiAutoHideDialogueBottomGradient", dialogue_bottom_gradient);
  }
  ImGui::PopID();
}

// One serializer serves both inherited group rules and independent overrides.
inline std::string RuleSpec(const ui_auto_hide::Settings& rule, uint32_t group, bool notification = false) {
  return "idle=" + std::to_string(rule.idle_seconds)
         + ",transparency=" + std::to_string(rule.transparency)
         + ",hidden=" + (rule.hidden ? "true" : "false")
         + ",autoHide=" + (rule.auto_hide ? "true" : "false")
         + ",hideCombat=" + (rule.hide_combat ? "true" : "false")
         + ",hideAic=" + (rule.hide_aic ? "true" : "false")
         + ",hideDijiang=" + (rule.hide_dijiang ? "true" : "false")
         + ",hideOutside=" + (rule.hide_outside ? "true" : "false")
         + ",revealHover=" + (rule.reveal_hover ? "true" : "false")
         + ",revealGroupHover=" + (rule.reveal_group_hover ? "true" : "false")
         + ",revealMenus=" + (rule.reveal_menus ? "true" : "false")
         + ",revealProgress=" + (group == 16 && rule.reveal_progress ? "true" : "false")
         + ",revealCombat=" + (rule.reveal_combat ? "true" : "false")
         + ",revealNotification=" + (notification && rule.reveal_notification ? "true" : "false")
         + ",dialogue=" + (group == 2048 ? "true" : "false");
}
namespace detail {
using namespace enhancer::detail;
using Tick = void (*)(void*, float, MethodInfo*);
inline Tick tick = nullptr;
inline void* entry = nullptr;
inline std::array<uint8_t, 32> patched{};
inline Il2CppMethod do_string = nullptr, get_env = nullptr;
inline Il2CppMethod get_key = nullptr, encrypt = nullptr, decrypt = nullptr;
inline void* (*string_new)(const char*) = nullptr;
inline int (*string_length)(void*) = nullptr;
inline const wchar_t* (*string_chars)(void*) = nullptr;
inline void (*format_exception)(void*, char*, int) = nullptr;
inline uint32_t (*gc_new)(void*, bool) = nullptr;
inline void (*gc_free)(uint32_t) = nullptr;
inline uintptr_t (*array_length)(void*) = nullptr;
inline std::atomic_uint32_t requested = 0;
inline std::atomic_bool stopping = false;
inline bool installed = false;
inline std::atomic_bool idle_ready = false;
inline uint32_t last_mask = 0;
inline uint32_t last_attempt = 0;
inline ULONGLONG next_update = 0;
inline ULONGLONG next_facility_update = 0;
inline uint32_t last_facility_mask = 0;

struct Root {
  void* object;
  uint32_t handle;
  explicit Root(void* value) : object(value), handle(value ? gc_new(value, true) : 0) {
    if (!handle) object = nullptr;
  }
  Root(const Root&) = delete;
  ~Root() {
    if (handle) gc_free(handle);
  }
};

inline bool Fail(const char* message) {
  compatibility::Reject(compatibility::Feature::LuaBridge, "Lua bridge runtime call failed; see log", compatibility::Stage::Failed);
  unavailable.store(true);
  status.store(4);
  Log(reshade::log::level::error, message);
  return false;
}

inline void* Call(Il2CppMethod method, void* object = nullptr, void** args = nullptr) {
  if (unavailable.load()) return nullptr;
  void* exception = nullptr;
  void* result = runtime_invoke(method, object, args, &exception);
  if (exception) {
    char message[2048] = "Endfield enhancer: UI visibility managed call failed: ";
    format_exception(exception, message + std::strlen(message), static_cast<int>(sizeof(message) - std::strlen(message)));
    message[sizeof(message) - 1] = '\0';
    Fail(message);
    return nullptr;
  }
  return result;
}

inline bool Execute(void* manager, const char* source, std::string* error = nullptr, std::string* attacks = nullptr, std::string* visibility = nullptr) {
  if (error) error->clear();
  if (attacks) attacks->clear();
  if (visibility) visibility->clear();
  Root code(string_new(source));
  Root key(Call(get_key));
  if (!code.object || !key.object) return Fail("Endfield enhancer: UI visibility could not prepare its Lua input.");
  void* args[] = {code.object, key.object};

  Root encoded(Call(encrypt, nullptr, args));
  if (!encoded.object) return Fail("Endfield enhancer: UI visibility Lua encoding failed.");
  args[0] = encoded.object;
  Root decoded(Call(decrypt, nullptr, args));
  const size_t length = std::strlen(source);
  if (!decoded.object || string_length(decoded.object) != static_cast<int>(length))
    return Fail("Endfield enhancer: UI visibility Lua loader round-trip failed.");
  const wchar_t* chars = string_chars(decoded.object);
  for (size_t i = 0; i < length; ++i) {
    if (chars[i] != static_cast<unsigned char>(source[i]))
      return Fail("Endfield enhancer: UI visibility Lua loader round-trip mismatch.");
  }
  Root result(Call(do_string, manager, args));
  if (unavailable.load()) return false;

  if (!result.object || (array_length(result.object) != 1 && !(error && array_length(result.object) == 2)
      && !(error && attacks && array_length(result.object) == 3) && !(error && attacks && visibility && array_length(result.object) == 4)))
    return Fail("Endfield enhancer: UI visibility Lua returned no acknowledgement; refusing silent retries.");
  for (size_t i = 1; i < array_length(result.object); ++i) {
    auto* output = i == 1 ? error : i == 2 ? attacks : visibility;
    void* message = *reinterpret_cast<void**>(static_cast<uint8_t*>(result.object) + 0x20 + i * sizeof(void*));
    if (message) {
      // Facility scripts return an optional error and exact hidden combat IDs.
      const wchar_t* chars = string_chars(message);
      const int message_length = string_length(message);
      output->reserve(message_length);
      for (int j = 0; j < message_length; ++j) output->push_back(chars[j] < 128 ? static_cast<char>(chars[j]) : '?');
    }
  }
  void* value = *reinterpret_cast<void**>(static_cast<uint8_t*>(result.object) + 0x20);
  return value && *static_cast<bool*>(object_unbox(value));
}

inline std::string VisibilityUpdateScript(uint32_t mask, const std::string& rules) {
  return "local s=rawget(_G,'__RenoDXMiniUIVisibility'); if not s then return false end; s.capture="
         + std::to_string(0) + "; local called,ok,err=pcall(s.set,"
         + std::to_string(mask) + "," + rules + "); if not called then return false,tostring(ok),'' end; return ok,err or '',s.report(),s.visibility and s.visibility() or ''";
}

inline bool mouse_active = false;
inline bool last_mouse_request = false;
inline ULONGLONG next_mouse_update = 0;
inline ULONGLONG next_mouse_log = 0;

inline void HookedTick(void* manager, float delta, MethodInfo* method) {
  tick(manager, delta, method);
  lod::OnPresent();
  if (stopping.load() || unavailable.load()) return;
  if (!mouse_smoothing::requested.load() && !mouse_active && !requested.load() && !shared_facilities::requested.load() && !last_mask && !last_facility_mask && !lod::requested.load() && !lod::detail::force_lod_dirty) {
    idle_ready.store(true, std::memory_order_release);
    return;
  }
  idle_ready.store(false, std::memory_order_release);
  const bool mouse_wanted = mouse_smoothing::requested.load();
  if (mouse_wanted != last_mouse_request) {
    last_mouse_request = mouse_wanted;
    next_mouse_update = 0;
  }
  if ((mouse_wanted || mouse_active) && GetTickCount64() >= next_mouse_update) {
    next_mouse_update = GetTickCount64() + 250;
    void* exception = nullptr;
    if (runtime_invoke(get_env, manager, nullptr, &exception) && !exception) {
      std::string error, mouse_report;
      const char* source = mouse_wanted
          ? "local s=rawget(_G,'__RenoDXMouseSmoothing'); if not s then return false end; local ok,err=s.set(true); return ok,err or '',s.report()"
          : "local s=rawget(_G,'__RenoDXMouseSmoothing'); if not s then return true end; return s.set(false)";
      bool ready = Execute(manager, source, &error, &mouse_report);
      if (!ready && error.empty() && mouse_wanted) {
        ready = Execute(manager, mouse_smoothing::kScript, &error) && Execute(manager, source, &error, &mouse_report);
      }
      if (ready) mouse_active = mouse_wanted;
      if (!mouse_report.empty()) {
        {
          const std::lock_guard lock(mouse_smoothing::status_mutex);
          mouse_smoothing::status = mouse_report;
        }
        if (GetTickCount64() >= next_mouse_log) {
          next_mouse_log = GetTickCount64() + 5000;
          Log(reshade::log::level::info, ("Endfield mouse smoothing: " + mouse_report).c_str());
        }
      }
      if (!error.empty()) {
        mouse_active = true;  // Keep the bridge alive until restoration acknowledges.
        mouse_smoothing::unavailable.store(true);
        mouse_smoothing::requested.store(false);
        Log(reshade::log::level::error, ("Endfield mouse smoothing: " + error).c_str());
      }
    }
  }
  const uint32_t facility_mask = compatibility::Allowed(compatibility::Feature::Facilities)
                                     ? shared_facilities::requested.load(std::memory_order_acquire)
                                     : 0;
  if (!shared_facilities::unavailable.load() && (facility_mask || last_facility_mask)
      && GetTickCount64() >= next_facility_update) {
    next_facility_update = GetTickCount64() + 250;
    void* exception = nullptr;
    if (runtime_invoke(get_env, manager, nullptr, &exception) && !exception) {
      std::string error;
      std::string attacks;
      char source[224];
      std::snprintf(source, sizeof(source),
                    "local s=rawget(_G,'__RenoDXMiniSharedFacilities'); if not s then return %s end; return s.set(%u,%llu)",
                    facility_mask ? "false" : "true", facility_mask, 0ull);
      if (!Execute(manager, source, &error, &attacks)) {
        if (error.empty() && Execute(manager, shared_facilities::kScript, &error)) Execute(manager, source, &error, &attacks);
      }
      if (!error.empty()) {
        attacks.clear();
        shared_facilities::unavailable.store(true);
        compatibility::Reject(compatibility::Feature::Facilities, "Shared facility script failed; see log", compatibility::Stage::Failed);
        Log(reshade::log::level::error, ("Endfield enhancer: shared facilities: " + error).c_str());
      }
      if (!shared_facilities::combat::Publish(attacks)) {
        shared_facilities::unavailable.store(true);
        compatibility::Reject(compatibility::Feature::Facilities, "Invalid shared facility snapshot", compatibility::Stage::Failed);
        Log(reshade::log::level::error, "Endfield enhancer: invalid shared combat entity snapshot; filtering stopped.");
      }
      last_facility_mask = facility_mask;
      if (facility_mask && !shared_facilities::unavailable.load() && !unavailable.load())
        compatibility::Activated(compatibility::Feature::Facilities, true);
    }
  }
  const uint32_t mask = compatibility::Allowed(compatibility::Feature::Ui) ? requested.load(std::memory_order_acquire) : 0;
  if (mask == 0 && last_mask == 0) return;
  const ULONGLONG now = GetTickCount64();
  if (mask == last_attempt && now < next_update) return;
  last_attempt = mask;
  next_update = now + 250;
  void* exception = nullptr;
  if (!runtime_invoke(get_env, manager, nullptr, &exception) || exception) {
    status.store(2);
    return;
  }
  static std::string published_rules;
  std::string source;
  {
    const std::lock_guard lock(auto_hide_mutex);
    source = VisibilityUpdateScript(mask, last_mask && published_rules == auto_hide_spec ? "nil" : auto_hide_spec);
    published_rules = auto_hide_spec;
  }
  std::string ui_error, ui_report, visibility;
  bool ready = Execute(manager, source.c_str(), &ui_error, &ui_report, &visibility);
  if (!ready && ui_error.empty() && !unavailable.load() && mask) {
    // A scene/environment reset or expired heartbeat discarded the Lua state.
    // Reinstallation must receive the full rules even when preferences match.
    source = VisibilityUpdateScript(mask, published_rules);
    ready = Execute(manager, kScript) && Execute(manager, source.c_str(), &ui_error, &ui_report, &visibility);
  }
  if (unavailable.load()) return;
  if (!ui_error.empty()) {
    published_rules.clear();
    // A consumer's Lua error is not a broken native bridge. Restore its UI and
    // revoke only that consumer, leaving facilities operational.
    Execute(manager, "local s=rawget(_G,'__RenoDXMiniUIVisibility'); if s then pcall(s.stop) end; return true");
    compatibility::Reject(compatibility::Feature::Ui, "UI visibility script failed; see log", compatibility::Stage::Failed);
    Log(reshade::log::level::error, ("Endfield UI visibility: " + ui_error).c_str());
    last_mask = 0;
    status.store(2);
    return;
  }
  if (!ready) {
    published_rules.clear();
    if (!mask) last_mask = 0;
    status.store(mask ? 2 : 0);
    return;
  }
  if (!ui_report.empty()) Log(reshade::log::level::info, ("Endfield HUD auto-hide: " + ui_report).c_str());
  // Snapshot values originate from the Lua controller, never from render-thread UI guesses.
  for (auto& group : auto_hide_elements) group.observed.store(-1);
  for (auto& item : hud_elements) item.observed.store(-1);
  std::string_view remaining = visibility;
  while (!remaining.empty()) {
    const auto end = remaining.find(';');
    if (end == std::string_view::npos) break;
    const auto entry = remaining.substr(0, end);
    remaining.remove_prefix(end + 1);
    if (entry.size() < 3 || entry[entry.size() - 2] != '=' || (entry.back() != '0' && entry.back() != '1')) continue;
    const auto id = entry.substr(0, entry.size() - 2);
    for (auto& group : auto_hide_elements) if (id == std::to_string(group.bit)) group.observed.store(entry.back() - '0');
    for (auto& item : hud_elements) if (id == item.id) item.observed.store(entry.back() - '0');
  }
  last_mask = mask;
  if (mask) compatibility::Activated(compatibility::Feature::Ui, true);
  status.store(mask ? 3 : 0);
}

inline bool UpdateHook(bool attach) {
  return native_hooks::Update(attach ? "UI visibility install" : "UI visibility removal", [attach]() -> LONG {
    return attach ? native_hooks::Attach(&tick, HookedTick) : native_hooks::Detach(&tick, HookedTick);
  });
}

inline bool Resolve() {
  const auto failed = [](const char* reason) {
    static std::string previous;
    if (previous != reason) {
      Log(reshade::log::level::warning, (std::string("Endfield Lua bridge validation failed: ") + reason).c_str());
    }
    previous = reason;
    return false;
  };
  if (!compatibility::Require(compatibility::Feature::LuaBridge)) return failed("required runtime dependency unavailable");
  HMODULE module = GetModuleHandleW(L"GameAssembly.dll");
  if (!module) return failed("GameAssembly.dll not loaded");
  const auto image = FindImage("Lua.Beyond.dll");
  if (!image) return failed("Lua.Beyond.dll image missing or ambiguous");
  if (!ResolveExport(module, "il2cpp_string_new", &string_new)) return failed("missing export: il2cpp_string_new");
  if (!ResolveExport(module, "il2cpp_string_length", &string_length)) return failed("missing export: il2cpp_string_length");
  if (!ResolveExport(module, "il2cpp_string_chars", &string_chars)) return failed("missing export: il2cpp_string_chars");
  if (!ResolveExport(module, "il2cpp_format_exception", &format_exception)) return failed("missing export: il2cpp_format_exception");
  if (!ResolveExport(module, "il2cpp_gchandle_new", &gc_new)) return failed("missing export: il2cpp_gchandle_new");
  if (!ResolveExport(module, "il2cpp_gchandle_free", &gc_free)) return failed("missing export: il2cpp_gchandle_free");
  if (!ResolveExport(module, "il2cpp_array_length", &array_length)) return failed("missing export: il2cpp_array_length");
  auto method = FindMethod(image, "Beyond.Lua", "LuaManager", "Tick", 1);
  do_string = FindMethod(image, "Beyond.Lua", "LuaManager", "DoString", 1);
  get_env = FindMethod(image, "Beyond.Lua", "LuaManager", "get_luaEnv", 0);
  const auto xlua = FindImage("XLua.Runtime.dll");
  if (!method) return failed("LuaManager.Tick/1 missing or ambiguous");
  if (!do_string) return failed("LuaManager.DoString/1 missing or ambiguous");
  if (!get_env) return failed("LuaManager.get_luaEnv/0 missing or ambiguous");
  if (!xlua) return failed("XLua.Runtime.dll image missing or ambiguous");
  get_key = FindMethod(xlua, "Beyond.Lua", "LuaCypher", "GetKey", 0);
  decrypt = FindMethod(xlua, "Beyond.Lua", "LuaCypher", "DecryptLuaString", 1);
  void* (*class_methods)(void*, void**) = nullptr;
  const char* (*method_name)(void*) = nullptr;
  uint32_t (*param_count)(void*) = nullptr;
  const void* (*param_type)(void*, uint32_t) = nullptr;
  int (*type_kind)(const void*) = nullptr;
  const void* (*return_type)(void*) = nullptr;
  uint32_t (*method_flags)(void*, uint32_t*) = nullptr;
  if (!get_key) return failed("LuaCypher.GetKey/0 missing or ambiguous");
  if (!decrypt) return failed("LuaCypher.DecryptLuaString/1 missing or ambiguous");
  if (!ResolveExport(module, "il2cpp_class_get_methods", &class_methods)) return failed("missing export: il2cpp_class_get_methods");
  if (!ResolveExport(module, "il2cpp_method_get_name", &method_name)) return failed("missing export: il2cpp_method_get_name");
  if (!ResolveExport(module, "il2cpp_method_get_param_count", &param_count)) return failed("missing export: il2cpp_method_get_param_count");
  if (!ResolveExport(module, "il2cpp_method_get_param", &param_type)) return failed("missing export: il2cpp_method_get_param");
  if (!ResolveExport(module, "il2cpp_type_get_type", &type_kind)) return failed("missing export: il2cpp_type_get_type");
  if (!ResolveExport(module, "il2cpp_method_get_return_type", &return_type)) return failed("missing export: il2cpp_method_get_return_type");
  if (!ResolveExport(module, "il2cpp_method_get_flags", &method_flags)) return failed("missing export: il2cpp_method_get_flags");
  if (type_kind(param_type(method, 0)) != 12) return failed("LuaManager.Tick parameter 0 is not float");
  if (type_kind(return_type(method)) != 1) return failed("LuaManager.Tick return type is not void");
  if (method_flags(method, nullptr) & 0x10) return failed("LuaManager.Tick is static; expected instance method");
  if (method_flags(do_string, nullptr) & 0x10) return failed("LuaManager.DoString is static; expected instance method");
  if (type_kind(param_type(do_string, 0)) != 14) return failed("LuaManager.DoString parameter 0 is not string");
  const auto crypto = class_from_name(xlua, "Security", "XXTEA");
  if (!crypto) return failed("Security.XXTEA class missing");
  Il2CppMethod resolved_encrypt = nullptr;
  void* iterator = nullptr;
  while (void* candidate = class_methods(crypto, &iterator)) {
    if (std::strcmp(method_name(candidate), "EncryptToBase64String") || param_count(candidate) != 2) continue;

    if (type_kind(param_type(candidate, 0)) == 14 && type_kind(param_type(candidate, 1)) == 14) {
      if (resolved_encrypt) return failed("Security.XXTEA.EncryptToBase64String(string,string) has multiple matches in current metadata");
      resolved_encrypt = candidate;
    }
  }
  if (!resolved_encrypt) return failed("Security.XXTEA.EncryptToBase64String(string,string) missing");
  entry = NativePointer(method);
  if (!entry) return failed("LuaManager.Tick native pointer unavailable or not executable");
  if (!compatibility::Target(compatibility::Feature::LuaBridge, module, entry))
    return failed("LuaManager.Tick target outside permitted executable module range");
  if (!compatibility::Target(compatibility::Feature::LuaBridge, module, NativePointer(do_string)))
    return failed("LuaManager.DoString native pointer unavailable or outside permitted executable module range");
  encrypt = resolved_encrypt;
  tick = reinterpret_cast<Tick>(entry);
  return true;
}
}  // namespace detail

inline void OnPresent() {
  using namespace detail;
  // Numeric resets also write bindings directly, without change callbacks.
  const std::array switches = {hide_all, hide_uid, hide_bar, hide_ping, hide_quest, hide_map,
                              hide_map_buttons, hide_menu_buttons, hide_utility, hide_low_energy,
                              shared_facilities::hide[0], shared_facilities::hide[1],
                              shared_facilities::hide[2], shared_facilities::hide[3]};
  static std::array<float, 14> previous_switches{};
  if (switches != previous_switches) {
    previous_switches = switches;
    rules_dirty.store(true);
  }
  if (!mouse_smoothing::requested.load() && !rules_dirty.load() && !requested.load() && !shared_facilities::requested.load()
      && !shared_facilities::combat::installed && !installed
      && !lod::requested.load() && !lod::detail::force_lod_dirty && !lod::detail::force_lod0_applied) return;
  shared_facilities::OnPresent();
  static uint32_t automatic = 0;
  if (rules_dirty.exchange(false)) {
    if (!dialogue_gradients_loaded) {
      // Preserve the previous combined selection as the defaults for the split options.
      reshade::get_config_value(nullptr, "endfield-enhancer-mini", "UiAutoHideDialogueGradients", dialogue_top_gradient);
      dialogue_bottom_gradient = dialogue_top_gradient;
      reshade::get_config_value(nullptr, "endfield-enhancer-mini", "UiAutoHideDialogueTopGradient", dialogue_top_gradient);
      reshade::get_config_value(nullptr, "endfield-enhancer-mini", "UiAutoHideDialogueBottomGradient", dialogue_bottom_gradient);
      dialogue_gradients_loaded = true;
    }
    // Compare the small native settings first. Serializing the entire catalog
    // every heartbeat created thousands of temporary strings on the render thread.
    static std::array<ui_auto_hide::Settings, std::size(auto_hide_elements) + std::size(hud_elements)> previous_rules{};
    static bool previous_top = false, previous_bottom = false;
    decltype(previous_rules) current_rules{};
    size_t rule_index = 0;
    for (auto& group : auto_hide_elements) {
      ui_auto_hide::Load(&group.settings, "endfield-enhancer-mini", group.prefix);
      if (auto* legacy = LegacyGroupHide(group.bit)) group.settings.hidden = *legacy >= .5f;
      current_rules[rule_index++] = EffectiveRule(group);
      for (auto& item : hud_elements) {
        if (item.group != group.bit) continue;
        LoadElementRule(&item, group);
        current_rules[rule_index++] = EffectiveRule(item, group);
      }
    }
    if (current_rules != previous_rules || previous_top != dialogue_top_gradient || previous_bottom != dialogue_bottom_gradient) {
      previous_rules = current_rules;
      previous_top = dialogue_top_gradient;
      previous_bottom = dialogue_bottom_gradient;
      automatic = 0;
      std::string spec = "{detailed=true,";
      for (auto& group : auto_hide_elements) {
        const auto rule = EffectiveRule(group);
        if (rule.transparency > 0 || rule.hidden || rule.auto_hide || rule.hide_combat || rule.hide_aic || rule.hide_dijiang || rule.hide_outside
            || (group.bit == 2048 && (dialogue_top_gradient || dialogue_bottom_gradient))) automatic = 1024;
        spec += "[" + std::to_string(group.bit) + "]={" + RuleSpec(rule, group.bit)
                + ",topGradient=" + (group.bit == 2048 && dialogue_top_gradient ? "true" : "false")
                + ",bottomGradient=" + (group.bit == 2048 && dialogue_bottom_gradient ? "true" : "false") + "},";
        for (auto& item : hud_elements) {
          if (item.group != group.bit) continue;
          const auto effective = EffectiveRule(item, group);
          if (effective.transparency > 0 || effective.hidden || effective.auto_hide || effective.hide_combat || effective.hide_aic || effective.hide_dijiang || effective.hide_outside) automatic = 1024;
          spec += "['" + std::string(item.id) + "']={" + RuleSpec(effective, item.group, item.notification)
                  + ",panel='" + item.panel + "',path='" + item.path + "',top='" + item.top + "',badge='" + item.badge + "',group=" + std::to_string(item.group)
                  + ",remainder=" + (item.remainder ? "true" : "false") + "},";
        }
      }
      spec += "}";
      {
        const std::lock_guard lock(auto_hide_mutex);
        auto_hide_spec = std::move(spec);
      }
    }
  }
  // Detailed rules own group/element hiding so temporary Show can override it.
  // Whole UI and the independent power warning keep their existing direct switches.
  requested.store((hide_all >= .5f ? 1u : 0u) | (hide_low_energy >= .5f ? 512u : 0u) | automatic,
                  std::memory_order_release);
  if (requested.load() && !compatibility::Require(compatibility::Feature::Ui)) requested.store(0);
  if (!installed && !lod::requested.load()) {
    lod::detail::force_lod_dirty.store(false);
  }
  const bool wanted = mouse_smoothing::requested.load() || requested.load() || shared_facilities::requested.load()
                      || lod::requested.load() || lod::detail::force_lod0_applied || lod::detail::force_lod_dirty;
  if (wanted) idle_ready.store(false);
  if (installed && !wanted && idle_ready.load(std::memory_order_acquire)) {
    if (!std::memcmp(entry, patched.data(), patched.size()) && UpdateHook(false)) installed = false;
    return;
  }
  if (installed || unavailable.load() || stopping.load() || !wanted) return;
  static ULONGLONG next_resolve = 0;
  if (GetTickCount64() < next_resolve) return;
  next_resolve = GetTickCount64() + 2000;
  if (!native_hooks::retry_safe) {
    unavailable.store(true);
    status.store(4);
    return;
  }
  if (!compatibility::Allowed(compatibility::Feature::LuaBridge)) return;
  if (!ResolveApi() || !FindImage("Lua.Beyond.dll") || !FindImage("XLua.Runtime.dll")) return;
  if (!Resolve()) {
    status.store(2);
    return;
  }
  if (!UpdateHook(true)) {
    allocation_failed.store(native_hooks::last_error == ERROR_NOT_ENOUGH_MEMORY);
    unavailable.store(!native_hooks::retry_safe);
    status.store(native_hooks::retry_safe ? 2 : 4);
    return;
  }
  allocation_failed.store(false);
  Log(reshade::log::level::info, "Endfield: UI/LOD tick hook installed.");
  std::memcpy(patched.data(), entry, patched.size());
  installed = true;
  compatibility::Activated(compatibility::Feature::LuaBridge, true);
  status.store(1);
}

inline void Shutdown() {
  using namespace detail;
  stopping.store(true);
  mouse_smoothing::requested.store(false);
  requested.store(0);
  shared_facilities::requested.store(0);
  shared_facilities::combat::Shutdown();
  // Installed Lua controllers restore their owned state when the heartbeat expires.
  if (installed && !std::memcmp(entry, patched.data(), patched.size()) && UpdateHook(false)) installed = false;
}
}  // namespace endfield::ui_visibility
