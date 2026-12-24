// SPDX-License-Identifier: MIT
// One versioned clipboard string. Quoted fields preserve spaces, punctuation and UTF-8.
struct SharedCVar : CVarConfiguration {
  uint32_t added_order=0;
  std::string parent,text;
  bool is_text=false;
  uint32_t hotkey=0;
  size_t destination=SIZE_MAX;
  const char* difference=nullptr;
};
struct SharedCVarLayout {
  bool present=false,control_reverse=false,category_reverse=false;
  int control_sort=0,category_sort=0;
  std::vector<std::string> controls,categories;
};

SharedCVar SnapshotCVar(size_t i) {
  const auto& entry=console_graphics_settings[i];
  SharedCVar row;
  static_cast<CVarConfiguration&>(row)=entry;
  row.added_order=entry.added_order;
  row.hotkey=graphics_controls[kConsoleGraphicsControlBase+i].hotkey;
  if(entry.text){row.is_text=true;row.text=entry.text->value;}
  if(entry.linked_to<console_graphics_settings.size())row.parent=console_graphics_settings[entry.linked_to].name;
  return row;
}

void WriteSharedCVar(std::ostream& out,const SharedCVar& e,bool descriptions) {
    out<<std::quoted(e.name)<<' '<<std::quoted(e.label)<<' '<<std::quoted(e.category)<<' '
       <<int(e.widget)<<' '<<e.whole_numbers<<' '<<e.minimum<<' '<<e.maximum<<' '<<e.value<<' '
       <<e.value_valid<<' '<<e.enabled<<' '<<e.is_text<<' '<<std::quoted(e.is_text?e.text:e.literal)<<' '
       <<e.combined<<' '<<e.group_value<<' '<<std::quoted(e.parent)<<' '<<e.linked_scale<<' '<<e.linked_offset<<' '
       <<e.migration_scale<<' '<<e.migration_cap<<' '<<e.hotkey<<' '<<e.options.size()<<' ';
    for(const auto& option:e.options)out<<std::quoted(option.label)<<' '<<option.value<<' ';
    out<<e.added_order<<' ';
    if(descriptions)out<<std::quoted(e.custom_description)<<' '<<e.show_game_description<<' '<<std::quoted(e.group_description)<<' ';
}

// A subset must export only its own layout entries. The parser rejects
// references to controls or categories missing from the payload.
inline std::string ExportCVarSetup(const std::vector<SharedCVar>& rows,
                                   const std::vector<std::string>& categories=cvar_category_order) {
  if(rows.empty())return {};
  std::ostringstream out;
  out.imbue(std::locale::classic());
  const bool descriptions=std::any_of(rows.begin(),rows.end(),[](const auto& e){
    return !e.custom_description.empty() || !e.group_description.empty();
  });
  out<<kCVarSharePrefix<<(descriptions?"/3 ":"/2 ")<<std::setprecision(17)<<rows.size()<<' ';
  out<<cvar_control_sort<<' '<<cvar_category_sort<<' '<<cvar_control_reverse<<' '<<cvar_category_reverse<<' ';
  for(const bool controls:{true,false}) {
    std::vector<std::string> available,ordered;
    std::set<std::string_view> remaining;
    for(const auto& e:rows)if(e.parent.empty()) {
      const auto& name=controls?e.name:e.category;
      if(remaining.insert(name).second)available.push_back(name);
    }
    for(const auto& name:controls?cvar_control_order:categories)if(remaining.erase(name))ordered.push_back(name);
    for(const auto& name:available)if(remaining.erase(name))ordered.push_back(name);
    out<<ordered.size()<<' ';
    for(const auto& name:ordered)out<<std::quoted(name)<<' ';
  }
  for(const auto& row:rows)WriteSharedCVar(out,row,descriptions);
  return std::move(out).str();
}

std::string ExportCVarSetup() {
  std::vector<SharedCVar> rows;
  rows.reserve(console_graphics_settings.size());
  for(size_t i=0;i<console_graphics_settings.size();++i) {
    const auto& e=console_graphics_settings[i];
    if(e.saved && !e.removed && e.widget!=GraphicsWidget::Unlock)rows.push_back(SnapshotCVar(i));
  }
  return ExportCVarSetup(rows);
}

