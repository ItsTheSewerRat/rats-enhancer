// SPDX-License-Identifier: MIT
// The canvas wrapper runs before its dirty bit is consumed and before the shared
// transform/opacity traversal. Always forward the original native function.
uintptr_t admitted_root=0;
int32_t admitted_root_serial=0;
LiveIdentity rejected_canvas_root{};
LiveIdentity canvas_screen_root{};
std::atomic<uintptr_t> canvas_screen_address=0;
bool canvas_install_attempted=false;
unsigned canvas_install_attempts=0;
uint64_t canvas_install_retry=0;
std::atomic<const char*> ui_hook_status{"Waiting for UI"};
struct CanvasChildren { uintptr_t field=0;int32_t item_index=-1;lgui::Array descriptor{};std::vector<uintptr_t> children; };
std::vector<CanvasChildren> canvas_children;
bool CanvasHandlesHierarchy(uintptr_t* root) {
  if(!canvas_install_attempted || !canvas_screen_root.address || !ValidateIdentity(Read,canvas_screen_root))return false;
  if(root)*root=canvas_screen_root.address;
  return true;
}
void InvalidateCanvasAdmission() {admitted_root=0;rejected_canvas_root={};canvas_screen_root={};canvas_screen_address.store(0);canvas_root_pending=true;canvas_children.clear();canvas_hierarchy_candidate.reset();canvas_publication_pending.store(false);skill_hierarchy_pending=false;story_discovery_pending=false;}
void StopCanvas() {
  wuwa::visibility_hook::Stop();
  if(wuwa::canvas_hook::Remove(CanvasUpdate)) {
    canvas_install_attempted=false;canvas_install_attempts=0;canvas_install_retry=0;
    ui_hook_status.store("Waiting for UI");InvalidateCanvasAdmission();
  }
}

void InstallCanvasOnTick() {
  if(canvas_install_attempted || !alpha_context_matched.load() || !hud_runtime_valid || !ui_enabled || !prepared_canvas.canvas_update
      || probe::noop_state.load()!=3 || GetCurrentThreadId()!=probe::ack_thread || probe::ack_named_thread!=3)return;
  if(canvas_install_attempts>=8 || GetTickCount64()<canvas_install_retry)return;
  ++canvas_install_attempts;canvas_install_retry=GetTickCount64()+1000;
  wuwa::visibility_hook::enforce=EnforceNativeHide;
  wuwa::visibility_hook::prepare=PrepareNativeHide;
  const bool setters=wuwa::visibility_hook::Install(wuwa::native::bindings.activation,wuwa::native::bindings.alpha,
      wuwa::native::bindings.activation_entry,wuwa::native::bindings.alpha_entry);
  PublishHiddenTargets();
  const bool layout=wuwa::canvas_hook::Install(prepared_canvas.canvas_update,CanvasUpdate,prepared_canvas.entry_bytes);
  canvas_install_attempted=setters && layout;
  ui_hook_status.store(canvas_install_attempted?"Applied":canvas_install_attempts<8?"Retrying installation":
      !setters?"Unavailable: activation / opacity hooks":"Unavailable: layout hook");
}

#include "story_admission.inl"

