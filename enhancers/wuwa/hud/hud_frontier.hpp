// SPDX-License-Identifier: MIT
#pragma once
#include "../engine/lgui_inspector.hpp"
#include "named_hud_rules.hpp"
namespace wuwa::hud_frontier {
// Story groups have virtual defaults, so their binding plan cannot cover a
// combat/menu parent. A LayerItem edge change is local too when only Plot was
// attached or removed. Any other changed edge requires the full plan.
inline bool StoryOnlyRefresh(const inspector::lgui::Snapshot& before,const inspector::lgui::Snapshot& after,
                             const std::set<int32_t>& changed) {
  if(changed.empty())return false;
  constexpr std::string_view root="ScreenSpaceUIRoot/LayerItem/PC_UiView_Plot";
  const auto story=[&](const auto& snapshot,const auto* item) {
    if(!item)return false;
    const auto path=snapshot.ItemPath(*item);
    return path==root || path.starts_with(std::string(root)+"/");
  };
  for(const auto index:changed) {
    const auto* old=before.FindItem(index);const auto* next=after.FindItem(index);
    if(!old && !next)return false;
    if((!old || story(before,old)) && (!next || story(after,next)))continue;
    if(!old || !next || old->live_address!=next->live_address || old->serial!=next->serial
        || before.ItemPath(*old)!=after.ItemPath(*next) || old->children==next->children)return false;
    for(auto child:old->children)if(std::find(next->children.begin(),next->children.end(),child)==next->children.end()
        && !story(before,before.FindItem(child)))return false;
    for(auto child:next->children)if(std::find(old->children.begin(),old->children.end(),child)==old->children.end()
        && !story(after,after.FindItem(child)))return false;
  }
  return true;
}
// Lifecycle watches must include construction sites even when no final control
// can bind yet. Otherwise an empty plan becomes a permanently cached result.
inline std::vector<int32_t> ConstructionItems(const inspector::lgui::Snapshot& snapshot) {
  std::vector<int32_t> result;
  for(const auto& item:snapshot.items) {
    if(item.class_name!="UIItem")continue;
    const auto path=snapshot.ItemPath(item);
    bool watch=path=="ScreenSpaceUIRoot" || path=="ScreenSpaceUIRoot/LayerItem" || path=="ScreenSpaceUIRoot/HudLayer"
        || path=="ScreenSpaceUIRoot/LayerItem/PC_UiView_Fight_Prefab"
        || path=="ScreenSpaceUIRoot/LayerItem/PC_UiView_Fight_Prefab/PnlPivot"
        || path=="ScreenSpaceUIRoot/LayerItem/PC_UiView_Plot"
        || path=="ScreenSpaceUIRoot/LayerItem/PC_UiView_Plot/UiView_Plot";
    if(path.starts_with(kStoryHudRoot)) {
      for(const auto& rule:kStoryHudRules)watch|=(std::string(kStoryHudRoot)+rule.path).starts_with(path+"/");
      watch|=(std::string(kStoryHudRoot)+"UiItem_HotKeyGroupVer").starts_with(path+"/");
    }
    // Watch fight panel attachment, not every animated descendant. Bound
    // controls separately contribute their own ancestry/construction watches.
    if(item.parents.size()==1)if(const auto* parent=snapshot.FindItem(item.parents.front()))
      watch|=snapshot.ItemPath(*parent)=="ScreenSpaceUIRoot/LayerItem/PC_UiView_Fight_Prefab/PnlPivot";
    if(item.parents.size()==1)if(const auto* parent=snapshot.FindItem(item.parents.front())) {
      const auto parent_path=snapshot.ItemPath(*parent);
      // Includes an unnamed, partially initialized Fight root under LayerItem.
      watch|=parent_path=="ScreenSpaceUIRoot" || parent_path=="ScreenSpaceUIRoot/LayerItem" || parent_path=="ScreenSpaceUIRoot/HudLayer";
    }
    if(watch)result.push_back(item.index);
  }
  return result;
}
}
