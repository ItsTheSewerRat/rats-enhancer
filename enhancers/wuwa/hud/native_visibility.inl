// SPDX-License-Identifier: MIT
// Included inside inspector's implementation namespace. All access is serialized
// by probe::callback_mutex; setters run only on the observed native tick thread.
struct HudTarget {
  // The icon identity qualifies the action; it must still match before hiding.
  LiveIdentity identity{};
  std::vector<LiveIdentity> ancestry;
  visibility::Control control{};
  std::string path{};
  int observed_active = -1;
  LiveIdentity icon_identity{};
  uintptr_t icon_field = 0, icon_asset = 0;
  int skill_action=0;
  LiveIdentity party_layout{};
  uintptr_t party_member = 0;
  size_t party_child_position = 0;
  bool layout_alpha = false;
  bool hide_only = false; // Supplementary visual guard; transparency belongs to the parent.
  visibility::LayoutAlpha opacity{};
  float shown_opacity=1;
  float observed_alpha = -1;
};
struct HudControl {
  std::string label;
  std::vector<std::string> paths;
  bool exclusive = false; // Keyboard/controller alternatives, never restore both.
  bool requested = false;
  bool individual = false;
  std::vector<HudTarget> targets{};
  wuwa::automation::Rule automatic{};
  wuwa::automation::Rule configured{};
  bool override_group=false;
  std::vector<HudTarget> binding_cache{};
  std::vector<HudTarget> early_targets{}; // Direct pre-show bindings until the snapshot catches up.
  bool hover_valid=false,hovered=false;
  uint64_t hover_sample_ms=0;
  std::array<float,8> hover_corners{};
  bool hover_planned_targets=false;
  bool hover_content_only=false;
  std::vector<HudTarget> hover_content{};
  int32_t hover_hit_index=-1;
  unsigned hover_skipped_inactive=0;
  uint32_t hotkey=0;
  int hotkey_override=-1;
  int category=-1;
};
constexpr const char* kDefaultControls[]={"Minimap","Quest tracker","Minimap / top-left buttons","Top-right buttons","Skills","Party portraits","Chat","Connection / Account defaults","Story buttons","Story dialogue"};
std::vector<HudControl> hud_controls{
    {"Minimap", {"PnlTop/UiItem_MiniMap"}},
    {"Minimap / top-left buttons", {"PnlTop/ButtonL", "PnlTop/BtnFightEnter3", "PnlTop/PnlOnline"}},
    {"Quest tracker", {"UiItem_Mission"}},
    {"Skills", {"PnlSkill", "PnlSkillGp"}, true},
    {"Top-right buttons", {"PnlTop/PnlTopRight", "PnlTop/PnlTopRightGp"}, true},
    {"Party portraits", {"PnlRoleHead", "PnlRoleHeadGp"}, true},
    {"Player health", {"FightRoleHp"}},
    {"Boss health", {"PnlBossHp"}},
    {"Chat", {"PnlChat"}},
    {"Utility", {"@skill-action:T"}},
    {"Resonance Skill", {"@skill-action:E"}},
    {"Echo Skill", {"@skill-action:Q"}},
    {"Resonance Liberation", {"@skill-action:R"}},
    {"Damage numbers", {"ScreenSpaceUIRoot/HudLayer/BattleViewUnitNode/UiItem_DamageView_Prefab"}},
    {"Playtime reminder", {"@ui-action:23"}},
    {"User ID", {"ScreenSpaceUIRoot/LayerItem/BattleViewUnitNode/UiView_UID_Prefab"}},
    {"Ping / latency bars", {"ScreenSpaceUIRoot/LayerItem/BattleViewUnitNode/PC_UiView_Ping"}},
    {"Coordinates / date / quality", {"PnlPosition/PnlPos"}},
};

std::vector<HudControl> retiring_controls;
// Rebuilt with the published hide set; indices never outlive a binding plan.
std::unordered_map<uintptr_t,std::vector<std::pair<size_t,size_t>>> hidden_subtrees;
bool restoration_pending=false;
std::atomic<uint64_t> ui_menu_binding_until=0;
bool HudBusy() {
  for(const auto& group:retiring_controls)for(const auto& target:group.targets)if(target.control.owned || target.opacity.captured)return true;
  for (const auto& group : hud_controls) {
    if (group.requested || group.automatic.transparency>0) return true;
    for (const auto& target : group.targets) if (target.control.owned || target.opacity.captured) return true;
  }
  return false;
}
bool UiBindingsNeeded() {
  return ui_enabled && (GetTickCount64()<ui_menu_binding_until.load() || HudBusy()
      || std::any_of(hud_controls.begin(),hud_controls.end(),[](const auto& group){
        return group.configured.mode!=0 || group.configured.transparency>0;
      }));
}

