// SPDX-License-Identifier: MIT
// WuWa retains its own validated native backend; no Unity code is imported.
constexpr const char* kPresetLibrarySection="wuwa-enhancer";
constexpr const char* kProfileSections[]={"wuwa-enhancer-off",kPresetLibrarySection,"wuwa-enhancer-preset2","wuwa-enhancer-preset3"};
int enhancer_profile=1;
const char* kConfigSection=kPresetLibrarySection;
bool background_cursor_requested=false;
// ReShade normally loads addons at graphics-device creation, after WuWa's splash.
void ConfigureCursorEarlyLoad(bool requested){
  constexpr char filename[]="renodx-wuwa-enhancer.addon64";
  constexpr char key[]="LoadFromDllMain";
  size_t size=0;
  std::string list;
  if(reshade::get_config_value(nullptr,"ADDON",key,nullptr,&size)){
    list.resize(size);
    if(!reshade::get_config_value(nullptr,"ADDON",key,list.data(),&size))return;
    list.resize(size);
  }
  std::string updated;
  bool found=false;
  for(size_t pos=0;pos<list.size();){
    const auto end=list.find('\0',pos);
    const auto entry=list.substr(pos,end-pos);
    if(_stricmp(entry.c_str(),filename)==0)found=true;
    else if(!entry.empty()){updated+=entry;updated.push_back('\0');}
    if(end==list.npos)break;
    pos=end+1;
  }
  if(found==requested)return;
  // Keep the other addons in their existing order.
  if(requested)updated.append(filename,sizeof(filename));
  reshade::set_config_value(nullptr,"ADDON",key,updated.empty()?nullptr:updated.data(),updated.size());
}
void LoadBackgroundCursor(int profile){
  background_cursor_requested=false;
  if(profile)reshade::get_config_value(nullptr,kProfileSections[profile],"System.BackgroundCursor",background_cursor_requested);
  wuwa::background_cursor::Set(background_cursor_requested);
}
void InitializeBackgroundCursor(){
  int profile=1;
  reshade::get_config_value(nullptr,kPresetLibrarySection,"Enhancer.Preset",profile);
  LoadBackgroundCursor(std::clamp(profile,0,3));
}
template<class T> void LoadUiValue(const HudControl& group,const char* field,T* value) {
  const auto legacy=std::string("WuWaEnhancer.UI.")+(group.label=="WavesLine"?"Terminal / phone menu":group.label);
  if(enhancer_profile==1)reshade::get_config_value(nullptr,legacy.c_str(),field,*value);
  if(group.label=="Controller camera prompts")reshade::get_config_value(nullptr,kConfigSection,(std::string("UI.Camera prompts.")+field).c_str(),*value);
  if(group.label=="Other controller prompts")reshade::get_config_value(nullptr,kConfigSection,(std::string("UI.Controller story buttons.")+field).c_str(),*value);
  if(group.label=="Shortcut background") {
    reshade::get_config_value(nullptr,kConfigSection,(std::string("UI.Menu notifications.")+field).c_str(),*value);
    reshade::get_config_value(nullptr,kConfigSection,(std::string("UI.Controller shortcuts.")+field).c_str(),*value);
  }
  reshade::get_config_value(nullptr,kConfigSection,("UI."+group.label+"."+field).c_str(),*value);
}
void SaveUiRule(const HudControl& group) {
  reshade::set_config_value(nullptr,kConfigSection,("UI."+group.label+".Hotkey").c_str(),group.hotkey);
  reshade::set_config_value(nullptr,kConfigSection,("UI."+group.label+".Transparency").c_str(),group.configured.transparency);
  reshade::set_config_value(nullptr,kConfigSection,("UI."+group.label+".Mode").c_str(),group.configured.mode);
  reshade::set_config_value(nullptr,kConfigSection,("UI."+group.label+".IdleSeconds").c_str(),group.configured.delay_seconds);
  reshade::set_config_value(nullptr,kConfigSection,("UI."+group.label+".OverrideGroup").c_str(),group.override_group);
  reshade::set_config_value(nullptr,kConfigSection,("UI."+group.label+".RevealHover").c_str(),group.configured.reveal_hover);
  reshade::set_config_value(nullptr,kConfigSection,("UI."+group.label+".RevealNotification").c_str(),group.configured.reveal_notification);
  reshade::set_config_value(nullptr,kConfigSection,("UI."+group.label+".RevealGroupHover").c_str(),group.configured.reveal_group_hover);
  reshade::set_config_value(nullptr,kConfigSection,("UI."+group.label+".RevealQuestTextChange").c_str(),group.configured.reveal_quest);
  reshade::set_config_value(nullptr,kConfigSection,("UI."+group.label+".RevealCombat").c_str(),group.configured.reveal_combat);
  reshade::set_config_value(nullptr,kConfigSection,("UI."+group.label+".RevealChatUpdate").c_str(),group.configured.reveal_chat);
  reshade::set_config_value(nullptr,kConfigSection,("UI."+group.label+".RevealConcertoFull").c_str(),group.configured.reveal_concerto);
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
  reshade::set_config_value(nullptr,kConfigSection,"UI.HideAll",whole_ui_hidden);
  reshade::set_config_value(nullptr,kConfigSection,"UI.HideAllHotkey",whole_ui_hotkey);
}
void SaveFpsControl(size_t index) {
  reshade::set_config_value(nullptr,kConfigSection,kFpsLimitKeys[index],wuwa::fps::limits[index].load());
  reshade::set_config_value(nullptr,kConfigSection,(std::string(kFpsLimitKeys[index])+".Enabled").c_str(),wuwa::fps::enabled[index].load());
  reshade::set_config_value(nullptr,kConfigSection,(std::string(kFpsLimitKeys[index])+".Hotkey").c_str(),fps_hotkeys[index]);
}
inline std::string FormatDriverVersion(uint32_t vendor, uint64_t windows_version, uint32_t nvidia_version = 0) {
  const char* name = vendor == 0x10de ? "NVIDIA " : vendor == 0x1002 ? "AMD " : vendor == 0x8086 ? "Intel " : "";
  char text[96];
  if (vendor == 0x10de) {
    if (!nvidia_version && windows_version)
      nvidia_version = ((windows_version >> 16) & 0xffff) % 10 * 10000 + (windows_version & 0xffff);
    if (nvidia_version) {
      std::snprintf(text, sizeof(text), "%s%u.%02u", name, nvidia_version / 100, nvidia_version % 100);
      return text;
    }
  }
  if (!windows_version) return std::string(name) + "Unavailable";
  std::snprintf(text, sizeof(text), "%s%u.%u.%u.%u", name,
                unsigned((windows_version >> 48) & 0xffff), unsigned((windows_version >> 32) & 0xffff),
                unsigned((windows_version >> 16) & 0xffff), unsigned(windows_version & 0xffff));
  return text;
}
inline std::string DriverVersion(reshade::api::device* device) {
  if (device == nullptr) return "Unavailable";
  uint32_t vendor = 0, reported = 0;
  device->get_property(reshade::api::device_properties::vendor_id, &vendor);
  if (vendor == 0x10de && device->get_property(reshade::api::device_properties::driver_version, &reported) && reported)
    return FormatDriverVersion(vendor, 0, reported);

  static const HMODULE dxgi = LoadLibraryExW(L"dxgi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
  if (dxgi != nullptr) {
    const auto create_factory = reinterpret_cast<HRESULT(WINAPI*)(REFIID, void**)>(GetProcAddress(dxgi, "CreateDXGIFactory1"));
    LUID luid = {};
    Microsoft::WRL::ComPtr<IDXGIFactory4> factory;
    Microsoft::WRL::ComPtr<IDXGIAdapter> adapter;
    LARGE_INTEGER version = {};
    if (create_factory != nullptr
        && device->get_property(reshade::api::device_properties::adapter_luid, &luid)
        && SUCCEEDED(create_factory(IID_PPV_ARGS(&factory)))
        && SUCCEEDED(factory->EnumAdapterByLuid(luid, IID_PPV_ARGS(&adapter)))
        && SUCCEEDED(adapter->CheckInterfaceSupport(__uuidof(IDXGIDevice), &version))
        && version.QuadPart != 0) {
      return FormatDriverVersion(vendor, static_cast<uint64_t>(version.QuadPart));
    }
  }
  return FormatDriverVersion(vendor, 0);
}


inline std::string LoadedVersion(HMODULE module) {
  if (module == nullptr) return "Not loaded";
  const HRSRC resource = FindResourceW(module, MAKEINTRESOURCEW(VS_VERSION_INFO), MAKEINTRESOURCEW(16));
  if (resource == nullptr) return "Loaded (version unavailable)";
  const DWORD size = SizeofResource(module, resource);
  const auto* bytes = static_cast<const unsigned char*>(LockResource(LoadResource(module, resource)));
  constexpr wchar_t key[] = L"VS_VERSION_INFO";
  constexpr size_t value_offset = (6 + sizeof(key) + 3) & ~size_t(3);
  if (bytes == nullptr || size < value_offset + sizeof(VS_FIXEDFILEINFO)) return "Loaded (version unavailable)";
  std::array<WORD, 3> header;
  std::memcpy(header.data(), bytes, sizeof(header));
  if (header[0] > size || header[0] < value_offset + sizeof(VS_FIXEDFILEINFO)
      || header[1] < sizeof(VS_FIXEDFILEINFO) || header[2] != 0
      || std::memcmp(bytes + 6, key, sizeof(key)) != 0) return "Loaded (version unavailable)";
  VS_FIXEDFILEINFO version;
  std::memcpy(&version, bytes + value_offset, sizeof(version));
  if (version.dwSignature != VS_FFI_SIGNATURE) return "Loaded (version unavailable)";
  return std::to_string(HIWORD(version.dwFileVersionMS)) + "."
         + std::to_string(LOWORD(version.dwFileVersionMS)) + "."
         + std::to_string(HIWORD(version.dwFileVersionLS)) + "."
         + std::to_string(LOWORD(version.dwFileVersionLS));
}

ImVec4 TintColor(ImGuiCol style, uint32_t tint) {
  const auto accent = ImVec4(((tint >> 16) & 255) / 255.f, ((tint >> 8) & 255) / 255.f, (tint & 255) / 255.f, 1.f);
  auto color = ImGui::GetStyleColorVec4(style);
  float hue, saturation, value, accent_hue, accent_saturation, accent_value;
  ImGui::ColorConvertRGBtoHSV(accent.x, accent.y, accent.z, accent_hue, accent_saturation, accent_value);
  ImGui::ColorConvertRGBtoHSV(color.x, color.y, color.z, hue, saturation, value);
  ImGui::ColorConvertHSVtoRGB(accent_hue, saturation, value, color.x, color.y, color.z);
  return color;
}

bool DrawLink(const char* label, const char* base, const char* path, uint32_t color, int remaining) {
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 5.f);
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.f);
  ImGui::PushStyleColor(ImGuiCol_Border, TintColor(ImGuiCol_SliderGrab, color));
  ImGui::PushStyleColor(ImGuiCol_Button, TintColor(ImGuiCol_Button, color));
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, TintColor(ImGuiCol_ButtonHovered, color));
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, TintColor(ImGuiCol_ButtonActive, color));
  const float width = std::max(1.f, (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x * (remaining - 1)) / remaining);
  if (ImGui::Button(i18n::Label(label), ImVec2(width, ImGui::GetFrameHeight() + 12.f))) {
    const std::string url=std::string(base)+path;
    ShellExecuteA(nullptr,"open",url.c_str(),nullptr,nullptr,SW_SHOWNORMAL);
  }
  ImGui::PopStyleColor(4);
  ImGui::PopStyleVar(2);
  return false;
}

