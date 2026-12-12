// SPDX-License-Identifier: MIT
std::string HotkeyLabel(uint32_t chord) {
  if(!chord)return i18n::Tr("None");
  std::string label;
  if(chord&256)label+="Ctrl + ";if(chord&512)label+="Alt + ";if(chord&1024)label+="Shift + ";
  char name[64]{};const auto key=chord&255;
  if(key==VK_LBUTTON)return label+i18n::Tr("Mouse left");
  if(key==VK_RBUTTON)return label+i18n::Tr("Mouse right");
  if(key==VK_MBUTTON)return label+i18n::Tr("Mouse middle");
  if(key==VK_XBUTTON1)return label+i18n::Tr("Mouse 4");
  if(key==VK_XBUTTON2)return label+i18n::Tr("Mouse 5");
  LONG scan=static_cast<LONG>(MapVirtualKeyA(key,MAPVK_VK_TO_VSC)<<16);
  if(key==VK_INSERT || key==VK_DELETE || key==VK_HOME || key==VK_END || key==VK_PRIOR || key==VK_NEXT || (key>=VK_LEFT && key<=VK_DOWN))scan|=1<<24;
  if(GetKeyNameTextA(scan,name,sizeof(name)))label+=name;else label+="Key "+std::to_string(key);
  return label;
}
hotkeys::Capture hotkey_capture;
bool ApplyGraphicsHotkeys(const hotkeys::Presses& pressed) {
  bool save = false;
  for (size_t i = 0; i < graphics_controls.size(); ++i) {
    auto& control = graphics_controls[i];
    if (!pressed[control.hotkey]) continue;
    if (i >= kConsoleGraphicsControlBase) {
      const auto& entry = console_graphics_settings[i - kConsoleGraphicsControlBase];
      if (entry.removed || entry.linked_to != SIZE_MAX) continue;
      if (entry.widget != GraphicsWidget::Unlock) save = true;
    }
    control.enabled = !control.enabled;
    ApplyGraphicsControl(i, false);
  }
  return save;
}
inline void ToggleGraphicsHotkeys(const hotkeys::Presses& pressed) {
  // Persist the whole setup once, regardless of how many actions matched.
  if (ApplyGraphicsHotkeys(pressed)) SaveCVars();
}

void OfferHotkey(uint32_t chord) {
  auto bindings = GameHotkeys();
  for (size_t i = 0; i < console_graphics_settings.size(); ++i) {
    const auto& entry = console_graphics_settings[i];
    const auto index = kConsoleGraphicsControlBase + i;
    if (entry.removed || entry.widget == GraphicsWidget::Unlock || !graphics_controls[index].hotkey) continue;
    bindings.push_back({kGraphicsHotkeyBase + static_cast<int>(index), graphics_controls[index].hotkey,
        entry.label.empty() || entry.label == entry.name ? entry.name : entry.label + " (" + entry.name + ")"});
  }
  hotkey_capture.Offer(chord, bindings, SetControlHotkey);
}

template<class Runtime>
void PollHotkeyCapture(Runtime* runtime, bool allow_mouse = false) {
  if (!hotkey_capture.Active()) return;
  runtime->block_input_next_frame();
  if (hotkey_capture.pending || ImGui::GetFrameCount() <= hotkey_capture.frame) return;
  const auto modifiers = hotkeys::Modifiers(runtime);
  for (unsigned key = allow_mouse ? 1 : 8; key < 255; ++key) {
    if (!runtime->is_key_pressed(key) || !hotkeys::Valid(key | modifiers, allow_mouse)) continue;
    // Clicking Cancel or Clear must not propose a left-button binding.
    if (key == VK_LBUTTON && (ImGui::IsAnyItemHovered() || ImGui::IsAnyItemActive())) continue;
    if (key == VK_ESCAPE) hotkey_capture.Cancel();
    else {
      const std::lock_guard lock(probe::callback_mutex);
      OfferHotkey(key == VK_DELETE || key == VK_BACK ? 0 : key | modifiers);
    }
    break;
  }
}

template<class Save>
void DrawShareHotkey(hotkeys::Capture* capture, const char* shortcut, Save save) {
  const float width = std::min(ImGui::GetFontSize() * 24.f, ImGui::GetIO().DisplaySize.x * .8f);
  ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
  ImGui::Text(i18n::Tr("%s is already assigned to"), shortcut);
  ImGui::PopTextWrapPos();
  const float max_height = ImGui::GetTextLineHeightWithSpacing() * 5.f;
  float height = 0;
  for (const auto& name : capture->owners) {
    height += ImGui::CalcTextSize(name.c_str(), nullptr, false, width).y + ImGui::GetStyle().ItemSpacing.y;
    if (height >= max_height) break;
  }
  if (ImGui::BeginChild("##bindings", ImVec2(width, std::min(height, max_height) + 2.f))) {
    for (const auto& name : capture->owners) ImGui::TextWrapped("%s", name.c_str());
  }
  ImGui::EndChild();
  ImGui::TextUnformatted(i18n::Tr("Toggle this action too?"));
  if (ImGui::Button(i18n::Label("Cancel")) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
    capture->Cancel();
    ImGui::CloseCurrentPopup();
  }
  ImGui::SetItemDefaultFocus();
  ImGui::SameLine();
  if (ImGui::Button(i18n::Label("Share hotkey"))) {
    const std::lock_guard lock(probe::callback_mutex);
    capture->Confirm(save);
    ImGui::CloseCurrentPopup();
  }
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
    if(hotkey_capture.id==id && hotkey_capture.pending) {
      ImGui::SetNextFrameWantCaptureKeyboard(true);
      DrawShareHotkey(&hotkey_capture,HotkeyLabel(hotkey_capture.pending).c_str(),SetControlHotkey);
    } else {
      ImGui::TextUnformatted(HotkeyLabel(chord).c_str());
      if(hotkey_capture.id==id) {
        ImGui::TextUnformatted(i18n::Tr("Press a key..."));ImGui::SetNextFrameWantCaptureKeyboard(true);
        if(ImGui::Button(i18n::Label("Cancel")))hotkey_capture.Cancel();
      } else if(ImGui::Button(i18n::Label("Set hotkey")))hotkey_capture.Begin(id,ImGui::GetFrameCount());
      ImGui::SameLine();
      if(ImGui::Button(i18n::Label("Clear"))){const std::lock_guard lock(probe::callback_mutex);SetControlHotkey(id,0);hotkey_capture.Cancel();ImGui::CloseCurrentPopup();}
    }
    ImGui::EndPopup();
  } else if(hotkey_capture.id==id)hotkey_capture.Cancel();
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