bool ActivationMatches(const LiveIdentity& identity) {
  uintptr_t target = 0;
  return wuwa::native::bindings.activation && wuwa::native::bindings.activation_slot && ValidateIdentity(Read, identity)
         && Read(identity.object.vtable + wuwa::native::bindings.activation_slot, &target, sizeof(target)) && target == wuwa::native::bindings.activation;
}

bool SkillActionMatches(uintptr_t root,int action);
bool NamedEvidenceMatches(const HudTarget& target) {
  if (target.party_member && (!ValidateIdentity(Read, target.party_layout) || !PartyMemberStillMatches(Read, target.party_layout.address, target.party_child_position, target.party_member))) return false;
  if(target.skill_action && !SkillActionMatches(target.identity.address,target.skill_action))return false;
  if (!target.icon_field) return true;
  uintptr_t asset = 0;
  return ValidateIdentity(Read, target.icon_identity) && Read(target.icon_field, &asset, sizeof(asset)) && asset == target.icon_asset;
}

bool SetHudVisible(void* context, bool active) {
  auto& target = *static_cast<HudTarget*>(context);
  if (!active && !NamedEvidenceMatches(target)) return false;
  const auto& identity = target.identity;
  if(target.layout_alpha) {
    if(!ValidateIdentity(Read,identity) || !wuwa::native::bindings.alpha)return false;
    return visibility::ApplyLayoutAlpha(&target.opacity,active,
      [&](float* value){return ValidateIdentity(Read,identity) && Read(identity.address+ui_layout.alpha,value,sizeof(*value));},
      [&](float value){
        const bool inside=std::exchange(wuwa::visibility_hook::inside,true);
        reinterpret_cast<void (*)(void*,float)>(wuwa::native::bindings.alpha)(reinterpret_cast<void*>(identity.address),value);
        wuwa::visibility_hook::inside=inside;
        return ValidateIdentity(Read,identity);
      },target.shown_opacity);
  }
  if (!ActivationMatches(identity)) return false;
  const bool inside=std::exchange(wuwa::visibility_hook::inside,true);
  reinterpret_cast<void (*)(void*, bool)>(wuwa::native::bindings.activation)(reinterpret_cast<void*>(identity.address), active);
  wuwa::visibility_hook::inside=inside;
  uint8_t after = 0;
  return ValidateIdentity(Read, identity) && Read(identity.address + ui_layout.active, &after, 1) && after == static_cast<uint8_t>(active);
}

bool BindNamedHud(HudControl* group);
bool BindPartyHud(HudControl* group);
bool BindSkillHud(HudControl* group);
bool BindActionHud(HudControl* group,int action);

