-- SPDX-License-Identifier: MIT
local function map(entries)
  function entries:Find(k) return self[k] end
  function entries:Add(k,v) assert(self[k]==nil) self[k]=v end
  function entries:Remove(k) self[k]=nil end
  return entries
end
local function view(t)
  return {CurrentContextData={InputKeyToNavigateTargetMap=map(t),InputKeyToExecuteCommandData=map({})}}
end
local keys = {}
for i,name in ipairs({"Top","Bottom","Left","Right"}) do
  keys["LThumbstick_"..name],keys["DPad_"..name]=i,i+20
end
UE={EUINavigationInputKey=keys,ESPInputStateGroup={UISystem=1,BigWorld=2,PauseGameInput=3},
    UKismetSystemLibrary={IsValid=function(w) return not w.dead end}}
local targets = {[1]=10,[2]=20,[3]=30,[4]=40}
local first,second = view(targets),view({[1]=100})
local id,other = {GlobalID=5},{GlobalID=6}
local nav = {NavigationIDToViewMap=map({[id]=first,[other]=second}),CurrentFocusNavigationID=id,
    CapturedInputConsumerMap=map({}),IsVirtualCursorEnabled=function(self) return self.cursor end,
    GetCurrentFocusWidget=function(self) return self.focus end,focus={}}
local state,reads,tick,enabled,status=1,0
local xinput=false
local input={GetCurrentInputState=function() reads=reads+1 return state end}
local ticker={FastTickProxy={},RegisterLuaCoreTick_FastTick=function(_,_,cb)
  assert(not tick) tick=cb return true
end}
_SP={UIManager={UIManager={NavigationManager=nav}},LuaCoreTicker=ticker,
    ModuleManager={GetSubModule=function() return input end}}
local reserved,reports=nil,0
local function request(s,mask,...)
  assert(select("#",...)==0)
  if s==nil then return enabled and (xinput and 2 or 1) end
  reports=reports+1
  status,reserved=s,mask
end
local script=assert(loadfile("ui/dpad.lua"))
assert(script(request)==1 and script(request)==1)
local function step() tick(ticker,.2) tick(ticker,.2) end
step()
assert(reads==0 and reports==0 and not targets[21])
enabled=true
-- Publish the first gameplay sample, then keep checking for menu entry silently.
state=2
step()
assert(status==0 and reports==1 and reads==2)
state=1
step()
for i=1,4 do assert(targets[i+20]==i*10 and targets[i]==i*10) end
assert(status==2)
-- A native shortcut, command, parent route and captured key take priority.
targets[21]=99
first.CurrentContextData.InputKeyToExecuteCommandData[22]={}
first.InnerParentView=view({[23]=41})
nav.CapturedInputConsumerMap[24]={}
step()
assert(targets[21]==99 and not targets[22] and not targets[23] and not targets[24])
assert(status==1)
first.InnerParentView=nil
nav.CapturedInputConsumerMap[24]=nil
targets[3]=31
step()
assert(targets[23]==31 and targets[24]==40)
nav.CurrentFocusNavigationID=other
tick(ticker,.016)
local nextTargets=second.CurrentContextData.InputKeyToNavigateTargetMap
assert(not targets[23] and not targets[24] and targets[21]==99 and nextTargets[21]==100)
nav.cursor=true
step()
assert(not nextTargets[21])
nav.cursor=false
step()
assert(nextTargets[21]==100)
state=2
step()
assert(not nextTargets[21])
state=1
step()
enabled=false
step()
assert(not nextTargets[21])
local before=reads
step()
assert(reads==before)
enabled=true
-- Roll back earlier edits if a later setter fails.
local calls=0
local add=targets.Add
function targets:Add(k,v)
  calls=calls+1
  if calls==2 then error("unavailable") end
  add(self,k,v)