void DrawRuntimeInfoRow(const char* label,const char* value,const char* help=nullptr) {
  static ImGuiID copied_row=0;
  static double copied_until=0;
  const char* displayed_value=i18n::Tr(value);
  ImGui::TableNextRow();
  for(const char* text:{i18n::Tr(label),displayed_value}){
    ImGui::TableNextColumn();
    ImGui::TextWrapped("%s",text);
    if(!ImGui::IsItemHovered())continue;
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    const auto row=ImGui::GetID(label);
    if(ImGui::IsItemClicked(ImGuiMouseButton_Left)){
      ImGui::SetClipboardText(displayed_value);
      copied_row=row;
      copied_until=ImGui::GetTime()+1.5;
    }
    const char* hint=i18n::Tr(copied_row==row && ImGui::GetTime()<copied_until?"Copied":"Click to copy");
    if(help)ImGui::SetTooltip("%s\n\n%s",i18n::Tr(help),hint);
    else ImGui::SetTooltip("%s",hint);
  }
}

void DrawRuntime(reshade::api::effect_runtime* runtime) {
  if(ImGui::BeginTable("runtime",2,ImGuiTableFlags_SizingStretchProp|ImGuiTableFlags_NoSavedSettings)) {
    ImGui::TableSetupColumn(i18n::Label("Property"),ImGuiTableColumnFlags_WidthStretch,.55f);
    ImGui::TableSetupColumn(i18n::Label("Value"),ImGuiTableColumnFlags_WidthStretch,.45f);
    auto* device=runtime?runtime->get_device():nullptr;
    static std::array<char,256> gpu{};
    static reshade::api::device* driver_device=nullptr;
    static std::string driver="Unavailable";
    if(driver_device!=device){
      driver_device=device;driver=DriverVersion(device);gpu.fill(0);
      if(device)device->get_property(reshade::api::device_properties::description,gpu.data());
      gpu.back()=0;
    }
    DrawRuntimeInfoRow("GPU",gpu[0]?gpu.data():"Unavailable");
    DrawRuntimeInfoRow("GPU Driver",driver.c_str());
    DrawRuntimeInfoRow("Graphics API",!device?"Unavailable":device->get_api()==reshade::api::device_api::d3d12?"DX12":device->get_api()==reshade::api::device_api::d3d11?"DX11":device->get_api()==reshade::api::device_api::vulkan?"Vulkan":"Other");
    uint32_t width=0,height=0;
    if(runtime)runtime->get_screenshot_width_and_height(&width,&height);
    DrawRuntimeInfoRow("Resolution",(std::to_string(width)+" x "+std::to_string(height)).c_str());
    DrawRuntimeInfoRow("Frame generation shutdown fix",shutdown_compat::runtime_status.load(std::memory_order_relaxed));
    DrawRuntimeInfoRow("LGUI HDR compositing",wuwa::hdr::status.load(std::memory_order_relaxed));
    DrawRuntimeInfoRow("HDR precompilation",wuwa::pipeline_cache::status.load(std::memory_order_relaxed),
        "Reports this launch only. A ready hook may remain unused when startup precompilation is skipped; it does not verify the saved cache.");
    if(wuwa::pipeline_cache::added.load(std::memory_order_relaxed) || wuwa::pipeline_cache::rejected.load(std::memory_order_relaxed))
      DrawRuntimeInfoRow("HDR pipelines submitted",(std::to_string(wuwa::pipeline_cache::added.load(std::memory_order_relaxed))+" ("+std::to_string(wuwa::pipeline_cache::shader_count.load(std::memory_order_relaxed))+" shader variants, "+std::to_string(wuwa::pipeline_cache::rejected.load(std::memory_order_relaxed))+" rejected)").c_str());
    DrawRuntimeInfoRow("UI visibility hooks",ui_hook_status.load(std::memory_order_relaxed));
    ImGui::EndTable();
  }
  if(ImGui::BeginTable("modules",2,ImGuiTableFlags_RowBg|ImGuiTableFlags_SizingStretchProp|ImGuiTableFlags_NoSavedSettings)) {
    ImGui::TableSetupColumn(i18n::Label("Component"),ImGuiTableColumnFlags_WidthStretch,.55f);
    ImGui::TableSetupColumn(i18n::Label("Version"),ImGuiTableColumnFlags_WidthStretch,.45f);
    ImGui::TableHeadersRow();
    static std::array<HMODULE,3> modules{};
    static std::array<std::string,3> versions{};
    static uint64_t refreshed=0;
    const auto now=GetTickCount64();
    if(!refreshed || now-refreshed>=1000) {
      size_t index=0;
      for(const auto& component:std::array<std::pair<const char*,HMODULE>,3>{{
        {"WuWa Enhancer",reshade::internal::get_current_module_handle()},
        {"ReShade",reshade::internal::get_reshade_module_handle()},
          {"RenoDX Wuthering Waves",GetModuleHandleW(L"renodx-wutheringwaves.addon64")}}}) {
        if(!refreshed || modules[index]!=component.second) {
          modules[index]=component.second;
          versions[index]=index==0?std::string(kEnhancerVersion):LoadedVersion(component.second);
        }
        ++index;
      }
      refreshed=now;
    }
    constexpr const char* labels[]={"WuWa Enhancer","ReShade","RenoDX Wuthering Waves"};
    for(size_t index=0;index<versions.size();++index)DrawRuntimeInfoRow(labels[index],versions[index].c_str());
    ImGui::EndTable();
  }
}
#include "hud_editor.inl"

