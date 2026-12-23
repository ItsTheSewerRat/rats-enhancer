// SPDX-License-Identifier: MIT
// User-defined controls. Native bindings and snapshots are session-local.
enum class GraphicsWidget {Input, Toggle, Slider, Dropdown, Unlock};
struct CVarOption {std::string label;double value=0;};
constexpr size_t kMaxCVarOptions=64;
constexpr size_t kMaxCVarText=65535;
constexpr size_t kMaxCVarDescription=1023;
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
