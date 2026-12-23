// SPDX-License-Identifier: MIT
// Reflected, read-only UI signals sampled on the existing validated tick context.
struct TextSignal { HudTarget target; uintptr_t field=0; std::string previous{}; bool baseline=false; bool chat=false; bool appended=false; };
std::vector<TextSignal> quest_text_signals;
bool render_combat_valid=false,render_in_battle=false;
bool combat_valid=false,in_combat=false;
uint64_t combat_sample_ms=0,mech_sample_ms=0;
bool mech_flying=false,mech_fighting=false;
bool render_refresh_needed=false;
bool combat_binding_refresh_needed=false;

uint64_t signal_sample_ms=0,quest_changed_ms=0,quest_change_count=0,chat_changed_ms=0,chat_change_count=0;

void ConfigureSignalCapture() {
  render_combat_valid=false;
  combat_valid=false;in_combat=false;combat_sample_ms=0;
  mech_flying=mech_fighting=false;mech_sample_ms=0;
  auto previous_text_signals=std::move(quest_text_signals);
  quest_text_signals.clear();
  const auto previous_sample_ms=signal_sample_ms;signal_sample_ms=0;
  for(const auto& item:ui_snapshot.items) {
    const bool chat=item.class_name=="UIText" && item.display_name=="TxtChat";
    const bool text=chat || (item.class_name=="UIText" && (item.display_name=="TxtTitle" || item.display_name=="TxtParent"
        || item.display_name=="TxtChild" || item.display_name=="TxtStepTitle" || item.display_name=="TxtStepInfo"));
    if(!text)continue;
    const auto* node=&item;std::string path;std::set<int32_t> seen;
    for(unsigned depth=0;node && depth<24 && seen.insert(node->index).second;++depth) {
      path=node->display_name+(path.empty()?"":"/"+path);
      node=node->parents.size()==1?ui_snapshot.FindItem(node->parents[0]):nullptr;
    }
    const std::string root="ScreenSpaceUIRoot/LayerItem/PC_UiView_Fight_Prefab/PnlPivot/";
    if(chat ? !(path.starts_with(root+"PnlChat/") && path.ends_with("/PnlChatList/PnlHor/TxtChat"))
        : !path.starts_with(root+"UiItem_Mission/"))continue;
    const auto field=item.evidence.find("UIText.text.field_address");
    if(field==item.evidence.end())continue;
    uintptr_t address=0;try{address=std::stoull(field->second);}catch(...){continue;}
    if(address<item.live_address+sizeof(lgui::Object) || address-item.live_address>0x10000)continue;
    HudControl bound{"Read-only signal",{path}};
    if(!BindHud(&bound,item.index,true) || bound.targets.size()!=1)continue;
    if(quest_text_signals.size()<48) {
      TextSignal signal{bound.targets.front(),address,{},false,chat};
      // A new row under the SAME recently sampled chat container is an update,
      // while first discovery, recreated chat roots and old history are baselines.
      if(chat && GetTickCount64()>=previous_sample_ms && GetTickCount64()-previous_sample_ms<=500)
        for(const auto& previous:previous_text_signals)if(previous.chat && previous.baseline)
          for(const auto& ancestor:signal.target.ancestry)for(const auto& old:previous.target.ancestry)
            if(ancestor.address==old.address && ancestor.slot.serial==old.slot.serial) {
              const auto* item=ui_snapshot.FindItem(ancestor.object.index);
              if(item && item->display_name=="PnlChat")signal.appended=true;
            }
      for(const auto& previous:previous_text_signals)
        if(previous.target.identity.address==signal.target.identity.address && previous.target.identity.slot.serial==signal.target.identity.slot.serial
            && previous.field==signal.field && previous.chat==chat) {signal.previous=previous.previous;signal.baseline=previous.baseline;signal.appended=false;break;}
      quest_text_signals.push_back(std::move(signal));
    }

  }
}

void SignalTick(bool selected,DWORD thread,uint32_t scheduler,bool context,bool combat=true,bool quest=true,bool chat=true) {
  if(!selected || !context || scheduler!=3 || thread!=probe::ack_thread)return;
  const auto now=GetTickCount64();if(now-signal_sample_ms<250)return;signal_sample_ms=now;
  if(combat) {
  const auto& render=ui_snapshot.render_combat;
  render_combat_valid=wuwa::render_combat::Sample(Read,alpha_image_base,render,&render_in_battle);
  combat_valid=render_combat_valid;in_combat=render_combat_valid && render_in_battle;combat_sample_ms=now;
  // A combat flag changing between reads is not a metadata/lifetime failure.
  // Retry that sample normally; rediscover only when its ownership is invalid.
  combat_binding_refresh_needed=!render_combat_valid && (render.candidates!=1 || !wuwa::native::bindings.combat_offset
      || !ValidateNativeChain(Read,render.signal));
  } else {combat_valid=false;in_combat=false;}
  std::u16string value,confirmed;
  for(auto& signal:quest_text_signals) {
    if(signal.chat?!chat:!quest){signal.baseline=false;continue;}
    lgui::Array before{},after{};
    if(!HudAncestryValid(signal.target) || !Read(signal.field,&before,sizeof(before)) || !lgui::Inspector::ValidArray(before,4096)
        || before.count<1 || before.count>2048){signal.baseline=false;continue;}
    value.resize(before.count);confirmed.resize(before.count);
    if(!Read(before.data,value.data(),value.size()*2) || !Read(signal.field,&after,sizeof(after))
        || std::memcmp(&before,&after,sizeof(before)) || !Read(before.data,confirmed.data(),confirmed.size()*2)
        || value!=confirmed || value.back()!=0 || !ValidateIdentity(Read,signal.target.identity)) {signal.baseline=false;continue;}
    value.pop_back();auto text=lgui::Utf8(value);
    if(text.empty() || text.find("Testing text. Please modify")!=std::string::npos){signal.baseline=false;continue;}
    if((signal.baseline && signal.previous!=text) || (signal.chat && signal.appended)){
      if(signal.chat){chat_changed_ms=now;++chat_change_count;}
      else{quest_changed_ms=now;++quest_change_count;}
    }
    signal.previous=std::move(text);signal.baseline=true;signal.appended=false;
  }
}
bool SignalReveal(const HudControl& group,uint64_t now) {
  return (group.automatic.reveal_combat && combat_valid && in_combat && now>=combat_sample_ms && now-combat_sample_ms<=500)
      || (((group.automatic.reveal_mech_flight && mech_flying) || (group.automatic.reveal_mech_combat && mech_fighting))
          && now>=mech_sample_ms && now-mech_sample_ms<=500)
      || (group.automatic.reveal_chat && group.label=="Chat" && now>=signal_sample_ms && now-signal_sample_ms<=500
          && chat_changed_ms && now>=chat_changed_ms && now-chat_changed_ms<500)
      || (group.automatic.reveal_concerto && PartyIntroReady(group,now))
      || (group.automatic.reveal_quest && now-signal_sample_ms<=500 && quest_changed_ms && now-quest_changed_ms<500);
}
