// SPDX-License-Identifier: MIT
// All mutable observation data shares probe::callback_mutex with the tick/UI.
struct PartySample {
  bool valid=false;
  uint8_t active=0, parent_active=0;
  float alpha=0;
};
struct PartyMarker {
  LiveIdentity identity{};
  HudTarget portrait{};
  std::string layout, name;
  unsigned slot=0;
  PartySample sample{};
  unsigned ready_samples=0;
};
std::vector<PartyMarker> party_markers;
std::vector<PartySlotMap> party_slot_map;
uint64_t party_last_sample=0;
bool party_capture_enabled=false;

bool BindSlotHud(HudControl* group,const std::vector<PartySlotMap>& slots,const std::string& prefix) {
  for (const auto& slot : slots) {
    if (group->paths.front()!=prefix+slot.layout+":"+std::to_string(slot.slot)) continue;
    HudControl exact{group->label,{slot.head_path}};
    if (!BindHud(&exact,slot.head_index) || exact.targets.size()!=1) return false;
    auto& target=exact.targets.front();
    for (const auto& item : ui_snapshot.items) {
      if (item.index==slot.layout_index) {
        target.party_layout.address=item.live_address; target.party_layout.slot_address=item.slot_address;
        if (!Read(item.live_address,&target.party_layout.object,sizeof(lgui::Object)) || !Read(item.slot_address,&target.party_layout.slot,sizeof(lgui::Slot))
            || target.party_layout.object.index!=item.index || target.party_layout.slot.serial!=item.serial) return false;
      }
      if (item.index==slot.wrapper_index) target.party_member=item.live_address;
    }
    target.party_child_position=slot.child_position;
    if (!target.party_member || !NamedEvidenceMatches(target)) return false;
    group->targets.push_back(std::move(target));
    return true;
  }
  return false;
}
bool BindPartyHud(HudControl* group) { return BindSlotHud(group,party_slot_map,"@party:"); }
// Sample action assignments on the game thread, including canvas admission
// before layout consumes visibility. ReShade presentation never calls managed code.
int ReadCombatUi(wuwa::camera_motion::CombatUiEntry* entries,int capacity);
void QueueInheritance();
void QueueStoryInheritance();
std::vector<wuwa::camera_motion::CombatUiEntry> skill_actions;
uint64_t skill_action_sample_ms=0,skill_action_attempt_ms=0;
bool canvas_bindings_pending=true;
std::atomic<bool> canvas_root_pending=true;
bool skill_hierarchy_pending=false;
bool SkillActionMatches(uintptr_t root,int action) {
  return GetTickCount64()-skill_action_sample_ms<=500
      && std::any_of(skill_actions.begin(),skill_actions.end(),[&](const auto& entry){return entry.root==root && entry.action==action;});
}
void SkillBindingsTick() {
  if(!UiBindingsNeeded())return;
  const auto now=GetTickCount64();if(now-skill_action_attempt_ms<100)return;
  skill_action_attempt_ms=now;
  wuwa::cpu_timing::Scope timing(wuwa::cpu_timing::Feature::Bindings);
  std::array<wuwa::camera_motion::CombatUiEntry,64> entries{};
  const int count=ReadCombatUi(entries.data(),static_cast<int>(entries.size()));
  // A failed/truncated reader is not evidence that existing controls vanished.
  // Keep the last complete sample; its normal age/identity checks still expire.
  if(count<0 || count>static_cast<int>(entries.size()))return;
  skill_action_sample_ms=now;
  static std::vector<wuwa::camera_motion::CombatUiEntry> next;
  next.clear();next.reserve(entries.size());
  {
    for(int i=0;i<count;++i)if(entries[i].root && entries[i].action>=1 && entries[i].action<=21)next.push_back(entries[i]);
    std::sort(next.begin(),next.end(),[](const auto& a,const auto& b){return a.root<b.root || (a.root==b.root && a.action<b.action);});
    next.erase(std::unique(next.begin(),next.end()),next.end());
    // Reject only the ambiguous root. One transitioning button must not drop
    // every other skill, story prompt, shortcut and quest-marker binding.
    size_t accepted=0;
    for(size_t first=0;first<next.size();) {
      size_t end=first+1;
      while(end<next.size() && next[end].root==next[first].root)++end;
      if(end==first+1)next[accepted++]=next[first];
      first=end;
    }
    next.resize(accepted);
  }
  if(next==skill_actions)return;
  uint32_t changed_actions=0;
  for(const auto& entry:skill_actions)if(std::find(next.begin(),next.end(),entry)==next.end())changed_actions|=1u<<entry.action;
  for(const auto& entry:next)if(std::find(skill_actions.begin(),skill_actions.end(),entry)==skill_actions.end())changed_actions|=1u<<entry.action;
  skill_actions.swap(next);
  // Semantic ownership can appear before our hierarchy watches notice the new
  // branch. Request one synchronous capture, rather than cache an empty plan.
  for(const auto& entry:skill_actions)if(!ui_snapshot.FindAddress(entry.root)) {skill_hierarchy_pending=true;break;}
  for(auto& group:hud_controls) {
    const auto& path=group.paths.front();
    bool affected=false;
    if(path.starts_with("@skill-action:"))affected=(changed_actions&0x1e)!=0;
    else if(path.starts_with("@icon:"))affected=(changed_actions&((3u<<5)|(63u<<12)))!=0;
    else if(path.starts_with(kStoryHudRoot))affected=(changed_actions&(15u<<18))!=0;
    else if(path.starts_with("@ui-action:")) {
      const auto action=std::strtoul(path.c_str()+11,nullptr,10);
      if(action<=21)affected=(changed_actions&(1u<<action))!=0;
      if(action==7)affected|=(changed_actions&((3u<<5)|(63u<<12)))!=0;
      if(action==11)affected|=(changed_actions&(1u<<19))!=0;
    }
    if(affected)group.binding_cache.clear();
  }
  if((changed_actions&~((3u<<8)|(1u<<11)|(15u<<18)))==0)QueueStoryInheritance();
  else QueueInheritance();
}
bool SplitInheritedTarget(const HudTarget& root,const std::vector<HudTarget>& children,std::vector<HudTarget>* result,unsigned depth);
bool BindActionHud(HudControl* group,int action) {
  for(const auto& entry:skill_actions) {
    if(entry.action!=action || !SkillActionMatches(entry.root,entry.action))continue;
    const lgui::Item* root=ui_snapshot.FindAddress(entry.root);
    if(!root)continue;
    if(action==8) {
      bool covered=false;
      const auto* ancestor=root;
      for(unsigned depth=0;depth<32 && ancestor && ancestor->parents.size()==1;++depth) {
        ancestor=ui_snapshot.FindItem(ancestor->parents.front());
        if(ancestor && SkillActionMatches(ancestor->live_address,action)){covered=true;break;}
      }
      if(covered)continue;
    }
    HudControl bound{group->label,{ui_snapshot.ItemPath(*root)}};
    if(action==11 && !bound.paths.front().starts_with(kStoryHudRoot))continue;
    if(!BindHud(&bound,root->index,action>=7) || bound.targets.size()!=1)continue;
    if(action==7) {
      HudControl separate{"Controller buttons",{}};
      BindActionHud(&separate,5);BindActionHud(&separate,6);
      // Do not hide the common parent unless every named shortcut is resolved.
      bool complete=true;
      for(int id=12;id<=17;++id) {
        HudControl button{"Controller shortcut",{}};
        complete&=BindActionHud(&button,id);
        separate.targets.insert(separate.targets.end(),button.targets.begin(),button.targets.end());
      }
      if(!complete)continue;
      std::vector<HudTarget> remainder;
      if(SplitInheritedTarget(bound.targets.front(),separate.targets,&remainder,0))
        group->targets.insert(group->targets.end(),remainder.begin(),remainder.end());
      continue;
    }
    if(std::any_of(group->targets.begin(),group->targets.end(),[&](const auto& target){return target.identity.address==entry.root;}))continue;
    auto& target=bound.targets.front();target.skill_action=entry.action;
    if(NamedEvidenceMatches(target))group->targets.push_back(std::move(target));
  }
  return !group->targets.empty();
}
bool BindSkillHud(HudControl* group) {
  // Legacy setting identifiers are retained; these letters are never compared
  // with game keys, textures, slot positions or controller layouts.
  const auto id=std::string_view("TEQR").find(group->paths.front().substr(14));
  if(id==std::string_view::npos || group->paths.front().size()!=15)return false;
  group->targets.clear();
  return BindActionHud(group,static_cast<int>(id+1));
}

