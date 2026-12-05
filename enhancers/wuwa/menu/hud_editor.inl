// SPDX-License-Identifier: MIT
void DrawHudEditor() {
  static int selected_group=0,selected_element=-1;
  static char filter[128]{};
  constexpr const char* groups[]={"Minimap","Quest Log","Map Buttons","Menu Buttons","Combat HUD","Team List","Chat","Connection / Account","Story Buttons","Story Dialogue"};
  struct Row {
    std::string_view label;
    wuwa::automation::Rule rule;
    int category=-1;
    bool defaults=false,override_group=false,available=false,hidden=false;
    uint32_t hotkey=0;
  };
  static std::vector<Row> rows;
  rows.clear();
  bool applying=false;
  {
    const std::lock_guard lock(probe::callback_mutex);
    rows.reserve(hud_controls.size());
    for(const auto& item:hud_controls)
      rows.push_back({item.label,EffectiveRule(item),HudMenuGroup(item),item.paths.front()=="@defaults",
          item.override_group,!item.targets.empty(),item.requested,item.hotkey});
    applying=inheritance_pending;
  }
  for(auto& row:rows)if(row.defaults)for(const auto& child:rows)
    if(&child!=&row && child.category==row.category && child.available){row.available=true;row.hidden&=child.hidden;}
  ImGui::SetNextItemWidth(std::max(1.f,ImGui::GetContentRegionAvail().x-ImGui::CalcTextSize(i18n::Tr("HUD group")).x-ImGui::GetStyle().ItemInnerSpacing.x));
  if(ImGui::BeginCombo(i18n::Label("HUD group"),i18n::Tr(groups[selected_group]))) {
    for(int i=0;i<static_cast<int>(std::size(groups));++i)if(ImGui::Selectable(i18n::Label(groups[i]),i==selected_group)){selected_group=i;selected_element=-1;}
    ImGui::EndCombo();
  }
  int default_index=-1;
  for(int i=0;i<static_cast<int>(rows.size());++i)if(kDefaultControls[selected_group] && rows[i].label==kDefaultControls[selected_group])default_index=i;
  ImGui::SetNextItemWidth(-1.f);
  ImGui::InputTextWithHint("##HudFilter",i18n::Tr("Filter elements"),filter,sizeof(filter));
  if(ImGui::BeginTable("HudElements",2,ImGuiTableFlags_RowBg|ImGuiTableFlags_BordersInnerH|ImGuiTableFlags_ScrollY,ImVec2(0,ImGui::GetTextLineHeightWithSpacing()*8))) {
    ImGui::TableSetupColumn(i18n::Label("Element"),ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn(i18n::Label("Rule"),ImGuiTableColumnFlags_WidthFixed,ImGui::GetFontSize()*14);
    ImGui::TableHeadersRow();
    for(int row=-1;row<static_cast<int>(rows.size());++row) {
      const int index=row<0?default_index:row;
      if(index<0 || (row>=0 && (rows[index].category!=selected_group || index==default_index)))continue;
      const auto& item=rows[index];
      if(row>=0 && !i18n::Matches(item.label,filter))continue;
      ImGui::PushID(index);ImGui::TableNextRow();ImGui::TableNextColumn();
      if(ImGui::Selectable(i18n::Label(row<0?"Group defaults":item.label.data()),selected_element==row,ImGuiSelectableFlags_SpanAllColumns))selected_element=row;
      ImGui::TableNextColumn();
      ImGui::TextUnformatted(i18n::Tr(item.rule.mode==1?"Hidden":item.rule.mode==2?"Auto-hide":"Game default"));
      if(row>=0 && !item.override_group){ImGui::SameLine();ImGui::TextDisabled("%s",i18n::Tr("(inherited)"));}
      ImGui::PopID();
    }
    ImGui::EndTable();
  }
  const int index=selected_element<0?default_index:selected_element;
  if(index<0){ImGui::TextDisabled("%s",i18n::Tr("Choose an element to configure."));return;}
  auto& item=rows[index];int mode=item.rule.mode,delay=item.rule.delay_seconds;
  int transparency=item.rule.transparency;
  bool hidden=mode==1,automatic=mode==2,changed=false;
  bool reveal_hover=item.rule.reveal_hover;
  bool reveal_notification=item.rule.reveal_notification,reveal_group_hover=item.rule.reveal_group_hover;
  bool reveal_combat=item.rule.reveal_combat,reveal_chat=item.rule.reveal_chat;
  bool reveal_quest=item.rule.reveal_quest,reveal_concerto=item.rule.reveal_concerto;
  ImGui::PushID(item.label.data());
  ImGui::SeparatorText(i18n::Tr(selected_element<0?"Group defaults":item.label.data()));
  if(selected_element>=0) {
    bool independent=item.override_group;
    if(ImGui::Checkbox(i18n::Label("Override group settings"),&independent)) {
      const std::lock_guard lock(probe::callback_mutex);
      auto& live=hud_controls[index];
      if(independent)live.configured=EffectiveRule(live);
      live.override_group=independent;SaveUiRule(live);QueueInheritance();
      item.override_group=independent;item.rule=EffectiveRule(live);applying=true;
      transparency=item.rule.transparency;
      mode=item.rule.mode;delay=item.rule.delay_seconds;hidden=mode==1;automatic=mode==2;reveal_hover=item.rule.reveal_hover;
      reveal_notification=item.rule.reveal_notification;reveal_group_hover=item.rule.reveal_group_hover;
      reveal_combat=item.rule.reveal_combat;reveal_chat=item.rule.reveal_chat;reveal_quest=item.rule.reveal_quest;reveal_concerto=item.rule.reveal_concerto;
    }
  }
  ImGui::BeginDisabled(selected_element>=0 && !item.override_group);
  ImGui::BeginDisabled(selected_group==0);
  changed|=ImGui::SliderInt(i18n::Label("Transparency"),&transparency,0,100,i18n::Tr("%d%%"));
  if(selected_group==0) {
    if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))ImGui::SetTooltip("%s",i18n::Tr("The minimap material does not support the alpha control."));
  } else ImGui::SetItemTooltip("%s",i18n::Tr("Transparency when shown, including automatic reveals."));
  ImGui::EndDisabled();
  changed|=ImGui::Checkbox(i18n::Label("Hide"),&hidden);
  ImGui::BeginDisabled(hidden);
  if(selected_group!=9) {
    changed|=ImGui::Checkbox(i18n::Label("Auto-hide"),&automatic);
    if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))ImGui::SetTooltip("%s",i18n::Tr("Hide again after the reveal delay."));
  }
  if(automatic && selected_group!=9) {
    changed|=ImGui::SliderInt(i18n::Label("Hide delay (seconds)"),&delay,3,300);
    changed|=ImGui::Checkbox(i18n::Label("Reveal on hover"),&reveal_hover);
    ImGui::SetItemTooltip("%s",i18n::Tr("Show while the game cursor is over it."));
    if(selected_group!=0 && selected_group!=1)changed|=ImGui::Checkbox(i18n::Label("Reveal group on hover"),&reveal_group_hover);
    if(selected_group==2 || selected_group==3) {
      changed|=ImGui::Checkbox(i18n::Label("Reveal on notification"),&reveal_notification);
      ImGui::SetItemTooltip("%s",i18n::Tr("Show while a notification is pending."));
    }
    if(selected_group==0 || selected_group==1) {
      changed|=ImGui::Checkbox(i18n::Label("Reveal on quest update"),&reveal_quest);
      ImGui::SetItemTooltip("%s",i18n::Tr("Show when the tracked quest changes."));
    }
    if(selected_group==4 || selected_group==5) {
      changed|=ImGui::Checkbox(i18n::Label("Reveal in combat"),&reveal_combat);
      ImGui::SetItemTooltip("%s",i18n::Tr("Show during combat."));
    }
    if(selected_group==6) {
      changed|=ImGui::Checkbox(i18n::Label("Reveal on chat update"),&reveal_chat);
      ImGui::SetItemTooltip("%s",i18n::Tr("Show when displayed chat text changes."));
    }
    if(selected_group==5) {
      changed|=ImGui::Checkbox(i18n::Label("Reveal when Intro is ready"),&reveal_concerto);
      ImGui::SetItemTooltip("%s",i18n::Tr("Show the character whose Intro Skill is ready."));
    }
  }
  ImGui::EndDisabled();
  ImGui::EndDisabled();
  DrawHotkey(index,item.hotkey);
  if(changed) {
    const int next=hidden?1:automatic?2:0;
    try {
      const std::lock_guard lock(probe::callback_mutex);
      auto& live=hud_controls[index];
      {live.configured.transparency=transparency;live.configured.reveal_combat=reveal_combat;live.configured.reveal_chat=reveal_chat;live.configured.delay_seconds=delay;live.configured.reveal_hover=reveal_hover;
        live.configured.reveal_group_hover=reveal_group_hover;live.configured.reveal_notification=reveal_notification;
        live.configured.reveal_quest=reveal_quest;live.configured.reveal_concerto=reveal_concerto;PrepareUiRule(&live,next);applying=true;}
    } catch(...) {}
  }
  ImGui::TextDisabled(i18n::Tr("%s"),applying?"Applying...":!item.available?"Unavailable":item.hidden?"Hidden":"Shown");
  ImGui::PopID();
}
