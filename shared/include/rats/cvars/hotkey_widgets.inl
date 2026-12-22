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
  if (rats::ui::skin::Button(i18n::Label("Cancel")) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
    capture->Cancel();
    ImGui::CloseCurrentPopup();
  }
  ImGui::SetItemDefaultFocus();
  ImGui::SameLine();
  if (rats::ui::skin::Button(i18n::Label("Share hotkey"))) {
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
  const bool clicked=rats::ui::skin::ActionButton(rats::ui::skin::Glyph::Reset,"Reset value");
  ImGui::SetItemTooltip(i18n::Tr("%s"),i18n::Tr(tooltip));
  return clicked;
}
bool DrawCVarActionIcon(bool remove) {
  using rats::ui::skin::Glyph;
  const bool clicked=rats::ui::skin::ActionButton(remove?Glyph::Delete:Glyph::Configure,remove?"Remove CVar":"Configure CVar");
  ImGui::SetItemTooltip(i18n::Tr("%s"),i18n::Tr(remove?"Delete":"Config"));
  return clicked;
}
void DrawHotkeyBinding(int id,uint32_t chord) {
  if(rats::ui::skin::Button((chord?HotkeyLabel(chord):i18n::Label("Bind")).c_str(),ImVec2(-1,0)))ImGui::OpenPopup("shortcut");
  ImGui::SetItemTooltip("%s",i18n::Tr("Configure hotkey."));
  if(ImGui::BeginPopup("shortcut")) {
    if(hotkey_capture.id==id && hotkey_capture.pending) {
      ImGui::SetNextFrameWantCaptureKeyboard(true);
      DrawShareHotkey(&hotkey_capture,HotkeyLabel(hotkey_capture.pending).c_str(),SetControlHotkey);
    } else {
      ImGui::TextUnformatted(HotkeyLabel(chord).c_str());
      if(hotkey_capture.warning_id==id && !hotkey_capture.owners.empty()) {
        const auto& owners=hotkey_capture.owners;
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX()+std::min(ImGui::GetFontSize()*19.f,ImGui::GetIO().DisplaySize.x*.8f));
        if(owners.size()==1)
          ImGui::TextColored(ImVec4(1.f,.78f,.36f,1.f),i18n::Tr("Also bound to %s"),owners.front().c_str());
        else
          ImGui::TextColored(ImVec4(1.f,.78f,.36f,1.f),i18n::Tr("Also bound to %zu other actions"),owners.size());
        ImGui::PopTextWrapPos();
      }
      if(hotkey_capture.id==id) {
        ImGui::TextUnformatted(i18n::Tr("Press a key..."));ImGui::SetNextFrameWantCaptureKeyboard(true);
        if(rats::ui::skin::Button(i18n::Label("Cancel")))hotkey_capture.Cancel();
      } else if(rats::ui::skin::Button(i18n::Label("Set hotkey")))hotkey_capture.Begin(id,ImGui::GetFrameCount());
      ImGui::SameLine();
      if(rats::ui::skin::Button(i18n::Label("Clear"))){const std::lock_guard lock(probe::callback_mutex);SetControlHotkey(id,0);hotkey_capture.Cancel();ImGui::CloseCurrentPopup();}
    }
    ImGui::EndPopup();
  } else if(hotkey_capture.id==id || hotkey_capture.warning_id==id)hotkey_capture.Cancel();
}
bool DrawGraphicsHotkey(size_t index, bool* configure=nullptr, bool* remove=nullptr) {
  uint32_t chord=0;
  {const std::lock_guard lock(probe::callback_mutex);chord=graphics_controls[index].hotkey;}
  ImGui::TableNextColumn();
  if(DrawResetCircle("Reset")){const std::lock_guard lock(probe::callback_mutex);ResetGraphicsControl(index);}
  if(configure){ImGui::SameLine();*configure=DrawCVarActionIcon(false);}
  if(remove){ImGui::SameLine();*remove=DrawCVarActionIcon(true);}
  ImGui::TableNextColumn();
  DrawHotkeyBinding(kGraphicsHotkeyBase+static_cast<int>(index),chord);
  const bool open=ImGui::IsPopupOpen("shortcut");
  ImGui::EndTable();ImGui::PopID();
  return open;
}
