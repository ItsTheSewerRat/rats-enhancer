// SPDX-License-Identifier: MIT
#include "../cvars/nub.hpp"
#include "alteria.inl"
#include "hdr_preset.inl"

struct PersonalCVarPreset {std::string name,setup;};
void StorePersonalPreset(size_t index,const PersonalCVarPreset* preset){
  const auto key="Preset."+std::to_string(index);
  rats::config::Set(kPresetLibrarySection,(key+".Name").c_str(),preset?preset->name.c_str():nullptr);
  rats::config::Set(kPresetLibrarySection,(key+".Data").c_str(),preset?preset->setup.c_str():nullptr);
}
void DrawCVarPresets(std::string* message){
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
         !rats::config::Get(kPresetLibrarySection,(key+".Data").c_str(),nullptr,&bytes) || bytes<2 || bytes>kMaxCVarSetupBytes+1)continue;
      std::string data(bytes,'\0');
      if(rats::config::Get(kPresetLibrarySection,(key+".Data").c_str(),data.data(),&bytes)){
        data.resize(std::strlen(data.c_str()));personal.push_back({name,std::move(data)});
      }
    }
    loaded=true;
  }
  const auto snapshot = alteria::Read();
  static std::shared_ptr<const alteria::Library> classified;
  if(checked!=cvar_setup_revision || classified != snapshot.library){
    classified = snapshot.library;
    checked=cvar_setup_revision;active="Custom";
    // Match by membership first so edits to values, switches and links retain the source name.
    std::vector<SharedCVar> rows;
    auto classify=[&](const std::string& name,bool selected_source){
      const auto review=ReviewCVarImport(&rows,false,false);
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
    if(active=="Custom" && (current_preset_key.empty() || current_preset_key=="builtin.nub")
        && ParseCVarSetup(kNubPreset,&rows,&error))
      classify("Nub",current_preset_key=="builtin.nub");
    AlteriaSource source;
    if(source.Load(current_preset_key)){
      active=source.Name();
      if(const auto* baseline=snapshot.Baseline(source.revision)){
        rows=AlteriaRows(*baseline,source.tier,source.memory);
        const auto review=ReviewCVarImport(&rows,false,false);
        if(review.added || review.updated)active+=" (modified)";
      }
    }
  }
  std::string display=active;
  const bool modified=display.ends_with(" (modified)");
  if(modified)display.resize(display.size()-std::strlen(" (modified)"));
  if(display=="Custom")display=i18n::Tr("Custom");
  else for(const char* prefix:{"Custom / "})
    if(display.starts_with(prefix)){display=i18n::Tr(prefix)+display.substr(std::strlen(prefix));break;}
  if(modified)display+=i18n::Tr(" (modified)");
  const auto* help=current_preset_key.starts_with(alteria_prefix) ? "Personal controls are kept when this tier updates." : i18n::Tr("Value edits mark a preset modified. Adding or removing more than 25% of its CVars (at least two allowed) makes it custom.");
  if(rats::ui::skin::current)theme_ui::Facts({{"Current preset",display.c_str(),help}});
  else {
    ImGui::Text(i18n::Tr("Current preset  %s"),display.c_str());
    ImGui::SetItemTooltip("%s",help);
  }
  static char name[96]{};
  static bool rename=false;
  const auto nextAction=[](const char* label){
    const auto& style=ImGui::GetStyle();
    const float end=ImGui::GetItemRectMax().x+style.ItemSpacing.x+ImGui::CalcTextSize(label).x+2*style.FramePadding.x;
    if(end<=ImGui::GetCursorScreenPos().x+ImGui::GetContentRegionAvail().x)ImGui::SameLine();
  };
  if(!personal.empty()){
    const auto width=ImGui::GetContentRegionAvail().x;
    ImGui::SetNextItemWidth(width<ImGui::GetFontSize()*24.f?-1.f:std::min(ImGui::GetFontSize()*14.f,width*.5f));
    if(rats::ui::skin::BeginCombo("##personal",personal[selected].name.c_str())){
      for(int i=0;i<int(personal.size());++i){
        ImGui::PushID(i);
        if(rats::ui::skin::ComboOption(personal[i].name.c_str(),selected==i))selected=i;
        ImGui::PopID();
      }
      ImGui::EndCombo();
    }
    nextAction("Apply");
    if(rats::ui::skin::Button("Apply") && ParseCVarSetup(personal[selected].setup.c_str(),&cvar_dialog.pending,message,&cvar_dialog.layout))
      cvar_dialog.Open(personal[selected].name,false,-1,"user."+std::to_string(selected));
    ImGui::SetItemTooltip("%s",i18n::Tr("Apply preset"));
    nextAction("Rename");
    if(rats::ui::skin::Button("Rename")){
      strcpy_s(name,personal[selected].name.c_str());rename=true;ImGui::OpenPopup("Name preset");
    }
    ImGui::SetItemTooltip("%s",i18n::Tr("Rename"));
    nextAction("Delete");
    if(rats::ui::skin::Button("Delete"))ImGui::OpenPopup("Delete CVar preset");
    ImGui::SetItemTooltip("%s",i18n::Tr("Delete"));
    if(rats::ui::skin::BeginPopupModal(i18n::Label("Delete CVar preset"),nullptr,ImGuiWindowFlags_AlwaysAutoResize)){
      ImGui::Text(i18n::Tr("Delete %s?"),personal[selected].name.c_str());
      if(rats::ui::skin::Button(i18n::Label("Delete"))){
        for(int slot=1;slot<=1;++slot){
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
      ImGui::SameLine();if(rats::ui::skin::Button(i18n::Label("Cancel")))ImGui::CloseCurrentPopup();
      ImGui::EndPopup();
    }
    nextAction("Save preset");
  }
  if(rats::ui::skin::Button("Save preset")){name[0]=0;rename=false;ImGui::OpenPopup("Name preset");}
  ImGui::SetItemTooltip("%s",i18n::Tr("Save preset"));
  nextAction("Nub preset");
  if(rats::ui::skin::Button("Nub preset") && ParseCVarSetup(kNubPreset,&cvar_dialog.pending,message,&cvar_dialog.layout))
    cvar_dialog.Open("Preset by Nub",true,-1,"builtin.nub");
  ImGui::SetItemTooltip("Review Nub's graphics and mouse settings, including depth of field.");
  hdr_preset::Draw();
  DrawAlteria(snapshot);
  if(rats::ui::skin::BeginPopupModal(i18n::Label("Name preset"),nullptr,ImGuiWindowFlags_AlwaysAutoResize)){
    ImGui::InputText(i18n::Label("Name"),name,sizeof(name));
    std::string label=name;
    const auto start=label.find_first_not_of(" \t");
    if(start==label.npos)label.clear();
    else label=label.substr(start,label.find_last_not_of(" \t")-start+1);
    auto it=std::find_if(personal.begin(),personal.end(),[&](const auto& p){return !_stricmp(p.name.c_str(),label.c_str());});
    const bool existing=it!=personal.end();
    ImGui::BeginDisabled(label.empty() || (rename?(existing && it!=personal.begin()+selected):(!existing && personal.size()>=128)));
    if(rats::ui::skin::Button(i18n::Label(rename?"Rename":existing?"Overwrite":"Save"))){
      if(rename){
        personal[selected].name=label;
        rats::config::Set(kPresetLibrarySection,("Preset."+std::to_string(selected)+".Name").c_str(),label.c_str());
        checked=UINT64_MAX;message->clear();
      }else{
        auto data=ExportCVarSetup();
        if(data.empty())*message="Add a CVar before saving a preset.";
        else if(data.size()>kMaxCVarSetupBytes)*message="CVar setup exceeds 128 MiB.";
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
    ImGui::EndDisabled();ImGui::SameLine();if(rats::ui::skin::Button(i18n::Label("Cancel")))ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
  }
  DrawCVarReview(message,true);
}