constexpr size_t kMaxCVarSetupBytes=128u<<20;
bool ParseCVarSetup(const char* clipboard,std::vector<SharedCVar>* rows,std::string* error,SharedCVarLayout* layout=nullptr) {
  rows->clear();
  if(layout)*layout={};
  *error="Copy a "+std::string(kCVarShareName)+" CVar setup first.";
  if(!clipboard || strnlen_s(clipboard,kMaxCVarSetupBytes+1)>kMaxCVarSetupBytes)return false;
  std::istringstream in(clipboard);
  in.imbue(std::locale::classic());
  std::string version;
  size_t count=0;
  if(!(in>>version>>count) || (version!=(std::string(kCVarSharePrefix)+"/1") && version!=(std::string(kCVarSharePrefix)+"/2") && version!=(std::string(kCVarSharePrefix)+"/3")) || !count || count>kMaxCustomCVars)return false;
  *error="Invalid or incomplete CVar setup.";
  const auto field=[&](std::string& out,size_t limit) {
    in>>std::ws;
    return in.peek()=='"' && (in>>std::quoted(out)) && out.size()<=limit && out.find_first_of("\r\n")==out.npos;
  };
  SharedCVarLayout parsed;
  if(version!=(std::string(kCVarSharePrefix)+"/1")) {
    parsed.present=true;
    if(!(in>>parsed.control_sort>>parsed.category_sort>>parsed.control_reverse>>parsed.category_reverse)
        || parsed.control_sort<0 || parsed.control_sort>2 || parsed.category_sort<0 || parsed.category_sort>2)return false;
    for(auto* order:{&parsed.controls,&parsed.categories}) {
      size_t size=0;if(!(in>>size) || size>kMaxCustomCVars)return false;
      std::set<std::string> seen;
      for(size_t n=0;n<size;++n) {
        std::string name;
        if(!field(name,order==&parsed.categories?kMaxCVarCategory:255) || !seen.insert(name).second)return false;
        order->push_back(std::move(name));
      }
    }
  }
  std::map<std::string,size_t,CVarNameLess> indices;
  std::set<std::string> categories;
  for(size_t row_index=0;row_index<count;++row_index) {
    SharedCVar e;
    int widget=0;
    size_t options=0;
    if(!field(e.name,191) || !ValidCVarName(e.name)
        || !field(e.label,255) || !field(e.category,kMaxCVarCategory)
        || !(in>>widget>>e.whole_numbers>>e.minimum>>e.maximum>>e.value>>e.value_valid>>e.enabled>>e.is_text)
        || !field(e.text,kMaxCVarText) || !(in>>e.combined>>e.group_value) || !field(e.parent,191)
        || !(in>>e.linked_scale>>e.linked_offset>>e.migration_scale>>e.migration_cap>>e.hotkey>>options)
        || widget<0 || widget>3 || options>kMaxCVarOptions || !hotkeys::Valid(e.hotkey)
        || (e.is_text && (widget!=0 || e.combined || !e.parent.empty()))
        || (!e.parent.empty() && (e.hotkey || e.combined)))return false;
    for(double number:{e.minimum,e.maximum,e.value,e.group_value,e.linked_scale,e.linked_offset,e.migration_scale,e.migration_cap})
      if(!std::isfinite(number))return false;
    if(e.minimum>=e.maximum || std::abs(e.minimum)>FLT_MAX || std::abs(e.maximum)>FLT_MAX || e.migration_scale<=0)return false;
    e.widget=static_cast<GraphicsWidget>(widget);
    if(!e.is_text)e.literal=std::move(e.text);
    for(size_t n=0;n<options;++n) {
      CVarOption option;
      if(!field(option.label,255) || !(in>>option.value) || !std::isfinite(option.value))return false;
      e.options.push_back(std::move(option));
    }
    if(!indices.emplace(e.name,row_index).second)return false;
    if(e.parent.empty())categories.insert(e.category);
    e.added_order=static_cast<uint32_t>(row_index+1);
    if(parsed.present && (!(in>>e.added_order) || e.added_order>=UINT32_MAX-1))return false;
    if(version==(std::string(kCVarSharePrefix)+"/3") && (!field(e.custom_description,kMaxCVarDescription) || !(in>>e.show_game_description)
        || !field(e.group_description,kMaxCVarDescription) || (e.custom_description.empty() && e.show_game_description)
        || (!e.combined && !e.group_description.empty())))return false;
    rows->push_back(std::move(e));
  }
  if((in>>std::ws).peek()!=EOF)return false;
  if(rows->size()!=count)return false;
  for(auto& row:*rows)if(!row.parent.empty()) {
    const auto it=indices.find(row.parent);
    if(it==indices.end())return false;
    const auto& parent=(*rows)[it->second];
    if(!parent.combined || !parent.parent.empty() || parent.is_text)return false;
    row.linked_to=it->second;
  }
  for(const auto& name:parsed.controls) {
    const auto it=indices.find(name);
    if(it==indices.end() || it->first!=name || !(*rows)[it->second].parent.empty())return false;
  }
  for(const auto& name:parsed.categories)if(!categories.contains(name))return false;
  if(layout)*layout=std::move(parsed);
  return true;
}

