// SPDX-License-Identifier: MIT
// A partial preset must never replace a graphics tier or take over a linked group.
struct HdrControl { const char* name; const char* label; };
constexpr HdrControl kHdrControls[]={
  {"r.HDR.EnableHDROutput","HDR output"},
  {"r.HDR.UI.CompositeMode","HDR UI compositing"}
};

const char* ApplyHdrPreset(bool enable) {
  std::vector<SharedCVar> rows;
  for(const auto& item:kHdrControls) {
    const auto it=std::find_if(console_graphics_settings.begin(),console_graphics_settings.end(),
      [&](const auto& entry){return !entry.removed && !_stricmp(item.name,entry.name.c_str());});
    if(it==console_graphics_settings.end() && !enable)continue;
    auto& row=rows.emplace_back();
    if(it!=console_graphics_settings.end()) {
      if(it->combined || it->linked_to!=SIZE_MAX)return "Unlink HDR controls before using this preset.";
      if(it->text || it->kind==console::Kind::String)return "HDR requires numeric controls.";
      static_cast<CVarConfiguration&>(row)=*it;
      row.hotkey=graphics_controls[kConsoleGraphicsControlBase+(it-console_graphics_settings.begin())].hotkey;
    } else {
      row.name=item.name;
      row.label=item.label;
      row.category="HDR";
      row.widget=GraphicsWidget::Toggle;
      row.whole_numbers=true;
      row.maximum=1;
    }
    row.enabled=enable;
    if(enable){row.value_valid=true;row.value=1;row.literal.clear();}
  }
  // Apply both switches together, preserving existing labels, shortcuts and order.
  std::set<std::string> keep;
  for(const auto& entry:console_graphics_settings)
    if(entry.saved && !entry.removed && std::none_of(rows.begin(),rows.end(),
        [&](const auto& row){return !_stricmp(row.name.c_str(),entry.name.c_str());}))keep.insert(entry.name);
  const auto review=ReviewCVarImport(&rows,false,false,keep);
  if(!review.error.empty())return "HDR preset could not be applied. Check the control limit and pending restores.";
  if(!review.remove.empty() || !review.CanApply(false))return "Unlink HDR controls before using this preset.";
  ImportCVarSetup(&rows,review);
  return enable?"HDR controls queued. Check the output color space under System & About.":"HDR overrides disabled.";
}

void DrawHdrPreset(std::string* message) {
  if(!skin::CollapsingHeader(i18n::Label("Native HDR")))return;
  ImGui::TextWrapped("%s",i18n::Tr("Enable Windows HDR first. Only these two controls will change."));
  for(const auto& item:kHdrControls)ImGui::TextDisabled("%s = 1",item.name);
  if(skin::Button(i18n::Label("Apply HDR preset"))) *message=ApplyHdrPreset(true);
  if(ImGui::GetContentRegionAvail().x>24*ImGui::GetFontSize())ImGui::SameLine();
  if(skin::Button(i18n::Label("Restore game values"))) *message=ApplyHdrPreset(false);
  ImGui::SetItemTooltip("%s",i18n::Tr("Keep other controls and restore the original HDR values."));
}
