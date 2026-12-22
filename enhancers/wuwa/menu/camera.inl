// SPDX-License-Identifier: MIT
bool DrawCameraControls(const char* search) {
  const auto matches=[&](const char* keywords){return i18n::Matches(keywords,search);};
  const bool all=matches("Enable camera controls");
  const bool framing=all || matches("Framing");
  const bool zoom=framing || matches("Zoom and height near zoom far zoom near height offset far height offset distance position");
  const bool angle=framing || matches("Near angle far angle orbit");
  const bool tilt=framing || matches("Near tilt far tilt pitch");
  const bool fov=framing || matches("Field of view FOV");
  const bool behavior=all || matches("Camera behavior");
  const bool automatic=behavior || matches("Prevent automatic zoom running sprint");
  const bool fade=matches("Disable camera fade (Uncensor) character transparency");
  const bool npc=matches("Disable NPC camera fade non-player characters transparency");
  const bool combat=all || matches("Combat and skills use game camera in combat scripted shots keep my framing let scripted cameras take over skip skill camera animations disable skill camera animations boss fights ultimates");
  if(fade) {
    bool enabled,failed;
    {
      const std::lock_guard lock(probe::callback_mutex);
      enabled=graphics_controls[0].enabled;
      failed=camera_motion_binding.fade_checked && (!camera_motion_binding.fade_control || fade_result<0);
    }
    BeginGraphicsRow(0);
    if(skin::SettingCheckbox(i18n::Label("Disable camera fade (Uncensor)"),&enabled)) {
      const std::lock_guard lock(probe::callback_mutex);
      graphics_controls[0].enabled=enabled;
      ApplyGraphicsControl(0);
    }
    ImGui::SetItemTooltip("%s",i18n::Tr("Keep characters visible when the camera gets close."));
    DrawGraphicsHotkey(0);
    if(enabled && failed)ImGui::TextDisabled("%s",i18n::Tr("Unavailable for this session."));
    ImGui::Spacing();
  }
  if(npc) {
    bool enabled,failed;
    {
      const std::lock_guard lock(probe::callback_mutex);
      enabled=disable_npc_fade;
      failed=camera_motion_binding.fade_checked && (!camera_motion_binding.fade_control || (fade_result&2));
    }
    if(skin::SettingCheckbox(i18n::Label("Disable NPC camera fade"),&enabled)) {
      const std::lock_guard lock(probe::callback_mutex);
      disable_npc_fade=enabled;
      rats::config::Set(kConfigSection,"Camera.DisableNpcFade",enabled);
    }
    ImGui::SetItemTooltip("%s",i18n::Tr("Keep nearby NPCs visible during gameplay."));
    if(enabled && failed)ImGui::TextDisabled("%s",i18n::Tr("Unavailable for this session."));
    ImGui::Spacing();
  }
  if(!zoom && !angle && !tilt && !fov && !automatic && !combat)return fade || npc;

  bool master;
  {const std::lock_guard lock(probe::callback_mutex);master=camera_enabled;}
  if(skin::SettingCheckbox(i18n::Label("Enable camera controls"),&master)) {
    {
      const std::lock_guard lock(probe::callback_mutex);
      camera_enabled=master;
      camera_motion_dirty=camera_config_dirty=true;
      camera_config_failed=false;
      if(master && camera_config_enabled && !camera_config_event)render_refresh_needed=true;
    }
    rats::config::Set(kConfigSection,"Camera.Enabled",master);
  }
  ImGui::SetItemTooltip("%s",i18n::Tr("Toggle the settings below without affecting camera fade."));
  if(!master)return true;

  // Copy under the callback lock, then draw and persist edits outside it.
  struct CameraView {
    bool native_in_combat,yield_scripted,config_enabled;
    float near_zoom,far_zoom,near_height,far_height;
    bool orbit_enabled,motion_enabled;
    float near_orbit,far_orbit,near_angle,far_angle;
    bool prevent_automatic,disable_skill,fov_enabled;
    float normal_fov;
    uintptr_t config_event;
    std::array<float,6> config_original;
    bool config_failed,motion_failed;
    std::string status;
  } before;
  {
    const std::lock_guard lock(probe::callback_mutex);
    before={camera_native_in_combat,camera_yield_scripted,camera_config_enabled,
            camera_near,camera_far,camera_near_height,camera_far_height,
            camera_orbit_enabled,camera_motion_enabled,camera_near_orbit,camera_far_orbit,camera_near_angle,camera_far_angle,
            camera_prevent_automatic,camera_disable_skill,camera_fov_enabled,camera_normal_fov,
            camera_config_event,camera_config_original,camera_config_failed,camera_motion_failed,camera_motion_binding.status};
  }
  auto edit=before;
  bool config_dirty=false,motion_dirty=false,refresh=false;
  // Keep the near endpoint on the left and the far endpoint on the right.
  const int columns=ImGui::GetContentRegionAvail().x>=40.f*ImGui::GetFontSize()?2:1;
  const auto slider=[](const char* label,float* value,float lo,float hi,const char* format,
                       const char* help,float reset,bool can_reset=true) {
    ImGui::PushID(label);
    skin::SettingLabel(i18n::Tr(label),9.f);
    ImGui::SetNextItemWidth(-ImGui::GetFrameHeight()-ImGui::GetStyle().ItemSpacing.x);
    bool changed=skin::SliderFloat("##value",value,lo,hi,i18n::Tr(format),ImGuiSliderFlags_AlwaysClamp);
    if(help)ImGui::SetItemTooltip("%s",i18n::Tr(help));
    ImGui::SameLine();
    ImGui::BeginDisabled(!can_reset);
    if(DrawResetCircle("Reset")){*value=reset;changed=true;}
    ImGui::EndDisabled();
    ImGui::PopID();
    return changed;
  };
  if(zoom || angle || tilt || fov)skin::SeparatorText(i18n::Tr("Framing"));
  if(zoom) {
    bool changed=skin::SettingCheckbox(i18n::Label("Zoom and height"),&edit.config_enabled);
    ImGui::SetItemTooltip("%s",i18n::Tr("Set the zoom limits and camera height at each end of the range."));
    if(edit.config_enabled && ImGui::BeginTable("Camera values",columns,ImGuiTableFlags_SizingStretchSame)) {
      constexpr const char* labels[]={"Near zoom","Far zoom","Near height","Far height"};
      float* values[]={&edit.near_zoom,&edit.far_zoom,&edit.near_height,&edit.far_height};
      constexpr size_t native_indices[]={0,1,4,5};
      for(size_t i=0;i<std::size(values);++i) {
        ImGui::TableNextColumn();
        float displayed=*values[i]*100.f;
        if(!slider(labels[i],&displayed,i==0?20.f:i==1?(edit.near_zoom+0.1f)*100.f:-100.f,
             i==0?std::min(600.f,(edit.far_zoom-0.1f)*100.f):i==1?3000.f:100.f,"%.0f",nullptr,
             edit.config_original[native_indices[i]],edit.config_event!=0))continue;
        *values[i]=displayed/100.f;
        if(i==0 && edit.near_zoom>=edit.far_zoom)edit.far_zoom=edit.config_original[1]/100.f;
        if(i==1 && edit.far_zoom<=edit.near_zoom)edit.near_zoom=edit.config_original[0]/100.f;
        changed=true;
      }
      ImGui::EndTable();
    }
    if(changed) {
      config_dirty=true;edit.config_failed=false;motion_dirty=true;
      rats::config::Set(kConfigSection,"Camera.NativeOverrides",edit.config_enabled);
      rats::config::Set(kConfigSection,"Camera.NearDistance",edit.near_zoom);
      rats::config::Set(kConfigSection,"Camera.FarDistance",edit.far_zoom);
      rats::config::Set(kConfigSection,"Camera.NearHeight",edit.near_height);
      rats::config::Set(kConfigSection,"Camera.FarHeight",edit.far_height);
      if(edit.config_enabled && !edit.config_event)refresh=true;
    }
    if(edit.config_enabled && (!edit.config_event || edit.config_failed))ImGui::TextDisabled("%s",i18n::Tr("Unavailable for this session."));
  }
  for(bool orbit:{true,false}) {
    if(!(orbit?angle:tilt))continue;
    ImGui::PushID(orbit?"Orbit":"Tilt");
    bool* enabled=orbit?&edit.orbit_enabled:&edit.motion_enabled;
    bool changed=skin::SettingCheckbox(i18n::Label(orbit?"Angle":"Tilt"),enabled);
    ImGui::SetItemTooltip("%s",i18n::Tr(orbit?"Move the camera up or down around your character.":"Aim the camera up or down from its current position."));
    if(*enabled && ImGui::BeginTable("Camera motion values",columns,ImGuiTableFlags_SizingStretchSame)) {
      ImGui::TableNextColumn();
      changed|=slider(orbit?"Near angle":"Near tilt",orbit?&edit.near_orbit:&edit.near_angle,
          -45.f,45.f,"%.1f",orbit?"Camera angle when zoomed in.":"Tilt when zoomed in.",0);
      ImGui::TableNextColumn();
      changed|=slider(orbit?"Far angle":"Far tilt",orbit?&edit.far_orbit:&edit.far_angle,
          -45.f,45.f,"%.1f",orbit?"Camera angle when zoomed out.":"Tilt when zoomed out.",0);
      ImGui::EndTable();
    }
    if(changed) {
      motion_dirty=true;
      rats::config::Set(kConfigSection,orbit?"Camera.OrbitEnabled":"Camera.MotionOverrides",*enabled);
      rats::config::Set(kConfigSection,orbit?"Camera.NearOrbit":"Camera.NearAngle",orbit?edit.near_orbit:edit.near_angle);
      rats::config::Set(kConfigSection,orbit?"Camera.FarOrbit":"Camera.FarAngle",orbit?edit.far_orbit:edit.far_angle);
    }
    ImGui::PopID();
  }
  if(fov) {
    bool changed=skin::SettingCheckbox(i18n::Label("Field of view"),&edit.fov_enabled);
    if(edit.fov_enabled) {
      changed|=slider("FOV",&edit.normal_fov,0.f,120.f,edit.normal_fov==0?"Game default":"%.0f",
                      "Set the field of view. Zero uses the game default.",0);
      if(edit.normal_fov>0 && edit.normal_fov<5)edit.normal_fov=5;
    }
    if(changed) {
      motion_dirty=true;
      rats::config::Set(kConfigSection,"Camera.FovOverrides",edit.fov_enabled);
      rats::config::Set(kConfigSection,"Camera.NormalFov",edit.normal_fov);
    }
  }
  if(automatic) {
    skin::SeparatorText(i18n::Tr("Camera behavior"));
    if(skin::SettingCheckbox(i18n::Label("Prevent automatic zoom"),&edit.prevent_automatic)) {
      motion_dirty=true;
      rats::config::Set(kConfigSection,"Camera.PreventAutomaticZoom",edit.prevent_automatic);
    }
    ImGui::SetItemTooltip("%s",i18n::Tr("Keep your selected zoom."));
  }
  if(combat) {
    skin::SeparatorText(i18n::Tr("Combat and skills"));
    if(skin::SettingCheckbox(i18n::Label("Use game camera in combat"),&edit.native_in_combat))
      rats::config::Set(kConfigSection,"Camera.NativeDuringCombat",edit.native_in_combat);
    ImGui::SetItemTooltip("%s",i18n::Tr("Resume your camera settings when combat ends."));
    int mode=edit.yield_scripted?1:edit.disable_skill?2:0;
    const char* modes[]={i18n::Tr("Keep my framing"),i18n::Tr("Use game camera"),i18n::Tr("Skip skill camera animations")};
    skin::SettingLabel(i18n::Tr("Scripted shots"),17.f);
    if(skin::Combo("##scripted",&mode,modes,3)) {
      edit.yield_scripted=mode==1;
      edit.disable_skill=mode==2;
      motion_dirty=true;
      rats::config::Set(kConfigSection,"Camera.GameCameraInCombat",edit.yield_scripted);
      rats::config::Set(kConfigSection,"Camera.DisableSkillCamera",edit.disable_skill);
    }
    ImGui::SetItemTooltip("%s",i18n::Tr(mode==1?"Pause camera overrides during scripted shots. Resume them when gameplay framing returns.":
        mode==2?"Disable skill and ultimate camera animations.":"Keep your camera adjustments during skills when possible."));
  }
  if((edit.config_enabled || edit.orbit_enabled || edit.motion_enabled || edit.prevent_automatic ||
      (edit.disable_skill && !edit.yield_scripted) || edit.fov_enabled) && edit.motion_failed)
    ImGui::TextWrapped(i18n::Tr("Unavailable: %s"),i18n::Tr(edit.status.c_str()));
  if(config_dirty || motion_dirty || before.native_in_combat!=edit.native_in_combat) {
    const std::lock_guard lock(probe::callback_mutex);
    if(edit.native_in_combat!=before.native_in_combat)camera_native_in_combat=edit.native_in_combat;
    if(edit.yield_scripted!=before.yield_scripted)camera_yield_scripted=edit.yield_scripted;
    if(edit.config_enabled!=before.config_enabled)camera_config_enabled=edit.config_enabled;
    if(edit.near_zoom!=before.near_zoom)camera_near=edit.near_zoom;
    if(edit.far_zoom!=before.far_zoom)camera_far=edit.far_zoom;
    if(edit.near_height!=before.near_height)camera_near_height=edit.near_height;
    if(edit.far_height!=before.far_height)camera_far_height=edit.far_height;
    if(edit.orbit_enabled!=before.orbit_enabled)camera_orbit_enabled=edit.orbit_enabled;
    if(edit.motion_enabled!=before.motion_enabled)camera_motion_enabled=edit.motion_enabled;
    if(edit.near_orbit!=before.near_orbit)camera_near_orbit=edit.near_orbit;
    if(edit.far_orbit!=before.far_orbit)camera_far_orbit=edit.far_orbit;
    if(edit.near_angle!=before.near_angle)camera_near_angle=edit.near_angle;
    if(edit.far_angle!=before.far_angle)camera_far_angle=edit.far_angle;
    if(edit.prevent_automatic!=before.prevent_automatic)camera_prevent_automatic=edit.prevent_automatic;
    if(edit.disable_skill!=before.disable_skill)camera_disable_skill=edit.disable_skill;
    if(edit.fov_enabled!=before.fov_enabled)camera_fov_enabled=edit.fov_enabled;
    if(edit.normal_fov!=before.normal_fov)camera_normal_fov=edit.normal_fov;
    if(config_dirty){camera_config_dirty=true;camera_config_failed=false;}
    if(motion_dirty)camera_motion_dirty=true;
    if(refresh)render_refresh_needed=true;
  }
  return true;
}
