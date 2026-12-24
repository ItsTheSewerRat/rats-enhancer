// SPDX-License-Identifier: MIT
bool SyncCVarOrder(std::vector<std::string>* order,const std::vector<std::string>& names) {
  std::set<std::string_view> remaining(names.begin(),names.end());
  const auto removed=std::erase_if(*order,[&](const auto& name){return !remaining.erase(name);});
  const bool changed=removed || !remaining.empty();
  for(const auto& name:names)if(remaining.erase(name))order->push_back(name);
  return changed;
}
bool DrawCVarOrder(std::vector<std::string>* order,const std::vector<std::string>& visible,size_t position) {
  bool changed=false;
  for(int direction:{-1,1}) {
    const bool available=direction<0?position>0:position+1<visible.size();
    ImGui::BeginDisabled(!available);
    if(ImGui::ArrowButton(direction<0?"##up":"##down",direction<0?ImGuiDir_Up:ImGuiDir_Down) && available) {
      std::iter_swap(std::find(order->begin(),order->end(),visible[position]),
          std::find(order->begin(),order->end(),visible[position+direction]));
      changed=true;
    }
    ImGui::SetItemTooltip("%s",i18n::Tr(direction<0?"Move up":"Move down"));
    ImGui::EndDisabled();ImGui::SameLine();
  }
  return changed;
}
// ImGui retains the active edit. Commit the whole string on Enter.
bool InputCVarText(std::string* value,bool commit_on_enter) {
  static char buffer[kMaxCVarText+2];
  if(value->size()>kMaxCVarText)return false;
  std::memcpy(buffer,value->c_str(),value->size()+1);
  if(!ImGui::InputText("##value",buffer,sizeof(buffer),commit_on_enter?ImGuiInputTextFlags_EnterReturnsTrue:0))return false;
  if(std::strlen(buffer)>kMaxCVarText){ImGui::SetItemTooltip("%s",i18n::Tr("Value exceeds 65535 bytes."));return false;}
  *value=buffer;return true;
}
bool EditCVarDescription(std::string* description,bool* show_game=nullptr) {
  char buffer[kMaxCVarDescription+1]{};
  snprintf(buffer,sizeof(buffer),"%s",description->c_str());
  bool changed=ImGui::InputTextWithHint(i18n::Label(show_game?"Description":"Group description"),
      i18n::Tr(show_game?"Use game description":"Optional"),buffer,sizeof(buffer));
  if(changed){
    *description=buffer;
    if(show_game && description->empty())*show_game=false;
  }
  if(show_game && !description->empty())changed|=rats::ui::skin::Checkbox(i18n::Label("Also show game description"),show_game);
  return changed;
}
void DrawCVarTooltip(size_t index) {
  if(!ImGui::BeginItemTooltip())return;
  std::unique_lock lock(probe::callback_mutex);
  const auto& group=console_graphics_settings[index];
  if(group.label!=group.name && !(group.combined && !group.group_description.empty()))
    ImGui::TextUnformatted(group.label.c_str());
  if(group.combined && !group.group_description.empty()){
    ImGui::TextUnformatted(group.label.c_str());
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX()+ImGui::GetFontSize()*30);
    ImGui::TextUnformatted(group.group_description.c_str());
    ImGui::PopTextWrapPos();
    ImGui::Separator();
  }
  bool first=true;
  for(size_t n=0;n<console_graphics_settings.size();++n) {
    const auto& member=console_graphics_settings[n];
    if(n!=index && member.linked_to!=index)continue;
    if(!first)ImGui::Separator();
    first=false;
    ImGui::TextUnformatted(member.name.c_str());
    if(member.text && n==index)ImGui::TextDisabled("%s",i18n::Tr("Press Enter to apply."));
    if(member.text && member.original_valid) {
      ImGui::TextWrapped(i18n::Tr("Current: %s"),member.text->current.c_str());
      ImGui::TextWrapped(i18n::Tr("Game default: %s"),member.text->baseline.c_str());
    }
    if(!member.text && member.original_valid && !member.failed)ImGui::Text(i18n::Tr("Current: %.9g"),member.current);
    if(!member.text && member.original_valid)ImGui::Text(i18n::Tr("Game default: %.9g"),member.baseline);
    const bool custom=!member.custom_description.empty();
    const bool game=member.variable && !member.description.empty() && (!custom || (member.show_game_description && member.description!=member.custom_description));
    if(custom || game) {
      ImGui::PushID(static_cast<int>(n));
      if(ImGui::BeginTable("##help",1,ImGuiTableFlags_BordersOuter|ImGuiTableFlags_SizingFixedFit)) {
        ImGui::TableNextColumn();
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX()+ImGui::GetFontSize()*30);
        if(custom)ImGui::TextUnformatted(member.custom_description.c_str());
        if(custom && game)ImGui::Separator();
        if(game)ImGui::TextUnformatted(member.description.c_str());
        ImGui::PopTextWrapPos();
        ImGui::EndTable();
      }
      ImGui::PopID();
    }
    if(member.failed || !member.original_valid)ImGui::TextUnformatted(i18n::Tr(member.status.c_str()));
  }
  ImGui::EndTooltip();
}
bool DrawCVarDataType(bool* whole_numbers,bool* text=nullptr) {
  int type=text && *text?2:(*whole_numbers?1:0);
  if(!ImGui::Combo(i18n::Label("Data type"),&type,text?i18n::Items("Float\0Integer\0String\0"):i18n::Items("Float\0Integer\0")))return false;
  *whole_numbers=type==1;
  if(text)*text=type==2;
  return true;
}
bool InputCVarNumber(const char* label,double* value,bool whole_numbers) {
  if(!ImGui::InputDouble(i18n::Label(label),value,0,0,whole_numbers?"%.0f":"%.9g"))return false;
  if(whole_numbers)*value=std::round(*value);
  return true;
}
bool DrawCVarOptions(std::vector<CVarOption>* options,bool whole_numbers) {
  bool changed=false;
  for(size_t n=0;n<options->size();++n) {
    ImGui::PushID(static_cast<int>(n));auto& option=(*options)[n];
    char label[256]{};snprintf(label,sizeof(label),"%s",option.label.c_str());
    ImGui::SetNextItemWidth(160);
    if(ImGui::InputTextWithHint("##label",i18n::Tr("Label (optional)"),label,sizeof(label))){option.label=label;changed=true;}
    ImGui::SetItemTooltip("%s",i18n::Tr("Label"));ImGui::SameLine();
    double value=option.value;ImGui::SetNextItemWidth(120);
    if(InputCVarNumber("##value",&value,whole_numbers) && std::isfinite(value)){option.value=value;changed=true;}
    ImGui::SetItemTooltip("%s",i18n::Tr("Value"));ImGui::SameLine();
    if(ImGui::SmallButton(i18n::Label("X"))){options->erase(options->begin()+n);changed=true;ImGui::PopID();break;}
    ImGui::SetItemTooltip("%s",i18n::Tr("Delete"));ImGui::PopID();
  }
  ImGui::BeginDisabled(options->size()>=kMaxCVarOptions);
  if(ImGui::SmallButton(i18n::Label("Add option"))){options->push_back({"",static_cast<double>(options->size())});changed=true;}
  ImGui::EndDisabled();
  return changed;
}
bool DrawCVarDropdown(double* value,const std::vector<CVarOption>& options,bool whole_numbers,bool* open) {
  char numeric[48]{};snprintf(numeric,sizeof(numeric),"%.9g",*value);
  const char* label=numeric;
  for(const auto& option:options)if((whole_numbers?std::round(option.value):option.value)==*value && !option.label.empty()){label=option.label.c_str();break;}
  bool changed=false;
  if(rats::ui::skin::BeginCombo("##value",label)) {
    *open=true;
    if(options.empty())ImGui::TextDisabled("%s",i18n::Tr("Add options in Config"));
    for(size_t n=0;n<options.size();++n) {
      ImGui::PushID(static_cast<int>(n));
      char option_value[48]{};snprintf(option_value,sizeof(option_value),whole_numbers?"%.0f":"%.9g",whole_numbers?std::round(options[n].value):options[n].value);
      const auto option=whole_numbers?std::round(options[n].value):options[n].value;
      if(rats::ui::skin::ComboOption(options[n].label.empty()?option_value:options[n].label.c_str(),option==*value)){*value=option;changed=true;}
      ImGui::PopID();
    }
    ImGui::EndCombo();
  }
  return changed;
}
enum class CVarView { All, Saved, Commands, Presets };

