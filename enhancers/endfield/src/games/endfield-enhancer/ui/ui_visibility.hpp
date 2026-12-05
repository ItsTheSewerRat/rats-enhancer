#pragma once

#include <cctype>

#include "../audio/field_player.hpp"
#include "../core/native_hooks.hpp"
#include "../core/performance_capture.hpp"
#include "../tracker/tracker.hpp"
#include "../world/lod.hpp"
#include "../world/npc_distance.hpp"
#include "../world/shared_facilities.hpp"
#include "./camera_tags.hpp"
#include "./tool_reticle.hpp"
#include "./ui_visibility_elements.hpp"
#include "./ui_visibility_script.hpp"
#include "./utility_wheel.hpp"
#include "./world_freeze.hpp"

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
inline ui_auto_hide::Settings EffectiveRule(const HudElement& item, const AutoHideElement& group) {
  auto rule = item.settings.override_group ? item.settings : group.settings;
  if (!item.settings.override_group) {
    if (auto* legacy = LegacyElementHide(item)) rule.hidden |= *legacy >= .5f;
  }
  return rule;
}
inline void DrawAutoHide() {
  static int selected_group = 0, selected_element = -1;
  static char filter[128] = {};
  ImGui::TextWrapped("%s", localization::Translate("Choose a group, then edit its defaults or override an individual element. Hide takes priority over reveal rules."));
  ImGui::SetNextItemWidth(-1.f);
  if (ImGui::BeginCombo(localization::Label("HUD group").c_str(), selected_group == 9    ? localization::Translate("Activity Record")
                                                                  : selected_group == 10 ? localization::Translate("Field Player MK-I")
                                                                                         : localization::Translate(auto_hide_elements[selected_group].label))) {
    for (int i = 0; i < static_cast<int>(auto_hide_elements.size()); ++i) {
      if (ImGui::Selectable(localization::Label(auto_hide_elements[i].label).c_str(), i == selected_group)) {
        selected_group = i;
        selected_element = -1;
      }
    }
    if (ImGui::Selectable(localization::Label("Activity Record").c_str(), selected_group == 9)) selected_group = 9;
    if (ImGui::Selectable(localization::Label("Field Player MK-I").c_str(), selected_group == 10)) selected_group = 10;
    ImGui::EndCombo();
  }
  if (selected_group == 9) {
    ui_auto_hide::Draw(&tracker::auto_hide_settings, tracker::kConfig, true, "", false, true);
    return;
  }
  if (selected_group == 10) {
    ui_auto_hide::Draw(&field_player::auto_hide_settings, "endfield-enhancer", false, "FieldPlayer");
    return;
  }
  auto& group = auto_hide_elements[selected_group];
  ui_auto_hide::Load(&group.settings, "endfield-enhancer", group.prefix);
  if (auto* legacy = LegacyGroupHide(group.bit)) group.settings.hidden = *legacy >= .5f;
  for (auto& element : hud_elements) {
    if (element.group != group.bit) continue;
    ui_auto_hide::Load(&element.settings, "endfield-enhancer", (std::string("UiAutoHideElement") + element.id).c_str());
    auto* legacy = LegacyElementHide(element);
    if (!legacy || *legacy < .5f || element.settings.override_group) continue;
    ImGui::PushID(element.id);
    ImGui::TextWrapped("%s", localization::Format("{0} is hidden by an older saved Hide setting, independently of group defaults.",
                                                  {localization::Translate(element.label)})
                                 .c_str());
    if (ImGui::SmallButton(localization::Label("Clear saved Hide setting").c_str())) ClearLegacyElementHide(element);
    ImGui::PopID();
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
    ImGui::TextUnformatted(localization::Translate(
        group.settings.hidden ? "Hidden"
        : group.settings.auto_hide ? "Auto-hide"
        : (group.settings.hide_combat || group.settings.hide_aic || group.settings.hide_dijiang || group.settings.hide_outside) ? "Context rules"
        : group.settings.transparency > 0 ? "Transparency"
        : "Game default"));
    for (int i = 0; i < static_cast<int>(std::size(hud_elements)); ++i) {
      auto& item = hud_elements[i];
      if (item.group != group.bit) continue;
      std::string text = std::string(item.label) + " " + localization::Translate(item.label);
      std::transform(text.begin(), text.end(), text.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
      if (text.find(query) == std::string::npos) continue;
      ui_auto_hide::Load(&item.settings, "endfield-enhancer", (std::string("UiAutoHideElement") + item.id).c_str());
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
  auto inherited = item ? EffectiveRule(*item, group) : group.settings;
  const std::string prefix = item ? std::string("UiAutoHideElement") + item->id : group.prefix;
  ImGui::PushID(prefix.c_str());
  ImGui::SeparatorText(localization::Translate(item ? item->label : "Group defaults"));
  if (item && ImGui::Checkbox(localization::Label("Override group settings").c_str(), &item->settings.override_group)) {
    if (item->settings.override_group) {
      item->settings = inherited;
      item->settings.override_group = true;
    }
    ui_auto_hide::Save(item->settings, "endfield-enhancer", prefix.c_str());
  }
  auto& rule = item ? (item->settings.override_group ? item->settings : inherited) : group.settings;
  ImGui::BeginDisabled(item && !item->settings.override_group);
  if (ImGui::Checkbox(localization::Label("Hide this element / group").c_str(), &rule.hidden)) {
    reshade::set_config_value(nullptr, "endfield-enhancer", (prefix + "Hidden").c_str(), rule.hidden);
    if (!item) {
      if (auto* legacy = LegacyGroupHide(group.bit)) {
        const std::unique_lock lock(renodx::utils::mutex::global_mutex);
        // SaveSettings serializes Setting's cached value, not its binding.
        // Update both so reloads and shortcuts agree with the new editor.
        for (auto* setting : *renodx::utils::settings::settings) {
          if (setting->binding == legacy) setting->Set(rule.hidden ? 1.f : 0.f)->Write();
        }
        renodx::utils::settings::SaveSettings();
      }
    }
  }
  if (ImGui::SliderInt(localization::Label("Transparency").c_str(), &rule.transparency, 0, 100, "%d%%")) {
    reshade::set_config_value(nullptr, "endfield-enhancer", (prefix + "Transparency").c_str(), rule.transparency);
  }
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("%s", localization::Translate("0 keeps the original opacity; 100 is invisible. Transparent controls remain interactive."));
  }
  ImGui::BeginDisabled(rule.hidden);
  if (ImGui::Checkbox(localization::Label("Auto-hide after idle timeout").c_str(), &rule.auto_hide))
    reshade::set_config_value(nullptr, "endfield-enhancer", (prefix + "AutoHide").c_str(), rule.auto_hide);
  if (rule.auto_hide) {
    if (ImGui::SliderInt(localization::Label("Auto-hide delay (seconds)").c_str(), &rule.idle_seconds, 3, 300))
      reshade::set_config_value(nullptr, "endfield-enhancer", (prefix + "IdleSeconds").c_str(), rule.idle_seconds);
    if (ImGui::Checkbox(localization::Label("Reappear on hover").c_str(), &rule.reveal_hover))
      reshade::set_config_value(nullptr, "endfield-enhancer", (prefix + "RevealHover").c_str(), rule.reveal_hover);
    if (rule.reveal_hover && group.bit != 16 && group.bit != 32 && ImGui::Checkbox(localization::Label("Reveal whole group on hover").c_str(), &rule.reveal_group_hover))
      reshade::set_config_value(nullptr, "endfield-enhancer", (prefix + "RevealGroupHover").c_str(), rule.reveal_group_hover);
    if (((item && item->notification) || (!item && (group.bit == 64 || group.bit == 128))) && ImGui::Checkbox(localization::Label("Reveal while a notification is pending").c_str(), &rule.reveal_notification))
      reshade::set_config_value(nullptr, "endfield-enhancer", (prefix + "RevealNotification").c_str(), rule.reveal_notification);
  }
  if (ImGui::TreeNode(localization::Label("Context and reveal rules").c_str())) {
    ui_auto_hide::Draw(&rule, "endfield-enhancer", false, prefix.c_str(), group.bit == 16, group.combat, true);
    ImGui::TreePop();
  }
  ImGui::EndDisabled();
  ImGui::EndDisabled();
  if (!item && group.bit == 2048) {
    if (ImGui::Checkbox(localization::Label("Hide Top Gradient").c_str(), &dialogue_top_gradient))
      reshade::set_config_value(nullptr, "endfield-enhancer", "UiAutoHideDialogueTopGradient", dialogue_top_gradient);
    if (ImGui::Checkbox(localization::Label("Hide Bottom Gradient").c_str(), &dialogue_bottom_gradient))
      reshade::set_config_value(nullptr, "endfield-enhancer", "UiAutoHideDialogueBottomGradient", dialogue_bottom_gradient);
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
inline ULONGLONG next_tracker_update = 0;
inline ULONGLONG next_wheel_update = 0;
inline bool tracker_scan_pending = false;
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

inline bool Execute(void* manager, const char* source, std::string* error = nullptr, std::string* attacks = nullptr) {
  if (error) error->clear();
  if (attacks) attacks->clear();
  performance_capture::Measure encoding(performance_capture::Job::BridgeEncode);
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
  encoding.Finish();
  Root result([&] {
    const performance_capture::Measure timing(performance_capture::Job::BridgeRun);
    return Call(do_string, manager, args);
  }());
  const performance_capture::Measure copying(performance_capture::Job::BridgeResult);
  if (unavailable.load()) return false;

  if (!result.object || (array_length(result.object) != 1 && !(error && array_length(result.object) == 2) && !(error && attacks && array_length(result.object) == 3)))
    return Fail("Endfield enhancer: UI visibility Lua returned no acknowledgement; refusing silent retries.");
  for (size_t i = 1; i < array_length(result.object); ++i) {
    auto* output = i == 1 ? error : attacks;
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
  return "local s=rawget(_G,'__RenoDXUIVisibility'); if not s then return false end; s.capture="
         + std::to_string(performance_capture::active.load()) + "; local called,ok,err=pcall(s.set,"
         + std::to_string(mask) + "," + rules + "); if not called then return false,tostring(ok),'' end; return ok,err or '',s.report()";
}

inline void HookedTick(void* manager, float delta, MethodInfo* method) {
  {
    const performance_capture::Measure timing(performance_capture::Job::NativeTick);
    tick(manager, delta, method);
  }
  lod::OnPresent();
  const performance_capture::Measure bridge_timing(performance_capture::Job::Bridge);
  if (stopping.load() || unavailable.load()) return;
  static bool tracker_live = false, wheel_live = false, player_live = false, reticle_live = false;
  static ULONGLONG reticle_update = 0;
  if ((tool_reticle::Wanted() || reticle_live) && GetTickCount64() >= reticle_update) {
    reticle_update = GetTickCount64() + 100;
    void* exception = nullptr;
    if (runtime_invoke(get_env, manager, nullptr, &exception) && !exception) {
      const bool wanted = tool_reticle::Wanted() && compatibility::Allowed(compatibility::Feature::LuaBridge);
      if (Execute(manager, wanted ? tool_reticle::kScript : tool_reticle::kStop)) reticle_live = wanted;
    }
  }
  if (camera_tags::state.load(std::memory_order_acquire) == 1) {
    void* exception = nullptr;
    if (!runtime_invoke(get_env, manager, nullptr, &exception) || exception) return;
    int expected = 1;
    if (camera_tags::state.compare_exchange_strong(expected, 2, std::memory_order_acq_rel)) {
      std::string error, encoded;
      const std::string source = std::string(camera_tags::relative ? "local relative=true\n" : "local relative=false\n") + camera_tags::kScript;
      bool success = Execute(manager, source.c_str(), &error, &encoded);
      camera_tags::name.clear();
      success &= !encoded.empty() && encoded.size() <= 254 && encoded.size() % 2 == 0;
      if (success) {
        for (size_t i = 0; i < encoded.size(); i += 2) {
          const auto hi = std::string_view("0123456789abcdef").find(encoded[i]);
          const auto lo = std::string_view("0123456789abcdef").find(encoded[i + 1]);
          if (hi == std::string_view::npos || lo == std::string_view::npos) {
            success = false;
            break;
          }
          camera_tags::name.push_back(static_cast<char>(hi * 16 + lo));
        }
      }
      camera_tags::state.store(success ? 3 : 4, std::memory_order_release);
    }
  }

  static ULONGLONG next_freeze_update = 0;
  static bool last_freeze_requested = false;
  world_freeze::EnforceFreecam(!camera::unavailable && !unavailable.load()
                               && compatibility::Allowed(compatibility::Feature::Camera) && compatibility::Allowed(compatibility::Feature::LuaBridge));
  if (world_freeze::requested.load() || world_freeze::live.load()) {
    const bool wanted = world_freeze::requested.load();
    if (wanted != last_freeze_requested || GetTickCount64() >= next_freeze_update) {
      void* freeze_exception = nullptr;
      if (!runtime_invoke(get_env, manager, nullptr, &freeze_exception) || freeze_exception) return;
      last_freeze_requested = wanted;
      next_freeze_update = GetTickCount64() + 250;
      std::string error;
      // A failed acquisition can still own a source and require cleanup.
      world_freeze::live.store(true);
      const bool success = Execute(manager, wanted ? world_freeze::kStartScript : world_freeze::kStopScript, &error);
      if (success) {
        world_freeze::live.store(wanted);
        if (wanted)
          world_freeze::status.store(2);
        else if (world_freeze::status.load() != 3)
          world_freeze::status.store(0);
      } else {
        world_freeze::pending_freecam.store(false);
        world_freeze::requested.store(false);
        world_freeze::status.store(wanted ? 3 : 5);
        static std::string last_error;
        if (error != last_error) {
          Log(reshade::log::level::warning, ("Endfield freeze: " + error).c_str());
          last_error = error;
        }
      }
    }
  }

  if (!lod::requested.load() && !lod::detail::force_lod_dirty && !lod::detail::force_lod0_applied
      && !requested.load() && !shared_facilities::requested.load() && !tracker::requested.load()
      && !utility_wheel::requested.load() && !field_player::requested.load() && !world_freeze::requested.load() && camera_tags::state.load() != 1 && !tool_reticle::Wanted() && !reticle_live) {
    tracker::Suspend();
    std::string error;
    bool restored = !world_freeze::live.load();
    if (player_live) restored &= Execute(manager, field_player::kStopScript, &error);
    if (tracker_live) restored &= Execute(manager, tracker::kStopScript.c_str(), &error);
    if (wheel_live) restored &= Execute(manager, utility_wheel::kStopScript, &error);
    if (last_mask) restored &= Execute(manager, "local s=rawget(_G,'__RenoDXUIVisibility'); if s then s.stop() end return true", &error);
    if (last_facility_mask) restored &= Execute(manager, "local s=rawget(_G,'__RenoDXSharedFacilities'); if s then s.set(0) end return true", &error);
    if (restored && error.empty()) {
      player_live = tracker_live = wheel_live = false;
      last_mask = last_facility_mask = last_attempt = 0;
      tracker_scan_pending = false;
      field_player::editing.store(false);
      idle_ready.store(true, std::memory_order_release);
    }
    return;
  }
  idle_ready.store(false, std::memory_order_release);
  const bool player_allowed = field_player::requested.load() && compatibility::Allowed(compatibility::Feature::FieldPlayer);
  const bool tracker_allowed = tracker::requested.load() && compatibility::Allowed(compatibility::Feature::Tracker);
  const bool wheel_allowed = utility_wheel::requested.load(std::memory_order_acquire)
                             && compatibility::Allowed(compatibility::Feature::UtilityWheel);
  // Stop queued work before restoring a disabled consumer on the game thread.
  if (!tracker_allowed) {
    tracker::Suspend();
    tracker_scan_pending = false;
    next_tracker_update = 0;
  }
  const bool bridge_allowed = compatibility::Allowed(compatibility::Feature::LuaBridge);
  if ((player_live && !player_allowed) || (tracker_live && !tracker_allowed) || (wheel_live && !wheel_allowed)
      || (!bridge_allowed && (last_mask || last_facility_mask))) {
    void* exception = nullptr;
    if (runtime_invoke(get_env, manager, nullptr, &exception) && !exception) {
      std::string error;
      if (player_live && !player_allowed) {
        field_player::editing.store(false);
        player_live = !Execute(manager, field_player::kStopScript, &error);
        if (!error.empty()) Log(reshade::log::level::warning, ("Field Player cleanup: " + error).c_str());
      }
      if (tracker_live && !tracker_allowed) {
        tracker_live = !Execute(manager, tracker::kStopScript.c_str(), &error);
        if (!error.empty()) Log(reshade::log::level::warning, ("Activity Record cleanup: " + error).c_str());
      }
      if (wheel_live && !wheel_allowed) {
        wheel_live = !Execute(manager, utility_wheel::kStopScript, &error);
        if (!error.empty()) Log(reshade::log::level::warning, ("Utility wheel cleanup: " + error).c_str());
      }
      if (!bridge_allowed && last_mask) {
        Execute(manager, "local s=rawget(_G,'__RenoDXUIVisibility'); if s then return s.set(0) end return true");
        last_mask = last_attempt = 0;
      }
      if (!bridge_allowed && last_facility_mask) {
        Execute(manager, "local s=rawget(_G,'__RenoDXSharedFacilities'); if s then local ok,err=s.set(0); return ok,err end return true", &error);
        last_facility_mask = 0;
      }
    }
  }
  if (const int control = field_player::control.exchange(0); control && bridge_allowed && player_allowed && player_live) {
    std::string error;
    if (!Execute(manager, ("local playerControl=" + std::to_string(control) + "\n" + field_player::kControlScript).c_str(), &error)
        && !error.empty()) Log(reshade::log::level::warning, ("Field Player control: " + error).c_str());
  }
  if (!bridge_allowed) return;
  static uint64_t next_player_update = 0;
  if (player_allowed && GetTickCount64() >= next_player_update) {
    const performance_capture::Measure timing(performance_capture::Job::Player);
    next_player_update = GetTickCount64() + 500;
    void* exception = nullptr;
    if (runtime_invoke(get_env, manager, nullptr, &exception) && !exception) {
      std::string error;
      const std::string translations = field_player::TranslationScript();
      std::string player_output;
      bool ready = Execute(manager, (translations + field_player::kUpdateScript).c_str(), &error, &player_output);
      if (const auto separator = player_output.find('\n'); separator != std::string::npos) {
        if (separator < 32768 && player_output.substr(0, separator) != field_player::saved_preferences) {
          field_player::saved_preferences = player_output.substr(0, separator);
          reshade::set_config_value(nullptr, "endfield-enhancer", "FieldPlayerLibrary", field_player::saved_preferences.c_str());
        }
        const auto diagnostic_start = player_output.find('\n', separator + 1);
        field_player::editing.store(diagnostic_start == separator + 2 && player_output[separator + 1] == '1');
        const std::string diagnostic = diagnostic_start == std::string::npos ? std::string{} : player_output.substr(diagnostic_start + 1);
        static std::string last_player_diagnostic;
        if (diagnostic != last_player_diagnostic) {
          last_player_diagnostic = diagnostic;
          if (!last_player_diagnostic.empty()) Log(reshade::log::level::info, ("Field Player: " + last_player_diagnostic).c_str());
        }
      }
      if (!ready && error.empty() && !unavailable.load())
        ready = Execute(manager, (translations + field_player::kInstallScript).c_str(), &error);
      player_live |= ready || !error.empty();
      if (!error.empty()) {
        field_player::editing.store(false);
        compatibility::Reject(compatibility::Feature::FieldPlayer, "Field Player unavailable; see ReShade.log", compatibility::Stage::Failed);
        Log(reshade::log::level::warning, ("Field Player: " + error).c_str());
      } else if (ready)
        compatibility::Activated(compatibility::Feature::FieldPlayer, true);
      else
        compatibility::Set(compatibility::Feature::FieldPlayer, compatibility::Stage::Waiting, "Waiting for music library");
    }
  }
  // Consume once on the game thread; never replay a press after a stalled bridge.
  if (const auto page_request = utility_wheel::next_page_request.exchange(0, std::memory_order_acq_rel);
      page_request && wheel_allowed && wheel_live && GetTickCount64() - page_request < 250) {
    void* exception = nullptr;
    if (runtime_invoke(get_env, manager, nullptr, &exception) && !exception) {
      std::string error;
      Execute(manager, utility_wheel::kNextPageScript, &error);
      if (!error.empty()) Log(reshade::log::level::warning, ("Utility wheel navigation: " + error).c_str());
    }
  }
  if (GetTickCount64() >= next_wheel_update) {
    next_wheel_update = GetTickCount64() + 1000;
    void* exception = nullptr;
    if (wheel_allowed
        && runtime_invoke(get_env, manager, nullptr, &exception) && !exception) {
      const performance_capture::Measure timing(performance_capture::Job::Wheel);
      std::string error;
      bool ready = Execute(manager, utility_wheel::UpdateScript().c_str(), &error);
      if (!ready && error.empty() && !unavailable.load()) {
        ready = Execute(manager, utility_wheel::kInstallScript.c_str(), &error);
        if (ready) ready = Execute(manager, utility_wheel::UpdateScript().c_str(), &error);
      }
      wheel_live |= ready || !error.empty();  // A failed install may need rollback.
      if (!error.empty())
        compatibility::Reject(compatibility::Feature::UtilityWheel, "Utility wheel script failed; see log", compatibility::Stage::Failed);
      else if (ready)
        compatibility::Activated(compatibility::Feature::UtilityWheel, true);
      else
        compatibility::Set(compatibility::Feature::UtilityWheel, compatibility::Stage::Waiting, "Waiting for game UI");
      static std::string previous_wheel_error;
      if (error != previous_wheel_error) {
        previous_wheel_error = error;
        if (!error.empty()) Log(reshade::log::level::warning, ("Endfield utility wheel: " + error).c_str());
      }
    }
  }
  const int tracker_mode = !tracker_allowed || !tracker::requested.load(std::memory_order_acquire) ? 0 : tracker::reset_only.load() ? 1
                                                                                                                                    : 2;
  static int previous_tracker_mode = 0;
  if (tracker_mode != previous_tracker_mode) {
    tracker_scan_pending = false;
    next_tracker_update = 0;
    void* exception = nullptr;
    if (tracker_allowed && tracker_mode != 2 && runtime_invoke(get_env, manager, nullptr, &exception) && !exception) {
      std::string error;
      Execute(manager, tracker::kSnapshotCleanupScript, &error);
    }
    previous_tracker_mode = tracker_mode;
  }
  bool scan_due = tracker_allowed && tracker::requested.load(std::memory_order_acquire)
                  && (tracker_scan_pending || GetTickCount64() >= next_tracker_update);
  std::string hud_command;
  std::optional<tracker::HudPacket> hud_packet;
  static std::optional<tracker::HudPacket> acknowledged_hud;
  static ULONGLONG next_hud_dispatch = 0;
  if (tracker_allowed && (!scan_due || GetTickCount64() >= next_hud_dispatch)) {
    const std::lock_guard lock(tracker::snapshot_mutex);
    hud_command.swap(tracker::hud_command);
    hud_packet.swap(tracker::hud_packet);
  }
  if (hud_packet) hud_command = tracker::HudUpdateScript(*hud_packet, acknowledged_hud ? &*acknowledged_hud : nullptr);
  if (!hud_command.empty()) {
    scan_due = false;  // Do not stack a collector slice with a HUD update.
    next_hud_dispatch = GetTickCount64() + 500;
    tracker_live = true;
    void* exception = nullptr;
    if (runtime_invoke(get_env, manager, nullptr, &exception) && !exception) {
      std::string error;
      std::string action;
      {
        const performance::Measure timing(performance::Job::Hud);
        const performance_capture::Measure capture(performance_capture::Job::TrackerHud);
        const performance_capture::Measure hud_kind(
            !hud_packet || !acknowledged_hud || (*hud_packet)[0] != (*acknowledged_hud)[0] || (*hud_packet)[5] != (*acknowledged_hud)[5]
                ? performance_capture::Job::HudSetup
            : (*hud_packet)[2] != (*acknowledged_hud)[2] || (*hud_packet)[3] != (*acknowledged_hud)[3] || (*hud_packet)[4] != (*acknowledged_hud)[4]
                ? performance_capture::Job::HudText
            : (*hud_packet)[1] != (*acknowledged_hud)[1] ? performance_capture::Job::HudData
                                                         : performance_capture::Job::HudIdle);
        bool delivered = Execute(manager, hud_command.c_str(), &error, &action);
        if (!delivered && error.empty() && !unavailable.load()) {
          if (Execute(manager, tracker::kHudInstallScript.c_str(), &error)) {
            if (hud_packet) hud_command = tracker::HudUpdateScript(*hud_packet);
            delivered = Execute(manager, hud_command.c_str(), &error, &action);
          }
        }
        if (delivered && error.empty() && hud_packet)
          acknowledged_hud = std::move(hud_packet);
        else
          acknowledged_hud.reset();
      }
      if (error.empty() && !action.empty() && action.size() < 2048) {
        const std::lock_guard lock(tracker::snapshot_mutex);
        tracker::hud_action = std::move(action);
      }
      static std::string previous_hud_error;
      if (error != previous_hud_error) {
        previous_hud_error = error;
        if (!error.empty()) Log(reshade::log::level::warning, ("Endfield tracker HUD: " + error).c_str());
      }
      if (!error.empty()) compatibility::Reject(compatibility::Feature::Tracker, "Activity Record HUD failed; see log", compatibility::Stage::Failed);
    }
  }
  if (scan_due) {
    tracker_live = true;
    const performance::Measure timing(performance::Job::Snapshot);
    const performance_capture::Measure capture(performance_capture::Job::TrackerScan);
    if (!tracker_scan_pending) next_tracker_update = GetTickCount64() + (tracker_mode == 1 ? 30000 : 1000);
    void* exception = nullptr;
    std::string error, payload;
    if (runtime_invoke(get_env, manager, nullptr, &exception) && !exception) {
      if (tracker_mode == 1) {
        Execute(manager, tracker::kResetCheckScript, &error, &payload);
      } else if (!Execute(manager, tracker::kSnapshotResumeScript, &error, &payload) && error.empty()) {
        if (Execute(manager, tracker::kSnapshotInstallScript.c_str(), &error))
          Execute(manager, tracker::kSnapshotResumeScript, &error, &payload);
        else if (error.empty())
          error = "Lua bridge execution failed; see ReShade.log.";
      }
      if (!error.empty()) compatibility::Reject(compatibility::Feature::Tracker, "Activity Record collector failed; see log", compatibility::Stage::Failed);
    } else {
      error = "Waiting for LuaManager's game environment.";
    }
    tracker_scan_pending = error.empty() && payload == "~pending";
    if (tracker_mode == 1) {
      std::shared_ptr<const tracker::Snapshot> current;
      {
        const std::lock_guard lock(tracker::snapshot_mutex);
        current = tracker::snapshot;
      }
      if (!error.empty() || payload != tracker::HexText(current->account) + ":" + std::to_string(current->daily_reset)) {
        tracker::Publish("", "Waiting for Activity Record to resume.");
        tracker::reset_only.store(false);
        tracker::hud_asleep.store(false);
        next_tracker_update = 0;
      }
    } else if (!tracker_scan_pending)
      tracker::Publish(payload, std::move(error));
  }
  const uint32_t facility_mask = compatibility::Allowed(compatibility::Feature::Facilities)
                                     ? shared_facilities::requested.load(std::memory_order_acquire)
                                     : 0;
  if (!shared_facilities::unavailable.load() && (facility_mask || last_facility_mask)
      && GetTickCount64() >= next_facility_update) {
    const performance_capture::Measure timing(performance_capture::Job::Facilities);
    next_facility_update = GetTickCount64() + 250;
    void* exception = nullptr;
    if (runtime_invoke(get_env, manager, nullptr, &exception) && !exception) {
      std::string error;
      std::string attacks;
      char source[224];
      std::snprintf(source, sizeof(source),
                    "local s=rawget(_G,'__RenoDXSharedFacilities'); if not s then return %s end; return s.set(%u,%llu)",
                    facility_mask ? "false" : "true", facility_mask, static_cast<unsigned long long>(performance_capture::active.load()));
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
  const performance_capture::Measure timing(performance_capture::Job::UiBridge);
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
  std::string ui_error, ui_report;
  bool ready = Execute(manager, source.c_str(), &ui_error, &ui_report);
  if (!ready && ui_error.empty() && !unavailable.load() && mask) {
    // A scene/environment reset or expired heartbeat discarded the Lua state.
    // Reinstallation must receive the full rules even when preferences match.
    source = VisibilityUpdateScript(mask, published_rules);
    ready = Execute(manager, kScript) && Execute(manager, source.c_str(), &ui_error, &ui_report);
  }
  if (unavailable.load()) return;
  if (!ui_error.empty()) {
    published_rules.clear();
    // A consumer's Lua error is not a broken native bridge. Restore its UI and
    // revoke only that consumer, leaving facilities/tracker/wheel operational.
    Execute(manager, "local s=rawget(_G,'__RenoDXUIVisibility'); if s then pcall(s.stop) end; return true");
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
  world_freeze::EnforceFreecam(!camera::unavailable && !unavailable.load()
                               && compatibility::Allowed(compatibility::Feature::Camera) && compatibility::Allowed(compatibility::Feature::LuaBridge));
  using namespace detail;
  if (field_player::enabled < .5f || stopping.load() || unavailable.load()) field_player::control.store(0);
  field_player::requested.store(field_player::enabled >= .5f && !stopping.load() && !unavailable.load()
                                && compatibility::Require(compatibility::Feature::FieldPlayer));
  tracker::LoadPreferences();
  const bool tracking = !stopping.load() && !unavailable.load() && (tracker::enabled >= .5f || tracker::track_in_background);
  if (tracking && compatibility::Require(compatibility::Feature::Tracker))
    tracker::requested.store(true, std::memory_order_release);
  else if (!compatibility::Allowed(compatibility::Feature::Tracker))
    tracker::Suspend();
  else
    tracker::requested.store(false, std::memory_order_release);
  const bool wheel_ready = utility_wheel::enabled >= .5f && !stopping.load() && !unavailable.load() && compatibility::Require(compatibility::Feature::UtilityWheel);
  utility_wheel::requested.store(wheel_ready, std::memory_order_release);
  if (!wheel_ready) utility_wheel::next_page_request.store(0, std::memory_order_release);
  utility_wheel::PublishConfiguration();
  shared_facilities::OnPresent();
  static uint32_t automatic = 0;
  static ULONGLONG next_rules_update = 0;
  if (GetTickCount64() >= next_rules_update) {
    next_rules_update = GetTickCount64() + 250;
    if (!dialogue_gradients_loaded) {
      // Preserve the previous combined selection as the defaults for the split options.
      reshade::get_config_value(nullptr, "endfield-enhancer", "UiAutoHideDialogueGradients", dialogue_top_gradient);
      dialogue_bottom_gradient = dialogue_top_gradient;
      reshade::get_config_value(nullptr, "endfield-enhancer", "UiAutoHideDialogueTopGradient", dialogue_top_gradient);
      reshade::get_config_value(nullptr, "endfield-enhancer", "UiAutoHideDialogueBottomGradient", dialogue_bottom_gradient);
      dialogue_gradients_loaded = true;
    }
    // Compare the small native settings first. Serializing the entire catalog
    // every heartbeat created thousands of temporary strings on the render thread.
    static std::array<ui_auto_hide::Settings, std::size(auto_hide_elements) + std::size(hud_elements)> previous_rules{};
    static bool previous_top = false, previous_bottom = false;
    decltype(previous_rules) current_rules{};
    size_t rule_index = 0;
    for (auto& group : auto_hide_elements) {
      ui_auto_hide::Load(&group.settings, "endfield-enhancer", group.prefix);
      if (auto* legacy = LegacyGroupHide(group.bit)) group.settings.hidden = *legacy >= .5f;
      current_rules[rule_index++] = group.settings;
      for (auto& item : hud_elements) {
        if (item.group != group.bit) continue;
        if (!item.settings.loaded) ui_auto_hide::Load(&item.settings, "endfield-enhancer", (std::string("UiAutoHideElement") + item.id).c_str());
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
        const auto& rule = group.settings;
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
  requested.store((hide_all >= .5f ? 1u : 0u) | (hide_uid >= .5f ? 2u : 0u)
                      | (hide_bar >= .5f ? 4u : 0u) | (hide_ping >= .5f ? 8u : 0u)
                      | (hide_quest >= .5f ? 16u : 0u) | (hide_map >= .5f ? 32u : 0u)
                      | (hide_map_buttons >= .5f ? 64u : 0u) | (hide_menu_buttons >= .5f ? 128u : 0u)
                      | (hide_utility >= .5f ? 256u : 0u) | (hide_low_energy >= .5f ? 512u : 0u) | automatic,
                  std::memory_order_release);
  if (requested.load() && !compatibility::Require(compatibility::Feature::Ui)) requested.store(0);
  if (!installed && !lod::requested.load()) {
    lod::detail::force_lod_dirty.store(false);
  }
  const bool wanted = lod::requested.load() || lod::detail::force_lod_dirty || lod::detail::force_lod0_applied
                      || requested.load() || shared_facilities::requested.load() || tracker::requested.load()
                      || wheel_ready || field_player::requested.load() || world_freeze::requested.load() || camera_tags::state.load() == 1 || tool_reticle::Wanted();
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
  if (tracker::requested.load()) tracker::Publish("", "Lua bridge installed; waiting for its first game update.");
  compatibility::Activated(compatibility::Feature::LuaBridge, true);
  status.store(1);
}

inline void Shutdown() {
  using namespace detail;
  stopping.store(true);
  world_freeze::pending_freecam.store(false);
  world_freeze::requested.store(false);
  utility_wheel::requested.store(false, std::memory_order_release);
  utility_wheel::next_page_request.store(0, std::memory_order_release);
  field_player::requested.store(false);
  tracker::requested.store(false);
  tracker::Publish("");
  shared_facilities::combat::Shutdown();
  requested.store(0);

  if (!installed) return;
  if (std::memcmp(entry, patched.data(), patched.size()) || !UpdateHook(false)) {
    Log(reshade::log::level::error, "Endfield enhancer: UI visibility hook detach failed or entry was modified.");
    return;
  }
  installed = false;
}
}  // namespace endfield::ui_visibility