// Called on explicit menu actions. Retain owned deletions until the game thread restores them.
void CompactRemovedCVars(){
  std::vector<size_t> mapping(console_graphics_settings.size(),SIZE_MAX);
  size_t count=0;
  for(size_t i=0;i<mapping.size();++i){
    auto& e=console_graphics_settings[i];
    if(e.removed && !e.owned)continue;
    mapping[i]=count;
    if(count!=i){
      console_graphics_settings[count]=std::move(e);
      graphics_controls[kConsoleGraphicsControlBase+count]=std::move(graphics_controls[kConsoleGraphicsControlBase+i]);
    }
    ++count;
  }
  if(count==mapping.size())return;
  console_graphics_settings.resize(count);graphics_controls.resize(kConsoleGraphicsControlBase+count);
  for(auto& e:console_graphics_settings)if(e.linked_to!=SIZE_MAX)e.linked_to=mapping[e.linked_to];
  hotkey_capture.Cancel();
}

void RemoveImportedControl(size_t i){
    auto& entry=console_graphics_settings[i];
    entry.removed=true;entry.enabled=false;entry.refresh=true;entry.failed=false;
    entry.linked_to=SIZE_MAX;entry.combined=false;
    graphics_controls[kConsoleGraphicsControlBase+i]={};
  }
void SetImportedNumber(size_t index,double value){
    auto& entry=console_graphics_settings[index];
    if(entry.combined || entry.linked_to!=SIZE_MAX){
      const auto& parent=entry.combined?entry:console_graphics_settings[entry.linked_to];
      entry.linked_offset=value-parent.group_value*entry.linked_scale;
    } else if(entry.widget==GraphicsWidget::Slider){
      entry.minimum=std::min(entry.minimum,value);
      entry.maximum=std::max(entry.maximum,value);
      if(std::trunc(value)!=value)entry.whole_numbers=false;
    }
    entry.value=value;entry.value_valid=true;entry.refresh=true;entry.failed=false;
    entry.migration_scale=1;entry.migration_cap=0;entry.literal.clear();
    if(!entry.combined)graphics_controls[kConsoleGraphicsControlBase+index].value=value;
}
bool SameCVarNumber(const ConsoleGraphicsSetting& entry,double value){
  return entry.value==value || (entry.variable && entry.kind==console::Kind::Float
      && static_cast<float>(entry.value)==static_cast<float>(value));
}

const char* ConfigurationDifference(const CVarConfiguration& e,const char* parent,const SharedCVar& target){
  if(e.label!=target.label)return "Label";
  if(e.custom_description!=target.custom_description || e.show_game_description!=target.show_game_description
      || e.group_description!=target.group_description)return "Description";
  if(e.category!=target.category)return "Category";
  if(e.widget!=target.widget)return "Control type";
  if(e.widget!=GraphicsWidget::Toggle && !target.is_text && e.whole_numbers!=target.whole_numbers)return "Number format";
  if(e.widget==GraphicsWidget::Slider && (e.minimum!=target.minimum || e.maximum!=target.maximum))return "Slider range";
  if(e.widget==GraphicsWidget::Dropdown && (e.options.size()!=target.options.size() ||
      !std::equal(e.options.begin(),e.options.end(),target.options.begin(),[](const auto& a,const auto& b){
        return a.value==b.value && a.label==b.label;
      })))return "Dropdown options";
  if(_stricmp(parent,target.parent.c_str()) || e.combined!=target.combined ||
      (e.combined && e.group_value!=target.group_value) ||
      ((e.combined || *parent) && (e.linked_scale!=target.linked_scale || e.linked_offset!=target.linked_offset)))return "Linked group";
  if(e.migration_cap!=target.migration_cap || e.migration_scale!=target.migration_scale)return "Scale";
  return nullptr;
}

