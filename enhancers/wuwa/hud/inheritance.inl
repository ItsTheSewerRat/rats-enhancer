// SPDX-License-Identifier: MIT
// Configuration and planning run under snapshot_mutex and callback_mutex.
int HudMenuGroup(const HudControl& item) {
  if(item.category>=0)return item.category;
  if(item.label=="Story buttons" || item.label=="Video skip button")return 8;
  if(item.label=="Story dialogue")return 9;
  if(item.label=="Controller camera prompts" || item.label=="Other controller prompts")return 8;
  if(item.paths.front().starts_with(kStoryHudRoot))return std::string_view(item.paths.front()).substr(kStoryHudRoot.size()).starts_with("PnlInfo/")?8:9;
  if(item.label=="Minimap")return 0;
  if(item.label=="Quest tracker" || item.label=="Quest markers")return 1;
  if(item.label=="Shortcut background" || item.label=="Activity shortcut")return 3;
  if(item.label=="Minimap / top-left buttons" || item.label=="Quests button" || item.label=="Tutorials" || item.label=="Co-op" || item.label=="Team" || item.label=="Inventory" || item.label=="WavesLine")return 2;
  if(item.label=="Top-right buttons" || item.paths.front().starts_with("@icon:"))return 3;
  if(item.label=="Skills" || item.label=="Player health" || item.label=="Boss health" || item.label=="Damage numbers" || item.paths.front().starts_with("@skill-action:"))return 4;
  if(item.label=="Party portraits" || item.paths.front().starts_with("@party:"))return 5;
  if(item.label=="Chat")return 6;
  return 7;
}