bool BindHud(HudControl* group, int32_t selected_index = -1, bool projection_only=false) {
  // Bind only when no owned state remains. Cached identities make repeated toggles cheap.
  for (const auto& target : group->targets) if (target.control.owned || target.opacity.captured) return false;
  group->targets.clear();
  if(!group->paths.empty() && group->paths.front().starts_with("@ui-action:")) {
    const auto id=group->paths.front().substr(11);
    if(id=="8") {
      // Captured Plot prefab ownership: the combined camera label is a sibling
      // of the per-axis components. Its named group exists before those async
      // components finish their show sequences and enter navigation ownership.
      HudControl camera_prompt{group->label,{std::string(kStoryHudRoot)+"UiItem_HotKeyGroupVer"}};
      if(BindHud(&camera_prompt,-1,true)) {
        group->targets=std::move(camera_prompt.targets);
        // Keep the owning layout/input root, but also guard its visual children.
        // Their animation updates must not rely solely on inherited parent alpha.
        const auto root=group->targets.front().identity;
        const auto prefix=group->targets.front().path+"/";
        for(const auto& item:ui_snapshot.items) {
          if(item.class_name!="UIText" && item.class_name!="UISprite" && item.class_name!="UITexture"
              && !(item.class_name=="UIItem" && item.display_name=="PnlHotkey"))continue;
          std::string path;
          if(ui_snapshot.paths_indexed) {
            const auto cached=ui_snapshot.item_paths.find(item.index);
            if(cached==ui_snapshot.item_paths.end() || !cached->second.starts_with(prefix))continue;
            path=cached->second;
          } else {
            path=ui_snapshot.ItemPath(item);
            if(!path.starts_with(prefix))continue;
          }
          HudControl visual{group->label,{path}};
          if(!BindHud(&visual,item.index,true) || visual.targets.size()!=1)continue;
          auto& target=visual.targets.front();
          if(std::none_of(target.ancestry.begin(),target.ancestry.end(),[&](const auto& ancestor){
              return ancestor.address==root.address && ancestor.slot.serial==root.slot.serial;}))continue;
          target.hide_only=true;
          group->targets.push_back(std::move(target));
        }
        return true;
      }
    }
    if(id=="11") {
      BindActionHud(group,11);BindActionHud(group,19);
      return !group->targets.empty();
    }
    if(id=="7" || id=="8" || id=="9" || id=="10" || id=="16" || id=="22" || id=="23")return BindActionHud(group,std::stoi(id));
    return false;
  }
  if (!group->paths.empty() && group->paths.front().starts_with("@party:")) return BindPartyHud(group);
  if (!group->paths.empty() && group->paths.front().starts_with("@skill-action:")) return BindSkillHud(group);
  if (!group->paths.empty() && group->paths.front().starts_with("@icon:")) return BindNamedHud(group);
  for (const auto& relative : group->paths) {
    const std::string expected = relative.starts_with("ScreenSpaceUIRoot/") ? relative
        : std::string("ScreenSpaceUIRoot/LayerItem/PC_UiView_Fight_Prefab/PnlPivot/") + relative;
    const StoryHudRule* story=nullptr;
    if(expected.starts_with(kStoryHudRoot))for(const auto& rule:kStoryHudRules)
      if(std::string_view(expected).substr(kStoryHudRoot.size())==rule.path){story=&rule;break;}
    std::vector<HudTarget> matches;
    for (const auto* candidate : ui_snapshot.FindPath(expected)) {
      const auto& item=*candidate;
      if (selected_index >= 0 && item.index != selected_index) continue;
      if ((item.class_name != "UIItem" && !(story && item.class_name==story->type) && !(projection_only && (item.class_name=="UIText" || item.class_name=="UISprite" || item.class_name=="UITexture"))) || item.display_name != expected.substr(expected.find_last_of('/') + 1)) continue;
      std::string path{};
      std::vector<LiveIdentity> chain;
      const lgui::Item* node = &item;
      for (unsigned depth = 0; node && depth < 16; ++depth) {
        path = node->display_name + (path.empty() ? "" : "/" + path);
        LiveIdentity identity;
        identity.address = node->live_address; identity.slot_address = node->slot_address;
        if (!Read(identity.address, &identity.object, sizeof(identity.object)) || !Read(identity.slot_address, &identity.slot, sizeof(identity.slot))
            || identity.object.index != node->index || identity.slot.serial != node->serial || !ValidateIdentity(Read, identity)) break;
        chain.push_back(identity);
        if (path == expected) {
          if (projection_only || (story && item.class_name==story->type && wuwa::native::bindings.alpha) || ActivationMatches(chain.front())) {
            matches.push_back({chain.front(), std::move(chain), {}, expected});
            // The minimap uses custom material rendering that ignores parent alpha.
            // Other UI roots stay active so native layouts retain their slots.
            matches.back().layout_alpha=expected.find("/UiItem_MiniMap")==std::string::npos;
          }
          break;
        }
        const lgui::Item* parent = nullptr;
        if (node->parents.size() == 1)
          parent=ui_snapshot.FindItem(node->parents[0]);
        node = parent;
      }
    }
    // BtnFightEnter3 is a captured repeated sibling group; other selectors must be unique.
    if (matches.size() > 1 && relative != "PnlTop/BtnFightEnter3"
        && relative != "ScreenSpaceUIRoot/HudLayer/BattleViewUnitNode/UiItem_DamageView_Prefab") continue;
    for (auto& target : matches) group->targets.push_back(std::move(target));
  }
  if(selected_index<0 && !projection_only && group->label=="Continue indicator")BindActionHud(group,9);
  if(selected_index<0 && !projection_only) {
    if(group->label=="Skip dialogue")BindActionHud(group,18);
    if(group->label=="Hide dialogue UI button")BindActionHud(group,20);
    if(group->label=="Dialogue history")BindActionHud(group,21);
  }
  return !group->targets.empty();
}

