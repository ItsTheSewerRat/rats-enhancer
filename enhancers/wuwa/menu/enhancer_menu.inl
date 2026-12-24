// SPDX-License-Identifier: MIT
constexpr const char* kProfileSections[]={"wuwa-enhancer-off",kPresetLibrarySection,"wuwa-enhancer-preset2","wuwa-enhancer-preset3"};
int enhancer_profile=1;
const char* kConfigSection=kPresetLibrarySection;
namespace skin = rats::ui::skin;
#include "appearance.inl"
bool background_cursor_requested=false;
// ReShade normally loads addons at graphics-device creation, after WuWa's splash.
void ConfigureCursorEarlyLoad(bool requested){
  constexpr auto& filename=rats::addon::filename;
  constexpr char old_filename[]="renodx-wuwa-enhancer.addon64";
  constexpr char key[]="LoadFromDllMain";
  size_t size=0;
  std::string list;
  if(reshade::get_config_value(nullptr,"ADDON",key,nullptr,&size)){
    list.resize(size);
    if(!reshade::get_config_value(nullptr,"ADDON",key,list.data(),&size))return;
    list.resize(size);
  }
  std::string updated;
  bool found=false, legacy=false;
  for(size_t pos=0;pos<list.size();){
    const auto end=list.find('\0',pos);
    const auto entry=list.substr(pos,end-pos);
    if(_stricmp(entry.c_str(),filename)==0)found=true;
    else if(_stricmp(entry.c_str(),old_filename)==0)legacy=true;
    else if(!entry.empty()){updated+=entry;updated.push_back('\0');}
    if(end==list.npos)break;
    pos=end+1;
  }
  if(found==requested && !legacy)return;
  // Keep the other addons in their existing order.
  if(requested)updated.append(filename,sizeof(filename));
  reshade::set_config_value(nullptr,"ADDON",key,updated.empty()?nullptr:updated.data(),updated.size());
}
void LoadBackgroundCursor(int profile){
  background_cursor_requested=false;
  if(profile)rats::config::Get(kProfileSections[profile],"System.BackgroundCursor",background_cursor_requested);
  wuwa::background_cursor::Set(background_cursor_requested);
}
void InitializeBackgroundCursor(){
  int profile=1;
  rats::config::Get(kPresetLibrarySection,"Enhancer.Preset",profile);
  LoadBackgroundCursor(std::clamp(profile,0,3));
  ConfigureCursorEarlyLoad(background_cursor_requested);
}
template<class T> void LoadUiValue(const HudControl& group,const char* field,T* value) {
  const auto legacy=std::string("WuWaEnhancer.UI.")+(group.label=="WavesLine"?"Terminal / phone menu":group.label);
  if(enhancer_profile==1)rats::config::Get(legacy.c_str(),field,*value);
  if(group.label=="Controller camera prompts")rats::config::Get(kConfigSection,(std::string("UI.Camera prompts.")+field).c_str(),*value);
  if(group.label=="Other controller prompts")rats::config::Get(kConfigSection,(std::string("UI.Controller story buttons.")+field).c_str(),*value);
  if(group.label=="Shortcut background") {
    rats::config::Get(kConfigSection,(std::string("UI.Menu notifications.")+field).c_str(),*value);
    rats::config::Get(kConfigSection,(std::string("UI.Controller shortcuts.")+field).c_str(),*value);
  }
  rats::config::Get(kConfigSection,("UI."+group.label+"."+field).c_str(),*value);
}
void SaveUiRule(const HudControl& group) {
  rats::config::Set(kConfigSection,("UI."+group.label+".Hotkey").c_str(),group.hotkey);
  rats::config::Set(kConfigSection,("UI."+group.label+".Transparency").c_str(),group.configured.transparency);
  rats::config::Set(kConfigSection,("UI."+group.label+".Mode").c_str(),group.configured.mode);
  rats::config::Set(kConfigSection,("UI."+group.label+".IdleSeconds").c_str(),group.configured.delay_seconds);
  rats::config::Set(kConfigSection,("UI."+group.label+".OverrideGroup").c_str(),group.override_group);
  rats::config::Set(kConfigSection,("UI."+group.label+".RevealHover").c_str(),group.configured.reveal_hover);
  rats::config::Set(kConfigSection,("UI."+group.label+".RevealNotification").c_str(),group.configured.reveal_notification);
  rats::config::Set(kConfigSection,("UI."+group.label+".RevealGroupHover").c_str(),group.configured.reveal_group_hover);
  rats::config::Set(kConfigSection,("UI."+group.label+".RevealQuestTextChange").c_str(),group.configured.reveal_quest);
  rats::config::Set(kConfigSection,("UI."+group.label+".RevealCombat").c_str(),group.configured.reveal_combat);
  rats::config::Set(kConfigSection,("UI."+group.label+".RevealMechFlight").c_str(),group.configured.reveal_mech_flight);
  rats::config::Set(kConfigSection,("UI."+group.label+".RevealMechCombat").c_str(),group.configured.reveal_mech_combat);
  rats::config::Set(kConfigSection,("UI."+group.label+".RevealChatUpdate").c_str(),group.configured.reveal_chat);
  rats::config::Set(kConfigSection,("UI."+group.label+".RevealConcertoFull").c_str(),group.configured.reveal_concerto);
 }
