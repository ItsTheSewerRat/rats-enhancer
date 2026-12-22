// SPDX-License-Identifier: MIT
// Discovery only reads memory on the worker. Setters and object validation stay
// on the observed tick; publication is serialized with that callback.
struct MappingWatch {
  uintptr_t address=0;
  std::array<uint8_t,16> expected{};
  size_t size=0;
  int32_t item_index=-1;
};
struct RuntimeDiscovery {
  lgui::Snapshot snapshot;
  std::vector<lgui::Range> executable,readable_data;
  wuwa::console::Binding console;
  uintptr_t game_thread=0;
  bool hud_valid=false;
  bool hierarchy_only=false,gameplay_only=false;
  LiveIdentity manager;
  wuwa::native::Bindings native;
  UiLayout layout;
  std::string error;
  wuwa::tick_binding::Binding tick;
  wuwa::canvas_binding::Binding canvas;
  uint64_t generation=0;
  std::vector<MappingWatch> watches;
};
std::future<RuntimeDiscovery> discovery;
std::optional<lgui::Snapshot> canvas_hierarchy_candidate;
uint64_t next_discovery_ms=0,next_gameplay_discovery_ms=0;
unsigned gameplay_retry_ms=250;
bool runtime_ready=false;
bool mapping_refresh_needed=false;
bool story_discovery_pending=false;
bool metadata_refresh_needed=false;
std::vector<MappingWatch> mapping_watches;
size_t mapping_watch_cursor=0;
void InitializeSettings();
void PumpRuntime() {
  wuwa::cpu_timing::Scope timing(wuwa::cpu_timing::Feature::Runtime);
  InitializeSettings();
  const auto now=GetTickCount64();
  if(discovery.valid() && discovery.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
    RuntimeDiscovery result;
    try {result=discovery.get();}catch(...) {result.error="Background UI discovery failed";}
    if(result.gameplay_only) {
      const std::lock_guard lock(probe::callback_mutex);
      const bool valid=RuntimeNeeded() && runtime_ready && result.error.empty() && result.snapshot.complete
          && result.manager.address==probe_identities[0].address && result.manager.slot.serial==probe_identities[0].slot.serial
          && ValidateIdentity(Read,result.manager) && result.snapshot.object_array==ui_snapshot.object_array
          && result.snapshot.name_pool==ui_snapshot.name_pool && ValidateNativeChain(Read,result.snapshot.render_combat.signal)
          && result.snapshot.local_players.size()==1 && ValidateNativeChain(Read,result.snapshot.local_players.front().chain)
          && result.native.combat_offset && result.native.combat_get && result.native.combat_set;
      if(valid) {
        // UI generations may advance during loading. Publish only the freshly
        // validated gameplay dependencies, never replace the current HUD plan.
        ui_snapshot.local_players=std::move(result.snapshot.local_players);
        ui_snapshot.render_combat=std::move(result.snapshot.render_combat);
        wuwa::native::bindings.combat_offset=result.native.combat_offset;
        wuwa::native::bindings.combat_get=result.native.combat_get;
        wuwa::native::bindings.combat_set=result.native.combat_set;
        ui_snapshot.camera_config.pawn_field=result.snapshot.camera_config.pawn_field;
        if(camera_config.asset.address && camera_config.asset.address==ui_snapshot.camera_config.asset.address
            && camera_config.pawn_field!=result.snapshot.camera_config.pawn_field) {
          camera_config.pawn_field=result.snapshot.camera_config.pawn_field;camera_config_pawn=0;camera_config_dirty=CameraConfigNeeded();
        }
        combat_binding_refresh_needed=false;combat_valid=false;combat_sample_ms=signal_sample_ms=0;
        gameplay_retry_ms=250;
      } else gameplay_retry_ms=std::min(5000u,gameplay_retry_ms*2);
      next_gameplay_discovery_ms=GetTickCount64()+gameplay_retry_ms;
    } else if(RuntimeNeeded() && result.generation!=mapping_generation && result.error.empty()) {
      // A synchronous canvas admission supersedes an older background snapshot.
      next_discovery_ms=0;
    } else if(RuntimeNeeded() && result.hierarchy_only && result.snapshot.complete && result.error.empty()) {
      const std::lock_guard lock(probe::callback_mutex);
      canvas_hierarchy_candidate=std::move(result.snapshot);
      canvas_publication_pending.store(true,std::memory_order_release);
    } else if(RuntimeNeeded() && result.error.empty() && result.snapshot.complete && result.snapshot.manager_ticks.size()==1) {
      {
        const std::lock_guard lock(probe::callback_mutex);
        if(result.game_thread)runtime_game_thread=result.game_thread;
        if(!graphics_console_checked){graphics_console=result.console;graphics_executable=result.executable;graphics_readable=result.readable_data;graphics_console_checked=true;}
        ui_snapshot=std::move(result.snapshot);BindCameraConfig(result.executable,result.readable_data);ui_layout=result.layout;wuwa::native::bindings=result.native;++mapping_generation;
        hud_runtime_valid=result.hud_valid;
        prepared_tick=result.tick;
        prepared_canvas=result.canvas;
        InvalidateCanvasAdmission();
        render_refresh_needed=false;metadata_refresh_needed=false;
        mapping_watches=std::move(result.watches);mapping_watch_cursor=0;mapping_refresh_needed=false;
        for(auto& group:hud_controls)group.binding_cache.clear();
      }
      const bool attached=StartProbe();
      {
        const std::lock_guard lock(probe::callback_mutex);
        runtime_ready=attached && probe::noop_state.load()!=4 && ValidateProbeObjects();

      }
    }
    if(!result.gameplay_only)next_discovery_ms=runtime_ready && result.error.empty() && result.snapshot.complete?0:GetTickCount64()+250;
  }
  bool need_discovery=false,gameplay_only=false;
  {
    const std::unique_lock lock(probe::callback_mutex,std::try_to_lock);
    if(!lock.owns_lock())return;
    if(!ui_enabled) {
      const bool needed=RuntimeNeeded();
      if(!needed && !runtime_ready && !probe::installed_slot && !wuwa::canvas_hook::installed)return;
      inheritance_pending=false;
      bool changed=false;
      for(auto& group:hud_controls) {
        changed|=group.requested;
        group.automatic.mode=0;
        group.automatic.transparency=0;
        RequestHud(&group,false);
      }
      if(changed)PublishHiddenTargets();
      if(!needed) {
        if(!HudBusy() && !WholeUiBusy()) {StopCanvas();probe::Stop();runtime_ready=false;}
        return;
      }
    }
    static uint64_t last_health_check=0;
    static uint64_t last_mapping_check=0;
    static uint64_t hierarchy_wait_started=0;
    const bool ui_work=UiBindingsNeeded();
    // These read-only health checks schedule discovery, not writes. Native
    // show/layout callbacks and every write keep their immediate validation.
    static bool native_hierarchy=false;
    const bool check_mapping=now-last_mapping_check>=50;
    if(check_mapping) {
      last_mapping_check=now;
      native_hierarchy=CanvasHandlesHierarchy();
      if(runtime_ready && !ValidateProbeObjects(ui_work)) {
        if(ValidateProbeObjects(false))mapping_refresh_needed=true;
        else {runtime_ready=false;next_discovery_ms=0;}
      }
    }
    if(now-last_health_check>=250) {
      last_health_check=now;
      if(runtime_ready && (probe::noop_state.load()==4
          || (last_selected_tick_ms && now>=last_selected_tick_ms && now-last_selected_tick_ms>2000))) {
        runtime_ready=false;next_discovery_ms=0;
      }
      if(runtime_ready && ui_work)for(const auto& group:hud_controls)for(const auto& target:group.targets)
        if(!ValidateIdentity(Read,target.identity) || !NamedEvidenceMatches(target)) {
          if(ValidateProbeObjects(false))mapping_refresh_needed=true;
          else {runtime_ready=false;next_discovery_ms=0;}
        }

    }
    // Incremental read-only checks detect late-created children and late-bound
    // icons even when the manager/root identities themselves have not changed.
    if(check_mapping && runtime_ready && ui_work && !discovery.valid() && !mapping_refresh_needed && !mapping_watches.empty()) {
      for(size_t i=0;i<std::min<size_t>(32,mapping_watches.size());++i) {
        const auto& watch=mapping_watches[mapping_watch_cursor++%mapping_watches.size()];
        std::array<uint8_t,16> current{};
        if(!Read(watch.address,current.data(),watch.size) || std::memcmp(current.data(),watch.expected.data(),watch.size)) {
          mapping_refresh_needed=true;next_discovery_ms=0;break;
        }
      }
    }
    if(render_refresh_needed){metadata_refresh_needed=true;render_refresh_needed=false;next_discovery_ms=0;}
    // Structural changes are already consumed synchronously before layout/show.
    // Avoid a second full object/metadata scan that races and replaces that plan.
    if(!mapping_refresh_needed)hierarchy_wait_started=0;
    else if(!hierarchy_wait_started)hierarchy_wait_started=now;
    const bool hierarchy_fallback=ui_work && mapping_refresh_needed
        && (story_discovery_pending || !native_hierarchy || now-hierarchy_wait_started>=500);
    gameplay_only=runtime_ready && !metadata_refresh_needed && combat_binding_refresh_needed && now>=next_gameplay_discovery_ms
        && ((camera_native_in_combat && CameraMotionNeeded()) || (ui_enabled && std::any_of(hud_controls.begin(),hud_controls.end(),
            [](const auto& group){return group.automatic.mode==2 && group.automatic.reveal_combat;})));
    need_discovery=gameplay_only || ((!runtime_ready || (hierarchy_fallback && !canvas_hierarchy_candidate) || metadata_refresh_needed) && now>=next_discovery_ms);
  }
  if(!need_discovery || discovery.valid())return;
  HMODULE pinned{};
  if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
      reinterpret_cast<LPCWSTR>(&PumpRuntime),&pinned)) {return;}

  // A valid future already prevents duplicate launches; no additional startup cooldown.
  wuwa::tick_binding::OwnedHook owned;
  {
    const std::lock_guard lock(probe::callback_mutex);
    owned={reinterpret_cast<uintptr_t>(probe::installed_slot),reinterpret_cast<uintptr_t>(probe::original),reinterpret_cast<uintptr_t>(&probe::Observe)};
  }
  uintptr_t hierarchy_root=0;
  LiveIdentity manager;
  std::vector<lgui::Setter> combat_methods;
  wuwa::native::Bindings combat_binding;
  uintptr_t combat_class=0;
  {
    const std::lock_guard lock(probe::callback_mutex);
    manager=probe_identities[0];
    if(gameplay_only) {
      for(const auto& method:ui_snapshot.setters)if(method.name=="GetCharacterInBattle" || method.name=="SetCharacterInBattle")combat_methods.push_back(method);
      combat_binding=wuwa::native::bindings;
      if(!ui_snapshot.render_combat.signal.objects.empty())combat_class=ui_snapshot.render_combat.signal.objects.back().object.type;
    } else if(runtime_ready && !metadata_refresh_needed)CanvasHandlesHierarchy(&hierarchy_root);
    // A temporarily absent screen root/HUD is not a lost engine binding. The
    // manager tick resolves its replacement; do not enumerate all UObjects on
    // every retry while loading or constructing that root.
    if(!gameplay_only && runtime_ready && !metadata_refresh_needed && hud_runtime_valid && camera_motion_binding.ui_roots && !hierarchy_root)return;
  }
  try { discovery=std::async(std::launch::async,[array_hint=ui_snapshot.object_array,pool_hint=ui_snapshot.name_pool,owned,generation=mapping_generation,console_checked=graphics_console_checked,game_thread=runtime_game_thread,hierarchy_root,gameplay_only,manager,combat_binding,combat_class,combat_methods=std::move(combat_methods)] {
    wuwa::cpu_timing::Scope timing(gameplay_only?wuwa::cpu_timing::Feature::GameplayBindings:hierarchy_root?wuwa::cpu_timing::Feature::BackgroundHierarchy:wuwa::cpu_timing::Feature::Discovery);
    SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
    RuntimeDiscovery result;result.generation=generation;
    if(hierarchy_root) {
      // A hierarchy retry must not rediscover unrelated UObjects, executable
      // contracts, camera metadata and console bindings. Publication still runs
      // at native canvas admission, with fresh lifetime/container validation.
      result.hierarchy_only=true;
      result.snapshot=lgui::Inspector(Read).CaptureHierarchy(array_hint,pool_hint,hierarchy_root);
      return result;
    }
    uintptr_t base=0;std::vector<lgui::Range> ranges,executable,readable_data;
    result.error=ValidateImage(&base,&ranges,&executable,&readable_data);
    result.executable=executable;result.readable_data=readable_data;
    lgui::Inspector inspector(Read);
    if(result.error.empty())result.snapshot=inspector.Capture(ranges,array_hint,pool_hint,gameplay_only);
    if(gameplay_only) {
      result.gameplay_only=true;result.manager=manager;
      result.snapshot.setters=combat_methods;
      if(result.snapshot.complete && combat_binding.combat_offset && combat_binding.combat_get && combat_binding.combat_set
          && result.snapshot.render_combat.signal.objects.back().object.type==combat_class)result.native=combat_binding;
      else if(result.snapshot.complete)wuwa::native::Resolve(Read,executable,result.snapshot,&result.native,true);
      if(result.snapshot.complete && result.native.combat_offset)
        result.snapshot.render_combat.signal.field=result.snapshot.render_combat.subsystem+result.native.combat_offset;
      else result.snapshot.complete=false;
      return result;
    }
    if(result.snapshot.complete && !game_thread) {
      for(const auto& method:result.snapshot.setters)if(method.name=="SetDitherEffect" && method.owner_name=="CharRenderingComponent_C"
          && method.package_name=="/Game/Aki/TypeScript/Game/Render/Character/Manager/CharRenderingComponent") {
        const auto field=wuwa::camera::DispatchThread(Read,executable,readable_data,method.native_thunk);
        if(result.game_thread && result.game_thread!=field){result.game_thread=0;break;}
        result.game_thread=field;
      }
    }
    if(result.snapshot.complete && !console_checked)result.console=wuwa::console::Resolve(Read,readable_data,executable,result.snapshot);
    if(result.snapshot.complete)result.hud_valid=wuwa::native::Resolve(wuwa::visibility_hook::BindingRead,executable,result.snapshot,&result.native)
        && ResolveUiLayout(result.snapshot,&result.layout);
    if(result.snapshot.complete && !game_thread && !result.game_thread)result.error="Native game thread unavailable";
    if(result.snapshot.complete && result.error.empty()) {
      if(result.snapshot.render_combat.candidates==1)
        result.snapshot.render_combat.signal.field=result.snapshot.render_combat.subsystem+result.native.combat_offset;
      if(result.hud_valid)for(auto index:wuwa::hud_frontier::ConstructionItems(result.snapshot)) {
        const auto* item=result.snapshot.FindItem(index);
        MappingWatch children;children.item_index=item->index;children.address=item->live_address+result.layout.children;children.size=sizeof(lgui::Array);
        std::memcpy(children.expected.data(),&item->children_descriptor,children.size);result.watches.push_back(children);
      }
      if(result.hud_valid)for(const auto& item:result.snapshot.items) {
        const auto path=result.snapshot.ItemPath(item);
        if(!path.starts_with("ScreenSpaceUIRoot/LayerItem/PC_UiView_Fight_Prefab")
            && !path.starts_with("ScreenSpaceUIRoot/HudLayer/BattleViewUnitNode")
            && !path.starts_with(kStoryHudRoot))continue;
        if(item.class_name=="UIItem" && path.starts_with("ScreenSpaceUIRoot/HudLayer/BattleViewUnitNode/")) {
          MappingWatch children;children.item_index=item.index;children.address=item.live_address+result.layout.children;children.size=sizeof(lgui::Array);
          std::memcpy(children.expected.data(),&item.children_descriptor,children.size);result.watches.push_back(children);
        }
        const bool action_icon=path.find("/PnlSkill")!=std::string::npos
            && (item.display_name=="SprSkillIcon" || item.display_name=="TexSkillIcon");
        if((path.find("/PnlTop/")!=std::string::npos && item.display_name=="SprEnterIcon") || action_icon) {
          for(const std::string field:{"UISpriteBase.sprite","UITextureBase.texture"})
            if(item.evidence.contains(field+".field_address") && item.evidence.contains(field+".object_address")) {
              MappingWatch asset;asset.item_index=item.index;asset.address=std::stoull(item.evidence.at(field+".field_address"));asset.size=sizeof(uintptr_t);
              const auto value=static_cast<uintptr_t>(std::stoull(item.evidence.at(field+".object_address")));
              if(asset.address>=item.live_address && asset.address-item.live_address<0x10000) {
                std::memcpy(asset.expected.data(),&value,asset.size);result.watches.push_back(asset);
              }
            }
          // Activation is handled on the native tick/canvas boundary; it does
          // not invalidate action identity or justify a global object scan.
        }
      }
      // Pawn replacement is handled by camera/managed readers, not HUD topology.
      // Only the world/local-player ownership links require discovery watches.
      for(const auto& link:result.snapshot.render_combat.signal.links) {
        MappingWatch watch;watch.address=link.field;watch.size=sizeof(uintptr_t);
        std::memcpy(watch.expected.data(),&link.value,watch.size);result.watches.push_back(watch);
      }
      if(result.snapshot.manager_ticks.size()!=1
          || !wuwa::tick_binding::Resolve(Read,executable,result.snapshot.manager_ticks.front(),result.snapshot.object_array,owned,&result.tick))result.error="Waiting for a validated manager dispatch chain";
      if(result.error.empty()) {
        const auto& tick=result.snapshot.manager_ticks.front();
        lgui::NativeObject manager;std::map<std::string,lgui::Property> fields;
        int32_t size=0;
        if(!inspector.DescribeNative(tick.actor_address,"LGUIManagerActor","/Script/LGUI",&manager,&fields)
            || !Read(manager.object.type+0x60,&size,sizeof(size)) || size<48 || size>4096)
          result.hud_valid=false;
        else {
          std::vector<uint8_t> bytes(size);unsigned matches=0;
          if(Read(manager.address,bytes.data(),bytes.size()))for(size_t offset=48;offset+result.tick.owner_offset+8<=bytes.size();offset+=8) {
            uintptr_t vtable=0,owner=0,entry=0;
            std::memcpy(&vtable,bytes.data()+offset,8);std::memcpy(&owner,bytes.data()+offset+result.tick.owner_offset,8);
            if(owner!=manager.address || !lgui::Pointer(vtable) || !Read(vtable+8,&entry,8))continue;
            wuwa::canvas_binding::Binding candidate;
            if(result.hud_valid && wuwa::canvas_binding::Resolve(wuwa::canvas_hook::BindingRead,executable,result.tick.manager_update,entry,result.tick.owner_offset,result.snapshot.object_array,result.layout.children,result.layout.active,result.native.parent_active_offset,&candidate)) {
              result.canvas=candidate;++matches;
            }
          }
          if(matches!=1){result.canvas={};result.hud_valid=false;}
        }
      }
    }
    return result;
  }); } catch(...) {next_discovery_ms=now+500;}
}