// Return the first meaningful change, ignoring inactive widget fields.
const char* ControlDifference(size_t index,const SharedCVar& target){
  const auto& e=console_graphics_settings[index];
  if(e.enabled!=target.enabled || e.value_valid!=target.value_valid || bool(e.text)!=target.is_text ||
      (target.value_valid && (e.text?e.text->value!=target.text:!SameCVarNumber(e,target.value))))return "Value or override";
  const char* parent=e.linked_to==SIZE_MAX?"":console_graphics_settings[e.linked_to].name.c_str();
  if(auto difference=ConfigurationDifference(e,parent,target))return difference;
  if(graphics_controls[kConsoleGraphicsControlBase+index].hotkey!=target.hotkey)return "Hotkey";
  if(!e.variable && !e.text && e.literal!=target.literal)return "Input text";
  return nullptr;
}

enum class ImportAction {Add,Update,Value,Keep};
struct ImportReview {
  std::vector<ImportAction> actions;
  std::vector<size_t> remove,keep;
  std::map<uint32_t,std::vector<std::string>> shared_hotkeys;
  size_t added=0,updated=0;
  std::string error;
  bool CanApply(bool allow_sharing) const {
    return error.empty() && (shared_hotkeys.empty() || allow_sharing);
  }
};

ImportReview ReviewCVarImport(std::vector<SharedCVar>* rows,bool append,bool overwrite,
                              const std::set<std::string>& preserve={},
                              const std::set<std::string>* detach=nullptr){
  ImportReview review;
  std::set<size_t> matched;
  // Partial presets can leave an entire linked group under the user's control.
  // Resolve by name on each review since the editor may compact removed entries.
  std::set<size_t> preserved_groups;
  const auto group=[](size_t i){
    const auto parent=console_graphics_settings[i].linked_to;
    return parent==SIZE_MAX?i:parent;
  };
  if(!append && !preserve.empty())for(size_t i=0;i<console_graphics_settings.size();++i){
    const auto& e=console_graphics_settings[i];
    if(e.saved && !e.removed && preserve.count(e.name))preserved_groups.insert(group(i));
  }
  size_t next=console_graphics_settings.size();
  std::map<std::string,size_t,CVarNameLess> indices;
  for(size_t i=0;i<next;++i)indices.emplace(console_graphics_settings[i].name,i);
  for(auto& row:*rows){
    const auto found=indices.find(row.name);
    const auto it=found==indices.end()?console_graphics_settings.end():console_graphics_settings.begin()+found->second;
    row.destination=it==console_graphics_settings.end()?next++:it-console_graphics_settings.begin();
    if(it!=console_graphics_settings.end() && (it->widget==GraphicsWidget::Unlock || (it->removed && it->owned)))
      review.error="Reserved or restoring: "+row.name;
    const bool exists=it!=console_graphics_settings.end() && it->saved && !it->removed;
    auto action=ImportAction::Add;
    if(exists){
      matched.insert(row.destination);
      if(!append){row.difference=ControlDifference(row.destination,row);action=row.difference?ImportAction::Update:ImportAction::Keep;}
      else if(overwrite && row.value_valid && (!it->value_valid || (row.is_text
          ? !it->text || it->text->value!=row.text : it->text || !SameCVarNumber(*it,row.value))))action=ImportAction::Value;
      else action=ImportAction::Keep;
      if(action!=ImportAction::Keep && ((it->variable && (it->kind==console::Kind::String)!=row.is_text)
          || (action==ImportAction::Value && bool(it->text)!=row.is_text)))review.error="Value type conflict: "+row.name;
      if(action==ImportAction::Update && preserved_groups.count(group(row.destination)) &&
          !(detach && detach->contains(it->name)))
        review.error="Replace would change a preserved group. Use Append or unlink: "+row.name;
    }
    if(action==ImportAction::Keep)review.keep.push_back(row.destination);
    else if(action==ImportAction::Add)++review.added;
    else ++review.updated;
    review.actions.push_back(action);
    if(row.hotkey && (action==ImportAction::Add || (action==ImportAction::Update
        && graphics_controls[kConsoleGraphicsControlBase+row.destination].hotkey!=row.hotkey)))
      review.shared_hotkeys.try_emplace(row.hotkey);
  }
  for(size_t i=0;i<console_graphics_settings.size();++i){
    const auto& e=console_graphics_settings[i];
    if(e.saved && !e.removed && e.widget!=GraphicsWidget::Unlock && !matched.count(i))
      (append || preserved_groups.count(group(i))?review.keep:review.remove).push_back(i);
  }
  if(review.keep.size()+review.added+review.updated>kMaxCustomCVars)review.error="Control limit reached.";
  // Compare only newly assigned keys, using the bindings that will survive
  // this import. Append keeps existing shortcuts, including value-only edits.
  if(!review.shared_hotkeys.empty()) {
    const auto include=[&](uint32_t chord,const std::string& label){
      const auto found=review.shared_hotkeys.find(chord);
      if(found!=review.shared_hotkeys.end())found->second.push_back(label);
    };
    for(const auto& binding:GameHotkeys())include(binding.chord,binding.label);
    if(append || !preserved_groups.empty())for(size_t i=0;i<console_graphics_settings.size();++i) {
      const auto& entry=console_graphics_settings[i];
      if(!append && (matched.count(i) || !preserved_groups.count(group(i))))continue;
      if(!entry.removed && entry.widget!=GraphicsWidget::Unlock)
        include(graphics_controls[kConsoleGraphicsControlBase+i].hotkey,entry.name);
    }
    for(size_t i=0;i<rows->size();++i)if(!append || review.actions[i]==ImportAction::Add)
      include((*rows)[i].hotkey,(*rows)[i].name);
    std::erase_if(review.shared_hotkeys,[](const auto& pair){return pair.second.size()<2;});
  }
  if(append)for(size_t i=0;i<rows->size();++i){
    const auto& row=(*rows)[i];
    if(review.actions[i]!=ImportAction::Add || row.linked_to==SIZE_MAX || review.actions[row.linked_to]==ImportAction::Add)continue;
    const auto& parent=console_graphics_settings[(*rows)[row.linked_to].destination];
    if(!parent.combined || parent.linked_to!=SIZE_MAX){
      review.error="Existing control cannot host the imported group. Use Replace to import its links.";break;
    }
  }
  return review;
}

