// SPDX-License-Identifier: MIT
// Read-only native badge state; alpha hiding leaves the badge controller active.
struct NotificationMarker {
  std::string label;
  HudTarget button{}, badge{};
  PartySample sample{};
};
std::vector<NotificationMarker> notification_markers;
uint64_t notification_last_sample=0;
void ConfigureNotificationCapture() {
  notification_markers.clear();notification_last_sample=0;
  std::vector<const lgui::Item*> points;
  for(const auto& item:ui_snapshot.items)
    if(item.class_name=="UIItem" && item.display_name=="PnlRedPoint")points.push_back(&item);
  if(points.empty())return;
  for(const auto& control:hud_controls) {
    if(control.paths.empty() || !control.paths.front().starts_with("@icon:"))continue;
    HudControl bound{control.label,control.paths};
    if(!BindNamedHud(&bound))continue;
    for(const auto& button:bound.targets) {
      std::vector<HudTarget> badges;
      for(const auto* item:points) {
        const lgui::Item* node=item;std::string path;
        bool belongs=false;
        for(unsigned depth=0;node && depth<16;++depth) {
          if(node->live_address==button.identity.address){belongs=true;break;}
          path="/"+node->display_name+path;
          const lgui::Item* parent=nullptr;
          if(node->parents.size()==1)parent=ui_snapshot.FindItem(node->parents.front());
          node=parent;
        }
        if(!belongs)continue;
        HudControl badge{"Notification observation",{button.path+path}};
        if(BindHud(&badge,item->index) && badge.targets.size()==1)badges.push_back(std::move(badge.targets.front()));
      }
      // Never silently pick between multiple badges belonging to the same button.
      if(badges.size()==1 && notification_markers.size()<64)notification_markers.push_back({control.label,button,std::move(badges.front())});
    }
  }
}
bool NotificationAncestryValid(const NotificationMarker& marker) {
  for(size_t i=0;i<marker.badge.ancestry.size();++i) {
    const auto& identity=marker.badge.ancestry[i];
    if(!ValidateIdentity(Read,identity))return false;
    if(i) {
      if(!HasLiveChild(Read,identity.address,marker.badge.ancestry[i-1].address))return false;
    }
    if(identity.address==marker.button.identity.address)return true;
  }
  return false;
}
void NotificationTick(bool selected,DWORD thread,uint32_t scheduler,bool context) {
  if(notification_markers.empty() || !selected || !context || scheduler!=3 || thread!=probe::ack_thread)return;
  const auto now=GetTickCount64();if(now-notification_last_sample<250)return;
  notification_last_sample=now;
  for(size_t i=0;i<notification_markers.size();++i) {
    auto& marker=notification_markers[i];PartySample sample;
    sample.valid=NamedEvidenceMatches(marker.button) && NotificationAncestryValid(marker)
        && Read(marker.badge.identity.address+ui_layout.active,&sample.active,1) && Read(marker.badge.identity.address+wuwa::native::bindings.parent_active_offset,&sample.parent_active,1)
        && Read(marker.badge.identity.address+ui_layout.alpha,&sample.alpha,4) && sample.active<=1 && sample.parent_active<=1 && std::isfinite(sample.alpha)
        && ValidateIdentity(Read,marker.badge.identity) && NamedEvidenceMatches(marker.button);
    marker.sample=sample;
  }
}
bool NotificationReveal(const HudControl& group,uint64_t now) {
  if(!group.automatic.reveal_notification || now-notification_last_sample>500)return false;
  for(const auto& marker:notification_markers) {
    if(marker.label!=group.label || !marker.sample.valid || !marker.sample.active || !marker.sample.parent_active || marker.sample.alpha<=0)continue;
    // Revalidate the owning button and its native layout, including self-active.
    if(NamedEvidenceMatches(marker.button) && HudAncestryValid(marker.button) && NotificationAncestryValid(marker))return true;
  }
  return false;
}
