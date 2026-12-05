#pragma once

#include <string>

#include "./tracker_navigation.hpp"
#include "./tracker_script.hpp"

namespace endfield::tracker {
// Executed only by the existing LuaManager game-thread bridge. spec is supplied
// by the native tracker; all text is hex encoded, never interpolated as Lua code.
inline constexpr char kHudScript[] = R"lua(
local action = ''
local ok, reason = pcall(function()
    local U = CS.UnityEngine
    local scrollPadding = 18 -- Keep the first line below the viewport's soft edge at rest.
    local previous = rawget(_G, '__RenoDXTrackerHud')
    if not spec.show then
        if spec.preserveEffects then
            if previous and previous.saveEffects then previous.saveEffects() end
        else _G.__RenoDXTrackerEffects=nil end
        if previous and previous.shadowTexture then U.Object.Destroy(previous.shadowTexture) end
        if previous and previous.releaseZoom then previous.releaseZoom() end
        if previous and not IsNull(previous.root) then U.Object.Destroy(previous.root) end
        if previous and previous.tick then LuaUpdate:Remove(previous.tick) end
        _G.__RenoDXTrackerHud = nil
        return
    end
    if not UIManager or not PanelId or not LuaUpdate then return end
    local panels = UIManager.m_openedPanels
    local hud = panels[PanelId.MainHud]
    local uid = panels[PanelId.UIDPanel]
    if not hud or not uid or IsNull(hud.view.panelCanvas) or IsNull(uid.view.text) then
        if previous and not IsNull(previous.root) then previous.root:SetActive(false) end
        return
    end
    local parent = hud.view.panelCanvas.transform
    local font = uid.view.text.font
    if IsNull(font) then error('Game HUD font is not available') end
    local codec=rawget(_G,'__RenoDXTrackerTextCodec')
    if not codec then
        codec={decode={},encode={}}
        for i=0,255 do
            local byte,hex=string.char(i),string.format('%02x',i)
            codec.decode[hex]=byte;codec.decode[hex:upper()]=byte;codec.encode[byte]=hex
            codec.decode[hex:sub(1,1):upper()..hex:sub(2)]=byte
            codec.decode[hex:sub(1,1)..hex:sub(2):upper()]=byte
        end
        _G.__RenoDXTrackerTextCodec=codec
    end
    local function decode(value)
        return (value:gsub('%x%x',codec.decode))
    end
    local s = previous
    local function tr(english, ...)
        local text=(s and s.translations and s.translations[english]) or english
        local args={...}
        return (text:gsub('{(%d)}',function(index)
            local value=args[tonumber(index)+1]
            return value~=nil and tostring(value) or ('{' .. index .. '}')
        end))
    end
    if s and (IsNull(s.root) or s.parent ~= parent) then
        if s.saveEffects then s.saveEffects() end
        if s.shadowTexture then U.Object.Destroy(s.shadowTexture) end
        if s.releaseZoom then s.releaseZoom() end
        if not IsNull(s.root) then U.Object.Destroy(s.root) end
        if s.tick then LuaUpdate:Remove(s.tick) end
        s = nil
    end
    if not s then
        s = {parent=parent, labels={}, linkText={}, offset=0, autoAlpha=1, lastInteraction=U.Time.unscaledTime, fadeTime=U.Time.unscaledTime, options=spec}
        -- Publish ownership immediately so a partial creation is cleaned on error.
        _G.__RenoDXTrackerHud = s
        local function rect(name, owner, x, y, w, h)
            local object = U.GameObject(name)
            object.layer = parent.gameObject.layer
            local r = object:AddComponent(typeof(U.RectTransform))
            r:SetParent(owner, false)
            r.anchorMin = U.Vector2(0, 1); r.anchorMax = U.Vector2(0, 1)
            r.pivot = U.Vector2(0, 1)
            r.anchoredPosition = U.Vector2(x, -y); r.sizeDelta = U.Vector2(w, h)
            return object, r
        end
        s.root, s.rect = rect('RenoDX.ActivityTracker', parent, 0, 0, 350, 600)
        s.rect.anchorMin = U.Vector2(1, 1); s.rect.anchorMax = U.Vector2(1, 1)
        s.rect.pivot = U.Vector2(1, 1)
        s.visibility = s.root:AddComponent(typeof(U.CanvasGroup))
        s.visibility.interactable = false
        s.visibility.blocksRaycasts = false
        -- Raw mouse polling bypasses Unity's inherited CanvasGroup filtering.
        -- Keep input eligibility separate from the local alpha used for drawing.
        s.contextAllowsInput = function()
            if IsNull(s.root) or not s.root.activeInHierarchy then return false end
            if UIUtils.IsPhaseLevelOnTop and not UIUtils.IsPhaseLevelOnTop() then return false end
            local frame=U.Time.frameCount
            if frame and s.inputContextFrame==frame then return s.inputContext end
            local alpha=1
            local transform=parent
            while not IsNull(transform) do
                if not transform.gameObject.activeInHierarchy then return false end
                local group=transform:GetComponent(typeof(U.CanvasGroup))
                if not IsNull(group) then
                    alpha=alpha*group.alpha
                    if alpha < .99 or not group.interactable or not group.blocksRaycasts then return false end
                    if group.ignoreParentGroups then break end
                end
                transform=transform.parent
            end
            s.inputContextFrame=frame;s.inputContext=true
            return true
        end
        s.canInteract = function()
            return not s.blocked and not s.scrollToTop and not (s.event and (s.event.elapsed<.65 or s.event.elapsed>2.65))
                and s.visibility.alpha >= .99 and U.Time.unscaledTime-(s.updated or 0)<=3
                and DeviceInfo.usingKeyboard and InputManager.cursorVisible and s.contextAllowsInput()
        end
        s.syncVisibility = function()
            local frame=U.Time.frameCount
            if frame and s.visibilityFrame==frame and s.visibilityOptions==s.options and not s.progressReveal then return end
            s.visibilityFrame=frame;s.visibilityOptions=s.options
            -- Native animations target HUD children, not the panel canvas.
            -- Mirror their local CanvasGroups; the shared canvas is inherited.
            local node = hud.view.topNode
            local alpha = 1
            if not IsNull(node) then
                local transform = node.transform
                if not IsNull(transform) then
                    if not transform.gameObject.activeInHierarchy then alpha=0 end
                    while not IsNull(transform) and transform ~= parent do
                        local group = transform:GetComponent(typeof(U.CanvasGroup))
                        if not IsNull(group) then
                            alpha=alpha*group.alpha
                            if group.ignoreParentGroups then break end
                        end
                        transform=transform.parent
                    end
                end
            end
            local t=U.Time.unscaledTime
            local navigation=_G.__RenoDXTrackerMissionNavigation
            if navigation and navigation.pending and t>navigation.pending.expires then navigation.pending=nil end
            local options=s.options
            -- Read the same state getters used by native formation/map UI.
            if s.scrollToTop and alpha>=.99 and s.autoAlpha>=.99 and s.contextAllowsInput() then
                local scroll=s.scrollToTop
                scroll.elapsed=scroll.elapsed+math.max(0,math.min(.1,t-s.fadeTime))
                local meet=math.min(1,scroll.elapsed/.3)
                meet=1-(1-meet)^3
                if scroll.elapsed<=.3 then
                    if scroll.distance>scroll.from then
                        s.offset=scroll.from
                        scroll.y=(scroll.from-scroll.distance)*(1-meet)
                    else
                        s.offset=scroll.from+(scroll.distance-scroll.from)*meet
                        scroll.y=s.offset-scroll.distance
                    end
                else
                    local together=math.min(1,(scroll.elapsed-.3)/.4)
                    s.offset=math.min(scroll.from,scroll.distance)*(1-together)^3
                    scroll.y=0
                    if together>=1 then
                        s.scrollToTop=nil
                        if s.categoryObject then s.categoryObject:SetActive(false) end
                        s.labels[4].text=s.linkText[4]
                        if s.labels[4].ForceMeshUpdate then s.labels[4]:ForceMeshUpdate() end
                        s.categoryMasked=false
                    end
                end
                s.labels[4].rectTransform.anchoredPosition=U.Vector2(0,s.offset-scrollPadding)
                if s.categoryRect then s.categoryRect.anchoredPosition=U.Vector2(0,scroll.y-scrollPadding) end
            end
            if s.animateEvents then s.animateEvents(t, alpha) end
            local celebrating = s.event ~= nil or (#s.events>0 and options.revealProgress)
            local stateOk, blocked = pcall(function()
                return (options.dailiesDone and not celebrating) or (options.hideCombat and not options.revealCombat and Utils.isInFight())
                    or (options.hideAic and Utils.isInFactoryMode())
                    or (options.hideDijiang and Utils.isInSpaceShip())
                    or (options.hideOutside and (Utils.isInDungeon() or Utils.isInSpaceShip() or not UIUtils.IsPhaseLevelOnTop()))
            end)
            blocked=stateOk and blocked or false
            local inside = UIUtils.isScreenPosInRectTransform(InputManager.mousePosition,s.rect,hud.uiCamera)
            local hoverContext = alpha >= .99 and not blocked and s.contextAllowsInput()
                and DeviceInfo.usingKeyboard and InputManager.cursorVisible
            -- Native screens can leave the cursor over this rectangle. Require
            -- exiting it after gameplay resumes before hover can reveal again.
            if not hoverContext then s.hoverArmed=false
            elseif not inside then s.hoverArmed=true end
            local hover = hoverContext and inside and s.hoverArmed ~= false
            if not blocked then
                if hover and (s.autoAlpha > .99 or options.revealHover) then s.lastInteraction=t end
                if options.revealMenus and s.nativeAlpha == 0 and alpha > 0 then s.lastInteraction=t end
                if s.blocked then s.lastInteraction=t end
                if s.progressReveal or (celebrating and options.revealProgress) then s.lastInteraction=t end
                if options.revealCombat and Utils.isInFight() then s.lastInteraction=t end
            end
            s.progressReveal=false
            s.blocked=blocked
            s.nativeAlpha=alpha
            local visible = not blocked and (not options.autoHide or t-s.lastInteraction < (options.idle or 15))
            local step=math.max(0,t-s.fadeTime)/.2
            s.autoAlpha=visible and math.min(1,s.autoAlpha+step) or math.max(0,s.autoAlpha-step)
            s.fadeTime=t
            s.visibility.alpha=alpha*s.autoAlpha
        end
        -- One bilinearly filtered texture: no overlapping strip boundaries.
        s.shadowTexture = U.Texture2D(128, 64, U.TextureFormat.RGBA32, false)
        s.shadowTexture.wrapMode = U.TextureWrapMode.Clamp
        s.shadowTexture.filterMode = U.FilterMode.Bilinear
        local shadow
        shadow,s.shadowRect=rect('Shadow',s.rect,0,-8,350,600)
        s.shadow=shadow:AddComponent(typeof(U.UI.RawImage))
        s.shadow.texture=s.shadowTexture
        s.shadow.raycastTarget=false
        local viewport
        viewport, s.viewport = rect('Activities', s.rect, 18, 166, 314, 400)
        s.mask=viewport:AddComponent(typeof(U.UI.RectMask2D))
        s.mask.softness=U.Vector2Int(0,18)
        local stripe = rect('Accent', s.rect, 0, 0, 4, 54)
        stripe:AddComponent(typeof(U.UI.Image)).color = U.Color(1, 0.94, 0, 1)
        stripe:GetComponent(typeof(U.UI.Image)).raycastTarget = false
        for i = 1, 4 do
            local y = i == 1 and 14 or (i == 2 and 55 or (i == 3 and 119 or 166))
            local h = i == 1 and 32 or (i == 2 and 60 or (i == 3 and 58 or 660))
            local object = rect('Text' .. i, i == 4 and s.viewport or s.rect, i == 4 and 0 or 18, i == 4 and scrollPadding or y, 314, h)
            local label = object:AddComponent(typeof(CS.TMPro.TextMeshProUGUI))
            label.font = font
            label.fontSharedMaterial = uid.view.text.fontSharedMaterial
            label.fontSize = i == 1 and 24 or (i == 2 and 16 or 18)
            label.enableAutoSizing = false
            label.richText = true
            label.raycastTarget = false
            label.color = U.Color(0.92, 0.93, 0.91, 1)
            label.enableWordWrapping = i == 4
            label.overflowMode = CS.TMPro.TextOverflowModes.Truncate
            s.labels[i] = label
        end
        local line
        line,s.divider = rect('Divider', s.rect, 18, 159, 314, 1)
        line:AddComponent(typeof(U.UI.Image)).color = U.Color(0.7, 0.73, 0.7, 0.3)
        line:GetComponent(typeof(U.UI.Image)).raycastTarget = false
        s.releaseZoom = function()
            if s.camera and s.zoomWrapper then
                local touch = s.touch
                if not IsNull(touch) then touch.onZoom:RemoveListener(s.zoomWrapper) end
                if s.camera.m_onZoom == s.zoomWrapper then
                    s.camera.m_onZoom = s.originalZoom
                    if not IsNull(touch) and s.camera.view.panelCanvas.gameObject.activeInHierarchy then
                        touch.onZoom:AddListener(s.originalZoom)
                    end
                end
            end
            s.camera=nil; s.zoomWrapper=nil
        end
        s.bindZoom = function()
            local camera = UIManager.m_openedPanels[PanelId.LevelCamera]
            local touch = UIManager.commonTouchPanel
            if camera == s.camera and touch == s.touch and camera and camera.m_onZoom == s.zoomWrapper then return end
            s.releaseZoom()
            if not camera or not camera.m_onZoom or IsNull(touch) then return end
            s.camera=camera; s.touch=touch; s.originalZoom=camera.m_onZoom
            s.zoomWrapper = function(delta)
                -- Evaluate hover in the input callback, avoiding a one-frame zoom leak.
                s.syncVisibility()
                if s.canInteract() and UIUtils.isScreenPosInRectTransform(InputManager.mousePosition, s.rect, hud.uiCamera) then
                    if not InputManager.GetMouseButton(0) and UIUtils.isScreenPosInRectTransform(InputManager.mousePosition, s.viewport, hud.uiCamera) then
                        s.offset=math.max(0, math.min(s.maxOffset or 0, s.offset + (delta > 0 and 44 or (delta < 0 and -44 or 0))))
                        s.labels[4].rectTransform.anchoredPosition=U.Vector2(0,s.offset-scrollPadding)
                    end
                    return
                end
                s.originalZoom(delta)
            end
            touch.onZoom:RemoveListener(s.originalZoom)
            camera.m_onZoom=s.zoomWrapper
            touch.onZoom:AddListener(s.zoomWrapper)
        end
        -- Color and underline preserve link geometry, wrapping and scroll position.
        -- Always decorate the original text so feedback never accumulates tags.
        s.refreshLinkFeedback = function()
            if s.scrollToTop then return end
            s.feedback=s.feedback or {}
            for _,labelIndex in ipairs({3,4}) do
                local text=s.linkText[labelIndex]
                if text then
                    local link=s.hoverLabel==labelIndex and s.hoverLink or nil
                    local pressed=link and ((s.mouseDown and s.pressedLink==link)
                        or (s.clickedLink==link and U.Time.unscaledTime<(s.clickedUntil or 0))) or false
                    local cached=s.feedback[labelIndex]
                    if cached and cached.source==text and cached.link==link and cached.pressed==pressed then
                        text=cached.text
                    else
                    local source=text
                    if link then
                        local _,first=text:find('<link="' .. link .. '">',1,true)
                        local last=first and text:find('</link>',first+1,true)
                        if last then
                            local caption=text:sub(first+1,last-1):gsub('<color=[^>]+>',''):gsub('</color>','')
                            text=text:sub(1,first) .. '<color=' .. (pressed and '#FFFFFF' or '#FFF000')
                                .. '><u>' .. caption .. '</u></color>' .. text:sub(last)
                        end
                    end
                    s.feedback[labelIndex]={source=source,link=link,pressed=pressed,text=text}
                    end
                    -- Avoid dirtying the TMP mesh on unchanged ticks.
                    if s.labels[labelIndex].text~=text then s.labels[labelIndex].text=text end
                end
            end
        end
        s.categoryObject,s.categoryRect=rect('MovingCategory',s.viewport,0,scrollPadding,314,600)
        s.categoryText=s.categoryObject:AddComponent(typeof(CS.TMPro.TextMeshProUGUI))
        s.categoryText.font=font;s.categoryText.fontSharedMaterial=uid.view.text.fontSharedMaterial
        s.categoryText.fontSize=18;s.categoryText.enableAutoSizing=false
        s.categoryText.color=s.labels[4].color;s.categoryText.overflowMode=CS.TMPro.TextOverflowModes.Truncate
        s.categoryText.richText=true;s.categoryText.raycastTarget=false
        s.categoryText.enableWordWrapping=true
        s.categoryObject:SetActive(false)
        -- A non-interactive completion card stays inside the activity category.
        -- Keep the queue on the HUD so snapshot refreshes cannot restart effects.
        s.events={};s.activityState={}
        s.saveEffects = function()
            local pending={}
            if s.event then pending[1]={name=s.event.name,done=s.event.done,heading=s.event.heading,delivery=s.event.delivery,count=s.event.count,origin=s.event.origin,section=s.event.section,progress=s.event.progress} end
            for _,event in ipairs(s.events) do pending[#pending+1]={name=event.name,done=event.done,heading=event.heading,delivery=event.delivery,count=event.count,origin=event.origin,section=event.section,progress=event.progress} end
            _G.__RenoDXTrackerEffects={account=s.account,reset=s.reset,language=s.language,events=pending,
                activityState=s.activityState,activityReady=s.activityReady,body=s.effectBody or s.body,keptSections=s.keptSections}
        end
        local saved=rawget(_G,'__RenoDXTrackerEffects')
        if saved then
            s.account=saved.account;s.reset=saved.reset;s.language=saved.language;s.events=saved.events
            s.activityState=saved.activityState;s.activityReady=saved.activityReady;s.retainedBody=saved.body;s.keptSections=saved.keptSections
            _G.__RenoDXTrackerEffects=nil
        end
        s.animateEvents = function(t, nativeAlpha)
            local dt=math.max(0,math.min(.1,t-(s.eventTick or t)))
            s.eventTick=t
            local available=nativeAlpha>=.99 and s.contextAllowsInput()
                and not (s.options.hideCombat and not s.options.revealCombat and Utils.isInFight())
                and not (s.options.hideAic and Utils.isInFactoryMode())
                and not (s.options.hideDijiang and Utils.isInSpaceShip())
                and not (s.options.hideOutside and (Utils.isInDungeon() or Utils.isInSpaceShip()))
            if not s.options.effects then s.events={};s.event=nil end
            if not s.event and #s.events>0 and available
                and (not s.options.autoHide or s.options.revealProgress or s.autoAlpha>.99) then
                s.event=table.remove(s.events,1);s.event.elapsed=0
                s.pressedLink=nil
                if not s.eventRect then
                    local card
                    card,s.eventRect=rect('ActivityChange',s.rect,18,166,314,48)
                    s.eventAlpha=card:AddComponent(typeof(U.CanvasGroup))
                    s.eventAlpha.interactable=false;s.eventAlpha.blocksRaycasts=false
                    local bg=card:AddComponent(typeof(U.UI.Image))
                    bg.color=U.Color(.055,.06,.065,.97);bg.raycastTarget=false
                    local accent
                    accent,s.eventAccent=rect('Sweep',s.eventRect,0,0,3,48)
                    s.eventAccentImage=accent:AddComponent(typeof(U.UI.Image));s.eventAccentImage.raycastTarget=false
                    local scan
                    scan,s.eventScan=rect('Scan',s.eventRect,0,46,0,2)
                    s.eventScanImage=scan:AddComponent(typeof(U.UI.Image))
                    s.eventScanImage.raycastTarget=false
                    local label
                    label,s.eventTextRect=rect('Message',s.eventRect,12,6,290,38)
                    s.eventLabel=label:AddComponent(typeof(CS.TMPro.TextMeshProUGUI))
                    s.eventLabel.font=font;s.eventLabel.fontSharedMaterial=uid.view.text.fontSharedMaterial
                    s.eventLabel.fontSize=14;s.eventLabel.enableAutoSizing=true;s.eventLabel.fontSizeMin=10;s.eventLabel.fontSizeMax=14;s.eventLabel.richText=true;s.eventLabel.raycastTarget=false
                    s.eventLabel.enableWordWrapping=false;s.eventLabel.overflowMode=CS.TMPro.TextOverflowModes.Truncate
                end
                s.eventLabel.text='<size=11><color=#FFF000>/// '
                    .. (s.event.heading or (s.event.done and tr('DAILY COMPLETE') or s.event.delivery and tr('DELIVERY COMPLETE') or s.event.progress and tr('PROGRESS UPDATED') or tr('ADDED TO DAILIES'))) .. '</color></size>\n<b>' .. s.event.name .. ((s.event.count or 1)>1 and ' x' .. s.event.count or '') .. '</b>'
                s.eventLabel.color=U.Color(.94,.95,.96,1)
            end
            if s.event then
                local e=s.event
                -- Pause behind native screens and until an auto-hidden HUD fades in.
                local motionVisible=not s.scrollToTop or (s.scrollToTop.y<=0 and s.scrollToTop.y>=-(s.baseViewportHeight or 100)+72)
                local visible=available and motionVisible and s.visibility.alpha>=.99 and s.autoAlpha>=.99
                if visible and s.effectWasVisible then e.elapsed=e.elapsed+dt end
                s.effectWasVisible=visible
                local enter=math.min(1,e.elapsed/.65)
                local eased=1-(1-enter)^3
                local leave=math.max(0,math.min(1,(e.elapsed-2.65)/.55))
                local base=(s.focusedSection and s.focusedSection==e.section) and -166-(s.headerExtra or 0)-scrollPadding-(s.options.compact and 18 or 24)
                    or e.origin or -166-(s.headerExtra or 0)-scrollPadding-24
                if s.scrollToTop and s.focusedSection==e.section then base=base+s.scrollToTop.y end
                s.eventRect.anchoredPosition=U.Vector2(18+8*(1-eased)+8*leave,base)
                s.eventRect.localScale=U.Vector3(1,1,1)
                s.eventAlpha.alpha=available and motionVisible and math.min(1,enter*4)*(1-leave) or 0
                s.eventAccentImage.color=U.Color(1,.94,0,1)
                s.eventAccent.sizeDelta=U.Vector2(3,48)
                s.eventScanImage.color=U.Color(1,.94,0,.7*(1-leave))
                s.eventScan.sizeDelta=U.Vector2(314*eased,2)
                if e.elapsed>=3.2 then s.event=nil;s.eventAlpha.alpha=0 end
            else
                s.effectWasVisible=false
                if s.eventAlpha then s.eventAlpha.alpha=0 end
            end

        end
        -- TMP links provide inline actions without a full-panel raycast target.
        -- Both press and release must land on the same visible, unclipped link.
        s.handleClick = function()
            s.syncVisibility()
            local down = InputManager.GetMouseButton(0)
            local link = nil
            local hoveredLabel = nil
            if s.canInteract() then
                for _,labelIndex in ipairs({3,4}) do
                    local label=s.labels[labelIndex]
                    local bounds=labelIndex==4 and s.viewport or label.rectTransform
                    if UIUtils.isScreenPosInRectTransform(InputManager.mousePosition,bounds,hud.uiCamera) then
                        local index=CS.TMPro.TMP_TextUtilities.FindIntersectingLink(label,U.Vector3(InputManager.mousePosition.x,InputManager.mousePosition.y,0),hud.uiCamera)
                        if index>=0 and label.textInfo and label.textInfo.linkInfo then
                            link=label.textInfo.linkInfo[index]:GetLinkID(); hoveredLabel=labelIndex; break
                        end
                    end
                end
            else
                s.pressedLink=nil; s.clickedLink=nil
            end
            if down and not s.mouseDown then
                s.pressedLink=link; s.pressedAccount=s.options.account; s.pressedReset=s.options.reset
                s.pressX=InputManager.mousePosition.x; s.pressY=InputManager.mousePosition.y; s.pressOffset=s.offset
            end
            if s.pressedLink and ((InputManager.mousePosition.x-s.pressX)^2+(InputManager.mousePosition.y-s.pressY)^2>36 or s.offset~=s.pressOffset) then
                s.pressedLink=nil
            end
            if not down and s.mouseDown then
                if link and link == s.pressedLink and s.options.account and s.options.reset
                    and s.pressedAccount == s.options.account and s.pressedReset == s.options.reset then
                    s.clickedLink=link; s.clickedUntil=U.Time.unscaledTime+.15
                    if link:sub(1,5)=='open:' then
                        local opened=__RenoDXTrackerNavigate(link,s.options.account,s.options.reset,s.options.archeryMenu)
                        if not opened and Notify then Notify(MessageConst.SHOW_TOAST,'This activity is not available right now.') end
                    else
                        s.action=s.options.account .. ' ' .. tostring(s.options.reset) .. ' ' .. link
                    end
                end
                s.pressedLink=nil
            end
            s.mouseDown=down
            s.hoverLink=link; s.hoverLabel=hoveredLabel
            s.refreshLinkFeedback()
        end
        s.tick = LuaUpdate:Add('Tick', function()
            if IsNull(s.root) or U.Time.unscaledTime - (s.updated or 0) > 3 then
                s.saveEffects()
                s.releaseZoom()
                if s.shadowTexture then U.Object.Destroy(s.shadowTexture) end
                if not IsNull(s.root) then U.Object.Destroy(s.root) end
                LuaUpdate:Remove(s.tick)
                if rawget(_G, '__RenoDXTrackerHud') == s then _G.__RenoDXTrackerHud = nil end
            else
                pcall(s.handleClick)
            end
        end)
    end
    local languageChanged=s.language ~= (spec.language or 0)
    if languageChanged or not s.translations then
        s.translations={}
        for key,value in pairs(spec.translations or {}) do s.translations[decode(key)]=decode(value) end
    end
    if languageChanged then
        for _,item in ipairs(spec.activities or {}) do
            local old=s.activityState[item.key]
            if old then old.name=item.name;old.link=item.link end
        end
        -- Discard only old-language presentation. Canonical observations, progress,
        -- link targets, and preferences do not change or replay completion events.
        s.language=spec.language or 0;s.textReady=false;s.body=nil;s.timers=nil;s.totals=nil;s.headerExtra=nil
        s.events={};s.event=nil;s.retainedBody=nil;s.effectBody=nil;s.focusedSection=nil;s.preEffectOffset=nil
        if s.eventAlpha then s.eventAlpha.alpha=0 end
    end
    action=s.action or ''
    s.action=nil
    if s.account ~= spec.account or s.reset ~= spec.reset then
        s.pressedLink=nil; s.clickedLink=nil; s.hoverLink=nil
        s.activityState={};s.activityReady=false;s.events={};s.event=nil;s.retainedBody=nil;s.effectBody=nil;s.focusedSection=nil;s.preEffectOffset=nil;s.keptSections={};s.scrollToTop=nil
    end
    s.account=spec.account;s.reset=spec.reset
    if spec.activitiesChanged ~= false or s.observedActivities ~= spec.activities or s.observedAccount ~= spec.account or s.observedReset ~= spec.reset then
    local groupedEvents={}
    for _,item in ipairs(spec.activities or {}) do
        local old=s.activityState[item.key]
        local completed=old and old.due and not old.done and item.done
        local delivered=old and (item.deliveries or 0)>(old.deliveries or 0)
        local abandoned=old and (item.abandons or 0)>(old.abandons or 0)
        local added=item.due and not item.done and (not old or not old.due or old.done)
        local progressed=old and item.due and not item.done and old.revision and item.revision
            and old.revision~=item.revision and not added
        if spec.effects and s.activityReady and (completed or added or progressed or delivered or abandoned) then
            local harvested=old and (item.kind=='growth' or item.kind=='farms') and old.state==4 and item.state~=4
            local presentation=(completed or harvested) and old or item
            if item.kind=='growth' and old and old.state==6 and item.state==5 then presentation=item end
            local name=(item.liveName and item.name) or presentation.name or item.name
            local link=presentation.link or item.link
            local origin=nil
            -- TMP coordinates are local to the scrolling label. Clamp offscreen
            -- entries to the viewport edge rather than flying across the screen.
            pcall(function()
                local info=s.labels[4].textInfo
                -- Prefer the objective, then its visible category heading.
                for _,wanted in ipairs({link,item.section}) do
                    for i=0,info.linkCount-1 do
                        local link=info.linkInfo[i]
                        if link:GetLinkID()==wanted then
                            origin=s.viewport.anchoredPosition.y+s.labels[4].rectTransform.anchoredPosition.y
                                +info.characterInfo[link.linkTextfirstCharacterIndex].topLeft.y
                            if wanted==item.section then origin=origin-(spec.compact and 18 or 24) end
                            origin=math.min(s.viewport.anchoredPosition.y,math.max(s.viewport.anchoredPosition.y-(s.baseViewportHeight or 100)+48,origin))
                            break
                        end
                    end
                    if origin then break end
                end
            end)
            local mergeKey=item.merge and (link .. ':' .. name .. ':' .. tostring(completed) .. ':' .. tostring(progressed))
            local event=mergeKey and groupedEvents[mergeKey]
            if event then event.count=event.count+1
            elseif #s.events<12 then
                event={name=decode(name),done=completed,delivery=delivered,origin=origin,count=1,section=item.section,progress=progressed}
                if item.kind then
                    local action=nil
                    local count=item.countText or string.format('%.0f / %.0f',item.amount,item.goal)
                    event.heading=completed and tr('DAILY COMPLETE') or added and tr('ACTIVITY AVAILABLE') or tr('ACTIVITY UPDATED')
                    if item.skipped then action=tr('Skipped Today');event.heading=tr('ACTIVITY SKIPPED')
                    elseif item.kind=='swordmancy' then
                        local cleared=old and item.amount>(old.amount or item.amount)
                        action=abandoned and tr('Trial Abandoned') or cleared and tr('Swordmancy Trial Cleared: {0}',count) or tr('Trial Clears: {0}',count)
                        event.heading=abandoned and tr('TRIAL ABANDONED') or cleared and tr('TRIAL CLEARED') or tr('ACTIVITY UPDATED')
                    elseif item.kind=='archery' then
                        action=tr('Daily Training: {0} Stars',count)
                    elseif item.kind=='daily' then
                        action=item.state==2 and tr('Daily Rewards Claimed') or item.state==1 and tr('Daily Rewards Ready') or tr('Daily Activity: {0}',count)
                    elseif item.kind=='weekly' then
                        action=decode(item.objective)=='boosters' and tr('{0} Boosters Remaining',string.format('%g',item.amount)) or tr('Weekly Progress: {0}',count)
                    elseif item.kind=='battlepass' then
                        action=decode(item.objective)=='rewards' and tr('{0} Rewards Claimable',string.format('%g',item.amount)) or tr('Mission Progress: {0}',count)
                    elseif item.kind=='resources' then action=tr('Sanity: {0}',count)
                    elseif item.kind=='harvesting' then action=tr('Muck Collection: {0}',count)
                    elseif item.kind=='credits' then action=item.state==2 and tr('Daily Credits Claimed') or tr('Daily Credits Available')
                    elseif item.kind=='depots' then
                        action=delivered and tr('Delivery Completed') or item.state==8 and tr('Delivery Started')
                            or item.state==4 and tr('Package Ready') or tr('No Package Pending')
                    elseif item.kind=='shops' then action=tr('Trade Allowance: {0}',count)
                    elseif item.kind=='cabins' then action=completed and tr('Cabin Output Collected') or item.state==4 and tr('Cabin Output Ready') or tr('Cabin Production Updated')
                    elseif item.kind=='gathering' then action=completed and tr('Nodes Collected') or tr('Nodes Ready: {0}',count)
                    elseif item.kind=='recycling' then action=completed and tr('Recycler Collected') or item.state==4 and tr('Recycler Ready') or tr('Recycler Recovering')
                    elseif item.kind=='monitoring' then
                        action=old and item.amount<old.amount and tr('Monitoring Mission Finished')
                            or old and item.secondary<old.secondary and tr('Monitoring Mission Accepted') or tr('Monitoring Missions Available')
                    elseif item.kind=='reception' then
                        action=item.state==5 and tr('Clue Exchange Started') or old and old.state==4 and completed and tr('Exchange Reward Collected')
                            or item.state==4 and tr('Exchange Reward Ready') or tr('Clues: {0}',count)
                    elseif item.kind=='farms' then
                        action=old and old.state==4 and item.state~=4 and tr('Crop Harvested')
                            or old and old.step==1 and item.step~=1 and tr('Crop Watered')
                            or old and old.state==6 and item.state~=6 and (old.step==2 and tr('Soil Cultivated') or tr('Crop Planted'))
                            or item.state==4 and tr('Harvest Ready') or item.step==1 and tr('Watering Needed')
                            or item.state==6 and (item.step==2 and tr('Cultivation Needed') or tr('Planting Needed'))
                            or item.step==3 and tr('Auto-Watering') or tr('Crop Growing')
                    elseif item.kind=='growth' then
                        action=old and old.state==4 and item.state==5 and tr('Harvested and Replanted')
                            or old and old.state==4 and item.state~=4 and tr('Growth Chamber Harvested')
                            or old and old.state==5 and item.state==6 and tr('Growing Cancelled')
                            or old and old.state==6 and item.state==5 and tr('Growth Chamber Replanted')
                            or item.state==4 and tr('Harvest Ready') or item.state==5 and tr('Growing Started') or tr('Planting Needed')
                    end
                    if action then
                        local context=decode(presentation.name or item.name)
                        event.name=action
                        if item.kind=='farms' or item.kind=='growth' or item.kind=='monitoring' or item.kind=='depots'
                            or item.kind=='settlements' or item.kind=='shops' or item.kind=='cabins' or item.kind=='gathering' or item.kind=='recycling'
                            or item.kind=='weekly' or item.kind=='battlepass' then
                            event.name=action .. ' - ' .. context
                        end
                    end
                end
                if item.deliveryStage~=nil then
                    local finished=delivered or (old and item.deliveredCount>(old.deliveredCount or item.deliveredCount))
                    local action=finished and tr('Delivery Completed')
                        or item.deliveryStage==1 and tr('Delivery Accepted')
                        or item.deliveryStage==2 and tr('Package Picked Up')
                        or item.deliveryStage==3 and tr('Delivery Expired') or tr('Delivery Ended')
                    event.name=action .. ' - ' .. tostring(item.deliveredCount) .. ' / ' .. tostring(item.deliveryGoal)
                    event.delivery=finished
                    event.heading=completed and tr('DAILY COMPLETE') or finished and tr('DELIVERY COMPLETE') or tr('DELIVERY UPDATED')
                end
                s.events[#s.events+1]=event
                if mergeKey then groupedEvents[mergeKey]=event end
            end
        end
        s.activityState[item.key]={done=item.done,due=item.due,name=item.name,link=item.link,revision=item.revision,deliveries=item.deliveries,deliveredCount=item.deliveredCount,abandons=item.abandons,amount=item.amount,secondary=item.secondary,state=item.state,step=item.step}
    end
    if #(spec.activities or {})>0 then s.activityReady=true end
    s.observedActivities=spec.activities;s.observedAccount=spec.account;s.observedReset=spec.reset
    end
    s.updated = U.Time.unscaledTime
    s.progressReveal = spec.revealProgress and s.change ~= nil and s.change ~= spec.change
    s.change=spec.change
    s.options=spec
    for _, label in ipairs(s.labels) do
        if label.font ~= font then
            label.font = font
            label.fontSharedMaterial = uid.view.text.fontSharedMaterial
            s.contentHeight=nil;s.headerExtra=nil
        end
    end
    local canvasRect = parent:GetComponent(typeof(U.RectTransform)).rect
    local height = canvasRect.height
    local factor = height / 1080 * spec.scale
    local top, bottom = height * 0.28, height * 0.76
    -- Reserve overworld dialogue above; a small utility-wheel overlap is intentional.
    local right = height * 0.035
    s.avoidBounds=s.avoidBounds or {}
    local function avoid(node, isTop)
        if IsNull(node) then return end
        local transform = node.transform
        if IsNull(transform) or not transform.gameObject.activeInHierarchy then s.avoidBounds[isTop and 1 or 2]=nil;return end
        local rect, position = transform.rect, transform.position
        local cached = s.avoidBounds[isTop and 1 or 2]
        if not cached or cached.transform~=transform or cached.width~=canvasRect.width or cached.height~=height
            or cached.factor~=factor or cached.rectWidth~=(rect and rect.width) or cached.rectHeight~=(rect and rect.height)
            or cached.x~=(position and position.x) or cached.y~=(position and position.y)
            or cached.children~=transform.childCount then
            cached={transform=transform,width=canvasRect.width,height=height,factor=factor,
                rectWidth=rect and rect.width,rectHeight=rect and rect.height,x=position and position.x,y=position and position.y,
                children=transform.childCount,
                bounds=U.RectTransformUtility.CalculateRelativeRectTransformBounds(parent, transform)}
            s.avoidBounds[isTop and 1 or 2]=cached
        end
        local bounds = cached.bounds
        local edge = canvasRect.yMax - (isTop and bounds.min.y or bounds.max.y)
        if isTop and edge > 0 and edge < height*0.35 then top=math.max(top,edge+12*factor) end
        if not isTop and edge > height*0.40 and edge < height then bottom=math.min(bottom,edge-12*factor) end
    end
    avoid(hud.view.topRightBtns, true)
    avoid(hud.view.bottomRightNode, false)
    factor=math.min(factor,(bottom-top)/274)
    if not s.textReady then
        s.labels[1].text = '<color=#FFF000>///</color>  ' .. tr('ACTIVITY RECORD')
        s.textReady=true
    end
    if s.timers ~= spec.timers then
        s.labels[2].text=decode(spec.timers)
        s.timers=spec.timers
    end
    if s.totals ~= spec.totals then
        local totals=decode(spec.totals)
        s.labels[3].text=totals
        s.linkText[3]=totals
        s.totals=spec.totals
        s.headerExtra=nil
    end
    -- Size from the actual TMP text, including the smaller reward line.
    -- The divider sits three pixels below the text instead of reserving a
    -- full-size row for every newline plus unused trailing header space.
    if not s.headerExtra then
        local preferredHeight=s.labels[3].preferredHeight
        s.headerExtra=preferredHeight-37
        s.labels[3].rectTransform.sizeDelta=U.Vector2(314,preferredHeight+2)
    end
    -- Temporarily promote the changed category, retaining its pre-completion rows.
    if not spec.effects then s.events={};s.event=nil;s.scrollToTop=nil end
    local focus=s.event or s.events[1]
    s.keptSections=spec.keepUpdated and (s.keptSections or {}) or {}
    local function promoteCategory(body,section)
        local first=body:find('<color=#FFF000><link="' .. section .. '">',1,true)
        if not first then return body,false end
        local following=body:find('<color=#FFF000><link="open:',first+1,true) or #body+1
        return body:sub(first,following-1) .. body:sub(1,first-1) .. body:sub(following),true
    end
    local displayedBody=spec.body
    if focus then
        s.effectBody=s.effectBody or s.retainedBody or s.body or spec.body
        displayedBody=s.effectBody
        if focus.section then
            local cached=s.promotedFocus
            if not cached or cached.body~=displayedBody or cached.section~=focus.section then
                local body,found=promoteCategory(decode(displayedBody),focus.section)
                cached={body=displayedBody,section=focus.section,found=found,
                    output=body:gsub('.',codec.encode)}
                s.promotedFocus=cached
            end
            if cached.found then
                displayedBody=cached.output
                if s.focusedSection~=focus.section then
                    s.preEffectOffset=s.preEffectOffset or s.offset
                    local distance=s.offset
                    pcall(function()
                        local info=s.labels[4].textInfo
                        for i=0,info.linkCount-1 do
                            local link=info.linkInfo[i]
                            if link:GetLinkID()==focus.section then
                                distance=math.max(0,-info.characterInfo[link.linkTextfirstCharacterIndex].topLeft.y)
                                break
                            end
                        end
                    end)
                    s.scrollToTop=(s.offset>0 or distance>0) and {from=s.offset,distance=distance,y=s.offset-distance,elapsed=0} or nil
                end
                s.focusedSection=focus.section
                if spec.keepUpdated then
                    for i=#s.keptSections,1,-1 do
                        if s.keptSections[i]==focus.section then table.remove(s.keptSections,i) end
                    end
                    table.insert(s.keptSections,1,focus.section)
                end
            else s.focusedSection=nil end
        end
    else
        s.effectBody=nil;s.focusedSection=nil;s.scrollToTop=nil
        if #s.keptSections>0 then
            local order=table.concat(s.keptSections,'\t')
            local cached=s.promotedKept
            if not cached or cached.body~=displayedBody or cached.order~=order then
                local body=decode(displayedBody)
                for i=#s.keptSections,1,-1 do body=promoteCategory(body,s.keptSections[i]) end
                cached={body=displayedBody,order=order,output=body:gsub('.',codec.encode)}
                s.promotedKept=cached
            end
            displayedBody=cached.output
        end
        if s.preEffectOffset then
            s.offset=spec.keepUpdated and 0 or math.min(s.preEffectOffset,s.maxOffset or 0)
            s.labels[4].rectTransform.anchoredPosition=U.Vector2(0,s.offset-scrollPadding)
            s.preEffectOffset=nil
        end
    end
    s.retainedBody=nil
    if s.body ~= displayedBody or s.compact ~= spec.compact then
        local body=decode(displayedBody)
        if spec.compact then
            local pending=tr('Daily Pending'):gsub('(%W)','%%%1')
            body=body:gsub('<size=12>' .. pending .. '</size>\n','')
                :gsub('<size=12>' .. pending .. '  ', '<size=12>')
                :gsub('<line%-height=12>', '<line-height=5>')
                :gsub('<line%-height=8>', '<line-height=3>')
                :gsub('<size=15>', '<size=14>')
        end
        s.compact=spec.compact
        s.labels[4].text='<line-height=' .. (spec.compact and '18' or '22') .. '>' .. body .. '</line-height>'
        s.linkText[4]=s.labels[4].text
        s.body=displayedBody
        s.contentHeight=nil
    end
    if not s.contentHeight then s.contentHeight=s.labels[4].preferredHeight+8+scrollPadding end
    local movingCategory=false
    if s.scrollToTop and s.focusedSection then
        local text=s.linkText[4]
        local first=text:find('<color=#FFF000><link="' .. s.focusedSection .. '">',1,true)
        if first then
            local following=text:find('<color=#FFF000><link="open:',first+1,true)
                or #text-#'</line-height>'+1
            local category=text:sub(first,following-1)
            local categoryText='<line-height=' .. (spec.compact and '18' or '22') .. '>' .. category .. '</line-height>'
            local categoryChanged=s.categoryText.text~=categoryText
            if categoryChanged then s.categoryText.text=categoryText end
            s.categoryRect.sizeDelta=U.Vector2(314,s.contentHeight-scrollPadding)
            s.categoryRect.anchoredPosition=U.Vector2(0,s.scrollToTop.y-scrollPadding)
            -- Strip nested color/alpha overrides from the hidden placeholder.
            -- It retains identical glyph spacing but has one transparent color scope.
            local hidden=category:gsub('<color=[^>]+>',''):gsub('</color>',''):gsub('<alpha=[^>]+>','')
            local masked=text:sub(1,first-1) .. '<color=#00000000>' .. hidden .. '</color>' .. text:sub(following)
            if s.labels[4].text~=masked then
                s.labels[4].text=masked
                if s.labels[4].ForceMeshUpdate then s.labels[4]:ForceMeshUpdate() end
            end
            s.categoryMasked=true
            if s.categoryText.font~=s.labels[4].font then s.categoryText.font=s.labels[4].font;categoryChanged=true end
            if s.categoryText.fontSharedMaterial~=s.labels[4].fontSharedMaterial then
                s.categoryText.fontSharedMaterial=s.labels[4].fontSharedMaterial;categoryChanged=true
            end
            if not s.categoryObject.activeInHierarchy then s.categoryObject:SetActive(true) end
            if categoryChanged and s.categoryText.ForceMeshUpdate then s.categoryText:ForceMeshUpdate() end
            movingCategory=true
        end
    end
    if not movingCategory then
        if s.categoryObject.activeInHierarchy then s.categoryObject:SetActive(false) end
        if s.categoryMasked then
            s.labels[4].text=s.linkText[4]
            s.categoryMasked=false
            if s.labels[4].ForceMeshUpdate then s.labels[4]:ForceMeshUpdate() end
        end
    end
    local contentHeight = s.contentHeight
    local headerExtra = s.headerExtra
    local viewportHeight = math.max(66, math.min(contentHeight, (bottom-top)/factor-182-headerExtra))
    s.baseViewportHeight=viewportHeight
    local panelHeight = 182 + headerExtra + viewportHeight
    local layout=s.layout
    if not layout or layout.top~=top or layout.right~=right or layout.factor~=factor
        or layout.panelHeight~=panelHeight or layout.contentHeight~=contentHeight or layout.headerExtra~=headerExtra then
    s.divider.anchoredPosition=U.Vector2(18,-159-headerExtra)
    s.viewport.anchoredPosition=U.Vector2(18,-166-headerExtra)
    s.rect.anchoredPosition = U.Vector2(-right, -top)
    s.rect.localScale = U.Vector3(factor, factor, 1)
    s.rect.sizeDelta = U.Vector2(350, panelHeight)
    s.viewport.sizeDelta = U.Vector2(314, viewportHeight)
    s.labels[4].rectTransform.sizeDelta = U.Vector2(314, contentHeight-scrollPadding)
    s.maxOffset=math.max(0,contentHeight-viewportHeight)
    s.offset=math.min(s.offset,s.maxOffset)
    s.labels[4].rectTransform.anchoredPosition=U.Vector2(0,s.offset-scrollPadding)
    s.shadowRect.sizeDelta=U.Vector2(350,panelHeight+16)
    s.layout={top=top,right=right,factor=factor,panelHeight=panelHeight,contentHeight=contentHeight,headerExtra=headerExtra}
    end
    local fade = spec.backgroundFade or 1
    if s.backgroundFade~=fade then
        for y=0,63 do
            for x=0,127 do
                local horizontal = fade>0 and math.min(1,(127-x)/(123*fade))^1.5 or 1
                horizontal = horizontal * math.min(1,x/4,(127-x)/4)
                local vertical = math.min(1,y/5,(63-y)/5)
                s.shadowTexture:SetPixel(x,y,U.Color(0,0,0,horizontal*vertical))
            end
        end
        s.shadowTexture:Apply(false, false)
        s.backgroundFade=fade
    end
    if s.opacity~=spec.opacity then
        s.shadow.color=U.Color(1,1,1,spec.opacity)
        s.opacity=spec.opacity
    end
    s.syncVisibility()
    s.refreshLinkFeedback()
    s.bindZoom()
    if spec.pauseAfterDone and not s.event and (#s.events==0 or (spec.autoHide and not spec.revealProgress and s.visibility.alpha<0.01)) then action='~sleep' end
    if s.root.activeSelf ~= parent.gameObject.activeInHierarchy then s.root:SetActive(parent.gameObject.activeInHierarchy) end
end)
if not ok then
    local s = rawget(_G, '__RenoDXTrackerHud')
    if s and s.shadowTexture then CS.UnityEngine.Object.Destroy(s.shadowTexture) end
    if s and s.releaseZoom then s.releaseZoom() end
    if s and not IsNull(s.root) then CS.UnityEngine.Object.Destroy(s.root) end
    if s and s.tick then LuaUpdate:Remove(s.tick) end
    _G.__RenoDXTrackerHud = nil
end
if action ~= '' and ok then return true, '', action end
return true, ok and '' or tostring(reason)
)lua";

// Cache the renderer in each Lua environment; recurring updates only send data.
inline const std::string kHudInstallScript = std::string(kNavigationScript) + "\n_G.__RenoDXTrackerSpec={};_G.__RenoDXTrackerRenderV2=function(spec)\n"
    + kHudScript + "\nend; return true";
inline constexpr char kHudApplyScript[] = R"apply(
local render=rawget(_G,'__RenoDXTrackerRenderV2')
if not render then return false end
return render(spec)
)apply";
// Restore only existing tracker state; never install a renderer during lockdown.
inline const std::string kStopScript = "local ok,err=pcall(function()\n(function()\n"
    + std::string(kSnapshotCleanupScript) + R"stop(
end)()
local navigation=rawget(_G,'__RenoDXTrackerMissionNavigation')
if navigation then navigation.pending=nil end
_G.__RenoDXTrackerSpec=nil
local render=rawget(_G,'__RenoDXTrackerRenderV2')
if render then
 local _,err=render({show=false})
 if err and err~='' then error(err) end
end
end)
return ok,not ok and tostring(err) or nil
)stop";
}