void PrepareUiRule(HudControl* group,int mode) {
  group->hotkey_override=-1;
  const int category=HudMenuGroup(*group);
  if(DefaultControl(category)>=0)hud_controls[DefaultControl(category)].hotkey_override=-1;
  if(DefaultControl(category)>=0 && &hud_controls[DefaultControl(category)]==group)
    for(auto& child:hud_controls)if(HudMenuGroup(child)==category)child.hotkey_override=-1;
  group->configured.mode=mode;
  SaveUiRule(*group);
  QueueInheritance();
}
void SaveWholeUiSettings() {
  rats::config::Set(kConfigSection,"UI.HideAll",whole_ui_hidden);
  rats::config::Set(kConfigSection,"UI.HideAllHotkey",whole_ui_hotkey);
}
void SaveFpsControl(size_t index) {
  rats::config::Set(kConfigSection,kFpsLimitKeys[index],wuwa::fps::limits[index].load());
  rats::config::Set(kConfigSection,(std::string(kFpsLimitKeys[index])+".Enabled").c_str(),wuwa::fps::enabled[index].load());
  rats::config::Set(kConfigSection,(std::string(kFpsLimitKeys[index])+".Hotkey").c_str(),fps_hotkeys[index]);
}
using rats::ui::TintColor;
void DrawGameRuntime(reshade::api::effect_runtime*) {
    const auto DrawRuntimeInfoRow = [](const char* label, const char* value, const char* help = nullptr) {
        rats::ui::CopyableRow(i18n::Tr(label), i18n::Tr(value), help ? i18n::Tr(help) : nullptr);
    };
    DrawRuntimeInfoRow("Frame generation shutdown fix",shutdown_compat::runtime_status.load(std::memory_order_relaxed));
    DrawRuntimeInfoRow("LGUI HDR compositing",wuwa::hdr::status.load(std::memory_order_relaxed));
    DrawRuntimeInfoRow("HDR precompilation",wuwa::pipeline_cache::status.load(std::memory_order_relaxed),
        "Reports this launch only. A ready hook may remain unused when startup precompilation is skipped; it does not verify the saved cache.");
    if(wuwa::pipeline_cache::added.load(std::memory_order_relaxed) || wuwa::pipeline_cache::rejected.load(std::memory_order_relaxed))
      DrawRuntimeInfoRow("HDR pipelines submitted",(std::to_string(wuwa::pipeline_cache::added.load(std::memory_order_relaxed))+" ("+std::to_string(wuwa::pipeline_cache::shader_count.load(std::memory_order_relaxed))+" shader variants, "+std::to_string(wuwa::pipeline_cache::rejected.load(std::memory_order_relaxed))+" rejected)").c_str());
    DrawRuntimeInfoRow("UI visibility hooks",ui_hook_status.load(std::memory_order_relaxed));
}

void DrawGameComponents() {
    const auto version = rats::ui::LoadedVersion(GetModuleHandleW(L"renodx-wutheringwaves.addon64"));
    rats::ui::CopyableRow("RenoDX Wuthering Waves", version.c_str());
}

void DrawGameCredits() {
    for (const char* name : {"spiwar", "wuwano"})
        rats::ui::CopyableRow(name, i18n::Tr("RenoDX WuWa addon"));
    rats::ui::CopyableRow("Alfred (pennyone4444)", i18n::Tr("Chinese translation"));
}
#include "hud_editor.inl"

#include "cvar_config.inl"
#include "cvar_migration.inl"
void ApplyGraphicsControl(size_t index, bool save_cvars) {
  auto& control=graphics_controls[index];
  if(index==0) {
    disable_camera_fade.store(control.enabled);
  } else if(index==1) {
    if(control.enabled && !disable_toon_outlines.load() && !outline_hook_installed && !outline_discovery.valid()) {
      outline_hook_attempted=false;outline_hook_failed=false;
    }
    disable_toon_outlines.store(control.enabled);
  } else if(index==2) {
    control.value=std::isfinite(control.value)?std::clamp(control.value,0.,200.):100.;
    const float strength=control.enabled?static_cast<float>(control.value*.01):1.f;
    if(strength!=1.f && wuwa::outline_strength::requested.load()==1.f && !outline_strength_discovery.valid()
        && !wuwa::outline_strength::installed.load()) {
      outline_strength_attempted=false;
      outline_strength_error.clear();
    }
    wuwa::outline_strength::requested.store(strength);
    rats::config::Set(kConfigSection,(control.key+".Value").c_str(),control.value);
  } else {
    auto& entry=console_graphics_settings[index-kConsoleGraphicsControlBase];
    entry.enabled=control.enabled;
    if(entry.combined)entry.group_value=control.value;else entry.value=control.value;
    entry.value_valid=true;
    entry.refresh=true;entry.failed=false;
    if(entry.widget!=GraphicsWidget::Unlock){ApplyLinkedCVars(index-kConsoleGraphicsControlBase);if(save_cvars)SaveCVars();return;}
  }
  rats::config::Set(kConfigSection,control.key.c_str(),control.enabled);
  rats::config::Set(kConfigSection,(control.key+".Enabled").c_str(),control.enabled);
  rats::config::Set(kConfigSection,(control.key+".Hotkey").c_str(),control.hotkey);
}
void ResetGraphicsControl(size_t index) {
  auto& control=graphics_controls[index];
  if(index==2)control.value=100;
  else if(index<kConsoleGraphicsControlBase)control.enabled=false;
  else {
    const auto& entry=console_graphics_settings[index-kConsoleGraphicsControlBase];
    if(entry.widget==GraphicsWidget::Unlock)control.enabled=false;
    else {
      if(!entry.original_valid)return;
      if(entry.text)entry.text->value=entry.text->baseline;
      else control.value=entry.baseline;
    }
  }
  ApplyGraphicsControl(index);
  if(index>=kConsoleGraphicsControlBase){ApplyLinkedCVars(index-kConsoleGraphicsControlBase,true);SaveCVars();}
}
#include "cvar_editor.inl"

