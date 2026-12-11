// SPDX-License-Identifier: MIT
constexpr char kCVarSharePrefix[]="WuWa-CVars";
constexpr char kCVarShareName[]="WuWa";
bool ConflictsWithGameHotkeys(const std::set<uint32_t>& keys) {
  bool conflict=keys.count(whole_ui_hotkey)!=0;
  for(const auto& control:hud_controls)conflict|=keys.count(control.hotkey)!=0;
  return conflict;
}
#include <rats/cvars/share.inl>