void ConfigurePartyCapture() {
  party_slot_map=MapPartySlots(ui_snapshot);
  party_markers.clear(); party_last_sample=0;
  // Slot bindings are required by normal controls even when recording is off.
  party_capture_enabled=false;
  for (const auto& slot : party_slot_map) {
    HudControl group{"Observation",{"@party:"+slot.layout+":"+std::to_string(slot.slot)}};
    if (!BindPartyHud(&group)) continue;
    for (const auto& item : ui_snapshot.items) {
      if(item.display_name!="NiaQTE" && item.display_name!="NiaQTE01"
          && item.display_name!="PnlChoose" && item.display_name!="PnlCd")continue;
      if (item.display_name!="FightRoleHead" && item.display_name!="NiaQTE" && item.display_name!="NiaQTE01"
          && item.display_name!="PnlResonance" && item.display_name!="PnlLink" && item.display_name!="PnlCd"
          && item.display_name!="PnlChoose" && item.display_name!="SprSkill" && item.display_name!="SprStateBar") continue;
      const lgui::Item* ancestor=&item;
      bool belongs=false;
      for(unsigned depth=0;ancestor && depth<12;++depth) {
        if(ancestor->index==slot.head_index){belongs=true;break;}
        const lgui::Item* parent=nullptr;
        if(ancestor->parents.size()==1)parent=ui_snapshot.FindItem(ancestor->parents[0]);
        ancestor=parent;
      }
      if(!belongs || party_markers.size()>=96)continue;
      PartyMarker marker;
      marker.identity.address=item.live_address; marker.identity.slot_address=item.slot_address;
      if(!Read(item.live_address,&marker.identity.object,sizeof(lgui::Object)) || !Read(item.slot_address,&marker.identity.slot,sizeof(lgui::Slot))
          || marker.identity.object.index!=item.index || marker.identity.slot.serial!=item.serial || !ValidateIdentity(Read,marker.identity))continue;
      marker.portrait=group.targets.front(); marker.layout=slot.layout; marker.slot=slot.slot; marker.name=item.display_name;
      party_markers.push_back(std::move(marker));
    }
  }
  party_capture_enabled=!party_markers.empty();
}