bool CanvasAdmission(void* canvas) {
  // A ready worker result must not depend on another root layout callback.
  // Null denotes publication from the existing manager tick, never discovery.
  const bool publication_only=canvas==nullptr;
  const bool worker_result=canvas_hierarchy_candidate.has_value();
  if(publication_only && !canvas_hierarchy_candidate)return false;
  if(!hud_runtime_valid)return false;
  if(!ui_enabled || !alpha_context_matched.load() || probe::noop_state.load()!=3
      || GetCurrentThreadId()!=probe::ack_thread || probe::ack_named_thread!=3
      || probe::mixed_os_threads.load() || probe::mixed_named_threads.load()
      || !ValidateIdentity(Read,probe_identities[0]) || !camera_motion_binding.ui_roots)return false;
  // This native wrapper also updates other UI roots. Resolve the screen root
  // once per manager tick and do not repeat screen-UI work for those canvases.
  if(canvas_root_pending) {
    std::array<uintptr_t,2> roots{};
    camera_motion_binding.ui_roots(&roots[0],&roots[1]);
    canvas_screen_root={};
    if(roots[0])ResolveLiveIdentity(Read,ui_snapshot.object_array,roots[0],&canvas_screen_root);
    canvas_screen_address.store(canvas_screen_root.address);
    canvas_root_pending=false;
  }
  if(publication_only)canvas=reinterpret_cast<void*>(canvas_screen_root.address);
  if(reinterpret_cast<uintptr_t>(canvas)!=canvas_screen_root.address) {
    // Deferred native layout also invokes this wrapper on individual UIItems.
    // Enforce only cached hidden descendants before that subtree is consumed;
    // never run discovery or managed readers for every animated component.
    const auto layouts=wuwa::visibility_hook::layout_targets.load();
    if(layouts && std::binary_search(layouts->begin(),layouts->end(),reinterpret_cast<uintptr_t>(canvas)))
      HudTick(true,GetCurrentThreadId(),3,true,reinterpret_cast<uintptr_t>(canvas));
    return false;
  }
  // Tick publication does not call a setter or the layout wrapper on the root.
  // Validate its metadata below; each target keeps its own write validation.
  if(!UiBindingsNeeded() || !ValidateIdentity(Read,canvas_screen_root)
      || (!publication_only && !ActivationMatches(canvas_screen_root)))return false;
  // Existing validated targets must not wait for a partially constructed view
  // to produce a complete hierarchy. Enforce them even if discovery below exits.
  AutoVisibilityTick(true,GetCurrentThreadId(),3,true);
  HudTick(true,GetCurrentThreadId(),3,true);
  const uint32_t dirty_offset=prepared_canvas.dirty_offset;uint8_t dirty=0;
  if(!publication_only && !Read(reinterpret_cast<uintptr_t>(canvas)+dirty_offset,&dirty,1))return false;
  // Native UI construction runs after our regular tick too. Refresh the bounded
  // semantic bindings at draw admission, not from the previous 100 ms sample.
  // Other canvases reuse the sample until the next game tick or hierarchy change.
  const bool inspect_hierarchy=canvas_bindings_pending;
  bool rebound=false;
  if(canvas_bindings_pending) {
    SkillBindingsTick();
    canvas_bindings_pending=false;
  }
  // Alpha/activation changes need enforcement even without a layout-dirty bit.
  // Keep the clean path cheap: no hierarchy traversal or managed lookup here.
  if(!(dirty&8) && !inspect_hierarchy && admitted_root && !mapping_refresh_needed && !skill_hierarchy_pending && !inheritance_pending && !canvas_hierarchy_candidate) {
    return true;
  }
  {
    const auto& root=canvas_screen_root;
    // An incompatible reflected type cannot become compatible by retrying for
    // every canvas. Retry after root replacement or fresh metadata publication.
    if(rejected_canvas_root.address==root.address && rejected_canvas_root.slot.serial==root.slot.serial
        && rejected_canvas_root.object.type==root.object.type)return false;
    bool changed=admitted_root!=root.address || admitted_root_serial!=root.slot.serial;
    std::set<int32_t> refreshed;
    const auto* cached_root=ui_snapshot.FindAddress(root.address);
    bool reusable=cached_root && cached_root->serial==root.slot.serial && cached_root->display_name=="ScreenSpaceUIRoot";
    // Semantic/identity invalidation is local too. Never turn a missing prompt
    // into a synchronous full-screen traversal on each native SetActive call.
    if(mapping_refresh_needed)for(const auto& group:hud_controls)for(const auto& target:group.binding_cache)
      if(!ValidateIdentity(Read,target.identity) || !NamedEvidenceMatches(target))refreshed.insert(target.identity.object.index);
    if(probe_identities[1].address && !ValidateIdentity(Read,probe_identities[1]))refreshed.insert(probe_identities[1].object.index);
    // These descriptors cover mapped controls and their ancestors, not transient
    // damage-number/text descendants. Check before drawing, without a timer.
    for(const auto& watch:mapping_watches) {
      std::array<uint8_t,16> current{};
      if(!Read(watch.address,current.data(),watch.size) || std::memcmp(current.data(),watch.expected.data(),watch.size)) {
        changed=true;
        if(watch.item_index>=0)refreshed.insert(watch.item_index);else reusable=false;
      }
    }
    // A container can replace a child in-place without changing its TArray header.
    static std::vector<uintptr_t> children;
    for(const auto& watch:canvas_children) {
      lgui::Array descriptor{};children.resize(watch.children.size());
      if(!Read(watch.field,&descriptor,sizeof(descriptor)) || std::memcmp(&descriptor,&watch.descriptor,sizeof(descriptor))
          || !Read(descriptor.data,children.data(),children.size()*sizeof(uintptr_t)) || children!=watch.children) {
        changed=true;refreshed.insert(watch.item_index);
      }
    }
    changed|=!refreshed.empty() || canvas_hierarchy_candidate.has_value();
    if(skill_hierarchy_pending && !changed)mapping_refresh_needed=true;
    const bool local_story=reusable && StoryFrontierChanged(refreshed);
    const bool async_story=reusable && ui_layout.parent && (local_story || story_discovery_pending);
    if(changed && (async_story || publication_only)) {
      // Direct registration remains before rendering. The expensive topology
      // capture belongs to the existing worker, never the dialogue show frame.
      mapping_refresh_needed=true;
      if(async_story) {
        UiAncestry screen;
        if(ResolveUiAncestry(Read,ui_snapshot.object_array,root.address,root,&screen))AdmitStoryBranch(screen);
        story_discovery_pending=true;
        AutoVisibilityTick(true,GetCurrentThreadId(),3,true);
        HudTick(true,GetCurrentThreadId(),3,true);
      }
      if(!canvas_hierarchy_candidate)return true;
    }
    if(changed) {
      lgui::Snapshot hierarchy;
      bool story_only=story_discovery_pending && (local_story || refreshed.empty());
      {
      wuwa::cpu_timing::Scope capture_timing(wuwa::cpu_timing::Feature::Hierarchy);
      if(canvas_hierarchy_candidate) {
        auto& candidate=*canvas_hierarchy_candidate;
        bool valid=candidate.complete && !candidate.items.empty() && candidate.items.front().live_address==root.address
            && candidate.items.front().serial==root.slot.serial && candidate.object_array==ui_snapshot.object_array
            && candidate.name_pool==ui_snapshot.name_pool;
        UiLayout layout{};
        valid=valid && ResolveUiLayout(candidate,&layout) && layout.alpha==ui_layout.alpha
            && layout.active==ui_layout.active && layout.children==ui_layout.children
            && layout.parent==ui_layout.parent && layout.item_class==ui_layout.item_class;
        std::vector<uintptr_t> pointers;
        // The worker captured a topology cache, not a write authorization.
        // Validate the construction frontier here; BindHud and every native
        // hide validate their full live ancestry. Reading every decorative leaf
        // here would move the worker's screen-wide traversal back onto the frame.
        if(valid)for(const auto index:wuwa::hud_frontier::ConstructionItems(candidate)) {
          const auto& item=*candidate.FindItem(index);
          lgui::Slot slot{};lgui::Array children{};
          if(!Read(item.slot_address,&slot,sizeof(slot)) || slot.object!=item.live_address || slot.serial!=item.serial
              || (slot.flags&((1u<<28)|(1u<<29))) || !Read(item.live_address+ui_layout.children,&children,sizeof(children))
              || std::memcmp(&children,&item.children_descriptor,sizeof(children))) {valid=false;break;}
          pointers.resize(item.children.size());
          if(pointers.size()!=static_cast<size_t>(children.count) || !Read(children.data,pointers.data(),pointers.size()*sizeof(uintptr_t))) {valid=false;break;}
          for(size_t i=0;i<pointers.size();++i) {
            const auto* child=candidate.FindItem(item.children[i]);
            if(!child || child->live_address!=pointers[i]){valid=false;break;}
          }
          if(!valid)break;
        }
        if(valid){hierarchy=std::move(candidate);reusable=false;}
        canvas_hierarchy_candidate.reset();
        canvas_publication_pending.store(false,std::memory_order_release);
      }
      // Async construction can invalidate a worker snapshot. Retain the direct
      // guards and retry off-thread; never fall back to a blocking capture here.
      if((async_story || worker_result) && !hierarchy.complete) {mapping_refresh_needed=true;return false;}
      if(!hierarchy.complete)hierarchy=lgui::Inspector(Read).CaptureHierarchy(ui_snapshot.object_array,ui_snapshot.name_pool,root.address,
          reusable?&ui_snapshot:nullptr,&refreshed);
      }
      if(hierarchy.hierarchy_type_rejected) {
        rejected_canvas_root=root;
        return false;
      }
      if(!hierarchy.complete || hierarchy.items.empty() || hierarchy.items.front().display_name!="ScreenSpaceUIRoot") {
        mapping_refresh_needed=true;
        return false;
      }
      story_only|=reusable && wuwa::hud_frontier::StoryOnlyRefresh(ui_snapshot,hierarchy,refreshed);
      LiveIdentity next_fight{};
      for(const auto& item:hierarchy.items)if(item.class_name=="UIItem" && item.display_name=="PC_UiView_Fight_Prefab") {
        uint8_t active=0;
        if(!Read(item.live_address+ui_layout.active,&active,1) || active>1)return false;
        if(!active)continue;
        if(next_fight.address){return false;}
        next_fight.address=item.live_address;next_fight.slot_address=item.slot_address;
        if(!Read(item.live_address,&next_fight.object,sizeof(lgui::Object))
            || !Read(item.slot_address,&next_fight.slot,sizeof(lgui::Slot)) || next_fight.slot.serial!=item.serial
            || !ValidateIdentity(Read,next_fight))return false;
      }
      // Preserve independently validated native/manager/combat metadata. Only
      // the HUD hierarchy is replaced on this synchronous path.
      ui_snapshot.items=std::move(hierarchy.items);ui_snapshot.item_lookup=std::move(hierarchy.item_lookup);
      ui_snapshot.path_lookup=std::move(hierarchy.path_lookup);ui_snapshot.sprite_lookup=std::move(hierarchy.sprite_lookup);
      ui_snapshot.item_paths=std::move(hierarchy.item_paths);ui_snapshot.address_lookup=std::move(hierarchy.address_lookup);
      ui_snapshot.paths_indexed=hierarchy.paths_indexed;
      // Resolve newly attached controller/story roots against this hierarchy
      // before building the hide plan for their first visible frame.
      SkillBindingsTick();
      skill_hierarchy_pending=std::any_of(skill_actions.begin(),skill_actions.end(),[&](const auto& entry){return !ui_snapshot.FindAddress(entry.root);});
      RefreshGraphicsForWorld(next_fight.address,next_fight.slot.serial);
      probe_identities[1]=next_fight;
      for(auto& group:hud_controls) {
        const bool refresh_binding=(story_only && HudMenuGroup(group)>=8) || (!story_only && (!reusable || refreshed.empty()
            || std::any_of(group.binding_cache.begin(),group.binding_cache.end(),[&](const auto& target){
              return !ValidateIdentity(Read,target.identity) || std::any_of(target.ancestry.begin(),target.ancestry.end(),[&](const auto& ancestor){return refreshed.contains(ancestor.object.index);});
            })));
        if(refresh_binding)group.binding_cache.clear();
      }
      ++mapping_generation;
      // A story-only refresh cannot change combat, party or notification
      // ownership. Retain those observers and their reveal history.
      if(!story_only) {
        ConfigurePartyCapture();ConfigureSignalCapture();ConfigureNotificationCapture();
      }
      if(story_only)QueueStoryInheritance();else QueueInheritance();
      ApplyInheritancePlan();
      rebound=true;
      admitted_root=root.address;admitted_root_serial=root.slot.serial;
      mapping_refresh_needed=skill_hierarchy_pending;story_discovery_pending=false;
      // Old descriptors belong to the replaced hierarchy. Asset changes still
      // receive target identity checks; no stale global-discovery watch survives.
      mapping_watches.clear();mapping_watch_cursor=0;canvas_children.clear();
      std::set<uintptr_t> watched;
      const auto watch_item=[&](const lgui::Item& item) {
        if(!watched.insert(item.live_address+ui_layout.children).second)return;
        MappingWatch watch;watch.item_index=item.index;watch.address=item.live_address+ui_layout.children;watch.size=sizeof(lgui::Array);
        std::memcpy(watch.expected.data(),&item.children_descriptor,watch.size);mapping_watches.push_back(watch);
        CanvasChildren container;container.item_index=item.index;container.field=watch.address;container.descriptor=item.children_descriptor;
        // Watch the raw container so in-place child replacement is detected.
        for(auto index:item.children)if(const auto* child=ui_snapshot.FindItem(index))container.children.push_back(child->live_address);
        if(container.children.size()==static_cast<size_t>(item.children_descriptor.count))canvas_children.push_back(std::move(container));
        MappingWatch serial;serial.item_index=item.index;serial.address=item.slot_address+offsetof(lgui::Slot,serial);serial.size=sizeof(item.serial);
        std::memcpy(serial.expected.data(),&item.serial,serial.size);mapping_watches.push_back(serial);
        // Names can be assigned after attachment without replacing the child.
        if(const auto field=ui_snapshot.properties.find("displayName");field!=ui_snapshot.properties.end()) {
          MappingWatch name;name.item_index=item.index;name.address=item.live_address+field->second.offset;name.size=sizeof(lgui::Array);
          std::memcpy(name.expected.data(),&item.display_descriptor,name.size);mapping_watches.push_back(name);
        }
      };
      // Watch construction sites independently from the set of mapped controls.
      for(auto index:wuwa::hud_frontier::ConstructionItems(ui_snapshot))watch_item(*ui_snapshot.FindItem(index));
      for(const auto& group:hud_controls)for(const auto& target:group.targets) {
        for(const auto& ancestor:target.ancestry) {
          if(group.label=="Damage numbers" && ancestor.address==target.identity.address)continue;
          if(const auto* item=ui_snapshot.FindItem(ancestor.object.index))watch_item(*item);
        }
        if(group.label!="Damage numbers")if(const auto* item=ui_snapshot.FindItem(target.identity.object.index))watch_item(*item);
        if(target.icon_field && watched.insert(target.icon_field).second) {
          MappingWatch watch;watch.item_index=target.icon_identity.object.index;watch.address=target.icon_field;watch.size=sizeof(uintptr_t);
          std::memcpy(watch.expected.data(),&target.icon_asset,watch.size);mapping_watches.push_back(watch);
        }
      }
      runtime_ready=true;

    }
  }
  if(inheritance_pending){ApplyInheritancePlan();rebound=true;}
  if(rebound) {
    AutoVisibilityTick(true,GetCurrentThreadId(),3,true);
    HudTick(true,GetCurrentThreadId(),3,true);
  }
  return true;
}

