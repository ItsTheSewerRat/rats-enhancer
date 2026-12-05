#pragma once
#include <string>
#include "./unity.hpp"
namespace renodx::mods::native_menu::endfield_wheel {
inline const std::string kScript = std::string(unity::kScript) + R"lua(
RenoDXEndfieldWheel=RenoDXEndfieldWheel or {}
function RenoDXEndfieldWheel.Create(config)
 local U=CS.UnityEngine
 assert(type(config.id)=='string' and config.id~='','Wheel instance ID is required')
 assert(type(config.pages)=='table','Wheel pages must be a table')
 local ids={};local nativePage=false
 for index,page in ipairs(config.pages) do
  assert(type(page.id)=='string' and page.id~='' and not ids[page.id],'Wheel page IDs must be unique')
  assert(not page.native or not nativePage,'Only one native wheel page is allowed')
  nativePage=nativePage or page.native
  ids[page.id]=true
  local slots={}
  for _,entry in ipairs(page.entries or {}) do
   assert(type(entry.slot)=='number' and entry.slot>=1 and entry.slot==math.floor(entry.slot) and not slots[entry.slot],'Wheel slots must be unique positive integers')
   assert(type(entry.action)=='function' and type(entry.icon)=='function','Wheel entries need icon and action callbacks')
   slots[entry.slot]=true
  end
 end
 local existing=rawget(_G,config.id);if existing then return existing end
 local s={buttons={},updated=U.Time.unscaledTime,arrowSprite=config.arrowSprite}
 local ui=RenoDXUnityUI.Create(s)
 local rect,image,text,button=ui.rect,ui.image,ui.text,ui.button
-- The native page delegates to the game. Custom pages reuse the native slots,
-- numbered clockwise from the top; entries only supply data and an action.
s.wheelPages=config.pages
s.wheelPageIndex=1
local presentationHooks={}
local function releasePresentationHooks()
 for i=#presentationHooks,1,-1 do
  local hook=presentationHooks[i]
  if hook.class[hook.name]==hook.wrapper then
   assert(hook.api.HotReplaceMethod(hook.class,hook.name,3,hook.original,hook.info,{}),'Cannot restore wheel presentation method: '..hook.name)
  end
  presentationHooks[i]=nil
 end
end
local function holdPresentation(wheel)
 if #presentationHooks>0 then return end
 local class=HL.GetType(wheel)
 local api=require('HyperLua')
 -- Only selector presentation is deferred. Native ability data and gameplay
 -- events continue, and the selector is rebuilt from that data on return.
 local names={'_InitSelectorCells','_InitDecoCells','_UpdateSelectorCellInfo','_UpdateTempAbilityState',
  '_TempAbilityAnim','_RefreshCellHoverState','_RefreshMidHoverInfo','_RefreshGasAndWaterTipShownState'}
 for _,name in ipairs(names) do assert(type(class[name])=='function','Missing wheel presentation method: '..name) end
 for _,name in ipairs(names) do
  local hook={class=class,name=name,api=api,original=class[name],info=api.GetMethodInfo(class,name)}
  hook.wrapper=function(self,...)
   if name=='_RefreshGasAndWaterTipShownState' then
    -- This also updates the HUD tool, which must remain live. Hide only the
    -- selector badges after the native refresh, before returning to rendering.
    hook.original(self,...)
    if self==s.wheel and s.pageTwo then
     for i=1,self.m_abilityCells:GetCount() do self.m_abilityCells:Get(i).waterFillingNode.gameObject:SetActive(false) end
    end
    return
   end
   if self==s.wheel and s.pageTwo then return end
   return hook.original(self,...)
  end
  table.insert(presentationHooks,hook)
  assert(api.HotReplaceMethod(class,name,3,hook.wrapper,hook.info,{}),'Cannot isolate wheel presentation method: '..name)
 end
end
s.leaveToolPage=function()
 local wheel=s.wheel
 if not wheel or (not s.pageTwo and not s.wheelCells) then return end
 s.pageTwo=false
 wheel.view.hoverAbilityNameTxt.alignment=s.wheelTitleAlignment
 for _,v in ipairs(s.wheelRingImages or {}) do if not IsNull(v.image) then v.image.fillAmount=v.fill end end
 s.wheelRingImages=nil;s.wheelRingCandidates=nil
 for _,v in ipairs(s.wheelPrompts or {}) do if not IsNull(v.text) then v.text.text=v.original end end
 for _,v in ipairs(s.wheelCells or {}) do
  if not IsNull(v.object) then
   v.object:SetActive(v.active);v.cell.button.enabled=v.buttonEnabled
   v.cell.animationWrapper:PlayWithTween('generalability_selector_cell_default')
   v.cell.uiStateCtrl:SetState('HideSelectedNode')
  end
 end
 for _,v in ipairs(s.wheelIcons or {}) do
  if not IsNull(v.icon) then
   v.icon.sprite=v.sprite;v.icon.color=v.color;v.icon.preserveAspect=v.preserveAspect;if not IsNull(v.group) then v.group.alpha=v.alpha;v.group.color=v.groupColor end
   if not IsNull(v.locked) then v.locked:SetActive(v.lockedActive) end
   for _,node in ipairs(v.nodes) do if not IsNull(node.object) then node.object:SetActive(node.active) end end
  end
 end
 for _,v in ipairs(s.wheelNodes or {}) do if not IsNull(v.object) then v.object:SetActive(v.active) end end
 s.wheelNodes=nil
 -- Rebuild, rather than restoring stale sprites after a native update arrived.
 wheel:_InitSelectorCells()
 wheel:_InitDecoCells()
 wheel:_TempAbilityAnim(wheel.m_isSelectorShown)
 wheel:_RefreshGasAndWaterTipShownState()
 wheel.m_canReleaseCloseSelector=s.releaseClose
 wheel.m_hoverSelectorType=-1;wheel.m_pcHoverIndex=-1;wheel.m_controllerHoverIndex=-1
 if wheel.m_isSelectorShown then
  if DeviceInfo and DeviceInfo.usingController then wheel:_InitControllerTick() end
  wheel:_RefreshMidHoverInfo(-1)
 end
 InputManagerInst:ToggleBinding(wheel.m_selectorClickBinding,wheel.m_isSelectorShown)
 s.nativeCell=nil;s.wheelCells=nil;s.wheelIcons=nil;s.launcherHovered=false;s.wheelEntries=nil;s.hoveredEntry=nil
end
s.restoreWheel=function()
 local restored,restoreError=pcall(s.leaveToolPage)
 releasePresentationHooks()
 if not restored then error('Wheel restoration: '..tostring(restoreError)) end
 if s.wheel and s.pcTickOwned and s.wheel.m_isSelectorShown then s.wheel:_InitPCTick() end
 s.pcTickOwned=false
 s.wheelArrows=nil;s.wheelMotions=nil;s.wheelPageLabel=nil;s.selectorCells=nil
 if s.wheelRoot and not IsNull(s.wheelRoot) then U.Object.Destroy(s.wheelRoot) end
 if s.wheelNavRoot and not IsNull(s.wheelNavRoot) then U.Object.Destroy(s.wheelNavRoot) end
 s.wheelNavRoot=nil;s.wheelRoot=nil;s.wheel=nil;s.wheelPrompts=nil;s.wheelClosing=false;s.pendingWheelAction=nil;s.wheelNavigationTime=nil
 if s.rememberPage==false then s.wheelPageIndex=1 end
end
-- Pointer events can run before our next Tick. Resolve navigation at event
-- time as well, so stale hover or overlapping transparent targets cannot launch.
s.wheelNavigationAtPointer=function()
 if not s.wheel or #s.wheelPages<2 then return nil end
 for i,arrow in ipairs(s.wheelArrows or {}) do
  if UIUtils.isScreenPosInRectTransform(InputManager.mousePosition,arrow.transform,s.wheel.uiCamera) then return i==1 and -1 or 1 end
 end
end
s.navigateWheel=function(direction)
 if not s.wheel or not s.wheel.m_isSelectorShown or #s.wheelPages<2 then return end
 if s.wheelNavigationTime==U.Time.unscaledTime then return end
 s.wheelNavigationTime=U.Time.unscaledTime
 s.hoveredEntry=nil;s.launcherHovered=false
 local ok,err=pcall(s.selectWheelPage,s.wheelPageIndex+direction)
 if not ok then
  s.error=tostring(err);s.pendingWheelAction=nil;s.restoreWheel()
 end
end
-- Retain our sprites until the game's selector out-animation finishes.
s.finishWheel=function(entry)
 if not s.wheel or not s.wheel.m_isSelectorShown then return end
 if entry and (s.wheelNavigationAtPointer() or s.wheelNavigationTime==U.Time.unscaledTime) then entry=nil end
 s.wheelClosing=true
 s.pendingWheelAction=entry and (not entry.available or entry.available()) and (not entry.enabled or entry.enabled()) and entry.action or nil
 s.wheel:_RefreshWheelShownState(false)
end
s.wheelUpdate=function()
 if #s.wheelPages==0 or (#s.wheelPages==1 and s.wheelPages[1].native) then s.restoreWheel();return end
 local wheel=UIManager.m_openedPanels[PanelId.GeneralAbility]
 if not wheel or (config.suspended and config.suspended()) then s.pendingWheelAction=nil;s.restoreWheel();return end
 if not wheel.m_isSelectorShown then
  s.wheelClosing=true
  if s.wheel==wheel and wheel.view.selectorAnim and wheel.view.selectorAnim.gameObject.activeSelf then return end
  local action=s.pendingWheelAction;s.pendingWheelAction=nil;s.restoreWheel()
  if action then action() end
  return
 end
 if s.wheelClosing then s.restoreWheel() end
 local cellCount=wheel.m_abilityCells:GetCount()
 if cellCount==0 then s.restoreWheel();return end
 if s.wheel==wheel and s.selectorCells then
  local changed=#s.selectorCells~=cellCount
  for i=1,cellCount do
   if s.selectorCells[i]~=wheel.m_abilityCells:Get(i) then changed=true;break end
  end
  if changed then s.restoreWheel() end
 end
 if s.wheel~=wheel then
  s.restoreWheel();s.wheel=wheel
  s.pcTickOwned=DeviceInfo.usingKeyboard
  if s.pcTickOwned then wheel:_RemovePCTick() end
  local uid=UIManager.m_openedPanels[PanelId.UIDPanel];if not uid then return end
  s.font=uid.view.text.font;s.material=uid.view.text.fontSharedMaterial
  -- The slots' parent is the animated list, not the outer animation wrapper.
  s.selectorCells={}
  for i=1,cellCount do s.selectorCells[i]=wheel.m_abilityCells:Get(i) end
  local slotParent=wheel.m_abilityCells:Get(1).transform.parent
  local o,r=rect('RenoDX Tool Page',slotParent,0,0,800,800)
  s.wheelRoot=o;r.anchorMin=U.Vector2(.5,.5);r.anchorMax=U.Vector2(.5,.5);r.pivot=U.Vector2(.5,.5);r.anchoredPosition=U.Vector2(0,0)
  -- Navigation follows the center title's entrance/exit, not the rotating slots.
  local navObject,navRect=rect('RenoDX Wheel Navigation',wheel.view.middleAnim.transform,0,0,800,800)
  s.wheelNavRoot=navObject
  navRect.anchorMin=U.Vector2(.5,.5);navRect.anchorMax=U.Vector2(.5,.5);navRect.pivot=U.Vector2(.5,.5);navRect.anchoredPosition=U.Vector2(0,0)
  s.wheelPrompts={}
  if wheel.view.middleAnim then
   local texts=wheel.view.middleAnim:GetComponentsInChildren(typeof(CS.TMPro.TextMeshProUGUI),true)
   for i=0,texts.Length-1 do
    local t=texts[i]
    for _,prompt in ipairs(s.nativePrompts or {'Select Tool'}) do
     if t.text:find(prompt,1,true) then table.insert(s.wheelPrompts,{text=t,original=t.text});break end
    end
   end
  end
  local menu,mr=rect('Enhancer Tools',r,0,0,800,800);s.wheelPage=menu;menu:SetActive(false)
  local function changePage(index)
   s.leaveToolPage()
   for i=mr.childCount-1,0,-1 do local old=mr:GetChild(i).gameObject;old:SetActive(false);U.Object.Destroy(old) end
   s.wheelPageIndex=((index-1)%#s.wheelPages)+1
   local page=s.wheelPages[s.wheelPageIndex]
   s.pageRevision=page.revision and page.revision() or nil
   s.pageRefreshAt=U.Time.unscaledTime+.25
   menu:SetActive(not page.native)
   for _,v in ipairs(s.wheelPrompts) do
    v.text.text=page.native and v.original or page.label
   end
   if not page.native then
    holdPresentation(wheel)
    s.wheelTitleAlignment=wheel.view.hoverAbilityNameTxt.alignment
    wheel.view.hoverAbilityNameTxt.alignment=CS.TMPro.TextAlignmentOptions.Center
    s.releaseClose=wheel.m_canReleaseCloseSelector
    s.pageTwo=true;s.launcherHovered=false;s.wheelCells={};s.wheelIcons={};s.wheelEntries={};s.wheelNodes={};s.wheelRingImages={};s.wheelRingCandidates={}
    -- Complete radial perimeter variants; other prefabs may bake the gap into a sprite.
    local images=wheel.view.selectorAnim:GetComponentsInChildren(typeof(U.UI.Image),true)
    local ringAudit={}
    for i=0,images.Length-1 do
     local img=images[i]
     local size=img.rectTransform.rect
     if not s.ringAuditDone and img.sprite and img.gameObject and size.width>250 and size.height>250 and #ringAudit<48 then
      table.insert(ringAudit,img.gameObject.name..'/'..img.sprite.name..' type='..tostring(img.type)..' size='..tostring(size.width)..'x'..tostring(size.height)..' fill='..tostring(img.fillAmount))
     end
     if img.type==U.UI.Image.Type.Filled and img.fillMethod==U.UI.Image.FillMethod.Radial360 then
      if size.width>300 and size.height>300 then table.insert(s.wheelRingCandidates,img) end
     end
    end
    if #ringAudit>0 then s.ringAuditDone=true;s.diagnostic='Wheel perimeter assets: '..table.concat(ringAudit,'; ') end
    wheel:_RemovePCTick();wheel:_RemoveControllerTick()
    wheel.m_canReleaseCloseSelector=false
    wheel.m_hoverSelectorType=-1;wheel.m_pcHoverIndex=-1;wheel.m_controllerHoverIndex=-1
    wheel.view.middleStateCtrl:SetState('InitialState')
    local slots={}
    for i=1,wheel.m_abilityCells:GetCount() do
     local cell=wheel.m_abilityCells:Get(i)
     table.insert(s.wheelCells,{object=cell.gameObject,cell=cell,active=cell.gameObject.activeSelf,buttonEnabled=cell.button.enabled})
     cell.uiStateCtrl:SetState('HideSelectedNode')
     cell.animationWrapper:PlayWithTween('generalability_selector_cell_default')
     -- Relative to the animated selector: its opening spin/scale cancels out.
     local bounds=U.RectTransformUtility.CalculateRelativeRectTransformBounds(slotParent,cell.ability.view.icon.transform)
     local x,y=bounds.center.x,bounds.center.y
     table.insert(slots,{cell=cell,angle=((math.atan2 or math.atan)(x,y)+2*math.pi+0.0001)%(2*math.pi),x=x,y=y})
     -- Keep the native arcs around the full ring; hide only vanilla widgets.
     cell.gameObject:SetActive(true);cell.button.enabled=false
     cell.uiStateCtrl:SetState('NormalState')
     table.insert(s.wheelNodes,{object=cell.waterFillingNode.gameObject,active=cell.waterFillingNode.gameObject.activeSelf})
     cell.waterFillingNode.gameObject:SetActive(false)
     if cell==wheel.m_tempSelectCell then
      cell.rotateNodeAnimationWrapper:ClearTween()
      cell.rotateNodeAnimationWrapper:SampleClipAtPercent('generalability_temp_out',1)
      cell.uiStateCtrl:SetState('TempAbilityEmpty')
      cell.uiStateCtrl:SetState('NormalState')
     end
     for _,widget in ipairs({cell.ability,cell.shadowAbility}) do
      local object=widget.view.gameObject
      table.insert(s.wheelNodes,{object=object,active=object.activeSelf});object:SetActive(false)
     end
    end
    table.sort(slots,function(a,b)return a.angle<b.angle end)
    local used={}
    for _,entry in ipairs(page.entries or {}) do
     local slot=slots[entry.slot]
     if slot and not used[entry.slot] and (not entry.available or entry.available()) then
      used[entry.slot]=true
      local cell=slot.cell
      cell.button.enabled=false;cell.gameObject:SetActive(true)
      for _,widget in ipairs({cell.ability,cell.shadowAbility}) do
       local icon=widget.view.icon;local group=widget.view.normalNodeCanvasGroup;local locked=widget.view.lockedNode.gameObject
       local nodes={}
       for _,object in pairs({widget.view.gameObject,widget.view.normalNode and widget.view.normalNode.gameObject}) do
        table.insert(nodes,{object=object,active=object.activeSelf});object:SetActive(true)
       end
       for _,name in ipairs({'itemCountNode','cdNode'}) do
        local node=widget.view[name]
        if node then table.insert(nodes,{object=node.gameObject,active=node.gameObject.activeSelf});node.gameObject:SetActive(false) end
       end
       table.insert(s.wheelIcons,{nodes=nodes,icon=icon,sprite=icon.sprite,color=icon.color,preserveAspect=icon.preserveAspect,group=group,groupColor=group.color,alpha=group.alpha,locked=locked,lockedActive=locked.activeSelf})
       widget.view.normalNode:ClearTween()
       group.color=widget.view.config.NORMAL_COLOR
       if entry.preserveAspect~=nil then icon.preserveAspect=entry.preserveAspect end
       icon.sprite=entry.icon();group.alpha=1;locked:SetActive(false)
      end
      cell.uiStateCtrl:SetState('NormalState');cell.uiStateCtrl:SetState('HighLightNormalColor');cell.uiStateCtrl:SetState('HideSelectedNode')
      cell.animationWrapper:PlayWithTween('generalability_selector_cell_default')
      table.insert(s.wheelEntries,{entry=entry,cell=cell,angle=slot.angle})
      local hit
      hit=button(mr,400+slot.x-60,400-slot.y-60,120,120,'',function()
       local direction=s.wheelNavigationAtPointer()
       if direction then s.navigateWheel(direction);return end
       if s.wheelNavigationTime==U.Time.unscaledTime then return end
       if not hit.gameObject.activeInHierarchy then return end
       if not UIUtils.isScreenPosInRectTransform(InputManager.mousePosition,hit.transform,wheel.uiCamera) then return end
       for _,v in ipairs(s.wheelEntries or {}) do
        if v.entry==entry and s.hoveredEntry==v then s.finishWheel(entry);return end
       end
      end)
      hit:GetComponent(typeof(U.UI.Image)).color=U.Color(1,1,1,0)
      s.nativeCell=s.nativeCell or cell
     end
    end
    s.wasWheelPressed=wheel.startPress
   end
   s.wheelPageLabel.text=tostring(s.wheelPageIndex)..' / '..tostring(#s.wheelPages)
   InputManagerInst:ToggleBinding(wheel.m_selectorClickBinding,page.native==true)
  end
  s.selectWheelPage=changePage
  s.wheelArrows={};s.wheelMotions={}
  for i,direction in ipairs({-1,1}) do
   local arrow=button(navRect,i==1 and 160 or 596,370,44,44,'',function()s.navigateWheel(direction)end)
   arrow.transform.pivot=U.Vector2(.5,.5)
   local motion=s.buttons[#s.buttons];motion.hoverScale=1.3;motion.pressScale=.75;motion.feedback=0
   arrow:GetComponent(typeof(U.UI.Image)).color=U.Color(1,1,1,0)
   local _,mark,graphic=image(arrow.transform,22,22,32,32,U.Color(1,1,1,1))
   mark.pivot=U.Vector2(.5,.5);mark.localScale=U.Vector3(-direction,1,1)
   graphic.sprite=s.arrowSprite;graphic.preserveAspect=true
   if not s.arrowSprite then
    -- A sprite-less Unity Image is a solid rectangle. Draw a chevron instead.
    graphic.enabled=false;motion.parts={}
    for _,angle in ipairs({-45,45}) do
     local _,arm,part=image(mark,10,16,17,3,U.Color(1,1,1,1))
     arm.pivot=U.Vector2(0,.5);arm.localRotation=U.Quaternion.Euler(0,0,angle)
     table.insert(motion.parts,part)
    end
   end
   motion.visual=mark;motion.graphic=graphic;motion.flip=-direction;s.wheelMotions[i]=motion
   s.wheelArrows[i]=arrow
  end
  s.wheelPageLabel=text(navRect,350,506,100,30,'1 / 2',18,U.Color(1,1,1,.75))
  s.wheelPageLabel.alignment=CS.TMPro.TextAlignmentOptions.Center
  s.wheelNavRoot:SetActive(#s.wheelPages>1)
  changePage(s.wheelPageIndex)

 end
 local page=s.wheelPages[s.wheelPageIndex]
 if page.revision and U.Time.unscaledTime>=(s.pageRefreshAt or 0) then
  s.pageRefreshAt=U.Time.unscaledTime+.25
  if page.revision()~=s.pageRevision then
   s.pendingWheelAction=nil;s.hoveredEntry=nil;s.selectWheelPage(s.wheelPageIndex)
  end
 end
 -- Use the native center panel's bounds, including its expanded confirmation
 -- state. Reserve that vertical space even while arrows clear the hovered tool.
 local center=wheel.view.middleAnim
 if center and not IsNull(center) then
  local bounds=U.RectTransformUtility.CalculateRelativeRectTransformBounds(s.wheelNavRoot.transform,wheel.view.hoverAbilityNameTxt.transform)
  local halfWidth=math.max(160,math.min(235,bounds.extents.x))
  local titleY=0
  s.wheelArrows[1].transform.anchoredPosition=U.Vector2(400-halfWidth-32,-400)
  s.wheelArrows[2].transform.anchoredPosition=U.Vector2(400+halfWidth+32,-400)
  local below=math.min(titleY-100,math.max(titleY-140,bounds.min.y-14))
  s.wheelPageLabel.rectTransform.anchoredPosition=U.Vector2(350,-(400-below))
 end
 local overNav=false
 for i,arrow in ipairs(s.wheelArrows or {}) do
  local inside=#s.wheelPages>1 and UIUtils.isScreenPosInRectTransform(InputManager.mousePosition,arrow.transform,wheel.uiCamera)
  if inside and not s.wheelMotions[i].hovered then AudioAdapter.PostEvent('Au_UI_Hover_GeneralAbility') end
  s.wheelMotions[i].hovered=inside
  overNav=overNav or inside
 end
 local point=UIUtils.screenPointToUI(U.Vector2(InputManager.mousePosition.x,InputManager.mousePosition.y),wheel.uiCamera,wheel.view.mainRect)
 -- The native 100-unit radius reaches into our page controls. Own the PC
 -- update while the wheel is open so its later tick cannot reselect a tool.
 local inCenter=point.x*point.x+point.y*point.y<245*245
 local blocked=overNav or inCenter
 InputManagerInst:ToggleBinding(wheel.m_selectorClickBinding,not s.pageTwo and not blocked)
 if s.pcTickOwned and not s.pageTwo then
  if blocked then
   if wheel.m_pcHoverIndex and wheel.m_pcHoverIndex>0 then
    wheel:_RefreshCellHoverState(wheel.m_abilityCells:Get(wheel.m_pcHoverIndex),wheel.m_pcHoverIndex,false)
   end
   wheel.m_pcSelectValid=false;wheel.m_pcHoverIndex=-1;wheel.m_hoverSelectorType=-1
   wheel.m_lastPcArrowAngle=-1;wheel:_RefreshMidHoverInfo(-1)
  else
   wheel:_UpdatePCAngle();wheel:_UpdatePCSelectItemState()
  end
 end
 if s.pageTwo then
  -- Wait for the native entrance wipe to reach its authored seven-eighths
  -- endpoint; do not turn partial opening/closing frames into a static circle.
  for i=#s.wheelRingCandidates,1,-1 do
   local img=s.wheelRingCandidates[i]
   if math.abs(img.fillAmount-.875)<.002 then
    table.insert(s.wheelRingImages,{image=img,fill=img.fillAmount});table.remove(s.wheelRingCandidates,i)
   end
  end
  for _,v in ipairs(s.wheelRingImages) do v.image.fillAmount=1 end
  wheel.m_pcHoverIndex=-1;wheel.m_hoverSelectorType=-1
  local hovered=nil
  if not blocked then
   -- Hit-test against the current rendered slot direction in the same native
   -- coordinate space as the cursor. No cached opening-animation angles.
   local best=math.cos((wheel.view.config.CELL_INTERVAL_ANGLE or 45)*math.pi/360)
   local radius=math.sqrt(point.x*point.x+point.y*point.y)
   for _,v in ipairs(s.wheelEntries) do
    local bounds=U.RectTransformUtility.CalculateRelativeRectTransformBounds(wheel.view.mainRect,v.cell.ability.view.icon.transform)
    local x,y=bounds.center.x,bounds.center.y
    local length=math.sqrt(x*x+y*y)
    local dot=length>0 and (point.x*x+point.y*y)/(radius*length) or -1
    if dot>best and (not v.entry.available or v.entry.available()) then hovered=v;best=dot end
   end
  end
  if hovered~=s.hoveredEntry then
   if hovered then AudioAdapter.PostEvent('Au_UI_Hover_GeneralAbility') end
   for _,v in ipairs(s.wheelEntries) do
    v.cell.uiStateCtrl:SetState(v==hovered and 'ShowSelectedNode' or 'HideSelectedNode')
    v.cell.animationWrapper:PlayWithTween(v==hovered and 'generalability_selector_cell_highlight' or 'generalability_selector_cell_default')
   end
   s.hoveredEntry=hovered;s.launcherHovered=hovered~=nil
   wheel.view.middleStateCtrl:SetState(hovered and 'SelectState' or 'InitialState')
  end
  for _,v in ipairs(s.wheelEntries) do
   local alpha=(not v.entry.enabled or v.entry.enabled()) and 1 or .35
   for _,widget in ipairs({v.cell.ability,v.cell.shadowAbility}) do widget.view.normalNodeCanvasGroup.alpha=alpha end
  end
  if hovered then
   local label=type(hovered.entry.label)=='function' and hovered.entry.label() or hovered.entry.label
   if wheel.view.hoverAbilityNameTxt.text~=label then wheel.view.hoverAbilityNameTxt.text=label end
  end
  local pressed=wheel.startPress
  if s.wasWheelPressed and not pressed then
   s.finishWheel(hovered and hovered.entry)
   return
  end
  s.wasWheelPressed=pressed
 end
end

 s.keepAlive=function() if not s.destroyed then s.updated=U.Time.unscaledTime end end
 s.tick=LuaUpdate:Add('Tick',function()
  local ok,err=pcall(function()
   if U.Time.unscaledTime-s.updated>3 then s.pendingWheelAction=nil;s.restoreWheel();return end
   ui.update();s.wheelUpdate()
  end)
  if not ok then s.error=tostring(err);s.pendingWheelAction=nil;pcall(s.restoreWheel) end
 end)
 s.destroy=function()
  if s.destroyed then return end
  s.destroyed=true;s.pendingWheelAction=nil;s.restoreWheel();LuaUpdate:Remove(s.tick)
  if rawget(_G,config.id)==s then _G[config.id]=nil end
 end
 _G[config.id]=s
 return s
end
)lua";
}