bool BindNamedHud(HudControl* group) {
  for (const auto& selector : group->paths) {
  const NamedHudRule* rule = nullptr;
  if(!selector.starts_with("@icon:"))continue;
  const auto asset_name=std::string_view(selector).substr(6);
  for (const auto& candidate : kNamedHudRules) if (asset_name == candidate.asset) rule = &candidate;
  if (!rule) continue;
  for (const auto* candidate : ui_snapshot.FindSprite(rule->asset)) {
    const auto& icon=*candidate;
    const auto asset = icon.evidence.find("UISpriteBase.sprite");
    if (asset == icon.evidence.end() || !MatchesNamedAsset(asset->second, rule->asset)) continue;
    if (!icon.evidence.contains("UISpriteBase.sprite.field_address") || !icon.evidence.contains("UISpriteBase.sprite.object_address")) continue;
    const lgui::Item* node = &icon;
    const lgui::Item* button = nullptr;
    std::string path;
    for (unsigned depth = 0; node && depth < 24; ++depth) {
      if (!button && node->display_name == rule->container && node->class_name == "UIItem") button = node;
      if (button) path = node->display_name + (path.empty() ? "" : "/" + path);
      if (node->display_name == "ScreenSpaceUIRoot") break;
      const lgui::Item* parent = nullptr;
      if (node->parents.size() == 1)
        parent=ui_snapshot.FindItem(node->parents[0]);
      node = parent;
    }
    if (!button || !path.starts_with("ScreenSpaceUIRoot/LayerItem/PC_UiView_Fight_Prefab/PnlPivot/")) continue;
    const bool skill = std::string_view(rule->container) == "TogAim" || std::string_view(rule->container) == "BtnControl";
    if (path.find(skill ? "/PnlSkill" : "/PnlTop/") == std::string::npos) continue;
    bool duplicate = false;
    for (const auto& bound : group->targets) duplicate |= bound.identity.address == button->live_address;
    if (duplicate) continue;
    HudControl exact{group->label, {path}};
    if (!BindHud(&exact, button->index) || exact.targets.size() != 1) continue;
    auto& target = exact.targets.front();
    target.icon_identity.address = icon.live_address; target.icon_identity.slot_address = icon.slot_address;
    if (!Read(icon.live_address, &target.icon_identity.object, sizeof(lgui::Object))
        || !Read(icon.slot_address, &target.icon_identity.slot, sizeof(lgui::Slot))
        || target.icon_identity.object.index != icon.index || target.icon_identity.slot.serial != icon.serial) continue;
    try {
      target.icon_field = std::stoull(icon.evidence.at("UISpriteBase.sprite.field_address"));
      target.icon_asset = std::stoull(icon.evidence.at("UISpriteBase.sprite.object_address"));
    } catch (...) { continue; }
    if (target.icon_field < icon.live_address || target.icon_field - icon.live_address > 0x10000 || !NamedEvidenceMatches(target)) continue;
    group->targets.push_back(std::move(target));
  }
  }
  if(group->label=="Main menu")BindActionHud(group,5);
  if(group->label=="WavesLine")BindActionHud(group,6);
  if(group->label=="Events")BindActionHud(group,12);
  if(group->label=="Guidebook")BindActionHud(group,13);
  if(group->label=="Convene")BindActionHud(group,14);
  if(group->label=="Battle pass")BindActionHud(group,15);
  return !group->targets.empty();
}

bool HudAncestryValid(const HudTarget& group,bool require_active=true) {
  for (size_t i = 0; i < group.ancestry.size(); ++i) {
    const auto& identity = group.ancestry[i];
    uint8_t active = 0;
    if (!ValidateIdentity(Read, identity) || !Read(identity.address + ui_layout.active, &active, 1)
        || active>1 || (require_active && active!=1)) return false;
    if (!i) continue;
    if(!HasLiveChild(Read,identity.address,group.ancestry[i-1].address))return false;
  }
  return true;
}

