// SPDX-License-Identifier: MIT
struct PresetUpdate {
  int profile=0;
  std::string source;
  int target=-1;
  const char* status=nullptr;
  size_t added=0,updated=0,removed=0;
  std::vector<AlteriaConflict> conflicts;
  size_t answered=0;
  std::set<std::string> replace;
  uint64_t reviewed=0;
};
PresetUpdate preset_update;
constexpr char auto_key[]="AlteriaX.AutoUpdate";
bool auto_presets=false,check_preset_categories=false;

// A bound float can round-trip through the profile before its native type is
// available again. Neither that rounding nor a personal shortcut is a preset edit.
bool MatchesAlteriaControl(size_t index,SharedCVar baseline) {
  const auto& saved=console_graphics_settings[index];
  if(!baseline.whole_numbers && saved.value==static_cast<float>(baseline.value))baseline.value=saved.value;
  baseline.hotkey=graphics_controls[kConsoleGraphicsControlBase+index].hotkey;
  return !ControlDifference(index,baseline);
}

// Older releases stored the shipping labels as top-level categories. Migrate
// only exact controls from the verified applied tier, once per profile.
void MigratePresetCategories(const alteria::Snapshot& snapshot) {
  alteria::Source source;
  if(!source.Load(current_preset_key))return;
  const auto* data=snapshot.library.get();
  if(!source.revision.empty() && (!data || data->revision!=source.revision)) {
    data=snapshot.previous.get();
    if(!data || data->revision!=source.revision || data->configs[source.tier].empty())return;
  }
  std::map<std::string,size_t,alteria::NameLess> indices;
  for(size_t i=0;i<console_graphics_settings.size();++i) {
    const auto& e=console_graphics_settings[i];
    if(e.saved && !e.removed && !e.combined && e.linked_to==SIZE_MAX)indices.emplace(e.name,i);
  }
  bool changed=false;
  for(auto& row:AlteriaRows(source.revision.empty()?nullptr:data,source.tier,{})) {
    const auto match=indices.find(row.name);
    if(match==indices.end())continue;
    auto& e=console_graphics_settings[match->second];
    const auto category=row.category;
    row.category=row.label==row.name?"AlteriaX":category.substr(sizeof("AlteriaX / ")-1);
    if(MatchesAlteriaControl(match->second,std::move(row))) {
      e.category=category;
      changed=true;
    }
  }
  if(changed)SaveCVars();
  rats::config::Set(kConfigSection,"AlteriaX.Categories",true);
}

void CheckAlteriaUpdates() {
  alteria::Source source;
  preset_update={};
  if(source.Load(current_preset_key))preset_update={enhancer_profile,current_preset_key};
  alteria::Refresh(true,source);
}