bool inheritance_pending=false;
bool inheritance_story_only=false;
// The control list is fixed after InitializeSettings. Profiles change only the rules.
std::array<int,std::size(kDefaultControls)> default_controls;
int DefaultControl(int category) {return default_controls[category];}
wuwa::automation::Rule EffectiveRule(const HudControl& item) {
  const int parent=DefaultControl(HudMenuGroup(item));
  auto rule=parent<0 || &hud_controls[parent]==&item || item.override_group?item.configured:hud_controls[parent].configured;
  if(item.hotkey_override>=0)rule.mode=item.hotkey_override;
  else if(parent>=0 && hud_controls[parent].hotkey_override>=0)rule.mode=hud_controls[parent].hotkey_override;
  return rule;
}
void QueueInheritance() {
  inheritance_pending=true;inheritance_story_only=false;
}
void QueueStoryInheritance() {
  if(!inheritance_pending)inheritance_story_only=true;
  inheritance_pending=true;
}
// Build a disjoint cover of a parent subtree, excluding every individually mapped
// child. Refuse incomplete/ambiguous branches rather than hiding an override.
bool SplitInheritedTarget(const HudTarget& root,const std::vector<HudTarget>& children,std::vector<HudTarget>* result,unsigned depth=0) {
  if(depth>24)return false;
  bool descend=false;
  for(const auto& child:children) {
    if(child.identity.address==root.identity.address)return true;
    for(const auto& ancestor:child.ancestry)descend|=ancestor.address==root.identity.address;
  }
  if(!descend){result->push_back(root);return true;}
  const auto* node=ui_snapshot.FindItem(root.identity.object.index);
  if(!node || node->serial!=root.identity.slot.serial || node->unavailable_children || node->children.empty())return false;
  for(const auto index:node->children) {
    const auto* child=ui_snapshot.FindItem(index);
    if(!child || child->parents.size()!=1 || child->parents.front()!=node->index)return false;
    HudControl branch{"Inherited remainder",{root.path+"/"+child->display_name}};
    if(!BindHud(&branch,index,true) || branch.targets.size()!=1 || !SplitInheritedTarget(branch.targets.front(),children,result,depth+1))return false;
  }
  return true;
}
void ApplyInheritancePlan() {
  wuwa::cpu_timing::Scope timing(wuwa::cpu_timing::Feature::Plan);
  if(!inheritance_pending)return;
  const bool story_only=inheritance_story_only;
  inheritance_pending=false;
  std::vector<std::vector<HudTarget>> previous;
  std::vector<uint64_t> deadlines;
  previous.reserve(hud_controls.size());
  deadlines.reserve(hud_controls.size());
  for(auto& item:hud_controls) {
    deadlines.push_back(item.automatic.reveal_until);
    if(story_only && HudMenuGroup(item)<8){previous.emplace_back();continue;}
    previous.push_back(std::move(item.targets));
    item.requested=false;
  }
  // Only owned targets can transfer restoration state. Index them once instead
  // of comparing every new target against every old control/visual descendant.
  std::unordered_multimap<uintptr_t,HudTarget*> owned;
  for(auto& group:previous)for(auto& target:group)
    if(target.control.owned || target.opacity.captured)owned.emplace(target.identity.address,&target);
  for(auto& item:hud_controls) {
    if(story_only && HudMenuGroup(item)<8)continue;
    item.individual=false;
    item.hover_planned_targets=false;
    item.hover_valid=false;item.hovered=false;
    bool cached=!item.binding_cache.empty();
    for(const auto& target:item.binding_cache)cached&=ValidateIdentity(Read,target.identity) && NamedEvidenceMatches(target);
    if(item.paths.front()=="@defaults")item.targets.clear();
    else if(cached)item.targets=item.binding_cache;
    else {BindHud(&item);item.binding_cache=item.targets;}
    std::erase_if(item.early_targets,[&](const auto& early){
      if(!ValidateIdentity(Read,early.identity) || !NamedEvidenceMatches(early) || !HudAncestryValid(early,false))return true;
      if(std::any_of(item.targets.begin(),item.targets.end(),[&](const auto& target){
        return target.identity.address==early.identity.address && target.identity.slot.serial==early.identity.slot.serial;
      }))return true;
      item.targets.push_back(early);return false;
    });
    item.hover_content.clear();
    if(item.paths.front().starts_with("@skill-action:")) {
      for(const auto& target:item.binding_cache)for(const auto& entry:skill_actions) {
        if(entry.root!=target.identity.address || entry.action!=target.skill_action)continue;
        for(auto address:entry.hover) {
          if(!address)continue;
          const lgui::Item* icon=ui_snapshot.FindAddress(address);
          if(!icon)continue;
          HudControl bounds{"Skill hover icon",{ui_snapshot.ItemPath(*icon)}};
          if(!BindHud(&bounds,icon->index,true) || bounds.targets.size()!=1)continue;
          bool owned=false;
          for(const auto& ancestor:bounds.targets.front().ancestry)
            owned|=ancestor.address==target.identity.address && ancestor.slot.serial==target.identity.slot.serial;
          if(owned)item.hover_content.push_back(std::move(bounds.targets.front()));
        }
      }
    }
    item.hover_content_only=item.paths.front().starts_with("@skill-action:") || item.label=="User ID" || item.label=="Ping / latency bars" || item.label=="Coordinates / date / quality";
    if(item.hover_content_only && !item.paths.front().starts_with("@skill-action:"))for(const auto& target:item.binding_cache) {
      HudControl bounds{"Hover content",{target.path+(item.label=="User ID"?"/UIContainerActor535/UID":
          item.label=="Ping / latency bars"?"/UiView_Ping/PnlPing":"/PnlInfo")}};
      // Projection only: never use these text/content bindings as hide targets.
      if(BindHud(&bounds,-1,true))item.hover_content.insert(item.hover_content.end(),bounds.targets.begin(),bounds.targets.end());
    }
    item.individual=true; // An empty validated plan must never fall back to a whole parent.
  }
  std::vector<size_t> covered;
  for(int category=0;category<static_cast<int>(std::size(kDefaultControls));++category) {
    if(story_only && category<8)continue;
    const int parent=DefaultControl(category);
    if(parent<0)continue;
    auto& group=hud_controls[parent];
    std::vector<HudTarget> children;
    bool unresolved_override=false, has_override=false;
    for(const auto& item:hud_controls)if(&item!=&group) {
      const bool same_category=HudMenuGroup(item)==category;
      bool descendant=false;
      if(!same_category)for(const auto& child:item.targets)for(const auto& root:group.targets)
        for(const auto& ancestor:child.ancestry)descendant|=ancestor.address==root.identity.address;
      if(!same_category && !descendant)continue;
      children.insert(children.end(),item.targets.begin(),item.targets.end());
      unresolved_override|=same_category && item.override_group && item.targets.empty();
      // Controller placement can differ from the logical menu category. Never
      // let a physical Menu Buttons container swallow a Map Buttons rule.
      // Inheritance shares settings, not hover state or reveal timers. A hovered
      // child must never restore a parent that also makes its siblings visible.
      if(!has_override) {
        const auto rule=EffectiveRule(item);
        has_override=item.override_group || item.hotkey_override>=0 || !same_category
            || (rule.mode==2 && (rule.reveal_hover || rule.reveal_notification || rule.reveal_group_hover || rule.reveal_concerto));
      }
    }
    if(has_override && children.empty()) {
      group.targets.clear();group.hover_planned_targets=true;
      continue;
    }
    if(!has_override) {
      for(size_t i=0;i<hud_controls.size();++i) {
        const auto& child=hud_controls[i];
        if(&child==&group || HudMenuGroup(child)!=category || child.targets.empty())continue;
        bool all_covered=true;
        for(const auto& target:child.targets) {
          bool inside=false;
          for(const auto& root:group.targets)for(const auto& ancestor:target.ancestry)inside|=ancestor.address==root.identity.address;
          all_covered&=inside;
        }
        if(all_covered)covered.push_back(i);
      }
      continue;
    }
    std::vector<HudTarget> remainder;
    bool valid=!unresolved_override;
    for(const auto& target:group.targets)if(!SplitInheritedTarget(target,children,&remainder))valid=false;
    group.targets=valid?std::move(remainder):std::vector<HudTarget>{};
    // Project only the unassigned decoration branches, not the old whole-group
    // bounds. Individual children project their canonical bindings separately.
    group.hover_planned_targets=true;
  }
  for(size_t i=0;i<hud_controls.size();++i) {
    auto& item=hud_controls[i];
    if(story_only && HudMenuGroup(item)<8)continue;
    item.automatic=EffectiveRule(item);
    if(std::find(covered.begin(),covered.end(),i)!=covered.end()){item.automatic.mode=0;item.automatic.transparency=0;item.targets.clear();}
    item.automatic.reveal_until=deadlines[i];
    for(auto& target:item.targets) {
      const auto [begin,end]=owned.equal_range(target.identity.address);
      for(auto entry=begin;entry!=end;++entry) {
        auto& old=*entry->second;
        if((old.control.owned || old.opacity.captured) && old.identity.slot.serial==target.identity.slot.serial && old.layout_alpha==target.layout_alpha) {
          target.control=old.control;target.opacity=old.opacity;old.control.owned=false;old.opacity={};
        }
      }
    }
    RequestHud(&item,item.automatic.mode==1 || (item.automatic.mode==2 && GetTickCount64()>=item.automatic.reveal_until));
  }
  PublishHiddenTargets();
  // Restore only objects absent from the new cover, in the same native callback
  // after new targets are hidden. Never reveal every group during a settings edit.
  for(auto& targets:previous) {
    std::erase_if(targets,[](const auto& target){return !target.control.owned && !target.opacity.captured;});
    if(targets.empty())continue;
    HudControl retired{"Retired bindings",{"@retired"}};
    retired.targets=std::move(targets);retired.individual=true;
    for(auto& target:retired.targets)visibility::Request(&target.control,false);
    retiring_controls.push_back(std::move(retired));
    restoration_pending=true;
  }
}
