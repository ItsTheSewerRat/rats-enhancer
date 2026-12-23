// SPDX-License-Identifier: MIT
#include "alteria_controls.inl"

// GPU recommendations from the AlteriaX README, in Config 1–5 order.
void DrawPresetDescription(size_t tier){
  static constexpr const char* descriptions[]={
    "Highest detail and 1024-pixel character shadows.",
    "High detail and 768-pixel character shadows.",
    "Balanced detail with reduced lighting effects.",
    "Shorter loading ranges and 512-pixel character shadows.",
    "Foliage and screen-space reflections are off."
  };
  static constexpr const char* models[][3]={
    {"RTX 5090, 5080, 5070 Ti, 4090, 4080","RX 9070 XT, 7900 XTX",nullptr},
    {"RTX 5070, 5060 (Ti), 4070 (SUPER/Ti), 4060 Ti, 3090 (Ti), 3080 (Ti), 3070 (Ti), 2080 Ti","RX 9070, 9060 (XT), 7900 (XT/GRE), 7800 XT, 7700 XT, 6950 XT, 6900 XT, 6800 (XT)",nullptr},
    {"RTX 5050, 4060, 4050, 3060 (Ti), 3050, 2080, 2070, 2060, GTX 1660 (SUPER/Ti), 1080 (Ti), 1070 Ti","RX 7600 (XT), 6700 XT, 6650 XT, 6600 (XT), 5700 (XT), 5600 XT","Arc B580, B570, A770, A750, A580"},
    {"RTX 3050 (Ti) Laptop, 2050, GTX 1660, 1650, 1070, 1060","RX 6500 XT, 6400, 5500 XT, 590, 580, 570, Radeon 890M","Arc 140V, A380, Arc iGPU"},
    {"GTX 1650 (Ti) Laptop, 1050 (Ti), GT 1030, MX 450, 350, 250, 150","RX 560, 550, Radeon 780M, 680M, Vega iGPU","A310, Iris Xe, UHD Graphics"}
  };
  static constexpr const char* vendors[]={"NVIDIA","AMD","Intel"};
  ImGui::PushTextWrapPos(ImGui::GetCursorPosX()+std::min(600.f,ImGui::GetIO().DisplaySize.x*.8f));
  ImGui::TextUnformatted(i18n::Tr(descriptions[tier]));
  for(size_t i=0;i<3;++i)if(models[tier][i])ImGui::Text(i18n::Tr("%s  %s"),vendors[i],models[tier][i]);
  ImGui::PopTextWrapPos();
}

#include "alteria.inl"
#include "hdr_preset.inl"

