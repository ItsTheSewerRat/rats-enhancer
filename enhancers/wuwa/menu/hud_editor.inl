// SPDX-License-Identifier: MIT
void DrawHudEditor() {
  namespace widgets = rats::ui::widgets;
  static widgets::MenuState menu;
  static const std::vector<const char*> groups={"Minimap","Quest Log","Map Buttons","Menu Buttons","Combat HUD","Team List","Chat","System HUD","Story Buttons","Story Dialogue"};
  std::vector<widgets::MenuRow> rows;
  struct Extra { uint32_t hotkey; bool flight,combat; };
  std::vector<Extra> extras;
  bool applying=false,hide_prompt=false,prompt_failed=false;
  {
    const std::lock_guard lock(probe::callback_mutex);
    hide_prompt=hide_movement_prompt;
    prompt_failed=camera_motion_binding.fade_checked && (!camera_motion_binding.presentation || (presentation_failed&2));
    rows.reserve(hud_controls.size()+1); extras.reserve(hud_controls.size());
    applying=inheritance_pending;
    for(const auto& item:hud_controls) {
      const int group=HudMenuGroup(item);
      unsigned caps=widgets::Hover|widgets::GroupHover|widgets::AutoHide|widgets::Transparency;
      if(group==0)caps&=~(widgets::GroupHover|widgets::Transparency);
      if(group==0 || group==1)caps|=widgets::Quest;
      if(group==2 || group==3)caps|=widgets::Notification;
      if(group==5)caps|=widgets::Concerto;
      if(group==6)caps|=widgets::Chat;
      if(group==9)caps&=~widgets::AutoHide;
      if(caps&widgets::AutoHide)caps|=widgets::Combat;
      const bool defaults=DefaultControl(group)>=0 && &hud_controls[DefaultControl(group)]==&item;
      const auto rule=EffectiveRule(item);
      rows.push_back({item.label.data(), defaults?"Group defaults":item.label.data(), group, rule, caps,
        defaults,item.override_group,!item.targets.empty(),item.requested,applying?"Applying...":nullptr});
      extras.push_back({item.hotkey,rule.reveal_mech_flight,rule.reveal_mech_combat});
    }
  }
  // The movement notification has an event listener instead of a persistent widget.
  const int movement=static_cast<int>(rows.size());
  rows.push_back({"UI.HideMovementPrompt","Walk/run notification",7,
    {.mode=hide_prompt ? 1 : 0},0,false,true,!prompt_failed,hide_prompt,nullptr,false});
  ImGui::Spacing();
  for(auto& row:rows)if(row.defaults)for(const auto& child:rows)
    if(&child!=&row && child.group==row.group && child.inheritable && child.available){row.available=true;row.hidden&=child.hidden;}
  widgets::DrawMenu(&menu,groups,&rows,[&](int index,bool inheritance) {
    const std::lock_guard lock(probe::callback_mutex);
    if(index==movement) {
      hide_movement_prompt=rows[index].rule.mode==1;
      rows[index].hidden=hide_movement_prompt;
      rats::config::Set(kConfigSection,"UI.HideMovementPrompt",hide_movement_prompt);
      return;
    }
    auto& live=hud_controls[index]; auto& row=rows[index];
    if(inheritance) {
      if(row.independent)live.configured=EffectiveRule(live);
      live.override_group=row.independent;SaveUiRule(live);QueueInheritance();
      const auto rule=EffectiveRule(live);
      row.rule=rule;
      extras[index]={live.hotkey,rule.reveal_mech_flight,rule.reveal_mech_combat};
    } else {
      static_cast<widgets::Rule&>(live.configured)=row.rule;
      PrepareUiRule(&live,row.rule.mode);
    }
    row.status="Applying...";
  },[&](int index){
    if(index==movement) {
      ImGui::SetItemTooltip("%s",i18n::Tr("Hide the message when switching between walking and running."));
      return;
    }
    auto& extra=extras[index];
    const auto& row=rows[index];
    if((row.capabilities&widgets::Combat) && row.rule.mode==2) {
      ImGui::BeginDisabled(!row.defaults && !row.independent);
      bool changed=widgets::Checkbox(i18n::Label("Reveal during mech flight"),i18n::Tr("Reveal during mech flight"),&extra.flight);
      changed|=widgets::Checkbox(i18n::Label("Reveal in mech combat"),i18n::Tr("Reveal in mech combat"),&extra.combat);
      ImGui::EndDisabled();
      if(changed) {
        const std::lock_guard lock(probe::callback_mutex);
        auto& live=hud_controls[index];
        live.configured.reveal_mech_flight=extra.flight;
        live.configured.reveal_mech_combat=extra.combat;
        PrepareUiRule(&live,row.rule.mode);
      }
    }
    DrawHotkeyBinding(index,extra.hotkey);
  },i18n::Tr,i18n::Label);
}