void LoadEnhancerProfile(int profile){
    ++shortcut_revision;
    enhancer_profile=profile;kConfigSection=kProfileSections[profile];
    preset_update={};
    check_preset_categories=false;
    LoadBackgroundCursor(profile);
    ConfigureCursorEarlyLoad(background_cursor_requested);
    camera_enabled=profile!=0;
    disable_npc_fade=expand_windowed=hide_movement_prompt=false;
    camera_native_in_combat=camera_yield_scripted=false;
    if(!profile){
      ui_enabled=whole_ui_hidden=false;whole_ui_hotkey=0;hotkey_capture.Cancel();
      disable_camera_fade.store(false);disable_toon_outlines.store(false);wuwa::outline_strength::requested.store(1.f);
      camera_orbit_enabled=camera_motion_enabled=camera_config_enabled=camera_prevent_automatic=camera_disable_skill=camera_fov_enabled=false;
      camera_config_dirty=camera_motion_dirty=true;
      for(auto& control:graphics_controls){control.enabled=false;control.hotkey=0;}
      for(auto& entry:console_graphics_settings){
        entry.enabled=false;entry.refresh=entry.owned;entry.failed=false;entry.poll=false;
        if(entry.widget!=GraphicsWidget::Unlock)entry.removed=true;
      }
      for(auto& enabled:wuwa::fps::enabled)enabled.store(false);
      fps_hotkeys.fill(0);
      wuwa::fps::retry.store(true);QueueInheritance();
      return;
    }
    for(auto& group:hud_controls) {
      group.configured={};group.hotkey=0;group.hotkey_override=-1;
      if(HudMenuGroup(group)==8)group.configured.reveal_hover=true;
      LoadUiValue(group,"Transparency",&group.configured.transparency);
      group.configured.transparency=std::clamp(group.configured.transparency,0,100);
      LoadUiValue(group,"Mode",&group.configured.mode);
      LoadUiValue(group,"Hotkey",&group.hotkey);
      if(!wuwa::hotkeys::Valid(group.hotkey))group.hotkey=0;
      LoadUiValue(group,"IdleSeconds",&group.configured.delay_seconds);
      group.configured.mode=std::clamp(group.configured.mode,0,2);
      group.configured.delay_seconds=std::clamp(group.configured.delay_seconds,3,300);
      group.override_group=group.configured.mode!=0; // Preserve prior explicit per-element choices.
      LoadUiValue(group,"OverrideGroup",&group.override_group);
      LoadUiValue(group,"RevealHover",&group.configured.reveal_hover);
      LoadUiValue(group,"RevealNotification",&group.configured.reveal_notification);
      LoadUiValue(group,"RevealGroupHover",&group.configured.reveal_group_hover);
      LoadUiValue(group,"RevealQuestTextChange",&group.configured.reveal_quest);
      LoadUiValue(group,"RevealCombat",&group.configured.reveal_combat);
      LoadUiValue(group,"RevealMechFlight",&group.configured.reveal_mech_flight);
      LoadUiValue(group,"RevealMechCombat",&group.configured.reveal_mech_combat);
      LoadUiValue(group,"RevealChatUpdate",&group.configured.reveal_chat);
      LoadUiValue(group,"RevealConcertoFull",&group.configured.reveal_concerto);
      group.automatic=EffectiveRule(group);
      if(!settings_initialized && profile==1)SaveUiRule(group);
    }
    whole_ui_hidden=false;whole_ui_hotkey=0;ui_enabled=enhancer_profile!=0;
    camera_orbit_enabled=camera_motion_enabled=camera_config_enabled=camera_prevent_automatic=camera_disable_skill=camera_fov_enabled=false;
    camera_near_orbit=camera_far_orbit=camera_near_angle=camera_far_angle=camera_normal_fov=0;
    camera_near=.75f;camera_far=6;camera_near_height=camera_far_height=0;
    camera_config_dirty=camera_motion_dirty=true;camera_config_failed=camera_motion_failed=false;
    hotkey_capture.Cancel();

    rats::config::Get(kConfigSection,"UI.HideAll",whole_ui_hidden);
    rats::config::Get(kConfigSection,"UI.HideAllHotkey",whole_ui_hotkey);
    if(!wuwa::hotkeys::Valid(whole_ui_hotkey))whole_ui_hotkey=0;
    rats::config::Get(kConfigSection,"UI.Enabled",ui_enabled);
    expand_windowed=true;
    rats::config::Get(kConfigSection,"UI.HideMovementPrompt",hide_movement_prompt);
    rats::config::Get(kConfigSection,"Camera.DisableNpcFade",disable_npc_fade);
    rats::config::Get(kConfigSection,"Camera.NativeDuringCombat",camera_native_in_combat);
    rats::config::Get(kConfigSection,"Camera.GameCameraInCombat",camera_yield_scripted);
    rats::config::Get(kConfigSection,"Camera.OrbitEnabled",camera_orbit_enabled);
    rats::config::Get(kConfigSection,"Camera.NearOrbit",camera_near_orbit);
    rats::config::Get(kConfigSection,"Camera.FarOrbit",camera_far_orbit);
    camera_near_orbit=std::isfinite(camera_near_orbit)?std::clamp(camera_near_orbit,-45.f,45.f):0;
    camera_far_orbit=std::isfinite(camera_far_orbit)?std::clamp(camera_far_orbit,-45.f,45.f):0;
    rats::config::Get(kConfigSection,"Camera.MotionOverrides",camera_motion_enabled);
    rats::config::Get(kConfigSection,"Camera.NearAngle",camera_near_angle);
    rats::config::Get(kConfigSection,"Camera.FarAngle",camera_far_angle);
    camera_near_angle=std::isfinite(camera_near_angle)?std::clamp(camera_near_angle,-45.f,45.f):0;
    camera_far_angle=std::isfinite(camera_far_angle)?std::clamp(camera_far_angle,-45.f,45.f):0;
    rats::config::Get(kConfigSection,"Camera.NativeOverrides",camera_config_enabled);
    rats::config::Get(kConfigSection,"Camera.NearDistance",camera_near);
    rats::config::Get(kConfigSection,"Camera.FarDistance",camera_far);
    rats::config::Get(kConfigSection,"Camera.NearHeight",camera_near_height);
    rats::config::Get(kConfigSection,"Camera.FarHeight",camera_far_height);
    camera_near=std::isfinite(camera_near)?std::clamp(camera_near,0.2f,6.f):0.75f;
    camera_far=std::isfinite(camera_far)?std::clamp(camera_far,camera_near+0.1f,30.f):6.f;
    camera_near_height=std::isfinite(camera_near_height)?std::clamp(camera_near_height,-1.f,1.f):0.f;
    camera_far_height=std::isfinite(camera_far_height)?std::clamp(camera_far_height,-1.f,1.f):0.f;
    rats::config::Get(kConfigSection,"Camera.PreventAutomaticZoom",camera_prevent_automatic);
    rats::config::Get(kConfigSection,"Camera.DisableSkillCamera",camera_disable_skill);
    rats::config::Get(kConfigSection,"Camera.FovOverrides",camera_fov_enabled);
    rats::config::Get(kConfigSection,"Camera.NormalFov",camera_normal_fov);
    camera_normal_fov=std::isfinite(camera_normal_fov)?std::clamp(camera_normal_fov,0.f,120.f):0;
    // Older profiles lack a master switch. Preserve their active camera overrides.
    camera_enabled=camera_native_in_combat || camera_yield_scripted || camera_config_enabled ||
        camera_motion_enabled || camera_orbit_enabled || camera_prevent_automatic || camera_disable_skill || camera_fov_enabled;
    rats::config::Get(kConfigSection,"Camera.Enabled",camera_enabled);
    rats::config::Set(kConfigSection,"UI.Enabled",ui_enabled);
    for(size_t i=0;i<kConsoleGraphicsControlBase;++i) {
      auto& control=graphics_controls[i];
      control.enabled=false;control.hotkey=0;
      if(i==2){control.value=100;rats::config::Get(kConfigSection,(control.key+".Value").c_str(),control.value);}
      rats::config::Get(kConfigSection,control.key.c_str(),control.enabled);
      rats::config::Get(kConfigSection,(control.key+".Enabled").c_str(),control.enabled);
      rats::config::Get(kConfigSection,(control.key+".Hotkey").c_str(),control.hotkey);
      if(!wuwa::hotkeys::Valid(control.hotkey))control.hotkey=0;
      ApplyGraphicsControl(i);
    }
    const auto unlock=AddCVar("t.MaxFPS");
    console_graphics_settings[unlock].widget=GraphicsWidget::Unlock;
    auto& fps_control=graphics_controls[kConsoleGraphicsControlBase+unlock];
    fps_control.key="FPS.Unlock";fps_control.enabled=false;fps_control.hotkey=0;fps_control.value=0;
    rats::config::Get(kConfigSection,"FPS.Unlock.Enabled",fps_control.enabled);
    rats::config::Get(kConfigSection,"FPS.Unlock.Hotkey",fps_control.hotkey);
    if(!wuwa::hotkeys::Valid(fps_control.hotkey))fps_control.hotkey=0;
    ApplyGraphicsControl(kConsoleGraphicsControlBase+unlock);
    // Keep native ownership until the game thread has restored controls absent from the new slot.
    for(size_t i=0;i<console_graphics_settings.size();++i)
      if(console_graphics_settings[i].widget!=GraphicsWidget::Unlock)RemoveImportedControl(i);
    CompactRemovedCVars();
    LoadCVars(true);
    if(enhancer_profile==1)MigrateLegacyCVars();
    char key[128]{};size_t length=sizeof(key);
    rats::config::Get(kConfigSection,"Preset.Current",key,&length);
    current_preset_key=key;++cvar_setup_revision;
    check_preset_categories=current_preset_key.starts_with("alteria.");
    if(!settings_initialized && auto_presets)CheckAlteriaUpdates();
    else if(!alteria::Read().library)alteria::Refresh(false);
    if(camera_enabled && camera_config_enabled && !camera_config_event)render_refresh_needed=true;
    for(size_t i=0;i<3;++i){
      constexpr int defaults[]={120,240,60};int value=defaults[i];bool enabled=false;
      rats::config::Get(kConfigSection,kFpsLimitKeys[i],value);
      rats::config::Get(kConfigSection,(std::string(kFpsLimitKeys[i])+".Enabled").c_str(),enabled);
      fps_hotkeys[i]=0;
      rats::config::Get(kConfigSection,(std::string(kFpsLimitKeys[i])+".Hotkey").c_str(),fps_hotkeys[i]);
      if(!wuwa::hotkeys::Valid(fps_hotkeys[i]))fps_hotkeys[i]=0;
      wuwa::fps::limits[i].store(value<=0?0:std::clamp(value,15,i==2?120:480));wuwa::fps::enabled[i].store(enabled);
    }
    wuwa::fps::retry.store(true);
    QueueInheritance();
  }

