#pragma once
#include <atomic>

namespace endfield::camera { extern bool unavailable; }

namespace endfield::camera::detail::freecam {
extern std::atomic_bool requested, active;
}

namespace endfield::world_freeze {
inline std::atomic_bool requested{false}, live{false}, pending_freecam{false};
inline std::atomic_int status{0}; // Off, pending, frozen, failed, cleanup pending, cleanup failed.
// Revoke the request on exit, including failed startup and unsupported camera changes.
// The Lua callback retains ownership until it acknowledges native cleanup.
inline void ToggleWithFreecam() {
  namespace freecam = camera::detail::freecam;
  if (freecam::requested.load() && (pending_freecam.load() || requested.load() || live.load())) {
    pending_freecam.store(false);
    freecam::requested.store(false);
    requested.store(false);
    status.store(live.load() ? 4 : 0);
  } else {
    pending_freecam.store(true);
    freecam::requested.store(true);
    status.store(1);
  }
}
inline void EnforceFreecam(bool available = true) {
  namespace freecam = camera::detail::freecam;
  if (!available || !freecam::requested.load()) {
    const bool pending = pending_freecam.exchange(false);
    if (requested.exchange(false) || pending) status.store(live.load() ? 4 : 0);
    return;
  }
  if (freecam::active.load()) {
    if (pending_freecam.exchange(false)) {
      status.store(1);
      requested.store(true);
    }
  } else if (requested.exchange(false)) status.store(live.load() ? 4 : 0);
}
inline constexpr const char* kStartScript = R"lua(
local ok,err=pcall(function()
  local s=rawget(_G,'__RenoDXWorldFreeze')
  if not GameWorld or not GameWorld.isInited then error('World is not ready') end
  if not s then
    local manager=UIWorldFreezeManager
    local config=require_ex('UI/Panels/PanelConfig').config
    local source='RenoDX.Enhancer.FreecamFreeze'
    assert(manager and type(manager._OnPanelActivate)=='function' and type(manager._OnPanelDeActivate)=='function'
      and type(manager.m_activePanels)=='table' and type(manager.m_pauseGameModePanels)=='table'
      and type(config)=='table' and TimerManager and Time,'Native freeze manager unavailable')
    assert(not config[source] and not manager.m_activePanels[source] and not manager.m_pauseGameModePanels[source],
      'Freeze source already owned')
    local descriptor={freezeWorld=true,dontPauseGameMode=false}
    s={manager=manager,config=config,descriptor=descriptor,source=source,expires=Time.unscaledTime+2,timer=nil,expired=false}
    function s.stop()
      if s.stopped then
        if rawget(_G,'__RenoDXWorldFreeze')==s then rawset(_G,'__RenoDXWorldFreeze',nil) end
        return
      end
      if s.closeFailed then error('Native freeze cleanup failed; restart required') end
      if s.timer then TimerManager:ClearTimer(s.timer);s.timer=nil end
      assert(s.config[s.source]==s.descriptor,'Freeze source ownership changed')
      local success,reason=pcall(s.manager._OnPanelDeActivate,s.manager,s.source)
      if not success then s.closeFailed=true;error(reason) end
      assert(not s.manager.m_activePanels[s.source] and not s.manager.m_pauseGameModePanels[s.source],
        'Native freeze source was not released')
      s.config[s.source]=nil
      s.stopped=true
      if rawget(_G,'__RenoDXWorldFreeze')==s then rawset(_G,'__RenoDXWorldFreeze',nil) end
    end
    function s.watch()
      s.timer=nil
      if Time.unscaledTime>=s.expires or not GameWorld or not GameWorld.isInited then
        s.expired=true
        -- Lua owns this callback, so cleanup still runs if the addon is unloaded.
        local success=pcall(s.stop)
        if success then rawset(_G,'__RenoDXWorldFreeze',s) end
        return
      end
      s.timer=TimerManager:StartTimer(1,s.watch,true)
    end
    config[source]=descriptor
    rawset(_G,'__RenoDXWorldFreeze',s)
    -- Arm cleanup before acquiring the native freeze source.
    s.timer=TimerManager:StartTimer(1,s.watch,true)
    assert(type(s.timer)=='number' and s.timer>0,'Freeze cleanup timer unavailable')
    manager:_OnPanelActivate(source)
  end
  assert(not s.expired and not s.closeFailed,'Freeze lease ended')
  assert(UIWorldFreezeManager==s.manager and s.config[s.source]==s.descriptor
    and s.manager.m_activePanels[s.source] and s.manager.m_pauseGameModePanels[s.source]
    and s.manager.m_timeScaleHandle~=-1,'Native freeze manager did not apply the pause')
  s.expires=Time.unscaledTime+2
end)
return ok,ok and '' or tostring(err)
)lua";
inline constexpr const char* kStopScript = R"lua(
local ok,err=pcall(function()
  local s=rawget(_G,'__RenoDXWorldFreeze')
  if s then s.stop() end
end)
return ok,ok and '' or tostring(err)
)lua";
}
