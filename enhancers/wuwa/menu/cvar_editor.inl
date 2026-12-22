// SPDX-License-Identifier: MIT
#include "cvar_share.inl"
#include "cvar_presets.inl"
#include <rats/cvars/editor.inl>

#include "cvar_browser.inl"

void DrawCVarPage(const char* search) {
  static int tab=0;
  static std::string message;
  if(*search){DrawCVarEditor(search);return;}
  constexpr const char* labels[]={"Saved controls","Browse CVars","Presets"};
  const auto width=ImGui::GetContentRegionAvail().x;
  const bool inline_tabs=width>=27*ImGui::GetFontSize();
  const float cell=inline_tabs?(width-ImGui::GetStyle().ItemSpacing.x*2.f)/3.f:-1.f;
  for(int i=0;i<3;++i) {
    if(i && inline_tabs)ImGui::SameLine();
    const bool selected=i==tab;
    if(selected)ImGui::PushStyleColor(ImGuiCol_Button,ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
    if(skin::Button(i18n::Label(labels[i]),{cell,0},selected?skin::SelectedTab:skin::Tab))tab=i;
    if(selected)ImGui::PopStyleColor();
  }
  ImGui::Spacing();
  if(tab==1){DrawCVarBrowser();return;}
  if(tab==2){
    const std::lock_guard lock(probe::callback_mutex);
    DrawCVarPresets(&message,true);
    if(!message.empty())ImGui::TextWrapped("%s",i18n::Tr(message.c_str()));
    return;
  }
  DrawCVarEditor(search);
}