#include "cvar_config.inl"
#include "cvar_migration.inl"
void ApplyGraphicsControl(size_t index) {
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
    wuwa::outline_strength::requested.store(control.enabled?static_cast<float>(control.value*.01):1.f);
    reshade::set_config_value(nullptr,kConfigSection,(control.key+".Value").c_str(),control.value);
  } else {
    auto& entry=console_graphics_settings[index-kConsoleGraphicsControlBase];
    entry.enabled=control.enabled;
    if(entry.combined)entry.group_value=control.value;else entry.value=control.value;
    entry.value_valid=true;
    entry.refresh=true;entry.failed=false;
    if(entry.widget!=GraphicsWidget::Unlock){ApplyLinkedCVars(index-kConsoleGraphicsControlBase);SaveCVars();return;}
  }
  reshade::set_config_value(nullptr,kConfigSection,control.key.c_str(),control.enabled);
  reshade::set_config_value(nullptr,kConfigSection,(control.key+".Enabled").c_str(),control.enabled);
  reshade::set_config_value(nullptr,kConfigSection,(control.key+".Hotkey").c_str(),control.hotkey);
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
    enhancer_profile=profile;kConfigSection=kProfileSections[profile];
    LoadBackgroundCursor(profile);
    ConfigureCursorEarlyLoad(background_cursor_requested);
    camera_native_in_combat=camera_yield_scripted=false;
    if(!profile){
      ui_enabled=whole_ui_hidden=false;whole_ui_hotkey=0;hotkey_capture=-2;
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
    hotkey_capture=-2;

    reshade::get_config_value(nullptr,kConfigSection,"UI.HideAll",whole_ui_hidden);
    reshade::get_config_value(nullptr,kConfigSection,"UI.HideAllHotkey",whole_ui_hotkey);
    if(!wuwa::hotkeys::Valid(whole_ui_hotkey))whole_ui_hotkey=0;
    reshade::get_config_value(nullptr,kConfigSection,"UI.Enabled",ui_enabled);
    reshade::get_config_value(nullptr,kConfigSection,"Camera.NativeDuringCombat",camera_native_in_combat);
    reshade::get_config_value(nullptr,kConfigSection,"Camera.GameCameraInCombat",camera_yield_scripted);
    reshade::get_config_value(nullptr,kConfigSection,"Camera.OrbitEnabled",camera_orbit_enabled);
    reshade::get_config_value(nullptr,kConfigSection,"Camera.NearOrbit",camera_near_orbit);
    reshade::get_config_value(nullptr,kConfigSection,"Camera.FarOrbit",camera_far_orbit);
    camera_near_orbit=std::isfinite(camera_near_orbit)?std::clamp(camera_near_orbit,-45.f,45.f):0;
    camera_far_orbit=std::isfinite(camera_far_orbit)?std::clamp(camera_far_orbit,-45.f,45.f):0;
    reshade::get_config_value(nullptr,kConfigSection,"Camera.MotionOverrides",camera_motion_enabled);
    reshade::get_config_value(nullptr,kConfigSection,"Camera.NearAngle",camera_near_angle);
    reshade::get_config_value(nullptr,kConfigSection,"Camera.FarAngle",camera_far_angle);
    camera_near_angle=std::isfinite(camera_near_angle)?std::clamp(camera_near_angle,-45.f,45.f):0;
    camera_far_angle=std::isfinite(camera_far_angle)?std::clamp(camera_far_angle,-45.f,45.f):0;
    reshade::get_config_value(nullptr,kConfigSection,"Camera.NativeOverrides",camera_config_enabled);
    reshade::get_config_value(nullptr,kConfigSection,"Camera.NearDistance",camera_near);
    reshade::get_config_value(nullptr,kConfigSection,"Camera.FarDistance",camera_far);
    reshade::get_config_value(nullptr,kConfigSection,"Camera.NearHeight",camera_near_height);
    reshade::get_config_value(nullptr,kConfigSection,"Camera.FarHeight",camera_far_height);
    camera_near=std::isfinite(camera_near)?std::clamp(camera_near,0.2f,6.f):0.75f;
    camera_far=std::isfinite(camera_far)?std::clamp(camera_far,camera_near+0.1f,30.f):6.f;
    camera_near_height=std::isfinite(camera_near_height)?std::clamp(camera_near_height,-1.f,1.f):0.f;
    camera_far_height=std::isfinite(camera_far_height)?std::clamp(camera_far_height,-1.f,1.f):0.f;
    reshade::get_config_value(nullptr,kConfigSection,"Camera.PreventAutomaticZoom",camera_prevent_automatic);
    reshade::get_config_value(nullptr,kConfigSection,"Camera.DisableSkillCamera",camera_disable_skill);
    reshade::get_config_value(nullptr,kConfigSection,"Camera.FovOverrides",camera_fov_enabled);
    reshade::get_config_value(nullptr,kConfigSection,"Camera.NormalFov",camera_normal_fov);
    camera_normal_fov=std::isfinite(camera_normal_fov)?std::clamp(camera_normal_fov,0.f,120.f):0;
    reshade::set_config_value(nullptr,kConfigSection,"UI.Enabled",ui_enabled);
    for(size_t i=0;i<kConsoleGraphicsControlBase;++i) {
      auto& control=graphics_controls[i];
      control.enabled=false;control.hotkey=0;
      if(i==2){control.value=100;reshade::get_config_value(nullptr,kConfigSection,(control.key+".Value").c_str(),control.value);}
      reshade::get_config_value(nullptr,kConfigSection,control.key.c_str(),control.enabled);
      reshade::get_config_value(nullptr,kConfigSection,(control.key+".Enabled").c_str(),control.enabled);
      reshade::get_config_value(nullptr,kConfigSection,(control.key+".Hotkey").c_str(),control.hotkey);
      if(!wuwa::hotkeys::Valid(control.hotkey))control.hotkey=0;
      ApplyGraphicsControl(i);
    }
    const auto unlock=AddCVar("t.MaxFPS");
    console_graphics_settings[unlock].widget=GraphicsWidget::Unlock;
    auto& fps_control=graphics_controls[kConsoleGraphicsControlBase+unlock];
    fps_control.key="FPS.Unlock";fps_control.enabled=false;fps_control.hotkey=0;fps_control.value=0;
    reshade::get_config_value(nullptr,kConfigSection,"FPS.Unlock.Enabled",fps_control.enabled);
    reshade::get_config_value(nullptr,kConfigSection,"FPS.Unlock.Hotkey",fps_control.hotkey);
    if(!wuwa::hotkeys::Valid(fps_control.hotkey))fps_control.hotkey=0;
    ApplyGraphicsControl(kConsoleGraphicsControlBase+unlock);
    // Keep native ownership until the game thread has restored controls absent from the new slot.
    for(size_t i=0;i<console_graphics_settings.size();++i)
      if(console_graphics_settings[i].widget!=GraphicsWidget::Unlock)RemoveImportedControl(i);
    CompactRemovedCVars();
    LoadCVars(true);
    if(enhancer_profile==1)MigrateLegacyCVars();
    char key[128]{};size_t length=sizeof(key);
    reshade::get_config_value(nullptr,kConfigSection,"Preset.Current",key,&length);
    current_preset_key=key;++cvar_setup_revision;
    if(camera_config_enabled && !camera_config_event)render_refresh_needed=true;
    for(size_t i=0;i<3;++i){
      constexpr int defaults[]={120,240,60};int value=defaults[i];bool enabled=false;
      reshade::get_config_value(nullptr,kConfigSection,kFpsLimitKeys[i],value);
      reshade::get_config_value(nullptr,kConfigSection,(std::string(kFpsLimitKeys[i])+".Enabled").c_str(),enabled);
      fps_hotkeys[i]=0;
      reshade::get_config_value(nullptr,kConfigSection,(std::string(kFpsLimitKeys[i])+".Hotkey").c_str(),fps_hotkeys[i]);
      if(!wuwa::hotkeys::Valid(fps_hotkeys[i]))fps_hotkeys[i]=0;
      wuwa::fps::limits[i].store(value<=0?0:std::clamp(value,15,i==2?120:480));wuwa::fps::enabled[i].store(enabled);
    }
    wuwa::fps::retry.store(true);
    QueueInheritance();
  }