struct PersonalCVarPreset {std::string name,setup;};
void StorePersonalPreset(size_t index,const PersonalCVarPreset* preset){
  const auto key="Preset."+std::to_string(index);
  rats::config::Set(kPresetLibrarySection,(key+".Name").c_str(),preset?preset->name.c_str():nullptr);
  rats::config::Set(kPresetLibrarySection,(key+".Data").c_str(),preset?preset->setup.c_str():nullptr);
}
void DrawCVarPresets(std::string* message,bool library=false){
  static std::vector<PersonalCVarPreset> personal;
  static bool loaded=false;
  static int selected=0;
  static std::string active;
  static uint64_t checked=UINT64_MAX;
  if(!loaded){
    unsigned count=0;
    rats::config::Get(kPresetLibrarySection,"Preset.Count",count);
    for(unsigned i=0;i<std::min(count,128u);++i){
      const auto key="Preset."+std::to_string(i);
      char name[96]{};size_t length=sizeof(name),bytes=0;
      if(!rats::config::Get(kPresetLibrarySection,(key+".Name").c_str(),name,&length) || !*name ||
         !rats::config::Get(kPresetLibrarySection,(key+".Data").c_str(),nullptr,&bytes) || bytes<2 || bytes>(128u<<20))continue;
      std::string data(bytes,'\0');
      if(rats::config::Get(kPresetLibrarySection,(key+".Data").c_str(),data.data(),&bytes)){
        data.resize(std::strlen(data.c_str()));personal.push_back({name,std::move(data)});
      }
    }
    loaded=true;
  }
  const auto snapshot=alteria::Read();
  static std::shared_ptr<const alteria::Library> classified;
  if(checked!=cvar_setup_revision || classified!=snapshot.library){
    classified=snapshot.library;
    checked=cvar_setup_revision;active="Custom";
    // Match by membership first so edits to values, switches and links retain the source name.
    std::vector<SharedCVar> rows;
    auto classify=[&](const std::string& name,bool selected_source,const std::set<std::string>& keep={}){
      const auto review=ReviewCVarImport(&rows,false,false,keep);
      const auto match=ClassifyPreset(review,rows.size(),selected_source);
      if(match!=PresetMatch::Custom)active=name+(match==PresetMatch::Modified?" (modified)":"");
    };
    std::string error;
    for(size_t i=0;i<personal.size();++i){
      const bool source=current_preset_key=="user."+std::to_string(i);
      if(!source && !current_preset_key.empty())continue;
      if(ParseCVarSetup(personal[i].setup.c_str(),&rows,&error))classify("Custom / "+personal[i].name,source);
      if(active!="Custom"){
        if(current_preset_key.empty())SelectCurrentPreset("user."+std::to_string(i));
        break;
      }
    }
    if(active=="Custom"){
      alteria::Source applied;
      const bool known=applied.Load(current_preset_key);
      const auto keep=AlteriaKeep();
      for(int tier=0;tier<5 && (known || current_preset_key.empty());++tier){
        if(known && tier!=applied.tier)continue;
        const auto label="AlteriaX Config "+std::to_string(tier+1);
        if(known && !applied.revision.empty() && (!classified || applied.revision!=classified->revision)){
          active=label; // Do not compare a saved setup against another revision.
          break;
        }
        rows=AlteriaRows(applied.revision.empty()?nullptr:classified.get(),tier,keep);
        classify(label,known,keep);
        if(active!="Custom"){
          if(!known)SelectCurrentPreset("alteria."+std::to_string(tier));
          break;
        }
      }
    }
  }
  std::string display=active;
  const bool modified=display.ends_with(" (modified)");
  if(modified)display.resize(display.size()-std::strlen(" (modified)"));
  if(display=="Custom")display=i18n::Tr("Custom");
  else for(const char* prefix:{"Custom / ","AlteriaX Config "})
    if(display.starts_with(prefix)){display=i18n::Tr(prefix)+display.substr(std::strlen(prefix));break;}
  if(modified)display+=i18n::Tr(" (modified)");
  ImGui::Text(i18n::Tr("Current preset  %s"),display.c_str());
  ImGui::SetItemTooltip(i18n::Tr("Value edits mark a preset modified. Adding or removing more than %d%% of its CVars (at least two allowed) makes it custom."),25);
  if(!library){DrawCVarReview(message,skin::current!=nullptr);return;}
  DrawHdrPreset(message);
  DrawAlteria(snapshot);
  skin::SeparatorText(i18n::Tr("Personal presets"));
  static char name[96]{};
  static bool rename=false;
  const auto icon = [](const char8_t* glyph) { return reinterpret_cast<const char*>(glyph); };
  if(!personal.empty()){
    ImGui::SetNextItemWidth(std::min(200.f,ImGui::GetContentRegionAvail().x*.5f));
    if(skin::BeginCombo("##personal",personal[selected].name.c_str())){
      for(int i=0;i<int(personal.size());++i){
        ImGui::PushID(i);
        if(skin::ComboOption(personal[i].name.c_str(),selected==i))selected=i;
        ImGui::PopID();
      }
      ImGui::EndCombo();
    }
    ImGui::SameLine();
    if(skin::Button(icon(ICON_FK_PLAY)) && ParseCVarSetup(personal[selected].setup.c_str(),&cvar_dialog.pending,message,&cvar_dialog.layout))
      cvar_dialog.Open(personal[selected].name,false,-1,"user."+std::to_string(selected));
    ImGui::SetItemTooltip("%s",i18n::Tr("Apply preset"));
    ImGui::SameLine();
    if(skin::Button(icon(ICON_FK_PENCIL))){
      strcpy_s(name,personal[selected].name.c_str());rename=true;ImGui::OpenPopup("Name preset");
    }
    ImGui::SetItemTooltip("%s",i18n::Tr("Rename"));ImGui::SameLine();
    if(skin::Button(icon(ICON_FK_TRASH_ALT)))ImGui::OpenPopup("Delete CVar preset");
    ImGui::SetItemTooltip("%s",i18n::Tr("Delete"));
    if(ImGui::BeginPopupModal(i18n::Label("Delete CVar preset"),nullptr,ImGuiWindowFlags_AlwaysAutoResize)){
      ImGui::Text(i18n::Tr("Delete %s?"),personal[selected].name.c_str());
      if(skin::Button(i18n::Label("Delete"))){
        for(int slot=1;slot<=3;++slot){
          char key[128]{};size_t length=sizeof(key);
          rats::config::Get(kProfileSections[slot],"Preset.Current",key,&length);
          for(size_t i=selected;i<personal.size();++i)if(key=="user."+std::to_string(i)){
            const auto next=i==size_t(selected)?std::string{}:"user."+std::to_string(i-1);
            if(slot==enhancer_profile)SelectCurrentPreset(next);
            else rats::config::Set(kProfileSections[slot],"Preset.Current",next.c_str());
            break;
          }
        }
        personal.erase(personal.begin()+selected);
        for(size_t i=selected;i<personal.size();++i){
          StorePersonalPreset(i,&personal[i]);
        }
        StorePersonalPreset(personal.size(),nullptr);
        rats::config::Set(kPresetLibrarySection,"Preset.Count",unsigned(personal.size()));
        selected=std::max(0,std::min(selected,int(personal.size())-1));
        checked=UINT64_MAX;*message="Preset deleted.";
        ImGui::CloseCurrentPopup();
      }
      ImGui::SameLine();if(skin::Button(i18n::Label("Cancel")))ImGui::CloseCurrentPopup();
      ImGui::EndPopup();
    }
    ImGui::SameLine();
  }
  if(skin::Button(icon(ICON_FK_FLOPPY))){name[0]=0;rename=false;ImGui::OpenPopup("Name preset");}
  ImGui::SetItemTooltip("%s",i18n::Tr("Save preset"));
  if(ImGui::BeginPopupModal(i18n::Label("Name preset"),nullptr,ImGuiWindowFlags_AlwaysAutoResize)){
    ImGui::InputText(i18n::Label("Name"),name,sizeof(name));
    std::string label=name;
    const auto start=label.find_first_not_of(" \t");
    if(start==label.npos)label.clear();
    else label=label.substr(start,label.find_last_not_of(" \t")-start+1);
    auto it=std::find_if(personal.begin(),personal.end(),[&](const auto& p){return !_stricmp(p.name.c_str(),label.c_str());});
    const bool existing=it!=personal.end();
    ImGui::BeginDisabled(label.empty() || (rename?(existing && it!=personal.begin()+selected):(!existing && personal.size()>=128)));
    if(skin::Button(i18n::Label(rename?"Rename":existing?"Overwrite":"Save"))){
      if(rename){
        personal[selected].name=label;
        rats::config::Set(kPresetLibrarySection,("Preset."+std::to_string(selected)+".Name").c_str(),label.c_str());
        checked=UINT64_MAX;message->clear();
      }else{
        auto data=ExportCVarSetup();
        if(data.empty())*message="Add a CVar before saving a preset.";
        else {
          selected=existing?int(it-personal.begin()):int(personal.size());
          if(existing)*it={label,std::move(data)};else personal.push_back({label,std::move(data)});
          StorePersonalPreset(selected,&personal[selected]);
          rats::config::Set(kPresetLibrarySection,"Preset.Count",unsigned(personal.size()));
          SelectCurrentPreset("user."+std::to_string(selected));message->clear();
        }
      }
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();ImGui::SameLine();if(skin::Button(i18n::Label("Cancel")))ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
  }
  DrawCVarReview(message,skin::current!=nullptr);
}