// Promote a remaining linked member without moving its control slot.
void DetachCVarGroupLeader(size_t i) {
  auto& entry=console_graphics_settings[i];
  auto& control=graphics_controls[kConsoleGraphicsControlBase+i];
  for(size_t replacement=0;replacement<console_graphics_settings.size();++replacement) {
    auto& next=console_graphics_settings[replacement];
    if(next.linked_to!=i)continue;
    next.linked_to=SIZE_MAX;next.combined=true;next.group_value=entry.group_value;
    next.label=entry.label;next.category=entry.category;next.widget=entry.widget;
    next.group_description=std::move(entry.group_description);
    next.minimum=entry.minimum;next.maximum=entry.maximum;next.options=entry.options;next.whole_numbers=entry.whole_numbers;
    graphics_controls[kConsoleGraphicsControlBase+replacement]=control;
    for(auto& linked:console_graphics_settings)if(linked.linked_to==i)linked.linked_to=replacement;
    break;
  }
  entry.combined=false;entry.group_description.clear();entry.label=entry.name;control.hotkey=0;hotkey_capture.Cancel();
}

void ImportCVarSetup(std::vector<SharedCVar>* rows,const ImportReview& review) {
  for(auto i:review.remove)RemoveImportedControl(i);
  auto next_order=NextCVarAddedOrder();
  for(size_t n=0;n<rows->size();++n){
    auto& row=(*rows)[n];
    const auto index=row.destination;
    if(review.actions[n]==ImportAction::Keep)continue;
    if(index==console_graphics_settings.size()){
      console_graphics_settings.emplace_back();
      graphics_controls.emplace_back();
    }
    auto& entry=console_graphics_settings[index];
    if(review.actions[n]==ImportAction::Value){
      if(row.is_text){
        entry.text->value=std::move(row.text);entry.value_valid=true;entry.refresh=true;entry.failed=false;
      }else SetImportedNumber(index,row.value);
      continue;
    }
    if(review.actions[n]==ImportAction::Add)entry.added_order=next_order++;
    entry.removed=false;
    entry.native_name.assign(row.name.begin(),row.name.end());
    if(row.linked_to!=SIZE_MAX)row.linked_to=(*rows)[row.linked_to].destination;
    static_cast<CVarConfiguration&>(entry)=std::move(static_cast<CVarConfiguration&>(row));
    if(row.is_text){
      if(!entry.text)entry.text=std::make_unique<CVarText>();
      entry.text->value=std::move(row.text);
    } else entry.text.reset();
    entry.saved=true;entry.refresh=true;entry.failed=false;
    auto& control=graphics_controls[kConsoleGraphicsControlBase+index];
    control.value=entry.combined?entry.group_value:entry.value;
    control.enabled=entry.enabled;control.hotkey=row.hotkey;
  }
  hotkey_capture.Cancel();
  CompactRemovedCVars();
}