void InitializeSettings(){
  if(settings_initialized)return;
  const std::lock_guard command_lock(probe::callback_mutex);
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
    for(const auto& rule:kStoryHudRules) {
      auto existing=std::find_if(hud_controls.begin(),hud_controls.end(),[&](const auto& group){return group.label==rule.label;});
      if(existing==hud_controls.end())hud_controls.push_back({rule.label,{std::string(kStoryHudRoot)+rule.path}});
      else existing->paths.push_back(std::string(kStoryHudRoot)+rule.path);
    }
  int profile=1;
  reshade::get_config_value(nullptr,kPresetLibrarySection,"Enhancer.Preset",profile);
  LoadEnhancerProfile(std::clamp(profile,0,3));
  settings_initialized=true;
}

#include "cpu_timing.inl"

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
  ImGui::PushID("WuWaEnhancerMenu");
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,2.f);
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,ImVec2(6.f,2.f));
  const auto matches=[&](const std::string& name){return i18n::Matches(name,search);};
  constexpr const char* profile_names[]={"Off","Preset #1","Preset #2","Preset #3"};
  int selected_profile=enhancer_profile;
  if(ImGui::SliderInt(i18n::Label("Preset"),&selected_profile,0,3,i18n::Tr(profile_names[enhancer_profile]),ImGuiSliderFlags_NoInput)){
    const std::lock_guard snapshot_lock(snapshot_mutex);
    const std::lock_guard command_lock(probe::callback_mutex);
    LoadEnhancerProfile(selected_profile);
    reshade::set_config_value(nullptr,kPresetLibrarySection,"Enhancer.Preset",selected_profile);
  }
  if(!enhancer_profile){
    ImGui::PopStyleVar(2);ImGui::PopID();ImGui::PopFont();return;
  }
  ImGui::SetNextItemWidth(-1.f);
  ImGui::InputTextWithHint("##search",i18n::Tr("Search all settings..."),search,IM_ARRAYSIZE(search));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.f);
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.f, 3.f));
  ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.5f, 0.5f));
  constexpr const char* pages[] = {"System & About", "UI", "Graphics", "FPS", "CVars", "Camera", "Input"};
  constexpr uint32_t PAGE_COLORS[]={0xA6B1C2,0x4EA8DE,0x77B99A,0xD8B46A,0xAE91D5,0x71B8C2,0xBD987C};
  std::array<float, std::size(pages)> widths;
  const float spacing = ImGui::GetStyle().ItemInnerSpacing.x;
  const float available_width = ImGui::GetContentRegionAvail().x;
  float minimum_width = spacing * (std::size(pages) - 1);
  for (size_t index = 0; index < std::size(pages); ++index) {
    widths[index] = ImGui::CalcTextSize(i18n::Tr(pages[index])).x + ImGui::GetStyle().FramePadding.x * 2.f;
    minimum_width += widths[index];
  }
  if (search[0] != '\0') {
    if (ImGui::SmallButton(i18n::Label("Clear search"))) search[0] = '\0';
  } else {
    const bool overflow = minimum_width > available_width;
    const float extra_width = std::max(0.f, available_width - minimum_width) / std::size(pages);
    const float height = ImGui::GetFrameHeight() + (overflow ? ImGui::GetStyle().ScrollbarSize : 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 0.f);
    ImGui::SetNextWindowContentSize(ImVec2(std::max(minimum_width, available_width), ImGui::GetFrameHeight()));
    if (ImGui::BeginChild("Pages", ImVec2(available_width, height), ImGuiChildFlags_None,
                          ImGuiWindowFlags_NoBackground | (overflow ? ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_AlwaysHorizontalScrollbar : ImGuiWindowFlags_NoScrollbar))) {
      if (!overflow) ImGui::SetScrollX(0.f);
      for (int index = 0; index < static_cast<int>(std::size(pages)); ++index) {
        if (index != 0) ImGui::SameLine(0.f, spacing);
        ImGui::PushStyleColor(ImGuiCol_Button, TintColor(page == index ? ImGuiCol_TabSelected : ImGuiCol_Tab, PAGE_COLORS[index]));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, TintColor(ImGuiCol_TabHovered, PAGE_COLORS[index]));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, TintColor(ImGuiCol_TabSelected, PAGE_COLORS[index]));
        if (ImGui::Button(i18n::Label(pages[index]), ImVec2(widths[index] + extra_width, ImGui::GetFrameHeight()))) page = index;
        ImGui::PopStyleColor(3);
      }
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
  }
  ImGui::PopStyleVar(3);
  ImGui::Spacing();
  if(page==1 || search[0])ui_menu_binding_until.store(GetTickCount64()+500);

  bool found_section=false;
  const auto section=[&](const char* name,int section_page,bool found){
    if(search[0]) {if(!found)return false;ImGui::SetNextItemOpen(true,ImGuiCond_Always);}
    else if(page!=section_page)return false;
    found_section=true;
    ImGui::SeparatorText(i18n::Tr(name));
    return true;
  };
  if(section("Mouse",6,matches("Input Mouse Keep cursor free when unfocused"))){
    if(ImGui::Checkbox(i18n::Label("Keep cursor free when unfocused"),&background_cursor_requested)){
      wuwa::background_cursor::Set(background_cursor_requested);
      ConfigureCursorEarlyLoad(background_cursor_requested);
      reshade::set_config_value(nullptr,kConfigSection,"System.BackgroundCursor",background_cursor_requested);
    }
    ImGui::SetItemTooltip("%s",i18n::Tr("Prevent WuWa from forcing the cursor into its window while the game is out of focus."));
    if(background_cursor_requested && !wuwa::background_cursor::enabled.load())ImGui::TextDisabled("%s",i18n::Tr("Unavailable for this session."));
  }
  if(section("Runtime Information",0,matches("Runtime Information Graphics API Module GPU Driver resolution Frame generation shutdown fix"))) {
    DrawRuntime(runtime);
    ImGui::Spacing();
  }
  if(section("Performance",0,matches("Performance CPU timings measure capture"))) {
    DrawCpuTimings();
    ImGui::Spacing();
  }
  if(section("About",0,matches("About credits support version WuWa Enhancer"))) {
    ImGui::TextWrapped("%s",i18n::Tr("WuWa Enhancer by ItsTheSewerRat"));
    ImGui::SeparatorText(i18n::Tr("Credits & thanks"));
    if(ImGui::BeginTable("credits",2,ImGuiTableFlags_SizingStretchProp|ImGuiTableFlags_RowBg|ImGuiTableFlags_NoSavedSettings)) {
      ImGui::TableSetupColumn(i18n::Label("Contributor"),ImGuiTableColumnFlags_WidthStretch,.55f);
      ImGui::TableSetupColumn(i18n::Label("Contribution"),ImGuiTableColumnFlags_WidthStretch,.45f);
      ImGui::TableNextRow();ImGui::TableNextColumn();ImGui::TextUnformatted(i18n::Tr("ShortFuse"));
      ImGui::TableNextColumn();ImGui::TextUnformatted(i18n::Tr("RenoDX"));
      for(const char* name:{"spiwar","wuwano"}) {
        ImGui::TableNextRow();ImGui::TableNextColumn();ImGui::TextUnformatted(i18n::Tr(name));
        ImGui::TableNextColumn();ImGui::TextUnformatted(i18n::Tr("RenoDX WuWa addon"));
      }
      ImGui::TableNextRow();ImGui::TableNextColumn();ImGui::TextUnformatted("Alfred (pennyone4444)");
      ImGui::TableNextColumn();ImGui::TextUnformatted(i18n::Tr("Chinese translation"));
      ImGui::EndTable();
    }
    ImGui::Spacing();ImGui::Separator();
    ImGui::Text(i18n::Tr("Enhancer Build: %s"),kEnhancerVersion);
    ImGui::TextWrapped(i18n::Tr("Built %s at %s"),__DATE__,__TIME__);
    ImGui::Spacing();
  }
  if(section("Links",0,matches("Links Discord GitHub Mods Ko-fi Support"))) {
    DrawLink("Discord","https://discord.com/invite/","renodx",0x5865F2,3);ImGui::SameLine();
    DrawLink("GitHub","https://github.com/","ItsTheSewerRat/RenoDX",0x2B3137,2);ImGui::SameLine();
    DrawLink("More Mods","https://github.com/","clshortfuse/renodx/wiki/Mods",0x2B3137,1);
    DrawLink("Ko-fi Rat","https://ko-fi.com/","itsarat",0xFF5A16,2);ImGui::SameLine();
    DrawLink("Ko-fi ShortFuse","https://ko-fi.com/","shortfuse",0xFF5A16,1);
    ImGui::Spacing();
  }
  if(section("FPS",3,matches("FPS Unlock Limit Frame generation Background"))) {
    {
      bool enabled=false,failed=false;
      {const std::lock_guard lock(probe::callback_mutex);enabled=graphics_controls[kConsoleGraphicsControlBase].enabled;failed=console_graphics_settings[0].failed;}
      BeginGraphicsRow(kConsoleGraphicsControlBase);
      if(ImGui::Checkbox(i18n::Label("Unlock FPS"),&enabled)){const std::lock_guard lock(probe::callback_mutex);graphics_controls[kConsoleGraphicsControlBase].enabled=enabled;ApplyGraphicsControl(kConsoleGraphicsControlBase);}
      DrawGraphicsHotkey(kConsoleGraphicsControlBase);
      if(failed)ImGui::TextUnformatted(i18n::Tr("Unavailable for this session."));
    }
    constexpr const char* names[]={"FPS limit","Frame generation FPS limit","Background FPS limit"};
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
      bool changed=ImGui::Checkbox("##enabled",&enabled);ImGui::SameLine();
      ImGui::SetNextItemWidth(std::max(1.f,ImGui::GetContentRegionAvail().x-ImGui::CalcTextSize(i18n::Tr(names[i])).x-ImGui::GetStyle().ItemInnerSpacing.x));
      changed|=ImGui::SliderInt(i18n::Label(names[i]),&value,0,i==2?120:480,i18n::Tr(value?"%d FPS":"Off"),ImGuiSliderFlags_AlwaysClamp);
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
    DrawCVarEditor(search);
  }
  if(section("Characters",5,matches("Character camera transparency fade"))) {
    bool enabled=false,failed=false;
    {const std::lock_guard lock(probe::callback_mutex);enabled=graphics_controls[0].enabled;failed=camera_motion_binding.fade_checked && (!camera_motion_binding.fade_control || fade_result<0);}
    BeginGraphicsRow(0);
    if(ImGui::Checkbox(i18n::Label("Disable camera fade"),&enabled)){const std::lock_guard lock(probe::callback_mutex);graphics_controls[0].enabled=enabled;ApplyGraphicsControl(0);}
    ImGui::SetItemTooltip("%s",i18n::Tr("Keep characters visible when the camera gets close."));
    DrawGraphicsHotkey(0);
    if(enabled && failed)ImGui::TextDisabled("%s",i18n::Tr("Unavailable for this session."));
  }
  if(page==5 || search[0]) {
    struct CameraView {
      decltype(camera_native_in_combat) camera_native_in_combat;
      decltype(camera_yield_scripted) camera_yield_scripted;
      decltype(camera_config_enabled) camera_config_enabled;
      decltype(camera_near) camera_near;
      decltype(camera_far) camera_far;
      decltype(camera_near_height) camera_near_height;
      decltype(camera_far_height) camera_far_height;
      decltype(camera_orbit_enabled) camera_orbit_enabled;
      decltype(camera_motion_enabled) camera_motion_enabled;
      decltype(camera_near_orbit) camera_near_orbit;
      decltype(camera_far_orbit) camera_far_orbit;
      decltype(camera_near_angle) camera_near_angle;
      decltype(camera_far_angle) camera_far_angle;
      decltype(camera_prevent_automatic) camera_prevent_automatic;
      decltype(camera_disable_skill) camera_disable_skill;
      decltype(camera_fov_enabled) camera_fov_enabled;
      decltype(camera_normal_fov) camera_normal_fov;
      decltype(camera_config_event) camera_config_event;
      decltype(camera_config_original) camera_config_original;
      decltype(camera_config_failed) camera_config_failed;
      decltype(camera_motion_failed) camera_motion_failed;
      std::string camera_status;
    } before;
    {const std::lock_guard lock(probe::callback_mutex);
      before.camera_native_in_combat=camera_native_in_combat;
      before.camera_yield_scripted=camera_yield_scripted;
      before.camera_config_enabled=camera_config_enabled;
      before.camera_near=camera_near;
      before.camera_far=camera_far;
      before.camera_near_height=camera_near_height;
      before.camera_far_height=camera_far_height;
      before.camera_orbit_enabled=camera_orbit_enabled;
      before.camera_motion_enabled=camera_motion_enabled;
      before.camera_near_orbit=camera_near_orbit;
      before.camera_far_orbit=camera_far_orbit;
      before.camera_near_angle=camera_near_angle;
      before.camera_far_angle=camera_far_angle;
      before.camera_prevent_automatic=camera_prevent_automatic;
      before.camera_disable_skill=camera_disable_skill;
      before.camera_fov_enabled=camera_fov_enabled;
      before.camera_normal_fov=camera_normal_fov;
      before.camera_config_event=camera_config_event;
      before.camera_config_original=camera_config_original;
      before.camera_config_failed=camera_config_failed;
      before.camera_motion_failed=camera_motion_failed;
      before.camera_status=camera_motion_binding.status;
    }
    auto edited=before;
    bool config_dirty=false,motion_dirty=false,refresh=false;
    {
      auto& camera_native_in_combat=edited.camera_native_in_combat;
      auto& camera_yield_scripted=edited.camera_yield_scripted;
      auto& camera_config_enabled=edited.camera_config_enabled;
      auto& camera_near=edited.camera_near;
      auto& camera_far=edited.camera_far;
      auto& camera_near_height=edited.camera_near_height;
      auto& camera_far_height=edited.camera_far_height;
      auto& camera_orbit_enabled=edited.camera_orbit_enabled;
      auto& camera_motion_enabled=edited.camera_motion_enabled;
      auto& camera_near_orbit=edited.camera_near_orbit;
      auto& camera_far_orbit=edited.camera_far_orbit;
      auto& camera_near_angle=edited.camera_near_angle;
      auto& camera_far_angle=edited.camera_far_angle;
      auto& camera_prevent_automatic=edited.camera_prevent_automatic;
      auto& camera_disable_skill=edited.camera_disable_skill;
      auto& camera_fov_enabled=edited.camera_fov_enabled;
      auto& camera_normal_fov=edited.camera_normal_fov;
      auto& camera_config_event=edited.camera_config_event;
      auto& camera_config_original=edited.camera_config_original;
      auto& camera_config_failed=edited.camera_config_failed;
      auto& camera_motion_failed=edited.camera_motion_failed;
      const auto& camera_status=edited.camera_status;
  if(section("Camera handoff",5,matches("Use game camera in combat let scripted cameras take over boss fights ultimates"))) {
    if(ImGui::Checkbox(i18n::Label("Use game camera in combat"),&camera_native_in_combat))
      reshade::set_config_value(nullptr,kConfigSection,"Camera.NativeDuringCombat",camera_native_in_combat);
    ImGui::SetItemTooltip("%s",i18n::Tr("Resume your camera settings when combat ends."));
    if(ImGui::Checkbox(i18n::Label("Let scripted cameras take over"),&camera_yield_scripted)) {
      motion_dirty=true;
      reshade::set_config_value(nullptr,kConfigSection,"Camera.GameCameraInCombat",camera_yield_scripted);
    }
    ImGui::SetItemTooltip("%s",i18n::Tr("Pause camera overrides during scripted shots. Resume them when gameplay framing returns."));
  }
  if(section("Zoom and position",5,matches("camera zoom distance near far height offset"))) {
    bool changed=ImGui::Checkbox(i18n::Label("Camera overrides"),&camera_config_enabled);
    if(ImGui::BeginTable("Camera values",2,ImGuiTableFlags_SizingStretchProp)) {
      ImGui::TableSetupColumn(i18n::Label("Value"),ImGuiTableColumnFlags_WidthStretch);
      ImGui::TableSetupColumn(i18n::Label("Reset"),ImGuiTableColumnFlags_WidthFixed,ImGui::GetFrameHeight());
      const std::array<const char*,4> labels={"Near zoom","Far zoom","Near height offset","Far height offset"};
      const std::array<float*,4> values={&camera_near,&camera_far,&camera_near_height,&camera_far_height};
      constexpr std::array<size_t,4> native_indices={0,1,4,5};
      for(size_t i=0;i<values.size();++i) {
        ImGui::PushID(static_cast<int>(i));ImGui::TableNextRow();ImGui::TableNextColumn();
        ImGui::BeginDisabled(!camera_config_enabled);
        ImGui::SetNextItemWidth(std::max(80.f,ImGui::GetContentRegionAvail().x-ImGui::CalcTextSize(i18n::Tr(labels[i])).x-ImGui::GetStyle().ItemInnerSpacing.x));
        float displayed=*values[i]*100.f;
        if(i>=2 && (displayed<-100.f || displayed>100.f)) {
          displayed=std::clamp(displayed,-100.f,100.f);*values[i]=displayed/100.f;changed=true;
        }
        if(ImGui::SliderFloat(i18n::Label(labels[i]),&displayed,i==0?20.f:i==1?(camera_near+0.1f)*100.f:-100.f,
            i==0?std::min(600.f,(camera_far-0.1f)*100.f):i==1?3000.f:100.f,i18n::Tr("%.0f"))) {
          *values[i]=displayed/100.f;changed=true;
        }
        ImGui::EndDisabled();ImGui::TableNextColumn();
        ImGui::BeginDisabled(!camera_config_event);
        if(DrawResetCircle("Reset")) {
          *values[i]=camera_config_original[native_indices[i]]/100.f;
          // Restore the paired endpoint too only when required to keep a valid range.
          if(i==0 && camera_near>=camera_far)camera_far=camera_config_original[1]/100.f;
          if(i==1 && camera_far<=camera_near)camera_near=camera_config_original[0]/100.f;
          changed=true;
        }
        ImGui::EndDisabled();ImGui::PopID();
      }
      ImGui::EndTable();
    }
    if(changed) {
      config_dirty=true;camera_config_failed=false;motion_dirty=true;
      reshade::set_config_value(nullptr,kConfigSection,"Camera.NativeOverrides",camera_config_enabled);
      reshade::set_config_value(nullptr,kConfigSection,"Camera.NearDistance",camera_near);
      reshade::set_config_value(nullptr,kConfigSection,"Camera.FarDistance",camera_far);
      reshade::set_config_value(nullptr,kConfigSection,"Camera.NearHeight",camera_near_height);
      reshade::set_config_value(nullptr,kConfigSection,"Camera.FarHeight",camera_far_height);
      if(camera_config_enabled && !camera_config_event)refresh=true;
    }
    if(camera_config_enabled && (!camera_config_event || camera_config_failed))ImGui::TextDisabled("%s",i18n::Tr("Unavailable for this session."));
  }
  for(bool orbit:{true,false}) {
    if(!section(orbit?"Angle":"Tilt",5,matches(orbit?"camera near far angle orbit":"camera near far tilt pitch")))continue;
    ImGui::PushID(orbit?"Orbit":"Tilt");
    bool* enabled=orbit?&camera_orbit_enabled:&camera_motion_enabled;
    bool changed=ImGui::Checkbox(i18n::Label(orbit?"Enable angle":"Enable tilt"),enabled);
    if(ImGui::BeginTable("Camera motion values",2,ImGuiTableFlags_SizingStretchProp)) {
      ImGui::TableSetupColumn(i18n::Label("Value"),ImGuiTableColumnFlags_WidthStretch);
      ImGui::TableSetupColumn(i18n::Label("Reset"),ImGuiTableColumnFlags_WidthFixed,ImGui::GetFrameHeight());
      const std::array<const char*,2> labels={orbit?"Near angle":"Near tilt",orbit?"Far angle":"Far tilt"};
      const std::array<float*,2> values={orbit?&camera_near_orbit:&camera_near_angle,orbit?&camera_far_orbit:&camera_far_angle};
      for(size_t i=0;i<values.size();++i) {
        ImGui::PushID(static_cast<int>(i));ImGui::TableNextRow();ImGui::TableNextColumn();
        ImGui::BeginDisabled(!*enabled);
        ImGui::SetNextItemWidth(std::max(80.f,ImGui::GetContentRegionAvail().x-ImGui::CalcTextSize(i18n::Tr(labels[i])).x-ImGui::GetStyle().ItemInnerSpacing.x));
        changed|=ImGui::SliderFloat(i18n::Label(labels[i]),values[i],-45.f,45.f,i18n::Tr("%.1f"));
        ImGui::SetItemTooltip("%s",i18n::Tr(orbit?(i==0?"Camera angle when zoomed in.":"Camera angle when zoomed out."):(i==0?"Tilt when zoomed in.":"Tilt when zoomed out.")));
        ImGui::EndDisabled();ImGui::TableNextColumn();
        if(DrawResetCircle("Reset")){*values[i]=0;changed=true;}
        ImGui::PopID();
      }
      ImGui::EndTable();
    }
    if(changed) {
      motion_dirty=true;
      reshade::set_config_value(nullptr,kConfigSection,orbit?"Camera.OrbitEnabled":"Camera.MotionOverrides",*enabled);
      reshade::set_config_value(nullptr,kConfigSection,orbit?"Camera.NearOrbit":"Camera.NearAngle",orbit?camera_near_orbit:camera_near_angle);
      reshade::set_config_value(nullptr,kConfigSection,orbit?"Camera.FarOrbit":"Camera.FarAngle",orbit?camera_far_orbit:camera_far_angle);
    }
    ImGui::PopID();
    if((camera_config_enabled || camera_orbit_enabled || camera_motion_enabled || camera_prevent_automatic || camera_disable_skill || camera_fov_enabled) && camera_motion_failed)ImGui::TextWrapped(i18n::Tr("Unavailable: %s"),i18n::Tr(camera_status.c_str()));
  }
  if(section("Automatic zoom",5,matches("camera prevent automatic zoom running sprint skills"))) {
    if(ImGui::Checkbox(i18n::Label("Prevent automatic zoom"),&camera_prevent_automatic)) {
      motion_dirty=true;
      reshade::set_config_value(nullptr,kConfigSection,"Camera.PreventAutomaticZoom",camera_prevent_automatic);
    }
    ImGui::SetItemTooltip("%s",i18n::Tr("Keep your selected zoom."));
    ImGui::BeginDisabled(camera_yield_scripted);
    if(ImGui::Checkbox(i18n::Label("Disable skill camera animations"),&camera_disable_skill)) {
      motion_dirty=true;
      reshade::set_config_value(nullptr,kConfigSection,"Camera.DisableSkillCamera",camera_disable_skill);
    }
    ImGui::EndDisabled();
    if(camera_yield_scripted) {
      if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))ImGui::SetTooltip("%s",i18n::Tr("Scripted cameras take priority."));
    } else ImGui::SetItemTooltip("%s",i18n::Tr("Disable skill and ultimate camera animations."));
  }
  if(section("Field of view",5,matches("camera FOV"))) {
    bool changed=ImGui::Checkbox(i18n::Label("Override FOV"),&camera_fov_enabled);
    ImGui::BeginDisabled(!camera_fov_enabled);
    ImGui::SetNextItemWidth(std::max(80.f,ImGui::GetContentRegionAvail().x-ImGui::CalcTextSize(i18n::Tr("FOV")).x-ImGui::GetFrameHeight()-ImGui::GetStyle().ItemSpacing.x*2));
    changed|=ImGui::SliderFloat(i18n::Label("FOV"),&camera_normal_fov,0.f,120.f,i18n::Tr(camera_normal_fov==0?"Game default":"%.0f"));
    if(camera_normal_fov>0 && camera_normal_fov<5)camera_normal_fov=5;
    ImGui::SetItemTooltip("%s",i18n::Tr("Set the field of view. Zero uses the game default."));
    ImGui::EndDisabled();ImGui::SameLine();
    ImGui::PushID("Camera FOV");
    if(DrawResetCircle("Reset")){camera_normal_fov=0;changed=true;}
    ImGui::PopID();
    if(changed) {
      motion_dirty=true;
      reshade::set_config_value(nullptr,kConfigSection,"Camera.FovOverrides",camera_fov_enabled);
      reshade::set_config_value(nullptr,kConfigSection,"Camera.NormalFov",camera_normal_fov);
    }
  }
    }
    if(config_dirty || motion_dirty || before.camera_native_in_combat!=edited.camera_native_in_combat) {
      const std::lock_guard lock(probe::callback_mutex);
      if(edited.camera_native_in_combat!=before.camera_native_in_combat)camera_native_in_combat=edited.camera_native_in_combat;
      if(edited.camera_yield_scripted!=before.camera_yield_scripted)camera_yield_scripted=edited.camera_yield_scripted;
      if(edited.camera_config_enabled!=before.camera_config_enabled)camera_config_enabled=edited.camera_config_enabled;
      if(edited.camera_near!=before.camera_near)camera_near=edited.camera_near;
      if(edited.camera_far!=before.camera_far)camera_far=edited.camera_far;
      if(edited.camera_near_height!=before.camera_near_height)camera_near_height=edited.camera_near_height;
      if(edited.camera_far_height!=before.camera_far_height)camera_far_height=edited.camera_far_height;
      if(edited.camera_orbit_enabled!=before.camera_orbit_enabled)camera_orbit_enabled=edited.camera_orbit_enabled;
      if(edited.camera_motion_enabled!=before.camera_motion_enabled)camera_motion_enabled=edited.camera_motion_enabled;
      if(edited.camera_near_orbit!=before.camera_near_orbit)camera_near_orbit=edited.camera_near_orbit;
      if(edited.camera_far_orbit!=before.camera_far_orbit)camera_far_orbit=edited.camera_far_orbit;
      if(edited.camera_near_angle!=before.camera_near_angle)camera_near_angle=edited.camera_near_angle;
      if(edited.camera_far_angle!=before.camera_far_angle)camera_far_angle=edited.camera_far_angle;
      if(edited.camera_prevent_automatic!=before.camera_prevent_automatic)camera_prevent_automatic=edited.camera_prevent_automatic;
      if(edited.camera_disable_skill!=before.camera_disable_skill)camera_disable_skill=edited.camera_disable_skill;
      if(edited.camera_fov_enabled!=before.camera_fov_enabled)camera_fov_enabled=edited.camera_fov_enabled;
      if(edited.camera_normal_fov!=before.camera_normal_fov)camera_normal_fov=edited.camera_normal_fov;
      if(config_dirty){camera_config_dirty=true;camera_config_failed=false;}
      if(motion_dirty)camera_motion_dirty=true;
      if(refresh)render_refresh_needed=true;
    }
  }
  if(section("Outlines",2,matches("toon character outlines strength width"))) {
    bool disabled=false,enabled=false,failed=false,installed=false;
    float strength=100;std::string status;
    {const std::lock_guard lock(probe::callback_mutex);
      disabled=graphics_controls[1].enabled;enabled=graphics_controls[2].enabled;strength=static_cast<float>(graphics_controls[2].value);
      failed=outline_hook_failed;installed=outline_hook_installed;status=outline_strength_error;
    }
    BeginGraphicsRow(1);
    if(ImGui::Checkbox(i18n::Label("Disable toon outlines"),&disabled)){const std::lock_guard lock(probe::callback_mutex);graphics_controls[1].enabled=disabled;ApplyGraphicsControl(1);}
    ImGui::SetItemTooltip("%s",i18n::Tr("Hide toon outlines."));
    DrawGraphicsHotkey(1);
    if(failed)ImGui::TextUnformatted(i18n::Tr("Unavailable for this session."));
    else if(disabled && !installed)ImGui::TextDisabled("%s",i18n::Tr("Applying..."));
    BeginGraphicsRow(2);
    bool changed=ImGui::Checkbox("##enabled",&enabled);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(std::max(80.f,ImGui::GetContentRegionAvail().x*.52f));
    changed|=ImGui::SliderFloat(i18n::Label("Outline strength"),&strength,0.f,200.f,i18n::Tr("%.0f%%"));
    ImGui::SetItemTooltip(i18n::Tr("Adjust toon outline width. %d%% is the game default."),100);
    if(changed){const std::lock_guard lock(probe::callback_mutex);graphics_controls[2].enabled=enabled;graphics_controls[2].value=strength;ApplyGraphicsControl(2);}
    DrawGraphicsHotkey(2);
    if(enabled && !status.empty())ImGui::TextDisabled(i18n::Tr("Unavailable: %s"),i18n::Tr(status.c_str()));
    else if(enabled && strength!=100.f && !wuwa::outline_strength::installed.load())ImGui::TextDisabled("%s",i18n::Tr("Applying..."));

  }
  bool any=matches("Hide UI Hotkey");
  for(const auto& group:hud_controls)any|=matches("UI Visibility Auto-Hide "+group.label);
  if(section("UI Visibility",1,any)) {
    bool enable_controls;
    {const std::lock_guard lock(probe::callback_mutex);enable_controls=ui_enabled;}
    if(ImGui::Checkbox(i18n::Label("Enable UI controls"),&enable_controls)) {
      const std::lock_guard lock(probe::callback_mutex);
      ui_enabled=enable_controls;
      reshade::set_config_value(nullptr,kConfigSection,"UI.Enabled",ui_enabled);
      QueueInheritance();
    }
    for(const auto color:{ImGuiCol_FrameBg,ImGuiCol_FrameBgHovered,ImGuiCol_FrameBgActive,ImGuiCol_CheckMark,ImGuiCol_SliderGrab,ImGuiCol_SliderGrabActive,ImGuiCol_Header,ImGuiCol_HeaderHovered,ImGuiCol_HeaderActive})
      ImGui::PushStyleColor(color,TintColor(color,0x4EA8DE));
    {
      bool hidden=false,unavailable=false;uint32_t chord=0;
      {const std::lock_guard lock(probe::callback_mutex);hidden=whole_ui_hidden;chord=whole_ui_hotkey;unavailable=camera_motion_binding.ui_roots_checked && !camera_motion_binding.ui_roots;}
      if(ImGui::Checkbox(i18n::Label("Hide UI"),&hidden)){const std::lock_guard lock(probe::callback_mutex);whole_ui_hidden=hidden;SaveWholeUiSettings();}
      ImGui::SetItemTooltip("%s",i18n::Tr("Hide the game UI."));
      DrawHotkey(-1,chord);
      if(hidden && unavailable)
        ImGui::TextDisabled("%s",i18n::Tr("Unavailable for this session."));
    }
    ImGui::Spacing();
    DrawHudEditor();
    ImGui::PopStyleColor(9);
    ImGui::Spacing();
    if(ImGui::Button(i18n::Label("Reset UI settings"))) {
      const std::lock_guard lock(probe::callback_mutex);
      for(auto& item:hud_controls){item.configured={};item.override_group=false;item.hotkey=0;item.hotkey_override=-1;SaveUiRule(item);}
      whole_ui_hidden=false;whole_ui_hotkey=0;hotkey_capture=-2;SaveWholeUiSettings();
      QueueInheritance();
    }
  }
  if(!found_section)ImGui::TextWrapped("%s",i18n::Tr("No matching settings. Try minimap, party or UI."));
  ImGui::PopStyleVar(2);ImGui::PopID();ImGui::PopFont();
}