end
nav.CurrentFocusNavigationID=id
tick(ticker,.016)
assert(calls==2 and not targets[23] and not targets[24] and targets[21]==99)
targets.Add=add
step()
assert(targets[23]==31)
-- Once XInput is active the game owns every focus map. Even an explicit
-- native target can lead to the wrong entry in a list (Motive Preview).
xinput=true
step()
assert(status==3 and targets[21]==99 and not targets[23] and not targets[24])
local panel = view({[21]=1,[22]=2,[1]=3,[2]=4})
nav.NavigationIDToViewMap[id]=panel
nav.CapturedInputConsumerMap[21]={}
tick(ticker,.016)
assert(status==3 and reserved==0 and panel.CurrentContextData.InputKeyToNavigateTargetMap[21]==1)
-- A change to the focused control while holding a direction cannot
-- switch the input back to native D-pad handling.
nav.CurrentFocusNavigationID=other
step()
assert(status==3 and not nextTargets[21])
nav.CapturedInputConsumerMap[21]=nil
nav.focus=nil
nav.cursor=true
step()
assert(status==3)
-- Panels such as Evidence Board can have neither focus nor a direction map.
nav.CurrentFocusNavigationID=nil
nav.NavigationIDToViewMap=nil
tick(ticker,.016)
assert(status==3)
local ui=_SP.UIManager.UIManager
ui.NavigationManager=nil
local beforeMenu=reports
step()
assert(status==3 and reports==beforeMenu+2)
state=2
tick(ticker,.016)
assert(status==0 and reports==beforeMenu+3)
step()
assert(reports==beforeMenu+3)
state=3
function ui:GetTopControllerID() return self.top or 0 end
step()
assert(status==0)
ui.top=7
tick(ticker,.016)
assert(status==3)
enabled=false
tick(ticker,.016)
assert(status==0)
enabled=true
state=1
ui.NavigationManager=nav
nav.focus={}
nav.cursor=false
nav.CurrentFocusNavigationID=other
nav.NavigationIDToViewMap=map({[id]=panel,[other]=second})
xinput=false
step()
assert(status==2 and nextTargets[21]==100)
xinput=true
step()
assert(status==3 and not nextTargets[21])
local function array(items)
  function items:Length() return #self end
  function items:Get(i) return self[i] end
  return items
end
UE.ELogicKey = {LK_Gamepad_D_Up=81,LK_Gamepad_D_Down=82,LK_Gamepad_D_Left=83,LK_Gamepad_D_Right=84}
UE.ESPUIInputRoute = {VM=1,Navigation=2}
UE.EUINavExecuteCommand = {UIComponentAction=1,Rollback=3,FocusTarget=5,RelayToNavigation=6}
UE.EUINavigationViewType = {UIComponent_Button=5,UIComponent_FillList=21,HandleInputWidget=30,UIComponent_UniFallView=31}
local bindings = array({{LogicKey=81,Route=2},{LogicKey=82,Route=1},{LogicKey=0,InputAction="Toggle",Route=1}})
ui.SPUIInputManager = {UserWidgetInputBindingInfo=map({[11]={InputBindingList=bindings}}),
    ActionClaimMap=map({Toggle={LogicKey=84}})}
ui.top=11
tick(ticker,.016)
assert(status==3 and reserved==10)
function ui.SPUIInputManager:GetFullExclusiveControllerID() return self.active or 0 end
ui.SPUIInputManager.active=88
tick(ticker,.016)
assert(reserved==0)
ui.SPUIInputManager.active=0
tick(ticker,.016)
assert(reserved==10)
bindings[2].Route=2
step()
assert(reserved==8)
-- A button command on the parent or global view is a shortcut. Ordinary
-- focus targets and list scrolling must not opt out of stick navigation.
local function commands(command,kind)
  return {CommandDataArray=array({{ExecuteCommandType=command,TargetInfo={ViewType=kind}}})}
end
ui.top=12
second.InnerParentView=view({[21]=999})
second.InnerParentView.CurrentContextData.InputKeyToExecuteCommandData=map({
  [21]=commands(5,5),[22]=commands(1,21),[23]=commands(1,5)})
nav.GlobalInteractionNavigationID=id
panel.CurrentContextData.InputKeyToExecuteCommandData[24]=commands(1,30)
tick(ticker,.016)
assert(reserved==12)
-- The two navigation IDs can be separate wrappers for the same view.
local lookups=0
local views=nav.NavigationIDToViewMap
local find=views.Find
function views:Find(key)
  lookups=lookups+1
  return find(self,key)
