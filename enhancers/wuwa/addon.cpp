/*
 * SPDX-License-Identifier: MIT
 * Derived from the generic addon's ReShade lifecycle.
 */
#define ImTextureID ImU64
#include <deps/imgui/imgui.h>
#include <Windows.h>
#include <rats/ui_visibility.hpp>
#include <rats/windowed.hpp>
#include <rats/widget_menu.hpp>
#include "core/cpu_timing.hpp"

#include <intrin.h>
#include <memory>
#include "compatibility/shutdown_bindings.hpp"
#include "compatibility/device_reference_transfer.hpp"
#include "compatibility/background_cursor.hpp"
#include <shellapi.h>
#include <dxgi1_4.h>
#include <wrl/client.h>
#include <cstdio>
#include <cfloat>
#include <climits>
#include "res/fonts/forkawesome.h"
#include <include/reshade.hpp>
#include <rats/config.hpp>

#include <array>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <sstream>
#include <iomanip>
#include <locale>
#include <optional>
#include <string>
#include <tuple>
#include <unordered_map>
#include <type_traits>
#include <future>

#include "engine/lgui_inspector.hpp"
#include "engine/tick_probe.hpp"
#include "engine/tick_bindings.hpp"
#include "engine/live_identity.hpp"
#include "hud/render_combat.hpp"
#include "hud/visibility_control.hpp"
#include "hud/named_hud_rules.hpp"
#include "hud/party_mapping.hpp"
#include "hud/auto_visibility.hpp"
#include "hud/hover_geometry.hpp"
#include <rats/overlay.hpp>
#include <rats/system_page.hpp>
#include <rats/overlay_exports.inl>
#include "menu/launcher.hpp"
#include "cvars/alteria.hpp"
#include "menu/localization.hpp"
#include "core/checked_memory.hpp"
#include "hud/canvas_bindings.hpp"
#include "hud/canvas_hook.hpp"
#include "hud/visibility_hook.hpp"
#include "hud/hud_frontier.hpp"
#include "menu/ui_hotkeys.hpp"
#include "camera/character_bindings.hpp"
#include "camera/motion_binding.hpp"
#include "graphics/console_bindings.hpp"
#include "cvars/browser.hpp"
#include "graphics/outline_binding.hpp"
#include "graphics/outline_strength.hpp"
#include "compatibility/hzb_target.hpp"
#include "graphics/fps_limiter.hpp"
#include "graphics/native_hdr.hpp"
#include "graphics/pipeline_cache.hpp"
#include "graphics/startup_window.hpp"

#pragma comment(lib, "shell32.lib")