// Only the worker fetches files. Apply once under the normal CVar edit lock,
// even with the overlay closed. Never update a different profile or open review.
void PumpPresetUpdate() {
  if(!settings_initialized || (!preset_update.profile && !check_preset_categories))return;
  if(preset_update.answered<preset_update.conflicts.size())return;
  const auto snapshot=alteria::Read();
  if(snapshot.busy)return;
  if(check_preset_categories || (preset_update.profile && snapshot.previous)){
    bool categorized=false;
    rats::config::Get(kConfigSection,"AlteriaX.Categories",categorized);
    if(!categorized)MigratePresetCategories(snapshot);
    check_preset_categories=false;
  }
  if(!preset_update.profile)return;
  const int profile=preset_update.profile;
  preset_update.profile=0;
  if(profile!=enhancer_profile || current_preset_key!=preset_update.source || !cvar_dialog.pending.empty()) {
    preset_update.status="Setup changed or review open. CVars unchanged.";
    return;
  }
  alteria::Source applied;
  const auto* data=snapshot.library.get();
  const bool selected=applied.Load(current_preset_key);
  const int target=preset_update.target;
  const bool automatic=target<0;
  if(automatic && (!selected || !data || snapshot.latest.empty() || data->revision!=snapshot.latest))return;
  const auto revision=data?data->revision:std::string{};
  const bool same=selected && applied.revision==revision;
  if(automatic && same) {
    preset_update.status="Applied preset already up to date.";
    return;
  }
  const auto* previous=same?data:snapshot.previous.get();
  if(!applied.revision.empty() && (!previous || previous->revision!=applied.revision || previous->configs[applied.tier].empty())) {
    preset_update.status="Could not verify the previous preset. CVars unchanged.";
    return;
  }
  auto keep=AlteriaKeep();
  std::vector<SharedCVar> before;
  if(selected)before=AlteriaRows(previous,applied.tier,keep);
  const int tier=automatic?applied.tier:target;
  auto rows=AlteriaRows(data,tier,keep,automatic?previous:nullptr);
  // Rebuild the plan after prompting. Never use a stale row index or a
  // decision made for a different version of the saved controls.
  if(preset_update.reviewed!=cvar_setup_revision) {
    preset_update.replace.clear();
    preset_update.answered=0;
  }
  std::vector<AlteriaConflict> conflicts;
  PlanAlteriaUpdate(before,&rows,&keep,MatchesAlteriaControl,!automatic,&conflicts,preset_update.replace);
  if(!conflicts.empty() && preset_update.answered==0) {
    preset_update.profile=profile;
    preset_update.conflicts=std::move(conflicts);
    preset_update.reviewed=cvar_setup_revision;
    return;
  }
  preset_update.conflicts.clear();
  // Resetting or accepting a replacement keeps the individual shortcut.
  if(!automatic || !preset_update.replace.empty()){
    std::map<std::string,uint32_t,alteria::NameLess> hotkeys;
    for(size_t i=0;i<console_graphics_settings.size();++i){
      const auto& e=console_graphics_settings[i];
      if(e.saved && !e.removed && !e.combined && e.linked_to==SIZE_MAX)
        hotkeys.emplace(e.name,graphics_controls[kConsoleGraphicsControlBase+i].hotkey);
    }
    for(auto& row:rows)if(auto it=hotkeys.find(row.name);it!=hotkeys.end())row.hotkey=it->second;
  }
  const auto review=ReviewCVarImport(&rows,false,false,keep,&preset_update.replace);
  if(!review.CanApply(false)) {
    preset_update.status="Preset conflict. CVars unchanged.";
    return;
  }
  if(review.added || review.updated || !review.remove.empty()) {
    for(const auto& row:rows)if(row.destination<console_graphics_settings.size()){
      auto& e=console_graphics_settings[row.destination];
      if(preset_update.replace.contains(e.name))e.linked_to=SIZE_MAX;
    }
    for(const auto& row:rows)if(row.destination<console_graphics_settings.size()){
      const auto& e=console_graphics_settings[row.destination];
      if(e.combined && preset_update.replace.contains(e.name))DetachCVarGroupLeader(row.destination);
    }
    for(auto i:review.remove)std::erase(cvar_control_order,console_graphics_settings[i].name);
    ImportCVarSetup(&rows,review);
    SaveCVars();
    ++shortcut_revision;
  }
  rats::config::Set(kConfigSection,"AlteriaX.Categories",true);
  SelectCurrentPreset(alteria::Source{tier,revision}.Key());
  preset_update.source=current_preset_key;
  preset_update.status=automatic?"Applied preset updated.":
    selected && applied.tier==tier?"Preset defaults restored.":"Preset applied.";
  preset_update.added=review.added;
  preset_update.updated=review.updated;
  preset_update.removed=review.remove.size();
}

