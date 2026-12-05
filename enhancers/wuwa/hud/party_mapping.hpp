// SPDX-License-Identifier: MIT
#pragma once
#include "../engine/live_identity.hpp"
#include <span>
namespace wuwa::inspector {
struct PartySlotMap {
  std::string layout;
  unsigned slot = 0;
  int32_t layout_index = 0, wrapper_index = 0, head_index = 0;
  size_t child_position = 0;
  std::string head_path;
};
struct HudSlotLayout { const char* id; const char* path; const char* wrapper; const char* leaf; unsigned maximum; };
inline constexpr HudSlotLayout kPartyLayouts[]={
    {"keyboard","PnlRoleHead","PC_FightRoleHead","FightRoleHead",4},
    {"controller","PnlRoleHeadGp/PnlHeadLayout","PC_FightRoleHead","FightRoleHead",4}};
inline std::vector<PartySlotMap> MapHudSlots(const lgui::Snapshot& snapshot,std::span<const HudSlotLayout> layouts) {
  std::map<int32_t, const lgui::Item*> items;
  for (const auto& item : snapshot.items) items[item.index] = &item;
  const auto path_of = [&](const lgui::Item* node) {
    std::string path;
    std::set<int32_t> seen;
    for (unsigned depth=0; node && depth<24 && seen.insert(node->index).second; ++depth) {
      path=node->display_name+(path.empty()?"":"/"+path);
      if (node->parents.empty()) return path;
      if (node->parents.size()!=1 || !items.contains(node->parents[0])) return std::string{};
      node=items.at(node->parents[0]);
    }
    return std::string{};
  };
  std::vector<PartySlotMap> result;
  for (const auto& layout : layouts) {
    const std::string expected=std::string("ScreenSpaceUIRoot/LayerItem/PC_UiView_Fight_Prefab/PnlPivot/")+
        layout.path;
    const lgui::Item* root=nullptr;
    bool ambiguous=false;
    for (const auto* item : snapshot.FindPath(expected)) { if(root) ambiguous=true; root=item; }
    if (!root || ambiguous || root->unavailable_children) continue;
    std::vector<PartySlotMap> candidates;
    unsigned ordinal=0;
    for (size_t position=0; position<root->children.size(); ++position) {
      if (!items.contains(root->children[position])) { ambiguous=true; break; }
      const auto* wrapper=items.at(root->children[position]);
      if (wrapper->display_name!=layout.wrapper) continue;
      if (++ordinal>layout.maximum || wrapper->parents!=std::vector<int32_t>{root->index} || wrapper->unavailable_children) { ambiguous=true; break; }
      const lgui::Item* head=nullptr;
      for (auto child : wrapper->children) {
        if (!items.contains(child)) continue;
        const auto* item=items.at(child);
        if (item->display_name!=layout.leaf || item->class_name!="UIItem") continue;
        if (head) { ambiguous=true; break; }
        head=item;
      }
      if (!head || head->parents!=std::vector<int32_t>{wrapper->index}) { ambiguous=true; break; }
      candidates.push_back({layout.id,ordinal,root->index,wrapper->index,head->index,position,path_of(head)});
    }
    if (!ambiguous) result.insert(result.end(),candidates.begin(),candidates.end());
  }
  return result;
}
inline std::vector<PartySlotMap> MapPartySlots(const lgui::Snapshot& snapshot) {
  return MapHudSlots(snapshot,kPartyLayouts);
}
inline bool PartyMemberStillMatches(lgui::ReadMemory read, uintptr_t layout, size_t position, uintptr_t member) {
  lgui::Array array{}, after{}; uintptr_t current=0;
  return read(layout+ui_layout.children,&array,sizeof(array)) && array.count>0 && array.count<=4096 && array.capacity>=array.count
      && position<static_cast<size_t>(array.count) && read(array.data+position*8,&current,8) && current==member
      && read(layout+ui_layout.children,&after,sizeof(after)) && !std::memcmp(&array,&after,sizeof(array));
}
}
