// SPDX-License-Identifier: MIT
// Called only under callback_mutex on the acknowledged manager thread.
struct WholeUiRootState {LiveIdentity identity;bool original;};
std::unordered_map<uintptr_t,WholeUiRootState> whole_ui_roots;
bool WholeUiBusy() {return !whole_ui_roots.empty();}

bool WholeUiContext() {
  return alpha_context_matched.load() && probe::noop_state.load()==3
      && GetCurrentThreadId()==probe::ack_thread && probe::ack_named_thread==3
      && !probe::mixed_os_threads.load() && !probe::mixed_named_threads.load();
}

// Both UiLayer root setters use this native activation operation.
bool SetWholeUiRootActive(const LiveIdentity& identity,bool active) {
  uint8_t current=0;
  if(!ui_layout.active || !ActivationMatches(identity)
      || !Read(identity.address+ui_layout.active,&current,1) || current>1)return false;
  if(static_cast<bool>(current)==active)return true;
  reinterpret_cast<void(*)(void*,bool)>(wuwa::native::bindings.activation)(
      reinterpret_cast<void*>(identity.address),active);
  return ValidateIdentity(Read,identity)
      && Read(identity.address+ui_layout.active,&current,1) && current==static_cast<uint8_t>(active);
}

void WholeUiRootTick() {
  for(auto it=whole_ui_roots.begin();it!=whole_ui_roots.end();) {
    lgui::Slot slot{};
    if(Read(it->second.identity.slot_address,&slot,sizeof(slot))
        && (slot.object!=it->second.identity.address || slot.serial!=it->second.identity.slot.serial
            || (slot.flags&((1u<<28)|(1u<<29))))) {
      it=whole_ui_roots.erase(it);
      continue;
    }
    if((!whole_ui_hidden || !ui_enabled) && SetWholeUiRootActive(it->second.identity,it->second.original)) {
      it=whole_ui_roots.erase(it);
      continue;
    }
    ++it;
  }
  if(!whole_ui_hidden || !ui_enabled || !camera_motion_binding.ui_roots
      || !wuwa::native::bindings.activation)return;
  std::array<uintptr_t,2> roots{};
  camera_motion_binding.ui_roots(&roots[0],&roots[1]);
  for(auto address:roots) {
    if(!address)continue;
    LiveIdentity root;
    if(!ResolveLiveIdentity(Read,ui_snapshot.object_array,address,&root))continue;
    auto saved=whole_ui_roots.find(address);
    if(saved==whole_ui_roots.end()) {
      uint8_t active=0;
      if(whole_ui_roots.size()>=4096 || !ActivationMatches(root)
          || !Read(address+ui_layout.active,&active,1) || active>1)continue;
      saved=whole_ui_roots.emplace(address,WholeUiRootState{root,active!=0}).first;
    }
    if(saved->second.identity.slot.serial==root.slot.serial)SetWholeUiRootActive(saved->second.identity,false);
  }
}

void WholeUiTick() {
  if((!whole_ui_hidden || !ui_enabled) && !WholeUiBusy())return;
  if(WholeUiContext())WholeUiRootTick();
}
