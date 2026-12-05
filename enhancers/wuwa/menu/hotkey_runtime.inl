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
std::string HotkeyLabel(uint32_t chord) {
  if(!chord)return i18n::Tr("None");
  std::string label;
  if(chord&256)label+="Ctrl + ";if(chord&512)label+="Alt + ";if(chord&1024)label+="Shift + ";
  char name[64]{};const auto key=chord&255;
  LONG scan=static_cast<LONG>(MapVirtualKeyA(key,MAPVK_VK_TO_VSC)<<16);
  if(key==VK_INSERT || key==VK_DELETE || key==VK_HOME || key==VK_END || key==VK_PRIOR || key==VK_NEXT || (key>=VK_LEFT && key<=VK_DOWN))scan|=1<<24;
  if(GetKeyNameTextA(scan,name,sizeof(name)))label+=name;else label+="Key "+std::to_string(key);
  return label;
}
void DrawHotkey(int index,uint32_t chord) {
  ImGui::PushID(index);
  const std::lock_guard lock(probe::callback_mutex);
  if(ImGui::Button(((hotkey_capture==index?std::string(i18n::Tr("Press a key...")):HotkeyLabel(chord))+"###binding").c_str(),ImVec2(180,0))){hotkey_capture=index;hotkey_capture_frame=ImGui::GetFrameCount();hotkey_message.clear();}
  ImGui::SameLine();ImGui::TextUnformatted(i18n::Tr("Hotkey"));
  ImGui::SetItemTooltip("%s",i18n::Tr(index>=kGraphicsHotkeyBase?"Toggle on/off. Delete clears.":"Toggle hidden/shown. Delete clears."));
  ImGui::SameLine();
  if(ImGui::SmallButton(i18n::Label("Clear"))){
    SetControlHotkey(index,0);
    hotkey_capture=-2;hotkey_message.clear();
  }
  if(hotkey_capture==index){ImGui::SetNextFrameWantCaptureKeyboard(true);ImGui::SameLine();if(ImGui::SmallButton(i18n::Label("Cancel"))){hotkey_capture=-2;hotkey_message.clear();}}
  if(hotkey_capture==index && !hotkey_message.empty())ImGui::TextDisabled(i18n::Tr("%s"),i18n::Tr(hotkey_message.c_str()));
  ImGui::PopID();
}

