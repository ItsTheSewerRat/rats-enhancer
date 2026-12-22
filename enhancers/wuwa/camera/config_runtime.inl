// SPDX-License-Identifier: MIT
// Cached reflected asset parameters, applied only on changes on the game thread.
bool camera_enabled=true;
bool camera_config_enabled=false,camera_config_dirty=false,camera_config_owned=false,camera_config_failed=false;
bool camera_native_in_combat=false,camera_combat_suspended=false;
bool camera_yield_scripted=false,camera_asset_suspended=false;
alignas(4) LONG camera_takeover=0;
float camera_near=0.75f,camera_far=6.f,camera_near_height=0.f,camera_far_height=0.f;
lgui::CameraConfigBinding camera_config;
lgui::Setter camera_reload;
uintptr_t camera_config_event=0,camera_config_thread=0;
size_t camera_config_event_slot=0;
uintptr_t camera_config_pawn=0;
std::array<float,6> camera_config_original{},camera_config_written{};
bool CameraConfigNeeded(){return (camera_enabled && camera_config_enabled) || camera_config_owned;}

void BindCameraConfig(const std::vector<lgui::Range>& executable,const std::vector<lgui::Range>& data) {
  if(camera_config_owned) {
    // Preserve the original values, but adopt a fresh local-controller link.
    const auto& fresh=ui_snapshot.camera_config;
    if(fresh.asset.address==camera_config.asset.address && fresh.map_field==camera_config.map_field
        && fresh.entries.data==camera_config.entries.data && fresh.values==camera_config.values && fresh.pawn_field) {
      if(fresh.pawn_field!=camera_config.pawn_field){camera_config.pawn_field=fresh.pawn_field;camera_config_pawn=0;camera_config_dirty=CameraConfigNeeded();}
    }
    return;
  }
  camera_config_event=0;camera_config_failed=false;
  camera_config=ui_snapshot.camera_config;
  if(!camera_config.asset.address || !camera_config.library.address)return;
  const lgui::Setter* method=nullptr;
  for(const auto& candidate:ui_snapshot.setters)if(candidate.name=="ReloadCameraConfig"
      && candidate.owner_name=="CameraBlueprintFunctionLibrary_C"
      && candidate.package_name=="/Game/Aki/TypeScript/Game/Camera/CameraBlueprintFunctionLibrary") {
    if(method)return;method=&candidate;
  }
  if(!method || method->parameters.size()!=1 || (method->flags&0x2400)!=0x2400)return;
  const auto context=method->parameters.find("__WorldContext");
  if(context==method->parameters.end() || context->second.type!="ObjectProperty" || context->second.offset!=0 || context->second.size!=8)return;
  lgui::Object function{};
  if(!Read(method->address,&function,sizeof(function)) || function.outer!=camera_config.library.object.type)return;
  camera_config_thread=wuwa::camera::DispatchThread(Read,executable,data,method->native_thunk);
  if(!camera_config_thread)return;
  uintptr_t event=0;size_t slot=0;
  for(size_t i=0;i<80;++i) {
    uintptr_t candidate=0;if(!Read(camera_config.library.object.vtable+i*8,&candidate,8))return;
    if(wuwa::camera::Event(Read,executable,candidate,ui_snapshot.object_array)) {
      if(event)return;event=candidate;slot=i*8;
    }
  }
  if(!event)return;
  for(size_t i=0;i<6;++i)if(!Read(camera_config.values[i],&camera_config_original[i],4) || !std::isfinite(camera_config_original[i]))return;
  camera_reload=*method;camera_config_event=event;camera_config_event_slot=slot;
  camera_config_dirty=CameraConfigNeeded();
}

