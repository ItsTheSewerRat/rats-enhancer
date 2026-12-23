// SPDX-License-Identifier: MIT
bool camera_motion_enabled=false,camera_motion_dirty=true,camera_motion_failed=false;
bool camera_prevent_automatic=false,camera_fov_enabled=false,camera_disable_skill=false;
float camera_normal_fov=0;
float camera_near_angle=0,camera_far_angle=0;
bool camera_orbit_enabled=false;
float camera_near_orbit=0,camera_far_orbit=0;
wuwa::camera_motion::Binding camera_motion_binding;
int ReadCombatUi(wuwa::camera_motion::CombatUiEntry* entries,int capacity) {
  if(!camera_motion_binding.combat_ui)return -1;
  int count=camera_motion_binding.combat_ui(entries,capacity);
  if(count==-2)count=0; // Story prompts can exist without a BattleView.
  if(count<0 || count>capacity)return -1;
  if(!camera_motion_binding.combat_menu)return count;
  if(capacity-count<2)return -1;
  const int menus=camera_motion_binding.combat_menu(entries+count,capacity-count);
  return menus>=0 && menus<=capacity-count?count+menus:-1;
}
struct CameraMotionResult {wuwa::camera_motion::Binding binding;bool applied=false,configured=false;};
std::future<CameraMotionResult> camera_motion_pending;
bool camera_motion_started=false;
// Read the current window at apply time. Initial adapter probes can predate the game window.
HWND StartupWindow() {
  const auto window=wuwa::fps::game_window.load();
  return window && IsWindow(window)?window:GetActiveWindow();
}
// Start independently of presentation/HUD discovery so nearby JIT memory is
// reserved while the game assemblies load, before gameplay fills the address space.
void StartCameraMotion(reshade::api::device*) {
  const std::lock_guard lock(snapshot_mutex);
  if(camera_motion_started)return;
  HMODULE pinned=nullptr;
  if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
      reinterpret_cast<LPCWSTR>(&StartCameraMotion),&pinned))return;
  camera_motion_started=true;
  const int selection=StartupSelection();
  camera_motion_pending=std::async(std::launch::async,[selection]{
    wuwa::camera_motion::Binding binding;
    const auto deadline=GetTickCount64()+300000;
    do {
      binding=wuwa::camera_motion::Bind(std::move(binding),selection,&StartupWindow);
      if(binding.ready || (!binding.waiting_runtime && !binding.waiting_allocation))break;
      Sleep(binding.waiting_allocation?500:100);
    } while(GetTickCount64()<deadline);
    if(!binding.ready){binding.waiting_runtime=false;binding.waiting_allocation=false;}
    return CameraMotionResult{std::move(binding)};
  });
}
bool CameraMotionNeeded(){return camera_enabled && (camera_orbit_enabled || camera_motion_enabled || camera_prevent_automatic
    || camera_fov_enabled || (camera_disable_skill && !camera_yield_scripted) || camera_config_enabled);}
void PumpCameraMotion() {
  wuwa::cpu_timing::Scope timing(wuwa::cpu_timing::Feature::Camera);
  if(camera_motion_pending.valid()) {
    if(camera_motion_pending.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready)return;
    try {
      auto result=camera_motion_pending.get();camera_motion_binding=std::move(result.binding);
      camera_motion_failed=result.configured?!result.applied:(!camera_motion_binding.ready && !camera_motion_binding.waiting_runtime && !camera_motion_binding.waiting_allocation);
    } catch(...){camera_motion_failed=true;}
  }
  if(camera_motion_pending.valid())return;
  if(camera_motion_failed)return;
  if(!camera_motion_binding.ready)return;
  if(!camera_motion_dirty || !settings_initialized || !runtime_game_thread || ui_snapshot.local_players.empty())return;
  DWORD thread=0;if(!Read(runtime_game_thread,&thread,sizeof(thread)) || !thread)return;
  camera_motion_dirty=false;
  const bool active=camera_enabled && !camera_combat_suspended;
  camera_motion_pending=std::async(std::launch::async,[binding=camera_motion_binding,enabled=active && camera_motion_enabled,
      disable_skill=active && camera_disable_skill && !camera_yield_scripted,prevent=active && camera_prevent_automatic,fov=active && camera_fov_enabled,normal_fov=camera_normal_fov,
      orbit=active && camera_orbit_enabled,near_orbit=camera_near_orbit,far_orbit=camera_far_orbit,near_angle=camera_near_angle,far_angle=camera_far_angle,limits=active && camera_config_enabled,min_zoom=camera_near*100,max_zoom=camera_far*100,takeover=camera_yield_scripted && CameraMotionNeeded()?&camera_takeover:nullptr,keep_hooks=!active && CameraMotionNeeded(),thread]() mutable {
    const bool applied=wuwa::camera_motion::Configure(&binding,enabled,prevent,fov,near_angle,far_angle,normal_fov,disable_skill,limits,min_zoom,max_zoom,thread,orbit,near_orbit,far_orbit,takeover,keep_hooks);
    return CameraMotionResult{binding,applied,true};
  });
}