void BeginGraphicsRow(size_t index, bool cvar_actions=false) {
  ImGui::PushID(static_cast<int>(index));
  ImGui::BeginTable("graphics_row",3,ImGuiTableFlags_SizingStretchProp);
  ImGui::TableSetupColumn(i18n::Label("Setting"),ImGuiTableColumnFlags_WidthStretch);
  ImGui::TableSetupColumn(i18n::Label("Actions"),ImGuiTableColumnFlags_WidthFixed,ImGui::GetFrameHeight()*(cvar_actions?3.f:1.f)+(cvar_actions?ImGui::GetStyle().ItemSpacing.x*2.f:0.f));
  ImGui::TableSetupColumn(i18n::Label("Shortcut"),ImGuiTableColumnFlags_WidthFixed,96.f);
  ImGui::TableNextRow();ImGui::TableNextColumn();
  ImGui::SetNextItemWidth(std::max(80.f,ImGui::GetContentRegionAvail().x*.52f));
}
bool DrawResetCircle(const char* tooltip) {
  const float size=ImGui::GetFrameHeight();
  const ImVec2 origin=ImGui::GetCursorScreenPos();
  const bool clicked=ImGui::InvisibleButton("Reset value",ImVec2(size,size));
  ImGui::SetItemTooltip(i18n::Tr("%s"),i18n::Tr(tooltip));
  auto* draw=ImGui::GetWindowDrawList();
  const ImVec2 center(origin.x+size*.5f,origin.y+size*.5f);
  const float radius=size*.23f;
  const ImU32 color=ImGui::GetColorU32(ImGui::IsItemHovered()?ImGuiCol_Text:ImGuiCol_TextDisabled);
  draw->PathArcTo(center,radius,.6f,5.5f,16);draw->PathStroke(color,0,1.5f);
  const ImVec2 tip(center.x+radius*.71f,center.y-radius*.71f);
  draw->AddTriangleFilled(tip,ImVec2(tip.x-size*.17f,tip.y),ImVec2(tip.x,tip.y-size*.17f),color);
  return clicked;
}
bool DrawCVarActionIcon(bool remove) {
  const float size=ImGui::GetFrameHeight();
  const ImVec2 origin=ImGui::GetCursorScreenPos();
  const bool clicked=ImGui::InvisibleButton(remove?"Remove CVar":"Configure CVar",ImVec2(size,size));
  ImGui::SetItemTooltip(i18n::Tr("%s"),i18n::Tr(remove?"Delete":"Config"));
  auto* draw=ImGui::GetWindowDrawList();
  const ImU32 color=ImGui::GetColorU32(ImGui::IsItemHovered()?ImGuiCol_Text:ImGuiCol_TextDisabled);
  if(remove) {
    draw->AddRect(ImVec2(origin.x+size*.32f,origin.y+size*.36f),ImVec2(origin.x+size*.68f,origin.y+size*.76f),color,1.f,0,1.5f);
    draw->AddLine(ImVec2(origin.x+size*.24f,origin.y+size*.29f),ImVec2(origin.x+size*.76f,origin.y+size*.29f),color,1.5f);
    draw->AddLine(ImVec2(origin.x+size*.42f,origin.y+size*.21f),ImVec2(origin.x+size*.58f,origin.y+size*.21f),color,1.5f);
  } else {
    for(int line=0;line<3;++line) {
      const float y=origin.y+size*(.28f+.22f*line);
      draw->AddLine(ImVec2(origin.x+size*.22f,y),ImVec2(origin.x+size*.78f,y),color,1.5f);
      draw->AddCircleFilled(ImVec2(origin.x+size*(line==1?.62f:.38f),y),size*.075f,color);
    }
  }
  return clicked;
}
void DrawHotkeyBinding(int id,uint32_t chord) {
  if(ImGui::Button((chord?HotkeyLabel(chord):i18n::Label("Bind")).c_str(),ImVec2(-1,0)))ImGui::OpenPopup("shortcut");
  ImGui::SetItemTooltip("%s",i18n::Tr("Configure hotkey."));
  if(ImGui::BeginPopup("shortcut")) {
    ImGui::TextUnformatted(HotkeyLabel(chord).c_str());
    if(hotkey_capture==id) {
      ImGui::TextUnformatted(i18n::Tr("Press a key..."));ImGui::SetNextFrameWantCaptureKeyboard(true);
      if(ImGui::Button(i18n::Label("Cancel"))){hotkey_capture=-2;hotkey_message.clear();}
      if(!hotkey_message.empty())ImGui::TextWrapped(i18n::Tr("%s"),i18n::Tr(hotkey_message.c_str()));
    } else if(ImGui::Button(i18n::Label("Set hotkey"))){hotkey_capture=id;hotkey_capture_frame=ImGui::GetFrameCount();hotkey_message.clear();}
    ImGui::SameLine();
    if(ImGui::Button(i18n::Label("Clear"))){const std::lock_guard lock(probe::callback_mutex);SetControlHotkey(id,0);hotkey_capture=-2;hotkey_message.clear();ImGui::CloseCurrentPopup();}
    ImGui::EndPopup();
  } else if(hotkey_capture==id){hotkey_capture=-2;hotkey_message.clear();}
}
void DrawGraphicsHotkey(size_t index, bool* configure=nullptr, bool* remove=nullptr) {
  uint32_t chord=0;
  {const std::lock_guard lock(probe::callback_mutex);chord=graphics_controls[index].hotkey;}
  ImGui::TableNextColumn();
  if(DrawResetCircle("Reset")){const std::lock_guard lock(probe::callback_mutex);ResetGraphicsControl(index);}
  if(configure){ImGui::SameLine();*configure=DrawCVarActionIcon(false);}
  if(remove){ImGui::SameLine();*remove=DrawCVarActionIcon(true);}
  ImGui::TableNextColumn();
  DrawHotkeyBinding(kGraphicsHotkeyBase+static_cast<int>(index),chord);
  ImGui::EndTable();ImGui::PopID();
}
