#pragma once
#include <atomic>
#include <mutex>
#include <string>

namespace endfield::mouse_smoothing {
inline float disabled = 0.f;
inline std::atomic_bool requested = false;
inline std::atomic_bool unavailable = false;
inline std::mutex status_mutex;
inline std::string status = "Waiting for game-thread callback";

// Runs on the existing LuaManager game-thread bridge. No camera/native detour.
inline constexpr char kScript[] = R"lua(
if not LuaUpdate or not UIManager or not PanelId or not CameraManager then return false end
local name='__RenoDXMouseSmoothing'
local previous=rawget(_G,name)
if previous then previous.stop() end
local s={expires=Time.realtimeSinceStartup+1,ticks=0,accepted=0,hitsH=0,hitsV=0,pendingH=0,pendingV=0,gapH=0,gapV=0,deltaH=0,deltaV=0,blendH=-1,blendV=-1,state='Waiting for level camera'}
local update=LuaUpdate
local function unbind()
    if s.actions and s.actions[s.key]==s.wrapper then s.actions[s.key]=s.saved end
    s.panel=nil;s.wrapper=nil;s.saved=nil;s.actions=nil;s.key=nil
end
function s.stop()
    unbind()
    if s.callback then update:Remove(s.callback);s.callback=nil end
    if rawget(_G,name)==s then rawset(_G,name,nil) end
end
local function eligible(panel)
    if not DeviceInfo.usingKeyboard or InputManagerInst.usingController
        or InputManager.cursorVisible or not panel:CanMoveCam()
        or not UIManager.commonTouchPanel.groupEnabled then return nil,'Mouse look not active' end
    local camera=CameraManager:GetMainLevelCameraController()
    if IsNull(camera) or CameraManager.curController~=camera
        or CameraManager.curActiveController~=camera or camera.isMotionSmoothingPaused then return nil,'Main camera inactive or paused' end
    local brain=CameraManager.cinemachineBrainCpt
    if IsNull(brain) or brain.IsBlending then return nil,'Camera blend active' end
    local status=camera.gameplayStatus
    if status.ignoreInput or status.setByAnimatedCamera or status.inLockEntering
        or status.recenterInThisFrame or status.targetLockedByWaterDrone then return nil,'Scripted camera or input restriction' end
    return camera
end
local function finishAxis(param,config,axis,before,current)
    local target=axis=='horizontal' and 'horizontalAngle' or 'verticalValue'
    local clamped=axis=='horizontal' and 'clampedHorizontalAngle' or 'clampedVerticalValue'
    -- Never consume a pre-existing scripted/controller tween or bypass limits.
    if param[target]==before then return end
    local suffix=axis=='horizontal' and 'H' or 'V'
    local speed=axis..'TweenSpeed'
    local saved=config[speed]
    if type(saved)~='number' or saved~=saved then return end
    s['blend'..suffix]=math.min(1,math.max(0,saved*Time.deltaTime))
    s['gap'..suffix]=before-current
    if before~=current then s['pending'..suffix]=s['pending'..suffix]+1;return end
    if param[target]~=param[clamped] then s.state='Native angle limit';return end
    local ok,err=pcall(function()
        config[speed]=1
        -- alpha=clamp(speed*dt,0,1)=1, only for this one accepted mouse axis.
        if axis=='horizontal' then param:_TweenHorizontalAngle(1)
        else param:_TweenVerticalValue(1) end
    end)
    -- Restore even if the tween invocation fails. Keep a strong reference for retry.
    local restored,restoreError=pcall(function() config[speed]=saved end)
    if not restored then s.restore={config=config,key=speed,value=saved};error(restoreError) end
    if not ok then error(err) end
    local moved=param[axis=='horizontal' and 'currHorizontalAngle' or 'currVerticalValue']-current
    s['delta'..suffix]=moved
    if moved~=0 then s['hits'..suffix]=s['hits'..suffix]+1 end
end
function s.report()
    return string.format('%s; bound=%s ticks=%d eligible=%d changed H/V=%d/%d pending H/V=%d/%d gap H/V=%.9g/%.9g last change H/V=%.9g/%.9g vanilla blend H/V=%.4g/%.4g',
        s.state,tostring(s.wrapper~=nil),s.ticks,s.accepted,s.hitsH,s.hitsV,s.pendingH,s.pendingV,s.gapH,s.gapV,s.deltaH,s.deltaV,s.blendH,s.blendV)
end
local function bind()
    local panel=UIManager.m_openedPanels[PanelId.LevelCamera]
    local group=update.m_groups.Tick
    local key=panel and panel.m_updateKey
    if s.panel==panel and s.key==key and s.actions==group.m_bindingActions
        and s.actions and s.actions[key]==s.wrapper then return end
    unbind()
    if not panel or not key or key<0 or group.m_lazyDelActions[key] then s.state='Waiting for level camera';return end
    local original=group.m_bindingActions[key]
    if type(original)~='function' then return end
    -- The live panel owns this exact Tick key. Shipping Lua can omit/change
    -- source filenames and upvalue names, so validate the captured object itself.
    local ownsPanel=false
    for i=1,16 do
        local name,value=debug.getupvalue(original,i)
        if not name then break end
        if value==panel then ownsPanel=true;break end
    end
    if not ownsPanel then error('LevelCamera input callback owner unavailable') end
    xlua.private_accessible(typeof(CS.Beyond.Gameplay.View.CameraControlParam))
    s.saved=original;s.panel=panel;s.actions=group.m_bindingActions;s.key=key
    s.wrapper=function(...)
        -- Inspection failure must never swallow the game's input callback.
        s.ticks=s.ticks+1
        local ok,camera,reason=pcall(eligible,panel)
        if not ok then s.failure=tostring(camera);return original(...) end
        s.state=reason or 'Mouse look eligible'
        if s.failure or not camera or Time.realtimeSinceStartup>s.expires then return original(...) end
        s.accepted=s.accepted+1
        local param,config,h,v,ch,cv
        ok=pcall(function()
            param=camera.param;config=param.config
            h=param.horizontalAngle;v=param.verticalValue
            ch=param.currHorizontalAngle;cv=param.currVerticalValue
        end)
        if not ok then s.failure='Camera parameter snapshot failed';return original(...) end
        -- _UpdateCamera reads Mouse X/Y in keyboard mode. Do not wrap _MoveCamera:
        -- it also receives scripted MOVE_LEVEL_CAMERA and touch/controller messages.
        local finished=original(...)
        local applied,err=pcall(function()
            if eligible(panel)~=camera or camera.param~=param or param.config~=config then return end
            finishAxis(param,config,'horizontal',h,ch)
            finishAxis(param,config,'vertical',v,cv)
        end)
        if not applied then s.failure=tostring(err) end
        return finished
    end
    s.actions[key]=s.wrapper
end
function s.set(enabled)
    if s.restore then
        local r=s.restore
        local ok,err=pcall(function() r.config[r.key]=r.value end)
        if not ok then return false,tostring(err) end
        s.restore=nil
    end
    if not enabled then s.stop();return true end
    if s.failure then unbind();return false,s.failure end
    s.expires=Time.realtimeSinceStartup+1
    local ok,err=pcall(bind)
    if not ok then s.failure=tostring(err);unbind();return false,s.failure end
    return true
end
rawset(_G,name,s)
s.callback=update:Add('Tick',function()
    if Time.realtimeSinceStartup>s.expires then
        -- The normal path never leaves modified config between callbacks.
        if s.restore then s.set(false) else s.stop() end
    end
end)
return true
)lua";
}  // namespace endfield::mouse_smoothing