enum class PresetMatch {Custom, Exact, Modified};
inline PresetMatch ClassifyPreset(const ImportReview& review,size_t preset_size,bool source){
  const size_t membership_changes=review.added+review.remove.size();
  if(!membership_changes && !review.updated)return PresetMatch::Exact;
  // Allow two membership edits on small setups, then one per four original CVars.
  if(source && review.added<preset_size && membership_changes<=std::max(size_t{2},preset_size/4))
    return PresetMatch::Modified;
  return PresetMatch::Custom;
}
std::string current_preset_key;
void SelectCurrentPreset(std::string key){
  current_preset_key=std::move(key);
  rats::config::Set(kConfigSection,"Preset.Current",current_preset_key.c_str());
  ++cvar_setup_revision;
}
struct CVarReviewDialog {
  std::vector<SharedCVar> pending;
  ImportReview review;
  std::string title,key;
  int tier=-1;
  bool append=true,overwrite=false;
  SharedCVarLayout layout;
  bool import_layout=true,allow_sharing=false;
  bool CanApply() const { return review.CanApply(hotkey_capture.warn_only || allow_sharing); }
  std::set<std::string> preserve;
  void Refresh() {
    auto updated=ReviewCVarImport(&pending,append,overwrite,preserve);
    if(updated.shared_hotkeys!=review.shared_hotkeys)allow_sharing=false;
    review=std::move(updated);
  }
  void Open(std::string name,bool merge,int builtin=-1,std::string source={},std::set<std::string> keep={}){
    preserve=std::move(keep);
    title=std::move(name);key=std::move(source);tier=builtin;append=merge;overwrite=false;
    if(builtin>=0)layout={};
    import_layout=layout.present;
    allow_sharing=false;
    Refresh();
    ImGui::OpenPopup("Review CVar setup");
  }
};
CVarReviewDialog cvar_dialog;
void DrawCVarSharing(std::string* message) {
  if(rats::ui::skin::Button(i18n::Label("Export"))){
    const auto text=ExportCVarSetup();
    if(text.empty())*message="No saved CVars to export.";
    else if(text.size()>kMaxCVarSetupBytes)*message="CVar setup exceeds 128 MiB.";
    else {ImGui::SetClipboardText(text.c_str());*message="CVar setup copied.";}
  }
  ImGui::SetItemTooltip("%s",i18n::Tr("Copy your CVar setup to the clipboard."));
  ImGui::SameLine();
  if(rats::ui::skin::Button(i18n::Label("Import"))){
    if(ParseCVarSetup(ImGui::GetClipboardText(),&cvar_dialog.pending,message,&cvar_dialog.layout)){
      message->clear();cvar_dialog.Open("Clipboard import",true);
    } else cvar_dialog.pending.clear();
  }
  ImGui::SetItemTooltip("%s",i18n::Tr("Copy a setup to the clipboard first."));
}
std::string CVarChangeDetails(ImportAction action,const SharedCVar& row) {
  if(action==ImportAction::Update && row.difference && std::strcmp(row.difference,"Value or override")!=0)
    return i18n::Tr(row.difference);
  const auto describe=[](bool enabled,double value,const std::string* text){
    std::ostringstream out;out<<i18n::Tr(enabled?"On":"Off")<<"  ";
    if(text)out<<*text;else out<<std::setprecision(9)<<value;
    return out.str();
  };
  bool enabled=row.enabled;
  std::string details;
  if(action!=ImportAction::Add) {
    const auto& e=console_graphics_settings[row.destination];
    details=describe(e.enabled,e.value,e.text?&e.text->value:nullptr)+" -> ";
    if(action==ImportAction::Value)enabled=e.enabled;
  }
  return details+describe(enabled,row.value,row.is_text?&row.text:nullptr);
}