bool HudTargetsOverlap(const HudTarget& a, const HudTarget& b) {
  for (const auto& ancestor : a.ancestry) if (ancestor.address == b.identity.address) return true;
  for (const auto& ancestor : b.ancestry) if (ancestor.address == a.identity.address) return true;
  return false;
}

void PublishHiddenTargets() {
  hidden_subtrees.clear();
  const auto name=ui_snapshot.properties.find("displayName");
  wuwa::visibility_hook::prompt_name_offset.store(name!=ui_snapshot.properties.end()
      && name->second.type=="StrProperty" && name->second.size==16?name->second.offset:0);
  wuwa::visibility_hook::discover_prompts.store(std::any_of(hud_controls.begin(),hud_controls.end(),[](const auto& group){
    return group.requested && !group.paths.empty() && (group.paths.front()=="@ui-action:8" || group.paths.front().starts_with(kStoryHudRoot));
  }));
  wuwa::visibility_hook::prompt_parent_offset.store(ui_layout.parent);
  std::vector<uintptr_t> next,layouts,prompts;
  for(size_t g=0;g<hud_controls.size();++g)if(hud_controls[g].requested)
    for(size_t t=0;t<hud_controls[g].targets.size();++t) {
      const auto& group=hud_controls[g];const auto& target=group.targets[t];
      next.push_back(target.identity.address);
      if(group.paths.front()=="@ui-action:8")prompts.push_back(target.identity.address);
      for(const auto& ancestor:target.ancestry) {
        layouts.push_back(ancestor.address);
        hidden_subtrees[ancestor.address].emplace_back(g,t);
      }
    }
  std::sort(prompts.begin(),prompts.end());prompts.erase(std::unique(prompts.begin(),prompts.end()),prompts.end());
  const auto current_prompts=wuwa::visibility_hook::prompt_parents.load();
  if(prompts.empty())wuwa::visibility_hook::prompt_parents.store(nullptr);
  else if(!current_prompts || *current_prompts!=prompts)wuwa::visibility_hook::prompt_parents.store(std::make_shared<const std::vector<uintptr_t>>(std::move(prompts)));
  std::sort(layouts.begin(),layouts.end());layouts.erase(std::unique(layouts.begin(),layouts.end()),layouts.end());
  const auto current_layouts=wuwa::visibility_hook::layout_targets.load();
  if(layouts.empty())wuwa::visibility_hook::layout_targets.store(nullptr);
  else if(!current_layouts || *current_layouts!=layouts)
    wuwa::visibility_hook::layout_targets.store(std::make_shared<const std::vector<uintptr_t>>(std::move(layouts)));
  std::sort(next.begin(),next.end());next.erase(std::unique(next.begin(),next.end()),next.end());
  if(next.empty()){wuwa::visibility_hook::targets.store(nullptr);return;}
  const auto current=wuwa::visibility_hook::targets.load();
  if(!current || *current!=next)wuwa::visibility_hook::targets.store(std::make_shared<const std::vector<uintptr_t>>(std::move(next)));
}
// Publish the completed set once per batch, before the next layout or setter.
void RequestHud(HudControl* group, bool hide) {
  if (hide && group->targets.empty() && !group->individual) BindHud(group);
  if (hide) {
    for (const auto& other : hud_controls) {
      if (&other == group) continue;
      for (const auto& existing : other.targets) {
        if (!other.requested && !existing.control.owned) continue;
        for (const auto& candidate : group->targets) {
          if (HudTargetsOverlap(candidate, existing)) {
            group->requested = false;
            return;
          }
        }
      }
    }
  }
  group->requested = hide;
  for (auto& target : group->targets) {
    visibility::Request(&target.control, hide);
    if(!hide && target.control.owned)restoration_pending=true;
  }
}

