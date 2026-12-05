"""Minimal Unity/Endfield facade for framework ownership and input tests."""
FIXTURE=r'''
function typeof(v) return v end
function IsNull(v) return v==nil or v.destroyed end
local function event() return {AddListener=function(self,fn) self.fn=fn end,RemoveAllListeners=function(self)self.fn=nil end} end
math.atan2=math.atan2 or function(y,x)return math.atan(y,x)end
string.Type={Filled=3,Sliced=1};string.FillMethod={Radial360=4}
sounds={};AudioAdapter={PostEvent=function(event)table.insert(sounds,event)end}
objects={};callbacks={};binding={};cursor=false;camera=true;esc=false
local function obj(name)
 local o={name=name,activeSelf=true,activeInHierarchy=true,layer=5,components={}}
 local r={anchorMin={x=0,y=0},anchorMax={x=1,y=1},pivot={x=0,y=1},sizeDelta={x=0,y=0},offsetMax={x=0,y=0},anchoredPosition={x=0,y=0},gameObject=o,children={},childCount=0,rect={width=1920,height=1080,xMin=0,xMax=1920,yMin=0,yMax=1080,center={x=960,y=540}}}
 o.transform=r
 function r:SetParent(p) self.parent=p;table.insert(p.children,self);p.childCount=#p.children end
 function r:InverseTransformPoint(v)return v end
 function r:TransformPoint(v)if self.bounds and self.bounds.size then return {x=v.x==self.rect.xMin and self.bounds.min.x or self.bounds.max.x,y=self.bounds.max.y,z=0}end;return v end
 function r:IsChildOf(parent) local current=self;while current do if current==parent then return true end;current=current.parent end;return false end
 function r:GetComponentsInChildren(t) return self.gameObject:GetComponentsInChildren(t) end
 function r:GetComponentInParent(t,includeInactive) assert(includeInactive==true);if self.scroll then return self.scroll end;if self.parent then return self.parent:GetComponentInParent(t,includeInactive) end end
 function o:GetComponentsInChildren(t)
  local result={Length=0}
  local function visit(transform)
   local c=transform.gameObject.components[t]
   if c then result[result.Length]=c;result.Length=result.Length+1 end
   for _,child in ipairs(transform.children)do visit(child)end
  end
  visit(r);return result
 end
 function r:GetChild(i) return self.children[i+1] end
 function o:SetActive(v) self.activeSelf=v;self.activeInHierarchy=v end
 function o:GetComponent(t) return self.components[t] end
 function r:GetComponent(t) return o:GetComponent(t) end
 function o:AddComponent(t)
  local c=t=='Rect' and r or {gameObject=o,transform=r,rectTransform=r,textInfo={characterCount=0},colors={},onClick=event(),onValueChanged=event(),onEndEdit=event(),onSelect=event(),onDeselect=event()}
  function c:GetComponentsInChildren(t)return o:GetComponentsInChildren(t)end
  function c:GetPreferredValues(value,width) local lines=1;for _ in value:gmatch('\n')do lines=lines+1 end;return {y=lines*30}end
  function c:ForceMeshUpdate()end
  function c:ActivateInputField()self.isFocused=true end
  function c:CrossFadeColor(value)self.initialTint=value end
  function c:SetTextWithoutNotify(v)self.text=v end
  self.components[t]=c
  if t=='Button' then
   function c:GetComponent(t) return o:GetComponent(t) end
   function c:GetComponentInChildren(t) for _,ch in ipairs(r.children) do if ch.gameObject.components[t] then return ch.gameObject.components[t] end end end
  end
  return c
 end
 table.insert(objects,o);return o
end
local function vec(x,y,z) return {x=x,y=y,z=z} end
CS={UnityEngine={Canvas={ForceUpdateCanvases=function()layoutResolved=true end},GameObject=obj,RectTransform='Rect',Vector2=vec,Vector2Int=vec,Vector3=vec,Quaternion={Euler=vec,identity={x=0,y=0,z=0,w=1}},RenderMode={ScreenSpaceCamera=1},RectTransformUtility={CalculateRelativeRectTransformBounds=function(_,t)return t.bounds or {center={x=0,y=300},extents={x=40},min={y=260}} end},Color=function(...)return {...}end,CanvasGroup='Group',UI={Graphic='Graphic',Selectable={Transition={ColorTint=1}},Image='Image',RawImage='RawImage',Button='Button',Outline='Outline',GraphicRaycaster='Raycaster',ScrollRect='Scroll',RectMask2D='Mask',Slider='Slider'},Time={unscaledTime=0,unscaledDeltaTime=.016},Object={FindObjectOfType=function()return nil end,Destroy=function(o)o.destroyed=true end}},TMPro={TextMeshProUGUI='Text',TMP_InputField={CharacterValidation={Integer=1,Decimal=2}},TextAlignmentOptions={Center=1,MidlineLeft=2}},Beyond={Input={KeyboardKeyCode={EscapeOnly=27}}}}
local root=obj('HUD');root:AddComponent('Rect')
PanelId={UIDPanel=1,TemporaryEmptyFreezeWorld=2,GeneralAbility=3}
UIManager={m_openedPanels={[1]={view={text={font={},fontSharedMaterial={}}}}}}
function UIManager:IsOpen(id) return self.m_openedPanels[id]~=nil end
function UIManager:Open(id)
 local p=obj('Modal');p:AddComponent('Rect')
 local ctrl={view={panelCanvas={transform=p.transform,planeDistance=100,sortingOrder=20}},ChangePanelCfg=function()end}
 self.m_openedPanels[id]=ctrl;return ctrl
end
function UIManager:Close(id) self.m_openedPanels[id]=nil end
function UIManager:ClearScreen() return 100 end
function UIManager:RecoverScreen(key) assert(key==100);recovered=true end
InputManagerInst={SetCursorShowRequest=function(_,_,v)cursor=v end,GetKeyDown=function()return esc end,ToggleBinding=function(_,id,v)binding[id]=v end}
InputManager={mousePosition={x=0,y=0}}
GameInstance={player={generalAbilitySystem={isRPressed=false}}}
DeviceInfo={usingKeyboard=true}
Notify=function(_,args)camera=args[2]end
MessageConst={TOGGLE_LEVEL_CAMERA_MOVE=1}
LuaUpdate={Add=function(_,_,fn)table.insert(callbacks,fn);return #callbacks end,Remove=function(_,id)callbacks[id]=nil end}
UIUtils={screenPointToUI=function()return {x=mouseX or 0,y=mouseY or 0},true end,isScreenPosInRectTransform=function(_,rect)if rect.sizeDelta and rect.sizeDelta.x==120 then return (mouseX or 0)==300 or (mouseY or 0)==300 end;return overNav==true end}

GEnums={SettingItemType={Toggle=1,Slider=2,Dropdown=3,Button=4}}
UIConst={UI_SPRITE_GAME_SETTING='GameSetting'}
Tables={settingTabTable={}}
for _,key in ipairs({'other','video','account','controller','key_hint'}) do Tables.settingTabTable['gameSetting_'..key]={tabIcon=key} end
PanelId.GameSetting=4
local function nativeButton() local o=obj('NativeButton');local b=o:AddComponent('Button');b.targetGraphic=o:AddComponent('Image');return b end
local function node() local o=obj('NativeNode');return o.transform end
local function state()return {SetState=function(self,v)self.state=v end} end
local function makeControl(kind)
 local root=node();local c={gameObject=root.gameObject,rectTransform=root}
 if kind==1 then
  c.toggle={toggle={isOn=false},transform=node()};c.toggle.transform:SetParent(root)
  function c.toggle:InitCommonToggle(fn,v,_,labels)self.fn=fn;self.toggle.isOn=v;self.labels=labels end
  function c.toggle:SetValue(v)self.toggle.isOn=v end
  function c.toggle:ToggleInteractable(v)self.interactable=v end
 elseif kind==2 then
  c.slider={onValueChanged=event(),value=0,transform=node()};c.slider.transform:SetParent(root)
  function c.slider:ClearComponent()end
  function c.slider:SetValueWithoutNotify(v)self.value=v end
  c.sliderValueText=node().gameObject:AddComponent('Text');c.sliderValueText.rectTransform.parent=root;c.sliderIconNode=node();c.sliderFillArea=node()
 elseif kind==3 then
  c.dropDownListRectTransform=node();c.dropdown={onToggleOptList=event(),transform=node()};c.dropdown.transform:SetParent(root);c.sizeStateCtrl=state()
  function c.dropdown:ClearComponent()end
  function c.dropdown:Init(draw,select)self.draw=draw;self.select=select end
  function c.dropdown:Refresh(count,index,notify)assert(count>0 and index>=0 and index<count and notify==false);self.index=index end
  function c.dropdown:ScrollToSelected()end
 else c.button=nativeButton();c.button.transform:SetParent(root);c.buttonText=node().gameObject:AddComponent('Text');c.buttonIcon=node();c.stateCtrl=state() end
 return c
end
function UIUtils.setSizeDeltaY(r,v)r.sizeDelta={y=v}end
function UIUtils.initLuaCustomConfig()end
function UIUtils.setTabIcons(tab,path,name)tab.nativeIcon=name end
function UIUtils.genCellCache(template)
 local cache={cells={}}
 function cache:ClearAll()self.cells={};self.count=0 end
 function cache:Refresh(count,fn)
  self.count=count
  for i=1,count do
   local cell=self.cells[i]
   if not cell then
    if template.isTab then
     cell={toggle={onValueChanged=event()},redDot=node(),selectedIcon={},defaultIcon={}}
    else
     cell={rectTransform=node(),view={itemText=node().gameObject:AddComponent('Text'),controlNode=node()}}
     cell.rectTransform.anchoredPosition={x=0,y=0};cell.view.controlNode:SetParent(cell.rectTransform);cell.view.itemText.transform:SetParent(cell.rectTransform)
     function cell:InitGameSettingItemCell(data,configs)
      self.itemData=data;self.itemControl=makeControl(data.settingItemType);self.itemControl.rectTransform:SetParent(self.view.controlNode);configs[data.settingItemType].initializer(self)
     end
    end
    self.cells[i]=cell
   end
   fn(cell,i)
  end
 end
 return cache
end
CSUtils={CreateObject=function(_,parent)
 local o=obj('NativeSettings');o.transform:SetParent(parent)
 o.components.Canvas={enabled=false,planeDistance=1000,sortingOrder=0};o.components.GraphicRaycaster={enabled=false}
 o.transform.anchoredPosition3D={x=0,y=0,z=1000}
 o.components.LuaPanel={animationWrapper={PlayInAnimation=function(self)self.entered=true end,PlayOutAnimation=function(_,fn)fn()end}}
 return o
end}
function UIManager:_LoadPanelAsset(id)assert(id==4);return 'NativeSettingsPrefab'end
Utils={wrapLuaNode=function()return makeControl(4)end,bindLuaRef=function(o)
 local v={transform=o.transform,btnClose=nativeButton(),resetBtn=nativeButton(),saveBtn=nativeButton(),bottomNodeStateCtrl=state(),tabTitleTxt={},viewContent=node(),tabs={tabCell={isTab=true}},config={SETTING_ITEM_VERTICAL_SPACE=-24,SETTING_ITEM_TITLE_PADDING_TOP=12}}
 for _,key in ipairs({'deviceNode','loadNode','mobileNotchPaddingNode','bottomNode'}) do v[key]=node() end
 local animated=node();animated.gameObject.name='Animated Settings';animated:SetParent(o.transform)
 local viewport=node();viewport:SetParent(animated);viewport.sizeDelta={x=0,y=900};viewport.offsetMax={x=-40,y=-110};viewport.bounds={min={x=40,y=100},max={x=1840,y=970},size={x=1800,y=870}}
 v.viewContent:SetParent(viewport)
 v.viewContent.scroll={viewport=viewport,verticalNormalizedPosition=.4,StopMovement=function(self)self.stopped=true end}
 v.settingItemCell={transform=node(),view={titleNode={rect={height=30}}}}
 v.settingItemCell.transform.rect={width=0,height=110};v.settingItemCell.transform.anchorMax={x=1,y=1}
 v.settingItemCell.transform.sizeDelta={x=-120,y=110}
 v.settingItemCell.transform.gameObject:AddComponent('Image').sprite={name='native_row_surface',rect={width=256,height=64}}
 v.resetBtn.transform:SetParent(v.bottomNode)
 v.footerDescription=node().gameObject:AddComponent('Text');v.footerDescription.text='Reset All Performance & Graphics Settings';v.footerDescription.transform:SetParent(v.bottomNode)
 v.resetIcon=node().gameObject:AddComponent('Image');v.resetIcon.sprite={name='icon_settings_reset'};v.resetIcon.transform:SetParent(v.resetBtn.transform)
 v.settingItemControls={toggleSetting=node(),sliderSetting=node(),dropDownSetting=node(),buttonSetting=node()}
 return v
end}

HL={GetType=function(object)return getmetatable(object).__index end}
package.preload.HyperLua=function()return {
 GetMethodInfo=function(class,name)return {}end,
 HotReplaceMethod=function(class,name,_,fn) if rejectHook==name then return false end;class[name]=fn;return true end,
}end
function makeWheel(count)
 local o=obj('Wheel');o:AddComponent('Rect')
 local animated=obj('Animated List');animated:AddComponent('Rect')
 local cells={}
 for i=1,count or 1 do
 local cell=obj('Native Tool')
 local native={gameObject=cell,button={enabled=true},uiStateCtrl={SetState=function(self,v)self.state=v end},animationWrapper={PlayWithTween=function(self,v)self.animation=v end},ability={view={normalNodeCanvasGroup={alpha=.3},lockedNode={gameObject=obj('Locked')},icon={transform={},sprite='original',color={}}}},shadowAbility={view={normalNodeCanvasGroup={alpha=.3},lockedNode={gameObject=obj('ShadowLocked')},icon={transform={},sprite='shadow',color={}}}}}
 for _,widget in ipairs({native.ability,native.shadowAbility}) do
  widget.view.gameObject=obj('Widget');widget.view.gameObject:SetActive(false)
  widget.view.config={NORMAL_COLOR='white'};widget.view.normalNodeCanvasGroup.color='white'
  widget.view.normalNode={gameObject=obj('Normal'),ClearTween=function(self)self.cleared=true end,
   SampleClipAtPercent=function(self,clip,percent)self.clip=clip;self.percent=percent end}
  widget.view.normalNode.gameObject:SetActive(false)
 end
 native.rotateNodeAnimationWrapper={ClearTween=function(self)self.cleared=true end,
  SampleClipAtPercent=function(self,clip,percent)self.clip=clip;self.percent=percent end}
 native.waterFillingNode={gameObject=obj('Water Filling')};native.waterFillingNode.gameObject:SetActive(false)
 native.transform=cell.transform;cell.transform:SetParent(animated.transform)
 native.ability.view.icon.transform.bounds={center={x=math.sin((i-1)*math.pi/2)*300,y=math.cos((i-1)*math.pi/2)*300}}
 cells[i]=native
 end
 local native=cells[1];local cell=native.gameObject
 local selector=obj('SelectorAnim');selector:AddComponent('Rect')
 local middle=obj('MiddleAnim');middle:AddComponent('Rect')
 local w={startPress=true,m_canReleaseCloseSelector=true,m_isSelectorShown=true,m_selectorClickBinding=42,view={middleAnim={transform=middle.transform,gameObject=middle,GetComponentsInChildren=function()return {Length=0}end},config={CELL_INTERVAL_ANGLE=45},selectorAnim={transform=selector.transform,gameObject=selector,GetComponentsInChildren=function()return ringImages or {Length=0}end},mainRect={},middleStateCtrl={SetState=function(self,v)self.state=v end},hoverAbilityNameTxt={transform={}},panelCanvas={transform=o.transform}},m_abilityCells={GetCount=function()return #cells end,Get=function(_,i)return cells[i] end}}
 function w:_UpdateTempAbilityState()self.tempRestored=true end
 function w:_UpdatePCAngle()self.m_pcSelectValid=true end
 function w:_UpdatePCSelectItemState()self.m_pcHoverIndex=1;self.m_hoverSelectorType=12 end
 function w:_RefreshCellHoverState()self.m_hoverSelectorType=-1 end
 function w:_RemovePCTick()self.pcSuspended=true end
 function w:_RemoveControllerTick()self.controllerSuspended=true end
 function w:_InitPCTick()self.pcSuspended=false end
 function w:_InitControllerTick()self.controllerSuspended=false end
 function w:_RefreshMidHoverInfo() self.view.middleStateCtrl:SetState('InitialState') end
 function w:_RefreshWheelShownState(v) self.m_isSelectorShown=v;selector:SetActive(v) end
 function w:_UpdateSelectorCellInfo(cell,index)
  if self.nativeSprites and self.nativeSprites[index] then
   for _,widget in ipairs({cell.ability,cell.shadowAbility}) do
    widget.view.icon.sprite=self.nativeSprites[index];widget.view.gameObject:SetActive(true)
    widget.view.normalNodeCanvasGroup.color=self.nativeTint or 'white'
   end
   cell.button.enabled=true
  end
 end
 function w:_InitSelectorCells()
  self.selectorRefreshes=(self.selectorRefreshes or 0)+1
  for i=1,#cells do self:_UpdateSelectorCellInfo(cells[i],i) end
  self:_UpdateTempAbilityState(false)
 end
 function w:_InitDecoCells()self.decoRefreshes=(self.decoRefreshes or 0)+1 end
 function w:_TempAbilityAnim(shown)self.tempAnimationShown=shown end
 function w:_RefreshGasAndWaterTipShownState()
  self.hudWaterTip=self.nearWater==true
  for _,cell in ipairs(cells) do cell.waterFillingNode.gameObject:SetActive(self.nearWater==true) end
 end
 local class={}
 for _,name in ipairs({'_InitSelectorCells','_InitDecoCells','_UpdateSelectorCellInfo','_UpdateTempAbilityState',
  '_TempAbilityAnim','_RefreshCellHoverState','_RefreshMidHoverInfo','_RefreshGasAndWaterTipShownState'}) do class[name]=w[name];w[name]=nil end
 setmetatable(w,{__index=class})
 UIManager.m_openedPanels[3]=w;return w,cell
end
'''
