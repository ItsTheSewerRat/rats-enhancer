// SPDX-License-Identifier: MIT
// Uses the complete v25-observed pivot projection ABI on the existing tick context.
// All fields except overlay_open share callback_mutex with UI and presentation.
std::atomic<bool> hover_overlay_open{false};
struct HoverCursor { bool valid=false; float x=0,y=0,width=0,height=0; uint64_t time=0; };
HoverCursor hover_cursor;
bool hover_projection_verified=false;
bool OnHoverOverlay(reshade::api::effect_runtime*,bool open,reshade::api::input_source) {
  hover_overlay_open.store(open);return false;
}
void UpdateHoverCursor(reshade::api::swapchain* swapchain) {
  if(!ui_enabled || hover_overlay_open.load() || std::none_of(hud_controls.begin(),hud_controls.end(),[](const auto& group){
      return group.automatic.mode==2 && (group.automatic.reveal_hover || group.automatic.reveal_group_hover);
    })) {hover_cursor.valid=false;return;}
  HoverCursor next;
  next.width=hover_cursor.width;next.height=hover_cursor.height;
  const HWND window=GetForegroundWindow();DWORD process=0;GetWindowThreadProcessId(window,&process);
  POINT point{};RECT rect{};CURSORINFO cursor{sizeof(CURSORINFO)};
  if(process==GetCurrentProcessId() && !hover_overlay_open.load() && GetCursorInfo(&cursor) && (cursor.flags&CURSOR_SHOWING)
      && GetCursorPos(&point) && ScreenToClient(window,&point) && GetClientRect(window,&rect)
      && rect.right>0 && rect.bottom>0 && point.x>=0 && point.y>=0 && point.x<rect.right && point.y<rect.bottom) {
    next.width=next.height=0;
    if(swapchain && swapchain->get_back_buffer_count()) {
      const auto desc=swapchain->get_device()->get_resource_desc(swapchain->get_current_back_buffer());
      next.width=static_cast<float>(desc.texture.width);next.height=static_cast<float>(desc.texture.height);
    }
    next.x=static_cast<float>(point.x)*next.width/rect.right;
    next.y=static_cast<float>(point.y)*next.height/rect.bottom;
    next.valid=next.width>0 && next.height>0;
  }
  next.time=GetTickCount64();
  if(next.width!=hover_cursor.width || next.height!=hover_cursor.height)
    for(auto& group:hud_controls)group.hover_valid=false;
  hover_cursor=next;
}
bool HoverInputAvailable() { return hover_cursor.valid && GetTickCount64()-hover_cursor.time<=250; }
void HoverTick(bool selected,DWORD thread,uint32_t scheduler,bool context) {
  if(!selected || !context || thread!=probe::ack_thread || scheduler!=3)return;
  bool enabled=false;for(const auto& group:hud_controls)enabled|=group.automatic.mode==2 && (group.automatic.reveal_hover || group.automatic.reveal_group_hover);
  if(!enabled)return;
  if(!HoverInputAvailable()) {for(auto& group:hud_controls)group.hovered=false;return;}
  const auto now=GetTickCount64();static uint64_t last=0;if(now-last<100)return;last=now;
  const bool code_ok=wuwa::native::bindings.projection!=0;
  hover_projection_verified=code_ok;
  if(!code_ok || !ValidateProbeObjects()) {for(auto& group:hud_controls){group.hover_valid=false;group.hovered=false;}return;}
  constexpr wuwa::hover::Quad pivots={{{0,0},{1,0},{1,1},{0,1}}};
  using Project=wuwa::hover::Point* (*)(void*,wuwa::hover::Point*,bool,const wuwa::hover::Point*);
  for(auto& group:hud_controls) {
    if(group.automatic.mode!=2 || (!group.automatic.reveal_hover && !group.automatic.reveal_group_hover))continue;
    group.hover_valid=false;group.hovered=false;group.hover_sample_ms=now;
    group.hover_hit_index=-1;group.hover_skipped_inactive=0;
    if(!code_ok || now-hover_cursor.time>250 || hover_cursor.width<=0 || hover_cursor.height<=0)continue;
    const auto& targets=group.hover_content_only?group.hover_content:
        (group.hover_planned_targets || group.binding_cache.empty())?group.targets:group.binding_cache;
    if(targets.empty() || targets.size()>16)continue;
    bool valid_any=false,invalid=false;
    for(const auto& target:targets) {
      if(!ValidateIdentity(Read,target.identity) || !NamedEvidenceMatches(target)){invalid=true;break;}
      uint8_t self_active=0;
      if(!Read(target.identity.address+ui_layout.active,&self_active,1) || self_active>1){invalid=true;break;}
      if(!self_active) {
        // Alpha hiding keeps the real button active. A native-inactive sibling
        // may retain the same coordinates as a different, currently visible button.
        // Only our legacy activation hide (minimap) may project an inactive root.
        bool activation_owned=false;
        for(const auto& owned:group.targets)
          activation_owned|=!owned.layout_alpha && owned.control.owned
              && owned.identity.address==target.identity.address
              && owned.identity.slot.serial==target.identity.slot.serial;
        if(!activation_owned){++group.hover_skipped_inactive;continue;}
      }
      bool layout_active=true;
      for(size_t i=1;i<target.ancestry.size();++i) {
        const auto& identity=target.ancestry[i];uint8_t active=0;
        if(!ValidateIdentity(Read,identity) || !Read(identity.address+ui_layout.active,&active,1) || active>1){invalid=true;break;}
        if(!active){layout_active=false;break;}
        if(!HasLiveChild(Read,identity.address,target.ancestry[i-1].address)){invalid=true;break;}
      }
      if(invalid)break;
      if(!layout_active)continue;
      wuwa::hover::Quad corners{};
      for(size_t i=0;i<4;++i) {
        corners[i]={-1,-1};
        if(reinterpret_cast<Project>(wuwa::native::bindings.projection)(reinterpret_cast<void*>(target.identity.address),&corners[i],false,&pivots[i])!=&corners[i]){invalid=true;break;}
      }
      if(invalid || !ValidateIdentity(Read,target.identity) || !wuwa::hover::Valid(corners,hover_cursor.width,hover_cursor.height)){invalid=true;break;}
      valid_any=true;
      for(size_t i=0;i<4;++i){group.hover_corners[i*2]=corners[i].x;group.hover_corners[i*2+1]=corners[i].y;}
      if(hover_cursor.valid && wuwa::hover::Contains(corners,{hover_cursor.x,hover_cursor.y})) {
        group.hovered=true;group.hover_hit_index=target.identity.object.index;
      }
    }
    group.hover_valid=valid_any && !invalid;
  }
}
