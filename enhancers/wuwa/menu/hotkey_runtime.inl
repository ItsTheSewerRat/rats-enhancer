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
void ApplyGraphicsControl(size_t index);
void ResetGraphicsControl(size_t index);
int hotkey_capture=-2; // -2 none, -1 whole UI; graphics/FPS use their base + index.
std::string hotkey_message;
int hotkey_capture_frame=0;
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
void PollUiHotkeys(reshade::api::effect_runtime* runtime) {
  wuwa::cpu_timing::Scope timing(wuwa::cpu_timing::Feature::Hotkeys);
  const std::unique_lock snapshot_lock(snapshot_mutex, std::try_to_lock);
  if(!snapshot_lock.owns_lock())return;
  const std::unique_lock command_lock(probe::callback_mutex, std::try_to_lock);
  if(!command_lock.owns_lock())return;
  static std::array<bool,256> before{};static bool initialized=false;
  if(hotkey_capture>=-1 && !hover_overlay_open.load())hotkey_capture=-2;
  if(hotkey_capture < -1 && (hover_overlay_open.load()
      || ((!ui_enabled || (!whole_ui_hotkey && std::none_of(hud_controls.begin(),hud_controls.end(),[](const auto& item){return item.hotkey!=0;})))
          && std::none_of(graphics_controls.begin(),graphics_controls.end(),[](const auto& item){return item.hotkey!=0;})
          && std::none_of(fps_hotkeys.begin(),fps_hotkeys.end(),[](auto chord){return chord!=0;})))) {
    before.fill(false);initialized=false;return;
  }
  std::array<bool,256> down{},needed{};
  needed[VK_SHIFT]=needed[VK_CONTROL]=needed[VK_MENU]=true;
  needed[whole_ui_hotkey&255]=true;
  for(const auto& item:hud_controls)needed[item.hotkey&255]=true;
  for(const auto& item:graphics_controls)needed[item.hotkey&255]=true;
  for(const auto chord:fps_hotkeys)needed[chord&255]=true;
  // ReShade blocks Win32 keyboard polling while the overlay accepts input.
  for(unsigned key=8;key<255;++key)if(hotkey_capture>=-1 || needed[key])down[key]=runtime->is_key_down(key);
  DWORD foreground=0;GetWindowThreadProcessId(GetForegroundWindow(),&foreground);
  if(!initialized || foreground!=GetCurrentProcessId()){before=down;initialized=true;return;}
  if(hotkey_capture>=-1) {
    runtime->block_input_next_frame();
    if(ImGui::GetFrameCount()<=hotkey_capture_frame){before=down;return;}
    for(unsigned key=8;key<255;++key)if(runtime->is_key_pressed(key) && wuwa::hotkeys::Valid(wuwa::hotkeys::Chord(key,down))) {
      if(key==VK_ESCAPE)continue;
      const uint32_t chord=(key==VK_DELETE || key==VK_BACK)?0:wuwa::hotkeys::Chord(key,down);
      bool duplicate=chord && hotkey_capture!=-1 && whole_ui_hotkey==chord;
      for(size_t i=0;i<hud_controls.size();++i)duplicate|=chord && static_cast<int>(i)!=hotkey_capture && hud_controls[i].hotkey==chord;
      for(size_t i=0;i<graphics_controls.size();++i)duplicate|=chord && kGraphicsHotkeyBase+static_cast<int>(i)!=hotkey_capture && graphics_controls[i].hotkey==chord;
      for(size_t i=0;i<fps_hotkeys.size();++i)duplicate|=chord && kFpsHotkeyBase+static_cast<int>(i)!=hotkey_capture && fps_hotkeys[i]==chord;
      if(duplicate){hotkey_message="Key already assigned.";break;}
      SetControlHotkey(hotkey_capture,chord);
      hotkey_capture=-2;hotkey_message.clear();break;
    }
  } else if(!hover_overlay_open.load()) {
    for(size_t i=0;i<fps_hotkeys.size();++i)if(wuwa::hotkeys::Pressed(fps_hotkeys[i],down,before)) {
      wuwa::fps::enabled[i].store(!wuwa::fps::enabled[i].load());
      wuwa::fps::retry.store(true);SaveFpsControl(i);
    }
    for(size_t i=0;i<graphics_controls.size();++i)if(wuwa::hotkeys::Pressed(graphics_controls[i].hotkey,down,before)) {
      auto& control=graphics_controls[i];
      control.enabled=!control.enabled;
      ApplyGraphicsControl(i);
    }
    if(ui_enabled) {
      if(wuwa::hotkeys::Pressed(whole_ui_hotkey,down,before)){whole_ui_hidden=!whole_ui_hidden;SaveWholeUiSettings();}
      for(size_t i=0;i<hud_controls.size();++i)if(wuwa::hotkeys::Pressed(hud_controls[i].hotkey,down,before)) {
        auto& item=hud_controls[i];const int category=HudMenuGroup(item);
        const int next=item.requested?0:1;
        if(DefaultControl(category)==static_cast<int>(i))
          for(auto& child:hud_controls)if(HudMenuGroup(child)==category)child.hotkey_override=-1;
        item.hotkey_override=next;QueueInheritance();
      }
    }
  }
  before=down;
}
#include <rats/cvars/hotkey_widgets.inl>