void InitializeSettings(){
  if(settings_initialized)return;
  const std::lock_guard command_lock(probe::callback_mutex);
  hotkey_capture.warn_only=true;
  rats::config::Get(kPresetLibrarySection,auto_key,auto_presets);
  rats::config::Get(kPresetLibrarySection,"Windowed.Resolution",windowed_resolution);
    for(const auto& rule:kNamedHudRules) {
      if(std::string_view(rule.asset)=="SP_FightIconTime" || std::string_view(rule.asset)=="SP_IconAim" || std::string_view(rule.asset)=="SP_IconLock")continue;
      auto existing=std::find_if(hud_controls.begin(),hud_controls.end(),[&](const auto& group){return group.label==rule.label;});
      if(existing==hud_controls.end())hud_controls.push_back({rule.label,{std::string("@icon:")+rule.asset}});
      else existing->paths.push_back(std::string("@icon:")+rule.asset);
    }
    for(const char* layout:{"keyboard","controller"})for(unsigned slot=1;slot<=4;++slot)
      hud_controls.push_back({"Party portrait "+std::to_string(slot)+" ("+layout+")",{"@party:"+std::string(layout)+":"+std::to_string(slot)}});
    hud_controls.push_back({"Connection / Account defaults",{"@defaults"}});
    hud_controls.push_back({"Story buttons",{"@defaults"}});
    hud_controls.push_back({"Story dialogue",{"@defaults"}});
    hud_controls.push_back({"Controller camera prompts",{"@ui-action:8"}});
    hud_controls.push_back({"Shortcut background",{"@ui-action:7"}});
    hud_controls.push_back({"Activity shortcut",{"@ui-action:16"}});
    hud_controls.push_back({"Other controller prompts",{"@ui-action:11"}});
    hud_controls.push_back({"Quest markers",{"@ui-action:10"}});
    hud_controls.push_back({"Video skip button",{"@ui-action:22"}});
    for(const auto& rule:kStoryHudRules) {
      auto existing=std::find_if(hud_controls.begin(),hud_controls.end(),[&](const auto& group){return group.label==rule.label;});
      if(existing==hud_controls.end())hud_controls.push_back({rule.label,{std::string(kStoryHudRoot)+rule.path}});
      else existing->paths.push_back(std::string(kStoryHudRoot)+rule.path);
    }
  default_controls.fill(-1);
  for(size_t i=0;i<hud_controls.size();++i) {
    auto& item=hud_controls[i];
    item.category=HudMenuGroup(item);
    if(item.label==kDefaultControls[item.category])default_controls[item.category]=static_cast<int>(i);
  }
  int profile=1;
  rats::config::Get(kPresetLibrarySection,"Enhancer.Preset",profile);
  LoadEnhancerProfile(std::clamp(profile,0,3));
  settings_initialized=true;
}