// Clamp known hide targets before the native setter publishes a visible state.
// Keep the game's requested opacity for restoration; leave input/layout active.
void BindPromptBeforeShow(uintptr_t address);
void PrepareNativeHide(uintptr_t address,bool activation,float* value) {
  if(probe::executing_action || GetCurrentThreadId()!=probe::ack_thread || !std::isfinite(*value) || *value<0)return;
  // Own setter calls bypass this hook; external game-thread shows must not
  // escape hiding merely because the overlay/publication holds a settings lock.
  wuwa::cpu_timing::Scope lock_timing(wuwa::cpu_timing::Feature::UiLocks);
  const std::lock_guard snapshot_lock(snapshot_mutex);
  const std::lock_guard command_lock(probe::callback_mutex);
  lock_timing.Finish();
  if(!ui_enabled || !hud_runtime_valid || !alpha_context_matched.load()
      || probe::noop_state.load()!=3 || probe::mixed_os_threads.load() || probe::mixed_named_threads.load())return;
  const auto published=wuwa::visibility_hook::targets.load();
  const bool bound=published && std::binary_search(published->begin(),published->end(),address);
  // A bound target's animation only needs opacity clamping. Rechecking its
  // child hierarchy on every alpha update turns animations into discovery work.
  if(activation || (*value>0 && !bound)) {
    if(!bound || wuwa::visibility_hook::PromptCreation(address) || wuwa::visibility_hook::PromptChild(address))BindPromptBeforeShow(address);
    const auto current=wuwa::visibility_hook::targets.load();
    if(!current || !std::binary_search(current->begin(),current->end(),address))return;
  }
  for(auto& group:hud_controls)if(group.requested)for(auto& target:group.targets) {
    if(target.identity.address!=address || !ValidateIdentity(Read,target.identity)
        || !NamedEvidenceMatches(target) || !HudAncestryValid(target,false) || !ValidateProbeObjects(false))continue;
    if(activation && target.layout_alpha) {
      float alpha=0;
      if(Read(address+ui_layout.alpha,&alpha,sizeof(alpha)) && std::isfinite(alpha) && alpha>0 && alpha<=1) {
        visibility::MaintainHidden(&target.control);
        visibility::Step(&target.control,visibility::Identity::Live,true,true,SetHudVisible,&target,GetTickCount64(),GetCurrentThreadId());
      }
      return; // The game still activates the layout and input component normally.
    }
    if(!activation && !target.layout_alpha)return;
    if(target.layout_alpha) {
      target.opacity.original=std::min(*value,1.f);
      target.opacity.applied=0;target.opacity.captured=true;
    }
    target.control.original=true;target.control.before=true;target.control.after=false;
    target.control.owned=true;target.control.state=visibility::State::Hidden;
    target.control.changed_ms=GetTickCount64();target.control.thread=GetCurrentThreadId();
    *value=0;
    return;
  }
}

// Run immediately after a native show/animation write, before its caller can
// submit UI. Our own writes run under the same lock and simply bypass this path.
void EnforceNativeHide(uintptr_t address) {
  if(probe::executing_action || GetCurrentThreadId()!=probe::ack_thread)return;
  wuwa::cpu_timing::Scope lock_timing(wuwa::cpu_timing::Feature::UiLocks);
  const std::lock_guard snapshot_lock(snapshot_mutex);
  const std::lock_guard command_lock(probe::callback_mutex);
  lock_timing.Finish();
  if(!ui_enabled || !hud_runtime_valid || !alpha_context_matched.load()
      || probe::noop_state.load()!=3 || probe::mixed_os_threads.load() || probe::mixed_named_threads.load())return;
  for(auto& group:hud_controls)if(group.requested)for(auto& target:group.targets) {
    if(target.identity.address!=address || !ValidateIdentity(Read,target.identity)
        || !NamedEvidenceMatches(target) || !HudAncestryValid(target,false) || !ValidateProbeObjects(false))continue;
    uint8_t active=0;float alpha=1;
    if(!Read(address+ui_layout.active,&active,1) || active!=1)continue;
    if(target.layout_alpha && (!Read(address+ui_layout.alpha,&alpha,sizeof(alpha)) || !std::isfinite(alpha) || alpha<=0 || alpha>1))continue;
    visibility::MaintainHidden(&target.control);
    visibility::Step(&target.control,visibility::Identity::Live,true,true,SetHudVisible,&target,GetTickCount64(),GetCurrentThreadId());
  }
}