void DrawCVarCommands(std::string& message, bool sharing) {
  static char command[65536]{};
  static std::vector<CVarDraft> drafts;
  static char category[256]="Custom",group_name[256]="Linked CVars";
  static std::string group_description;
  static bool link=false,group_enabled=true,group_whole_numbers=false;
  static int group_widget=1;
  static std::vector<CVarOption> group_options;
  static double group_value=1,group_minimum=0,group_maximum=32;
  ImGui::InputTextMultiline("##cvar_command",command,sizeof(command),ImVec2(-1,ImGui::GetTextLineHeightWithSpacing()*4));
  ImGui::SetItemTooltip("%s",i18n::Tr("CVar=value or CVar value. Separate entries with newlines or commas. Quote text containing commas."));
  if(rats::ui::skin::Button(i18n::Label("Read / Set"))) {
    if(std::strlen(command)==sizeof(command)-1)message="Paste is too large; split it into smaller batches.";
    else if(ParseCVarBatch(command,&drafts,&message)) {
      group_description.clear();
      for(auto& draft:drafts)for(const auto& entry:console_graphics_settings)if(!entry.removed && _stricmp(entry.name.c_str(),draft.name.c_str())==0) {
        draft.native_type_known=entry.variable!=0;
        draft.custom_description=entry.custom_description;draft.show_game_description=entry.show_game_description;
        draft.native_string=draft.native_type_known && entry.kind==console::Kind::String;
        draft.whole_numbers=entry.whole_numbers;draft.label=entry.label;draft.widget=std::min(3,static_cast<int>(entry.widget));draft.options=entry.options;draft.minimum=entry.minimum;draft.maximum=entry.maximum;
        if(entry.kind==console::Kind::String || (!entry.variable && entry.text && !draft.has_value)){
          draft.text=true;
          if(!draft.has_value && entry.value_valid && entry.text){draft.literal=entry.text->value;draft.has_value=true;}
        }
        if(!draft.has_value && entry.value_valid){
          draft.value=entry.value;draft.has_value=true;
          char number[48];snprintf(number,sizeof(number),"%.17g",draft.value);draft.literal=number;
        }
      }
      ImGui::OpenPopup("Add CVars");
    }
  }
  if(sharing){ImGui::SameLine();DrawCVarSharing(&message);}
  ImGui::SetNextWindowSize(ImVec2(760,0),ImGuiCond_Appearing);
  if(rats::ui::skin::BeginPopupModal(i18n::Label("Add CVars"),nullptr,ImGuiWindowFlags_AlwaysAutoResize)) {
    ImGui::InputText(i18n::Label("Category"),category,sizeof(category));
    ImGui::SetItemTooltip("%s",i18n::Tr("Use Category / Subcategory to nest controls."));
    const bool can_link=drafts.size()>1 && std::none_of(drafts.begin(),drafts.end(),[](const auto& d){return d.text;});
    ImGui::BeginDisabled(!can_link);
    rats::ui::skin::Checkbox(i18n::Label("Link into one control"),&link);
    ImGui::EndDisabled();
    const bool combined=link && can_link;
    if(combined) {
      ImGui::InputText(i18n::Label("Group name"),group_name,sizeof(group_name));
      EditCVarDescription(&group_description);
      ImGui::Combo(i18n::Label("Control"),&group_widget,i18n::Items("Value input\0Toggle\0Slider\0Dropdown\0"));
      if(group_widget!=1 && DrawCVarDataType(&group_whole_numbers) && group_whole_numbers){group_value=std::round(group_value);group_minimum=std::floor(group_minimum);group_maximum=std::ceil(group_maximum);}
      rats::ui::skin::Checkbox(i18n::Label("Enable override"),&group_enabled);
      if(group_widget==1)group_value=1;
      else InputCVarNumber("Initial group value",&group_value,group_whole_numbers);
      if(group_widget==2){InputCVarNumber("Minimum",&group_minimum,group_whole_numbers);InputCVarNumber("Maximum",&group_maximum,group_whole_numbers);}
      if(group_widget==3)DrawCVarOptions(&group_options,group_whole_numbers);
      ImGui::TextDisabled("%s",i18n::Tr("Each pasted value is mapped to the initial group value."));
    }
    if(ImGui::BeginTable("drafts",combined?2:4,ImGuiTableFlags_BordersInnerH|ImGuiTableFlags_ScrollY,ImVec2(720,ImGui::GetTextLineHeightWithSpacing()*12))) {
      ImGui::TableSetupColumn(i18n::Label("CVar"),ImGuiTableColumnFlags_WidthStretch);
      ImGui::TableSetupColumn(i18n::Label("Value"),ImGuiTableColumnFlags_WidthFixed,140);
      if(!combined){ImGui::TableSetupColumn(i18n::Label("Override"),ImGuiTableColumnFlags_WidthFixed,65);ImGui::TableSetupColumn(i18n::Label("Control"),ImGuiTableColumnFlags_WidthFixed,160);}
      ImGui::TableHeadersRow();
      for(size_t n=0;n<drafts.size();++n) {
        auto& draft=drafts[n];ImGui::PushID(static_cast<int>(n));ImGui::TableNextRow();ImGui::TableNextColumn();
        ImGui::TextUnformatted(draft.name.c_str());
        if(!combined){char label[256]{};snprintf(label,sizeof(label),"%s",draft.label.c_str());ImGui::SetNextItemWidth(-1);if(ImGui::InputText("##name",label,sizeof(label)))draft.label=label;}
        EditCVarDescription(&draft.custom_description,&draft.show_game_description);
        ImGui::TableNextColumn();ImGui::SetNextItemWidth(-1);
        if(draft.text){
          if(InputCVarText(&draft.literal,false))draft.has_value=true;
        } else if(InputCVarNumber("##value",&draft.value,!combined && draft.whole_numbers)){
          draft.has_value=true;
          char number[48];snprintf(number,sizeof(number),"%.17g",draft.value);draft.literal=number;
        }
        if(!draft.has_value)ImGui::TextDisabled("%s",i18n::Tr("Read game value"));
        if(!combined) {
          ImGui::TableNextColumn();rats::ui::skin::Checkbox("##enabled",&draft.enabled);
          ImGui::TableNextColumn();ImGui::SetNextItemWidth(-1);
          if(draft.text){draft.widget=0;ImGui::TextDisabled("%s",i18n::Tr("Text input"));}
          else ImGui::Combo("##widget",&draft.widget,i18n::Items("Value input\0Toggle\0Slider\0Dropdown\0"));
          if(draft.native_string)ImGui::LabelText(i18n::Label("Data type"),"%s",i18n::Tr("String"));
          else if(draft.widget!=1) {
            const bool was_text=draft.text;
            if(DrawCVarDataType(&draft.whole_numbers,draft.widget==0 && (!draft.native_type_known || draft.text)?&draft.text:nullptr)) {
              if(was_text && !draft.text && draft.has_value) {
                char* end=nullptr;
                draft.value=std::strtod(draft.literal.c_str(),&end);
                draft.has_value=end!=draft.literal.c_str() && !*end && std::isfinite(draft.value);
                if(!draft.has_value){draft.value=0;draft.enabled=false;draft.literal.clear();}
              }
              if(draft.whole_numbers){
                draft.value=std::round(draft.value);draft.minimum=std::floor(draft.minimum);draft.maximum=std::ceil(draft.maximum);
                if(draft.has_value){char number[48];snprintf(number,sizeof(number),"%.0f",draft.value);draft.literal=number;}
              }
            }
          }
          if(draft.widget==3) {
            if(ImGui::SmallButton(i18n::Label("Options")))ImGui::OpenPopup("options");
            if(ImGui::BeginPopup("options")){DrawCVarOptions(&draft.options,draft.whole_numbers);ImGui::EndPopup();}
          }
          if(draft.widget==2){ImGui::SetNextItemWidth(-1);InputCVarNumber("##minimum",&draft.minimum,draft.whole_numbers);ImGui::SetItemTooltip("%s",i18n::Tr("Minimum"));ImGui::SetNextItemWidth(-1);InputCVarNumber("##maximum",&draft.maximum,draft.whole_numbers);ImGui::SetItemTooltip("%s",i18n::Tr("Maximum"));}
        }
        ImGui::PopID();
      }
      ImGui::EndTable();
    }
    if(rats::ui::skin::Button(i18n::Label("Add / Apply"))) {
      message.clear();size_t new_count=0;
      if(combined && (!*group_name || !std::isfinite(group_value) || group_value==0 || (group_widget==2 && (!std::isfinite(group_minimum) || !std::isfinite(group_maximum) || group_minimum>=group_maximum || group_value<group_minimum || group_value>group_maximum))))message="Enter a group name and a valid, nonzero initial value and range.";
      if(combined && group_widget==3 && group_options.empty())message="Add at least one dropdown option.";
      for(const auto& draft:drafts) {
        if(!message.empty())break;
        if(!combined && draft.widget==3 && draft.options.empty()){message="Add dropdown options for "+draft.name;break;}
        if(!std::isfinite(draft.value) || ((combined || draft.enabled) && !draft.has_value)
            || (!combined && draft.widget==1 && draft.has_value && draft.value!=0 && draft.value!=1)
            || (!combined && draft.widget==2 && (!std::isfinite(draft.minimum) || !std::isfinite(draft.maximum) || draft.minimum>=draft.maximum
                || (draft.has_value && (draft.value<draft.minimum || draft.value>draft.maximum))))) {message="Invalid value or range: "+draft.name;break;}
        if(combined && !std::isfinite(draft.value/group_value)){message="Mapping is outside the supported range: "+draft.name;break;}
        const auto found=std::find_if(console_graphics_settings.begin(),console_graphics_settings.end(),[&](const auto& entry){return _stricmp(entry.name.c_str(),draft.name.c_str())==0;});
        if(found==console_graphics_settings.end() || (found->removed && !found->owned))++new_count;
        else if(draft.text && found->variable && found->kind!=console::Kind::String)message="This CVar requires a numeric value: "+draft.name;
        else if(found->widget==GraphicsWidget::Unlock || found->combined || found->linked_to!=SIZE_MAX || (found->removed && found->owned))message="Already grouped, reserved, or restoring: "+draft.name;
      }
      if(message.empty() && CustomCVarCount()+new_count>kMaxCustomCVars)message="Control limit reached.";
      if(message.empty()) {
        size_t parent=SIZE_MAX;
        for(const auto& draft:drafts) {
          const size_t added=AddCVar(draft.name);
          if(added==SIZE_MAX){message="Unable to add "+draft.name;break;}
          auto& entry=console_graphics_settings[added];auto& control=graphics_controls[kConsoleGraphicsControlBase+added];
          entry.saved=true;entry.refresh=true;entry.failed=false;entry.label=draft.label;entry.category=*category?category:"Custom";
          entry.custom_description=draft.custom_description;entry.show_game_description=draft.show_game_description;
          entry.group_description.clear();
          entry.whole_numbers=draft.whole_numbers;entry.options=draft.options;entry.widget=static_cast<GraphicsWidget>(draft.widget);entry.minimum=draft.minimum;entry.maximum=draft.maximum;
          if(draft.text){
            if(!entry.text)entry.text=std::make_unique<CVarText>();
            entry.text->value=draft.literal;
          } else if(entry.kind!=console::Kind::String)entry.text.reset();
          entry.literal=draft.text?"":draft.literal;
          entry.value_valid=draft.has_value;if(draft.has_value)entry.value=draft.value;
          entry.enabled=combined?group_enabled:draft.enabled;control.enabled=entry.enabled;control.value=entry.value;
          if(combined) {
            if(parent==SIZE_MAX){parent=added;entry.combined=true;entry.group_value=group_value;entry.label=group_name;entry.whole_numbers=group_whole_numbers;entry.options=group_options;entry.widget=static_cast<GraphicsWidget>(group_widget);entry.minimum=group_minimum;entry.maximum=group_maximum;control.value=group_value;}
            else {entry.linked_to=parent;control.hotkey=0;}
            entry.linked_scale=draft.value/group_value;entry.linked_offset=0;
          }
        }
        if(combined && parent!=SIZE_MAX){console_graphics_settings[parent].group_description=group_description;ApplyLinkedCVars(parent);}
        SaveCVars();hotkey_capture.Cancel();
        if(message.empty()){message="Queued "+std::to_string(drafts.size())+" CVars.";command[0]=0;ImGui::CloseCurrentPopup();}
      }
    }
    ImGui::SameLine();if(rats::ui::skin::Button(i18n::Label("Cancel")))ImGui::CloseCurrentPopup();
    if(!message.empty())ImGui::TextWrapped(i18n::Tr("%s"),i18n::Tr(message.c_str()));
    ImGui::EndPopup();
  }
}