void CameraConfigTick() {
  wuwa::cpu_timing::Scope timing(wuwa::cpu_timing::Feature::Camera);
  const bool apply=camera_enabled && camera_config_enabled && !camera_asset_suspended;
  if(!apply && !camera_config_owned){camera_config_dirty=false;return;}
  if(camera_config_failed || !camera_config_event)return;
  DWORD thread=0;
  if(!Read(camera_config_thread,&thread,4) || thread!=GetCurrentThreadId() || ui_snapshot.local_players.size()!=1)return;
  if(apply && camera_config.pawn_field) {
    uintptr_t pawn=0;
    if(!Read(camera_config.pawn_field,&pawn,8) || !pawn)return;
    if(pawn!=camera_config_pawn){camera_config_pawn=pawn;camera_config_dirty=true;}
  }
  if(!camera_config_dirty)return;
  const auto& local=ui_snapshot.local_players.front();if(local.chain.objects.empty())return;
  const auto& controller=local.chain.objects.front();
  const auto identity=[](const lgui::NativeObject& object){return ValidateIdentity(Read,{object.address,object.slot_address,object.object,object.slot});};
  lgui::Object function{},library{};lgui::Slot method_slot{},library_slot{};uintptr_t event=0,native=0;lgui::Array entries{};
  bool valid=identity(camera_config.asset) && identity(controller)
      && Read(camera_config.library.address,&library,sizeof(library)) && library.index==camera_config.library.object.index
      && library.type==camera_config.library.object.type && library.vtable==camera_config.library.object.vtable
      && library.outer==camera_config.library.object.outer && (library.flags&0x10) && !(library.flags&(0x8000|0x10000))
      && Read(camera_config.library.slot_address,&library_slot,sizeof(library_slot)) && library_slot.object==camera_config.library.address
      && !(library_slot.flags&0x70000000) && (!camera_config.library.slot.serial || camera_config.library.slot.serial==library_slot.serial)
      && Read(camera_reload.address,&function,sizeof(function)) && function.index==camera_reload.index
      && function.outer==camera_config.library.object.type && !(function.flags&(0x8000|0x10000))
      && Read(camera_reload.slot_address,&method_slot,sizeof(method_slot)) && method_slot.object==camera_reload.address
      && !(method_slot.flags&0x70000000) && (!camera_reload.serial || camera_reload.serial==method_slot.serial)
      && Read(camera_reload.address+0xe0,&native,8) && native==camera_reload.native_thunk
      && Read(camera_config.library.object.vtable+camera_config_event_slot,&event,8) && event==camera_config_event
      && Read(camera_config.map_field,&entries,sizeof(entries)) && std::memcmp(&entries,&camera_config.entries,sizeof(entries))==0;
  const std::array<float,6> desired=apply
      ?std::array<float,6>{camera_near*100,camera_far*100,camera_near*100,camera_far*100,camera_near_height*100,camera_far_height*100}
      :camera_config_original;
  valid=valid && std::all_of(desired.begin(),desired.end(),[](float v){return std::isfinite(v);})
      && desired[0]>0 && desired[1]>desired[0] && desired[1]<=3000;
  for(size_t i=0;valid && i<6;++i) {
    float current=0;uint8_t key=0;MEMORY_BASIC_INFORMATION region{};
    valid=Read(camera_config.values[i],&current,4) && current==(camera_config_owned?camera_config_written[i]:camera_config_original[i])
        && Read(camera_config.values[i]-4,&key,1) && key==camera_config.keys[i]
        && VirtualQuery(reinterpret_cast<void*>(camera_config.values[i]),&region,sizeof(region))
        && region.State==MEM_COMMIT && region.Protect==PAGE_READWRITE
        && camera_config.values[i]+4<=reinterpret_cast<uintptr_t>(region.BaseAddress)+region.RegionSize;
  }
  if(!valid){camera_config_failed=true;return;}
  for(size_t i=0;i<6;++i)std::memcpy(reinterpret_cast<void*>(camera_config.values[i]),&desired[i],4);
  uintptr_t context=controller.address;
  reinterpret_cast<void(*)(void*,void*,void*)>(event)(reinterpret_cast<void*>(camera_config.library.address),
      reinterpret_cast<void*>(camera_reload.address),&context);
  camera_config_written=desired;camera_config_owned=apply;camera_config_dirty=false;
}
