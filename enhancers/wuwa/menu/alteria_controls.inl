// SPDX-License-Identifier: MIT
#include "alteria_presets.inl"

SharedCVar PresetControl(const PresetCVar& setting,size_t tier,double number){
    SharedCVar target;target.name=setting.name;
    target.label=setting.label;target.category=std::string("AlteriaX / ")+setting.category;target.widget=setting.widget;
    target.whole_numbers=setting.whole;target.minimum=setting.minimum;target.maximum=setting.maximum;
    target.value=number;
    target.value_valid=true;target.enabled=(setting.enabled_tiers & (1u<<tier))!=0;
    std::istringstream options(setting.options);
    for(double value;options>>value;){
      std::string label;std::getline(options,label);
      if(!label.empty())label.erase(0,1);
      target.options.push_back({std::move(label),value});
    }
    return target;
}

// A linked control that includes a startup-only switch must stay intact on Replace.
std::set<std::string> AlteriaKeep() {
  const auto group=[](size_t i){
    const auto parent=console_graphics_settings[i].linked_to;
    return parent==SIZE_MAX?i:parent;
  };
  std::set<size_t> groups;
  for(size_t i=0;i<console_graphics_settings.size();++i){
    const auto& e=console_graphics_settings[i];
    if(e.saved && !e.removed && alteria::Excluded(e.name))
      groups.insert(group(i));
  }
  std::set<std::string> keep;
  if(!groups.empty())for(size_t i=0;i<console_graphics_settings.size();++i){
    const auto& e=console_graphics_settings[i];
    if(e.saved && !e.removed && groups.contains(group(i)))keep.insert(e.name);
  }
  return keep;
}

std::vector<SharedCVar> AlteriaRows(const alteria::Library* data,int tier,
                                   const std::set<std::string>& keep,
                                   const alteria::Library* previous=nullptr) {
  std::vector<SharedCVar> rows;
  const auto skip=[&](const std::string& name){
    return std::any_of(keep.begin(),keep.end(),
      [&](const auto& k){return !_stricmp(name.c_str(),k.c_str());});
  };
  std::set<std::string,alteria::NameLess> added;
  // Retain the Enhancer's extra CSM, draw distance and ray tracing controls.
  // A value supplied by the selected tier always takes precedence.
  if(data)for(const auto& item:data->configs[tier])added.insert(item.name);
  // A retired upstream setting must not reappear as a built-in extra.
  if(previous)for(const auto& item:previous->configs[tier])added.insert(item.name);
  for(const auto& control:kAlteriaCVars){
    if(!control.values[tier] || (data && !control.extra) || added.contains(control.name) || skip(control.name))continue;
    rows.push_back(PresetControl(control,tier,*control.values[tier]));
  }
  if(!data)return rows;
  for(const auto& item:data->configs[tier]){
    if(skip(item.name))continue;
    const auto* control=std::find_if(std::begin(kAlteriaCVars),std::end(kAlteriaCVars),
      [&](const auto& c){return !_stricmp(item.name.c_str(),c.name);});
    if(control!=std::end(kAlteriaCVars)){
      auto row=PresetControl(*control,tier,item.number);
      if(!control->extra)row.enabled=true;
      if(row.widget==GraphicsWidget::Dropdown && std::none_of(row.options.begin(),row.options.end(),
         [&](const auto& option){return option.value==row.value;})){
        row.options.clear();
        row.widget=GraphicsWidget::Input;
      }
      if(row.widget==GraphicsWidget::Toggle && row.value!=0 && row.value!=1)row.widget=GraphicsWidget::Input;
      row.minimum=std::min(row.minimum,row.value);
      row.maximum=std::max(row.maximum,row.value);
      if(std::trunc(item.number)!=item.number)row.whole_numbers=false;
      rows.push_back(std::move(row));
    }else{
      auto& row=rows.emplace_back();
      row.name=row.label=item.name;
      const auto& key=item.name;
      const char* section=key.starts_with("r.Lumen.Reflections.")?"Reflections":
          key.starts_with("r.Lumen.")?"Lighting":
          key.starts_with("r.Kuro.Underwater") || key.starts_with("r.Water")?"Water":
          key.starts_with("r.Kuro.Foliage.")?"View distance":
          key.starts_with("r.Kuro.Flocking")?"Model detail":
          key.starts_with("r.VRS.")?"Variable rate shading":"Other";
      row.category=std::string("AlteriaX / ")+section;
      row.value=item.number;
      row.whole_numbers=!item.decimal;
      row.enabled=row.value_valid=true;
    }
  }
  return rows;
}

struct AlteriaConflict {
  std::string name,category,current;
  double incoming;
  bool linked;
};

// Only the category owner's previous entries are candidates for removal.
// A same-name control elsewhere always requires an explicit decision.
template<class Unchanged>
void PlanAlteriaUpdate(const std::vector<SharedCVar>& before,std::vector<SharedCVar>* after,
                       std::set<std::string>* keep,Unchanged unchanged,bool reset,
                       std::vector<AlteriaConflict>* conflicts,const std::set<std::string>& replace={}) {
  std::map<std::string,const SharedCVar*,alteria::NameLess> previous,incoming;
  std::set<std::string,alteria::NameLess> skip;
  for(const auto& row:before)previous.emplace(row.name,&row);
  for(const auto& row:*after)incoming.emplace(row.name,&row);
  for(size_t i=0;i<console_graphics_settings.size();++i) {
    const auto& e=console_graphics_settings[i];
    if(!e.saved || e.removed || e.widget==GraphicsWidget::Unlock)continue;
    auto old=previous.find(e.name);
    const auto next=incoming.find(e.name);
    const bool linked=e.combined || e.linked_to!=SIZE_MAX;
    const auto& category=console_graphics_settings[e.linked_to==SIZE_MAX?i:e.linked_to].category;
    const bool ours=CVarCategoryRoot(category)=="AlteriaX";
    const bool approved=next!=incoming.end() && replace.contains(e.name);
    if(!ours && next!=incoming.end() && !approved) {
      char value[48]{};
      std::snprintf(value,sizeof(value),"%.9g",e.value);
      conflicts->push_back({e.name,category,e.text?e.text->value.substr(0,128):value,next->second->value,linked});
    }
    if(!approved && (!ours || linked || (old==previous.end() && next==incoming.end()) ||
        (!reset && next!=incoming.end() && old!=previous.end() && !unchanged(i,*old->second)))) {
      keep->insert(e.name);
      skip.insert(e.name);
    }
    if(old!=previous.end())previous.erase(old);
  }
  // Missing old entries were removed by the user. Only introduce new keys.
  std::erase_if(*after,[&](const auto& row){return skip.contains(row.name) || (!reset && previous.contains(row.name));});
}