void PartyTick(bool selected,DWORD thread,uint32_t scheduler,bool context) {
  if(!party_capture_enabled || !selected || !context || scheduler!=3 || thread!=probe::ack_thread) return;
  const auto now=GetTickCount64();
  if(now-party_last_sample<250)return;
  party_last_sample=now;
  for(size_t i=0;i<party_markers.size();++i) {
    auto& marker=party_markers[i]; PartySample sample;
    sample.valid=NamedEvidenceMatches(marker.portrait) && HudAncestryValid(marker.portrait) && ValidateIdentity(Read,marker.identity)
        && Read(marker.identity.address+ui_layout.active,&sample.active,1) && Read(marker.identity.address+wuwa::native::bindings.parent_active_offset,&sample.parent_active,1)
        && Read(marker.identity.address+ui_layout.alpha,&sample.alpha,4) && std::isfinite(sample.alpha) && sample.active<=1 && sample.parent_active<=1
        && ValidateIdentity(Read,marker.identity);
    marker.sample=sample;
    const bool ready=sample.valid && sample.active==1 && sample.parent_active==1 && sample.alpha>0;
    marker.ready_samples=ready?std::min(2u,marker.ready_samples+1):0;
  }
}
// Native UI hint, not a gameplay API. Never promote the shared player gauge to
// a party-wide reveal. Unknown/stale/ambiguous marker state is not readiness.
bool PartyIntroReady(const HudControl& group,uint64_t now) {
  if(group.paths.empty() || !group.paths.front().starts_with("@party:") || now-party_last_sample>500)return false;
  bool qte=false,selection_known=false,cooldown_known=false;
  for(const auto& marker:party_markers) {
    if(group.paths.front()!="@party:"+marker.layout+":"+std::to_string(marker.slot))continue;
    const auto& state=marker.sample;
    if(!state.valid)return false;
    const bool visible=state.active==1 && state.parent_active==1 && state.alpha>0;
    if(marker.name=="PnlChoose"){selection_known=true;if(visible)return false;}
    if(marker.name=="PnlCd"){cooldown_known=true;if(visible)return false;}
    if(marker.name=="NiaQTE" || marker.name=="NiaQTE01")qte|=visible && marker.ready_samples>=2;
  }
  return selection_known && cooldown_known && qte;
}