#include "cpu_timing.inl"
#include "camera.inl"

void Draw(reshade::api::effect_runtime* runtime) {
  wuwa::cpu_timing::Scope timing(wuwa::cpu_timing::Feature::Overlay);
  // Follow ReShade's language and its CJK font selection. No polling outside the menu.
  static ULONGLONG next_language_check=0;
  if(GetTickCount64()>=next_language_check) {
    next_language_check=GetTickCount64()+1000;
    char language[LOCALE_NAME_MAX_LENGTH]{};
    size_t length=sizeof(language);
    reshade::get_config_value(nullptr,"OVERLAY","Language",language,&length);
    if(!language[0]) {
      ULONG count=0,size=0;
      if(GetThreadPreferredUILanguages(MUI_LANGUAGE_NAME|MUI_UI_FALLBACK,&count,nullptr,&size) && size) {
        std::vector<wchar_t> languages(size);
        if(GetThreadPreferredUILanguages(MUI_LANGUAGE_NAME|MUI_UI_FALLBACK,&count,languages.data(),&size) && count)
          WideCharToMultiByte(CP_UTF8,0,languages.data(),-1,language,sizeof(language),nullptr,nullptr);
      }
    }
    i18n::chinese=i18n::SimplifiedTag(language);
  }
  static int page=0;
  static char search[128]{};
  if(!settings_initialized) {
    const std::lock_guard snapshot_lock(snapshot_mutex);
    InitializeSettings();
  }

  ImGui::PushFont(nullptr,ImGui::GetStyle().FontSizeBase);
  if(!appearance::owner.load())appearance::Init(runtime);
  const auto theme=appearance::Prepare(runtime);
  const skin::Scope appearance_scope(appearance::active && appearance::owner.load()==runtime?&theme:nullptr);
  rats::ui::Frame frame;
  DrawAlteriaConflict();
  const auto matches=[&](const std::string& name){return i18n::Matches(name,search);};
  constexpr const char* profile_names[]={"Off","Preset #1","Preset #2","Preset #3"};
  int selected_profile=enhancer_profile;
  skin::SettingLabel(i18n::Tr("Preset"),skin::current ? 8.f : 12.f);
  if(skin::SliderInt("###Preset",&selected_profile,0,3,i18n::Tr(profile_names[enhancer_profile]),ImGuiSliderFlags_NoInput)){
    {
      const std::lock_guard snapshot_lock(snapshot_mutex);
      const std::lock_guard command_lock(probe::callback_mutex);
      LoadEnhancerProfile(selected_profile);
    }
    if(appearance::active!=(appearance::enabled && selected_profile!=0))appearance::Configure();
    rats::config::Set(kPresetLibrarySection,"Enhancer.Preset",selected_profile);
  }
  rats::ui::SystemExtensions extra;
  extra.translate = i18n::Tr;
  extra.matches = i18n::Matches;
  extra.runtime_rows = DrawGameRuntime;
  extra.component_rows = DrawGameComponents;
  extra.credit_rows = DrawGameCredits;
  extra.runtime_search = "Frame generation shutdown fix LGUI HDR compositing precompilation UI visibility hooks RenoDX Wuthering Waves";
  extra.credit_search = "spiwar wuwano Alfred pennyone4444 Chinese translation";
  extra.after_runtime_search = "Performance CPU timings measure capture";
  extra.after_runtime = [] { skin::SeparatorText(i18n::Tr("Performance")); DrawCpuTimings(); };
  if (!enhancer_profile) {
    int system_page = 0;
    const rats::ui::Page tabs[] = {{i18n::Label("System & About"), 0xA6B1C2,true,skin::Glyph::Compass}};
    if (skin::current) {
      ImGui::SetNextItemWidth(-1.f);
      skin::SearchField("##search",i18n::Tr("Search this page..."),search,sizeof(search));
    } else rats::ui::Navigation(system_page, search, tabs, i18n::Tr("Search this page..."), i18n::Label("Clear search"));
    extra.after_runtime = nullptr;
    if (!rats::ui::SystemPage(runtime, search, extra))
      ImGui::TextDisabled("%s", i18n::Tr("No matching information"));
    ImGui::PopFont();
    return;
  }
  const rats::ui::Page pages[] = {
    {i18n::Label("System & About"),0xA6B1C2,true,skin::Glyph::Compass}, {i18n::Label("UI"),0x4EA8DE,true,skin::Glyph::Eye},
    {i18n::Label("Graphics"),0x77B99A,true,skin::Glyph::Display}, {i18n::Label("FPS"),0xD8B46A,true,skin::Glyph::Sound},
    {i18n::Label("CVars"),0xAE91D5,true,skin::Glyph::Sliders}, {i18n::Label("Camera"),0x71B8C2,true,skin::Glyph::Camera},
    {i18n::Label("Input"),0xBD987C,true,skin::Glyph::Input}
  };
  const bool settings_child=skin::current && settings::Pages(page,search,pages);
  if(!skin::current)
    rats::ui::Navigation(page,search,pages,i18n::Tr("Search all settings..."),i18n::Label("Clear search"));
  if(page==1 || search[0])ui_menu_binding_until.store(GetTickCount64()+500);

  bool found_section=false;
  const auto section=[&](const char* name,int section_page,bool found){
    if(search[0]) {if(!found)return false;ImGui::SetNextItemOpen(true,ImGuiCond_Always);}
    else if(page!=section_page)return false;
    found_section=true;
    skin::SeparatorText(i18n::Tr(name));
    return true;
  };
  if(section("Mouse",6,matches("Input Mouse Keep cursor free when unfocused"))){
    if(skin::SettingCheckbox(i18n::Label("Keep cursor free when unfocused"),&background_cursor_requested)){
      wuwa::background_cursor::Set(background_cursor_requested);
      ConfigureCursorEarlyLoad(background_cursor_requested);
      rats::config::Set(kConfigSection,"System.BackgroundCursor",background_cursor_requested);
    }
    ImGui::SetItemTooltip("%s",i18n::Tr("Prevent WuWa from forcing the cursor into its window while the game is out of focus."));
    if(background_cursor_requested && !wuwa::background_cursor::enabled.load())ImGui::TextDisabled("%s",i18n::Tr("Unavailable for this session."));
  }
  if (page == 0 || search[0]) {
    found_section |= rats::ui::SystemPage(runtime, search, extra);
  }
  if(section("FPS",3,matches("FPS Unlock Limit Frame generation Background"))) {
    {
      bool enabled=false,failed=false;
      {const std::lock_guard lock(probe::callback_mutex);enabled=graphics_controls[kConsoleGraphicsControlBase].enabled;failed=console_graphics_settings[0].failed;}
      BeginGraphicsRow(kConsoleGraphicsControlBase);
      if(skin::SettingCheckbox(i18n::Label("Unlock FPS"),&enabled)){const std::lock_guard lock(probe::callback_mutex);graphics_controls[kConsoleGraphicsControlBase].enabled=enabled;ApplyGraphicsControl(kConsoleGraphicsControlBase);}
      DrawGraphicsHotkey(kConsoleGraphicsControlBase);
      if(failed)ImGui::TextUnformatted(i18n::Tr("Unavailable for this session."));
    }
    constexpr auto& names=kFpsLimitLabels;
    constexpr int defaults[]={120,240,60};
    for(size_t i=0;i<3;++i){
      ImGui::PushID(static_cast<int>(i));
      ImGui::BeginTable("fps_limit",3,ImGuiTableFlags_SizingStretchProp);
      ImGui::TableSetupColumn(i18n::Label("Setting"),ImGuiTableColumnFlags_WidthStretch);
      ImGui::TableSetupColumn(i18n::Label("Reset"),ImGuiTableColumnFlags_WidthFixed,ImGui::GetFrameHeight());
      ImGui::TableSetupColumn(i18n::Label("Shortcut"),ImGuiTableColumnFlags_WidthFixed,96.f);
      ImGui::TableNextRow();ImGui::TableNextColumn();
      bool enabled=wuwa::fps::enabled[i].load();int value=wuwa::fps::limits[i].load();uint32_t chord=0;
      {const std::lock_guard lock(probe::callback_mutex);chord=fps_hotkeys[i];}
      bool changed=skin::Checkbox("##enabled",&enabled);ImGui::SameLine();
      skin::SettingLabel(i18n::Tr(names[i]),9.f);
      changed|=skin::SliderInt(("###"+std::string(names[i])).c_str(),&value,0,i==2?120:480,i18n::Tr(value?"%d FPS":"Off"),ImGuiSliderFlags_AlwaysClamp);
      ImGui::SetItemTooltip(i18n::Tr("%s"),i18n::Tr(i==0?"Limit without active frame generation.":i==1?"Limit total FPS, including DLSS-generated frames.":"Limit while the game is in the background."));
      ImGui::TableNextColumn();if(DrawResetCircle("Reset value.")){value=defaults[i];changed=true;}
      if(changed){
        const std::lock_guard lock(probe::callback_mutex);
        value=value<=0?0:std::max(15,value);wuwa::fps::limits[i].store(value);wuwa::fps::enabled[i].store(enabled);wuwa::fps::retry.store(true);
        SaveFpsControl(i);
      }
      ImGui::TableNextColumn();DrawHotkeyBinding(kFpsHotkeyBase+static_cast<int>(i),chord);
      ImGui::EndTable();ImGui::PopID();
    }
    if(wuwa::fps::enabled[1].load()) {
      if(!wuwa::fps::available.load())ImGui::TextUnformatted(i18n::Tr("Frame generation pacing unavailable."));
      else if(!wuwa::fps::observed.load())ImGui::TextUnformatted(i18n::Tr("Toggle DLSS frame generation once to detect its state."));
      else if(wuwa::fps::generation.load() && !wuwa::fps::frames_observed.load())ImGui::TextUnformatted(i18n::Tr("Waiting for frame generation input."));
    }
  }
  if(section("CVars",4,true)) {
    DrawCVarPage(search);
  }
  if(page==5 || search[0])found_section|=DrawCameraControls(search);
  if(section("Outlines",2,matches("toon character outlines strength width"))) {
    bool disabled=false,enabled=false,failed=false,installed=false;
    float strength=100;std::string status;
    {const std::lock_guard lock(probe::callback_mutex);
      disabled=graphics_controls[1].enabled;enabled=graphics_controls[2].enabled;strength=static_cast<float>(graphics_controls[2].value);
      failed=outline_hook_failed;installed=outline_hook_installed;status=outline_strength_error;
    }
    BeginGraphicsRow(1);
    if(skin::SettingCheckbox(i18n::Label("Disable toon outlines"),&disabled)){const std::lock_guard lock(probe::callback_mutex);graphics_controls[1].enabled=disabled;ApplyGraphicsControl(1);}
    ImGui::SetItemTooltip("%s",i18n::Tr("Hide toon outlines."));
    DrawGraphicsHotkey(1);
    if(failed)ImGui::TextUnformatted(i18n::Tr("Unavailable for this session."));
    else if(disabled && !installed)ImGui::TextDisabled("%s",i18n::Tr("Applying..."));
    BeginGraphicsRow(2);
    bool changed=skin::Checkbox("##enabled",&enabled);
    ImGui::SameLine();
    skin::SettingLabel(i18n::Tr("Outline strength"),9.f);
    changed|=skin::SliderFloat("###Outline strength",&strength,0.f,200.f,i18n::Tr("%.0f%%"));
    ImGui::SetItemTooltip(i18n::Tr("Adjust toon outline width. %d%% is the game default."),100);
    if(changed){const std::lock_guard lock(probe::callback_mutex);graphics_controls[2].enabled=enabled;graphics_controls[2].value=strength;ApplyGraphicsControl(2);}
    DrawGraphicsHotkey(2);
    if(enabled && strength!=100.f && !(strength==0.f && installed) && !wuwa::outline_strength::installed.load()) {
      if(!status.empty())ImGui::TextDisabled(i18n::Tr("Unavailable: %s"),i18n::Tr(status.c_str()));
      else ImGui::TextDisabled("%s",i18n::Tr("Applying..."));
    }

  }
  bool any=matches("Hide UI Hotkey Hide walk/run notification movement prompt") || matches("Walk/run notification") || matches("System HUD");
  for(const auto& group:hud_controls)any|=matches("UI Visibility Auto-Hide "+group.label);
  if((page==1 && !search[0]) || (search[0] && (matches("Overlay appearance") || matches("Use WuWa theme") ||
     matches("Header artwork") || matches("Asset browser")))){
    found_section=true;
    if(search[0])ImGui::SetNextItemOpen(true,ImGuiCond_Always);
    appearance::Draw();
  }
  if(section("UI Visibility",1,any)) {
    rats::ui::VisibilityMenu controls;
    controls.control_tint=skin::current ? 0 : pages[1].tint;
    {const std::lock_guard lock(probe::callback_mutex);
      controls.enabled=ui_enabled;controls.hidden=whole_ui_hidden;
      if(whole_ui_hidden && camera_motion_binding.ui_roots_checked && !camera_motion_binding.ui_roots)
        controls.status="Unavailable for this session.";
    }
    controls.translate=i18n::Tr;controls.label=i18n::Label;
    controls.set_enabled=[](bool enabled){const std::lock_guard lock(probe::callback_mutex);ui_enabled=enabled;
      rats::config::Set(kConfigSection,"UI.Enabled",ui_enabled);QueueInheritance();};
    controls.set_hidden=[](bool hidden){const std::lock_guard lock(probe::callback_mutex);whole_ui_hidden=hidden;SaveWholeUiSettings();};
    controls.draw_hotkey=[](){
      uint32_t chord;
      {const std::lock_guard lock(probe::callback_mutex);chord=whole_ui_hotkey;}
      DrawHotkeyBinding(-1,chord);
    };
    controls.draw_widgets=DrawHudEditor;
    controls.reset=[](){const std::lock_guard lock(probe::callback_mutex);
      for(auto& item:hud_controls){item.configured={};item.override_group=false;item.hotkey=0;item.hotkey_override=-1;SaveUiRule(item);}
      hide_movement_prompt=false;rats::config::Set(kConfigSection,"UI.HideMovementPrompt",false);
      whole_ui_hidden=false;whole_ui_hotkey=0;hotkey_capture.Cancel();SaveWholeUiSettings();QueueInheritance();};
    rats::ui::DrawVisibilityMenu(controls);
  }
  if(!found_section)ImGui::TextWrapped("%s",i18n::Tr("No matching settings. Try minimap, party or UI."));
  if(settings_child)ImGui::EndChild();
  ImGui::PopFont();
}
