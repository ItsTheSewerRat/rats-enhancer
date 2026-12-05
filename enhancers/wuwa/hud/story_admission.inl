// SPDX-License-Identifier: MIT
// Direct game-thread registration before visibility/layout. No snapshot capture,
// asset inspection, managed enumeration or inheritance rebuild in a show callback.
constexpr std::string_view kPlotRoot="ScreenSpaceUIRoot/LayerItem/PC_UiView_Plot";
const std::string camera_prompt_path=std::string(kStoryHudRoot)+"UiItem_HotKeyGroupVer";

bool RegisterStoryTarget(const UiAncestry& branch) {
  if(branch.items.empty() || !branch.path.starts_with(kStoryHudRoot))return false;
  for(auto& group:hud_controls) {
    const auto& selector=group.paths.front();
    const bool camera=selector=="@ui-action:8" && (branch.path==camera_prompt_path || branch.path.starts_with(camera_prompt_path+"/"));
    const bool named=std::find(group.paths.begin(),group.paths.end(),branch.path)!=group.paths.end();
    if(!camera && !named)continue;
    const auto rule=EffectiveRule(group);
    if(!rule.mode && !rule.transparency)return false;
    const auto& identity=branch.items.front();
    if(std::any_of(group.targets.begin(),group.targets.end(),[&](const auto& target){
      return target.identity.address==identity.address && target.identity.slot.serial==identity.slot.serial;
    }))return false;
    HudTarget target;target.identity=identity;target.ancestry=branch.items;target.path=branch.path;
    target.layout_alpha=true;target.hide_only=camera && branch.path!=camera_prompt_path;
    if(!ActivationMatches(identity) || !HudAncestryValid(target,false))return false;
    // Keep the existing deadline/hover state. A new visual shares its control's
    // current reveal decision; it does not restart auto-hide or capture alpha=0
    // as the game's original value.
    group.early_targets.push_back(target);group.targets.push_back(std::move(target));
    visibility::Request(&group.targets.back().control,group.requested);
    group.individual=true;
    return true;
  }
  return false;
}

// Follow only named story paths, plus visual descendants of the camera prompt.
// A prefab with hundreds of unrelated text/choice/asset nodes is not traversed.
bool AdmitStoryBranch(const UiAncestry& root) {
  std::vector<UiAncestry> pending{root};bool changed=false;unsigned inspected=0;
  for(size_t i=0;i<pending.size() && i<256;++i) {
    const auto branch=std::move(pending[i]);
    changed|=RegisterStoryTarget(branch);
    bool camera=false,descend=false;
    for(const auto& group:hud_controls) {
      const auto rule=EffectiveRule(group);if(!rule.mode && !rule.transparency)continue;
      for(const auto& selector:group.paths) {
        if(selector=="@ui-action:8") {
          camera=branch.path==camera_prompt_path || branch.path.starts_with(camera_prompt_path+"/");
          descend|=camera || camera_prompt_path.starts_with(branch.path+"/");
        } else if(selector.starts_with(kStoryHudRoot))descend|=selector.starts_with(branch.path+"/");
      }
    }
    if(!descend || branch.items.size()>=24)continue;
    lgui::Array children{},after{};std::array<uintptr_t,256> pointers{};
    const auto& owner=branch.items.front();
    if(!ValidateIdentity(Read,owner) || !Read(owner.address+ui_layout.children,&children,sizeof(children))
        || !lgui::Inspector::ValidArray(children,4096) || children.count>static_cast<int>(pointers.size())
        || !Read(children.data,pointers.data(),children.count*sizeof(uintptr_t))
        || !Read(owner.address+ui_layout.children,&after,sizeof(after)) || std::memcmp(&children,&after,sizeof(children)))continue;
    for(int j=0;j<children.count && ++inspected<=512;++j) {
      UiAncestry child;LiveIdentity identity;std::string name;uintptr_t parent=0;
      if(!ResolveLiveIdentity(Read,ui_snapshot.object_array,pointers[j],&identity) || !ReadUiName(Read,identity,&name)
          || !Read(identity.address+ui_layout.parent,&parent,sizeof(parent)) || parent!=owner.address)continue;
      child.path=branch.path+"/"+name;
      bool wanted=camera;
      for(const auto& group:hud_controls) {
        const auto rule=EffectiveRule(group);if(!rule.mode && !rule.transparency)continue;
        for(const auto& selector:group.paths) {
          const auto& path=selector=="@ui-action:8"?camera_prompt_path:selector;
          wanted|=path.starts_with(kStoryHudRoot) && (path==child.path || path.starts_with(child.path+"/"));
        }
      }
      if(!wanted || std::any_of(branch.items.begin(),branch.items.end(),[&](const auto& item){return item.address==identity.address;}))continue;
      child.items.push_back(identity);child.items.insert(child.items.end(),branch.items.begin(),branch.items.end());
      pending.push_back(std::move(child));
    }
  }
  if(changed)PublishHiddenTargets();
  return changed;
}

bool StoryFrontierChanged(const std::set<int32_t>& refreshed) {
  if(!ui_layout.parent || refreshed.empty())return false;
  for(auto index:refreshed) {
    const auto* previous=ui_snapshot.FindItem(index);if(!previous)return false;
    const auto path=ui_snapshot.ItemPath(*previous);
    if(path==kPlotRoot || path.starts_with(std::string(kPlotRoot)+"/"))continue;
    // The root/layer container also changes when Plot is attached or removed.
    // Compare changed edges only; never traverse its unchanged child subtrees.
    if(path!="ScreenSpaceUIRoot/LayerItem")return false;
    LiveIdentity identity;lgui::Array children{};std::array<uintptr_t,256> pointers{};
    if(!ResolveLiveIdentity(Read,ui_snapshot.object_array,previous->live_address,&identity) || identity.slot.serial!=previous->serial
        || !Read(identity.address+ui_layout.children,&children,sizeof(children)) || !lgui::Inspector::ValidArray(children,4096)
        || children.count>static_cast<int>(pointers.size()) || !Read(children.data,pointers.data(),children.count*sizeof(uintptr_t)))return false;
    for(auto child:previous->children) {
      const auto* old=ui_snapshot.FindItem(child);if(!old)return false;
      if(std::find(pointers.begin(),pointers.begin()+children.count,old->live_address)!=pointers.begin()+children.count)continue;
      const auto old_path=ui_snapshot.ItemPath(*old);
      if(old_path!=kPlotRoot && !old_path.starts_with(std::string(kPlotRoot)+"/"))return false;
    }
    for(int i=0;i<children.count;++i) {
      const auto* old=ui_snapshot.FindAddress(pointers[i]);
      if(old && std::find(previous->children.begin(),previous->children.end(),old->index)!=previous->children.end())continue;
      UiAncestry next;
      if(!ResolveUiAncestry(Read,ui_snapshot.object_array,pointers[i],canvas_screen_root,&next)
          || (next.path!=kPlotRoot && !next.path.starts_with(std::string(kPlotRoot)+"/")))return false;
    }
  }
  return true;
}