void DrawPresetDescription(size_t tier);
void DrawCVarReview(std::string* message,bool themed=false,void (*on_replace)()=nullptr){
  namespace skin=rats::ui::skin;
  themed=themed && skin::current;
  if(themed) {
    ImGui::PushStyleColor(ImGuiCol_PopupBg,skin::current->panel);
    ImGui::PushStyleColor(ImGuiCol_Border,skin::current->rim);
    ImGui::PushStyleColor(ImGuiCol_TableHeaderBg,skin::Blend(skin::current->panel,skin::current->accent,.15f));
    ImGui::PushStyleColor(ImGuiCol_TableRowBgAlt,ImVec4(1.f,.96f,.86f,.05f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(12,10));
    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding,ImVec2(8,4));
  }
  auto& [pending,review,title,key,tier,append,overwrite,layout,import_layout,allow_sharing,preserve]=cvar_dialog;
  if(skin::BeginPopupModal(i18n::Label("Review CVar setup"),nullptr,ImGuiWindowFlags_AlwaysAutoResize |
      (themed?ImGuiWindowFlags_NoTitleBar:0))){
    const auto toggle=[themed](const char* label,bool* value){
      return themed?skin::SettingCheckbox(label,value):skin::Checkbox(label,value);
    };
    const char* caption=key.empty()?i18n::Tr(title.c_str()):title.c_str();
    if(themed){
      skin::SeparatorText(i18n::Tr("Review CVar setup"));
      ImGui::TextColored(skin::current->accent,"%s",caption);
    }else ImGui::TextUnformatted(caption);
    if(tier>=0)DrawPresetDescription(tier);
    if(toggle(i18n::Label("Append"),&append))cvar_dialog.Refresh();
    if(append && toggle(i18n::Label("Overwrite existing values"),&overwrite))cvar_dialog.Refresh();
    if(layout.present) {
      toggle(i18n::Label("Import sorting and order"),&import_layout);
      ImGui::SetItemTooltip("%s",i18n::Tr("Use the shared layout. Unlisted controls and categories follow it."));
    }
    ImGui::TextUnformatted(i18n::Tr(append?(overwrite?"Update matching values. Keep existing switches and hotkeys.":"Add missing controls. Keep existing controls unchanged."):
        !preserve.empty()?"Replace keeps protected controls and linked groups. Check the deletions below.":
        "Replace resets matching controls and deletes entries missing from this setup."));
    if(!review.error.empty())cvar_dialog.Refresh();
    ImGui::Text(i18n::Tr("%zu add   %zu update   %zu delete   %zu unchanged"),review.added,review.updated,review.remove.size(),review.keep.size());
    const auto screen=ImGui::GetIO().DisplaySize;
    if(ImGui::BeginTable("controls",2,ImGuiTableFlags_ScrollY|ImGuiTableFlags_RowBg,
        ImVec2(std::min(750.f,screen.x*.9f),screen.y*.35f))){
      ImGui::TableSetupColumn(i18n::Label("Change"),ImGuiTableColumnFlags_WidthFixed,ImGui::CalcTextSize(i18n::Tr("Unchanged")).x);
      ImGui::TableSetupColumn(i18n::Label("Control"),ImGuiTableColumnFlags_WidthStretch);
      if(themed){ImGui::TableSetupScrollFreeze(0,1);ImGui::TableHeadersRow();}
      const auto show=[](const char* action,const std::string& name){
        ImGui::TableNextRow();ImGui::TableNextColumn();ImGui::TextUnformatted(i18n::Tr(action));
        ImGui::TableNextColumn();ImGui::TextWrapped(i18n::Tr("%s"),name.c_str());
      };
      for(const auto& [chord,actions]:review.shared_hotkeys) {
        std::string details=HotkeyLabel(chord)+"  ";
        for(size_t i=0;i<actions.size();++i)details+=(i?", ":"")+actions[i];
        show("Hotkey",details);
      }
      for(size_t i=0;i<pending.size();++i){
        const auto action=review.actions[i];const auto& row=pending[i];
        if(action==ImportAction::Keep)continue;
        show(action==ImportAction::Add?"Add":action==ImportAction::Value?"Set value":"Update",row.name);
        ImGui::TextWrapped(i18n::Tr("%s"),CVarChangeDetails(action,row).c_str());
      }
      for(auto i:review.remove)show("Delete",console_graphics_settings[i].name);
      for(auto i:review.keep)show("Unchanged",console_graphics_settings[i].name);
      ImGui::EndTable();
    }
    if(!review.error.empty())ImGui::TextWrapped(i18n::Tr("%s"),i18n::Tr(review.error.c_str()));
    if(!review.shared_hotkeys.empty()) {
      if(hotkey_capture.warn_only)
        ImGui::TextColored(ImVec4(1.f,.78f,.36f,1.f),"%s",i18n::Tr("Some hotkeys will toggle multiple actions."));
      else toggle(i18n::Label("Allow the listed actions to share hotkeys"),&allow_sharing);
    }
    ImGui::BeginDisabled(!cvar_dialog.CanApply() || (key.empty() && !review.added && !review.updated && review.remove.empty() && !import_layout));
    if(rats::ui::skin::Button(i18n::Label(append?"Append controls":"Replace CVars"))){
      cvar_dialog.Refresh();
      if(cvar_dialog.CanApply()){
        // Capture names before importing moves configuration strings and compacts indices.
        std::vector<std::pair<std::string,uint32_t>> added;
        const auto next_added=NextCVarAddedOrder();
        for(size_t n=0;n<pending.size();++n)if(!append || review.actions[n]==ImportAction::Add)
          added.emplace_back(pending[n].name,pending[n].added_order?pending[n].added_order:static_cast<uint32_t>(n+1));
        if(append) {
          std::stable_sort(added.begin(),added.end(),[](const auto& a,const auto& b){return a.second<b.second;});
          for(size_t n=0;n<added.size();++n)added[n].second=next_added+static_cast<uint32_t>(n);
        }
        if(review.added || review.updated || !review.remove.empty())ImportCVarSetup(&pending,review);
        std::map<std::string,uint32_t,CVarNameLess> order(added.begin(),added.end());
        for(auto& entry:console_graphics_settings)
          if(auto it=order.find(entry.name);it!=order.end())entry.added_order=it->second;
        if(import_layout) {
          cvar_control_sort=layout.control_sort;cvar_category_sort=layout.category_sort;
          cvar_control_reverse=layout.control_reverse;cvar_category_reverse=layout.category_reverse;
          for(const auto& orders:{std::pair{&cvar_control_order,&layout.controls},std::pair{&cvar_category_order,&layout.categories}}) {
            auto merged=*orders.second;
            if(append) {
              std::set<std::string> seen(merged.begin(),merged.end());
              for(const auto& name:*orders.first)if(seen.insert(name).second)merged.push_back(name);
            }
            *orders.first=std::move(merged);
          }
        }
        SaveCVars();
        if(!key.empty() || !append)SelectCurrentPreset(key);
        if(!append && on_replace)on_replace();
        *message=title+" applied.";pending.clear();ImGui::CloseCurrentPopup();
      }
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if(rats::ui::skin::Button(i18n::Label("Cancel"))){pending.clear();ImGui::CloseCurrentPopup();}
    ImGui::EndPopup();
  }
  if(themed){ImGui::PopStyleVar(2);ImGui::PopStyleColor(4);}
}