namespace wuwa::inspector {
namespace {
std::mutex snapshot_mutex;
lgui::Snapshot ui_snapshot;
uint64_t mapping_generation = 0;
bool ui_enabled=true,settings_initialized=false;
bool hud_runtime_valid=false;
std::atomic<bool> disable_camera_fade{false};
bool disable_npc_fade=false,expand_windowed=false,hide_movement_prompt=false;
constexpr const char* kPresetLibrarySection="wuwa-enhancer";
int presentation_request=0,presentation_failed=0,windowed_resolution=0;
bool CameraConfigNeeded();
bool CameraMotionNeeded();
uint64_t last_selected_tick_ms=0;
std::atomic<bool> canvas_publication_pending=false;
std::array<LiveIdentity, 2> probe_identities;
uintptr_t probe_tick_address = 0, probe_tick_vtable = 0;
wuwa::tick_binding::Binding prepared_tick;
wuwa::canvas_binding::Binding prepared_canvas;
uint32_t whole_ui_hotkey=0;
bool whole_ui_hidden=false;
void WholeUiTick();
bool WholeUiBusy();
void CanvasUpdate(void* canvas);
struct HudTarget;
bool CanvasAdmission(void* canvas);
void InstallCanvasOnTick();
void StopCanvas();
void InvalidateCanvasAdmission();
bool CanvasHandlesHierarchy(uintptr_t* root=nullptr);

// ReadProcessMemory handles inaccessible pages without dereferencing game pointers.
using wuwa::memory::Read;

bool ValidateProbeObjects(bool include_hud=true) {
  uintptr_t owner = 0, vtable = 0;
  return ValidateIdentity(Read, probe_identities[0]) && (!include_hud || !probe_identities[1].address || ValidateIdentity(Read, probe_identities[1]))
         && Read(probe_tick_address + prepared_tick.owner_offset, &owner, sizeof(owner)) && owner == probe_identities[0].address
         && Read(probe_tick_address, &vtable, sizeof(vtable)) && vtable == probe_tick_vtable;
}

// A natural manager tick is corroborated with the native game-thread ID.
uintptr_t alpha_image_base = 0,runtime_game_thread=0;
std::atomic<bool> alpha_context_matched{false};
std::atomic_flag alpha_action_busy = ATOMIC_FLAG_INIT;

#include "hud/native_visibility.inl"
#include "hud/party_observer.inl"
#include "hud/inheritance.inl"
#include "hud/notification_observer.inl"
#include "hud/reveal_signals.inl"
#include "hud/hover_control.inl"
#include "camera/character_fade.inl"
#include "graphics/graphics_runtime.inl"
#include "camera/config_runtime.inl"
// Both features inspect the immutable game image once, before the first
// swapchain. Temporary adapter probes must not restart window restoration.
int StartupSelection() {
  static const int saved=[] {
    int profile=1,selection=0;
    rats::config::Get(kPresetLibrarySection,"Enhancer.Preset",profile);
    if(profile>=1 && profile<=3)rats::config::Get(kPresetLibrarySection,"Windowed.Resolution",selection);
    return selection;
  }();
  return saved;
}
void StartGraphics(reshade::api::device* device) {
  const bool cache=wuwa::pipeline_cache::Begin(device);
  static std::atomic<bool> attempted=false;
  const int saved=StartupSelection();
  const rats::windowed::Size size{saved>>16,saved&65535};
  const bool window=size.Valid() && size.width>=800 && size.height>=600 && !attempted.exchange(true);
  if(!cache && !window)return;
  wuwa::hdr::Metadata image;
  try { if(!image.Load())return; } catch(...) {return;}
  if(cache)wuwa::pipeline_cache::Init(image);
  if(window) {
    bool ready=false;
    try { ready=wuwa::startup_window::Start(image,size,&wuwa::fps::game_window); } catch(...) {}
    if(!ready)reshade::log::message(reshade::log::level::warning,
        "WuWa startup window setter unavailable. Using normal window restore.");
  }
}

#include "camera/motion_runtime.inl"

void AlphaTickAction(bool selected, DWORD thread, uint32_t scheduler) {
  wuwa::cpu_timing::Scope timing(wuwa::cpu_timing::Feature::Runtime);
  if(selected)last_selected_tick_ms=GetTickCount64();
  if(!selected && !restoration_pending && !(WholeUiBusy() && (!whole_ui_hidden || !ui_enabled)))return;
  // Restoration can run while the selected manager is paused, but unrelated
  // engine ticks must not repeat the entire maintenance pass thousands of times.
  // Native show/layout guards remain immediate and do not use this deadline.
  static uint64_t maintenance_ms=0;
  const auto now=GetTickCount64();
  if(!selected && now-maintenance_ms<12)return;
  if(selected || (thread==probe::ack_thread && scheduler==3))maintenance_ms=now;
  if (alpha_action_busy.test_and_set(std::memory_order_acquire)) return;
  const auto acknowledgment = probe::noop_state.load(std::memory_order_acquire);
  if (acknowledgment == 4 && hud_runtime_valid) HudTick(selected, thread, scheduler, false);
  if (acknowledgment == 3) {
    DWORD engine_thread=0;
    const bool stable = !probe::mixed_os_threads.load() && !probe::mixed_named_threads.load();
    const bool context = runtime_game_thread && Read(runtime_game_thread,&engine_thread,sizeof(engine_thread))
        && engine_thread && engine_thread==thread && thread==GetCurrentThreadId()
        && thread==probe::ack_thread && probe::ack_named_thread==3 && stable;
    alpha_context_matched.store(context);
    if(selected && context) {
      InstallCanvasOnTick();
      if(ui_enabled && hud_runtime_valid) {
        canvas_bindings_pending=true;
        canvas_root_pending=true;
        SkillBindingsTick();
      }
    }
    const bool watch_camera_combat=camera_native_in_combat && CameraMotionNeeded();
    bool combat=watch_camera_combat,quest=false,chat=false;
    bool notifications=false,intro=false,mech=false;
    if(hud_runtime_valid) {
      for(const auto& group:hud_controls)if(group.automatic.mode==2) {
        notifications|=group.automatic.reveal_notification;
        intro|=group.automatic.reveal_concerto;
        mech|=group.automatic.reveal_mech_flight || group.automatic.reveal_mech_combat;
        combat|=group.automatic.reveal_combat;quest|=group.automatic.reveal_quest;chat|=group.automatic.reveal_chat;
      }
    }
    if(combat || quest || chat)SignalTick(selected,thread,scheduler,context,combat,quest,chat);
    if(context && selected && scheduler==3) {
      const bool combat_suspend=watch_camera_combat && (combat_valid?in_combat:camera_combat_suspended);
      if(camera_combat_suspended!=combat_suspend) {
        camera_combat_suspended=combat_suspend;
        camera_motion_dirty=true;
      }
      const bool suspend=combat_suspend || (camera_yield_scripted && CameraMotionNeeded() && InterlockedCompareExchange(&camera_takeover,0,0)!=0);
      if(camera_asset_suspended!=suspend) {
        camera_asset_suspended=suspend;
        camera_config_dirty=true;
      }
    }
    if(hud_runtime_valid) {
      if(intro)PartyTick(selected, thread, scheduler, context);
      if(notifications)NotificationTick(selected,thread,scheduler,context);
      AutoVisibilityTick(selected, thread, scheduler, context);
      HudTick(selected, thread, scheduler, context);
    }
    if(thread==probe::ack_thread && scheduler==3) {
      WholeUiTick();
      if(context && selected){
        GraphicsTick();CameraConfigTick();ApplyCameraFade(camera_motion_binding);
        const int flags=(expand_windowed?1:0) | (ui_enabled && hide_movement_prompt?2:0) | (ui_enabled && mech?4:0);
        static uint64_t next_update=0;
        if(camera_motion_binding.presentation && (flags!=presentation_request ||
            ((flags || presentation_failed) && now>=next_update))) {
          const auto window=wuwa::fps::game_window.load();
          int selection=windowed_resolution;
          int result=camera_motion_binding.presentation(flags,nullptr,window,&selection);
          if(result&4) {
            static rats::windowed::Display display;
            result=camera_motion_binding.presentation(flags,display.List(window),window,&selection);
          }
          // The game-thread picker owns manual changes from this point.
          if(wuwa::startup_window::active.load())wuwa::startup_window::active=false;
          presentation_failed=result&7;
          mech_flying=(result&8)!=0;
          mech_fighting=(result&16)!=0;
          mech_sample_ms=now;
          if(selection!=windowed_resolution) {
            windowed_resolution=selection;
            rats::config::Set(kPresetLibrarySection,"Windowed.Resolution",selection);
          }
          presentation_request=flags;
          next_update=now+(presentation_failed?1000:200);
        }
      }
    }

  }
  alpha_action_busy.clear(std::memory_order_release);
}

#include "compatibility/shutdown_compat.inl"

// Validate the loaded container; compatibility is established by each binding.
std::string ValidateImage(uintptr_t* base, std::vector<lgui::Range>* data,std::vector<lgui::Range>* executable=nullptr,std::vector<lgui::Range>* readable_data=nullptr) {
  std::array<wchar_t, 32768> path{};
  const DWORD length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
  if (!length || length >= path.size()) return "Executable path unavailable";
  if (std::filesystem::path(path.data()).filename() != L"Client-Win64-Shipping.exe") return "Not the WuWa executable";
  *base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
  IMAGE_DOS_HEADER dos{};
  IMAGE_NT_HEADERS64 nt{};
  if (!Read(*base, &dos, sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew < 0
      || dos.e_lfanew > 0x100000 || !Read(*base + dos.e_lfanew, &nt, sizeof(nt))
      || nt.Signature != IMAGE_NT_SIGNATURE || nt.FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64
      || nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC
      || !nt.OptionalHeader.SizeOfImage || nt.OptionalHeader.SizeOfImage > UINTPTR_MAX-*base
      || nt.OptionalHeader.SizeOfHeaders > nt.OptionalHeader.SizeOfImage) {
    return "Invalid loaded x64 image headers.";
  }
  if (!nt.FileHeader.NumberOfSections || nt.FileHeader.NumberOfSections > 96 || nt.FileHeader.SizeOfOptionalHeader != sizeof(IMAGE_OPTIONAL_HEADER64)) return "REFUSED: unexpected PE section layout.";
  const size_t section_end=static_cast<size_t>(dos.e_lfanew)+sizeof(nt)+nt.FileHeader.NumberOfSections*sizeof(IMAGE_SECTION_HEADER);
  if(section_end>nt.OptionalHeader.SizeOfHeaders)return "Invalid PE section table bounds";
  const size_t image_size=nt.OptionalHeader.SizeOfImage;
  if (data) {
    size_t total = 0;
    for (size_t i = 0; i < nt.FileHeader.NumberOfSections; ++i) {
      IMAGE_SECTION_HEADER section{};
      if (!Read(*base + dos.e_lfanew + sizeof(nt) + i * sizeof(section), &section, sizeof(section))) return "REFUSED: unreadable section headers.";
      if(executable && (section.Characteristics&IMAGE_SCN_MEM_EXECUTE)) {
        if(!section.Misc.VirtualSize || section.VirtualAddress>image_size || section.Misc.VirtualSize>image_size-section.VirtualAddress)return "Invalid executable section";
        executable->push_back({*base+section.VirtualAddress,section.Misc.VirtualSize});
      }
      if(readable_data && (section.Characteristics&IMAGE_SCN_MEM_READ) && !(section.Characteristics&IMAGE_SCN_MEM_EXECUTE)) {
        if(!section.Misc.VirtualSize || section.VirtualAddress>image_size || section.Misc.VirtualSize>image_size-section.VirtualAddress)return "Invalid readable section";
        readable_data->push_back({*base+section.VirtualAddress,section.Misc.VirtualSize});
      }
      if (!(section.Characteristics & IMAGE_SCN_MEM_WRITE) || (section.Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
      if (!section.Misc.VirtualSize || section.VirtualAddress > image_size || section.Misc.VirtualSize > image_size - section.VirtualAddress) return "REFUSED: invalid data section bounds.";
      total += section.Misc.VirtualSize;
      if (total > 64 * 1024 * 1024) return "REFUSED: data sections exceed discovery budget.";
      data->push_back({*base + section.VirtualAddress, section.Misc.VirtualSize});
    }
    if (data->empty()) return "REFUSED: no data sections found.";
  }
  return {};
}

bool StartProbe() {
  const std::unique_lock command_lock(probe::callback_mutex);
  if (!ui_snapshot.complete || ui_snapshot.manager_ticks.size() != 1) {  return false; }
  const auto& tick = ui_snapshot.manager_ticks.front();
  const lgui::Item* minimap = nullptr;
  for (const auto& item : ui_snapshot.items) {
    if (item.class_name!="UIItem" || item.display_name != "PC_UiView_Fight_Prefab" || !item.active) continue;
    if (minimap) {  return false; }
    minimap = &item;
  }
  const bool reuse_context= probe::installed_slot==reinterpret_cast<void**>(prepared_tick.slot)
      && probe::selected_tick==reinterpret_cast<void*>(tick.tick_address) && probe::noop_state.load()==3
      && !probe::mixed_os_threads.load() && !probe::mixed_named_threads.load() && ValidateProbeObjects()
      && (!minimap || (probe_identities[1].address==minimap->live_address && probe_identities[1].slot.serial==minimap->serial));
  probe_identities[0].address = tick.actor_address; probe_identities[0].slot_address = tick.slot_address;
  probe_identities[1]={};
  if(minimap){probe_identities[1].address = minimap->live_address; probe_identities[1].slot_address = minimap->slot_address;}
  for (auto& identity : probe_identities) {
    if(!identity.address)continue;
    if (!Read(identity.address, &identity.object, sizeof(identity.object)) || !Read(identity.slot_address, &identity.slot, sizeof(identity.slot))
        || !ValidateIdentity(Read, identity)) {  return false; }
  }
  if (probe_identities[0].object.index != tick.index || probe_identities[0].slot.serial != tick.serial
      || (minimap && (probe_identities[1].object.index != minimap->index || probe_identities[1].slot.serial != minimap->serial))) {
     return false;
  }
  probe_tick_address = tick.tick_address; probe_tick_vtable = tick.vtable;
  const auto base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
  lgui::Object actor{};
  uintptr_t owner = 0, vtable = 0, entry = 0, dispatch = 0, update = 0;
  MEMORY_BASIC_INFORMATION page{};
  if ((!prepared_tick.execute || !prepared_tick.slot)
      || !Read(tick.actor_address, &actor, sizeof(actor)) || actor.index != tick.index || actor.vtable != tick.actor_vtable
      || (actor.flags & (0x10 | 0x20 | 0x8000 | 0x10000))
      || !Read(tick.tick_address + prepared_tick.owner_offset, &owner, sizeof(owner)) || owner != tick.actor_address
      || !Read(tick.tick_address, &vtable, sizeof(vtable)) || vtable != tick.vtable
      || prepared_tick.slot<tick.vtable || prepared_tick.slot-tick.vtable>=sizeof(tick.entries)
      || !Read(actor.vtable+prepared_tick.actor_slot,&dispatch,sizeof(dispatch)) || dispatch!=prepared_tick.actor_dispatch
      || !Read(actor.vtable+prepared_tick.update_slot,&update,sizeof(update)) || update!=prepared_tick.manager_update
      || !Read(prepared_tick.slot, &entry, sizeof(entry))
      || (entry != prepared_tick.execute && !(probe::installed_slot == reinterpret_cast<void**>(prepared_tick.slot) && entry == reinterpret_cast<uintptr_t>(&probe::Observe)))
      || !VirtualQuery(reinterpret_cast<void*>(prepared_tick.slot), &page, sizeof(page)) || page.Type != MEM_IMAGE
      || page.State != MEM_COMMIT || page.AllocationBase != reinterpret_cast<void*>(base) || (page.Protect & (PAGE_GUARD | PAGE_NOACCESS))) {
     return false;
  }
  {
    alpha_image_base = base;
    if(!prepared_tick.manager_update || !prepared_tick.actor_dispatch) {
      return false;
    }
    probe::tick_action = AlphaTickAction;
    probe::tick_admission.store(+[] {
      if(!canvas_publication_pending.load(std::memory_order_acquire))return;
      // Same lock order as canvas/setter admission. Never block the manager tick
      // behind the overlay; the ready candidate stays pending until acquired.
      const std::unique_lock snapshot_lock(snapshot_mutex,std::try_to_lock);
      if(!snapshot_lock.owns_lock())return;
      const std::unique_lock callback_lock(probe::callback_mutex,std::try_to_lock);
      if(!callback_lock.owns_lock())return;
      const bool previous=std::exchange(probe::executing_action,true);
      try {CanvasAdmission(nullptr);}catch(...) {}
      probe::executing_action=previous;
    },std::memory_order_release);
    probe::tick_tail = [](bool selected,DWORD thread,uint32_t scheduler) {
      WholeUiTick();
      if(!hud_runtime_valid || !HudBusy())return;
          HudTick(selected,thread,scheduler,alpha_context_matched.load());
    };
    probe::restore_outstanding = [] { return HudBusy() || WholeUiBusy(); };
  }
  RefreshGraphicsForWorld(probe_identities[1].address,probe_identities[1].slot.serial);
  if(hud_runtime_valid) {
  ConfigurePartyCapture();
  ConfigureSignalCapture();
  ConfigureNotificationCapture();
  // Prepare the user's state before the new tick can run, not on a later Present.
  QueueInheritance();ApplyInheritancePlan();
  }
  if(reuse_context){return true;}
  probe::validate_live_objects = +[]{return ValidateProbeObjects();};
  probe::noop_state.store(1);
  last_selected_tick_ms=GetTickCount64();
  return probe::Start(reinterpret_cast<void**>(prepared_tick.slot), reinterpret_cast<probe::Tick>(prepared_tick.execute),
                      reinterpret_cast<void*>(tick.tick_address));
}

#include "hud/whole_ui_runtime.inl"
#include "core/runtime_lifecycle.inl"
#include "hud/canvas_runtime.inl"
#include "menu/hotkey_runtime.inl"

// Presentation drives background rebinding and cursor input.
void OnPresent(reshade::api::command_queue*, reshade::api::swapchain* swapchain, const reshade::api::rect*,
               const reshade::api::rect*, uint32_t, const reshade::api::rect*) {
  wuwa::cpu_timing::Poll();
  wuwa::hdr::Pump(swapchain);
  const std::unique_lock snapshot_lock(snapshot_mutex, std::try_to_lock);
  if (!snapshot_lock.owns_lock()) return;
  PumpRuntime();
  const std::unique_lock command_lock(probe::callback_mutex, std::try_to_lock);
  if (!command_lock.owns_lock()) return;
  PumpCameraMotion();
  if(ui_enabled && hud_runtime_valid && runtime_ready && inheritance_pending) {
    ApplyInheritancePlan();
  }
  UpdateHoverCursor(swapchain);
}

#include "menu/enhancer_menu.inl"

}  // namespace
}  // namespace wuwa::inspector

namespace rats::game {
void attach(HMODULE) {
    rats::config::UseEnhancerIni(wuwa::inspector::kProfileSections, "WuWaEnhancer.UI.");
    wuwa::inspector::InitializeBackgroundCursor();
    wuwa::hzb_compat::Use(true);
    wuwa::inline_hook::Reserve(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)));
    reshade::register_event<reshade::addon_event::init_device>(wuwa::inspector::StartGraphics);
    reshade::register_event<reshade::addon_event::destroy_device>(wuwa::pipeline_cache::Destroy);
    reshade::register_event<reshade::addon_event::init_device>(wuwa::inspector::StartCameraMotion);
    reshade::register_event<reshade::addon_event::init_effect_runtime>(wuwa::inspector::InitPresetLibrary);
    reshade::register_event<reshade::addon_event::init_device>(wuwa::inspector::shutdown_compat::Init);
    reshade::register_event<reshade::addon_event::destroy_device>(wuwa::inspector::shutdown_compat::Destroy);
    namespace appearance = wuwa::inspector::appearance;
    reshade::register_event<reshade::addon_event::init_device>(appearance::Load);
    reshade::register_event<reshade::addon_event::init_effect_runtime>(appearance::Init);
    reshade::register_event<reshade::addon_event::destroy_effect_runtime>(appearance::Destroy);
    reshade::register_event<reshade::addon_event::copy_buffer_to_texture>(appearance::Copy);
    reshade::register_event<reshade::addon_event::reshade_overlay>(appearance::Overlay);
    reshade::register_overlay(rats::addon::name, wuwa::inspector::Draw);
    reshade::register_event<reshade::addon_event::reshade_overlay>(wuwa::inspector::PollUiHotkeys);
    reshade::register_event<reshade::addon_event::reshade_open_overlay>(wuwa::inspector::OnHoverOverlay);
    reshade::register_event<reshade::addon_event::present>(wuwa::inspector::OnPresent);
    wuwa::fps::Use(true);
}

void detach(HMODULE) {
    namespace appearance = wuwa::inspector::appearance;
    appearance::Disconnect();
    reshade::unregister_event<reshade::addon_event::init_device>(appearance::Load);
    reshade::unregister_event<reshade::addon_event::init_effect_runtime>(appearance::Init);
    reshade::unregister_event<reshade::addon_event::destroy_effect_runtime>(appearance::Destroy);
    reshade::unregister_event<reshade::addon_event::copy_buffer_to_texture>(appearance::Copy);
    reshade::unregister_event<reshade::addon_event::reshade_overlay>(appearance::Overlay);
    wuwa::fps::Use(false);
    wuwa::hzb_compat::Use(false);
    wuwa::startup_window::Shutdown();
    wuwa::pipeline_cache::Shutdown();
    wuwa::inline_hook::ReleaseUnusedReservation();
    reshade::unregister_event<reshade::addon_event::init_device>(wuwa::inspector::StartGraphics);
    reshade::unregister_event<reshade::addon_event::destroy_device>(wuwa::pipeline_cache::Destroy);
    reshade::unregister_event<reshade::addon_event::init_device>(wuwa::inspector::StartCameraMotion);
    reshade::unregister_event<reshade::addon_event::init_effect_runtime>(wuwa::inspector::InitPresetLibrary);
    reshade::unregister_event<reshade::addon_event::init_device>(wuwa::inspector::shutdown_compat::Init);
    reshade::unregister_event<reshade::addon_event::destroy_device>(wuwa::inspector::shutdown_compat::Destroy);
    reshade::unregister_event<reshade::addon_event::reshade_open_overlay>(wuwa::inspector::OnHoverOverlay);
    reshade::unregister_event<reshade::addon_event::present>(wuwa::inspector::OnPresent);
    reshade::unregister_overlay(rats::addon::name, wuwa::inspector::Draw);
    reshade::unregister_event<reshade::addon_event::reshade_overlay>(wuwa::inspector::PollUiHotkeys);
    rats::config::Shutdown();
}
} // namespace rats::game

#include <rats/entry.hpp>
