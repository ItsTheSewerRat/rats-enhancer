#pragma once

namespace endfield::ui_visibility::detail {

inline constexpr char kScript[] = R"lua(
if not LuaUpdate or not UIManager or not PanelId or not CameraManager then return false end
local name = '__RenoDXMiniUIVisibility'
local previous = rawget(_G, name)
if previous then previous.stop() end
local s = { mask = 0, saved = {}, targets = {}, callbacks = {}, camera = nil, generation = 0, nextApply = 0 }
s.fades = {};s.rules = {};s.auto = {};s.messages = {};s.animations = {};s.bounds = {};s.diagnostics = {};s.reported = {}
s.promoted = {}
s.wrapperCache={};s.hoverGeometry={};s.elementRules={}
s.pathCache={};s.uiMessages={};s.badges={}
s.fadeJobs={};s.fadeSerial=0;s.components={};s.nextFade=0
local update = LuaUpdate
local key = 'RenoDX.Mini.UIVisibility'
local repairQuestLayout
local function restorePromoted(unusedOnly)
    for target,owned in pairs(s.promoted) do
        if not unusedOnly or owned.generation~=s.generation then
            if not IsNull(target) and target.parent==owned.outside and not owned.info.isOutside and not IsNull(owned.parent) then
                target:SetParent(owned.parent,false)
                target.localPosition=owned.position;target.localRotation=owned.rotation;target.localScale=owned.scale
                target:SetSiblingIndex(owned.index)
                if not owned.expand.m_isExpanded and not IsNull(owned.group) and owned.group.alpha==1 then owned.group.alpha=owned.alpha end
            end
            s.promoted[target]=nil;s.targets={};s.bounds={};s.visible={}
        end
    end
end
local function restore(unusedOnly)
    for graphic,fade in pairs(s.fades) do
        if not unusedOnly or fade.generation~=s.generation then
            if not IsNull(graphic) and math.abs(graphic.color.a-fade.applied)<.0001 then
                local color=graphic.color;color.a=fade.original;graphic.color=color
            end
            s.fades[graphic]=nil
        end
    end
    for graphic, saved in pairs(s.saved) do
        if not unusedOnly or saved.generation ~= s.generation then
            if not IsNull(graphic) and graphic.enabled == false and saved.enabled then graphic.enabled = true end
            s.saved[graphic] = nil
        end
    end
    for target, cached in pairs(s.targets) do
        if not unusedOnly or cached.generation ~= s.generation then s.targets[target] = nil end
    end
end
local function ownsAnimation(motion)
    return not IsNull(motion.wrapper) and (motion.wrapper.curStateName==motion.clip
        or (motion.done and motion.hidden and IsNull(motion.wrapper.curTween)
            and (motion.wrapper.curStateName==nil or motion.wrapper.curStateName=='')))
        and (IsNull(motion.wrapper.curTween) or motion.wrapper.curTween==motion.tween)
end
local function restoreAnimations(unusedOnly)
    for target,motion in pairs(s.animations) do
        if not unusedOnly or motion.generation~=s.generation then
            motion.serial=motion.serial+1
            if ownsAnimation(motion) then
                motion.wrapper:ClearTween(false)
                motion.wrapper:SampleToInAnimationEnd()
            end
            s.animations[target]=nil
        end
    end
end
local function restoreCamera()
    if s.camera then
        s.camera:RemoveUICamCullingMaskConfig(key)
        s.camera = nil
    end
end
function s.stop()
    restorePromoted()
    restoreAnimations()
    restore()
    if repairQuestLayout and s.questLayout then pcall(repairQuestLayout,s.questLayout.panel,false,true) end
    s.questLayout=nil
    restoreCamera()
    for _, id in ipairs(s.callbacks) do update:Remove(id) end
    s.callbacks = {}
    if s.messageManager then
        for _, id in ipairs(s.messages) do s.messageManager:Unregister(id) end
    end
    s.messages = {}
    if s.uiManager then for _,id in ipairs(s.uiMessages) do s.uiManager:Unregister(id) end end
    s.uiMessages={};s.pathCache={}
    for badge,watch in pairs(s.badges) do
        if badge.m_onAfterApplyState==watch.callback then badge.m_onAfterApplyState=watch.previous end
    end
    s.badges={}
    if rawget(_G, name) == s then rawset(_G, name, nil) end
end
local function guarded(action,label)
    local clock=s.capture and s.capture~=0 and label and CS.UnityEngine.Time
    local started=clock and clock.realtimeSinceStartupAsDouble
    local ok, err = xpcall(action, debug.traceback)
    if started then
        if s.profileSession~=s.capture then s.profile={};s.profileSession=s.capture;s.nextProfile=Time.realtimeSinceStartup+5 end
        local elapsed=math.max(0,(clock.realtimeSinceStartupAsDouble-started)*1000)
        local stats=s.profile[label] or {count=0,total=0,peak=0}
        stats.count=stats.count+1;stats.total=stats.total+elapsed;stats.peak=math.max(stats.peak,elapsed)
        s.profile[label]=stats
    end
    if not ok then
        s.failure = err
        pcall(restorePromoted)
        pcall(restoreAnimations)
        pcall(restore)
        pcall(restoreCamera)
    end
end
local function suspend(component)
    if IsNull(component) then return end
    local enabled = component.enabled
    local saved = s.saved[component]
    if not saved then
        saved = { enabled = enabled }
        s.saved[component] = saved
    elseif enabled then
        saved.enabled = true
    end
    saved.generation = s.generation
    -- A settled hidden graphic needs only enabled-state enforcement. Keep its
    -- saved fade alpha for restoration without reading/writing color again.
    if s.fades[component] then s.fades[component].generation=s.generation end
    if enabled then component.enabled = false end
end
-- Share one bounded hierarchy scan between fade and hide. Remainder exclusions
-- are rebuilt during resolution, so compare their members rather than identity.
local function targetGraphics(target, excluded)
    local object = target.gameObject
    local cached = s.targets[object]
    local same=cached and cached.excluded==excluded
    if not same and cached and type(excluded)=='table' and excluded.targets
        and type(cached.excluded)=='table' and cached.excluded.targets then
        same=#excluded.targets==#cached.excluded.targets
        for i,value in ipairs(excluded.targets) do
            if cached.excluded.targets[i]~=value then same=false;break end
        end
    end
    if not cached or not same then
        cached = { excluded = excluded, graphics = {} }
        local exclusions={}
        if type(excluded)=='table' and excluded.targets then
            for _,value in ipairs(excluded.targets) do if not IsNull(value) then exclusions[value.transform]=true end end
        elseif not IsNull(excluded) then exclusions[excluded.transform]=true end
        local membership={}
        -- Memoize ancestry once per scan rather than testing every graphic
        -- against every button with managed IsChildOf calls.
        local function isExcluded(transform)
            if IsNull(transform) then return false end
            if membership[transform]~=nil then return membership[transform] end
            local result=exclusions[transform] or isExcluded(transform.parent)
            membership[transform]=result;return result
        end
        local hasExclusions=next(exclusions)~=nil
        local graphics = object:GetComponentsInChildren(typeof(CS.UnityEngine.UI.Graphic), true)
        for i = 0, graphics.Length - 1 do
            local graphic = graphics[i]
            if not hasExclusions or not isExcluded(graphic.transform) then
                cached.graphics[#cached.graphics + 1] = graphic
            end
        end
        s.targets[object] = cached
    end
    cached.generation = s.generation
    return cached.graphics
end
local function hide(target, excluded, preserveLayout)
    if IsNull(target) then return end
    for _, graphic in ipairs(targetGraphics(target,excluded)) do
        if preserveLayout then
            -- Disabled quest graphics lose their preferred size during native
            -- layout rebuilds. Keep them enabled and own only their alpha.
            local color=graphic.color
            local fade=s.fades[graphic]
            if not fade then fade={original=color.a};s.fades[graphic]=fade
            elseif math.abs(color.a-fade.applied)>.0001 then fade.original=color.a end
            fade.applied=0;fade.generation=s.generation;fade.serial=s.fadeSerial
            if color.a~=0 then color.a=0;graphic.color=color end
        else
            suspend(graphic)
        end
    end
end
-- Share parent checks across siblings, while refreshing native state every
-- policy pass. Owned native clips may hide their subtree during a reveal.
local function nativeHierarchy(transform)
    if IsNull(transform) then return {visible=true} end
    if s.visible[transform] then return s.visible[transform] end
    local parent=nativeHierarchy(transform.parent)
    local motion=s.animations[transform.gameObject]
    local owned=motion and ownsAnimation(motion)
    local result={owned=owned or parent.owned,moving=parent.moving or (owned and not motion.done)}
    local components=s.components[transform]
    if not components then
        components={canvas=transform:GetComponent(typeof(CS.UnityEngine.Canvas)),
            group=transform:GetComponent(typeof(CS.UnityEngine.CanvasGroup))}
        s.components[transform]=components
    end
    components.generation=s.generation
    local canvas,group=components.canvas,components.group
    result.visible=parent.visible and (IsNull(canvas) or canvas.enabled or s.saved[canvas]~=nil)
        and (result.owned or IsNull(group) or group.alpha>=.01)
    s.visible[transform]=result;return result
end
local function nativeVisible(target)
    return not IsNull(target) and target.gameObject.activeInHierarchy and nativeHierarchy(target.transform).visible
end
-- MissionHud.OnShow normally recomputes the scroll viewport from live content.
-- Our direct reveal clip does not call OnShow. Any rebuild during a transition
-- can therefore leave a short viewport after text or animation geometry settles.
-- Check the game's desktop height invariant, then use its own adaptation method
-- once per stable mismatch. Never force dimensions, disable masks or unfold UI.
repairQuestLayout=function(panel,hidden,immediate)
    if not panel or DeviceInfo.usingTouch then
        s.questLayout=nil;return
    end
    local view=panel.view
    local content,head,root,layout=view.objectiveContent,view.missionHeadNode,view.leftNode,view.leftNodeVerticalLayoutGroup
    if IsNull(content) or IsNull(head) or IsNull(root) or IsNull(layout)
        or type(panel._RebuildLayoutAndAdaptByDevice)~='function' then s.questLayout=nil;return end
    local state=s.questLayout
    if not state or state.panel~=panel or state.root~=root then
        state={panel=panel,root=root};s.questLayout=state
    end
    if not s.level or hidden or s.mask%2~=0 or panel.m_isOrderPlaying or not nativeVisible(root)
        or (not IsNull(panel.animationWrapper) and not IsNull(panel.animationWrapper.curTween))
        or (not IsNull(view.animationWrapper) and not IsNull(view.animationWrapper.curTween))
        or (panel.m_tween and panel.m_tween:IsPlaying()) then
        state.pending=true;state.stamp=nil;return
    end
    local contentRect,headRect,rootRect=content.rect,head.rect,root.rect
    local expected=contentRect.height+headRect.height+layout.padding.vertical+layout.spacing
    -- After a reveal also reflow the nested ScrollRect/mask, even when the
    -- outer height is already correct. Native layout owns their relationship.
    if not state.pending and not (rootRect.height+.5<expected) then state.stamp=nil;return end
    local stamp=table.concat({contentRect.width,contentRect.height,headRect.height,rootRect.width,rootRect.height,expected},':')
    if state.stamp~=stamp then
        state.stamp=stamp;state.after=Time.realtimeSinceStartup+.1;state.tried=false
    end
    if state.tried or (not immediate and Time.realtimeSinceStartup<state.after) then return end
    state.tried=true;state.pending=false
    local ok,err=pcall(panel._RebuildLayoutAndAdaptByDevice,panel)
    if not ok and not s.reported.questLayout then
        s.reported.questLayout=true;s.diagnostics[#s.diagnostics+1]='quest layout: '..tostring(err)
    end
    s.bounds[root]=nil;s.hoverGeometry[root]=nil
end
-- Button groups have no independent panel exit clip. Fade their renderers without
-- touching layout, native CanvasGroup alpha, or AIC/inventory mode animations.
local function explicitlyHidden(bit)
    return (type(bit)=='number' and math.floor(s.mask/bit)%2==1) or (s.rules[bit] and s.rules[bit].hidden)
end
local function fadedHidden(bit,target,hidden,excluded,nativeAnimation)
    if IsNull(target) then return hidden end
    if explicitlyHidden(bit) or not s.rules[bit] then return hidden end
    -- Native panel clips own the hide/reveal animation; only multiply opacity.
    local state=not nativeAnimation and s.auto[bit]
    local opacity=1-math.max(0,math.min(100,s.rules[bit].transparency or 0))/100
    if not state and opacity==1 then return hidden end
    local progress,value,moving=1,1,false
    if state then
        local now=Time.realtimeSinceStartup
        if state.fadeHidden~=hidden then
            state.fadeFrom=state.fadeValue or 1;state.fadeStart=now;state.fadeHidden=hidden
        end
        progress=math.min(1,(now-state.fadeStart)/.2)
        value=state.fadeFrom+((hidden and 0 or 1)-state.fadeFrom)*(progress*progress*(3-2*progress))
        state.fadeValue=value
        moving=progress<1 and state.fadeFrom~=(hidden and 0 or 1)
    end
    value=value*opacity
    if (moving or opacity<1) and not s.fadeOnly then
        s.fadeJobs[#s.fadeJobs+1]={bit=bit,target=target,hidden=hidden,excluded=excluded,nativeAnimation=nativeAnimation}
    end
    -- Full visibility needs no owned alpha. restore() releases the last fade.
    if value==1 and not hidden then
        if s.fadeOnly then
            for _,graphic in ipairs(targetGraphics(target,excluded)) do
                local fade=s.fades[graphic]
                if fade then
                    if not IsNull(graphic) and math.abs(graphic.color.a-fade.applied)<.0001 then
                        local color=graphic.color;color.a=fade.original;graphic.color=color
                    end
                    s.fades[graphic]=nil
                end
            end
        end
        return false
    end
    if hidden and progress>=1 and state and state.fadeSettled then return true end
    for _,graphic in ipairs(targetGraphics(target,excluded)) do
        if not IsNull(graphic) then
            local color=graphic.color
            local current=color.a
            local fade=s.fades[graphic]
            if not fade then fade={original=current};s.fades[graphic]=fade
            elseif fade.serial==s.fadeSerial then goto nextGraphic
            elseif math.abs(current-fade.applied)>.0001 then fade.original=current end
            fade.applied=fade.original*value;fade.generation=s.generation;fade.serial=s.fadeSerial
            if math.abs(current-fade.applied)>.0001 then color.a=fade.applied;graphic.color=color end
        end
        ::nextGraphic::
    end
    if state then state.fadeSettled=hidden and progress>=1 end
    return hidden and progress>=1,moving or opacity<1
end
local function animateFades()
    s.fadeSerial=s.fadeSerial+1;s.fadeOnly=true
    local fadeTick=Time.realtimeSinceStartup>=s.nextFade
    if fadeTick then s.nextFade=Time.realtimeSinceStartup+1/60 end
    for i=#s.fadeJobs,1,-1 do
        local job=s.fadeJobs[i]
        if fadeTick or (s.rules[job.bit] and (s.rules[job.bit].transparency or 0)>0) then
            local hidden,moving=fadedHidden(job.bit,job.target,job.hidden,job.excluded,job.nativeAnimation)
            if hidden then hide(job.target,job.excluded) end
            if not moving then table.remove(s.fadeJobs,i) end
        end
    end
    s.fadeOnly=false
end
-- Only use the wrapper on this element (or its known panel wrapper), never a
-- descendant's unrelated animation or the whole MainHud for an individual group.
local function animatedHidden(bit,target,wrapper,hidden)
    if IsNull(target) then return hidden end
    local object=target.gameObject
    if explicitlyHidden(bit) or not s.rules[bit] then return hidden end
    if not s.auto[bit] then return hidden end
    local cached=s.wrapperCache[object]
    if not cached or (not IsNull(wrapper) and cached.wrapper~=wrapper) then
        if IsNull(wrapper) then wrapper=object:GetComponent(typeof(CS.Beyond.UI.UIAnimationWrapper)) end
        cached={wrapper=wrapper,usable=not IsNull(wrapper) and wrapper:GetOutClipLength()>0 and wrapper:GetInClipLength()>0}
        s.wrapperCache[object]=cached
        -- Diagnostic discovery belongs to widget creation, not the policy loop.
        local description=tostring(bit)..':'..tostring(object.name)..': wrapper='..tostring(not IsNull(wrapper))
        if not s.reported[description] then
            s.reported[description]=true
            s.diagnostics[#s.diagnostics+1]=description
        end
    end
    cached.generation=s.generation
    wrapper=cached.wrapper
    if not cached.usable or IsNull(wrapper) then return hidden end
    local motion=s.animations[object]
    if motion and motion.wrapper~=wrapper then motion=nil end
    if not motion then
        if not hidden or not nativeVisible(target) then return hidden end
        motion={wrapper=wrapper,serial=0};s.animations[object]=motion
    end
    motion.generation=s.generation
    if not hidden and motion.clip and not ownsAnimation(motion) then
        -- A quest update or native screen transition has taken over. Its own
        -- reveal clip must finish without being replaced by our generic in clip.
        motion.serial=motion.serial+1;s.animations[object]=nil
        return false
    end
    -- A native transition may clear our tween without invoking its completion
    -- callback while leaving the same clip name. The old hidden/visible state
    -- alone cannot prove that its final pose was reached. Resume only that
    -- abandoned clip; a different live tween remains owned by the game.
    if motion.clip and not motion.done and IsNull(wrapper.curTween)
        and wrapper.curStateName==motion.clip then motion.resume=true end
    -- Let native screen transitions own their animation. Reapply only after
    -- returning to gameplay, without restarting our own in/out clips each tick.
    local gameplay=s.level and s.mask%2==0
    if not gameplay then motion.resume=true;return hidden and motion.done or false end
    if motion.resume and not nativeVisible(target) then return hidden and motion.done or false end
    if motion.hidden~=hidden or motion.resume then
        motion.resume=false;motion.hidden=hidden;motion.done=false;motion.serial=motion.serial+1
        local serial=motion.serial
        if ownsAnimation(motion) then wrapper:ClearTween(false) end
        -- Play the actual clip directly. PlayIn/OutAnimation can skip a clip
        -- when the wrapper already reports that state after a native transition.
        local clip=hidden and wrapper.animationOut or wrapper.animationIn
        wrapper:PlayWithTween(clip.name,function()
            if s.animations[object]==motion and motion.serial==serial then motion.done=true end
        end,hidden and CS.Beyond.UI.UIConst.AnimationState.Out or CS.Beyond.UI.UIConst.AnimationState.In)
        motion.clip=wrapper.curStateName;motion.tween=wrapper.curTween
    end
    return hidden and motion.done
end
local function contextBlocked(rule)
    return (rule.hideCombat and not rule.revealCombat and s.combat) or (rule.hideAic and s.aic)
        or (rule.hideDijiang and s.ship) or (rule.hideOutside and (s.dungeon or s.ship or (not rule.dialogue and not s.level)))
end
-- The native overflow container collapses to zero scale. Borrow the button's
-- normal parent rather than opening the entire menu or activating locked UI.
local function revealOverflow(id,rule,info,notification)
    if not (rule.autoHide or rule.hideCombat or rule.hideAic or rule.hideDijiang or rule.hideOutside) then return end
    local target=info.viewNode and info.viewNode.transform
    local expand=info.belongNode and info.belongNode.expandNode
    if IsNull(target) or not expand or IsNull(info.oriParentTrans) then return end
    local owned=s.promoted[target]
    local state=s.auto[id]
    local holding=owned and state and rule.autoHide and Time.realtimeSinceStartup-state.last<(rule.idle or 15)
    if not rule.revealNotification or not (notification or holding) or rule.hidden or contextBlocked(rule)
        or not s.level or s.mask%2~=0 or not DeviceInfo.usingKeyboard or expand.m_isExpanded or info.isOutside
        or not target.gameObject.activeInHierarchy or not nativeVisible(info.oriParentTrans) then return end
    -- Leave an in-flight native collapse/expand animation to its owner.
    if expand.view and expand.view.animationWrapper and not IsNull(expand.view.animationWrapper.curTween) then return end
    if owned and target.parent~=owned.outside then s.promoted[target]=nil;owned=nil end
    if not owned then
        if target.parent~=expand.transform then return end
        local group=target:GetComponent(typeof(CS.UnityEngine.CanvasGroup))
        owned={info=info,expand=expand,parent=target.parent,outside=info.oriParentTrans,index=target:GetSiblingIndex(),
            position=target.localPosition,rotation=target.localRotation,scale=target.localScale,
            group=group,alpha=not IsNull(group) and group.alpha or nil}
        s.promoted[target]=owned
        target:SetParent(owned.outside,false)
        target:SetAsLastSibling()
        if not IsNull(group) then group.alpha=1 end
        s.targets={};s.bounds={};s.visible={}
    end
    owned.generation=s.generation
end
local function observedHidden(bit,targets,hidden)
    s.observed=s.observed or {}
    for _,target in ipairs(targets) do
        if not IsNull(target) then s.observed[bit]=hidden;break end
    end
    return hidden
end
local function automaticHidden(bit, targets, playing, notification)
    if explicitlyHidden(bit) then
        if s.auto[bit] then s.auto[bit].groupHover=false;s.auto[bit].usable=false end
        return observedHidden(bit,targets,true) -- Explicit hide always wins.
    end
    local rule=s.rules[bit]
    if not rule then s.auto[bit]=nil;return observedHidden(bit,targets,false) end
    if not (rule.autoHide or rule.hideCombat or rule.hideAic or rule.hideDijiang or rule.hideOutside) then
        s.auto[bit]=nil;return observedHidden(bit,targets,false)
    end
    local t=Time.realtimeSinceStartup
    local state=s.auto[bit]
    if not state then state={last=t,armed=false};s.auto[bit]=state end
    local native=false
    for _,target in ipairs(targets) do native=native or nativeVisible(target) end
    local level=rule.dialogue or s.level
    local combat=s.combat
    local blocked=contextBlocked(rule)
    local usable=native and level and not blocked and s.mask%2==0
    -- Panels often arrive after a long loading screen. Do not expire their
    -- first idle interval before a resting hover area can even be captured.
    if usable and not state.seen then
        state.seen=true;state.last=rule.dialogue and -math.huge or t;state.hidden=false
    end
    if rule.dialogue and not state.native then state.last=-math.huge end
    local inside=false
    if usable then
        for _,target in ipairs(targets) do
            local moving=nativeHierarchy(target.transform).moving
            if not state.hidden and not moving then
                local transform=target.transform
                local position,rect=transform.position,transform.rect
                local cached=s.hoverGeometry[target]
                local x,y=position and position.x,position and position.y
                local width,height=rect and rect.width,rect and rect.height
                if not cached or cached.x~=x or cached.y~=y or cached.width~=width or cached.height~=height then
                    s.bounds[target]=nil;s.hoverGeometry[target]={x=x,y=y,width=width,height=height}
                end
            end
            if not s.bounds[target] and not moving and nativeVisible(target) then
                -- Keep the resting hit rectangle when the native clip slides it off-screen.
                local ok,bounds=pcall(function()
                    local rects={}
                    if bit==64 or bit==128 or bit==2048 then
                        local buttons=target.gameObject:GetComponentsInChildren(typeof(CS.UnityEngine.UI.Selectable),false)
                        for i=0,buttons.Length-1 do
                            if buttons[i].gameObject.activeInHierarchy then rects[#rects+1]=buttons[i].transform end
                        end
                    end
                    -- Button groups often stretch across the entire HUD; never use
                    -- their container as the hover target for either button section.
                    if bit==16 then
                        local graphics=target.gameObject:GetComponentsInChildren(typeof(CS.UnityEngine.UI.Graphic),false)
                        for i=0,graphics.Length-1 do
                            local graphic=graphics[i]
                            if graphic.gameObject.activeInHierarchy and graphic.enabled then rects[#rects+1]=graphic.transform end
                        end
                    end
                    if #rects==0 and bit~=64 and bit~=128 and bit~=2048 then rects[1]=target.transform end
                    local result={}
                    for _,rect in ipairs(rects) do
                        local screenRect=CS.Beyond.UI.UIUtils.RectTransformToScreenRect(rect,CameraManager.uiCamera)
                        local padding=bit==32 and 0 or 12
                        local x1,x2=math.min(screenRect.xMin,screenRect.xMax),math.max(screenRect.xMin,screenRect.xMax)
                        local y1,y2=math.min(screenRect.yMin,screenRect.yMax),math.max(screenRect.yMin,screenRect.yMax)
                        if x2-x1>1 and y2-y1>1 then result[#result+1]={x1-padding,y1-padding,x2+padding,y2+padding} end
                    end
                    return result
                end)
                if ok then s.bounds[target]=bounds
                elseif not ok and not s.reported['bounds:'..tostring(bit)] then
                    s.reported['bounds:'..tostring(bit)]=true
                    s.diagnostics[#s.diagnostics+1]='hover '..tostring(bit)..': '..tostring(bounds)
                end
            end
            if DeviceInfo.usingKeyboard and InputManager.cursorVisible and nativeVisible(target) then
                local bounds=s.bounds[target]
                local mouse=InputManager.mousePosition
                if bounds then
                    for _,rect in ipairs(bounds) do
                        inside=inside or (mouse.x>=rect[1] and mouse.y>=rect[2] and mouse.x<=rect[3] and mouse.y<=rect[4])
                    end
                elseif bit~=64 and bit~=128 then inside=inside or UIUtils.isScreenPosInRectTransform(mouse,target.transform,CameraManager.uiCamera) end
            end
        end
    end
    if not usable then state.armed=false
    elseif not inside then state.armed=true end
    state.usable=usable
    state.groupHover=usable and rule.revealHover and rule.revealGroupHover and inside and state.armed
    if usable then
        if (rule.revealHover or state.hidden==false) and inside and state.armed then state.last=t end
        if rule.revealMenus and not rule.dialogue and state.native==false then state.last=t end
        if rule.revealCombat and combat then state.last=t end
        if rule.revealNotification and notification then state.last=t end
        if bit==16 and rule.revealProgress and (s.questPending or playing) then
            state.last=t
            s.questPending=false
        end
    end
    if usable and rule.revealNotification and state.notification and not notification then state.last=t end
    state.notification=notification
    state.native=native and level and s.mask%2==0
    state.hidden=blocked or (rule.autoHide and t-state.last>=(rule.idle or 15))
    return observedHidden(bit,targets,state.hidden)
end
local function questListeners()
    local wanted=s.rules[16] and s.rules[16].revealProgress
    if not wanted or (s.messageManager and s.messageManager~=MessageManager) then
        if s.messageManager then for _,id in ipairs(s.messages) do s.messageManager:Unregister(id) end end
        s.messages={};s.messageManager=nil;s.questPending=false
    end
    if wanted and not s.messageManager and MessageManager and MessageConst then
        s.messageManager=MessageManager
        -- Native mission HUD orders cover objective progress and completion animations.
        for _,name in ipairs({'ON_HUD_ORDER_ENQUEUE','ON_MISSION_STATE_CHANGE','ON_TRACK_MISSION_CHANGE','ON_TRACKING_SNS','ON_TRACKING_TO_UI'}) do
            local event=MessageConst[name]
            if event then s.messages[#s.messages+1]=MessageManager:Register(event,function() s.questPending=true;s.bounds={};s.hoverGeometry={};s.wrapperCache={} end) end
        end
    end
end
local function discoveryListeners()
    if s.uiManager and s.uiManager~=MessageManager then
        for _,id in ipairs(s.uiMessages) do s.uiManager:Unregister(id) end
        s.uiMessages={};s.uiManager=nil;s.pathCache={}
    end
    if not s.uiManager and MessageManager and MessageConst then
        local names={'ON_UI_PANEL_OPENED','ON_UI_PANEL_CLOSED','ON_UI_PANEL_SHOW','ON_UI_PANEL_HIDE','ON_UI_CANVAS_SIZE_CHANGED'}
        for _,event in ipairs(names) do
            if not MessageConst[event] then
                if not s.reported.lifecycle then
                    s.reported.lifecycle=true;s.diagnostics[#s.diagnostics+1]='UI lifecycle events unavailable: '..event
                end
                return
            end
        end
        for _,event in ipairs({'ON_BATTLE_SQUAD_CHANGED','ON_RESET_LEVEL','ON_CONTROLLER_INDICATOR_CHANGE',
            'ON_SKILL_BUTTON_ACTIVE_CONFIG_CHANGED','ON_SQUAD_ICON_ACTIVE_CONFIG_CHANGED'}) do
            if MessageConst[event] then names[#names+1]=event end
        end
        s.uiManager=MessageManager
        for _,event in ipairs(names) do
            s.uiMessages[#s.uiMessages+1]=MessageManager:Register(MessageConst[event],function()
                s.pathCache={};s.targets={};s.components={};s.wrapperCache={};s.hoverGeometry={};s.bounds={};s.nextApply=0
            end)
        end
    end
end
local function badgeActive(badge,rule)
    if rule.revealNotification then
        local watch=s.badges[badge]
        -- Native InitRedDot may replace its callback. Never overwrite a new owner
        -- or build chains around an old wrapper; leave polling as the fallback.
        if not watch then
            watch={previous=badge.m_onAfterApplyState}
            watch.callback=function(...)
                s.targets={};s.nextApply=0
                if watch.previous then return watch.previous(...) end
            end
            badge.m_onAfterApplyState=watch.callback
            s.badges[badge]=watch
        end
        watch.generation=s.generation
    end
    return badge.curIsActive==true
end
-- Resolve only known fields/cell caches. A missing widget is normal during
-- loading or in another input layout. Never create cells or force panels open.
local function resolvePath(panel,path)
    local cached=s.pathCache[panel]
    if cached and cached[path] then
        local valid=true
        for _,node in ipairs(cached[path]) do
            if IsNull(node) then valid=false;break end
        end
        if valid then return cached[path] end
    end
    local nodes={panel}
    for part in string.gmatch(path,'[^.]+') do
        local nextNodes={}
        for _,node in ipairs(nodes) do
            if part=='*' then
                for i=1,math.min(node:GetCount(),16) do
                    local value=node:GetItem(i)
                    if value then nextNodes[#nextNodes+1]=value end
                end
            else
                local index=string.match(part,'^@(%d+)$')
                local value
                if index then
                    if tonumber(index)<=node:GetCount() then value=node:GetItem(tonumber(index)) end
                else value=node[tonumber(part) or part] end
                if value then nextNodes[#nextNodes+1]=value end
            end
        end
        nodes=nextNodes
    end
    cached=cached or {};s.pathCache[panel]=cached;cached[path]=nodes
    return nodes
end
local function applyElements(panels)
    local resolved={};local children={}
    for _,entry in ipairs(s.elementRules) do
        local id,rule=entry.id,entry.rule
        do
            local targets={};local notification=false;local excluded=nil
            local ok,err=pcall(function()
                for panelName in string.gmatch(rule.panel,'[^|]+') do
                    local panel=panelName=='@UtilityWheel' and rawget(_G,'__RenoDXUtilityWheel') or panels[PanelId[panelName]]
                    if panel then
                        if rule.top and rule.top~='' then
                            local info=panel.m_topBtnDataMap and panel.m_topBtnDataMap[rule.top]
                            if info then
                                if info.viewNode then targets[#targets+1]=info.viewNode end
                                if info.redDotView then
                                    targets[#targets+1]=info.redDotView
                                    local active=badgeActive(info.redDotView,rule)
                                    notification=notification or active
                                end
                                revealOverflow(id,rule,info,notification)
                            end
                        else
                            for path in string.gmatch(rule.path or '','[^|]+') do
                                for _,target in ipairs(resolvePath(panel,path)) do targets[#targets+1]=target end
                            end
                            if rule.badge and rule.badge~='' then
                                for _,badge in ipairs(resolvePath(panel,rule.badge)) do
                                    local active=badgeActive(badge,rule)
                                    notification=notification or active
                                    targets[#targets+1]=badge
                                end
                            end
                            if id=='LatencyBar' then excluded=panel.view.pingNubTxt end
                            if id=='WheelCenter' then
                                local custom=rawget(_G,'__RenoDXUtilityWheel')
                                excluded=custom and custom.wheelNavRoot
                            end
                        end
                    end
                end
            end)
            if not ok then
                targets={}
                if not s.reported['element:'..id] then
                    s.reported['element:'..id]=true
                    s.diagnostics[#s.diagnostics+1]=id..': '..tostring(err)
                end
            end
            resolved[#resolved+1]={id=id,rule=rule,targets=targets,notification=notification,excluded=excluded}
            if not rule.remainder then
                children[rule.group]=children[rule.group] or {}
                for _,target in ipairs(targets) do children[rule.group][#children[rule.group]+1]=target end
            end
        end
    end
    restorePromoted(true)
    local hoveredGroups={}
    for _,entry in ipairs(resolved) do
            local id,rule,targets,notification=entry.id,entry.rule,entry.targets,entry.notification
            -- Native widget recreation receives a fresh idle interval and bounds.
            local state=s.auto[id]
            if state and state.target~=targets[1] then
                s.auto[id]=nil
                if state.target then s.bounds[state.target]=nil end
            end
            if rule.hidden or rule.autoHide or rule.hideCombat or rule.hideAic or rule.hideDijiang or rule.hideOutside then
                -- Background containers can span the screen. Their hover area
                -- comes from the independently resolved controls, not the root.
                entry.hidden=automaticHidden(id,rule.remainder and (children[rule.group] or {}) or targets,false,notification)
                if s.auto[id] then s.auto[id].target=targets[1] end
                if not rule.remainder and s.auto[id] and s.auto[id].groupHover then hoveredGroups[rule.group]=true end
            else
                s.auto[id]=nil
                if (rule.transparency or 0)>0 then entry.hidden=false end
            end
    end
    -- Resolve every hover before fading any member: pairs() iteration order must
    -- not delay the reveal or briefly hide a sibling on the same frame.
    for _,entry in ipairs(resolved) do
        if entry.hidden~=nil then
            local rule=entry.rule
            local state=s.auto[entry.id]
            if hoveredGroups[rule.group] and not rule.hidden and state and state.usable then
                state.last=Time.realtimeSinceStartup;state.hidden=false;entry.hidden=false
            end
            local excluded=rule.remainder and {targets=children[rule.group] or {}} or entry.excluded
            for _,target in ipairs(entry.targets) do
                if fadedHidden(entry.id,target,entry.hidden,excluded) then hide(target,excluded) end
            end
        end
        if #entry.targets>0 then s.observed[entry.id]=entry.hidden==true end
    end
end
local function apply()
    if s.failure then return end
    discoveryListeners()
    s.generation = s.generation + 1
    s.fadeSerial=s.fadeSerial+1;s.fadeOnly=false;s.fadeJobs={}
    s.nextFade=Time.realtimeSinceStartup+1/60
    s.visible={}
    s.observed={}
    local level=UIUtils and UIUtils.IsPhaseLevelOnTop and UIUtils.IsPhaseLevelOnTop()
    if s.level~=level then s.pathCache={};s.targets={};s.components={};s.wrapperCache={};s.hoverGeometry={};s.bounds={} end
    s.level=level
    local ok,combat,aic,ship,dungeon=pcall(function()
        return Utils.isInFight(),Utils.isInFactoryMode(),Utils.isInSpaceShip(),Utils.isInDungeon()
    end)
    s.combat=ok and combat or false;s.aic=ok and aic or false
    s.ship=ok and ship or false;s.dungeon=ok and dungeon or false
    s.nextApply = Time.realtimeSinceStartup + 0.1
    local all = s.mask % 2 == 1
    if s.camera and (not all or s.camera ~= CameraManager) then restoreCamera() end
    if all and not s.camera and CameraManager then
        s.camera = CameraManager
        s.camera:AddUICamCullingMaskConfig(key, 0)
    end
    if all and s.camera and not IsNull(s.camera.uiCamera) and s.camera.uiCamera.cullingMask ~= 0 then
        s.camera:RemoveUICamCullingMaskConfig(key)
        s.camera:AddUICamCullingMaskConfig(key, 0)
    end
    if all then
        for _, panel in pairs(UIManager.m_openedPanels) do
            local canvas = panel.view.panelCanvas
            if not IsNull(canvas) and (panel.panelCfg.isWorldUI or canvas.renderMode == 0) then
                suspend(canvas)
            end
        end
    end
    local panels = UIManager.m_openedPanels
    local quest = panels[PanelId.MissionHud]
    local mini = panels[PanelId.MissionHudMini]
    local questTargets={}
    if quest then questTargets[#questTargets+1]=quest.view.leftNode end
    if mini then questTargets[#questTargets+1]=mini.view.miniPanel end
    local questHidden=automaticHidden(16,questTargets,quest and quest.m_isOrderPlaying)
    if quest and animatedHidden(16,quest.view.panelCanvas,quest.animationWrapper,questHidden) then
        hide(quest.view.panelCanvas,quest.view.openMissionPanelBtnWrapper,true)
    end
    if mini and animatedHidden(16,mini.view.panelCanvas,mini.animationWrapper,questHidden) then hide(mini.view.panelCanvas,nil,true) end
    if quest then fadedHidden(16,quest.view.panelCanvas,false,quest.view.openMissionPanelBtnWrapper,true) end
    if mini then fadedHidden(16,mini.view.panelCanvas,false,nil,true) end
    local questRule=s.rules[16]
    if explicitlyHidden(16) or (questRule and (questRule.autoHide or questRule.hideCombat or questRule.hideAic
        or questRule.hideDijiang or questRule.hideOutside or (questRule.transparency or 0)>0)) then
        repairQuestLayout(quest,questHidden)
    elseif s.questLayout then
        -- A temporary Show can remove the quest rule while other HUD rules keep
        -- this controller alive. Finish the owned reveal's reflow before retiring it.
        repairQuestLayout(quest,false)
        if s.questLayout and not s.questLayout.pending and (s.questLayout.tried or not s.questLayout.stamp) then
            s.questLayout=nil
        end
    end
    local map = panels[PanelId.MiniMap]
    local mapHidden=automaticHidden(32,map and {map.view.main} or {})
    if map then
        fadedHidden(32,map.view.panelCanvas,false,nil,true)
        local widgetsDone=true
        -- Native panel removal also plays registered widget exits. The map's
        -- short root clip alone does not cover those nested effects.
        for widget,_ in pairs(map.m_needPlayOutAnimWidgets or {}) do
            if not animatedHidden(32,widget.transform,nil,mapHidden) then widgetsDone=false end
        end
        local panelDone=animatedHidden(32,map.view.panelCanvas,map.animationWrapper,mapHidden)
        if panelDone and widgetsDone then suspend(map.view.panelCanvas) end
    end
    local hud = panels[PanelId.MainHud]
    local sns = panels[PanelId.SNSHud]
    local mapButtons={}
    if hud then mapButtons[#mapButtons+1]=hud.view.topLeftBtns end
    if quest then mapButtons[#mapButtons+1]=quest.view.openMissionPanelBtnWrapper end
    if sns then mapButtons[#mapButtons+1]=sns.view.entryBtn end
    if not s.rules.detailed then
    local buttonsHidden=automaticHidden(64,mapButtons)
    if hud and fadedHidden(64,hud.view.topLeftBtns,buttonsHidden) then hide(hud.view.topLeftBtns) end
    if quest and animatedHidden(64,quest.view.openMissionPanelBtnWrapper,quest.view.openMissionPanelBtnWrapper,buttonsHidden) then hide(quest.view.openMissionPanelBtnWrapper) end
    if sns and fadedHidden(64,sns.view.entryBtn,buttonsHidden) then hide(sns.view.entryBtn) end
    local menuHidden=automaticHidden(128,hud and {hud.view.topRightBtns,hud.view.simpleMenuBtnForForbidden} or {})
    if hud then
        if fadedHidden(128,hud.view.topRightBtns,menuHidden) then hide(hud.view.topRightBtns) end
        if fadedHidden(128,hud.view.simpleMenuBtnForForbidden,menuHidden) then hide(hud.view.simpleMenuBtnForForbidden) end
    end
    end
    -- Never invoke the game's whole-dialogue Hide UI action: it also removes
    -- subtitles, choices and the special top-of-screen story text.
    local dialogueTargets={}
    local dialoguePanels={}
    for _,id in pairs({PanelId.Dialog,PanelId.DialogTimeline}) do
        local panel=panels[id]
        if panel then
            dialoguePanels[#dialoguePanels+1]=panel
            for _,field in ipairs({'buttonLog','buttonAuto','buttonHide','buttonSkip','buttonStop'}) do
                local target=panel.view[field]
                if not IsNull(target) then dialogueTargets[#dialogueTargets+1]=target end
            end
        end
    end
    local dialogueHidden=automaticHidden(2048,dialogueTargets)
    for _,target in ipairs(dialogueTargets) do
        if dialogueHidden and not s.rules.detailed then hide(target) end
    end
    if (dialogueHidden or s.rules.detailed) and s.rules[2048] then
        for _,panel in ipairs(dialoguePanels) do
            if not s.rules.detailed then hide(panel.view.textAuto) end
            do
                -- Only the gradient graphic itself, never children which may
                -- contain subtitles, options or a story-specific overlay.
                for _,field in ipairs({'top','bottomMask'}) do
                    local target=panel.view[field]
                    local enabled=field=='top' and s.rules[2048].topGradient or field=='bottomMask' and s.rules[2048].bottomGradient
                    if enabled and not IsNull(target) then suspend(target.gameObject:GetComponent(typeof(CS.UnityEngine.UI.Graphic))) end
                end
            end
        end
    end
    local utility = panels[PanelId.GeneralAbility]
    if not s.rules.detailed and math.floor(s.mask / 256) % 2 == 1 then
        if utility then hide(utility.view.selectedCanvasGroup) end
    end
    if math.floor(s.mask / 512) % 2 == 1 and Language then
        local toast = panels[PanelId.CommonHudToast]
        if toast and toast.m_specialToastText ~= nil
            and Language.LUA_FAC_POWER_CONSUMING
            and toast.m_specialToastText == Language.LUA_FAC_POWER_CONSUMING
            and toast.view.specialToast then
            hide(toast.view.specialToast.view.rectTransform)
        end
    end
    if s.rules.detailed then applyElements(panels) end
    for badge,watch in pairs(s.badges) do
        if watch.generation~=s.generation then
            if badge.m_onAfterApplyState==watch.callback then badge.m_onAfterApplyState=watch.previous end
            s.badges[badge]=nil
        end
    end
    local ctrl = panels[PanelId.UIDPanel]
    for object,cached in pairs(s.wrapperCache) do
        if cached.generation~=s.generation then s.wrapperCache[object]=nil end
    end
    for transform,components in pairs(s.components) do
        if components.generation~=s.generation then s.components[transform]=nil end
    end
    if not ctrl then restore(true);restoreAnimations(true);restorePromoted(true);return end
    local view = ctrl.view
    if not s.rules.detailed and (all or math.floor(s.mask / 2) % 2 == 1) then hide(view.text) end
    if not s.rules.detailed and (all or math.floor(s.mask / 4) % 2 == 1) then hide(view.pingCon, view.pingNubTxt) end
    if not s.rules.detailed and (all or math.floor(s.mask / 8) % 2 == 1) then hide(view.pingNubTxt) end
    restore(true)
    restoreAnimations(true)
    restorePromoted(true)
    for target,_ in pairs(s.bounds) do
        if IsNull(target) then s.bounds[target]=nil end
    end
end
function s.report()
    if s.profile and (s.capture==0 or Time.realtimeSinceStartup>=s.nextProfile) then
        for label,stats in pairs(s.profile) do
            s.diagnostics[#s.diagnostics+1]=string.format('perf UI %s count=%d avg_ms=%.4f max_ms=%.4f',label,stats.count,stats.total/stats.count,stats.peak)
        end
        s.profile={};s.nextProfile=Time.realtimeSinceStartup+5
    end
    if #s.diagnostics==0 then return '' end
    local result=table.concat(s.diagnostics,'; ');s.diagnostics={}
    return result
end
-- The native side uses observed visibility to toggle an auto-hidden widget to Show.
-- This reports addon policy, never forces a widget hidden by the game to appear.
function s.visibility()
    local states,groups={},{}
    for id,hidden in pairs(s.observed or {}) do
        states[id]=hidden
        local rule=s.rules[id]
        if type(id)=='string' and rule and rule.group then
            if groups[rule.group]==nil then groups[rule.group]=hidden
            else groups[rule.group]=groups[rule.group] and hidden end
        end
    end
    for id,hidden in pairs(groups) do states[id]=hidden end
    local result={}
    for id,hidden in pairs(states) do result[#result+1]=tostring(id)..'='..(hidden and '1' or '0')..';' end
    return table.concat(result)
end
function s.set(mask,rules)
    if s.failure then return false,s.failure end
    local changed = s.mask ~= mask
    s.mask = mask
    -- A heartbeat keeps the compiled rules; only settings changes send a table.
    rules=rules or s.rules
    if rules~=s.rules then
    for id,state in pairs(s.auto) do
        local old,new=s.rules[id],rules[id]
        if not new then s.auto[id]=nil
        -- Notification preferences do not restart idle timers. The next apply
        -- renews only the button whose native badge is actually pending.
        elseif not old or old.autoHide~=new.autoHide or old.hidden~=new.hidden or old.idle~=new.idle then
            state.last=Time.realtimeSinceStartup
        end
    end
    s.rules=rules
    local activeGroups={}
    for id,rule in pairs(rules) do
        if type(id)=='string' and type(rule)=='table' and rule.panel
            and ((rule.transparency or 0)>0 or rule.hidden or rule.autoHide or rule.hideCombat or rule.hideAic or rule.hideDijiang or rule.hideOutside) then
            activeGroups[rule.group]=true
        end
    end
    s.elementRules={}
    for id,rule in pairs(rules) do
        if type(id)=='string' and type(rule)=='table' and rule.panel then
            if activeGroups[rule.group] then s.elementRules[#s.elementRules+1]={id=id,rule=rule}
            else s.auto[id]=nil end
        end
    end
    s.pathCache={};s.targets={};s.components={};s.wrapperCache={};s.hoverGeometry={}
    s.nextApply=0 -- Changed preferences cancel stale fade jobs on the next tick.
    end
    questListeners()
    s.expires = Time.realtimeSinceStartup + 1
    if mask == 0 then s.stop() elseif changed then guarded(apply,'policy') end
    if s.failure then return false,s.failure end
    return true
end
s.expires = Time.realtimeSinceStartup + 1
rawset(_G, name, s)
s.callbacks[1] = update:Add('Tick', function()
    if Time.realtimeSinceStartup > s.expires then guarded(s.stop) end
end)
s.callbacks[2] = update:Add('TailTick', function()
    if Time.realtimeSinceStartup >= s.nextApply then guarded(apply,'policy')
    elseif not s.failure and #s.fadeJobs>0 then
        -- Reapply cached opacity after native animation every frame, including high refresh rates.
        guarded(animateFades,'fade')
    end
end)
return true
)lua";
}
