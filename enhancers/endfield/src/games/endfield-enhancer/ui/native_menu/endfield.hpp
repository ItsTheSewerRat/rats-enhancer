#pragma once
#include <string>
#include "./unity.hpp"
namespace renodx::mods::native_menu::endfield {
inline const std::string kScript = std::string(unity::kScript) + R"lua(

local U=CS.UnityEngine
RenoDXEndfieldMenu=RenoDXEndfieldMenu or {}
function RenoDXEndfieldMenu.Create(config)
 assert(type(config.id)=='string' and config.id~='' and type(config.title)=='string','Menu id and title are required')
 assert(type(config.pages)=='table' and #config.pages>0,'Menu pages are required')
 local ids={}
 for _,page in ipairs(config.pages) do assert(type(page.id)=='string' and page.id~='' and not page.id:find('[\r\n]') and not ids[page.id],'Duplicate/empty page id');ids[page.id]=true end
 local existing=rawget(_G,config.id);if existing then return existing end
 local s={buttons={},updated=U.Time.unscaledTime,rows={},queue={},page=config.pages[1].id,open=false,token=0,textures={},offset=0,inputs={},actions={}}
local function decode(v) return (v:gsub('%x%x',function(p) return string.char(tonumber(p,16)) end)) end
s.editSequence=0;s.pendingEdits={}
local function emit(id,value)
 s.editSequence=s.editSequence+1
 s.pendingEdits[id]={sequence=s.editSequence,value=value}
 -- The game's Lua locale may format decimals with commas; the wire protocol is invariant.
 local wireValue=type(value)=='number' and string.format('%.17g',value):gsub(',','.') or tostring(value)
 table.insert(s.queue,string.format('%d',s.editSequence)..' '..id..' '..wireValue)
end
local function sliderValue(row,value)
 return math.max(row.min,math.min(row.max,math.floor(value/row.step+.5)*row.step))
end
local ui=RenoDXUnityUI.Create(s)
local rect,image,text,button=ui.rect,ui.image,ui.text,ui.button
-- Reuse the native settings-row surface sprite without its layout controllers.
local function menuSurface(parent,x,y,w,h,color)
 local o,r,img=image(parent,x,y,w,h,color)
 if s.panelSprite then img.sprite=s.panelSprite;img.type=U.UI.Image.Type.Sliced end
 return o,r,img
end
-- A fixed-size selectable surface shares its visual and pointer bounds.
local function menuButton(parent,x,y,w,h,action)
 local o,r,img=menuSurface(parent,x,y,w,h,U.Color(1,1,1,1));o:SetActive(false);img.raycastTarget=true
 local b=o:AddComponent(typeof(U.UI.Button));b.targetGraphic=img
 b.transition=U.UI.Selectable.Transition.ColorTint
 local colors=b.colors
 colors.normalColor=U.Color(.78,.78,.78,.96);colors.highlightedColor=U.Color(.96,.96,.96,1)
 colors.pressedColor=U.Color(1,.95,.45,1);colors.selectedColor=colors.normalColor
 colors.disabledColor=U.Color(.12,.13,.15,.55);colors.colorMultiplier=1;colors.fadeDuration=0;b.colors=colors
 b.onClick:AddListener(action)
 o:SetActive(true);img:CrossFadeColor(colors.normalColor,0,true,true)
 return b
end
-- Editable fields share one text/viewport setup for search and numeric values.
local function inputField(parent,x,y,w,h,value,commit,inset)
 inset=inset or 8
 local o,r,img=menuSurface(parent,x,y,w,h,U.Color(.80,.80,.80,.9));o:SetActive(false);img.raycastTarget=true
 local _,viewport=rect('Input Text Viewport',r,inset,0,w-inset-8,h)
 viewport.gameObject:AddComponent(typeof(U.UI.RectMask2D))
 local label=text(viewport,0,0,w-inset-8,h,value,20,U.Color(.93,.93,.93,1))
 label.raycastTarget=false
 local probe=text(viewport,0,0,w-inset-8,h,'0',20,U.Color(1,1,1,0))
 probe.alignment=CS.TMPro.TextAlignmentOptions.MidlineLeft
 local field=o:AddComponent(typeof(CS.TMPro.TMP_InputField))
 label.alignment=CS.TMPro.TextAlignmentOptions.MidlineLeft
 field.textComponent=label;field.textViewport=viewport;field.targetGraphic=img;field.text=value
 field.customCaretColor=true;field.caretColor=U.Color(1,.95,.2,1);field.caretWidth=0;field.caretBlinkRate=0
 local outline=o:AddComponent(typeof(U.UI.Outline));outline.effectColor=U.Color(1,.95,.2,1);outline.effectDistance=U.Vector2(1,-1);outline.enabled=false
 field.onSelect:AddListener(function()outline.enabled=true;field:ActivateInputField() end)
 field.onDeselect:AddListener(function()outline.enabled=false end)
 field.onEndEdit:AddListener(commit)
 local caret,caretRect= image(label.rectTransform,0,0,2,24,U.Color(1,.95,.2,1))
 caret:SetActive(false)
 table.insert(s.inputs,{field=field,label=label,probe=probe,caret=caret,rect=caretRect,height=h,lastPosition=-1,blink=0})
 o:SetActive(true)
 return field
end
local function logo(parent,x,y,w,h,index)
 if not s.textures[index] then return end
 local o,r=rect('RenoDX Logo',parent,x,y,w,h)
 local texture=s.textures[index];local scale=math.min(w/texture.width,h/texture.height)
 r.sizeDelta=U.Vector2(texture.width*scale,texture.height*scale)
 local raw=o:AddComponent(typeof(U.UI.RawImage));raw.texture=texture;raw.raycastTarget=false
end
s.close=function()
 local owned=s.open or s.host~=nil
 s.open=false
 if s.closePopup then s.closePopup() end
 if s.root and not IsNull(s.root) then U.Object.Destroy(s.root) end
 s.root=nil;s.controls=nil;s.customRows=nil;s.textGroups=nil;s.nativeView=nil;s.itemCells=nil;s.tabCells=nil;s.menuAnimation=nil
 if s.host and UIManager.m_openedPanels[PanelId.TemporaryEmptyFreezeWorld]==s.host then
  UIManager:Close(PanelId.TemporaryEmptyFreezeWorld)
 end
 s.host=nil
 if s.clearKey and s.clearKey>=0 then UIManager:RecoverScreen(s.clearKey) end;s.clearKey=nil
 if owned then
  InputManagerInst:SetCursorShowRequest(config.id,false)
  Notify(MessageConst.TOGGLE_LEVEL_CAMERA_MOVE,{config.id,true})
 end
end
-- Use the game's settings prefab without constructing GameSettingCtrl. This
-- retains its authored layout/assets while never wiring native-setting setters.
s.render=function(force)
 if not s.open or not s.nativeView then return end
 local view=s.nativeView
 local rows={};local signature=s.page
 if s.beforeRender then s.beforeRender() end
 for _,row in ipairs(s.rows) do if row.page==s.page and not row.auxiliary then
  table.insert(rows,row);signature=signature..row.id..row.kind..row.section..row.label..tostring(row.min)..tostring(row.max)..table.concat(row.options or {},'|')..(row.kind=='text' and row.display or '')
 end end
 if force or s.signature~=signature then
  s.syncing=true
  local resetScroll=s.renderedPage~=s.page or s.renderedSearch~=(s.searchText or '')
  s.renderedPage=s.page;s.renderedSearch=s.searchText or ''
  if s.closePopup then s.closePopup() end
  s.signature=signature;s.controls={};s.itemCells:ClearAll()
  for _,object in ipairs(s.customRows or {}) do object:SetActive(false);U.Object.Destroy(object) end
  s.customRows={};s.textGroups={}
  local entries={};local nativeRows={}
  for _,row in ipairs(rows) do
   local last=entries[#entries]
   if row.kind=='text' and last and last.kind=='text' then table.insert(last.rows,row)
   else
    local entry={kind=row.kind,rows={row}};table.insert(entries,entry)
    if row.kind~='text' and row.kind~='section' then table.insert(nativeRows,entry) end
   end
  end
  s.itemCells:Refresh(#nativeRows,function(cell,index)
   local entry=nativeRows[index];local row=entry.rows[1];entry.cell=cell
   local kind=row.kind=='toggle' and GEnums.SettingItemType.Toggle or row.kind=='number' and GEnums.SettingItemType.Slider or row.kind=='choice' and GEnums.SettingItemType.Dropdown or GEnums.SettingItemType.Button
   cell:InitGameSettingItemCell({settingId=row.id,settingText=row.label,settingGroupTitle='',settingItemType=kind,settingRedDot='',renodxRow=row},s.controlConfigs)
  end)
  local height=16
  for index,entry in ipairs(entries) do
   local row=entry.rows[1];local cellHeight=s.cellHeight-s.titleHeight
   if entry.cell then
    UIUtils.setSizeDeltaY(entry.cell.rectTransform,cellHeight)
    height=height+cellHeight
    entry.cell.rectTransform.anchoredPosition=U.Vector2(entry.cell.rectTransform.anchoredPosition.x,-height)
   else
    local object,r=menuSurface(view.viewContent,0,height,s.rowWidth-96,64,U.Color(.70,.70,.70,.9))
    table.insert(s.customRows,object)
    r.anchorMin=U.Vector2(s.rowAnchorMin,1);r.anchorMax=U.Vector2(s.rowAnchorMax,1);r.pivot=U.Vector2(s.rowPivot,1)
    r.sizeDelta=U.Vector2(s.rowSizeX-96,64);r.anchoredPosition=U.Vector2(s.rowX+12-96*s.rowPivot,-height)
    if entry.kind=='section' then
     cellHeight=64
     local c={row=row};s.controls[row.id]=c
     c.header=menuButton(r,0,0,s.rowWidth-96,cellHeight,function()
      emit('@section',c.row.id:sub(9)..' '..(c.row.value==0 and '1' or '0'))
     end)
     c.section=text(c.header.transform,44,0,s.rowWidth-184,cellHeight,'',26,U.Color(1,.95,.2,1))
     c.section.alignment=CS.TMPro.TextAlignmentOptions.MidlineLeft;c.section.enableWordWrapping=false
    else
     local group={rows=entry.rows,rect=r};table.insert(s.textGroups,group)
     local y=20;local column=math.floor((s.rowWidth-184)*.40)
     for line,info in ipairs(entry.rows) do
      local hasValue=info.display~=''
      local label=text(r,44,y,hasValue and column-24 or s.rowWidth-184,40,info.label,24,U.Color(.82,.84,.86,1))
      label.enableWordWrapping=true
      local lineHeight=math.max(40,label:GetPreferredValues(info.label,hasValue and column-24 or s.rowWidth-184,100000).y+10)
      local valueText=nil
      if hasValue then
       valueText=text(r,44+column,y,s.rowWidth-184-column,40,info.display,24,U.Color(.97,.97,.97,1))
       valueText.enableWordWrapping=true
       lineHeight=math.max(lineHeight,valueText:GetPreferredValues(info.display,s.rowWidth-184-column,100000).y+10)
       UIUtils.setSizeDeltaY(valueText.rectTransform,lineHeight)
      end
      UIUtils.setSizeDeltaY(label.rectTransform,lineHeight)
      if line<#entry.rows then image(r,44,y+lineHeight-3,s.rowWidth-184,1,U.Color(1,1,1,.10)) end
      s.controls[info.id]={row=info,info=label,valueText=valueText,group=group}
      y=y+lineHeight
     end
     cellHeight=y+20
    end
    UIUtils.setSizeDeltaY(r,cellHeight);height=height+cellHeight
   end
   local nextEntry=entries[index+1]
   height=height+(entry.cell and nextEntry and nextEntry.cell and view.config.SETTING_ITEM_VERTICAL_SPACE or 16)
  end
  U.Canvas.ForceUpdateCanvases()
  for _,c in pairs(s.controls) do
   if c.widget then
    local rowRect=c.cell.rectTransform;local widget=c.widget
    local center=rowRect:InverseTransformPoint(widget:TransformPoint(U.Vector3(widget.rect.center.x,widget.rect.center.y,0)))
    local right=widget.parent:InverseTransformPoint(rowRect:TransformPoint(U.Vector3(rowRect.rect.xMax-156,center.y,0)))
    local current=widget.parent:InverseTransformPoint(widget:TransformPoint(U.Vector3(widget.rect.xMax,widget.rect.center.y,0)))
    widget.anchoredPosition=U.Vector2(widget.anchoredPosition.x+right.x-current.x,widget.anchoredPosition.y)
    if c.input then
     c.input.transform.anchoredPosition=U.Vector2(-156,center.y-rowRect.rect.center.y)
     local endPoint=widget.parent:InverseTransformPoint(rowRect:TransformPoint(U.Vector3(rowRect.rect.xMax-282,center.y,0)))
     widget.offsetMax=U.Vector2(widget.offsetMax.x+endPoint.x-right.x,widget.offsetMax.y)
    end
    if c.reset then c.reset.transform.anchoredPosition=U.Vector2(-96,center.y-rowRect.rect.center.y) end
   end
  end
  UIUtils.setSizeDeltaY(view.viewContent,height+16)
  if resetScroll and s.scroll then s.scroll:StopMovement();s.scroll.verticalNormalizedPosition=1 end
 end
 s.syncing=true
 for _,row in ipairs(rows) do
  local c=s.controls[row.id]
  if c then
   c.row=row
   if c.reset then c.reset.interactable=row.enabled end
   if c.toggle then
    if c.toggle.toggle.isOn~=(row.value~=0) then c.toggle:SetValue(row.value~=0,true) end
    c.toggle:ToggleInteractable(row.enabled)
   elseif c.slider then
    if c.slider.value~=row.value then c.slider:SetValueWithoutNotify(row.value,false) end
    c.slider.interactable=row.enabled
    if not c.input.isFocused then c.input:SetTextWithoutNotify(row.display) end
    c.input.interactable=row.enabled
   elseif c.dropdown then
    if c.lastValue~=row.value then c.dropdown:Refresh(#row.options,row.value,false);c.lastValue=row.value end
   elseif c.info then
    c.info.text=row.label;if c.valueText then c.valueText.text=row.display end
   elseif c.section then
    c.section.text=(row.value~=0 and 'v  ' or '>  ')..row.label
   elseif c.button then
    c.label.text=row.kind=='action' and 'Open' or row.display
    c.button.interactable=row.enabled
   end
  end
 end
 if s.afterRender then s.afterRender() end
 s.syncing=false
end
s.goBack=function()
 if s.closePopup and s.closePopup() then return end
 for _,c in pairs(s.controls or {}) do
  if c.dropdown and c.dropdown.isListActive then c.dropdown:ToggleOptions(false);return end
 end
 for _,input in ipairs(s.inputs) do
  if not IsNull(input.field) and input.field.isFocused then input.field:DeactivateInputField();return end
 end
 s.requestClose()
end
s.requestClose=function()
 if s.closing then return end
 s.closing=U.Time.unscaledTime
 if s.menuAnimation then s.menuAnimation:PlayOutAnimation(function() s.close() end) else s.close() end
end
s.show=function()
 if s.open then s.requestClose();return end
 local uid=UIManager.m_openedPanels[PanelId.UIDPanel]
 if not uid or IsNull(uid.view.text) or UIManager:IsOpen(PanelId.TemporaryEmptyFreezeWorld) then return end
 s.font=uid.view.text.font;s.material=uid.view.text.fontSharedMaterial
 s.host=UIManager:Open(PanelId.TemporaryEmptyFreezeWorld)
 if not s.host then return end
 s.host:ChangePanelCfg('blockKeyboardEvent',true)
 s.clearKey=UIManager:ClearScreen({PanelId.TemporaryEmptyFreezeWorld})
 InputManagerInst:SetCursorShowRequest(config.id,true)
 Notify(MessageConst.TOGGLE_LEVEL_CAMERA_MOVE,{config.id,false})
 local asset=UIManager:_LoadPanelAsset(PanelId.GameSetting)
 local o=CSUtils.CreateObject(asset,s.host.view.panelCanvas.transform);s.root=o
 o:SetActive(false)
 local view=Utils.bindLuaRef(o);UIUtils.initLuaCustomConfig(view);s.nativeView=view
 -- Only the owned host participates in panel/canvas/input registration.
 for _,componentName in ipairs({'CanvasScaler','LuaPanel','InputBindingGroupMonoTarget'}) do
  local component=o:GetComponent(componentName);if component then component.enabled=false end
 end
 local r=o.transform;r.anchorMin=U.Vector2(0,0);r.anchorMax=U.Vector2(1,1);r.offsetMin=U.Vector2(0,0);r.offsetMax=U.Vector2(0,0);r.localScale=U.Vector3(1,1,1)
 r.anchoredPosition3D=U.Vector3(0,0,0);r.localRotation=U.Quaternion.identity
 local panel=o:GetComponent('LuaPanel');s.menuAnimation=panel and panel.animationWrapper
 if panel then panel.uiCamera=UIManager.uiCamera;panel.panelId=PanelId.TemporaryEmptyFreezeWorld;panel.planeDistance=s.host.view.panelCanvas.planeDistance;panel.inited=true end
 local canvas=o:GetComponent('Canvas')
 if canvas then
  canvas.renderMode=U.RenderMode.ScreenSpaceCamera;canvas.worldCamera=UIManager.uiCamera
  canvas.planeDistance=s.host.view.panelCanvas.planeDistance
  canvas.overrideSorting=true;canvas.sortingOrder=s.host.view.panelCanvas.sortingOrder+1;canvas.enabled=true
  if panel and panel.sortingOrderComps then
   for component in cs_pairs(panel.sortingOrderComps) do component:SetOrder(canvas.sortingOrder) end
  end
 end
 local raycaster=o:GetComponent('GraphicRaycaster');if raycaster then raycaster.enabled=true end
 s.closing=nil;s.opened=U.Time.unscaledTime
 view.btnClose.onClick:RemoveAllListeners();view.btnClose.enabled=false
 local closeHit=button(view.btnClose.transform,0,0,0,0,'',s.requestClose)
 closeHit.transform.anchorMin=U.Vector2(0,0);closeHit.transform.anchorMax=U.Vector2(1,1)
 closeHit.transform.offsetMin=U.Vector2(0,0);closeHit.transform.offsetMax=U.Vector2(0,0)
 s.closeButton=closeHit
 local closeGraphic=view.btnClose.targetGraphic
 if closeGraphic then
  closeHit.targetGraphic=closeGraphic;closeHit.transition=U.UI.Selectable.Transition.ColorTint
  local colors=closeHit.colors;colors.normalColor=U.Color(1,1,1,1);colors.highlightedColor=U.Color(1,.95,.2,1)
  colors.pressedColor=U.Color(.72,.68,.14,1);colors.selectedColor=colors.normalColor;colors.colorMultiplier=1;colors.fadeDuration=.08;closeHit.colors=colors
 end
 s.buttons[#s.buttons].visual=view.btnClose.transform
 for _,node in ipairs({view.deviceNode,view.loadNode,view.mobileNotchPaddingNode,view.bottomNode}) do node.gameObject:SetActive(false) end
 -- Keep the native reset control, with addon-only reset actions.
 view.bottomNode.gameObject:SetActive(true);view.bottomNodeStateCtrl:SetState('Video');view.saveBtn.gameObject:SetActive(false)
 local resetTexts=view.resetBtn:GetComponentsInChildren(typeof(CS.TMPro.TextMeshProUGUI),true)
 for i=0,resetTexts.Length-1 do resetTexts[i].text=i==0 and 'Reset All' or '' end
 view.resetBtn.onClick:RemoveAllListeners();view.resetBtn.onClick:AddListener(function()emit('@reset_all',s.page)end)
 -- The description is a sibling of resetBtn, not one of its label children.
 local footerTexts=view.bottomNode:GetComponentsInChildren(typeof(CS.TMPro.TextMeshProUGUI),true)
 for i=0,footerTexts.Length-1 do
  if not footerTexts[i].transform:IsChildOf(view.resetBtn.transform) then footerTexts[i].gameObject:SetActive(false) end
 end
 -- Resolve layout only after the cloned hierarchy is active. Inactive stretched
 -- templates can report zero width even though their eventual row fills the list.
 o:SetActive(true);U.Canvas.ForceUpdateCanvases()
 local templateRect=view.settingItemCell.transform
 s.cellHeight=templateRect.rect.height;s.titleHeight=view.settingItemCell.view.titleNode.rect.height
 s.rowWidth=view.viewContent.rect.width*(templateRect.anchorMax.x-templateRect.anchorMin.x)+templateRect.sizeDelta.x;s.rowSizeX=templateRect.sizeDelta.x;s.rowX=templateRect.anchoredPosition.x
 s.rowAnchorMin=templateRect.anchorMin.x;s.rowAnchorMax=templateRect.anchorMax.x;s.rowPivot=templateRect.pivot.x
 -- Reserve a fixed toolbar above the native scroll viewport. It is a sibling,
 -- so scrolling, masking and list rebuilds cannot move or cover the search field.
 s.scroll=view.viewContent:GetComponentInParent(typeof(U.UI.ScrollRect),true)
 local viewport=s.scroll.viewport or s.scroll.transform
 local searchParent=r
 local topLeft=searchParent:InverseTransformPoint(viewport:TransformPoint(U.Vector3(viewport.rect.xMin,viewport.rect.yMax,0)))
 local topRight=searchParent:InverseTransformPoint(viewport:TransformPoint(U.Vector3(viewport.rect.xMax,viewport.rect.yMax,0)))
 local _,searchRect=rect('Menu Search',searchParent,topLeft.x-searchParent.rect.xMin+12,searchParent.rect.yMax-topLeft.y+8,topRight.x-topLeft.x-96,56)
 -- The native viewport can be driven by its layout/animation. Own the inner
 -- clipping rect so native refreshes cannot reclaim the toolbar's space.
 local clipObject,clipRect=rect('Menu List Viewport',viewport,0,0,0,0)
 clipRect.anchorMin=U.Vector2(0,0);clipRect.anchorMax=U.Vector2(1,1);clipRect.pivot=U.Vector2(.5,1)
 clipRect.offsetMin=U.Vector2(0,0);clipRect.offsetMax=U.Vector2(0,-88)
 clipObject:AddComponent(typeof(U.UI.RectMask2D)).softness=U.Vector2Int(0,24)
 view.viewContent:SetParent(clipRect,false);s.scroll.viewport=clipRect
 s.searchGroup=searchRect.gameObject:AddComponent(typeof(U.CanvasGroup))
 s.search=inputField(searchRect,0,4,560,48,s.searchText or '',function(value)
  s.searchText=value:gsub('[\r\n]',' ');s.searchDue=nil;emit('@search',s.searchText)
 end,42)
 local _,_,searchIcon=image(s.search.transform,12,13,22,22,U.Color(.93,.93,.93,1));searchIcon.sprite=s.searchSprite;searchIcon.preserveAspect=true
 s.search.placeholder=text(s.search.textViewport,0,0,510,48,'Search this category...',20,U.Color(.75,.77,.80,1))
 s.search.placeholder.alignment=CS.TMPro.TextAlignmentOptions.MidlineLeft
 s.search.onValueChanged:AddListener(function(value)
  s.searchText=value:gsub('[\r\n]',' ');s.searchDue=U.Time.unscaledTime+.2
 end)
 s.itemCells=UIUtils.genCellCache(view.settingItemCell)
 local templates=view.settingItemControls
 local function initControl(cell)
  local row=cell.itemData.renodxRow;local item=cell.itemControl;local c={row=row,cell=cell};s.controls[row.id]=c
  if row.kind=='toggle' then
   c.toggle=item.toggle;c.widget=item.toggle.transform
   local labels=row.options and #row.options==2 and row.options or {'On','Off'}
   if row.options and #row.options==2 then labels={row.options[2],row.options[1]} end
   item.toggle:InitCommonToggle(function(value) if not s.syncing then emit(c.row.id,value and 1 or 0) end end,row.value~=0,true,labels)
  elseif row.kind=='number' then
   c.slider=item.slider;c.widget=item.slider.transform;c.value=item.sliderValueText
   local valueRect=c.value.rectTransform
   c.value.gameObject:SetActive(false)
   c.input=inputField(cell.rectTransform,0,0,110,40,row.display,function(value)
    local number=tonumber(value)
    if not number or number~=number or math.abs(number)==math.huge then c.input:SetTextWithoutNotify(c.row.display);return end
    number=sliderValue(c.row,number)
    c.input:SetTextWithoutNotify(tostring(number));c.slider:SetValueWithoutNotify(number,false)
    if not s.syncing then emit(c.row.id,number) end
   end)
   c.input.characterValidation=row.step==1 and CS.TMPro.TMP_InputField.CharacterValidation.Integer or CS.TMPro.TMP_InputField.CharacterValidation.Decimal
   local inputRect=c.input.transform
   inputRect.anchorMin=U.Vector2(1,.5);inputRect.anchorMax=U.Vector2(1,.5);inputRect.pivot=U.Vector2(1,.5);inputRect.anchoredPosition=U.Vector2(-176,cell.view.controlNode.anchoredPosition.y)
   inputRect.sizeDelta=U.Vector2(110,40)
   item.sliderIconNode.gameObject:SetActive(false);item.sliderFillArea.gameObject:SetActive(true)
   item.slider:ClearComponent();item.slider.wholeNumbers=row.step==1
   item.slider.snapStep=row.step==1;item.slider.stepValue=1
   item.slider.minValue=row.min;item.slider.maxValue=row.max
   item.slider.onValueChanged:AddListener(function(value) if not s.syncing then
    value=sliderValue(c.row,value);c.slider:SetValueWithoutNotify(value,false)
    c.input:SetTextWithoutNotify(string.format('%.6g',value));emit(c.row.id,value)
   end end)
   item.slider:SetValueWithoutNotify(row.value,false)
  elseif row.kind=='choice' then
   c.dropdown=item.dropdown;c.widget=item.dropdown.transform;item.dropdown:ClearComponent();item.sizeStateCtrl:SetState('Normal')
   item.dropdown:Init(function(index,option) option:SetText(c.row.options[index+1]);option:SetState('Normal') end,
    function(index) if not s.syncing and c.row.enabled then emit(c.row.id,index) end end)
   item.dropdown:Refresh(#row.options,row.value,false);c.lastValue=row.value
   item.dropdown.onToggleOptList:AddListener(function(active)
    if active then
     local list=item.rectTransform
     local canvas=list.gameObject:GetComponent(typeof(U.Canvas)) or list.gameObject:AddComponent(typeof(U.Canvas))
     canvas.overrideSorting=true;canvas.sortingOrder=s.root:GetComponent('Canvas').sortingOrder+20
     if not list.gameObject:GetComponent(typeof(U.UI.GraphicRaycaster)) then list.gameObject:AddComponent(typeof(U.UI.GraphicRaycaster)) end
     item.dropdown:ScrollToSelected()
    end
   end)
  else
   c.button=item.button;c.widget=item.button.transform;c.label=item.buttonText;
   if row.kind=='key' then c.widget.sizeDelta=U.Vector2(c.widget.sizeDelta.x-64,c.widget.sizeDelta.y) end
   item.buttonIcon.gameObject:SetActive(false);item.stateCtrl:SetState('NormalState')
   -- All action controls own their hit rectangle; extensions supply behavior.
   local native=c.widget
   local width=row.kind=='key' and 376 or 440
   c.button=menuButton(native.parent,0,0,width,64,function()end)
   table.insert(s.customRows,c.button.gameObject)
   c.widget=c.button.transform
   c.widget.anchorMin=U.Vector2(1,.5);c.widget.anchorMax=U.Vector2(1,.5);c.widget.pivot=U.Vector2(1,.5)
   c.widget.anchoredPosition=native.anchoredPosition
   c.label=text(c.widget,20,0,width-48,64,row.display,24,U.Color(.97,.97,.97,1))
   c.label.alignment=CS.TMPro.TextAlignmentOptions.MidlineLeft
   local arrow=text(c.widget,width-38,0,26,64,s.actions[row.kind] and 'v' or '>',24,U.Color(.97,.97,.97,1));arrow.alignment=CS.TMPro.TextAlignmentOptions.MidlineLeft
   native.gameObject:SetActive(false)
   local canvas=c.button.gameObject:AddComponent(typeof(U.Canvas));canvas.overrideSorting=false
   c.button.gameObject:AddComponent(typeof(U.UI.GraphicRaycaster))
   c.button.onClick:RemoveAllListeners();c.button.onClick:AddListener(function()
    if not c.row.enabled then return end
    if s.actions[c.row.kind] then s.actions[c.row.kind](c);return end
    if c.row.kind=='key' then c.label.text='Press a key...' end
    emit(c.row.id,c.row.kind=='key' and 'capture' or 1)
   end)
  end
  if row.reset then
   -- No native template: its state/layout controllers can restore full width.
   c.reset=menuButton(cell.rectTransform,0,0,44,44,function()emit(c.row.id,'reset')end)
   local rr=c.reset.transform;rr.anchorMin=U.Vector2(1,.5);rr.anchorMax=U.Vector2(1,.5);rr.pivot=U.Vector2(1,.5);rr.anchoredPosition=U.Vector2(-96,cell.view.controlNode.anchoredPosition.y)
   local _,_,icon=image(rr,7,7,30,30,U.Color(1,1,1,1));icon.sprite=s.resetSprite;icon.preserveAspect=true
   local colors=c.reset.colors
   colors.normalColor=U.Color(.68,.68,.68,1);colors.highlightedColor=U.Color(.92,.92,.92,1)
   colors.pressedColor=U.Color(1,1,1,1);colors.selectedColor=colors.normalColor;colors.disabledColor=U.Color(.4,.4,.4,.5);c.reset.colors=colors
   c.reset.interactable=row.enabled

  end
 end
 s.controlConfigs={}
 for _,entry in ipairs({{GEnums.SettingItemType.Toggle,templates.toggleSetting},{GEnums.SettingItemType.Slider,templates.sliderSetting},{GEnums.SettingItemType.Dropdown,templates.dropDownSetting},{GEnums.SettingItemType.Button,templates.buttonSetting}}) do
  s.controlConfigs[entry[1]]={template=entry[2].gameObject,initializer=initControl}
 end
 local pages=config.pages
 s.tabCells=UIUtils.genCellCache(view.tabs.tabCell);s.nav={}
 s.tabCells:Refresh(#pages,function(tab,index)
  local definition=pages[index];local page=definition.id;s.nav[page]=tab
  local data=definition.nativeIcon and Tables.settingTabTable[definition.nativeIcon]
  if data then UIUtils.setTabIcons(tab,UIConst.UI_SPRITE_GAME_SETTING,'icon_settings_'..data.tabIcon)
  else
   local sprite=definition.sprite and definition.sprite(s)
   tab.selectedIcon.sprite=sprite;tab.defaultIcon.sprite=sprite
   tab.selectedIcon.color=U.Color(.12,.12,.12,1);tab.defaultIcon.color=U.Color(.85,.85,.85,1)
  end
  tab.redDot.gameObject:SetActive(false);tab.toggle.onValueChanged:RemoveAllListeners();tab.toggle.checkIsValueValid=nil
  tab.toggle.isOn=page==s.page
  tab.toggle.onValueChanged:AddListener(function(on)
   if on then s.page=page;view.tabTitleTxt.text=config.title..' / '..page;emit('@page',page);s.render(true) end
  end)
 end)
 view.tabTitleTxt.text=config.title..' / '..s.page
 if config.logo then logo(r,64,r.rect.height-126,300,110,config.logo) end

 s.open=true;o:SetActive(true);s.render(true)
 if s.menuAnimation then s.menuAnimation:PlayInAnimation() end
end
if config.install then config.install(s,{rect=rect,image=image,text=text,button=button,menuSurface=menuSurface,menuButton=menuButton,emit=emit}) end
s.tick=LuaUpdate:Add('Tick',function()
 local ok,err=pcall(function()
  if U.Time.unscaledTime-s.updated>3 then if not s.paused then s.paused=true;s.close();if s.onSuspend then s.onSuspend() end end;return end
  for i=#s.inputs,1,-1 do
   local input=s.inputs[i]
   if IsNull(input.field) then table.remove(s.inputs,i)
   elseif input.field.isFocused then
    input.label:ForceMeshUpdate()
    local info=input.label.textInfo;local position=input.field.caretPosition or 0
    local x=0;local top=-(input.height-24)/2;local bottom=top-24
    if input.field.text=='' or info.characterCount==0 then
     input.probe:ForceMeshUpdate();info=input.probe.textInfo;position=0
    end
    if info.characterCount>0 then
     local character=info.characterInfo[math.max(0,math.min(position-1,info.characterCount-1))]
     x=position==0 and character.origin or character.xAdvance;top=character.ascender;bottom=character.descender
    end
    if position~=input.lastPosition then input.lastPosition=position;input.blink=U.Time.unscaledTime end
    input.rect.anchoredPosition=U.Vector2(x,top);input.rect.sizeDelta=U.Vector2(2,math.max(16,top-bottom))
    input.caret:SetActive((U.Time.unscaledTime-input.blink)%1.1<.55)
   else input.caret:SetActive(false) end
  end
  ui.update()
  if s.open then
   if s.searchGroup then s.searchGroup.alpha=s.closing and math.max(0,1-(U.Time.unscaledTime-s.closing)/.18) or math.min(1,(U.Time.unscaledTime-s.opened)/.18) end
   if s.searchDue and U.Time.unscaledTime>=s.searchDue then s.searchDue=nil;emit('@search',s.searchText) end
   if not s.host or UIManager.m_openedPanels[PanelId.TemporaryEmptyFreezeWorld]~=s.host or IsNull(s.root) then s.close();return end
   if s.closing and U.Time.unscaledTime-s.closing>1 then s.close() end
   if not s.capturing and InputManagerInst:GetKeyDown(CS.Beyond.Input.KeyboardKeyCode.EscapeOnly) then s.goBack() end
  end
  if s.onTick then s.onTick() end
 end)
 if not ok then s.error=tostring(err);pcall(s.close);if s.onSuspend then pcall(s.onSuspend) end end
end)
s.apply=function(spec)
 if s.destroyed then return false end
 s.updated=U.Time.unscaledTime;s.paused=false
 if spec.assets and not s.assetsLoaded then
  for i,asset in ipairs(spec.assets) do
   local t=U.Texture2D(2,2,U.TextureFormat.RGBA32,false)
   U.ImageConversion.LoadImage(t,CS.System.Convert.FromBase64String(asset))
   s.textures[i]=t
  end
  if config.loadAssets then config.loadAssets(s) end
  s.assetsLoaded=true
 end
 if spec.ack then
  for i=#s.queue,1,-1 do if tonumber(s.queue[i]:match('^(%d+) '))<=spec.ack then table.remove(s.queue,i) end end
  for id,pending in pairs(s.pendingEdits) do if pending.sequence<=spec.ack then s.pendingEdits[id]=nil end end
 end
 if spec.rows then
  for _,row in ipairs(spec.rows) do
   row.page=decode(row.page);row.section=decode(row.section);row.label=decode(row.label);row.display=decode(row.display);row.tip=decode(row.tip)
   local pending=s.pendingEdits[row.id]
   if pending and tonumber(pending.value) then row.value=tonumber(pending.value);if row.kind=='number' then row.display=tostring(row.value) end end
   for i,value in ipairs(row.options or {}) do row.options[i]=decode(value) end
  end
  s.rows=spec.rows
 end
 s.capturing=spec.capturing or false
 if spec.toggle and spec.toggle~=s.token then s.token=spec.toggle;s.show() end
 if s.open and spec.rows then s.render(false) end
 if spec.back and spec.back~=(s.backToken or 0) then s.backToken=spec.back;if s.open then s.goBack() end end
 local payload=(s.open and '1' or '0')..'\n'..table.concat(s.queue,'\n')
 local error=s.error or '';s.error=nil
 return true,error,payload
end
s.destroy=function()
 if s.destroyed then return end
 s.destroyed=true
 s.close()
 if s.onSuspend then s.onSuspend() end
 LuaUpdate:Remove(s.tick)
 for _,texture in ipairs(s.textures) do U.Object.Destroy(texture) end
 if config.releaseAssets then config.releaseAssets(s) end
 if rawget(_G,config.id)==s then _G[config.id]=nil end
end
_G[config.id]=s
return s
end
)lua";
}