void DrawAlteriaConflict() {
  const std::unique_lock lock(probe::callback_mutex,std::try_to_lock);
  if(!lock.owns_lock())return;
  auto& update=preset_update;
  if(!update.profile || update.answered>=update.conflicts.size())return;
  const auto* id=i18n::Label("AlteriaX conflict");
  if(!ImGui::IsPopupOpen(id))ImGui::OpenPopup(id);
  const bool themed=skin::current!=nullptr;
  if(themed) {
    ImGui::PushStyleColor(ImGuiCol_PopupBg,skin::current->panel);
    ImGui::PushStyleColor(ImGuiCol_Border,skin::current->rim);
  }
  ImGui::SetNextWindowSize({std::min(ImGui::GetIO().DisplaySize.x*.9f,ImGui::GetFontSize()*29.f),0});
  if(ImGui::BeginPopupModal(id,nullptr,ImGuiWindowFlags_AlwaysAutoResize | (themed?ImGuiWindowFlags_NoTitleBar:0))){
    const auto& item=update.conflicts[update.answered];
    if(themed)skin::SeparatorText(i18n::Tr("AlteriaX conflict"));
    ImGui::TextDisabled(i18n::Tr("Conflict %zu of %zu"),update.answered+1,update.conflicts.size());
    ImGui::PushTextWrapPos(0);
    ImGui::TextColored(ImVec4(1.f,.8f,.32f,1.f),"%s",item.name.c_str());
    ImGui::Text(i18n::Tr("Saved in %s  •  %s"),item.category.empty()?i18n::Tr("Custom"):item.category.c_str(),item.current.c_str());
    ImGui::Text(i18n::Tr("AlteriaX value  %.9g"),item.incoming);
    ImGui::Spacing();
    ImGui::TextUnformatted(i18n::Tr("Skip keeps your control. Replace moves only this CVar into AlteriaX and uses its preset settings."));
    if(item.linked)ImGui::TextUnformatted(i18n::Tr("Replacing this CVar unlinks it from its group."));
    ImGui::PopTextWrapPos();
    ImGui::Spacing();
    const float width=(ImGui::GetContentRegionAvail().x-ImGui::GetStyle().ItemSpacing.x)*.5f;
    const bool skip=skin::Button(i18n::Label("Skip"),{width,0});
    ImGui::SameLine();
    const bool replace=skin::Button(i18n::Label("Replace"),{width,0});
    if(skip || replace){
      if(replace)update.replace.insert(item.name);
      if(++update.answered==update.conflicts.size())ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
  }
  if(themed)ImGui::PopStyleColor(2);
}

void DrawAlteria(const alteria::Snapshot& snapshot){
  const auto* data=snapshot.library.get();
  alteria::Source applied;
  const bool selected=applied.Load(current_preset_key);
  const bool different=selected && ((!snapshot.latest.empty() && applied.revision!=snapshot.latest) ||
      (snapshot.latest.empty() && data && applied.revision!=data->revision));
  bool checking=snapshot.busy || preset_update.profile;
  const auto notice=[&]{
    ImGui::PushTextWrapPos(0.f);
    ImGui::TextColored(ImVec4(1.f,.8f,.32f,1.f),i18n::Tr("Update available for AlteriaX Config %d"),applied.tier+1);
    ImGui::PopTextWrapPos();
  };
  if(!skin::CollapsingHeader(i18n::Label("AlteriaX presets"))){
    if(different && !checking)notice();
    return;
  }
  constexpr const char* tiers[]{"1 - RTX 5080 / RX 9070 XT","2 - RTX 4070 / RX 7800 XT",
    "3 - RTX 3060 / RX 6600 / Arc B580","4 - GTX 1650 / RX 580 / Arc A380","5 - GTX 1050 / Radeon 780M"};
  if(skin::SettingCheckbox(i18n::Label("Auto-update at startup"),&auto_presets))
    rats::config::Set(kPresetLibrarySection,auto_key,auto_presets);
  ImGui::BeginDisabled(checking || !cvar_dialog.pending.empty());
  if(skin::Button(i18n::Label("Check and update"))){
    CheckAlteriaUpdates();
    checking=true;
  }
  ImGui::EndDisabled();
  const bool result=preset_update.status && preset_update.source==current_preset_key;
  const auto* status=result?preset_update.status:snapshot.status;
  if((checking || different || status) &&
      ImGui::GetContentRegionAvail().x>32*ImGui::GetFontSize())ImGui::SameLine();
  if(checking)ImGui::TextDisabled("%s",i18n::Tr("Checking preset library..."));
  else {
    if(different)notice();
    if(status)ImGui::TextWrapped("%s",i18n::Tr(status));
    if(result && (preset_update.added || preset_update.updated || preset_update.removed))
      ImGui::Text(i18n::Tr("%zu added, %zu updated, %zu removed"),preset_update.added,preset_update.updated,preset_update.removed);
    if(snapshot.pending_cache)ImGui::TextWrapped("%s",i18n::Tr("Cache write failed. The next check will retry."));
  }
  ImGui::TextWrapped("%s",i18n::Tr("Updates only change AlteriaX controls. You decide how to handle each conflict."));
  ImGui::BeginDisabled(checking || !cvar_dialog.pending.empty());
  skin::SettingLabel(i18n::Tr("Graphics tier"),20.f);
  if(skin::BeginCombo("##alteria",selected?tiers[applied.tier]:i18n::Tr("Select a tier"))){
    for(int i=0;i<5;++i){
      const bool current=selected && applied.tier==i;
      if(skin::ComboOption(tiers[i],current) && !current)preset_update={enhancer_profile,current_preset_key,i};
      if(ImGui::BeginItemTooltip()){DrawPresetDescription(i);ImGui::EndTooltip();}
    }
    ImGui::EndCombo();
  }
  if(selected){
    if(skin::Button(i18n::Label("Reset preset")))preset_update={enhancer_profile,current_preset_key,applied.tier};
    ImGui::SetItemTooltip("%s",i18n::Tr("Restore this tier's defaults. Keep personal controls, linked groups and hotkeys."));
  }
  ImGui::EndDisabled();
}
