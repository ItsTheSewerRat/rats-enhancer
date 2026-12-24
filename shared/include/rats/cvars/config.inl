// SPDX-License-Identifier: MIT
// All helpers run under callback_mutex. Stable indices also identify hotkeys.
bool ValidCVarName(std::string_view name) {
  return !name.empty() && name.size()<192 && std::all_of(name.begin(),name.end(),[](unsigned char c) {
    return std::isalnum(c) || c=='.' || c=='_' || c=='-';
  });
}
struct CVarDraft {
  std::vector<CVarOption> options;
  std::string name,label,literal,custom_description;
  bool show_game_description=false;
  bool text=false,native_type_known=false,native_string=false;
  double value=0,minimum=0,maximum=100;
  int widget=0;
  bool has_value=false,enabled=false,whole_numbers=false;
};
bool ParseCVarBatch(std::string_view text,std::vector<CVarDraft>* result,std::string* error) {
  result->clear();error->clear();
  std::set<std::string,CVarNameLess> names;
  std::istringstream lines{std::string(text)};std::string line;unsigned line_number=0;
  while(std::getline(lines,line)) {
    ++line_number;
    std::string_view rest(line);
    const auto trim=[](std::string_view v) {
      const auto start=v.find_first_not_of(" \t\r");
      return start==v.npos?std::string_view{}:v.substr(start,v.find_last_not_of(" \t\r")-start+1);
    };
    while(!(rest=trim(rest)).empty()) {
      if(rest.front()==';' || rest.front()=='#' || rest.front()=='[')break;
      CVarDraft draft;
      const auto end=rest.find_first_of("= \t,");
      draft.name=rest.substr(0,end);
      for(size_t pos=0;(pos=draft.name.find("\\.",pos))!=draft.name.npos;)draft.name.erase(pos,1);
      rest=end==rest.npos?std::string_view{}:trim(rest.substr(end));
      const bool assign=!rest.empty() && rest.front()=='=';
      if(assign)rest=trim(rest.substr(1));
      draft.has_value=assign || (!rest.empty() && rest.front()!=',');
      bool valid=ValidCVarName(draft.name);
      if(draft.has_value) {
        if(!rest.empty() && rest.front()=='"') {
          const auto close=rest.find('"',1);
          valid=valid && close!=rest.npos;
          if(close!=rest.npos){draft.literal=rest.substr(1,close-1);rest=trim(rest.substr(close+1));}
          draft.text=true;
        } else {
          // Keep comma-separated parameters together until another CVar begins.
          auto comma=rest.find(',');
          while(comma!=rest.npos) {
            const auto next=trim(rest.substr(comma+1));
            const auto name=next.substr(0,next.find_first_of("= ,\t"));
            if(!name.empty() && (std::isalpha(static_cast<unsigned char>(name.front())) || name.front()=='_')
                && (name.find('.')!=name.npos || trim(next.substr(name.size())).starts_with('=')))break;
            comma=rest.find(',',comma+1);
          }
          auto value=trim(rest.substr(0,comma));
          rest=comma==rest.npos?std::string_view{}:rest.substr(comma);
          draft.literal=value;
          char* tail=nullptr;
          draft.value=std::strtod(draft.literal.c_str(),&tail);
          const bool separated_comment=*tail==' ' || *tail=='\t';
          while(*tail==' ' || *tail=='\t')++tail;
          if(separated_comment && tail!=draft.literal.c_str() && (*tail==';' || *tail=='#')) {
            draft.literal=trim(value.substr(0,tail-draft.literal.c_str()));rest={};
          } else draft.text=draft.literal.empty() || tail!=draft.literal.c_str()+draft.literal.size();
          if(draft.text)draft.value=0;
          else valid=valid && std::isfinite(draft.value);
        }
      }
      valid=valid && draft.literal.size()<=kMaxCVarText && (rest.empty() || rest.front()==',');
      if(!valid){*error="Invalid entry on line "+std::to_string(line_number);result->clear();return false;}
      if(!rest.empty())rest.remove_prefix(1);
      if(!names.insert(draft.name).second) {
        *error="Duplicate CVar: "+draft.name;result->clear();return false;
      }
      if(result->size()>=kMaxCustomCVars){*error="Too many CVars.";result->clear();return false;}
      draft.label=draft.name;draft.enabled=draft.has_value;
      draft.minimum=std::min(0.,draft.value);draft.maximum=std::max(100.,draft.value);
      result->push_back(std::move(draft));
    }
  }
  if(result->empty()){*error="Enter at least one CVar.";return false;}
  return true;
}
size_t AddCVar(const std::string& name,bool switching_profile=false) {
  if(!ValidCVarName(name))return SIZE_MAX;
  size_t free_slot=SIZE_MAX;
  for(size_t i=0;i<console_graphics_settings.size();++i) {
    auto& entry=console_graphics_settings[i];
    if(_stricmp(entry.name.c_str(),name.c_str())==0) {
      if(!entry.removed)return i;
      if(switching_profile){entry.removed=false;return i;}
      if(entry.owned)return SIZE_MAX;
      free_slot=i;
      break;
    }
    if(entry.removed && !entry.owned && !switching_profile)free_slot=i;
  }
  if(!switching_profile && console_graphics_settings.size()>=kMaxCustomCVars && CustomCVarCount()>=kMaxCustomCVars)return SIZE_MAX;
  ConsoleGraphicsSetting entry;
  entry.added_order=NextCVarAddedOrder();
  entry.name=name;entry.native_name.assign(name.begin(),name.end());entry.label=name;entry.category="Custom";
  // Never move live indices or overwrite a snapshot still needed by the game thread.
  if(free_slot!=SIZE_MAX) {
    console_graphics_settings[free_slot]=std::move(entry);
    graphics_controls[kConsoleGraphicsControlBase+free_slot]={};
    return free_slot;
  }
  console_graphics_settings.push_back(std::move(entry));
  graphics_controls.push_back({});
  return console_graphics_settings.size()-1;
}
uint64_t cvar_setup_revision=0;
// Presentation only: never reorder native bindings or linked-control indices.
int cvar_control_sort=0,cvar_category_sort=0;
bool cvar_control_reverse=false,cvar_category_reverse=false;
std::vector<std::string> cvar_control_order,cvar_category_order;
// Value edits preserve storage order. Only rewrite the edited control and its links.
void SaveCVars(size_t edited) {
  ++cvar_setup_revision;
  if(edited==SIZE_MAX) {
    rats::config::Set(kConfigSection,"CVar.SortSchema",2);
    rats::config::Set(kConfigSection,"CVar.ControlReverse",cvar_control_reverse);
    rats::config::Set(kConfigSection,"CVar.CategoryReverse",cvar_category_reverse);
    rats::config::Set(kConfigSection,"CVar.ControlSort",cvar_control_sort);
    rats::config::Set(kConfigSection,"CVar.CategorySort",cvar_category_sort);
    for(const auto& layout:{std::pair{"ControlOrder",&cvar_control_order},std::pair{"CategoryOrder",&cvar_category_order}}) {
      const auto prefix=std::string("CVar.")+layout.first;
      rats::config::Set(kConfigSection,(prefix+".Count").c_str(),static_cast<unsigned>(layout.second->size()));
      for(size_t n=0;n<layout.second->size();++n)
        rats::config::Set(kConfigSection,(prefix+"."+std::to_string(n)).c_str(),(*layout.second)[n].c_str());
    }
  }
  unsigned count=0;
  for(size_t i=0;i<console_graphics_settings.size();++i) {
    auto& entry=console_graphics_settings[i];
    if(!entry.saved || entry.removed || entry.widget==GraphicsWidget::Unlock)continue;
    if(edited==SIZE_MAX)entry.storage_slot=count++;
    else if(i!=edited && entry.linked_to!=edited)continue;
    const auto prefix="CVar."+std::to_string(entry.storage_slot)+".";
    const auto set=[&](const char* field,const auto& value) {
      rats::config::Set(kConfigSection,(prefix+field).c_str(),value);
    };
    set("Name",entry.name.c_str());set("Label",entry.label.c_str());set("Group",entry.category.c_str());
    set("Description",entry.custom_description.empty()?"":("\""+entry.custom_description+"\"").c_str());
    set("ShowGameDescription",entry.show_game_description);
    set("GroupDescription",entry.group_description.empty()?"":("\""+entry.group_description+"\"").c_str());
    set("AddedOrder",entry.added_order);
    set("WholeNumbers",entry.whole_numbers);set("Widget",static_cast<int>(entry.widget));set("Minimum",entry.minimum);set("Maximum",entry.maximum);
    set("Value",entry.value);set("HasValue",entry.value_valid);set("Enabled",entry.enabled);
    // Wrapping preserves empty strings and surrounding whitespace through INI reload.
    set("Text",entry.text?("\""+entry.text->value+"\"").c_str():"");
    set("Literal",!entry.text && !entry.literal.empty()?entry.literal.c_str():"");
    set("MigrationScale",entry.migration_scale);set("MigrationCap",entry.migration_cap);
    set("Combined",entry.combined);set("GroupValue",entry.group_value);
    set("LinkedTo",entry.linked_to<console_graphics_settings.size()?console_graphics_settings[entry.linked_to].name.c_str():"");
    set("LinkedScale",entry.linked_scale);set("LinkedOffset",entry.linked_offset);
    set("OptionCount",static_cast<unsigned>(entry.options.size()));
    for(size_t option=0;option<entry.options.size();++option) {
      set(("Option."+std::to_string(option)+".Label").c_str(),entry.options[option].label.c_str());
      set(("Option."+std::to_string(option)+".Value").c_str(),entry.options[option].value);
    }
    set("Hotkey",graphics_controls[kConsoleGraphicsControlBase+i].hotkey);
  }
  if(edited!=SIZE_MAX)return;
  rats::config::Set(kConfigSection,"CVar.Count",count);
  rats::config::Set(kConfigSection,"CVar.Schema",1);
}
void SaveCVars() { SaveCVars(SIZE_MAX); }
void LoadCVars(bool switching_profile=false) {
  ++cvar_setup_revision;
  cvar_control_sort=0;cvar_category_sort=0;
  rats::config::Get(kConfigSection,"CVar.ControlSort",cvar_control_sort);
  rats::config::Get(kConfigSection,"CVar.CategorySort",cvar_category_sort);
  cvar_control_sort=std::clamp(cvar_control_sort,0,2);cvar_category_sort=std::clamp(cvar_category_sort,0,2);
  int sort_schema=0;rats::config::Get(kConfigSection,"CVar.SortSchema",sort_schema);
  cvar_control_reverse=false;cvar_category_reverse=false;
  if(sort_schema<2) {
    if(cvar_control_sort==2){cvar_control_sort=1;cvar_control_reverse=true;}
    if(cvar_category_sort==2){cvar_category_sort=1;cvar_category_reverse=true;}
  } else {
    rats::config::Get(kConfigSection,"CVar.ControlReverse",cvar_control_reverse);
    rats::config::Get(kConfigSection,"CVar.CategoryReverse",cvar_category_reverse);
  }
  for(const auto& layout:{std::pair{"ControlOrder",&cvar_control_order},std::pair{"CategoryOrder",&cvar_category_order}}) {
    layout.second->clear();
    const auto prefix=std::string("CVar.")+layout.first;
    unsigned count=0;rats::config::Get(kConfigSection,(prefix+".Count").c_str(),count);
    std::set<std::string> seen;
    for(unsigned n=0;n<std::min(count,static_cast<unsigned>(kMaxCustomCVars));++n) {
      char name[kMaxCVarCategory+1]{};size_t size=sizeof(name);
      if(rats::config::Get(kConfigSection,(prefix+"."+std::to_string(n)).c_str(),name,&size)
          && seen.insert(name).second)layout.second->emplace_back(name);
    }
  }
  std::vector<std::pair<size_t,std::string>> links;
  unsigned count=0;
  rats::config::Get(kConfigSection,"CVar.Count",count);
  for(unsigned n=0;n<std::min(count,static_cast<unsigned>(kMaxCustomCVars));++n) {
    const auto prefix="CVar."+std::to_string(n)+".";
    char name[192]{};size_t length=sizeof(name);
    if(!rats::config::Get(kConfigSection,(prefix+"Name").c_str(),name,&length))continue;
    const auto index=AddCVar(name,switching_profile);
    if(index==SIZE_MAX || console_graphics_settings[index].widget==GraphicsWidget::Unlock)continue;
    auto& entry=console_graphics_settings[index];
    if(switching_profile){
      static_cast<CVarConfiguration&>(entry)={};entry.name=name;entry.label=name;entry.category="Custom";
      entry.failed=false;entry.refresh=true;
      if(entry.text)entry.text->value.clear();
    }
    const auto get=[&](const char* field,auto* value) {
      rats::config::Get(kConfigSection,(prefix+field).c_str(),*value);
    };
    entry.storage_slot=n;
    entry.added_order=n+1;get("AddedOrder",&entry.added_order);
    char text[256]{};length=sizeof(text);
    if(rats::config::Get(kConfigSection,(prefix+"Label").c_str(),text,&length))entry.label=text;
    char category[kMaxCVarCategory+1]{};length=sizeof(category);
    if(rats::config::Get(kConfigSection,(prefix+"Group").c_str(),category,&length))entry.category=category;
    for(const auto& [key,target]:{std::pair{"Description",&entry.custom_description},std::pair{"GroupDescription",&entry.group_description}}){
      char buffer[kMaxCVarDescription+4]{};
      length=sizeof(buffer);
      target->clear();
      if(rats::config::Get(kConfigSection,(prefix+key).c_str(),buffer,&length)){
        const std::string_view stored(buffer);
        if(stored.size()>=2 && stored.size()<=kMaxCVarDescription+2 && stored.front()=='"' && stored.back()=='"')
          target->assign(stored.substr(1,stored.size()-2));
      }
    }
    entry.show_game_description=false;
    if(!entry.custom_description.empty())get("ShowGameDescription",&entry.show_game_description);
    get("WholeNumbers",&entry.whole_numbers);
    int widget=0;get("Widget",&widget);entry.widget=static_cast<GraphicsWidget>(std::clamp(widget,0,3));
    get("Minimum",&entry.minimum);get("Maximum",&entry.maximum);get("Value",&entry.value);
    get("HasValue",&entry.value_valid);get("Enabled",&entry.enabled);
    for(const char* field:{"Text","Literal"}) {
      const auto key=prefix+field;
      size_t size=0;
      if(!rats::config::Get(kConfigSection,key.c_str(),nullptr,&size) || size<2 || size>kMaxCVarText+4)continue;
      std::string stored(size,'\0');
      if(!rats::config::Get(kConfigSection,key.c_str(),stored.data(),&size))continue;
      stored.resize(std::strlen(stored.c_str()));
      if(field[0]=='T' && stored.size()>=2 && stored.front()=='"' && stored.back()=='"'){
        if(!entry.text)entry.text=std::make_unique<CVarText>();entry.text->value=stored.substr(1,stored.size()-2);
      } else if(field[0]=='L')entry.literal=std::move(stored);
    }
    get("MigrationScale",&entry.migration_scale);get("MigrationCap",&entry.migration_cap);
    if(!std::isfinite(entry.minimum) || !std::isfinite(entry.maximum) || entry.minimum>=entry.maximum || std::abs(entry.minimum)>FLT_MAX || std::abs(entry.maximum)>FLT_MAX){entry.minimum=0;entry.maximum=100;}
    if(entry.whole_numbers){entry.minimum=std::floor(entry.minimum);entry.maximum=std::ceil(entry.maximum);}
    if(!std::isfinite(entry.value)){entry.value=0;entry.value_valid=false;entry.enabled=false;}
    if(!std::isfinite(entry.migration_scale) || entry.migration_scale<=0)entry.migration_scale=1;
    if(!std::isfinite(entry.migration_cap))entry.migration_cap=0;
    length=sizeof(text);
    if(rats::config::Get(kConfigSection,(prefix+"LinkedTo").c_str(),text,&length) && *text)links.emplace_back(index,text);
    get("LinkedScale",&entry.linked_scale);get("LinkedOffset",&entry.linked_offset);
    if(!std::isfinite(entry.linked_scale))entry.linked_scale=1;
    if(!std::isfinite(entry.linked_offset))entry.linked_offset=0;
    get("Combined",&entry.combined);get("GroupValue",&entry.group_value);
    if(!entry.combined)entry.group_description.clear();
    if(!std::isfinite(entry.group_value))entry.group_value=0;
    unsigned option_count=0;get("OptionCount",&option_count);
    entry.options.clear();
    for(unsigned option=0;option<std::min(option_count,static_cast<unsigned>(kMaxCVarOptions));++option) {
      const auto option_key="Option."+std::to_string(option)+".";
      char label[256]{};size_t label_length=sizeof(label);double value=0;
      if(!rats::config::Get(kConfigSection,(prefix+option_key+"Label").c_str(),label,&label_length))label[0]=0;
      if(rats::config::Get(kConfigSection,(prefix+option_key+"Value").c_str(),value)
          && std::isfinite(value))entry.options.push_back({label,value});
    }
    entry.saved=true;
    auto& control=graphics_controls[kConsoleGraphicsControlBase+index];
    control.value=entry.combined?entry.group_value:entry.value;control.enabled=entry.enabled;
    control.hotkey=0;get("Hotkey",&control.hotkey);
    if(!hotkeys::Valid(control.hotkey))control.hotkey=0;
  }
  for(const auto& [child,name]:links) {
    for(size_t parent=0;parent<console_graphics_settings.size();++parent) {
      if(parent==child || _stricmp(console_graphics_settings[parent].name.c_str(),name.c_str())!=0)continue;
      if(console_graphics_settings[parent].widget==GraphicsWidget::Unlock || console_graphics_settings[parent].linked_to!=SIZE_MAX
          || std::any_of(console_graphics_settings.begin(),console_graphics_settings.end(),[&](const auto& item){return item.linked_to==child;}))break;
      if(!console_graphics_settings[parent].combined) {
        console_graphics_settings[parent].combined=true;
        console_graphics_settings[parent].group_value=console_graphics_settings[parent].value;
      }
      console_graphics_settings[child].linked_to=parent;
      graphics_controls[kConsoleGraphicsControlBase+child].hotkey=0;
      break;
    }
  }
}
// Reuse each member's cached native binding and independent restore snapshot.
void ApplyLinkedCVars(size_t parent,bool reset=false) {
  const auto& source=console_graphics_settings[parent];
  const double group_value=source.combined?source.group_value:source.value;
  const bool enabled=graphics_controls[kConsoleGraphicsControlBase+parent].enabled;
  for(size_t i=0;i<console_graphics_settings.size();++i) {
    auto& member=console_graphics_settings[i];
    if(member.linked_to!=parent && !(i==parent && source.combined))continue;
    const double value=reset && member.original_valid?member.baseline:group_value*member.linked_scale+member.linked_offset;
    member.enabled=enabled && std::isfinite(value);
    if(std::isfinite(value)){member.value=value;member.value_valid=true;}
    member.refresh=true;member.failed=false;
    if(i!=parent)graphics_controls[kConsoleGraphicsControlBase+i].value=member.value;
    graphics_controls[kConsoleGraphicsControlBase+i].enabled=member.enabled;
  }
}
