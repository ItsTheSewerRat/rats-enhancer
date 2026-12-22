// SPDX-License-Identifier: MIT
bool auto_presets=false;
constexpr char auto_key[]="AlteriaX.AutoUpdate";

void DrawAlteria(const alteria::Snapshot& snapshot){
  const auto* data=snapshot.library.get();
  alteria::Source applied;
  const bool selected=applied.Load(current_preset_key);
  if(selected && !snapshot.busy && !snapshot.latest.empty() && applied.revision!=snapshot.latest)
    ImGui::TextWrapped("%s",i18n::Tr("An updated AlteriaX preset is available."));
  if(!skin::CollapsingHeader(i18n::Label("AlteriaX presets")))return;
  bool checking=snapshot.busy;
  ImGui::BeginDisabled(checking);
  if(skin::SettingCheckbox(i18n::Label("Update presets automatically at startup"),&auto_presets)){
    rats::config::Set(kPresetLibrarySection,auto_key,auto_presets);
    checking=auto_presets;
  }
  ImGui::SetItemTooltip("%s",i18n::Tr("Check AlteriaX / WuWa-Configs on GitHub. Controls change only when you apply a preset."));
  if(skin::Button(i18n::Label(data?"Check and update":"Download presets")))checking=true;
  ImGui::EndDisabled();
  if(checking && !snapshot.busy)alteria::Refresh(true);
  if(ImGui::GetContentRegionAvail().x>30*ImGui::GetFontSize())ImGui::SameLine();
  ImGui::TextWrapped("%s",i18n::Tr(checking?"Checking preset library...":snapshot.status));
  if(!checking && snapshot.pending_cache)ImGui::TextWrapped("%s",i18n::Tr("Cache write failed. The next check will retry."));
  if(selected){
    ImGui::TextDisabled(i18n::Tr("Applied  %s"),applied.revision.empty()?i18n::Tr("Bundled"):applied.revision.substr(0,8).c_str());
    if(data && ImGui::GetContentRegionAvail().x>28*ImGui::GetFontSize())ImGui::SameLine();
  }
  if(data)ImGui::TextDisabled(i18n::Tr("Library  %.8s"),data->revision.c_str());
  static alteria::Source choice;
  static std::string last_source;
  if(last_source!=current_preset_key){
    last_source=current_preset_key;
    if(selected)choice=applied;
  }
  constexpr const char* tiers[]{"1 - RTX 5080 / RX 9070 XT","2 - RTX 4070 / RX 7800 XT",
    "3 - RTX 3060 / RX 6600 / Arc B580","4 - GTX 1650 / RX 580 / Arc A380","5 - GTX 1050 / Radeon 780M"};
  skin::SettingLabel(i18n::Tr("Graphics tier"),20.f);
  if(skin::BeginCombo("##alteria",tiers[choice.tier])){
    for(int i=0;i<5;++i){
      if(skin::ComboOption(tiers[i],choice.tier==i))choice.tier=i;
      if(ImGui::BeginItemTooltip()){DrawPresetDescription(i);ImGui::EndTooltip();}
    }
    ImGui::EndCombo();
  }
  ImGui::SetItemTooltip("%s",i18n::Tr("Each config includes its own texture streaming and world loading settings."));
  const bool stale=(!snapshot.latest.empty() && (!data || data->revision!=snapshot.latest)) ||
    (!applied.revision.empty() && snapshot.latest.empty() && (!data || data->revision!=applied.revision));
  if(stale && !checking)ImGui::TextWrapped("%s",i18n::Tr("Check for updates before changing tiers. The local revision differs."));
  ImGui::BeginDisabled(checking || stale);
  if(skin::Button(i18n::Label("Review AlteriaX preset"))){
    choice.revision=data?data->revision:"";
    auto keep=AlteriaKeep();
    cvar_dialog.pending=AlteriaRows(data,choice.tier,keep);
    cvar_dialog.Open(std::string(i18n::Tr("AlteriaX Config "))+std::to_string(choice.tier+1),
                     true,choice.tier,choice.Key(),std::move(keep));
    cvar_dialog.overwrite=true;
    cvar_dialog.Refresh();
  }
  ImGui::EndDisabled();
}
