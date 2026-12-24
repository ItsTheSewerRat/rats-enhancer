// SPDX-License-Identifier: MIT
// User-defined controls. Native bindings and snapshots are session-local.
enum class GraphicsWidget {Input, Toggle, Slider, Dropdown, Unlock};
struct CVarOption {std::string label;double value=0;};
constexpr size_t kMaxCVarOptions=64;
constexpr size_t kMaxCVarText=65535;
constexpr size_t kMaxCVarDescription=1023;
// Allow room for a personal preset name above older 255-byte paths.
constexpr size_t kMaxCVarCategory=511;
struct CVarText {
  std::string value,original,baseline,current,applied;
};
// Keep paths in the existing category field so saved layouts and clipboard
// transfers retain their order without a second category registry.
constexpr std::string_view kCVarCategorySeparator=" / ";
std::string_view CVarCategoryRoot(std::string_view category) {
  const size_t split=category.find(kCVarCategorySeparator);
  return split && split!=category.npos && split+kCVarCategorySeparator.size()<category.size()
      ? category.substr(0,split) : category;
}
bool CVarCategoryContains(std::string_view parent,std::string_view path) {
  return path==parent || (path.starts_with(parent) && path.substr(parent.size()).starts_with(kCVarCategorySeparator));
}

// Node zero is the invisible root. A category may have both controls and
// child categories. Keep siblings in first-seen order, even when interleaved.
struct CVarCategoryTree {
  struct Node {
    std::string path,title;
    std::vector<size_t> children,direct,visible;
    size_t depth=0,count=0;
  };
  std::vector<Node> nodes{1};
  std::map<std::string,size_t,std::less<>> paths;

  void Add(std::string_view path,std::vector<size_t> rows,bool flat=false) {
    size_t parent=0,offset=0;
    for(;;) {
      const auto rest=path.substr(offset);
      const auto label=flat ? rest : CVarCategoryRoot(rest);
      const auto prefix=path.substr(0,offset+label.size());
      auto it=paths.find(prefix);
      if(it==paths.end()) {
        it=paths.emplace(prefix,nodes.size()).first;
        nodes[parent].children.push_back(nodes.size());
        auto& node=nodes.emplace_back();
        node.depth=nodes[parent].depth+1;
        node.path=prefix;
        node.title=label;
      }
      parent=it->second;
      auto& node=nodes[parent];
      node.visible.insert(node.visible.end(),rows.begin(),rows.end());
      if(label.size()==rest.size()) {
        if(node.direct.empty())node.direct=std::move(rows);
        else node.direct.insert(node.direct.end(),rows.begin(),rows.end());
        break;
      }
      offset=prefix.size()+kCVarCategorySeparator.size();
    }
  }

  // Traverse only expanded branches. Depth is determined by the saved path.
  template<class Draw> void Visit(const Draw& draw,size_t parent=0) const {
    for(auto i:nodes[parent].children) {
      const auto& node=nodes[i];
      if(!node.visible.empty() && draw(node) && !node.children.empty())Visit(draw,i);
    }
  }
};
struct CVarConfiguration {
  std::string name,label,category,literal;
  std::vector<CVarOption> options;
  GraphicsWidget widget=GraphicsWidget::Input;
  double minimum=0,maximum=100,value=0;
  double migration_scale=1,migration_cap=0;
  bool combined=false,whole_numbers=false,enabled=false,value_valid=false;
  double group_value=0;
  size_t linked_to=SIZE_MAX;
  double linked_scale=1,linked_offset=0;
  std::string custom_description,group_description;
  bool show_game_description=false;
};
struct ConsoleGraphicsSetting : CVarConfiguration {
  uint32_t added_order=0;
  size_t storage_slot=SIZE_MAX;
  std::unique_ptr<CVarText> text;
  std::wstring native_name;
  std::string description;
  console::Kind kind=console::Kind::Float;
  double original=0,baseline=0,current=0,applied=0;
  uintptr_t variable=0;
  uint32_t original_priority=0, priority=0;
  uint32_t original_flags=0, applied_flags=0;
  bool owned=false, failed=false, refresh=true, original_valid=false;
  bool saved=false, removed=false, poll=false;
  std::string status=kCVarWaitingStatus;
};
std::vector<ConsoleGraphicsSetting> console_graphics_settings;
uint32_t NextCVarAddedOrder() {
  uint32_t newest=0;
  for(const auto& entry:console_graphics_settings)newest=std::max(newest,entry.added_order);
  return newest+1;
}
// Reserved controls and pending restorations are not part of a user's setup.
constexpr size_t kMaxCustomCVars=4096;
size_t CustomCVarCount() {
  return std::count_if(console_graphics_settings.begin(),console_graphics_settings.end(),[](const auto& entry) {
    return !entry.removed && entry.widget!=GraphicsWidget::Unlock;
  });
}
struct CVarNameLess {
  bool operator()(const std::string& a,const std::string& b) const {
    return _stricmp(a.c_str(),b.c_str())<0;
  }
};