void HudTick(bool selected, DWORD thread, uint32_t scheduler, bool context, uintptr_t subtree=0) {
  wuwa::cpu_timing::Scope timing(wuwa::cpu_timing::Feature::Hide);
  if (!HudBusy()) return;
  if (probe::noop_state.load() == 4 || (probe::noop_state.load() == 3 && !context)) {
    return;
  }
  if (!context || thread != probe::ack_thread || scheduler != 3) return;
  const uint64_t now = GetTickCount64();
  const bool poll = selected;
  const auto subset=subtree?hidden_subtrees.find(subtree):hidden_subtrees.end();
  if(subtree && subset==hidden_subtrees.end())return;
  size_t subset_position=0;
  for (size_t group_index=0;group_index<hud_controls.size()+retiring_controls.size();++group_index) {
    auto& group=group_index<hud_controls.size()?hud_controls[group_index]:retiring_controls[group_index-hud_controls.size()];
    if(subtree && !group.requested)continue;
    if(subtree && (subset_position==subset->second.size() || subset->second[subset_position].first!=group_index))continue;
    // A newly visible alternative is evidence that the game selected that layout.
    // Release the previous inactive variant without reactivating it on Restore.
    if (group.exclusive && !selected) continue;
    if (!group.requested && !group.automatic.transparency &&
        std::none_of(group.targets.begin(),group.targets.end(),[](const auto& t){return t.control.owned || t.opacity.captured;}))continue;
    if (group.exclusive && (poll || !group.requested) &&
        std::any_of(group.targets.begin(),group.targets.end(),[](const auto& t){return t.control.owned && !t.layout_alpha;})) {
      for (auto& incoming : group.targets) {
        uint8_t active = 0;
        if (!ValidateIdentity(Read, incoming.identity) || !Read(incoming.identity.address + ui_layout.active, &active, 1) || active != 1) continue;
        for (auto& old : group.targets) {
          if (&old == &incoming || !old.control.owned || old.layout_alpha) continue;
          uint8_t old_active = 1;
          if (ValidateIdentity(Read, old.identity) && Read(old.identity.address + ui_layout.active, &old_active, 1) && old_active == 0) {
            visibility::RetireInactiveVariant(&old.control);
          }
        }
      }
    }
    for (size_t target_index=0;target_index<group.targets.size();) {
      if(subtree) {
        if(subset_position==subset->second.size() || subset->second[subset_position].first!=group_index)break;
        target_index=subset->second[subset_position++].second;
        if(target_index>=group.targets.size())continue;
      }
      auto& target=group.targets[target_index++];
      target.shown_opacity=target.hide_only?1.f:1.f-group.automatic.transparency*.01f;
      const bool alpha_work=target.layout_alpha && (target.opacity.captured || (!target.hide_only && group.automatic.transparency>0));
      const bool pending = target.control.state == visibility::State::QueueHide || target.control.state == visibility::State::RetryHide || target.control.state == visibility::State::QueueRestore || target.control.state == visibility::State::RetryRestore;
      if (!pending && !poll && !alpha_work) continue;
      if(!pending && !group.requested && !target.control.owned && !alpha_work)continue;
      if(!pending && !target.control.owned && !target.opacity.captured) {
        uint8_t active=1;
        if(Read(target.identity.address+ui_layout.active,&active,1) && !active)continue;
      }
      if(alpha_work && !group.requested && !pending) {
        float current=0;
        if(target.opacity.captured && target.shown_opacity<1 && Read(target.identity.address+ui_layout.alpha,&current,sizeof(current))
            && current==target.opacity.applied && current==target.opacity.original*target.shown_opacity)continue;
      }
      // The steady hidden path needs no setter, ancestry walk or signature scan.
      // A changed value falls through to full identity/semantic validation before any call.
      if(!pending && group.requested && target.control.owned) {
        float alpha=1;uint8_t active=1;
        const bool still_hidden=target.layout_alpha
            ? Read(target.identity.address+ui_layout.alpha,&alpha,sizeof(alpha)) && alpha==0
            : Read(target.identity.address+ui_layout.active,&active,1) && active==0;
        if(still_hidden)continue;
      }
      auto identity = visibility::Identity::Unreadable;
      lgui::Slot first{}, last{};
      if (Read(target.identity.slot_address, &first, sizeof(first)) && Read(target.identity.slot_address, &last, sizeof(last))
          && !std::memcmp(&first, &last, sizeof(first))
          && (first.object != target.identity.address || first.serial != target.identity.slot.serial)) identity = visibility::Identity::Retired;
      else if (ValidateIdentity(Read, target.identity)) identity = visibility::Identity::Live;
      uint8_t active = 0;
      bool readable = identity == visibility::Identity::Live && Read(target.identity.address + ui_layout.active, &active, 1) && active <= 1;
      target.observed_active = readable ? active : -1;
      bool visible=active!=0;
      if(target.layout_alpha) {
        readable=readable && Read(target.identity.address+ui_layout.alpha,&target.observed_alpha,4)
            && std::isfinite(target.observed_alpha) && target.observed_alpha>=0 && target.observed_alpha<=1;
        visible=readable && target.observed_alpha>0;
      }
      const bool semantic_valid = NamedEvidenceMatches(target);
      if (!semantic_valid) {
        target.shown_opacity=1;
        if (target.control.owned) visibility::Request(&target.control, false);
        else if(!target.opacity.captured) { target.control.state = visibility::State::Refused; continue; }
      }
      if (semantic_valid && group.requested && readable && visible && active && selected && ValidateProbeObjects(false) && HudAncestryValid(target,false)) {
        // Native reactivation (including input-mode changes): retain the user's choice.
        visibility::MaintainHidden(&target.control);
      }
      if (target.control.state == visibility::State::QueueHide) {
        if (!selected) { continue; }
        if (identity == visibility::Identity::Live && (!readable || !active || !ValidateProbeObjects(false) || !HudAncestryValid(target,false))) {
          target.control.state = visibility::State::Idle; // Dormant native layout; never force it on.
          continue;
        }
      }
      visibility::Step(&target.control, identity, readable, visible, SetHudVisible, &target, now, thread);
      if(identity==visibility::Identity::Retired){target.opacity={};continue;}
      if(target.layout_alpha && (!group.requested || !semantic_valid) && !target.control.owned && (target.opacity.captured || (!target.hide_only && group.automatic.transparency>0))
          && readable && (target.opacity.captured || (active && selected && semantic_valid && ValidateProbeObjects(false) && HudAncestryValid(target))))
        SetHudVisible(&target,true);
    }
  }
  // Subtree layout only enforces requested hiding. It cannot finish a restore
  // or retire a control, so leave this global bookkeeping to the full pass.
  if(subtree)return;
  std::erase_if(retiring_controls,[](const auto& group){return std::none_of(group.targets.begin(),group.targets.end(),[](const auto& target){return target.control.owned || target.opacity.captured;});});
  restoration_pending=!retiring_controls.empty();
  for(const auto& group:hud_controls)if(!group.requested)for(const auto& target:group.targets)restoration_pending|=target.control.owned || (target.opacity.captured && group.automatic.transparency==0);
}

