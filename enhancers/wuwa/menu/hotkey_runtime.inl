// SPDX-License-Identifier: MIT
struct GraphicsControl {
  std::string key;
  double value=0;
  bool enabled=false;
  uint32_t hotkey=0;
};
constexpr size_t kConsoleGraphicsControlBase=3;
std::vector<GraphicsControl> graphics_controls{
  {"Graphics.DisableCameraFade"}, {"Graphics.DisableToonOutlines"}, {"Graphics.ToonOutlineStrength",100}
};
constexpr int kGraphicsHotkeyBase=10000;
constexpr int kFpsHotkeyBase=20000;
constexpr const char* kFpsLimitKeys[]={"FPS.Limit","FPS.FrameGenerationLimit","FPS.BackgroundLimit"};
std::array<uint32_t,3> fps_hotkeys{};
void SaveFpsControl(size_t index);
void ApplyGraphicsControl(size_t index, bool save_cvars=true);
void SaveCVars();
void ResetGraphicsControl(size_t index);
constexpr const char* kFpsLimitLabels[]={"FPS limit","Frame generation FPS limit","Background FPS limit"};
void SaveUiRule(const HudControl& group);
void SaveWholeUiSettings();
void SetControlHotkey(int index,uint32_t chord) {
  if(index==-1){whole_ui_hotkey=chord;SaveWholeUiSettings();}
  else if(index>=kFpsHotkeyBase && index<kFpsHotkeyBase+static_cast<int>(fps_hotkeys.size())) {
    fps_hotkeys[index-kFpsHotkeyBase]=chord;SaveFpsControl(index-kFpsHotkeyBase);
  } else if(index>=kGraphicsHotkeyBase && index<kGraphicsHotkeyBase+static_cast<int>(graphics_controls.size())) {
    graphics_controls[index-kGraphicsHotkeyBase].hotkey=chord;ApplyGraphicsControl(index-kGraphicsHotkeyBase);
  } else if(index>=0 && static_cast<size_t>(index)<hud_controls.size()) {
    hud_controls[index].hotkey=chord;SaveUiRule(hud_controls[index]);
  }
}
hotkeys::Bindings GameHotkeys() {
  hotkeys::Bindings bindings;
  if(whole_ui_hotkey)bindings.push_back({-1,whole_ui_hotkey,i18n::Tr("Hide UI")});
  for(size_t i=0;i<hud_controls.size();++i)if(hud_controls[i].hotkey)
    bindings.push_back({static_cast<int>(i),hud_controls[i].hotkey,i18n::Tr(hud_controls[i].label.c_str())});
  constexpr const char* names[]={"Disable camera fade","Disable toon outlines","Outline strength"};
  static_assert(std::size(names)==kConsoleGraphicsControlBase);
  for(size_t i=0;i<graphics_controls.size();++i) {
    if(!graphics_controls[i].hotkey)continue;
    if(i>=kConsoleGraphicsControlBase && console_graphics_settings[i-kConsoleGraphicsControlBase].widget!=GraphicsWidget::Unlock)continue;
    bindings.push_back({kGraphicsHotkeyBase+static_cast<int>(i),graphics_controls[i].hotkey,
        i18n::Tr(i<kConsoleGraphicsControlBase?names[i]:"Unlock FPS")});
  }
  for(size_t i=0;i<fps_hotkeys.size();++i)if(fps_hotkeys[i])
    bindings.push_back({kFpsHotkeyBase+static_cast<int>(i),fps_hotkeys[i],i18n::Tr(kFpsLimitLabels[i])});
  return bindings;
}
#include <rats/cvars/hotkey_widgets.inl>
std::atomic<uint64_t> shortcut_revision{0};
bool OnHoverOverlay(reshade::api::effect_runtime*,bool open,reshade::api::input_source) {
  // Closing the overlay commits edits from every page, including CVar imports.
  if (!open) {
    hotkey_capture.Cancel();
    ++shortcut_revision;
  }
  hover_overlay_open.store(open);
  return false;
}

void PollUiHotkeys(reshade::api::effect_runtime* runtime) {
  wuwa::cpu_timing::Scope timing(wuwa::cpu_timing::Feature::Hotkeys);
  const auto window = runtime->get_hwnd();
  if (!window || window != GetForegroundWindow()) return;
  if (hover_overlay_open.load()) {
    PollHotkeyCapture(runtime);
    return;
  }
  if (ImGui::GetIO().WantCaptureKeyboard || ImGui::GetIO().WantCaptureMouse) return;

  // Present can initialize settings on a different thread. Only rebuild the
  // polling thread's copy when a profile loads or the user finishes editing.
  static thread_local uint64_t revision = 0;
  static thread_local hotkeys::Shortcuts shortcuts;
  if (revision != shortcut_revision.load()) {
    const std::lock_guard snapshot_lock(snapshot_mutex);
    const std::lock_guard command_lock(probe::callback_mutex);
    shortcuts = {};
    if (ui_enabled) {
      shortcuts.Add(whole_ui_hotkey);
      for (const auto& item : hud_controls) shortcuts.Add(item.hotkey);
    }
    // The first graphics binding is character fade, owned by the Camera page.
    for (size_t i = camera_enabled ? 0 : 1; i < graphics_controls.size(); ++i)
      shortcuts.Add(graphics_controls[i].hotkey);
    for (const auto chord : fps_hotkeys) shortcuts.Add(chord);
    revision = shortcut_revision.load();
  }

  const auto pressed = shortcuts.Pressed(runtime);
  if (pressed.none()) return;
  const std::lock_guard snapshot_lock(snapshot_mutex);
  const std::lock_guard command_lock(probe::callback_mutex);
  if (hover_overlay_open.load() || revision != shortcut_revision.load()) return;
  for (size_t i = 0; i < fps_hotkeys.size(); ++i) if (pressed[fps_hotkeys[i]]) {
    wuwa::fps::enabled[i].store(!wuwa::fps::enabled[i].load());
    wuwa::fps::retry.store(true);
    SaveFpsControl(i);
  }
  // A shared chord may still be pressed for another control while the camera is off.
  ToggleGraphicsHotkeys(pressed, camera_enabled ? 0 : 1);
  if (!ui_enabled) return;
  if (pressed[whole_ui_hotkey]) {
    whole_ui_hidden = !whole_ui_hidden;
    SaveWholeUiSettings();
  }
  // Apply defaults first so clearing overrides cannot erase a child toggle
  // triggered by the same press.
  for (bool defaults : {true,false}) for (size_t i = 0; i < hud_controls.size(); ++i) {
    auto& item = hud_controls[i];
    if (!pressed[item.hotkey]) continue;
    const int category = HudMenuGroup(item);
    const int parent = DefaultControl(category);
    if (defaults != (parent == static_cast<int>(i))) continue;
    if (!defaults && parent >= 0 && !item.override_group && hud_controls[parent].hotkey == item.hotkey) continue;
    if (defaults)
      for (auto& child : hud_controls) if (HudMenuGroup(child) == category) child.hotkey_override = -1;
    item.hotkey_override = item.requested ? 0 : 1;
    QueueInheritance();
  }
}