// Return whether a live read or edit needs the game-thread callback.
bool DrawCVarEditor(const char* search, CVarView view=CVarView::All) {
  std::unique_lock lock(probe::callback_mutex);
  static std::string message;
  if(view==CVarView::All || view==CVarView::Commands)DrawCVarCommands(message,view==CVarView::All);
  if(view==CVarView::Presets)DrawCVarSharing(&message);
  if(view==CVarView::All || view==CVarView::Presets)DrawCVarPresets(&message);
  if(!message.empty())ImGui::TextWrapped(i18n::Tr("%s"),i18n::Tr(message.c_str()));
  if(view==CVarView::Commands || view==CVarView::Presets)
    return std::any_of(console_graphics_settings.begin(),console_graphics_settings.end(),
                       [](const auto& entry){return entry.refresh && (!entry.removed || entry.owned);});

  static char filter[128]{};
  ImGui::SetNextItemWidth(-1);
  rats::ui::skin::SearchField("##cvar_filter",i18n::Tr("Filter saved controls..."),filter,sizeof(filter));
  bool save=false;
  static bool arrange=false;
  if(rats::ui::skin::Button(i18n::Label("Sort")))ImGui::OpenPopup("cvar_sort");
  if(ImGui::BeginPopup("cvar_sort")) {
    for(int n=0;n<2;++n) {
      ImGui::PushID(n);
      auto* mode=n?&cvar_category_sort:&cvar_control_sort;
      auto* reverse=n?&cvar_category_reverse:&cvar_control_reverse;
      ImGui::SetNextItemWidth(150);
      save|=ImGui::Combo("##sort",mode,i18n::Items("Custom\0Alphabetical\0Date added\0"));
      ImGui::SameLine();
      if(ImGui::ArrowButton("##direction",*reverse?ImGuiDir_Down:ImGuiDir_Up)){*reverse=!*reverse;save=true;}
      ImGui::SetItemTooltip("%s",i18n::Tr(*mode==2?(*reverse?"Newest first. Click for oldest first.":"Oldest first. Click for newest first."):
          (*reverse?"Descending. Click for ascending.":"Ascending. Click for descending.")));
      ImGui::SameLine();ImGui::TextUnformatted(i18n::Tr(n?"Categories":"Controls"));
      ImGui::PopID();
    }
    ImGui::EndPopup();
  }
  ImGui::SameLine();
  ImGui::BeginDisabled(*filter || *search);
  if(rats::ui::skin::Checkbox(i18n::Label("Arrange"),&arrange) && arrange){cvar_control_sort=0;cvar_category_sort=0;cvar_control_reverse=false;cvar_category_reverse=false;save=true;}
  ImGui::EndDisabled();
  ImGui::SetItemTooltip("%s",i18n::Tr("Move controls and categories with the arrows. Clear filters to arrange."));
  static uint64_t next_read=0;
  const bool read_live=GetTickCount64()>=next_read;
  if(read_live)next_read=GetTickCount64()+500;
  // Show groups in the order configured, without reordering stable hotkey indices.
  static uint64_t layout_revision=UINT64_MAX;
  static std::vector<std::string> groups;
  static std::unordered_map<std::string,std::string> category_parents;
  static std::vector<size_t> rows,visible_rows;
  static std::unordered_map<std::string,std::vector<size_t>> grouped_rows;
  static std::unordered_map<size_t,std::vector<size_t>> members;
  static std::vector<size_t> current_rows;
  current_rows.clear();
  bool pending=false;
  for(size_t i=0;i<console_graphics_settings.size();++i) {
    auto& entry=console_graphics_settings[i];
    if(entry.removed && !entry.owned)continue;
    pending|=entry.refresh;
    if(entry.linked_to!=SIZE_MAX || !entry.saved || entry.widget==GraphicsWidget::Unlock)continue;
    current_rows.push_back(i);
    if(entry.original_valid && !entry.failed && !entry.combined) {
      auto& control=graphics_controls[kConsoleGraphicsControlBase+i];
      if(control.value!=entry.value){control.value=entry.value;save=true;}
    }
  }
  // Settings/profile revisions invalidate labels, categories and sort order.
  // Membership is checked separately because a pending removal can finish on
  // the native tick without a settings edit. Stable native indices never move.
  static bool arranging=false;
  const bool rebuild=save || arranging!=arrange || layout_revision!=cvar_setup_revision || current_rows!=visible_rows;
  if(rebuild) {
    arranging=arrange;
    visible_rows=current_rows;rows=visible_rows;groups.clear();
    // Links change with the setup. Runtime failures and poll requests stay live.
    members.clear();
    for(size_t i=0;i<console_graphics_settings.size();++i) {
      const auto parent=console_graphics_settings[i].linked_to;
      if(parent!=SIZE_MAX)members[parent].push_back(i);
    }
    std::vector<std::string> names;
    std::unordered_map<std::string,uint32_t> first_added;
    for(auto i:rows) {
      const auto& entry=console_graphics_settings[i];names.push_back(entry.name);
      auto [category,inserted]=first_added.emplace(entry.category,entry.added_order);
      if(inserted)groups.push_back(entry.category);
      else category->second=std::min(category->second,entry.added_order);
    }
    save|=SyncCVarOrder(&cvar_control_order,names);
    save|=SyncCVarOrder(&cvar_category_order,groups);
    std::unordered_map<std::string,size_t> category_rank,control_rank;
    for(size_t i=0;i<cvar_category_order.size();++i)category_rank.emplace(cvar_category_order[i],i);
    for(size_t i=0;i<cvar_control_order.size();++i)control_rank.emplace(cvar_control_order[i],i);
    std::stable_sort(groups.begin(),groups.end(),[&](const auto& a,const auto& b) {
      if(cvar_category_sort==0)return category_rank.at(a)<category_rank.at(b);
      if(cvar_category_sort==2)return first_added.at(a)<first_added.at(b);
      return _stricmp(a.c_str(),b.c_str())<0;
    });
    std::stable_sort(rows.begin(),rows.end(),[&](size_t a,size_t b) {
      const auto& left=console_graphics_settings[a];const auto& right=console_graphics_settings[b];
      if(cvar_control_sort==0)return control_rank.at(left.name)<control_rank.at(right.name);
      if(cvar_control_sort==2)return left.added_order<right.added_order;
      return _stricmp((left.label.empty()?left.name:left.label).c_str(),(right.label.empty()?right.name:right.label).c_str())<0;
    });
    if(cvar_category_reverse)std::reverse(groups.begin(),groups.end());
    if(cvar_control_reverse)std::reverse(rows.begin(),rows.end());
    category_parents.clear();
    if(!arrange) {
      // Preserve the sorted order within a parent and keep its children together.
      for(const auto& group:groups) {
        const auto root=CVarCategoryRoot(group);
        if(root!=group) {
          category_parents.emplace(group,root);
          category_parents.emplace(root,root);
        }
      }
      if(!category_parents.empty()) {
        const auto parent=[](const auto& group)->const std::string&{
          auto it=category_parents.find(group);
          return it==category_parents.end()?group:it->second;
        };
        std::unordered_map<std::string,size_t> rank;
        for(const auto& group:groups)rank.try_emplace(parent(group),rank.size());
        std::stable_sort(groups.begin(),groups.end(),[&](const auto& a,const auto& b){
          const auto& left=parent(a);const auto& right=parent(b);
          return left==right ? a==left && b!=right : rank.at(left)<rank.at(right);
        });
      }
    }
    layout_revision=cvar_setup_revision;
  }
  static std::string last_search,last_filter;
  if(rebuild || last_search!=search || last_filter!=filter) {
    last_search=search;last_filter=filter;
    grouped_rows.clear();
    for(auto i:rows) {
      const auto& entry=console_graphics_settings[i];
      if(*search || *filter) {
        const auto text=entry.name+" "+entry.label+" "+entry.category;
        const auto matches=[&](const char* query) {
          return !*query || std::search(text.begin(),text.end(),query,query+std::strlen(query),
              [](unsigned char a,unsigned char b){return std::tolower(a)==std::tolower(b);})!=text.end();
        };
        if(!matches(search) || !matches(filter))continue;
      }
      grouped_rows[entry.category].push_back(i);
    }
  }
  lock.unlock();
  const auto& style=ImGui::GetStyle();
  const bool filtering=*filter || *search;
  const bool label_first=rats::ui::skin::current && !arrange;
  const float fixed=ImGui::GetFrameHeight()*4.f+96.f+style.ItemSpacing.x*3.f+style.CellPadding.x*6.f;
  // Keep the active edit or popup submitted even if the user scrolls past it.
  static size_t active_row=SIZE_MAX;
  const size_t previous_active=active_row;
  active_row=SIZE_MAX;
  std::vector<size_t> variable;
  std::string_view last_parent;
  bool expanded=true;
  for(const auto& group:groups) {
    const auto found=grouped_rows.find(group);
    if(found==grouped_rows.end())continue;
    const auto path=category_parents.find(group);
    const bool nested=path!=category_parents.end();
    const auto& parent=nested?path->second:group;
    const char* heading=parent.empty()?i18n::Tr("Custom"):parent.c_str();
    if(arrange && !filtering && cvar_category_sort==0) {
      ImGui::PushID(group.c_str());ImGui::Separator();
      save|=DrawCVarOrder(&cvar_category_order,groups,static_cast<size_t>(&group-groups.data()));
      ImGui::TextUnformatted(heading);ImGui::PopID();
    } else {
      if(!nested || last_parent!=parent) {
        last_parent=parent;
        if(filtering)rats::ui::skin::SeparatorText(heading);
        else {
          ImGui::PushID(parent.empty()?"cvar_uncategorized":"cvar_parent");
          ImGui::SetNextItemOpen(true,ImGuiCond_Once);
          expanded=rats::ui::skin::CollapsingHeader(heading);
          ImGui::PopID();
        }
      }
      if(!expanded && !filtering)continue;
    }
    const float gutter=std::min(ImGui::GetFontSize()*1.45f,ImGui::GetContentRegionAvail().x*.06f);
    if(nested) {
      if(parent!=group) {
        ImGui::PushID(group.c_str());
        const auto* child=group.c_str()+parent.size()+kCVarCategorySeparator.size();
        const bool open=rats::ui::skin::Subsection(child,gutter,filtering);
        ImGui::PopID();
        if(!open)continue;
      }
      ImGui::Indent(gutter);
    }
    const auto origin=ImGui::GetCursorScreenPos();
    const float width=ImGui::GetContentRegionAvail().x;
    const bool stacked=width<std::max(ImGui::GetFontSize()*32.f,fixed+ImGui::GetFontSize()*12.f);
    const auto& filtered=found->second;
    variable.clear();
    std::vector<std::string> group_rows;
    lock.lock();
    for(size_t position=0;position<filtered.size();++position) {
      const auto i=filtered[position];
      const auto& entry=console_graphics_settings[i];
      if(arrange)group_rows.push_back(entry.name);
      // Status messages and wrapped labels can change the height of a row.
      bool extra=entry.failed || entry.removed || !entry.original_valid || i==previous_active;
      if(!extra && stacked && !rats::ui::skin::Label(entry.label.c_str(),false,ImGui::GetFontSize()).Fits(width))
        extra=ImGui::CalcTextSize(entry.label.c_str()).x>width;
      if(!extra && entry.combined) {
        if(auto it=members.find(i);it!=members.end())
          extra=std::any_of(it->second.begin(),it->second.end(),[](size_t n){return console_graphics_settings[n].failed;});
      }
      if(extra)variable.push_back(position);
    }
    lock.unlock();
    const auto draw_row=[&](size_t position) {
      const auto i=filtered[position];
      const bool poll=read_live && ImGui::IsRectVisible({width,ImGui::GetFrameHeight()*(stacked?2.f:1.f)});
      // Copy presentation fields only. Runtime ownership, saved game values and
      // binding state remain native-thread-owned and are never copied back.
      struct Row : CVarConfiguration {
        std::optional<CVarText> text;
        bool removed=false,failed=false,original_valid=false;
        std::string status;
      } entry;
      GraphicsControl control;
      std::vector<std::string> failures;
      {
        lock.lock();
        const auto& live=console_graphics_settings[i];
        static_cast<CVarConfiguration&>(entry)=live;
        if(live.text){entry.text.emplace();entry.text->value=live.text->value;}
        entry.removed=live.removed;
        entry.failed=live.failed;entry.original_valid=live.original_valid;entry.status=live.status;
        control=graphics_controls[kConsoleGraphicsControlBase+i];
        if(poll && !live.removed && !live.failed){console_graphics_settings[i].poll=true;pending=true;}
        if(auto it=members.find(i);it!=members.end())for(auto index:it->second) {
          if(index>=console_graphics_settings.size())continue;
          auto& member=console_graphics_settings[index];
          if(member.linked_to!=i)continue;
          if(poll && !member.failed && !member.removed){member.poll=true;pending=true;}
          if(member.failed)failures.push_back(member.name+": "+member.status);
        }
        lock.unlock();
      }
      const auto index=kConsoleGraphicsControlBase+i;
      if(stacked) {
        rats::ui::skin::RowLabel(entry.label.c_str(),rats::ui::skin::Label(entry.label.c_str(),false,ImGui::GetFontSize()),true);
        DrawCVarTooltip(i);
      }
      if(label_first) rats::ui::skin::SettingRow(ImGui::GetFrameHeight()+style.CellPadding.y*2.f);
      BeginGraphicsRow(index,true);
      if(arrange && !*filter && !*search && cvar_control_sort==0)
        save|=DrawCVarOrder(&cvar_control_order,group_rows,position);
      ImGui::BeginDisabled(entry.removed);
      bool changed=rats::ui::skin::Checkbox("##override",&control.enabled);
      ImGui::SetItemTooltip("%s",i18n::Tr("Enable override. Off restores the previous game value."));
      ImGui::SameLine();
      if(label_first && !stacked) {
        const float available=ImGui::GetContentRegionAvail().x;
        const float column=std::min(available*.74f,std::max(available*.5f,available-ImGui::GetFontSize()*11.f));
        const float input=ImGui::GetCursorPosX()+column;
        ImGui::AlignTextToFramePadding();
        rats::ui::skin::FittedRowLabel(entry.label.c_str(),column-style.ItemSpacing.x);
        DrawCVarTooltip(i);
        ImGui::SameLine(input);
      }
      ImGui::SetNextItemWidth(stacked || label_first ? -1.f : std::max(70.f,ImGui::GetContentRegionAvail().x*.36f));
      bool dropdown_open=false;
      if(entry.text) {
        changed|=InputCVarText(&entry.text->value,true);
      } else if(entry.widget==GraphicsWidget::Toggle) {
        bool value=control.value!=0;
        if(rats::ui::skin::Checkbox("##value",&value)){control.value=value?1:0;changed=true;}
      } else if(entry.widget==GraphicsWidget::Slider) {
        const bool value_changed=rats::ui::skin::SliderScalar("##value",ImGuiDataType_Double,&control.value,&entry.minimum,&entry.maximum,
            entry.whole_numbers?"%.0f":"%.9g",ImGuiSliderFlags_AlwaysClamp);
        if(value_changed && entry.whole_numbers)control.value=std::clamp(std::round(control.value),std::ceil(entry.minimum),std::floor(entry.maximum));
        changed|=value_changed;
      } else if(entry.widget==GraphicsWidget::Dropdown)changed|=DrawCVarDropdown(&control.value,entry.options,entry.whole_numbers,&dropdown_open);
      else changed|=InputCVarNumber("##value",&control.value,entry.whole_numbers);
      if(dropdown_open || ImGui::IsItemActive())active_row=i;
      DrawCVarTooltip(i);
      if(!stacked && !label_first) {
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        rats::ui::skin::FittedRowLabel(entry.label.c_str(),ImGui::GetContentRegionAvail().x);
        DrawCVarTooltip(i);
      }
      if(changed) {
        if(std::isfinite(control.value)) {
          lock.lock();
          graphics_controls[index].value=control.value;graphics_controls[index].enabled=control.enabled;
          if(entry.text && console_graphics_settings[i].text)console_graphics_settings[i].text->value=entry.text->value;
          ApplyGraphicsControl(index,false);
          SaveCVars(i);
          pending=true;
          lock.unlock();
        }
      }
      ImGui::EndDisabled();
      bool configure=false,remove=false;
      if(DrawGraphicsHotkey(index,&configure,&remove))active_row=i;
      ImGui::PushID(static_cast<int>(index));
      if(entry.failed || !entry.original_valid || entry.removed)ImGui::TextWrapped(i18n::Tr("%s"),i18n::Tr(entry.removed?"Restoring before removal...":entry.status.c_str()));
      for(const auto& failure:failures)ImGui::TextWrapped(i18n::Tr("%s"),failure.c_str());
      if(configure)ImGui::OpenPopup("configure");
      if(ImGui::BeginPopup("configure")) {
        active_row=i;
        const std::lock_guard edit_lock(probe::callback_mutex);
        auto& entry=console_graphics_settings[i];auto& control=graphics_controls[index];
        ImGui::TextUnformatted(entry.combined?entry.label.c_str():entry.name.c_str());
        if(!entry.text && !entry.combined && entry.original_valid)ImGui::TextDisabled(i18n::Tr("Current: %.9g   Default: %.9g"),entry.current,entry.baseline);
        if(ImGui::SmallButton(i18n::Label("Refresh"))){pending=true;entry.refresh=true;entry.failed=false;ApplyLinkedCVars(i);}
        ImGui::Separator();
        char label[256]{},category[256]{};
        snprintf(label,sizeof(label),"%s",entry.label.c_str());snprintf(category,sizeof(category),"%s",entry.category.c_str());
        const bool linked_group=entry.combined;
        if(ImGui::InputText(i18n::Label(linked_group?"Group name###label":"Name###label"),label,sizeof(label))){entry.label=label;save=true;}
        if(linked_group)save|=EditCVarDescription(&entry.group_description);
        else save|=EditCVarDescription(&entry.custom_description,&entry.show_game_description);
        if(ImGui::InputText(i18n::Label("Category"),category,sizeof(category))){entry.category=category;save=true;}
        ImGui::SetItemTooltip("%s",i18n::Tr("Use Category / Subcategory to nest controls."));
        if(entry.text)ImGui::LabelText(i18n::Label("Data type"),"%s",i18n::Tr("String"));
        else {
          int widget=static_cast<int>(entry.widget);
          if(ImGui::Combo(i18n::Label("Control"),&widget,i18n::Items("Value input\0Toggle\0Slider\0Dropdown\0"))){entry.widget=static_cast<GraphicsWidget>(widget);save=true;}
          if(entry.widget!=GraphicsWidget::Toggle && DrawCVarDataType(&entry.whole_numbers)) {
            if(entry.whole_numbers){entry.minimum=std::floor(entry.minimum);entry.maximum=std::ceil(entry.maximum);}
            save=true;
          }
          if(entry.widget==GraphicsWidget::Dropdown)save|=DrawCVarOptions(&entry.options,entry.whole_numbers);
          if(entry.widget==GraphicsWidget::Slider) {
            double low=entry.minimum,high=entry.maximum;
            bool range=InputCVarNumber("Minimum",&low,entry.whole_numbers);
            range|=InputCVarNumber("Maximum",&high,entry.whole_numbers);
            if(range && std::isfinite(low) && std::isfinite(high) && low<high && std::abs(low)<=FLT_MAX && std::abs(high)<=FLT_MAX){entry.minimum=low;entry.maximum=high;save=true;}
          }
          if(ImGui::BeginTabBar("cvar_details")) {
          if(ImGui::BeginTabItem(i18n::Label("Linked CVars"))) {
          ImGui::TextDisabled("%s",i18n::Tr("Value = control value x multiplier + offset"));
          for(size_t member_index=0;member_index<console_graphics_settings.size();++member_index) {
            auto& member=console_graphics_settings[member_index];
            if(member.linked_to!=i && !(member_index==i && entry.combined))continue;
            ImGui::PushID(static_cast<int>(member_index));
            ImGui::TextUnformatted(member.name.c_str());
            if(member.original_valid)ImGui::TextDisabled(i18n::Tr("Current: %.9g   Default: %.9g"),member.current,member.baseline);
            save|=EditCVarDescription(&member.custom_description,&member.show_game_description);
            if(member.failed || !member.original_valid)ImGui::TextWrapped(i18n::Tr("%s"),i18n::Tr(member.status.c_str()));
            double scale=member.linked_scale,offset=member.linked_offset;
            bool mapping=ImGui::InputDouble(i18n::Label("Multiplier"),&scale);
            mapping|=ImGui::InputDouble(i18n::Label("Offset"),&offset);
            if(mapping && std::isfinite(scale) && std::isfinite(offset) && std::isfinite((entry.combined?entry.group_value:entry.value)*scale+offset)) {
              member.linked_scale=scale;member.linked_offset=offset;ApplyLinkedCVars(i);save=true;
            }
            if(ImGui::SmallButton(i18n::Label("Unlink"))) {
              if(member_index==i)DetachCVarGroupLeader(i);
              member.linked_to=SIZE_MAX;member.enabled=false;member.refresh=true;member.failed=false;
              auto& detached=graphics_controls[kConsoleGraphicsControlBase+member_index];
              detached.enabled=false;detached.value=member.value;save=true;
              ImGui::PopID();break;
            }
            ImGui::PopID();
          }
          if(ImGui::BeginCombo(i18n::Label("Add CVar"),i18n::Tr("Select saved control"),ImGuiComboFlags_HeightLarge)) {
            static char linked_filter[192]{};
            if(ImGui::IsWindowAppearing()){linked_filter[0]=0;ImGui::SetKeyboardFocusHere();}
            ImGui::SetNextItemWidth(-1);
            rats::ui::skin::SearchField("##linked_filter",i18n::Tr("Search CVars..."),linked_filter,sizeof(linked_filter));
            if(ImGui::BeginChild("linked_candidates",ImVec2(0,ImGui::GetTextLineHeightWithSpacing()*10))) {
              std::vector<size_t> candidates;
              for(size_t candidate=0;candidate<console_graphics_settings.size();++candidate) {
                const auto& member=console_graphics_settings[candidate];
                if(candidate==i || member.text || !member.saved || member.removed || member.linked_to!=SIZE_MAX
                    || member.widget==GraphicsWidget::Unlock || members.contains(candidate))continue;
                if(*linked_filter) {
                  const auto text=member.name+" "+member.label;
                  if(std::search(text.begin(),text.end(),linked_filter,linked_filter+std::strlen(linked_filter),
                      [](unsigned char a,unsigned char b){return std::tolower(a)==std::tolower(b);})==text.end())continue;
                }
                candidates.push_back(candidate);
              }
              if(candidates.empty())ImGui::TextDisabled("%s",i18n::Tr("No matching CVars"));
              ImGuiListClipper clip;
              clip.Begin(static_cast<int>(candidates.size()));
              while(clip.Step())for(int n=clip.DisplayStart;n<clip.DisplayEnd;++n) {
                const auto candidate=candidates[n];
                auto& member=console_graphics_settings[candidate];
                if(ImGui::Selectable(member.name.c_str())) {
                  if(!entry.combined){entry.combined=true;entry.group_value=control.value;}
                  member.linked_to=i;member.linked_scale=1;member.linked_offset=0;
                  graphics_controls[kConsoleGraphicsControlBase+candidate].hotkey=0;
                  hotkey_capture.Cancel();ApplyLinkedCVars(i);save=true;
                }
              }
            }
            ImGui::EndChild();
            ImGui::EndCombo();
          }
          ImGui::EndTabItem();
          }
          ImGui::EndTabBar();
          }
        }
        ImGui::EndPopup();
      }
      if(remove) {
        const std::lock_guard edit_lock(probe::callback_mutex);
        auto& entry=console_graphics_settings[i];auto& control=graphics_controls[index];
        control.enabled=false;control.hotkey=0;entry.enabled=false;entry.removed=true;entry.refresh=true;entry.failed=false;
        ApplyLinkedCVars(i);
        for(auto& member:console_graphics_settings)if(member.linked_to==i)member.linked_to=SIZE_MAX;
        hotkey_capture.Cancel();save=true;
      }
      ImGui::PopID();
    };
    // Measure each run with ImGui so table padding and UI scaling stay native.
    variable.push_back(filtered.size());
    size_t start=0;
    for(size_t end:variable) {
      if(end>start) {
        ImGuiListClipper clip;
        clip.Begin(static_cast<int>(end-start));
        while(clip.Step())for(int n=clip.DisplayStart;n<clip.DisplayEnd;++n)draw_row(start+n);
      }
      if(end<filtered.size())draw_row(end);
      start=end+1;
    }
    if(nested) {
      ImGui::Unindent(gutter);
      auto* draw=ImGui::GetWindowDrawList();
      const float x=origin.x-gutter*.5f;
      // Some ReShade adapters don't expose the draw list's clip stack.
      const bool clipped=!draw->_ClipRectStack.empty();
      const float top=clipped ? draw->GetClipRectMin().y : ImGui::GetWindowPos().y;
      const float bottom=clipped ? draw->GetClipRectMax().y : top+ImGui::GetWindowHeight();
      const float y1=std::max(origin.y,top);
      const float y2=std::min(ImGui::GetCursorScreenPos().y-style.ItemSpacing.y,bottom);
      if(y2>y1){
        const auto* theme=rats::ui::skin::current;
        const auto color=theme?ImGui::GetColorU32(theme->accent):ImGui::GetColorU32(ImGuiCol_Text);
        draw->AddLine({x,y1},{x,y2},ImGui::GetColorU32(color,.24f));
      }
    }
  }
  if(save){const std::lock_guard edit_lock(probe::callback_mutex);SaveCVars();}
  return pending || save;
}