void HoverTick(bool selected,DWORD thread,uint32_t scheduler,bool context);
bool HoverInputAvailable();
int HudMenuGroup(const HudControl& item);
bool NotificationReveal(const HudControl& group,uint64_t now);
bool SignalReveal(const HudControl& group,uint64_t now);
void AutoVisibilityTick(bool selected,DWORD thread,uint32_t scheduler,bool context) {
  wuwa::cpu_timing::Scope timing(wuwa::cpu_timing::Feature::Reveal);
  if(!selected || !context || thread!=probe::ack_thread || scheduler!=3)return;
  HoverTick(selected,thread,scheduler,context);
  const auto now=GetTickCount64();
  bool changed=false;
  std::array<bool,std::size(kDefaultControls)> group_hover{};
  for(const auto& group:hud_controls)if(group.automatic.mode==2 && group.automatic.reveal_group_hover && group.hover_valid && group.hovered)
    group_hover[HudMenuGroup(group)]=true;
  for(auto& group:hud_controls) {
    if(group.automatic.mode!=2)continue;
    const bool hidden=wuwa::automation::Hidden(&group.automatic,now,
        (group.automatic.reveal_hover && HoverInputAvailable() && group.hover_valid && group.hovered) || group_hover[HudMenuGroup(group)]
        || NotificationReveal(group,now) || SignalReveal(group,now));
    if(hidden!=group.requested) {
      RequestHud(&group,hidden);
      changed=true;
      if(hidden && !group.requested)group.automatic.mode=0; // Conflict: do not fight another owner every tick.
    }
  }
  if(changed)PublishHiddenTargets();
}