end
nav.GlobalInteractionNavigationID={GlobalID=other.GlobalID}
views[nav.GlobalInteractionNavigationID]=second
tick(ticker,.1)
assert(reserved==4 and lookups==1)
views.Find=find
second.InnerParentView=nil
nav.GlobalInteractionNavigationID=nil
step()
assert(reserved==0)
-- A visible shortcut outside the focus tree, as in Partners.
local actionReads=0
local function prompt(owner,key,visible)
  return {GetOwnerUserWidgetID=function() return owner end,GetGamepadObserveKey=function() return key end,
      GetObserveInputAction=function() actionReads=actionReads+1 return "Toggle" end,visible=visible}
end
local found={prompt(13,82,true),prompt(99,84,true),prompt(13,81,false)}
local parents = {[15]=14,[14]=13}
function ui:GetUserWidget(widgetId)
  if parents[widgetId] then return {GetParentUserWidgetID=function() return parents[widgetId] end} end
end
local scans=0
UE.USPHandleInputWidget={StaticClass=function() return 7 end}
UE.TArray=function() return array({}) end
_SP.GetWorld=function() return {} end
UE.UWidgetBlueprintLibrary={GetAllWidgetsOfClass=function(_,out,cls,top)
  assert(cls==7 and not top)
  scans=scans+1
  for _,w in ipairs(found) do out[#out+1]=w end
end}
UE.UUWidgetExtensionHelper={IsWidgetRealVisible=function(w) return w.visible end}
ui.top=13
tick(ticker,.016)
assert(reserved==2 and scans==1 and actionReads==0)
found[1].visible=false
found[3].visible=true
for _=1,10 do tick(ticker,.016) end
assert(reserved==1 and scans==1)
found[4]=prompt(15,83,true)
step()
assert(reserved==5 and scans==2)
for _=1,50 do tick(ticker,.016) end
assert(scans==2)
parents[15]=99
step()
assert(reserved==1)
-- A prompt without a directional key still resolves its input action.
found[3].GetGamepadObserveKey=function() return 0 end
tick(ticker,.1)
assert(reserved==8 and actionReads==1)
ui.top=14
tick(ticker,.016)
assert(reserved==0 and status==3)
enabled=false
step()
assert(status==0 and reserved==0)
-- The stick path works even if a game build lacks the navigation enum.
UE.EUINavigationInputKey=nil
ui.top=11
enabled=true
tick=nil
ticker.FastTickProxy={}
assert(script(request)==1)
tick(ticker,.016)
assert(status==3 and reserved==8)
-- City Property uses a focus command for Milestone. Its prompt is a rich
-- text binding, separate from the action widgets discovered above.
UE.EUINavigationInputKey=keys
local moduleName="Module/CommonSubModule/SubModule_RealtySystem/MainInterface/Controller/c_UMG_RealtySystem_Main"
local controller={}
local device=2
_SP.GameSettingSystem={GetCurrentInputDevice=function() return device end}
function controller:InitTransText()
  self.WidgetBinding.InputPrompt_Reward_Txt_Key_Text='<img id="Gamepad_DPad_Left"/>'
end
function controller:OnEnterGamepadOperation()
  self.gamepad=true
end
function controller:OnRemoveGamepadOperation()
  self.gamepad=false
end
function controller:OnInputDeviceChanged(value)
  device=value
  if device==2 then self:OnEnterGamepadOperation() else self:OnRemoveGamepadOperation() end
end
package.loaded[moduleName]=controller
tick=nil
ticker.FastTickProxy={}
assert(script(request)==1)
nav.CurrentFocusNavigationID=id
panel.CurrentContextData.InputKeyToExecuteCommandData=map({
  [23]=commands(UE.EUINavExecuteCommand.FocusTarget,UE.EUINavigationViewType.UIComponent_UniFallView)})
ui.top=71
local key="InputPrompt_Reward_Txt_Key_Text"
local left='<img id="Gamepad_DPad_Left"/>'
local chord='<img id="Gamepad_LeftTrigger"/>+'..left
local texts={[key]=left}
local vm={ControllerMap={},ControllerNameToID={UMG_RealtySystem_Main=71,UMG_RealtySystem_SwitchArea=72},BindingTextRawValues={[71]=texts}}
function vm:GetWidgetLuaObject(name) return self.ControllerMap[self.ControllerNameToID[name]] end
local property={ControllerID=71,ViewModel=vm,WidgetBinding=texts,WidgetBP={},WidgetName="UMG_RealtySystem_Main",bIsShow=true}
setmetatable(property,{__index=controller})
UE.FVector2D=function(x,y) return {X=x,Y=y} end
local function widget(x,y)
  local w={RenderTransform={Scale=UE.FVector2D(1,1),Translation=UE.FVector2D(x,y)},writes=0}
  function w:SetRenderTranslation(pos)
    self.writes=self.writes+1
    self.RenderTransform.Translation=pos
  end
  return w
end
local keyText,title=widget(3,-2),widget(-4,7)
local rendered=left
function keyText:GetText() return rendered end
function keyText:SetText(value) rendered=value end
-- The first rich-text pass can measure only the separator while LT loads.
function keyText:ForceLayoutPrepass() self.width=texts[key]==chord and 44 or 32 end
function keyText:GetDesiredSize() return UE.FVector2D(self.width,32) end
local paints,paintedX=0,nil
function title:InvalidateLayoutAndVolatility() self.dirty=true end
function title:ForceLayoutPrepass()
  if self.dirty then
    self.dirty=nil
    paints,paintedX=paints+1,self.RenderTransform.Translation.X
  end
end
property.WidgetBP.InputPrompt_Reward={Txt_Key=keyText}
property.WidgetBP.Text_QuestTitle=title
local function checkKeyFit()
  -- Keep the first key in the badge and preserve the gap to the title.
  local dx=keyText.RenderTransform.Translation.X-3
  local shift=title.RenderTransform.Translation.X+4
  assert(keyText.RenderTransform.Scale.X==1 and keyText.RenderTransform.Scale.Y==1)
  assert(dx==24 and shift==48)
  assert(keyText.RenderTransform.Translation.Y==-2 and title.RenderTransform.Translation.Y==7)
end
local function checkKeyRestored()
  assert(keyText.RenderTransform.Translation.X==3 and title.RenderTransform.Translation.X==-4)
end
vm.ControllerMap[71]=property
vm.ControllerMap[72]={WidgetName="UMG_RealtySystem_SwitchArea"}
vm.ControllerMap[73]={WidgetName="UMG_RealtySystem_NearbyEstate"}
local realty={ViewModel=vm,SubModuleConfig={WidgetPanelList={vm.ControllerMap[71],vm.ControllerMap[72]}}}
function _SP.ModuleManager:GetSubModule(name)
  if name=="InputSystem" then return input end
  if name=="RealtySystem" then return realty end
end
local writes,lookups,overlap=0,0,false
function _SP.UIManager:FindControllerByID(id)
  lookups=lookups+1
  return vm.ControllerMap[id]
end
function property:SetWidgetLuaBindingValue(k,v)
  assert(self==vm.ControllerMap[71] and k==key)
  if v==chord and title.RenderTransform.Translation.X<44 then overlap=true end
  writes=writes+1
  texts[k]=v
  rendered=v
end
texts[key]=nil
tick(ticker,.016)
assert(reserved==16 and writes==0 and texts[key]==nil)
checkKeyRestored()
texts[key]=left
tick(ticker,.016)
assert(status==3 and reserved==16 and texts[key]==chord and rendered==chord)
assert(not overlap,"the title must move before publishing the two icons")
checkKeyFit()
for _=1,60 do tick(ticker,.016) end
assert(writes==1 and lookups<=2 and keyText.writes==1 and title.writes==1 and paints==1 and paintedX==44)
-- The entrance animation or an asynchronously built label may restore
-- the original X after the binding has already been published.
title.RenderTransform.Translation.X=-4
tick(ticker,.016)
checkKeyFit()
assert(writes==1 and keyText.writes==1 and title.writes==2 and paints==2)
-- The game still polls XInput during mouse use. The visual binding
-- follows the active device while the first D-pad press stays routed.
for _=1,3 do
  property:OnInputDeviceChanged(1)
  assert(not property.gamepad and texts[key]==left and rendered==left and paintedX==-4)
  checkKeyRestored()
  local idleWrites=writes
  for _=1,90 do tick(ticker,.016) end
  assert(status==3 and reserved==16 and writes==idleWrites and texts[key]==left)
  checkKeyRestored()
  property:OnInputDeviceChanged(2)
  assert(property.gamepad and texts[key]==chord and rendered==chord and paintedX==44 and not overlap)
  checkKeyFit()
end
-- A re-created text block can show the single key even though the view
-- model still has the chord. Neither a stick move nor a reopen is needed.
rendered=left
tick(ticker,.016)
assert(texts[key]==chord and rendered==chord)
checkKeyFit()
-- Input delegates can already be bound to the old class methods.
device=1
tick(ticker,.016)
assert(texts[key]==left and rendered==left and reserved==16)
checkKeyRestored()
device=2
tick(ticker,.016)
assert(texts[key]==chord and rendered==chord)
checkKeyFit()
ui.SPUIInputManager.active=72
vm.ControllerMap[72].bIsShow=true
tick(ticker,.016)
assert(reserved==0 and texts[key]==left)
checkKeyRestored()
assert(paintedX==-4)
ui.SPUIInputManager.active=0
vm.ControllerMap[72].bIsShow=false
tick(ticker,.016)
assert(reserved==16 and texts[key]==chord)
-- The map owns a separate controller for each property. The menu may
-- finish opening after the prompt scan while the top ID stays unchanged.
ui.top=73
property.bIsShow=false
for _=1,60 do tick(ticker,.016) end
assert(reserved==0 and texts[key]==left)
property.bIsShow=true
vm.BindingTextRawValues[71]=nil
-- The controller can open between FastTicks. Its first paint needs
-- both the real binding and the finished layout.
property:InitTransText()
property:OnEnterGamepadOperation()
assert(property.gamepad and texts[key]==chord and not overlap and paintedX==44)
checkKeyFit()
-- A controller switch can reveal a cached title with unchanged bindings.
paintedX=-4
property:OnEnterGamepadOperation()
assert(paintedX==44)
tick(ticker,.016)
assert(reserved==16 and texts[key]==chord)
ui.top=0
step()
assert(reserved==16 and texts[key]==chord)
-- A missing generic navigation interface cannot disable the named map.
local exclusive=ui.SPUIInputManager.GetFullExclusiveControllerID
ui.SPUIInputManager.GetFullExclusiveControllerID=function() error("unavailable") end
step()
assert(reserved==16 and texts[key]==chord)
ui.SPUIInputManager.GetFullExclusiveControllerID=exclusive
ui.top=73
vm.ControllerMap[72].bIsShow=true
tick(ticker,.016)
assert(reserved==0 and texts[key]==left)
vm.ControllerMap[72].bIsShow=false
step()
assert(reserved==16 and texts[key]==chord)
-- Rebuilding the page can recreate the original key prompt.
texts[key]=left
step()
assert(texts[key]==chord)
checkKeyFit()
xinput=false
step()
assert(texts[key]==left and reserved==0)
checkKeyRestored()
xinput=true
step()
assert(texts[key]==chord)
checkKeyFit()
enabled=false
step()
assert(status==0 and texts[key]==left)
property:InitTransText()
property:OnEnterGamepadOperation()
assert(texts[key]==left)
checkKeyRestored()
enabled=true
property.WidgetBP.InputPrompt_Reward.Txt_Key=nil
step()
assert(texts[key]==left)
property.WidgetBP.InputPrompt_Reward.Txt_Key=keyText
property.WidgetBP.Text_QuestTitle=nil
step()
assert(texts[key]==left)
function property.WidgetBP:GetWidgetFromName(name)
  if name=="Text_QuestTitle" then return title end
end
step()
checkKeyFit()
texts[key]="new binding"
state=2
step()
assert(status==0 and texts[key]=="new binding")
checkKeyRestored()
state=1
texts[key]=left
-- The same positioning works even with no Slate measurement available.
keyText.GetDesiredSize,keyText.ForceLayoutPrepass=nil,nil
step()
assert(texts[key]==chord and keyText.RenderTransform.Translation.X==27 and title.RenderTransform.Translation.X==44)
enabled=false
step()
checkKeyRestored()
enabled=true
step()
assert(texts[key]==chord)
checkKeyFit()
keyText.RenderTransform.Translation.Y=5
title.RenderTransform.Translation.X=17
vm.ControllerMap[71]=nil
ui.top=72
step()
assert(reserved==0)
assert(keyText.RenderTransform.Translation.X==3 and keyText.RenderTransform.Translation.Y==5)
assert(title.RenderTransform.Translation.X==17)
print("D-pad navigation, native commands, bindings, visible shortcuts, controller handoff and rollback passed")