// The setter forwards only after this local ownership check. Hierarchy discovery
// is requested separately and cannot run inside the game's show/alpha call.
void BindPromptBeforeShow(uintptr_t address) {
  wuwa::cpu_timing::Scope timing(wuwa::cpu_timing::Feature::Spawn);
  if(!wuwa::visibility_hook::discover_prompts.load() || !ui_layout.parent)return;
  UiAncestry branch;
  if(!ResolveUiAncestry(Read,ui_snapshot.object_array,address,canvas_screen_root,&branch)
      || !branch.path.starts_with(kStoryHudRoot))return;
  if(AdmitStoryBranch(branch)) {
    mapping_refresh_needed=true;story_discovery_pending=true;
  }
}

void CanvasUpdate(void* canvas) {
  wuwa::cpu_timing::Scope timing(wuwa::cpu_timing::Feature::Layout);
  static thread_local bool inside=false;
  const auto root=canvas_screen_address.load();
  const auto layouts=wuwa::visibility_hook::layout_targets.load();
  const auto address=reinterpret_cast<uintptr_t>(canvas);
  if(!inside && !probe::executing_action && !wuwa::visibility_hook::inside
      && (canvas_root_pending.load() || !root || root==address || (layouts && std::binary_search(layouts->begin(),layouts->end(),address)))) {
    inside=true;
    try {
      // Do not skip admission because the overlay briefly owns the settings lock.
      wuwa::cpu_timing::Scope lock_timing(wuwa::cpu_timing::Feature::UiLocks);
      const std::lock_guard snapshot_lock(snapshot_mutex);
      const std::lock_guard command_lock(probe::callback_mutex);
      lock_timing.Finish();
      CanvasAdmission(canvas);
    } catch(...) { /* Forward unchanged if a bounded allocation fails. */ }
    inside=false;
  }
  timing.Finish();
  wuwa::canvas_hook::original(canvas);
}
