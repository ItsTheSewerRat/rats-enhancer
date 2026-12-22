-- SPDX-License-Identifier: MIT
local ticker = {FastTickProxy={}}
function ticker:RegisterLuaCoreTick_FastTick(owner,fn)
  assert(owner==self and not self.fn)
  self.fn=fn
  return 1
end
local world={}
_SP={LuaCoreTicker=ticker,GetWorld=function() return world end}
local function class(id) return {StaticClass=function() return id end} end
local holders=setmetatable({}, {__mode="v"})
local function holder(obj) return tonumber(string.format("%p",obj):gsub("^0[xX]",""),16) end
local layoutStatus=1
local function widget(kind,theme)
  local w={FontTheme=theme,FontLocalizationPolicy=0,DefaultTextStyleOverride={Font={Size=19,TypefaceFontName="Bold",FontObject="original"}}}
  holders[holder(w)]=w
  function w:GetOuter() return world end
  function w:IsA(k) return k==kind end
  function w:RefreshLocalizedResources() self.refreshes=(self.refreshes or 0)+1 end
  function w:GetFont() return self.DefaultTextStyleOverride.Font end
  function w:SetFont(f) self.DefaultTextStyleOverride.Font=f end
  function w:SetDefaultFont() error('must preserve inherited rich text style') end
  return w
end
local normal,serif,number,fixed=widget("text",0),widget("rich",1),widget("text",3),widget("text",0)
fixed.FontLocalizationPolicy=1
local panel,root=widget("panel"),widget("root")
root.WidgetTree={RootWidget=panel}
local children={normal,serif,number,fixed}
function panel:GetChildrenCount() return #children end
function panel:GetChildAt(i) return children[i+1] end
local custom=widget("font")
local walks=0
UE={ESPFontTheme={Default=0,Serif=1,Art=2,Numeric=3},ESPFontLocalizationPolicy={UseLanguageTheme=0,KeepLocalFont=1},
  UTextBlock=class("plain"), USPTextBlock=class("text"),USPRichTextBlock=class("rich"),UPanelWidget=class("panel"),UUserWidget=class("root"),
  UFont=class("font"), UKismetSystemLibrary={IsValid=function(obj) return not obj.dead end},
  EFontCacheType={Runtime=1}, EFontLoadingPolicy={LazyLoad=0}, EFontHinting={Auto=1,AutoLight=2},
  FTypefaceEntry=function() return {Font={}} end,
  NewObject=function()
    local entries={Clear=function(t) t[1]=nil end,Add=function(t,v) t[1]=v end,
      Get=function(t,i) return t[i] end,Length=function(t) return #t end}
    custom.CompositeFont={DefaultTypeface={Fonts=entries}}
    return custom
  end,
  TArray=function() return {Length=function(t) return #t end,Get=function(t,i) return t[i] end} end,
  UWidgetBlueprintLibrary={GetAllWidgetsOfClass=function(context,out,cls,top)
    assert(context==world and cls=="root" and type(top)=="boolean")
    walks=walks+1
    out[1]=root
  end}}
local selection,file,result,revision=0
local native,diagnostic,martianFile,sampled,matched,lighter
local formats,fileHeight={}
local residentRequest,preparing
local fullRequests=0
local function request(count,active,...)
  if count == -7 then
    if residentRequest then return residentRequest(active,...) end
    return
  end
  if count == -6 then
    if not active then return layoutStatus end
    local outer,field,bits=...
    local w=assert(holders[active])
    assert(outer==holder(world) and layoutStatus==1)
    if field==6 or field==7 then
      if w.noWrapSetter then return end
      local value=string.unpack("f",string.pack("I4",bits))
      if field==7 or w.WrapTextAt~=value then
        w.WrapTextAt,w.liveWrap=value,value
      end
    elseif field==4 or field==5 then
      if w.noPixelSetter then return end
      assert(bits>=0 and bits<=2)
      if field==4 and w.PixelSnapping==bits then return 1 end
      w.PixelSnapping,w.paintSnap=bits,bits
      w.snapCalls=(w.snapCalls or 0)+1
    elseif field==0 or field==2 then
      local value=string.unpack("f",string.pack("I4",bits))
      if w.skipEqual and field==0 and w.LineHeightPercentage==value then return 1 end
      w.LineHeightPercentage,w.applied=value,value
    else
      assert(field==1 or field==3)
      if w.skipEqual and field==1 and w.ApplyLineHeightToBottomLine==(bits==1) then return 1 end
      w.ApplyLineHeightToBottomLine,w.bottom=bits==1,bits==1
    end
    return 1
  end
  if count == -5 then diagnostic=string.char(active,...) return end
  if count == -4 then return selection,revision end
  if count then
    result,native,sampled,matched,lighter=count,active,...
    preparing,lighter=(lighter or 0)>>5,(lighter or 0)&31
    return
  end
  -- Publish sends a zero size byte at 100%, even with other edits.
  fullRequests=fullRequests+1
  local packed={}
  for i,bits in pairs(formats) do
    local style=(bits & 255)==100 and bits-100 or bits
    packed[i]=(style==(100<<8) or style==((100<<8) | (100<<24))) and 0 or style
  end
  return selection,file,file,file,file,martianFile or file,revision,
      packed[1],packed[2],packed[3],packed[4],packed[5],fileHeight
end
local script=assert(loadfile("ui/fonts.lua"))
assert(script(request)==1 and script(request)==1)
local function step(value,path,rev)
  selection,file,revision=value,path,rev or (path and 1)
  ticker.fn(ticker,1)
end
step(0)
assert(walks==0)
normal:GetFont().LetterSpacing=-3
UE.EWidgetPixelSnapping={Inherit=0,Disabled=1,SnapToPixel=2}
normal.PixelSnapping,serif.PixelSnapping,number.PixelSnapping=0,1,0
-- UMG exposes the property to Lua but no SetPixelSnapping function.
-- Only the generated setter publishes it to an existing Slate widget.
normal.paintSnap,serif.paintSnap=0,1
step(0x12)
assert(normal.paintSnap==2 and serif.paintSnap==2 and number.PixelSnapping==0 and not number.snapCalls,
    "font swaps at native size missed pixel snapping")
assert(normal.FontTheme==1 and serif.FontTheme==0 and result==2)
assert(normal:GetFont().LetterSpacing==-3)
assert(not fixed.refreshes and not number.refreshes)
do
  local calls=normal.snapCalls
  local before=fullRequests
  for i=1,120 do step(0x12) end
  assert(fullRequests==before,("unchanged scans requested %d full font snapshots"):format(fullRequests-before))
  assert(normal.snapCalls==calls,"reapplied snapping on an idle tick")
end
assert(normal.refreshes==1 and serif.refreshes==1)
step(0x55,"D:/Fonts/Extra.ttf")
assert(normal.paintSnap==2 and serif.PixelSnapping==2)
assert(normal:GetFont().LetterSpacing==-3)
assert(custom.CompositeFont.DefaultTypeface.Fonts[1].Font.FontFilename=="D:/Fonts/Extra.ttf")
assert(custom.CompositeFont.DefaultTypeface.Fonts[1].Font.Hinting==nil)
assert(normal.FontTheme==0 and serif.FontTheme==1 and result==2)
assert(normal:GetFont().FontObject==custom and normal:GetFont().Size==19 and serif.OverrideFontFamily==custom)
step(0x55,"",2)
assert(normal.paintSnap==0 and serif.paintSnap==1,"did not restore native snapping")
assert(result==-2 and normal:GetFont().FontObject=="original" and serif:GetFont().TypefaceFontName=="Bold")
assert(normal.FontLocalizationPolicy==0 and not serif.OverrideFontFamily)
-- No Size override or line-height adjustment is needed for this swap.
-- The native reader can finish after the font was first published.
layoutStatus=0
step(2)
assert(normal.PixelSnapping==2 and normal.paintSnap==0)
layoutStatus=1
ticker.fn(ticker,.01)
assert(normal.paintSnap==2,"missed deferred snapping on a swap without styling")
step(0)
assert(normal.paintSnap==0)
UE.EWidgetPixelSnapping=nil
step(0x50,"D:/Fonts/Display.OTF",3)
assert(result==1 and serif.OverrideFontFamily==custom and serif:GetFont().FontObject=='original' and normal:GetFont().FontObject=="original")
assert(custom.CompositeFont.DefaultTypeface.Fonts[1].Font.FontFilename=="D:/Fonts/Display.OTF")
step(2)
normal.FontTheme=3
step(0)
assert(normal.FontTheme==3 and serif.FontTheme==1)
_SP.UIManager={GetMainWidget=function() return root end}
local plain=widget("plain")
local original={GetName=function() return "SPUIFont_EN_Default" end}
plain:GetFont().FontObject=original
local replacement=widget("font")
local sharedLoads=0
UE.LoadObject=function(path)
  if path:find("/Packs/Common/",1,true) then sharedLoads=sharedLoads+1 return nil end
  assert(path=="/Game/Font/Packs/en/SPUIFont_EN_Serif.SPUIFont_EN_Serif")
  return replacement
end
children[5]=plain
step(2)
assert(plain:GetFont().FontObject==replacement)
step(0)
assert(plain:GetFont().FontObject==original)
-- Language-managed labels can keep their previous font after a theme refresh.
_SP.UIManager.UIManager={FontManager={GetActiveLanguageCode=function() return "en-US" end}}
normal.FontTheme=0
step(2)
assert(normal:GetFont().FontObject==replacement and normal.FontLocalizationPolicy==1)
assert(fixed:GetFont().FontObject=="original" and number:GetFont().FontObject=="original")
step(0)
assert(normal:GetFont().FontObject=="original" and normal.FontLocalizationPolicy==0)
_SP.UIManager.UIManager=nil
normal.FontTheme=3
local art=widget("rich",2)
children[5]=art
normal.FontTheme=0
step(0x4312)
assert(normal.FontTheme==1 and serif.FontTheme==0 and art.FontTheme==2 and number.FontTheme==3)
step(0x3412)
assert(result==4 and art.FontTheme==3 and number.FontTheme==2 and sharedLoads==2)
step(0x3412)
assert(sharedLoads==2)
step(0x5500,"D:/Fonts/Extra.ttf",4)
assert(result==2 and art.OverrideFontFamily==custom and number:GetFont().FontObject==custom)
step(0)
assert(art.FontTheme==2 and number.FontTheme==3 and art:GetFont().FontObject=="original" and number:GetFont().FontObject=="original")
normal.FontTheme=3
local list,entry=widget("list"),widget("rich",1)
function list:GetDisplayedEntryWidgets()
  return {Length=function() return 1 end,Get=function() return entry end}
end
children[5]=list
local before=walks
step(0x10)
assert(entry.FontTheme==0 and walks==before+1)
step(0)
assert(entry.FontTheme==1)
local tile,price=widget("text",0),widget("text",3)
local view=widget("root")
view.WidgetTree={RootWidget=tile}
function view:GetDisplayedEntryWidgets() return {[0]=tile,[4]=price,[8]=entry} end
children[5]=view
local legacy=widget("plain")
legacy:GetFont().FontObject={GetName=function() return "SPUISerif-Regular_Font_New" end}
children[6]=legacy
entry.DefaultTextStyleOverride.Font.LetterSpacing=7
step(0x5555,"D:/Fonts/Qdbettercomicsans.ttf",5)
assert(legacy:GetFont().FontObject==custom)
children[6]=nil
assert(tile:GetFont().FontObject==custom and price:GetFont().FontObject==custom)
assert(entry.OverrideFontFamily==custom and entry:GetFont().LetterSpacing==7 and entry:GetFont().TypefaceFontName=="Bold")
step(0)
assert(not entry.OverrideFontFamily and tile:GetFont().FontObject=="original" and price:GetFont().FontObject=="original")
-- A detached menu, a zero-indexed list and a recycled inventory row
-- must update in the opening callback without waiting for another scan.
local menu,viewList,tileLabel = widget("root"),widget("list"),widget("plain")
tileLabel:GetFont().FontObject={GetName=function() return "Font_19" end}
menu.WidgetTree={RootWidget=viewList}
viewList.BP_OnEntryInitialized={}
local bound=widget("root")
bound.Text_Name=tileLabel
function viewList:GetDisplayedEntryWidgets()
  return setmetatable({[0]=bound},{__index={Length=function() return 1 end,Get=function() return nil end}})
end
local onOpen,onEntry
function _SP.UIManager:RegisterListenOnWidgetOpened(owner,callback)
  onOpen=function() callback(owner,99) end
  return 7
end
function _SP.UIManager:UnRegisterListenOnWidgetOpened(id) assert(id==7) onOpen=nil end
function _SP.UIManager:FindControllerByID(id) assert(id==99) return {WidgetBP=menu} end
_SP.DelegateEntry={}
function _SP.DelegateEntry:RegisterEntryInitializedDelegate(delegate,owner,callback)
  assert(delegate==viewList.BP_OnEntryInitialized)
  onEntry=function(row) callback(owner,33,0,row) end
  return 33
end
function _SP.DelegateEntry:UnRegisterCppDelegate(id) assert(id==33) onEntry=nil end
children[5]=nil
local prompt=widget("rich",0)
prompt.bOverrideDefaultStyle=true
prompt.SetDefaultFont=prompt.SetFont
selection,file,revision=0x5555,"D:/Fonts/Test.ttf",6
function menu:ForceLayoutPrepass() error("leave menu layout to the game") end
function prompt:RefreshTextLayout() self.laidOut=true end
ticker.fn(ticker,0.001)
onOpen()
assert(tileLabel:GetFont().FontObject==custom)
onOpen()
assert(tileLabel:GetFont().FontObject==custom)
onEntry(prompt)
assert(prompt.laidOut and prompt:GetFont().FontObject==custom)
UE.EOverFlowStrategy={None=0,ShrinkOnly=1,WrapOnly=2,ShrinkThenWrap=3,WrapThenShrink=4,TextScroll=5}
UE.ETextWrappingPolicy={DefaultWrapping=0,AllowPerCharacterWrapping=1}
local menuLabels,buttons={},{}
for i,text in ipairs({"Map","Characters","Commissions","Truthfinder's Warrant","Detective Talents","Evidence Board"}) do
  local row,label=widget("root"),widget(i==6 and "rich" or "text",0)
  if i==6 then
    label.bOverrideDefaultStyle=true
    label.SetDefaultFont=label.SetFont
  end
  row.Text_Name=label
  function row:GetClass() return {GetName=function() return "UMG_MainMenu_CoreFuncEntry_Small_C" end} end
  function row:GetCachedGeometry() error("must fit before geometry is available") end
  label.ShrinkWrapWidth,label.OverFlowStrategy=135,4
  label.bOverride_MinSize,label.OverrideMinSize,label.DefaultMinSize=false,10,16
  label.AutoWrapText,label.WrappingPolicy,label.WrapTextAt,label.Justification=false,0,0,1
  function label:SetAutoWrapText(enabled) self.AutoWrapText=enabled end
  function label:GetText() return text end
  function label:GetDesiredSize() error("must not resize individual strings") end
  buttons[i],menuLabels[i]=row,label
  if i<=4 then
    onEntry(row)
    assert(label:GetFont().FontObject==custom)
  end
end
-- Rows that were initialized before the page opened live on the two
-- CoreFuncList controllers, even without a parent panel or geometry.
local columns={Left={{BtnList={[0]=buttons[5]}}},Right={{BtnList={[1]=buttons[6]}}}}
local findController=_SP.UIManager.FindControllerByID
function _SP.UIManager:FindControllerByID() return {WidgetBP=menu,ListBtnList=columns} end
onOpen()
_SP.UIManager.FindControllerByID=findController
for i,label in ipairs(menuLabels) do
  assert(label.WrapTextAt==0 and label.OverFlowStrategy==4 and label.WrappingPolicy==0)
  assert(label:GetFont().FontObject==custom and label:GetFont().Size==19 and not label.AutoWrapText and label.Justification==1)
  assert(not label.bOverride_MinSize and label.OverrideMinSize==10)
  onEntry(buttons[i])
end
ticker.fn(ticker,.01)
assert(prompt:GetFont().FontObject==custom and prompt:GetFont().Size==19)
onEntry(entry)
assert(entry.FontLocalizationPolicy==0 and entry.OverrideFontFamily==custom)
local authored=widget("text",0)
authored.ShrinkWrapWidth,authored.OverFlowStrategy=90,1
authored.OverrideMinSize,authored.bOverride_MinSize=14,true
function authored:SetShrinkWrapWidth() error("leave non-menu layouts alone") end
onEntry(authored)
assert(authored.OverrideMinSize==14 and authored.ShrinkWrapWidth==90 and authored.OverFlowStrategy==1)
-- An already-open Esc menu updates in the same tick as a live change.
function _SP.UIManager:GetUserWidgetByAssetName(name)
  assert(name=="UMG_MainMenu_V2")
  return menu,1,99
end
function _SP.UIManager:FindControllerByID() return {WidgetBP=menu,ListBtnList=columns} end
step(0x5555,"D:/Fonts/Wide.ttf",7)
for i=5,6 do
  local label=menuLabels[i]
  assert(label:GetFont().FontObject==custom and label:GetFont().Size==19)
  assert(not label.AutoWrapText and label.OverFlowStrategy==4 and label.WrapTextAt==0)
end
-- Only some visible entries are currently attached to the controller.
-- A style edit must reach earlier entry callbacks and sparse page keys.
local extra=widget("root")
extra.Text_Name=widget("text",0)
extra.TextBlock_Name=widget("text",0)
columns.Left[3]={BtnList={[0]={WidgetBP=extra}}}
-- HUD prompts keep their authored placement through style changes and reset.
UE.EHorizontalAlignment={HAlign_Center=2,HAlign_Right=3}
local operation=widget("root")
function operation:GetClass() return {GetName=function() return "UMG_Common_Operation_C" end} end
local function slot(alignment)
  return {HorizontalAlignment=alignment,SetHorizontalAlignment=function() error("Font formatting moved a HUD slot") end}
end
for i=1,7 do
  local row=widget("root")
  row.Slot=slot(i==7 and 3 or 2)
  row.Text_Name=widget("text",0)
  function row.Text_Name:GetText() return "Grab" end
  function row:InvalidateLayoutAndVolatility() self.dirty=true end
  operation["UMG_CommonActionEntry_Operation"..i]=row
end
function operation:ForceLayoutPrepass()
  for i=1,7 do
    local row=self["UMG_CommonActionEntry_Operation"..i]
    assert(row.dirty,"operation row left stale")
    row.dirty=false
    row.measured=row.Text_Name:GetFont().Size
  end
  self.passes=(self.passes or 0)+1
end
children[5]=operation
local promptLabel=operation.UMG_CommonActionEntry_Operation1.Text_Name
UE.FFieldNotificationId=function() return {} end
function promptLabel:K2_AddFieldValueChangedDelegate(field,handler)
  if field.FieldName=="Font" then self.fontHandler=handler return end
  assert(field.FieldName=="Text" and not self.handler)
  self.handler=handler
end
function promptLabel:K2_RemoveFieldValueChangedDelegate(field,handler)
  if field.FieldName=="Font" then assert(self.fontHandler==handler) self.fontHandler=nil return end
  assert(field.FieldName=="Text" and self.handler==handler)
  self.handler=nil
end
local jumpLabel=operation.UMG_CommonActionEntry_Operation4.Text_Name
jumpLabel.K2_AddFieldValueChangedDelegate=promptLabel.K2_AddFieldValueChangedDelegate
jumpLabel.K2_RemoveFieldValueChangedDelegate=promptLabel.K2_RemoveFieldValueChangedDelegate
function jumpLabel:GetText() return self.action or "Jump" end
function jumpLabel:ForceLayoutPrepass() self.measured=self:GetFont().Size end
local jumpBox=widget("panel")
function jumpBox:GetChildrenCount() return 1 end
function jumpBox:ForceLayoutPrepass() self.passes=(self.passes or 0)+1 end
function jumpLabel:GetParent() return jumpBox end
-- The second label already has a minimum smaller than the requested size.
menuLabels[2].bOverride_MinSize=true
formats[1]=70 | (100 << 8)
step(0x100000,nil,8)
assert(operation.passes==1 and operation.UMG_CommonActionEntry_Operation7.measured==13.3)
promptLabel:GetFont().Size=19
ticker.fn(ticker,.004)
assert(promptLabel:GetFont().Size==13.3 and operation.passes==1,"single-row repair remeasured unrelated prompts")
ticker.fn(ticker,.004)
assert(operation.passes==1,"unchanged HUD forced a prepass")
promptLabel:GetFont().Size=19
assert(promptLabel.handler,"no action label listener")
promptLabel.handler[2](promptLabel.handler[1],promptLabel)
assert(promptLabel:GetFont().Size==13.3 and operation.passes==1,"prompt update forced an intermediate layout")
-- Text may be briefly empty, then the controller writes Font last.
function promptLabel:GetText() return self.action end
promptLabel.action=""
promptLabel.handler[2](promptLabel.handler[1],promptLabel)
assert(operation.passes==1,"clearing a prompt measured the empty row")
assert(promptLabel:GetFont().Size==13.3,"clearing a prompt restored the stock font")
promptLabel.action="Inspect"
promptLabel.handler[2](promptLabel.handler[1],promptLabel)
promptLabel:GetFont().Size=19
assert(promptLabel.fontHandler,"last font write has no listener")
local originalSetter=promptLabel.SetFont
local writes=0
function promptLabel:SetFont(font)
  writes=writes+1
  originalSetter(self,font)
  self.fontHandler[2](self.fontHandler[1],self)
end
promptLabel.fontHandler[2](promptLabel.fontHandler[1],promptLabel)
promptLabel.SetFont=originalSetter
assert(writes==1 and promptLabel:GetFont().Size==13.3,"font write after text caused a one-frame reset")
-- Jump and landing republish multiple rows. No callback should arrange
-- a partially populated list or measure a keycap alongside a stale label.
do
  local before=jumpBox.passes
  for _,action in ipairs({"","Jump","","Jump"}) do
    promptLabel.action=""
    promptLabel.handler[2]()
    jumpLabel.action=action
    jumpLabel.handler[2]()
    promptLabel.action="Function Wheel"
    promptLabel.handler[2]()
    if action~="" then
      jumpLabel:GetFont().Size=19
      jumpLabel.fontHandler[2]()
      assert(jumpLabel.measured==13.3,"jump font was not ready for native layout")
    end
    ticker.fn(ticker,.004)
    assert(operation.passes==1 and jumpBox.passes==before,"jump forced a partial HUD layout")
  end
end
for i=1,7 do assert(operation["UMG_CommonActionEntry_Operation"..i].Slot.HorizontalAlignment==(i==7 and 3 or 2)) end
for i,label in ipairs(menuLabels) do assert(label:GetFont().Size==13.3,"missed menu entry "..i) end
assert(extra.Text_Name:GetFont().Size==13.3 and extra.TextBlock_Name:GetFont().Size==13.3)
assert(menuLabels[1].DefaultMinSize==16 and menuLabels[1].OverrideMinSize==11.2)
assert(menuLabels[2].bOverride_MinSize and menuLabels[2].OverrideMinSize==7)
-- A delayed game refresh resets some sizes without replacing the face.
menuLabels[2]:GetFont().Size=19
menuLabels[6]:GetFont().Size=19
step(0x100000,nil,8)
for i,label in ipairs(menuLabels) do assert(label:GetFont().Size==13.3,"lost size "..i) end
-- Reopening can deliver the column controller before WidgetBP. Reapply
-- pooled entries synchronously and handle slots populated later that tick.
menuLabels[1]:GetFont().Size=19
menuLabels[5]:GetFont().Size=19
local opening={ListBtnList=columns}
function _SP.UIManager:FindControllerByID() return opening end
onOpen()
assert(menuLabels[1]:GetFont().Size==13.3 and menuLabels[5]:GetFont().Size==13.3)
local late=widget("root")
late.Text_Name=widget("text",0)
columns.Right[0]={BtnList={[1]=late}}
local previousWalks=walks
ticker.fn(ticker,.001)
assert(late.Text_Name:GetFont().Size==13.3 and walks==previousWalks)
local newRow=widget("root")
newRow.Text_Name=widget("text",0)
onEntry(newRow)
assert(newRow.Text_Name:GetFont().Size==13.3)
opening.WidgetBP=menu
formats[1]=120 | (100 << 8)
step(0x105555,"D:/Fonts/Wide.ttf",9)
assert(operation.UMG_CommonActionEntry_Operation1.measured==22.8)
for i,label in ipairs(menuLabels) do
  assert(label:GetFont().Size==22.8 and label:GetFont().FontObject==custom,"missed resized font "..i)
end
formats[1]=nil
_SP.UIManager.GetUserWidgetByAssetName=nil
_SP.UIManager.FindControllerByID=findController
menuLabels[1].WrapTextAt=144
operation.UMG_CommonActionEntry_Operation1.Slot.HorizontalAlignment=1
step(0)
assert(operation.UMG_CommonActionEntry_Operation1.Slot.HorizontalAlignment==1)
assert(operation.UMG_CommonActionEntry_Operation2.Slot.HorizontalAlignment==2)
assert(operation.UMG_CommonActionEntry_Operation7.Slot.HorizontalAlignment==3)
assert(operation.UMG_CommonActionEntry_Operation7.measured==19)
assert(not promptLabel.handler and not promptLabel.fontHandler,"HUD observer survived reset")
do
  local requests,passes=fullRequests,operation.passes
  for i=1,5 do ticker.fn(ticker,1) end
  assert(fullRequests==requests and operation.passes==passes,"disabled fonts repeated discovery or cleanup")
  step(0x100000,nil,10)
  assert(promptLabel.handler and jumpLabel.handler,"HUD observers did not reconnect")
  step(0)
  assert(not promptLabel.handler and not jumpLabel.handler,"HUD observers survived second disable")
end
UE.FFieldNotificationId=nil
children[5]=nil
for i,label in ipairs(menuLabels) do
  assert(label.WrapTextAt==(i==1 and 144 or 0) and label.OverFlowStrategy==4 and label:GetFont().Size==19)
  assert(not label.AutoWrapText and label.WrappingPolicy==0 and label.Justification==1)
end
assert(not onEntry and not onOpen and prompt:GetFont().FontObject=="original")
assert(tileLabel:GetFont().FontObject:GetName()=="Font_19")
_SP.DelegateEntry=nil
-- Model a fixed-width button that caps long labels independently of
-- GetFont().Size. The fitting mode must be in place at font assignment.
do
  local function button(label)
    local row=widget("root")
    function row:GetClass() return {GetName=function() return "UMG_MainMenu_CoreFuncEntry_Small_C" end} end
    row.Text_Name=label
    label.OverFlowStrategy,label.ShrinkWrapWidth=4,135
    label:GetFont().Size=20
    function label:SetRenderScale() error("must set size before drawing") end
    return row
  end
  local short,long=widget("text",0),widget("text",0)
  children[5],children[6]=button(short),button(long)
  for i,label in ipairs({short,long}) do
    label.bWrapFrozen=true
    label.limit=i==1 and 32 or 14
    label.drawn=math.min(20,label.limit)
    function label:ForceLayoutPrepass() end
    function label:GetDesiredSize() return {X=self.drawn*6,Y=self.drawn*1.25} end
    function label:SetShrinkWrapWidth(width)
      if self==long then assert(width==135) end
      self.ShrinkWrapWidth=width
      self.drawn=self.OverFlowStrategy==2 and self:GetFont().Size or math.min(self.limit,self:GetFont().Size)
    end
    function label:SetFont(font)
      self.DefaultTextStyleOverride.Font=font
      if not self.bWrapFrozen then
        self.drawn=self.OverFlowStrategy==2 and font.Size or math.min(self.limit,font.Size)
      end
    end
  end
  local inherited,explicit,late=widget("rich",0),widget("rich",0),widget("rich",0)
  children[7],children[8],children[9]=button(inherited),button(explicit),button(late)
  for _,label in ipairs({inherited,explicit,late}) do
    label.bOverrideFontSize,label.OverrideFontSize=false,9
    label.DefaultTextStyle={Font={Size=30}}
    function label:RefreshTextLayout()
      self.drawn=self.bOverrideFontSize and self.OverrideFontSize or self.DefaultTextStyle.Font.Size
      self.refreshCount=(self.refreshCount or 0)+1
    end
  end
  explicit.bOverrideFontSize,explicit.OverrideFontSize=true,25
  late.DefaultTextStyle.Font.Size=0
  local other=widget("text",0)
  other.OverFlowStrategy=4
  children[10]=other
  diagnostic=nil
  -- The second label fits down to 14. Scale from what was drawn, and
  -- restore the authored cap at 100% even with other sliders active.
  for _,extra in ipairs({100 << 8, (20 << 17) | (50 << 24)}) do
    for edit,percent in ipairs({99,100,101,100,99,101}) do
      formats[1]=percent | extra
      step(0x100000,nil,800+edit)
      assert(short.drawn==percent/5 and long.drawn==14*percent/100,
          ("size %d%% drew %g and %g"):format(percent,short.drawn,long.drawn))
      assert(inherited.drawn==30 and explicit.drawn==25)
      assert((long:GetFont().LetterSpacing or 0)==(extra==(100 << 8) and 0 or -100))
    end
    formats[1]=nil
    step(0)
    assert(long.drawn==14 and short.drawn==20 and long.bWrapFrozen and long.OverFlowStrategy==4)
  end
  formats[1]=120 | (100 << 8)
  step(0x100000,nil,301)
  assert(not diagnostic,diagnostic)
  assert(short.drawn==24 and long.drawn==16.8,"an Esc label was refitted after resizing")
  assert(long.ShrinkWrapWidth==135 and other.OverFlowStrategy==4)
  assert(inherited.drawn==36 and explicit.drawn==30 and not late.bOverrideFontSize)
  assert(inherited:GetFont().Size==20 and not inherited.bOverrideDefaultStyle)
  assert(inherited.DefaultTextStyle.Font.Size==30)
  late.DefaultTextStyle.Font.Size=15
  inherited.bOverrideFontSize=false
  explicit.OverrideFontSize=25
  long.OverFlowStrategy=4
  long:GetFont().Size=20
  step(0x100000,nil,301)
  assert(inherited.drawn==36 and explicit.drawn==30 and late.drawn==18)
  assert(long.OverFlowStrategy==2 and long.drawn==16.8)
  local refreshCount=inherited.refreshCount
  step(0x100000,nil,301)
  assert(inherited.refreshCount==refreshCount and sampled==matched)
  formats[1]=70 | (100 << 8)
  step(0x100000,nil,302)
  assert(short.drawn==14 and long.drawn==9.8)
  assert(inherited.drawn==21 and explicit.drawn==18 and late.drawn==11)
  formats[1]=nil
  step(0)
  assert(short.bWrapFrozen and long.bWrapFrozen and long.OverFlowStrategy==4)
  assert(short:GetFont().Size==20 and long:GetFont().Size==20)
  assert(short.drawn==20 and long.drawn==14,"restored a frozen layout before the original size")
  assert(inherited.drawn==30 and not inherited.bOverrideFontSize and inherited.OverrideFontSize==9)
  assert(explicit.bOverrideFontSize and explicit.OverrideFontSize==25 and late.drawn==15)
  for i=5,10 do children[i]=nil end
end
-- Recalculate glyphs at their new size before the first paint. The
-- width policy can subsequently be reinstalled without replacing Font.
do
  local pixels={Inherit=0,Disabled=1,SnapToPixel=2}
  UE.EWidgetPixelSnapping=pixels
  local label=widget("text",0)
  children[5]=label
  label.PixelSnapping,label.ShrinkWrapWidth,label.OverFlowStrategy=pixels.Inherit,104,1
  label.LineHeightPercentage,label.ApplyLineHeightToBottomLine=1.125,false
  function label:SetRenderScale() error("must scale glyphs before drawing") end
  function label:SetFont(f)
    self.DefaultTextStyleOverride.Font=f
    self.pending=f.Size
  end
  function label:SetShrinkWrapWidth(width)
    self.ShrinkWrapWidth=width
    self.pending=self:GetFont().Size
  end
  function label:ForceLayoutPrepass()
    self.drawn,self.pending=self.pending or self.drawn,nil
    self.snapped=self.PixelSnapping
    self.paintSnap=pixels.Inherit -- the new Slate copy inherits a disabled panel
    if self.resetPolicy then self.PixelSnapping=pixels.Inherit end
    self.applied,self.bottom=1,true
    self.passes=(self.passes or 0)+1
  end
  local function resize(percent)
    formats[1]=percent | (100 << 8)
    step(0x100000,nil,900+percent)
  end
  resize(120)
  assert(label.drawn==22.8 and not label.pending,"size edit skipped the initial prepass")
  assert(label.applied==1.125 and not label.bottom)
  assert(label.snapped==pixels.SnapToPixel,"enlarged glyphs drew off the pixel grid")
  assert(label.paintSnap==pixels.SnapToPixel,"the prepass discarded live snapping")
  local passes=label.passes
  label:GetFont().Size=23 -- deferred whole-point readback
  resize(120)
  assert(label.passes==passes,"scaled a rounded readback again")
  label.resetPolicy=true
  resize(125)
  label.resetPolicy=nil
  assert(label.drawn==23.75,"rounded readback became the new size baseline")
  assert(label.paintSnap==pixels.SnapToPixel and label.PixelSnapping==pixels.SnapToPixel,
      "live size edit discarded snapping")
  label.ShrinkWrapWidth,label.drawn=104,19
  resize(125)
  assert(label.drawn==23.75 and label.OverFlowStrategy==1,"game refitted the scaled glyphs")
  resize(99)
  assert(label.snapped==pixels.Inherit and label.drawn==18.81)
  resize(101)
  assert(label.snapped==pixels.SnapToPixel and label.drawn==19.19)
  resize(100)
  assert(label.drawn==19 and label.PixelSnapping==pixels.Inherit and label.OverFlowStrategy==1)
  for _,original in ipairs({pixels.Disabled,pixels.SnapToPixel}) do
    label.PixelSnapping=original
    resize(130)
    assert(label.snapped==pixels.SnapToPixel)
    formats[1]=nil
    step(0)
    assert(label.PixelSnapping==original and label.drawn==19)
  end
  label.PixelSnapping=pixels.Inherit
  resize(125)
  label.PixelSnapping=pixels.Disabled
  formats[1]=nil
  step(0)
  assert(label.PixelSnapping==pixels.Disabled,"reset replaced a later game edit")
  -- Some bindings expose the enum for reading but reject assignments.
  label.PixelSnapping,label.noPixelSetter=nil,true
  setmetatable(label,{__index={PixelSnapping=pixels.Inherit},__newindex=function(t,key,value)
    if key=="PixelSnapping" then error("read only") end
    rawset(t,key,value)
  end})
  resize(130)
  assert(label.drawn==24.7 and label.PixelSnapping==pixels.Inherit)
  formats[1]=nil
  step(0)
  assert(label.drawn==19)
  UE.EWidgetPixelSnapping,children[5]=nil,nil
end
-- A shrink-capable label can already be at its full authored size. The
-- parent's allotted width stays fixed even if SP's wrap budget changes.
do
  local prompt,caption=widget("text",0),widget("text",0)
  children[5],children[6]=prompt,caption
  prompt.OverFlowStrategy,prompt.ShrinkWrapWidth=UE.EOverFlowStrategy.ShrinkOnly,70
  function prompt:GetText() return "Inspect" end
  function prompt:ForceLayoutPrepass()
    local width=math.min(70,self.ShrinkWrapWidth)
    self.drawn=self:GetFont().Size
    if self.OverFlowStrategy==UE.EOverFlowStrategy.ShrinkOnly then
      self.drawn=math.min(self.drawn,width/3.5)
    end
  end
  function prompt:GetDesiredSize() return {X=self.drawn*3.5,Y=self.drawn} end
  -- Rounded advances do not increase in exact proportion to point size.
  -- "Argent Port" measures 121px at 20pt and 143px at 24pt. Both
  -- exceed this button's 120px wrap limit, while each word still fits.
  caption.OverFlowStrategy,caption.ShrinkWrapWidth=UE.EOverFlowStrategy.WrapThenShrink,120
  function caption:GetText() return "Argent Port" end
  function caption:ForceLayoutPrepass()
    self.drawn=self:GetFont().Size
    self.advance=math.floor(self.drawn*.53+.5)
    self.lines=self.advance*#self:GetText()>self.ShrinkWrapWidth and 2 or 1
  end
  function caption:GetDesiredSize()
    return {X=self.advance*(self.lines==2 and 6 or 11),Y=self.drawn*self.lines}
  end
  for _,w in ipairs({prompt,caption}) do
    w:GetFont().Size=20
    function w:SetShrinkWrapWidth(width) self.ShrinkWrapWidth=width end
    w:ForceLayoutPrepass()
  end
  assert(prompt.drawn==20 and caption.drawn==20 and caption.lines==2)
  formats[1]=120 | (100<<8)
  step(0x100000,nil,975)
  assert(prompt.drawn==24,"a fully sized 20pt prompt stayed capped at 100%")
  assert(caption.drawn==24 and caption.lines==2,"enlarging a wrapped caption merged its two lines")
  formats[1]=nil
  step(0)
  assert(prompt.drawn==20 and caption.lines==2 and caption.drawn==20)
  children[5],children[6]=nil,nil
end
-- The parent caps the rendered size independently of the wrap width.
-- Desired width is the slot width, but height follows the glyphs.
do
  for _,width in ipairs({120,0}) do
    local w=widget("text",0)
    children[5]=w
    w:GetFont().Size=20
    w.ShrinkWrapWidth,w.OverFlowStrategy=width,4
    function w:GetText() return "Function Wheel" end
    function w:SetShrinkWrapWidth(value) self.ShrinkWrapWidth=value end
    function w:ForceLayoutPrepass()
      local size=self:GetFont().Size
      self.drawn=self.OverFlowStrategy==4 and math.min(size,16) or size
      self.lines=self.drawn*8>math.max(120,self.ShrinkWrapWidth) and 2 or 1
    end
    function w:GetDesiredSize() return {X=120,Y=self.drawn*self.lines} end
    w:ForceLayoutPrepass()
    for j,p in ipairs({125,101,99,100,120,100}) do
      formats[1]=p | (100<<8)
      step(0x100000,nil,960+j)
      assert(w.lines==2,"raising Size merged the two lines of a fixed-width prompt")
      assert(math.abs(w.drawn-16*p/100)<.001,"the parent still capped the enlarged prompt")
      assert(w.ShrinkWrapWidth==width)
    end
    formats[1]=nil
    step(0)
    assert(w.OverFlowStrategy==4 and w:GetFont().Size==20 and w.drawn==16)
    children[5]=nil
  end
end
-- Uncapping a single line can introduce another line. Its doubled
-- height must not be interpreted as a much smaller native font.
do
  local w=widget("text",0)
  children[5]=w
  w:GetFont().Size=20
  w.OverFlowStrategy,w.ShrinkWrapWidth=3,120
  function w:GetText() return "City Events" end
  function w:SetShrinkWrapWidth(value) self.ShrinkWrapWidth=value end
  function w:ForceLayoutPrepass()
    local size=self:GetFont().Size
    self.drawn=self.OverFlowStrategy==3 and math.min(size,18) or size
    self.height=self.drawn*(self.drawn>18 and 2 or 1)
  end
  function w:GetDesiredSize() return {X=120,Y=self.height} end
  w:ForceLayoutPrepass()
  formats[1]=101 | (100<<8)
  step(0x100000,nil,973)
  assert(math.abs(w.drawn-18.18)<.001 and w.ShrinkWrapWidth==120,"a new line was mistaken for a smaller font")
  formats[1]=nil
  step(0)
  children[5]=nil
end
-- The getter can expose only the authored size. Fixed-width controls
-- report their box width, even when text fits down from 20 to 14.
do
  for _,geometry in ipairs({"fixed","constant","not-ready","no-width"}) do
    local w=widget("text",0)
    children[5]=w
    w.Font=w:GetFont()
    w.Font.Size,w.Font.LetterSpacing=20,5
    w.ShrinkWrapWidth,w.OverFlowStrategy=geometry=="no-width" and 0 or 140,4
    w.bWrapFrozen,w.DefaultMinSize,w.bOverride_MinSize,w.OverrideMinSize=true,12,false,10
    w.LineHeightPercentage,w.ApplyLineHeightToBottomLine=1.125,true
    w.drawn=14
    function w:SetFont(f) self.Font,self.DefaultTextStyleOverride.Font=f,f end
    function w:SetShrinkWrapWidth(width)
      self.ShrinkWrapWidth=string.unpack("f",string.pack("f",width))
      self.LineHeightPercentage,self.ApplyLineHeightToBottomLine=1,false
    end
    function w:ForceLayoutPrepass()
      local limit=self.ShrinkWrapWidth>0 and self.ShrinkWrapWidth/10 or 14
      self.drawn=self.OverFlowStrategy==4 and math.min(self.Font.Size,limit) or self.Font.Size
    end
    function w:GetDesiredSize()
      if geometry=="not-ready" then return {X=0,Y=0} end
      return {X=140,Y=geometry=="fixed" and self.drawn or 32}
    end
    local width=w.ShrinkWrapWidth
    for j,p in ipairs({100,99,100,101,110,99,101,100}) do
      formats[1]=p | (113<<8) | (100<<24)
      step(0x100000,nil,980+j)
      local expected=width==0 and 14 or 14*p/100
      assert(math.abs(w.drawn-expected)<.001,("%s %d%% drew %.2f instead of %.2f"):format(geometry,p,w.drawn,expected))
      local manual=geometry=="fixed" and p~=100
      assert(w.OverFlowStrategy==(manual and 2 or 4) and w.bWrapFrozen==not manual and w.Font.LetterSpacing==18)
      assert(w.LineHeightPercentage==1.125 and w.ApplyLineHeightToBottomLine)
      if p==100 then assert(w.ShrinkWrapWidth==width and not w.bOverride_MinSize and w.OverrideMinSize==10) end
      step(0x100000,nil,980+j)
      assert(math.abs(w.drawn-expected)<.001,"scaled the width twice")
    end
    formats[1]=110 | (100<<8)
    step(0x100000,nil,992)
    w.ShrinkWrapWidth=120
    step(0x100000,nil,992)
    assert(math.abs(w.drawn-13.2)<.001,"reused a stale width")
    formats[1]=nil
    step(0)
    assert(w.Font.Size==20 and w.ShrinkWrapWidth==120 and w.drawn==12 and w.OverFlowStrategy==4)
    -- If Size was the only edit, 100% disables the font feature entirely.
    -- Crossing that boundary must not recapture our previous fitted width.
    for j,p in ipairs({99,100,101,100}) do
      formats[1]=p | (100<<8) | (100<<24)
      step(p==100 and 0 or 0x100000,nil,1000+j)
      assert(math.abs(w.drawn-12*p/100)<.001 and w.Font.LetterSpacing==5)
    end
    formats[1]=nil
    children[5]=nil
  end
end
-- The width cap can differ even among HUD prompts sharing one theme.
-- Only a shrinking widget should use the fitted copy as its baseline.
do
  local labels = {"Grab","Inspect","Summon Mount","Jump","Dash","Function Wheel"}
  local modes = {0,1,2,3,4,5}
  local manual = {0,0,2,2,2,5}
  local sizes = {20,20,18,16,20,18}
  UE.UHorizontalBox=class("horizontal")
  for i,text in ipairs(labels) do
    local w=widget("text",0)
    local row=widget("horizontal")
    row.Slot=slot(2)
    function row:GetChildrenCount() return 2 end
    function row:ForceLayoutPrepass()
      w:ForceLayoutPrepass()
      self.labelSize=w.measured
    end
    function w:GetParent() return row end
    function w:ForceLayoutPrepass() self.measured=self.drawn end
    children[i+4]=w
    w.OverFlowStrategy,w.ShrinkWrapWidth=modes[i],80
    w.Font={Size=sizes[i],FontObject="original"}
    w.limit=12
    function w:GetFont()
      local mode=self.OverFlowStrategy
      if mode==1 or mode==3 or mode==4 then
        return {Size=math.min(self.limit,self.Font.Size), FontObject=self.Font.FontObject}
      end
      return self.Font
    end
    w.bWrapFrozen=true
    w.LineHeightPercentage=i==3 and 1.25 or 1
    w.ApplyLineHeightToBottomLine=true
    function w:GetText() return text end
    function w:SetFont(font)
      assert(not self.bWrapFrozen)
      local mode=self.OverFlowStrategy
      self.defaultHeight=self.LineHeightPercentage
      self.drawn=(mode==1 or mode==3 or mode==4) and math.min(font.Size,self.limit) or font.Size
      self.Font,self.DefaultTextStyleOverride.Font=font,font
    end
    function w:SetShrinkWrapWidth(width) self.ShrinkWrapWidth=width end
    function w:SetRenderScale() error("must not stretch the rendered text") end
  end
  for _,percent in ipairs({125,99,100,101,70}) do
    formats[1]=percent | (100 << 8) | (80 << 24)
    step(0x100000,nil,percent)
    for i,text in ipairs(labels) do
      local w=children[i+4]
      local base=manual[i]~=modes[i] and 12 or sizes[i]
      assert(w.drawn==base*percent/100,text)
      assert(w:GetParent().labelSize==w.drawn and w:GetParent().Slot.HorizontalAlignment==2,
          text.." label/key pair retained the previous layout")
      assert(w.OverFlowStrategy==(percent==100 and modes[i] or manual[i]) and w.ShrinkWrapWidth==80,text)
      assert(math.abs(w.LineHeightPercentage-(i==3 and 1 or .8))<.00001 and not w.ApplyLineHeightToBottomLine,text)
    end
  end
  -- A pooled row can be rebound without changing its theme.
  local recycled=children[8]
  recycled.bWrapFrozen,recycled.OverFlowStrategy=true,3
  recycled.LineHeightPercentage,recycled.ApplyLineHeightToBottomLine=1,true
  recycled.Font.Size=sizes[4]
  step(0x100000,nil,70)
  assert(recycled.OverFlowStrategy==2 and recycled.drawn==8.4)
  assert(math.abs(recycled.defaultHeight-.8)<.00001 and not recycled.ApplyLineHeightToBottomLine)
  -- A reused slot with a different authored size needs a fresh base.
  sizes[4],recycled.Font.Size,recycled.limit=24,24,24
  step(0x100000,nil,70)
  assert(recycled.drawn==16.8 and math.abs(recycled.defaultHeight-.8)<.00001)
  step(0x100000,nil,70)
  assert(recycled.drawn==16.8)
  formats[1]=nil
  step(0)
  for i,text in ipairs(labels) do
    local w=children[i+4]
    assert(w.OverFlowStrategy==modes[i] and w.bWrapFrozen and w.Font.Size==sizes[i],text)
    assert(w:GetParent().labelSize==w.drawn and w:GetParent().Slot.HorizontalAlignment==2,text)
    assert(w.LineHeightPercentage==(i==3 and 1.25 or 1) and w.ApplyLineHeightToBottomLine,text)
    children[i+4]=nil
  end
  UE.UHorizontalBox=nil
end
-- Vertical spacing is independent of size, letter spacing and typeface.
do
  local label,rich,image=widget("text",0),widget("rich",1),widget("rich",1)
  children[5],children[6],children[7]=label,rich,image
  label.LineHeightPercentage,rich.LineHeightPercentage,image.LineHeightPercentage=1,1.25,1
  label.OverFlowStrategy,label.ApplyLineHeightToBottomLine=3,true
  function image:GetText() return '<img id="Alt"/>' end
  function label:SetFont() error("line spacing alone must preserve the font") end
  function label:InvalidateLayoutAndVolatility() self.layouts=(self.layouts or 0)+1 end
  -- Only the native setter updates the live Slate copy. A direct field
  -- assignment can pass UMG readback while leaving this value stale.
  function rich:RefreshTextLayout() self.drawnHeight=self.applied end
  layoutStatus=0
  -- Zero in the size byte means game fitting. Only line spacing changed.
  formats[1]=(100 << 8) | (75 << 24)
  formats[2]=(100 << 8) | (160 << 24)
  step(0x100000,nil,601)
  assert(label.LineHeightPercentage==1 and not label.applied and not rich.drawnHeight)
  layoutStatus=1
  ticker.fn(ticker,.01)
  assert(label.LineHeightPercentage==.75 and not label.ApplyLineHeightToBottomLine)
  assert(label.applied==.75 and label.bottom==false)
  assert(label.OverFlowStrategy==3 and rich.drawnHeight==2 and image.LineHeightPercentage==1)
  step(0x100000,nil,601)
  assert(label.layouts==1 and rich.drawnHeight==2)
  label.LineHeightPercentage=1.5
  formats[1],formats[2]=nil,nil
  step(0)
  assert(label.LineHeightPercentage==1.5 and label.ApplyLineHeightToBottomLine)
  assert(rich.drawnHeight==1.25 and image.LineHeightPercentage==1 and label.bottom)
  -- A missing native binding must not fake success by editing a stale field.
  layoutStatus,diagnostic=nil,nil
  formats[1]=(100 << 8) | (200 << 24)
  step(0x100000,nil,602)
  assert(label.LineHeightPercentage==1.5 and diagnostic:find("Native layout setters unavailable"))
  layoutStatus,diagnostic=1,nil
  step(0x100000,nil,603)
  assert(label.LineHeightPercentage==3 and label.applied==3)
  formats[1]=nil
  step(0)
  assert(label.LineHeightPercentage==1.5 and label.applied==1.5)
  children[5],children[6],children[7]=nil,nil,nil
end

-- A live change must survive SetFont invalidating the line settings on
-- that same tick, even when the game font is still selected.
do
  local w=widget("text",0)
  children[5]=w
  local f=w:GetFont()
  f.Size,f.LetterSpacing=18,14
  w.LineHeightPercentage,w.ApplyLineHeightToBottomLine=1.25,true
  function w:SetFont(font)
    self.DefaultTextStyleOverride.Font=font
    self.LineHeightPercentage,self.ApplyLineHeightToBottomLine=1,true
  end
  for i,settings in ipairs({{100,0,80},{110,5,80},{110,-10,120},{110,-10,100},{95,0,100}}) do
    local size,spacing,lines=table.unpack(settings)
    formats[1]=size | ((spacing+100)<<8) | (lines<<24)
    step(0x100000,nil,700+i)
    assert(w:GetFont().LetterSpacing==14+spacing and w:GetFont().Size==18*size/100)
    assert(w.LineHeightPercentage==1.25*lines/100 and w.ApplyLineHeightToBottomLine==(lines==100),
        "lost line settings while editing an open label")
  end
  formats[1]=nil
  step(0)
  assert(w:GetFont().Size==18 and w:GetFont().LetterSpacing==14 and w.LineHeightPercentage==1.25)
  -- The game can also finish a plain, unmodified face after a tracking
  -- edit. No typeface conversion or saved line override exists yet.
  formats[1]=(106<<8) | (100<<24)
  step(0x100000,nil,706)
  w.LineHeightPercentage,w.ApplyLineHeightToBottomLine=1.125,false
  for j,lines in ipairs({150,80,100}) do
    formats[1]=(106<<8) | (lines<<24)
    step(0x100000,nil,706+j)
    assert(math.abs(w.LineHeightPercentage-1.125*lines/100)<.00001 and not w.ApplyLineHeightToBottomLine)
  end
  formats[1]=nil
  step(0)
  assert(w.LineHeightPercentage==1.125 and not w.ApplyLineHeightToBottomLine)
  children[5]=nil
end
-- Exercise the Lua boundary with both a value-returning getter and a view
-- into the widget. A cached layout may ignore an equal SetFont argument.
-- These are setter behaviours, not a model of the game's line-breaking rules.
do
  local function copy(font)
    local result={}
    for k,v in pairs(font) do result[k]=v end
    return result
  end
  local function label(kind,base)
    local w=widget(kind,0)
    w.bOverrideDefaultStyle=true
    w.OverFlowStrategy,w.ShrinkWrapWidth=4,135
    local f=w:GetFont()
    f.Size,f.Copy=base,copy
    w.drawn,w.invalidations=base,0
    function w:InvalidateLayoutAndVolatility() self.invalidations=self.invalidations+1 end
    function w:SetFont(nextFont)
      local live=self.DefaultTextStyleOverride.Font
      if live.Size~=nextFont.Size then self.drawn=nextFont.Size end
      self.DefaultTextStyleOverride.Font=nextFont
    end
    w.SetDefaultFont=w.SetFont
    return w
  end
  local ref,byValue,rich=label("text",20),label("text",20),label("rich",20)
  function byValue:GetFont() return copy(self.DefaultTextStyleOverride.Font) end
  children[5],children[6],children[7]=ref,byValue,rich
  -- The game can keep 20 in Font while the last width fit drew 14.
  -- An equal SetFont then leaves that smaller layout cached. Combining
  -- these behaviours catches the transient reset that happens on edits.
  local fitted=label("text",20)
  children[8]=fitted
  fitted.drawn,fitted.fits=14,0
  function fitted:ForceLayoutPrepass() end
  function fitted:GetDesiredSize() return {X=self.drawn*6,Y=self.drawn} end
  fitted.LineHeightPercentage,fitted.ApplyLineHeightToBottomLine=.875,false
  function fitted:SetFont(font)
    if self:GetFont().Size~=font.Size then
      if self.OverFlowStrategy==4 then self.fits=self.fits+1 end
      self.drawn=self.OverFlowStrategy==4 and math.min(14,font.Size) or font.Size
    end
    self.DefaultTextStyleOverride.Font=font
  end
  function fitted:SetShrinkWrapWidth(width)
    assert(width==135 and self.ShrinkWrapWidth==135)
    self.LineHeightPercentage,self.ApplyLineHeightToBottomLine=1,true
    self.reflows=(self.reflows or 0)+1
    self.drawn=self.OverFlowStrategy==4 and math.min(14,self:GetFont().Size) or self:GetFont().Size
  end
  local edit=100
  local function resize(percent)
    edit=edit+1
    formats[1]=percent | (100 << 8) | (100 << 24)
    step(0x100000,nil,edit)
  end
  for _,percent in ipairs({99,100,101,100,70,120,100}) do
    resize(percent)
    for _,w in ipairs({ref,byValue,rich,fitted}) do
      local expected=(w==fitted and 14 or 20)*percent/100
      assert(w.OverFlowStrategy==(percent~=100 and w==fitted and 2 or 4) and w:GetFont().Size==(percent==100 and 20 or expected))
      assert(w.drawn==expected,("requested %d%%, stored %g, drew %g"):format(percent,w:GetFont().Size,w.drawn))
    end
  end
  resize(99)
  local fits,passes=fitted.fits,fitted.reflows
  resize(101)
  assert(fitted.fits==fits and fitted.reflows==passes,"remeasured while dragging")
  formats[1]=nil
  step(0)
  assert(fitted.drawn==14 and fitted.OverFlowStrategy==4,"Game left the full-size layout cached")
  assert(fitted.LineHeightPercentage==.875 and not fitted.ApplyLineHeightToBottomLine,"reset lost native height during refit")
  resize(100)
  assert(fitted.drawn==14 and fitted.OverFlowStrategy==4,"first 100% lost native fit")
  assert(fitted.LineHeightPercentage==.875 and not fitted.ApplyLineHeightToBottomLine,"100% refit overwrote native height")
  local reflows=fitted.reflows
  step(0x100000,nil,edit)
  assert(fitted.reflows==reflows,"repeated layout refresh on an unchanged widget")
  local invalidations=ref.invalidations
  step(0x100000,nil,edit)
  assert(invalidations>0 and ref.invalidations==invalidations,"unchanged labels must not trigger reflow")
  -- The binary stores FSlateFontInfo.Size as a float, including on the
  -- readback path. A one-percent edit on a small label must reach SetFont.
  local assign=ref.SetFont
  function ref:SetFont(font)
    font.Size=string.unpack("f",string.pack("f",font.Size))
    assign(self,font)
  end
  resize(101)
  assert(math.abs(ref.drawn-20.2)<.0001 and sampled==matched)
  resize(99)
  assert(math.abs(ref.drawn-19.8)<.0001 and sampled==matched)
  resize(100)
  assert(ref.drawn==20)
  -- A setter can accept a request but immediately report a different
  -- size. The next edit must start from the original, not that response.
  local setter=byValue.SetFont
  function byValue:SetFont(nextFont)
    nextFont.Size=math.max(nextFont.Size,16)
    setter(self,nextFont)
  end
  resize(70)
  assert(byValue.drawn==16)
  assert(sampled>=3 and matched==sampled-1)
  resize(120)
  assert(sampled>=3 and matched==sampled)
  assert(byValue.drawn==24,"the previous minimum became the new base size")
  byValue.DefaultTextStyleOverride.Font.Size=29
  formats[1]=nil
  step(0)
  assert(byValue:GetFont().Size==29,"reset replaced a later game edit")
  children[5],children[6],children[7],children[8]=nil,nil,nil,nil
end
for i=1,700 do children[#children+1]=widget("text",0) end
step(2)
assert(children[5].FontTheme==0 and children[#children].FontTheme==1)
step(2)
step(2)
assert(result==700)
step(0)
for i=5,#children do assert(children[i].FontTheme==0) end
-- Test the manager before an Esc menu exists. Rich spans choose their own
-- style row, independent of the enclosing heading's font.
for i=#children,5,-1 do children[i]=nil end
local originals = {[0]={},{},{},{}}
local map = {}
for i=0,3 do map[i]=originals[i] end
function map:Find(theme) return self[theme] end
function map:Add(theme,font) self[theme]=font end
local fm={ActiveProfile={CompositeFonts=map},version=1}
function fm:GetActiveLanguageCode() return "c_en" end
function fm:GetFontVersion() return self.version end
function fm:SetGlobalFont() error("must not globally reflow input images") end
function fm:GetGlobalFont() return self.DebugOverrideFont end
function fm:ResolveFontInfo(f,policy,theme)
  assert(policy==0)
  return {FontObject=self.DebugOverrideFont or map[theme]}
end
local pins=0
UnLua={Ref=function(font) pins=pins+1 return {font=font} end,
  Unref=function(ref) assert(ref.font) pins=pins-1 end}
UE.FSlateFontInfo=function() return {} end
_SP.UIManager.UIManager={FontManager=fm}
normal.FontTheme=0
local styled=widget("rich",1)
styled.text="<S_Yellow20_B>Personality</>"
function styled:RefreshTextLayout() self.rendered=fm:ResolveFontInfo({},0,0).FontObject end
children[5]=styled
local standard=widget("plain")
standard.Font={FontObject=original,Size=23}
standard.GetFont=nil
function standard:SetFont(f) self.Font=f end
children[6]=standard
local key=widget("rich",0)
function key:GetText() return '<img id="LeftAlt"/>' end
function key:RefreshTextLayout() self.resized=true end
local mixed=widget("rich",0)
function mixed:GetText() return '<img id="P"/> Press to Reset' end
local promptRoot=widget("root")
function promptRoot:GetClass() return {GetName=function() return "UMG_InputPrompt_C" end} end
local promptImage=widget("rich",0)
promptRoot.WidgetTree={RootWidget=promptImage}
children[7],children[8],children[9]=key,mixed,promptRoot
-- Each selector must work independently for all five bundled faces and
-- for a file, with and without a writable manager profile.
local assets = {"EN_Default","EN_Serif","Common_Art","Common_Numeric"}
-- The language composites are different objects from the shared faces.
-- A successful composite lookup alone does not select Art/Numeric.
local common = {[3]={name="Common_Art"},[4]={name="Common_Numeric"},[6]={name="Martian"}}
common[6].GetName=function() return "SPUIFont_Martian" end
local martianLoads=0
UE.LoadObject=function(path)
  if path=="/Game/Font/Common/Martian/SPUIFont_Martian.SPUIFont_Martian" then
    martianLoads=martianLoads+1
    return common[6]
  end
  for i,suffix in ipairs(assets) do
    local name="SPUIFont_"..suffix
    local directory=i<=2 and "en" or "Common"
    if path=="/Game/Font/Packs/"..directory.."/"..name.."."..name then
      return common[i] or (i==2 and replacement or originals[i-1])
    end
  end
  error("Unknown font pack "..path)
end
-- Match the ink height of the original role before applying Size. The UID
-- prefix and digits have separate widgets, as do the other HUD captions.
-- The same mixed-case reference applies to all Default labels, even if
-- their individual captions consist only of capitals or wrap in the HUD.
local interToGaramond=(2*728+539)/(2*658+409)
do
  local match=(1<<35) | (100<<8) | (100<<24)
  local labels={}
  for i,caption in ipairs({"MAP","12345","Inspect","quest","字","V2","10ms"}) do
    local w=widget("text",0)
    w.caption,w.LineHeightPercentage,w.ApplyLineHeightToBottomLine=caption,1,true
    function w:GetText() return self.caption end
    function w:RefreshLocalizedResources() self:GetFont().FontObject=map[0] end
    labels[i],children[9+i]=w,w
  end
  local fitted=labels[3]
  fitted.OverFlowStrategy,fitted.ShrinkWrapWidth=UE.EOverFlowStrategy.ShrinkThenWrap,150
  function fitted:SetShrinkWrapWidth(width) self.ShrinkWrapWidth=width end
  local function check(w,ratio,percent)
    local size=w:GetFont().Size
    local expected=19*ratio*(percent or 100)/100
    assert(math.abs(size-expected)<.0001, w.caption.." expected "..expected.." got "..size)
    assert(math.abs(w.LineHeightPercentage-1/ratio)<.0001,"line advance changed for "..w.caption)
  end
  local info=widget("root")
  function info:GetClass() return {GetName=function() return "UMG_Common_BottomPlayerInfo_C" end} end
  local prefix=widget("text",0)
  info.Txt_UIDContent=widget("text",0)
  prefix.caption,info.Txt_UIDContent.caption="UID:","12345"
  for _,w in ipairs({prefix,info.Txt_UIDContent}) do
    w.GetText,w.RefreshLocalizedResources=labels[1].GetText,labels[1].RefreshLocalizedResources
    w.LineHeightPercentage,w.ApplyLineHeightToBottomLine=1,true
  end
  local stripLabels={prefix,info.Txt_UIDContent}
  for _,signal in ipairs({"Green","Yellow","Red"}) do
    local w=widget("text",0)
    w.GetText,w.RefreshLocalizedResources=prefix.GetText,prefix.RefreshLocalizedResources
    w.caption,w.LineHeightPercentage,w.ApplyLineHeightToBottomLine="10ms",1,true
    info["Text_Signal_"..signal]=w
    stripLabels[#stripLabels+1]=w
  end
  function info:GetWidgetFromName(name)
    if name=="Txt_UIDDesc" then return prefix end
  end
  local strip=widget("panel")
  function strip:GetChildrenCount() return #stripLabels end
  function strip:GetChildAt(i) return stripLabels[i+1] end
  info.WidgetTree={RootWidget=strip}
  children[10+#labels]=info
  -- The login and update screens each own a version label. Other
  -- version-like captions should follow the regular category scale.
  local versions={}
  for j,name in ipairs({"UMG_UserLogin_Main_C","UMG_VersionUpdate_MainWidget_C","OtherWidget_C"}) do
    local owner=widget("root")
    function owner:GetClass() return {GetName=function() return name end} end
    local w=widget("text",0)
    w.GetText,w.RefreshLocalizedResources=prefix.GetText,prefix.RefreshLocalizedResources
    w.caption,w.LineHeightPercentage,w.ApplyLineHeightToBottomLine="Version 1.2.3",1,true
    if j==2 then
      function owner:GetWidgetFromName(field) if field=="Txt_Version" then return w end end
    else
      owner.Txt_Version=w
    end
    owner.WidgetTree={RootWidget=w}
    versions[j],children[10+#labels+j]=w,owner
  end
  local textRatio=interToGaramond
  for j,percent in ipairs({100,99,100,101,120,125,100}) do
    formats[1]=match | percent
    step(0x100002,nil,3000+j)
    for _,w in ipairs(stripLabels) do
      assert(w:GetFont().FontObject==originals[1],"account font selection was lost")
      check(w,1,percent)
    end
    assert(fitted.ShrinkWrapWidth==150*percent/100,"matching changed the fit width")
    for i,w in ipairs(versions) do
      assert(w:GetFont().FontObject==originals[1])
      check(w,i<=2 and 1 or textRatio,percent)
    end
    for _,w in ipairs(labels) do check(w,textRatio,percent) end
  end
  labels[3].caption="123"
  step(0x100002,nil,3007)
  check(labels[3],textRatio)
  labels[3].caption="Inspect"
  formats[1]=nil
  step(2,nil,3008)
  for _,w in ipairs(labels) do check(w,1) end
  local vector=UE.FVector2D
  UE.FVector2D=function(x,y) return {X=x,Y=y} end
  fitted.RenderTransform={Translation={X=4,Y=0}}
  function fitted:SetRenderTranslation(pos) self.RenderTransform.Translation=pos end
  -- DirectWrite samples for Segoe UI, Georgia and a loose TTF. Face
  -- baselines are independent of the glyph bounds and can move either way.
  for j,metrics in ipairs({{100,140,145,414},{96,139,111,349},{108,155,157,302},{0,145,150,360}}) do
    local x,h,d,center=table.unpack(metrics)
    formats[1]=match | (center<<36)
    fileHeight=x | (h<<8) | (d<<16)
    step(0x100005,"D:/Fonts/Test"..j..".ttf",3015+j)
    local ratio=x>0 and (2*728+539)/(5*(2*h+x)) or 728/(5*h)
    for _,w in ipairs(labels) do check(w,ratio) end
    local expectedY=math.floor(19*96/72*(364-ratio*center)/1000+.5)
    assert(fitted.RenderTransform.Translation.Y==expectedY and fitted.RenderTransform.Translation.X==4)
    for _,w in ipairs(stripLabels) do check(w,1) end
  end
  formats[1]=match
  -- The top byte can cross the signed Lua integer boundary. Use the
  -- active locale's sample for every caption, including Latin and digits.
  local language=fm.GetActiveLanguageCode
  fm.GetActiveLanguageCode=function() return "c_ja" end
  labels[4].caption="あ"
  fileHeight=160<<56
  step(0x100005,"D:/Fonts/Kana.ttf",3019)
  assert(fitted.RenderTransform.Translation.Y==0)
  UE.FVector2D=vector
  for _,w in ipairs(labels) do check(w,844/800) end
  fm.GetActiveLanguageCode=language
  fileHeight=0
  step(0x100005,"D:/Fonts/Other.ttf",3010)
  for _,w in ipairs(labels) do check(w,1) end
  formats[1],fileHeight=nil,nil
  step(0)
  children[10+#labels]=nil
  for i,w in ipairs(versions) do
    check(w,1)
    assert(w:GetFont().FontObject==originals[0])
    children[10+#labels+i]=nil
  end
  for _,w in ipairs(stripLabels) do
    check(w,1)
    assert(w:GetFont().FontObject==originals[0])
  end
  for i=7,6,-1 do children[9+i],labels[i]=nil,nil end
  for i,w in ipairs(labels) do
    check(w,1)
    w.FontTheme,w.caption=i-1,"123"
    w:GetFont().FontObject=i==5 and common[6] or originals[i-1]
    function w:RefreshLocalizedResources() self:GetFont().FontObject=map[self.FontTheme] end
    formats[i]=match
  end
  -- Default -> Serif, all other roles -> Default. A role always measures
  -- against its own original face, even when two selections are reciprocal.
  step(0x111112,nil,3011)
  for i,ratio in ipairs({textRatio,1/textRatio,700/728,784/748,684/728}) do check(labels[i],ratio) end
  formats[2]=nil
  step(0x111112,nil,3012)
  check(labels[2],1)
  check(labels[1],textRatio)
  for i=1,5 do formats[i]=nil end
  step(0)
  for i,w in ipairs(labels) do
    check(w,1)
    children[9+i]=nil
  end
  -- The localized getter can already reflect the replacement's fit.
  -- Apply the shared ratio to both authored bounds, independently of it.
  local w=widget("text",0)
  children[10]=w
  w.Font=w:GetFont()
  w.Font.FontObject=originals[0]
  w.OverFlowStrategy,w.ShrinkWrapWidth=UE.EOverFlowStrategy.ShrinkThenWrap,150
  w.bOverride_MinSize,w.OverrideMinSize=true,14
  function w:GetText() return "Inspect" end
  function w:GetFont() return {Size=14,FontObject=map[0]} end
  function w:SetFont(f) self.Font=f end
  for j,percent in ipairs({100,115,99,100}) do
    formats[1]=match | percent
    step(0x100002,nil,3020+j)
    assert(math.abs(w.Font.Size-19*textRatio*percent/100)<.0001)
    assert(math.abs(w.OverrideMinSize-14*textRatio*percent/100)<.0001)
    assert(w.OverFlowStrategy==UE.EOverFlowStrategy.ShrinkThenWrap)
  end
  formats[1]=nil
  step(0)
  assert(w.Font.Size==19 and w.OverrideMinSize==14)
  children[10]=nil
end
-- The language profile has already resolved Default to EB Garamond when
-- the page appears. All four style edits must precede the first layout,
-- even with a background walk in progress and no Lua controller yet.
do
  local ui=_SP.UIManager
  local page,grid=widget("root"),widget("list")
  page.WidgetTree={RootWidget=grid}
  grid.BP_OnEntryInitialized,grid.BP_OnEntryGenerated={},{}
  local function makeRow(name,pt,justify)
    local row,w=widget("root"),widget("text",0)
    function row:GetClass() return {GetName=function() return "UMG_MainMenu_CoreFuncEntry_C" end} end
    row.Text_Name=w
    function w:GetText() return name end
    w.Justification,w.LeftAlignIfMultiLine=justify,true
    w.LineHeightPercentage,w.ApplyLineHeightToBottomLine=1,true
    w.OverFlowStrategy=4
    w.ColorAndOpacity={SpecifiedColor={R=.9,G=.8,B=.7,A=1}}
    function row:populate()
      w.DefaultTextStyleOverride.Font={Size=pt,LetterSpacing=5,FontObject=originals[1],
        OutlineSettings={OutlineSize=0,OutlineColor={R=0,G=0,B=0,A=1},
                         bSeparateFillAlpha=true,bApplyOutlineToDropShadows=true}}
    end
    function row:verify(percent)
      local f=w:GetFont()
      assert(f.FontObject==originals[1] and f.Size==pt*(percent or 110)/100,name.." size")
      assert(f.LetterSpacing==-95 and f.OutlineSettings.OutlineSize==1,name.." tracking or weight")
      assert(f.OutlineSettings.OutlineColor.G==.8 and f.OutlineSettings.OutlineColor.A==.2)
      assert(not f.OutlineSettings.bApplyOutlineToDropShadows and not f.OutlineSettings.bSeparateFillAlpha)
      assert(w.LineHeightPercentage==.5 and not w.ApplyLineHeightToBottomLine)
      assert(w.OverFlowStrategy==4 and w.Justification==justify and w.LeftAlignIfMultiLine)
    end
    row:populate()
    return row
  end
  UE.ETextJustify={Left=0,Center=1}
  local store,mapRow=makeRow("Store",20,1),makeRow("Map",20,1)
  local long=makeRow("Truthfinder's Warrant",18,0)
  local entryCallback,generatedCallback
  _SP.DelegateEntry={
    RegisterEntryInitializedDelegate=function(_,delegate,owner,fn)
      assert(delegate==grid.BP_OnEntryInitialized)
      entryCallback=function(...) fn(owner,...) end
      return 123
    end,
    UnRegisterCppDelegate=function(_,id) assert(id==123) entryCallback=nil end}
  _SP.OwningGameInstance=world
  function grid.BP_OnEntryGenerated:Add(owner,fn)
    assert(owner==world and not generatedCallback)
    generatedCallback=fn
  end
  function grid.BP_OnEntryGenerated:Remove(owner,fn)
    assert(owner==world and generatedCallback==fn)
    generatedCallback=nil
  end
  local active,controller,readyCallback
  local prepared=makeRow("Revelation",20,1)
  ui.UIManager.OnUserWidgetClassReady={}
  function ui.UIManager.OnUserWidgetClassReady:Add(owner,fn)
    assert(owner==world and not readyCallback)
    readyCallback=fn
  end
  function ui.UIManager.OnUserWidgetClassReady:Remove(owner,fn)
    assert(owner==world and readyCallback==fn)
    readyCallback=nil
  end
  ui.UIManager.WidgetPreparationOutUserWidgetByMarkID={Find=function(_,id)
    if id==111 then return prepared end
  end}
  function ui.UIManager:GetTopControllerID() return active or 0 end
  function ui.UIManager:GetUserWidget(id) if id==112 then return page end end
  function ui:FindControllerByID(id) if id==112 then return controller end end
  local visits=0
  function grid:GetDisplayedEntryWidgets() visits=visits+1 return {[0]=store} end
  for i=10,1000 do children[i]=widget("text",3) end
  formats[1]=110 | (20 << 17) | (50 << 24)
  step(0x100002,nil,987)
  assert(map[0]==originals[1])
  readyCallback(world,111,"other")
  assert(prepared.Text_Name:GetFont().Size==20)
  readyCallback(world,111,"root")
  prepared:verify()
  active=112
  local beforeWalks=walks
  ticker.fn(ticker,.001)
  store:verify()
  assert(walks==beforeWalks and visits==1)
  entryCallback({},mapRow)
  mapRow:verify()
  -- The quest action can already report the replacement font while
  -- its inline key and the row's underline still use the old metrics.
  do
    local task,link=widget("root"),widget("rich",0)
    task.RichText_Operation=link
    task.WidgetTree={RootWidget=link}
    link.bOverrideDefaultStyle,link.SetDefaultFont=true,link.SetFont
    link:GetFont().FontObject=originals[1]
    link.text='<img id="G"/>Open the Evidence Board'
    function link:GetText() return self.text end
    function link:RefreshLocalizedResources()
      self.localized=self.text
      self.refreshes=(self.refreshes or 0)+1
    end
    function link:RefreshTextLayout()
      self.key=self.localized==self.text and self:GetFont().Size==20.9 and 33 or 44
      self.updates=(self.updates or 0)+1
    end
    function link:GetDesiredSize() return {X=self.ready and 340 or 0,Y=self.ready and 33 or 0} end
    function link:ForceLayoutPrepass() end
    function task:ForceLayoutPrepass()
      self.measured=link.key==33 and link.text or nil
    end
    link.ready=true
    generatedCallback(world,task)
    assert(link.key==33 and task.measured==link.text,"quest action needed a manual refresh")
    link.text='<img id="P"/><Link>Press to Reset</>'
    ticker.fn(ticker,.004)
    assert(task.measured==link.text and link.updates==2,"recycled quest action kept the previous key or underline")
    link.ready,link.key=false,44
    generatedCallback(world,task)
    ticker.fn(ticker,.004)
    link.ready=true
    ticker.fn(ticker,.004)
    assert(link.key==33 and link.updates==3 and link:GetFont().Size==20.9,"quest action lost its layout at construction")
    ticker.fn(ticker,.004)
    assert(link.refreshes==3 and link.updates==3,"unchanged quest action rebuilt")
    -- Some controllers expose the named rich block only in the tree.
    -- A layout can become available before the next tick.
    local other=widget("rich",0)
    other.bOverrideDefaultStyle,other.SetDefaultFont=true,other.SetFont
    other:GetFont().FontObject=originals[1]
    other.text='<img id="G"/>Open the Evidence Board'
    other.GetText,other.RefreshLocalizedResources=link.GetText,link.RefreshLocalizedResources
    other.GetDesiredSize,other.ForceLayoutPrepass=link.GetDesiredSize,link.ForceLayoutPrepass
    function other:GetName() return "RichText_Operation" end
    function other:GetParent() return task end
    function other:RefreshTextLayout()
      if self.ready then link.RefreshTextLayout(self) end
    end
    function task:ForceLayoutPrepass() self.measured=other.key end
    generatedCallback(world,other)
    other.ready=true
    ticker.fn(ticker,.004)
    assert(task.measured==33 and other.updates==1,"tree-only quest was measured before construction")
    other.text='<img id="G"/>'
    ticker.fn(ticker,.004)
    assert(other.updates==1,"reused quest resized a standalone key")
    other.dead=true
    task.dead,link.dead=true,true
  end
  -- The rich layout should see the final font on its first rebuild.
  local rich=widget("rich",0)
  rich.bOverrideDefaultStyle,rich.SetDefaultFont=true,rich.SetFont
  rich.LineHeightPercentage,rich.ApplyLineHeightToBottomLine=1,true
  rich:GetFont().FontObject=originals[1]
  rich:GetFont().LetterSpacing=5
  rich:GetFont().OutlineSettings={OutlineSize=0,OutlineColor={R=0,G=0,B=0,A=1}}
  rich.DefaultTextStyleOverride.ColorAndOpacity={SpecifiedColor={R=.9,G=.8,B=.7,A=1}}
  function rich:RefreshTextLayout()
    local f=self:GetFont()
    self.updates=(self.updates or 0)+1
    self.final=f.Size==20.9 and f.LetterSpacing==-95 and f.OutlineSettings.OutlineSize==1 and self.applied==.5
    self.LineHeightPercentage,self.ApplyLineHeightToBottomLine=1,true
  end
  generatedCallback(world,rich)
  assert(rich.updates==1 and rich.final,"rebuilt rich layout before final style")
  assert(rich.LineHeightPercentage==.5 and not rich.ApplyLineHeightToBottomLine,"rich rebuild dropped line spacing")
  entryCallback(33,0,rich)
  assert(rich.updates==1)
  -- At 250 fps the controller may still be pending after the initial
  -- few ticks. The page itself must not be walked again every frame.
  for i=1,10 do ticker.fn(ticker,.004) end
  assert(visits==1 and walks==beforeWalks)
  controller={WidgetBP=page,ListBtnList={Left={[0]={BtnList={[3]=long}}}}}
  ticker.fn(ticker,.001)
  long:verify()
  assert(visits==2 and walks==beforeWalks)
  -- The game can reset the whole struct or only part of it on reuse.
  store:populate()
  generatedCallback(world,0,store)
  store:verify()
  local f=mapRow.Text_Name:GetFont()
  f.LetterSpacing=5
  f.OutlineSettings.OutlineSize=0
  entryCallback(33,0,mapRow)
  mapRow:verify()
  -- Live edits keep the existing EB Garamond assignment, including
  -- detached labels, and must not apply tracking or line height twice.
  local pageVisits=visits
  for index,percent in ipairs({99,100,101,100,110}) do
    formats[1]=percent | (20 << 17) | (50 << 24)
    step(0x100002,nil,987+index)
    for _,row in ipairs({prepared,store,mapRow,long}) do row:verify(percent) end
    assert(rich:GetFont().Size==19*percent/100 and rich:GetFont().LetterSpacing==-95)
    assert(rich.LineHeightPercentage==.5 and rich.updates==index+1)
    assert(map[0]==originals[1] and pins==1 and not store.Text_Name.refreshes)
    assert(walks==beforeWalks and visits==pageVisits)
  end
  f=mapRow.Text_Name:GetFont()
  f.LetterSpacing=46
  entryCallback(33,0,mapRow)
  assert(mapRow.Text_Name:GetFont().LetterSpacing==46)
  for i=10,1000 do children[i]=nil end
  step(0)
  assert(not entryCallback and not generatedCallback and not readyCallback)
  assert(store.Text_Name:GetFont().Size==20 and store.Text_Name:GetFont().LetterSpacing==5)
  assert(store.Text_Name.LeftAlignIfMultiLine and long.Text_Name:GetFont().Size==18)
  assert(mapRow.Text_Name:GetFont().LetterSpacing==46)

  -- A typeface alone also needs the preparation and row callbacks. A
  -- periodic pass must not move centered prompts or relocalize ready labels.
  active,controller,visits,formats[1]=nil,nil,0,nil
  local caption=prepared.Text_Name
  caption:GetFont().FontObject=originals[0]
  caption.refreshes=0
  function caption:RefreshLocalizedResources()
    self.refreshes=self.refreshes+1
    self:GetFont().FontObject=map[self.FontTheme]
    if self.resetMetrics then
      self.LineHeightPercentage,self.ApplyLineHeightToBottomLine=1,false
      self:GetFont().LetterSpacing=0
    end
  end
  step(2)
  assert(readyCallback,"Font-only selection skipped page preparation")
  readyCallback(world,111,"root")
  assert(caption:GetFont().FontObject==originals[1] and caption.refreshes==1)
  active=112
  ticker.fn(ticker,.001)
  assert(visits==1 and generatedCallback and entryCallback)
  entryCallback({},operation)
  assert(operation.UMG_CommonActionEntry_Operation2.Slot.HorizontalAlignment==2)
  local inherited,unrelated=widget("rich",0),widget("rich",1)
  for _,w in ipairs({inherited,unrelated}) do
    w.DefaultTextStyle={Font={Size=19,FontObject=originals[1]}}
    function w:GetText() return "Store" end
    function w:RefreshTextLayout() self.rebuilt=true end
    generatedCallback(world,w)
  end
  local empty=widget("rich",0)
  empty.text=""
  function empty:GetText() return self.text end
  generatedCallback(world,empty)
  assert(not empty.refreshes)
  -- At high FPS three ticks may end before a caption has been assigned.
  for i=1,12 do ticker.fn(ticker,.004) end
  empty.text="Revelation"
  local late=widget("plain")
  late:GetFont().FontObject=originals[0]
  local detached=widget("root")
  detached.Text_Name=late
  controller={WidgetBP=page,ListBtnList={Left={[1]={BtnList={}}}}}
  for i=1,10 do ticker.fn(ticker,.004) end
  controller.ListBtnList.Left[1].BtnList[1]=detached
  ticker.fn(ticker,.001)
  assert(late:GetFont().FontObject==originals[1],"Late controller waited for idle discovery")
  assert(empty.refreshes==1,"Row populated after generation missed the next fast tick")
  children[10],children[11],children[12]=inherited,unrelated,prepared
  for i=1,3 do step(2) end
  assert(not inherited.refreshes and not inherited.rebuilt and not unrelated.refreshes and not unrelated.rebuilt)
  assert(empty.refreshes==1)
  assert(caption.refreshes==1 and caption:GetFont().LetterSpacing==5 and caption:GetFont().Size==20)
  assert(caption.LineHeightPercentage==1 and caption.ApplyLineHeightToBottomLine)
  assert(caption.Justification==1 and caption.LeftAlignIfMultiLine and caption.OverFlowStrategy==4)
  step(0)
  assert(caption:GetFont().FontObject==originals[0] and inherited.refreshes==1 and inherited.rebuilt)
  assert(late:GetFont().FontObject==originals[0])
  children[10],children[11],children[12]=nil,nil,nil

  -- The game percentage is relative to the selected typeface. Compare
  -- baseline distances, not glyph bounds, while retaining native fitting.
  local newObject,calls=UE.NewObject,0
  local advances={[originals[0]]=16,[originals[1]]=20,[common[3]]=12,[custom]=24,[common[6]]=18}
  UE.UCanvas=class("canvas")
  UE.FVector2D=function(x,y) return {X=x,Y=y} end
  UE.NewObject=function(class,outer)
    if class~=UE.UCanvas then return newObject(class,outer) end
    assert(outer==world)
    return {K2_TextSize=function(_,font,text,scale)
      assert(scale.X==1 and scale.Y==1)
      calls=calls+1
      return {Y=11+(text:find("\n",1,true) and advances[font] or 0)}
    end}
  end
  local function checkHeight(w,value)
    assert(math.abs(w.LineHeightPercentage-value)<.00001,"Unexpected line height "..w.LineHeightPercentage)
  end
  caption.LineHeightPercentage,caption.bWrapFrozen,caption.resetMetrics=1.25,true,true
  caption.refreshes=0
  active,controller=nil,nil
  step(2)
  readyCallback(world,111,"root")
  checkHeight(caption,1)
  assert(caption.applied==1 and caption.ApplyLineHeightToBottomLine and caption.bWrapFrozen)
  assert(caption.LeftAlignIfMultiLine and caption.OverFlowStrategy==4 and caption:GetFont().LetterSpacing==5)
  active=112
  ticker.fn(ticker,.001)
  checkHeight(store.Text_Name,.8)
  -- The opening animation can rebuild just the visible text layout.
  -- UMG still reads 0.8, while the actual lines are back at 1.0.
  local visible=store.Text_Name
  visible.skipEqual=true
  visible.applied=1
  ticker.fn(ticker,.004)
  assert(math.abs(visible.applied-.8)<.00001,"opening lost visible spacing despite matching UMG metrics")
  function visible:ForceLayoutPrepass()
    self.applied=1
    self.prepasses=(self.prepasses or 0)+1
  end
  for i=1,3 do
    visible.applied=1
    generatedCallback(world,store)
    assert(math.abs(visible.applied-.8)<.00001,"generated layout discarded line spacing")
  end
  -- Cold construction can finish after the normal opening checks. A
  -- long idle period can dispose of the rendered copy but keep UMG.
  function visible:GetDesiredSize()
    return self.constructed and {X=90,Y=40*self.applied} or {X=0,Y=0}
  end
  for _,delay in ipairs({.85,1.4}) do
    visible.constructed=false
    generatedCallback(world,store)
    for i=1,math.floor(delay/.01) do ticker.fn(ticker,.01) end
    visible.constructed,visible.applied=true,1
    ticker.fn(ticker,.004)
    assert(math.abs(visible.applied-.8)<.00001,"cold layout missed the line correction")
    local passes=visible.prepasses
    for i=1,100 do ticker.fn(ticker,.01) end
    assert(visible.prepasses==passes,"steady menu kept rebuilding its text")
  end
  visible.GetDesiredSize=nil
  visible.ForceLayoutPrepass=nil
  inherited.LineHeightPercentage,inherited.ApplyLineHeightToBottomLine=1,false
  inherited.rebuilt,inherited.refreshes=nil,nil
  generatedCallback(world,inherited)
  checkHeight(inherited,.8)
  assert(not inherited.ApplyLineHeightToBottomLine and not inherited.refreshes and not inherited.rebuilt)
  inherited.applied=1
  generatedCallback(world,inherited)
  assert(math.abs(inherited.applied-.8)<.00001 and not inherited.rebuilt)
  for i=1,3 do
    entryCallback({},store)
    step(2)
  end
  assert(caption.refreshes==1 and calls==4,"Repeated font measurement or localization")
  checkHeight(store.Text_Name,.8)
  step(0)
  checkHeight(caption,1.25)
  assert(caption.ApplyLineHeightToBottomLine and caption:GetFont().LetterSpacing==5)
  caption.resetMetrics=false
  checkHeight(inherited,1)
  checkHeight(store.Text_Name,1)
  -- The list can hand out a live caption that is no longer reachable
  -- through the widget tree or the controller when a typeface changes.
  do
    step(2)
    local w=makeRow("Detective Talents",20,0).Text_Name
    w.bWrapFrozen,w.ShrinkWrapWidth=true,130
    w.LineHeightPercentage,w.ApplyLineHeightToBottomLine=1.125,false
    function w:RefreshLocalizedResources()
      self:GetFont().FontObject=map[self.FontTheme]
      self.locked=self.bWrapFrozen
      self:GetFont().LetterSpacing=0
      self.drawn,self.applied,self.bottom=nil,1,true
    end
    function w:SetShrinkWrapWidth(width)
      assert(width==130 or width==130+1/64)
      self.ShrinkWrapWidth=width
      self.reflow=not self.bWrapFrozen and not self.locked
    end
    function w:ForceLayoutPrepass()
      if self.reflow and not self.bWrapFrozen then
        self.drawn=self:GetFont().FontObject
        self.reflow=false
        self.applied,self.bottom=1,true
      end
    end
    function w:GetDesiredSize()
      return self.loading and {X=0,Y=0} or {X=130,Y=35}
    end
    generatedCallback(world,w)
    for _,face in ipairs({3,2,5,2}) do
      local font=face==3 and common[3] or face==2 and originals[1] or custom
      step(face,face==5 and "D:/Fonts/Test.ttf" or nil)
      assert(w:GetFont().FontObject==font,"switch lost a detached caption")
      assert(w.drawn==font and w.bWrapFrozen,"font changed without refitting visible lines")
      assert(w.ShrinkWrapWidth==130)
      assert(w:GetFont().LetterSpacing==5 and not w.bottom)
      local expected=1.125*16/advances[font]
      checkHeight(w,expected)
      assert(math.abs(w.applied-expected)<.00001)
      w.loading,w.applied,w.drawn=true,1,nil
      for i=1,60 do ticker.fn(ticker,.01) end
      w.loading=false
      ticker.fn(ticker,.01)
      assert(w.drawn==font and math.abs(w.applied-expected)<.00001,"replacement left the late layout at native spacing")
    end
    step(0)
    assert(w.drawn==originals[0] and w.bWrapFrozen and not w.bottom)
    checkHeight(w,1.125)
    w.dead=true
  end
  -- A manual line percentage scales the original advance, not the
  -- substitute's. Live size changes must never compound this factor.
  for _,percent in ipairs({99,100,101}) do
    formats[1]=percent | (100 << 8) | (150 << 24)
    step(0x100002,nil,2000+percent)
    checkHeight(store.Text_Name,1.2)
    assert(not store.Text_Name.ApplyLineHeightToBottomLine)
  end
  formats[1]=nil
  step(0)
  checkHeight(store.Text_Name,1)
  assert(store.Text_Name.ApplyLineHeightToBottomLine)
  -- Adjusting a replacement is relative to each label's pre-swap values.
  -- Only the size uses the fitted getter. Other edits use the original style.
  local function styledLabel(pt,tracking,height,width)
    local row=makeRow("Detail",pt,0)
    local w=row.Text_Name
    w.Font=w:GetFont()
    w.Font.LetterSpacing,w.LineHeightPercentage=tracking,height
    local o=w.Font.OutlineSettings
    o.OutlineSize,o.OutlineColor=width,{R=.1,G=.2,B=.3,A=.8}
    function w:GetFont()
      if self.OverFlowStrategy==2 then return self.Font end
      return {Size=11,LetterSpacing=-30,FontObject=self.Font.FontObject,OutlineSettings=self.Font.OutlineSettings}
    end
    function w:SetFont(f) self.Font=f end
    function row:check(size,spacing,lines,extra)
      local font=self.Text_Name.Font
      assert(font.FontObject==originals[1] and font.Size==(size==100 and pt or 11*size/100),"size lost its baseline")
      assert(w:GetFont().Size==11*size/100)
      assert(font.LetterSpacing==tracking+spacing,"tracking was based on a fitted copy")
      checkHeight(w,height*.8*lines/100)
      local outline=font.OutlineSettings
      assert(outline.OutlineSize==width+math.ceil(math.min(4,math.floor(font.Size/5+.5))*extra/4),"thickness replaced the native outline")
      assert(outline.OutlineColor.G==.2 and outline.OutlineColor.A==.8)
      assert(outline.bSeparateFillAlpha and outline.bApplyOutlineToDropShadows)
    end
    return row
  end
  local first,second=styledLabel(20,18,1.25,2),styledLabel(25,-12,.9,1)
  step(2)
  entryCallback({},operation)
  generatedCallback(world,first)
  generatedCallback(world,second)
  local measurements,visitsBefore=calls,visits
  for j,edit in ipairs({{100,12,120,25},{110,-8,70,50},{105,-8,70,50},{100,12,120,25}}) do
    local size,spacing,lines,weight=table.unpack(edit)
    formats[1]=size | ((spacing+100)<<8) | (weight<<17) | (lines<<24)
    step(0x100002,nil,2500+j)
    for _,row in ipairs({first,second}) do row:check(size,spacing,lines,weight/25) end
    assert(calls==measurements and visits==visitsBefore,"Style edits rebound the font or menu")
  end
  assert(operation.UMG_CommonActionEntry_Operation2.Slot.HorizontalAlignment==2)
  formats[1]=nil
  step(2,nil,2505)
  assert(operation.UMG_CommonActionEntry_Operation2.Slot.HorizontalAlignment==2,"Reset style left the key prompt offset")
  for _,row in ipairs({first,second}) do
    row:check(100,0,100,0)
    assert(row.Text_Name.OverFlowStrategy==4 and not row.Text_Name.refreshes)
  end
  -- Edit one field at a time with native fitting still enabled. Keep
  -- the existing columns, advance and font across repeated changes.
  for j,edit in ipairs({{11,100,0},{11,140,0},{11,140,25},{0,140,25},{0,100,25}}) do
    local spacing,lines,weight=table.unpack(edit)
    formats[1]=((spacing+100)<<8) | (weight<<17) | (lines<<24)
    step(0x100002,nil,2505+j)
    for _,row in ipairs({first,second}) do
      row:check(100,spacing,lines,weight/25)
      assert(row.Text_Name.OverFlowStrategy==4 and not row.Text_Name.refreshes)
    end
    assert(calls==measurements and visits==visitsBefore)
  end
  formats[1]=nil
  step(0)
  checkHeight(first.Text_Name,1.25)
  checkHeight(second.Text_Name,.9)
  -- The game may generate a row before setting its caption or width.
  -- A pooled row can later display a different caption with the same
  -- authored size. Its previous fit must never become the new baseline.
  do
    local w=makeRow("",20,1).Text_Name
    w.Font=w:GetFont()
    w.caption,w.ShrinkWrapWidth="",0
    function w:GetText() return self.caption end
    function w:GetFont()
      local size=self.Font.Size
      if self.OverFlowStrategy==4 and self.ShrinkWrapWidth>0 and self.caption=="Long caption" then
        size=14
      end
      return {Size=size,FontObject=self.Font.FontObject}
    end
    function w:SetFont(font) self.Font=font end
    function w:SetShrinkWrapWidth(width) self.ShrinkWrapWidth=width end
    function w:ForceLayoutPrepass()
      self.visibleSize,self.visibleGap=self.Font.Size,self.Font.LetterSpacing
    end
    formats[1]=110 | (112<<8) | (80<<24)
    step(0x100002,nil,2511)
    generatedCallback(world,w)
    for i=1,10 do ticker.fn(ticker,.004) end
    w.caption,w.ShrinkWrapWidth="Long caption",130
    ticker.fn(ticker,.004)
    assert(w.visibleSize==15.4 and w.visibleGap==17,"late caption missed the opening layout")
    checkHeight(w,.64)
    w.caption="Map"
    entryCallback(33,0,w)
    assert(w.visibleSize==22 and w.visibleGap==17,"reused a previous caption's size")
    w.caption="Long caption"
    generatedCallback(world,w)
    assert(w.visibleSize==15.4 and w.visibleGap==17)
    -- Some rows receive their actual width on a later tick.
    w.ShrinkWrapWidth=0
    w.Font.LetterSpacing=5
    w.LineHeightPercentage=1
    ticker.fn(ticker,.004)
    assert(w.visibleSize==22 and w.visibleGap==17,"late geometry kept stale metrics")
    checkHeight(w,.64)
    formats[1]=nil
    step(0)
    assert(w.Font.Size==20 and w.Font.LetterSpacing==5 and w.OverFlowStrategy==4)
  end
  -- Font contains the authored style. GetFont can expose a different
  -- localized face and the size SP fitted to the available width.
  for _,frozen in ipairs({true,false}) do
    step(2)
    local w=makeRow("Truthfinder's Warrant",20,0).Text_Name
    w.Font=w:GetFont()
    w.Font.FontObject=originals[0]
    w.bWrapFrozen,w.ShrinkWrapWidth=frozen,130
    w.drawn,w.writes=20,0
    function w:GetDesiredSize() return {X=self.drawn*6,Y=self.drawn} end
    local function copy(font)
      local result={}
      for k,v in pairs(font) do result[k]=v end
      return result
    end
    w.Font.Copy=copy
    function w:GetFont()
      local resolved=copy(self.Font)
      resolved.Size,resolved.FontObject=self.drawn,map[self.FontTheme]
      return resolved
    end
    function w:SetFont(font)
      self.Font,self.drawn=font,font.Size
      self.writes=self.writes+1
      self.locked,self.reflow=self.bWrapFrozen,false
    end
    function w:SetShrinkWrapWidth(width)
      assert(width==130)
      self.reflow=not self.bWrapFrozen and not self.locked
    end
    function w:ForceLayoutPrepass()
      if self.reflow and not self.bWrapFrozen and self.OverFlowStrategy==4 then
        self.drawn=math.min(14,self.Font.Size)
      end
    end
    local wrapper=widget("panel")
    function w:GetParent() return wrapper end
    function wrapper:GetChildrenCount() return 1 end
    function wrapper:ForceLayoutPrepass()
      w:ForceLayoutPrepass()
      self.advance=w.drawn*w.LineHeightPercentage
    end
    generatedCallback(world,w)
    for j,edit in ipairs({{105,0,0},{0,0,0},{0,0,25},{0,10,25},{0,10,50},{0,0,50},{105,0,50},{0,0,50}}) do
      local size,tracking,weight=table.unpack(edit)
      formats[1]=size | ((tracking+100)<<8) | (weight<<17) | (100<<24)
      step(0x100002,nil,2520+j)
      local rendered=w:GetFont()
      assert(rendered.FontObject==originals[1] and rendered.LetterSpacing==5+tracking)
      assert(rendered.Size==(size==0 and 14 or 14.7),"live edit changed the fitted line advance to "..rendered.Size)
      assert(wrapper.advance==rendered.Size*w.LineHeightPercentage,"parent still has stale line metrics")
      assert(w.bWrapFrozen==(frozen and size==0) and w.Font.Size==(size==0 and 20 or 14.7))
      checkHeight(w,.8)
      local writes=w.writes
      generatedCallback(world,w)
      assert(writes==w.writes and not w.refreshes,"lost the resolved face and rebound the same row")
    end
    formats[1]=nil
    step(2,nil,2530)
    assert(w:GetFont().Size==14 and w.Font.Size==20 and w.bWrapFrozen==frozen)
    step(0)
    assert(w.Font.FontObject==originals[0] and w:GetFont().Size==14 and w.bWrapFrozen==frozen)
  end
  -- Model the live Slate copy separately from the UMG fields. A new
  -- menu reads the latter. An already constructed label can retain the
  -- previous break positions or drop its line factor during a rebuild.
  do
    local function captionFor(kind)
      local w=widget(kind,0)
      w.skipEqual=true
      w:GetFont().FontObject=originals[1]
      w:GetFont().LetterSpacing=15
      w:GetFont().OutlineSettings={OutlineSize=1,OutlineColor={R=0,G=0,B=0,A=1}}
      w.LineHeightPercentage,w.ApplyLineHeightToBottomLine=.9,true
      w.ShrinkWrapWidth,w.OverFlowStrategy=130,4
      w.bOverrideDefaultStyle=true
      function w:GetText() return "Detective Talents" end
      function w:SetFont(font)
        self.DefaultTextStyleOverride.Font=font
        self.applied,self.bottom=1,true
      end
      if kind=="rich" then
        w.SetDefaultFont=w.SetFont
        function w:RefreshTextLayout()
          self.applied,self.bottom=1,true
          self.runSpacing=self:GetFont().LetterSpacing
        end
        function w:SetShrinkWrapWidth(width)
          self.ShrinkWrapWidth=width
          self.drawnSpacing=self.runSpacing
          self.applied,self.bottom=1,true
        end
      else
        w.bWrapFrozen=true
        function w:SetShrinkWrapWidth(width)
          self.ShrinkWrapWidth=width
          if not self.bWrapFrozen then self.drawnSpacing=self:GetFont().LetterSpacing end
          self.applied,self.bottom=1,true
          self.refits=(self.refits or 0)+1
        end
      end
      return w
    end
    step(2)
    local text,runs=captionFor("text"),captionFor("rich")
    generatedCallback(world,text)
    generatedCallback(world,runs)
    for j,weight in ipairs({25,50,75}) do
      formats[1]=(100<<8) | (weight<<17) | (100<<24)
      step(0x100002,nil,2540+j)
      for _,w in ipairs({text,runs}) do
        assert(w:GetFont().OutlineSettings.OutlineSize==1+j)
        assert(math.abs(w.applied-.72)<.00001 and w.bottom,"thickness reset live spacing")
      end
      assert(text.refits==j,"a width-fitted label needs one layout update per thickness edit")
    end
    for j,edit in ipairs({{0,7,100},{0,-4,150},{110,-4,150},{115,-4,150},{115,3,100},{0,8,100}}) do
      local size,tracking,lines=table.unpack(edit)
      formats[1]=size | ((tracking+100)<<8) | (lines<<24)
      step(0x100002,nil,2550+j)
      for _,w in ipairs({text,runs}) do
        local expected=.9*.8*lines/100
        checkHeight(w,expected)
        assert(math.abs(w.applied-expected)<.00001 and w.bottom==(lines==100),
            "live line spacing differs from a rebuilt label despite correct UMG fields")
        assert(w.drawnSpacing==15+tracking,"live wrapping still uses previous tracking")
        local fresh=captionFor(w==text and "text" or "rich")
        generatedCallback(world,fresh)
        assert(fresh.drawnSpacing==w.drawnSpacing and fresh.applied==w.applied and fresh.bottom==w.bottom,
            "live edit and fresh caption diverged")
        fresh.dead=true
      end
      assert(text.bWrapFrozen and text.ShrinkWrapWidth==130 and runs.ShrinkWrapWidth==130)
      local refits=text.refits
      step(0x100002,nil,2550+j)
      assert(text.refits==refits,"refit repeated on idle update")
    end
    formats[1]=nil
    step(2,nil,2557)
    for _,w in ipairs({text,runs}) do
      assert(w.drawnSpacing==15 and math.abs(w.applied-.72)<.00001 and w.bottom)
    end
    step(0)
    for _,w in ipairs({text,runs}) do
      assert(math.abs(w.applied-.9)<.00001 and w.bottom,"reset lost native line spacing")
    end
  end
  do
    local w=makeRow("Truthfinder's Warrant",18,0).Text_Name
    step(2)
    generatedCallback(world,w)
    checkHeight(w,.8)
    -- The page finishes styling the row after the preparation delegate.
    -- Subsequent edits must be relative to those finished metrics.
    w.LineHeightPercentage,w.ApplyLineHeightToBottomLine=.875,false
    w:GetFont().Size=16
    step(2)
    for j,edit in ipairs({{0,7,0,100},{100,7,30,100},{105,7,30,100},{110,7,30,100},
                          {110,7,30,150},{110,7,10,150},{110,7,10,100},{0,7,10,100}}) do
      local size,tracking,weight,lines=table.unpack(edit)
      formats[1]=size | ((tracking+100)<<8) | (weight<<17) | (lines<<24)
      step(0x100002,nil,2600+j)
      checkHeight(w,.875*lines/100)
      assert(w:GetFont().Size==(size==0 and 16 or 16*size/100),"preparation overwrote a later size")
      assert(not w.ApplyLineHeightToBottomLine)
    end
    formats[1]=nil
    step(2,nil,2610)
    checkHeight(w,.875)
    assert(not w.ApplyLineHeightToBottomLine)
    step(0)
    checkHeight(w,.875)
    assert(w:GetFont().Size==16)
  end
  -- The open page must also receive the 100% correction if the native
  -- setters become ready after the edit. Do not wait for a new entry.
  UE.EWidgetPixelSnapping={Inherit=0,Disabled=1,SnapToPixel=2}
  store.Text_Name.PixelSnapping,store.Text_Name.paintSnap=0,0
  layoutStatus=0
  step(2)
  checkHeight(store.Text_Name,1)
  assert(store.Text_Name.paintSnap==0)
  formats[1]=(107 << 8) | (100 << 24)
  step(0x100002,nil,2521)
  assert(store.Text_Name:GetFont().LetterSpacing==12)
  local refreshed=store.Text_Name.refreshes
  layoutStatus=1
  ticker.fn(ticker,.01)
  checkHeight(store.Text_Name,.8)
  assert(store.Text_Name.paintSnap==2,"cold menu kept inherited snapping")
  step(0x100002,nil,2521)
  assert(store.Text_Name.refreshes==refreshed)
  store.Text_Name.paintSnap=0
  generatedCallback(world,store)
  checkHeight(store.Text_Name,.8)
  assert(store.Text_Name.paintSnap==2,"recycled entry lost live snapping")
  formats[1]=nil
  step(0)
  assert(store.Text_Name.paintSnap==0 and store.Text_Name.PixelSnapping==0)
  store.Text_Name.PixelSnapping,UE.EWidgetPixelSnapping=nil,nil
  -- File and bundled faces can have different reference point sizes.
  -- Do not compound the adjustment or erase a later game edit on reset.
  originals[0].LegacyFontSize,custom.LegacyFontSize=12,24
  step(5,"C:/Windows/Fonts/georgia.ttf",3001)
  checkHeight(store.Text_Name,4/3)
  store.Text_Name.LineHeightPercentage=1.5
  step(0)
  checkHeight(store.Text_Name,1.5)
  originals[0].LegacyFontSize,custom.LegacyFontSize=nil,nil
  store.Text_Name.LineHeightPercentage=1
  -- All five roles can share one file without sharing the original
  -- role's baseline distance. Measure each distinct object only once.
  advances[originals[2]],advances[originals[3]]=14,22
  local labels={}
  for i=1,5 do
    local w=widget("text",(i-1)%4)
    w.LineHeightPercentage,w.ApplyLineHeightToBottomLine=1,true
    w:GetFont().FontObject=i==5 and common[6] or originals[i-1]
    children[9+i],labels[i]=w,w
  end
  calls=0
  step(0x55555,"D:/Fonts/Same.ttf",3002)
  for i,w in ipairs(labels) do
    checkHeight(w,advances[i==5 and common[6] or originals[i-1]]/24)
    assert(w:GetFont().FontObject==custom and w.ApplyLineHeightToBottomLine)
  end
  assert(calls==12)
  step(0)
  for i,w in ipairs(labels) do
    checkHeight(w,1)
    children[9+i]=nil
  end
  -- ShrinkThenWrap can hide the actual size behind a fixed tile. Both
  -- Font and GetDesiredSize stay unchanged when the game fits to its minimum.
  for _,overridden in ipairs({true,false}) do
    local row=makeRow("Truthfinder's Warrant",32,0)
    local w=row.Text_Name
    w.OverFlowStrategy,w.ShrinkWrapWidth=UE.EOverFlowStrategy.ShrinkThenWrap,150
    w.bWrapFrozen,w.bOverride_MinSize,w.OverrideMinSize=true,overridden,overridden and 24 or 10
    w.DefaultMinSize=24
    w.activeMin=24
    function w:SetShrinkWrapWidth(value)
      if self.ShrinkWrapWidth==value then return end
      self.ShrinkWrapWidth=value
      self.activeMin=self.bOverride_MinSize and self.OverrideMinSize or self.DefaultMinSize
    end
    function w:ForceLayoutPrepass()
      assert(self.ShrinkWrapWidth==150,"a wrapped label lost its width")
      local size=self:GetFont().Size
      self.drawn=self.OverFlowStrategy==3 and math.min(size,math.max(13,self.activeMin)) or size
      self.advance=self.drawn*self.LineHeightPercentage*(self:GetFont().FontObject==originals[1] and 20 or 16)
    end
    function w:GetDesiredSize() return {X=150,Y=64} end
    for j,percent in ipairs({100,115,99,100}) do
      formats[1]=(1<<35) | (100<<8) | (100<<24) | percent
      step(0x100002,nil,3300+j)
      if j==1 then
        generatedCallback(world,row)
        assert(w.drawn>24,"the original minimum cancelled matching")
        -- Reusing the entry can restore only the original minimum.
        w.activeMin=24
        if overridden then w.OverrideMinSize=24 else w.bOverride_MinSize=false end
        generatedCallback(world,row)
      end
      assert(math.abs(w.drawn-24*interToGaramond*percent/100)<.01,
          ("minimum stayed at %g, requested %g"):format(w.drawn,w:GetFont().Size))
      assert(math.abs(w.advance-24*16*percent/100)<.01,"matched size changed the distance between lines")
      assert(w.ShrinkWrapWidth==150 and w.Justification==0 and w.LeftAlignIfMultiLine)
    end
    formats[1]=nil
    step(2,nil,3305)
    assert(w:GetFont().Size==32 and w.drawn==24 and w.ShrinkWrapWidth==150)
    checkHeight(w,.8)
    step(0)
    assert(w:GetFont().Size==32 and w.OverrideMinSize==(overridden and 24 or 10))
    assert(w.bOverride_MinSize==overridden and w.bWrapFrozen and w.OverFlowStrategy==3)
    checkHeight(w,1)
  end
  -- The opening event must publish matched lettering and line advance
  -- together, including when a second line needs the native wrap width.
  do
    local ratio=interToGaramond
    local row=makeRow("Evidence Board",18,0)
    local w=row.Text_Name
    w.ShrinkWrapWidth=150
    function w:SetShrinkWrapWidth(width) self.ShrinkWrapWidth=width end
    for j,percent in ipairs({100,115,100}) do
      formats[1]=(1<<35) | (100<<8) | (100<<24) | percent
      step(0x100002,nil,3200+j)
      if j==1 then generatedCallback(world,row) end
      checkHeight(w,.8/ratio)
      assert(math.abs(w:GetFont().Size-18*ratio*percent/100)<.0001)
      assert(w.ShrinkWrapWidth==150 and w.Justification==0 and w.LeftAlignIfMultiLine)
    end
    formats[1]=nil
    step(0)
    checkHeight(w,1)
    assert(w:GetFont().Size==18 and w.ShrinkWrapWidth==150)
  end
  -- Model a narrow face using half the reference point size. The game
  -- fits at 24px before it wraps, regardless of the authored font size.
  do
    local create=UE.NewObject
    local original,target=originals[0],originals[1]
    original.LegacyFontSize,target.LegacyFontSize=18,9
    local widths={
      ["Truthfinder's Warrant"]={240,112}, ["Truthfinder's"]={143,69}, Warrant={90,40},
      ["Evidence Board"]={175,104}, Evidence={98,62}, Board={71,38},
      ["Argent Port"]={127,118}, Argent={75,67}, Port={44,44},
      ["City Events"]={126,107}, City={44,43}, Events={76,58},
      ["City Affairs"]={124,109}, Affairs={74,62},
      ["One line"]={104,123}, One={43,54}, line={54,62},
      Grab={55,48}, Inspect={85,78}, Observe={106,94}, Jump={60,42}, ["Summon Mount"]={182,160},
      Summon={95,88}, Mount={80,67}, Store={70,67}, Revelation={136,91},
      ["Function Wheel"]={187,151}, Function={89,88}, Wheel={81,58}
    }
    local probe,copies,cold=nil,0,0
    UE.NewObject=function(class,outer)
      if class==UE.UFont then
        probe=widget("font")
        copies=copies+1
        return probe
      end
      if class~=UE.UCanvas then return create(class,outer) end
      return {K2_TextSize=function(_,face,text)
        local ink=widths[text]
        local x=ink and (face==probe and ink[1]*2 or face==original and ink[1] or ink[2]/2) or 0
        if cold>0 and text=="Argent Port" and face==original then x,cold=0,cold-1 end
        local height=face==probe and 58 or face==original and 29 or 16
        return {X=x,Y=height*(text:find("\n",1,true) and 2 or 1)}
      end}
    end
    local row=makeRow("",24,0)
    local w=row.Text_Name
    w.caption="Truthfinder's Warrant"
    w.OverFlowStrategy,w.ShrinkWrapWidth,w.OverrideMinSize,w.bOverride_MinSize=3,150,24,true
    w.RenderTransform={Translation={X=3,Y=9}}
    function w:GetText() return self.caption end
    function w:SetRenderTranslation(pos) self.RenderTransform.Translation=pos end
    function w:SetShrinkWrapWidth(width) self.ShrinkWrapWidth=width end
    function w:GetDesiredSize() return {X=150,Y=64} end
    function w:ForceLayoutPrepass()
      local index=self:GetFont().FontObject==original and 1 or 2
      local points=self:GetFont().Size
      if self.OverFlowStrategy==3 or self.OverFlowStrategy==1 then points=math.min(points,math.max(self.OverrideMinSize*.75,
          self.ShrinkWrapWidth*18/widths[self.caption][index])) end
      self.drawn=points
      local full=widths[self.caption][index]*points/18
      local word=widths[self.caption:match("^%S+")][index]*points/18
      self.lines=(self.OverFlowStrategy<=1 or full<=self.ShrinkWrapWidth+.01) and 1 or word<=self.ShrinkWrapWidth and 2 or 3
    end
    local match=(1<<35) | (100<<8) | (100<<24)
    local ratio=interToGaramond
    -- Centered line boxes in Slate units, using the original and selected
    -- faces' ascents and the same final line advance on both sides.
    local function baselineShift(points)
      local oldAscent=29/36+364/1000*96/72
      local newAscent=16/18+355/1000*96/72
      return math.floor(points*(oldAscent-ratio*newAscent)+.5)
    end
    formats[1]=match
    step(0x100002,nil,3250)
    -- The same game width and minimum are shared by the HUD's rich
    -- action hints and the Esc menu's plain captions. The new font must
    -- not choose another point size while fitting the same words.
    local hint=widget("rich",0)
    hint.bOverrideDefaultStyle=true
    hint.DefaultTextStyleOverride.Font={Size=21,FontObject=target,LetterSpacing=0}
    hint.LineHeightPercentage,hint.ApplyLineHeightToBottomLine=1,true
    hint.RenderTransform,hint.SetRenderTranslation={Translation={X=12,Y=0}},w.SetRenderTranslation
    function hint:SetDefaultFont(f) self.DefaultTextStyleOverride.Font=f end
    function hint:RefreshTextLayout() self.RenderTransform.Translation.Y=0 end
    hint.bOverrideFontSize,hint.OverrideFontSize=false,10
    function hint:RefreshLocalizedResources()
      self:GetFont().FontObject=map[0]
      self.bOverrideFontSize,self.OverrideFontSize=true,18
    end
    hint.OverFlowStrategy,hint.ShrinkWrapWidth,hint.OverrideMinSize,hint.bOverride_MinSize=3,150,24,true
    -- The constructed rich block retains the shrink policy it was
    -- created with. The width setter only updates the width, even
    -- when the UMG minimum and strategy read back their new values.
    hint.GetText=w.GetText
    hint.WrapTextAt,hint.liveWrap=0,0
    hint.cachedStrategy,hint.cachedMinimum=3,24
    function hint:SetShrinkWrapWidth(width)
      if width==self.ShrinkWrapWidth then return end
      self.ShrinkWrapWidth=width
      self.liveWrap=0
    end
    function hint:ForceLayoutPrepass()
      local points=self.bOverrideFontSize and self.OverrideFontSize or self:GetFont().Size
      local full=widths[self.caption][2]*points/18
      if self.cachedStrategy==3 and full>self.ShrinkWrapWidth then
        points=math.max(self.cachedMinimum*.75,points*self.ShrinkWrapWidth/full)
      end
      self.drawn=points
      local wrap=self.liveWrap>0 and self.liveWrap or self.ShrinkWrapWidth
      self.lines=(widths[self.caption][2]*points/18<=wrap) and 1 or 2
    end
    for _,caption in ipairs({"Grab","Inspect","Jump","Summon Mount","Function Wheel","Grab"}) do
      hint.caption=caption
      generatedCallback(world,hint)
      local wrapped=caption=="Summon Mount" or caption=="Function Wheel"
      assert(math.abs(hint.drawn-(wrapped and 18 or 21)*ratio)<.0001,
          caption.." was refitted by the replacement face at "..tostring(hint.drawn))
      assert(hint.lines==(wrapped and 2 or 1),caption.." drew "..tostring(hint.lines).." lines")
      assert(math.abs(hint.OverrideMinSize*72/96-hint.drawn)<.001,caption.." minimum is in the wrong units")
      assert(hint.RenderTransform.Translation.X==12 and hint.RenderTransform.Translation.Y==
          baselineShift(wrapped and 18 or 21),caption.." shifted vertically")
    end
    local inherited=widget("rich",0)
    -- A mouse-action slot may still have the width of its shorter
    -- command. It must not reduce the next one-word prompt on Refresh.
    do
      local action=operation.UMG_CommonActionEntry_Operation6
      local previous=action.Text_Name
      local label=widget("text",0)
      label:GetFont().Size,label:GetFont().LetterSpacing=21,0
      label.OverFlowStrategy,label.ShrinkWrapWidth,label.OverrideMinSize,label.bOverride_MinSize=3,100,24,true
      label.GetText,label.SetShrinkWrapWidth,label.ForceLayoutPrepass=w.GetText,hint.SetShrinkWrapWidth,hint.ForceLayoutPrepass
      label.cachedStrategy,label.cachedMinimum=3,24
      label.liveWrap=0
      label.caption="Grab"
      action.Text_Name=label
      generatedCallback(world,operation)
      assert(math.abs(label.drawn-21*ratio)<.001)
      label.caption="Observe"
      ticker.fn(ticker,.004)
      assert(math.abs(label.drawn-21*ratio)<.001,"Observe was shrunk to fit the preceding action")
      step(0x100002,nil,3249)
      assert(math.abs(label.drawn-21*ratio)<.001,"Refresh shrank Observe")
      for i,p in ipairs({125,75,100}) do
        formats[1]=match | p
        step(0x100002,nil,3249+i)
        assert(math.abs(label.drawn-21*ratio*p/100)<.001,"Observe lost the Size setting")
      end
      formats[1]=match
      step(0x100002,nil,3253)
      label.caption="Grab"
      generatedCallback(world,operation)
      assert(label.ShrinkWrapWidth==100,"short prompt retained expanded width")
      action.Text_Name=previous
      label.dead=true
    end
    inherited.DefaultTextStyle={Font={Size=21,FontObject=target}}
    inherited.bOverrideFontSize,inherited.OverrideFontSize=false,10
    inherited.GetText,inherited.SetShrinkWrapWidth,inherited.ForceLayoutPrepass=hint.GetText,hint.SetShrinkWrapWidth,hint.ForceLayoutPrepass
    inherited.OverFlowStrategy,inherited.ShrinkWrapWidth,inherited.OverrideMinSize,inherited.bOverride_MinSize=3,150,24,true
    inherited.cachedStrategy,inherited.cachedMinimum=3,24
    inherited.WrapTextAt,inherited.liveWrap=147,147
    inherited.caption="Function Wheel"
    generatedCallback(world,inherited)
    assert(inherited.drawn==math.floor(18*ratio+.5) and inherited.lines==2)
    -- Some rich widgets have a local style and a distinct SP override.
    -- The constructed run uses the local font until the next localization.
    local explicit=widget("rich",0)
    explicit.bOverrideDefaultStyle,explicit.bOverrideFontSize,explicit.OverrideFontSize=true,true,21
    explicit.DefaultTextStyleOverride.Font={Size=16,FontObject=target,LetterSpacing=0}
    explicit.caption,explicit.GetText="Summon Mount",hint.GetText
    explicit.SetDefaultFont,explicit.SetShrinkWrapWidth=hint.SetDefaultFont,hint.SetShrinkWrapWidth
    explicit.OverFlowStrategy,explicit.ShrinkWrapWidth,explicit.OverrideMinSize,explicit.bOverride_MinSize=3,150,24,true
    explicit.WrapTextAt,explicit.liveWrap=0,0
    function explicit:RefreshLocalizedResources()
      self:GetFont().FontObject=map[0]
      self.OverrideFontSize,self:GetFont().Size=18,18
    end
    function explicit:ForceLayoutPrepass()
      self.drawn=self:GetFont().Size
    end
    generatedCallback(world,explicit)
    assert(explicit.drawn==math.floor(18*ratio+.5) and explicit.drawn==explicit.OverrideFontSize,
        "rich run still uses the dormant size")
    hint.caption="Function Wheel"
    generatedCallback(world,hint)
    for rev=1,2 do
      step(0x100002,nil,32500+rev)
      assert(hint.lines==2 and math.abs(hint.drawn-18*ratio)<.0001 and hint.liveWrap==150,
          "refresh changed a local two-line caption")
      assert(not hint.bOverrideFontSize and hint.OverrideFontSize==10)
      assert(inherited.lines==2 and inherited.drawn==math.floor(18*ratio+.5))
      assert(explicit.drawn==inherited.drawn and explicit.OverrideFontSize==inherited.drawn)
    end
    -- SP can republish the shrink budget as the wrap width during its
    -- prepass. A later check must never adopt that value as our target.
    local prepass=hint.ForceLayoutPrepass
    function hint:ForceLayoutPrepass()
      prepass(self)
      self.WrapTextAt,self.liveWrap=self.ShrinkWrapWidth,self.ShrinkWrapWidth
    end
    for rev,p in ipairs({140,140,110,100,150}) do
      formats[1]=match | p
      step(0x100002,nil,32510+rev)
      local budget=math.max(150,widths.Function[2]*ratio*p/100+1)
      assert(math.abs(hint.liveWrap-budget)<.001 and hint.WrapTextAt==hint.liveWrap,
          "prepass replaced the two-line wrap budget")
      assert(math.abs(hint.drawn-18*ratio*p/100)<.001 and hint.lines==2,"stale HUD size")
    end
    hint.ForceLayoutPrepass=prepass
    formats[1]=match
    step(0x100002,nil,32516)
    hint.caption="Grab"
    generatedCallback(world,hint)
    local single=makeRow("Inspect",21,0).Text_Name
    single.caption="Inspect"
    single.OverFlowStrategy,single.ShrinkWrapWidth,single.OverrideMinSize,single.bOverride_MinSize=1,100,24,true
    single:GetFont().LetterSpacing=0
    single.GetText,single.SetShrinkWrapWidth,single.ForceLayoutPrepass=w.GetText,w.SetShrinkWrapWidth,w.ForceLayoutPrepass
    generatedCallback(world,single)
    assert(single.OverFlowStrategy==0 and math.abs(single.drawn-21*ratio)<.0001)
    -- Same native setter on a plain, recycled Esc tile. A wider face
    -- must not split City Events, or merge the two Evidence Board lines.
    local tile=makeRow("",24,0).Text_Name
    tile:GetFont().LetterSpacing=0
    tile.OverFlowStrategy,tile.ShrinkWrapWidth,tile.OverrideMinSize,tile.bOverride_MinSize=3,150,24,true
    tile.WrapTextAt,tile.liveWrap,tile.cachedStrategy,tile.cachedMinimum=0,0,3,24
    tile.GetText,tile.SetShrinkWrapWidth,tile.ForceLayoutPrepass=w.GetText,hint.SetShrinkWrapWidth,hint.ForceLayoutPrepass
    for _,caption in ipairs({"City Events","Evidence Board","City Affairs","Truthfinder's Warrant","Argent Port"}) do
      tile.caption=caption
      generatedCallback(world,tile)
      local wrapped=caption=="Truthfinder's Warrant" or caption=="Evidence Board"
      local originalFit=wrapped and 18 or math.min(24,150*18/widths[caption][1])
      assert(tile.lines==(wrapped and 2 or 1) and math.abs(tile.drawn-originalFit*ratio)<.0001,caption)
    end
    w:GetFont().LetterSpacing=0
    -- Simulate a cold first measurement on a recycled menu button.
    cold,w.caption=1,"Argent Port"
    generatedCallback(world,row)
    assert(cold==0 and w.OverFlowStrategy==3)
    generatedCallback(world,row)
    assert(w.OverFlowStrategy==0 and w.lines==1)
    for _,caption in ipairs({"Store","Revelation","Store"}) do
      w.caption=caption
      generatedCallback(world,row)
      local expected=caption=="Store" and 24 or 150*18/136
      assert(math.abs(w.drawn-expected*ratio)<.0001,caption.." lost its original fit")
    end
    for _,caption in ipairs({"Truthfinder's Warrant","Evidence Board","Argent Port","City Events","City Affairs","One line","Evidence Board"}) do
      w.caption=caption
      generatedCallback(world,row)
      local wrapped=caption=="Truthfinder's Warrant" or caption=="Evidence Board"
      assert(w.lines==(wrapped and 2 or 1),caption.." drew "..tostring(w.lines).." lines")
      assert(w.ShrinkWrapWidth<=150 and (wrapped or w.ShrinkWrapWidth==150))
      local originalFit=wrapped and 18 or math.min(24,150*18/widths[caption][1])
      assert(math.abs(w.drawn-originalFit*ratio)<.0001)
      assert(w.RenderTransform.Translation.X==3 and w.RenderTransform.Translation.Y==9+baselineShift(originalFit))
      assert(w.caption==caption and w.Justification==0 and w.LeftAlignIfMultiLine)
    end
    for j,p in ipairs({150,100,99,101,100}) do
      formats[1]=match | p
      step(0x100002,nil,3250+j)
      assert(w.lines==2 and (p~=150 or w.ShrinkWrapWidth==150))
      assert(math.abs(w.drawn-18*ratio*p/100)<.0001)
      assert(w.RenderTransform.Translation.Y==9+baselineShift(18*p/100),"baseline drift on Size edit")
      assert(hint.RenderTransform.Translation.Y==baselineShift(21*p/100),"rich text rebuild lost baseline")
      assert(math.abs(hint.OverrideMinSize*.75-hint.drawn)<.001 and hint.lines==1)
      assert(inherited.drawn==math.floor(18*ratio*p/100+.5) and inherited.lines==2)
      assert(explicit.drawn==inherited.drawn and explicit.OverrideFontSize==inherited.drawn)
    end
    w.RenderTransform.Translation.X=11
    formats[1]=nil
    step(2,nil,3260)
    assert(w.ShrinkWrapWidth==150 and w.OverrideMinSize==24 and w:GetFont().Size==24)
    assert(w.RenderTransform.Translation.X==11 and w.RenderTransform.Translation.Y==9)
    formats[1]=match
    step(0x100002,nil,3261)
    w.RenderTransform.Translation.Y=37
    formats[1]=nil
    step(0)
    assert(w.RenderTransform.Translation.Y==37,"reset overwrote a game animation")
    assert(w.ShrinkWrapWidth==150 and w.OverrideMinSize==24 and w:GetFont().Size==24)
    assert(hint:GetFont().Size==21 and hint.OverFlowStrategy==3 and hint.OverrideMinSize==24 and hint.ShrinkWrapWidth==150)
    assert(not hint.bOverrideFontSize and hint.OverrideFontSize==10)
    assert(hint.cachedStrategy==3 and hint.cachedMinimum==24 and inherited.cachedStrategy==3 and inherited.cachedMinimum==24)
    assert(hint.WrapTextAt==0 and hint.liveWrap==0 and inherited.WrapTextAt==147 and inherited.liveWrap==147)
    assert(not inherited.bOverrideFontSize and inherited.OverrideFontSize==10 and inherited.ShrinkWrapWidth==150)
    assert(explicit.bOverrideFontSize and explicit.OverrideFontSize==21 and explicit:GetFont().Size==16)
    assert(hint.RenderTransform.Translation.X==12 and hint.RenderTransform.Translation.Y==0)
    assert(single:GetFont().Size==21 and single.OverFlowStrategy==1 and single.ShrinkWrapWidth==100)
    assert(tile:GetFont().Size==24 and tile.ShrinkWrapWidth==150 and tile.WrapTextAt==0 and tile.liveWrap==0)
    -- A constructed SP block can ignore Slate's wrap setting at paint
    -- time and shrink the entire phrase to fit the original slot.
    do
      local function paintCaption(self)
        local longest=0
        for line in self.caption:gmatch("[^\n]+") do longest=math.max(longest,widths[line][2]) end
        self.drawn=math.min(self:GetFont().Size,math.max(18,150*18/longest))
        self.lines=self.caption:find("\n") and 2 or 1
      end
      for _,label in ipairs({hint,tile}) do
        function label:SetText(text) self.caption=text end
        label.ForceLayoutPrepass=paintCaption
      end
      hint.caption,tile.caption="Summon Mount","Truthfinder's Warrant"
      local action=operation.UMG_CommonActionEntry_Operation6
      local previous=action.Text_Name
      action.Text_Name=hint
      formats[1]=match
      step(0x100002,nil,3270)
      generatedCallback(world,operation)
      generatedCallback(world,tile)
      for i,p in ipairs({100,125,125}) do
        formats[1]=match | p
        step(0x100002,nil,3270+i)
        assert(hint.lines==2 and tile.lines==2,"SP ignored Slate wrapping")
        assert(math.abs(hint.drawn-18*ratio*p/100)<.001,"HUD shrank the entire phrase")
        local word=widths.Summon[2]*hint.drawn/18
        local joined=widths["Summon Mount"][2]*math.min(21,hint.drawn)/18
        assert(math.abs(hint.liveWrap-hint.ShrinkWrapWidth)<.001 and hint.liveWrap>=word and hint.liveWrap<joined,
            "HUD width would allow a one-line frame after resizing or refresh")
      end
      hint.caption,tile.caption="Function Wheel","City Events"
      generatedCallback(world,hint)
      generatedCallback(world,tile)
      assert(hint.caption=="Function\nWheel" and tile.caption=="City Events")
      local stableY=hint.RenderTransform.Translation.Y
      local measuredY
      function hint:ForceLayoutPrepass()
        measuredY=measuredY or self.RenderTransform.Translation.Y
        paintCaption(self)
      end
      -- A later HUD update writes the unbroken action name and original
      -- style without sending another entry-generated event.
      ticker.fn(ticker,.6)
      local applyFont=hint.SetDefaultFont
      measuredY=nil
      local stockWrite=false
      function hint:SetDefaultFont(f)
        if f.Size==21 then stockWrite=true end
        applyFont(self,f)
      end
      hint.caption="Function Wheel"
      hint:GetFont().Size=21
      -- Inspect the very first layout, before either a notification or
      -- FastTick can put the newline back. Both layers must wrap it.
      local full=widths[hint.caption][2]*hint:GetFont().Size/18
      assert(hint.ShrinkWrapWidth<full and hint.liveWrap>0 and hint.liveWrap<full,
          "unbroken HUD caption can flash on a single line")
      assert(hint.ShrinkWrapWidth>=widths.Function[2]*ratio*1.25,"longest line would shrink")
      ticker.fn(ticker,.004)
      hint.SetDefaultFont=applyFont
      assert(not stockWrite,"republishing the same prompt wrote the unstyled font")
      assert(measuredY==stableY and hint.RenderTransform.Translation.Y==stableY,
          "prompt measured at "..tostring(measuredY).." before moving to "..stableY)
      local rebuild=hint.RefreshTextLayout
      local rebuilds=0
      function hint:RefreshTextLayout() rebuilds=rebuilds+1 rebuild(self) end
      hint.caption="Function Wheel"
      ticker.fn(ticker,.004)
      assert(rebuilds==0 and hint.RenderTransform.Translation.Y==stableY,"same words reset the HUD baseline")
      hint.RefreshTextLayout=rebuild
      hint.RenderTransform.Translation.Y=0
      ticker.fn(ticker,.004)
      assert(hint.RenderTransform.Translation.Y==stableY,"late translation reset survived the frame")
      assert(hint.caption=="Function\nWheel" and math.abs(hint.drawn-18*ratio*1.25)<.001,
          "HUD waited for the background pass")
      -- Native wrapping includes the separating space in the first
      -- line's advance. An explicit newline omits it and moves the row.
      hint.MinDesiredWidth=7
      function hint:SetMinDesiredWidth(width) self.MinDesiredWidth=width end
      function hint:GetDesiredSize()
        if self.caption=="" then return {X=self.MinDesiredWidth,Y=0} end
        return {X=math.max(self.MinDesiredWidth,self.desiredWidth),Y=self.drawn*self.lines}
      end
      local writes=0
      function hint:SetText(text) writes=writes+1 self.caption=text end
      function hint:ForceLayoutPrepass()
        local explicit=self.caption:find("\n")
        local size=self:GetFont().Size
        local text=self.caption:gsub("\n"," ")
        local width=widths[text][2]*size/18
        local wraps=not self.collapse and self.liveWrap>0 and width>self.liveWrap
        self.lines=(explicit or wraps) and 2 or 1
        self.drawn=(not explicit and self.shrink) and size*.75 or size
        local word=widths[self.caption:match("^%S+")][2]*size/18
        self.desiredWidth=explicit and word or wraps and word+6 or width
      end
      hint.caption="Summon Mount"
      generatedCallback(world,hint)
      for _,text in ipairs({"Function Wheel","Summon Mount"}) do
        hint.caption=text
        generatedCallback(world,hint)
        local x=hint.desiredWidth
        local before=writes
        hint.caption=""
        ticker.fn(ticker,.004)
        assert(hint.MinDesiredWidth==x,"cleared two-line prompt lost its measured width")
        -- Reusing the same panel can restore just the stock width while
        -- the game is changing the other actions.
        local passes,width=operation.passes,hint.ShrinkWrapWidth
        hint.caption=text
        hint.ShrinkWrapWidth,hint.WrapTextAt,hint.liveWrap=150,0,0
        generatedCallback(world,operation)
        assert(operation.passes==passes,"pooled list forced another panel prepass")
        assert(writes==before and hint.ShrinkWrapWidth==width and hint.MinDesiredWidth==x,
            "reused two-line prompt discarded its fit")
        hint.ShrinkWrapWidth,hint.WrapTextAt,hint.liveWrap=150,0,0
        ticker.fn(ticker,.004)
        assert(hint.ShrinkWrapWidth==width and hint.liveWrap==width and hint.lines==2 and operation.passes==passes,
            "silent width reset survived jump or forced another panel prepass")
        hint.WrapTextAt,hint.liveWrap=0,0
        ticker.fn(ticker,.004)
        assert(hint.liveWrap==width and hint.lines==2,"silent Slate wrap reset survived landing")
        for i=1,3 do
          hint.caption=text
          hint:ForceLayoutPrepass()
          assert(hint.lines==2 and hint.desiredWidth==x,"HUD moved sideways before its next tick")
          ticker.fn(ticker,.004)
          assert(hint.desiredWidth==x and writes==before,"stable soft wrap was rewritten")
        end
      end
      -- Keep the explicit break if SP collapses or shrinks the natural wrap.
      hint.collapse,hint.caption=true,"Function Wheel"
      generatedCallback(world,hint)
      assert(hint.caption=="Function\nWheel" and hint.lines==2)
      assert(hint.MinDesiredWidth==hint.desiredWidth,"explicit break inherited another prompt's width")
      hint.collapse,hint.shrink,hint.caption=false,true,"Summon Mount"
      generatedCallback(world,hint)
      assert(hint.caption=="Summon\nMount" and math.abs(hint.drawn-18*ratio*1.25)<.001)
      hint.GetDesiredSize,hint.ForceLayoutPrepass=nil,paintCaption
      hint.caption="Function Wheel"
      generatedCallback(world,hint)
      tile.TextDelegate={IsBound=function() return true end}
      function tile:ForceLayoutPrepass()
        self.drawn=self:GetFont().Size
        self.lines=widths[self.caption][2]*self.drawn/18>self.ShrinkWrapWidth and 2 or 1
      end
      tile.caption="Truthfinder's Warrant"
      local button=makeRow("",24,0)
      button.Text_Name=tile
      function button:GetClass() return {GetName=function() return "UMG_MainMenu_CoreFuncEntry_Small_C" end} end
      generatedCallback(world,button)
      assert(tile.caption=="Truthfinder's Warrant","edited a bound caption")
      assert(tile.ShrinkWrapWidth<=150 and tile.lines==2,"bound menu entry expanded to the whole phrase")
      tile.caption="Evidence Board"
      generatedCallback(world,button)
      assert(tile.lines==2 and tile.caption=="Evidence Board","narrower bound title merged")
      tile.caption="City Events"
      generatedCallback(world,button)
      assert(tile.lines==1,"short title kept the previous break")
      tile.ForceLayoutPrepass=paintCaption
      button.dead=true
      tile.TextDelegate=nil
      tile.caption="Evidence Board"
      generatedCallback(world,tile)
      assert(tile.caption=="Evidence\nBoard")
      tile.caption="Argent Port"
      formats[1]=nil
      step(0)
      assert(hint.caption=="Function Wheel" and tile.caption=="Argent Port")
      assert(hint.ShrinkWrapWidth==150 and hint.liveWrap==0,"HUD retained the temporary line width")
      assert(hint.MinDesiredWidth==7,"HUD retained its minimum width after disabling fonts")
      hint.MinDesiredWidth,hint.SetMinDesiredWidth=nil,nil
      action.Text_Name=previous
      for _,label in ipairs({hint,tile}) do
        label.SetText,label.ForceLayoutPrepass=nil,prepass
      end
    end
    -- On a live rebind SP can expose the previous localized fit while
    -- restoring the profile. A newly constructed button still starts at
    -- 24pt. A refresh or face switch must produce the same first prepass.
    do
      local function button()
        local label=makeRow("Store",24,0).Text_Name
        label.OverFlowStrategy,label.ShrinkWrapWidth,label.OverrideMinSize,label.bOverride_MinSize=3,150,24,true
        label:GetFont().LetterSpacing=0
        label.caption="Store"
        label.SetShrinkWrapWidth,label.ForceLayoutPrepass=w.SetShrinkWrapWidth,w.ForceLayoutPrepass
        function label:RefreshLocalizedResources()
          local font=self:GetFont()
          font.FontObject=map[0]
          if map[0]==original and self.restoring then font.Size=18 end
        end
        return label
      end
      formats[1]=match
      step(0x100002,nil,3280)
      local visible=button()
      generatedCallback(world,visible)
      function visible:ForceLayoutPrepass()
        w.ForceLayoutPrepass(self)
        if self.restoring and map[0]==original then self:GetFont().Size=18 end
      end
      visible.restoring=true
      for j,face in ipairs({2,3,2,2}) do
        step(0x100000 | face,nil,3280+j)
        local fresh=button()
        generatedCallback(world,fresh)
        assert(visible.drawn==fresh.drawn,("live face %d rendered at %g, reopen at %g"):format(face,visible.drawn,fresh.drawn))
        fresh.dead=true
      end
      visible.restoring=false
      visible:GetFont().Size=27 -- a real edit by the game takes precedence
      step(0x100002,nil,3285)
      assert(math.abs(visible.drawn-27*ratio)<.0001)
      formats[1]=nil
      step(0)
      assert(visible:GetFont().Size==27)
      visible.dead=true
      -- No matching or manual size edit. Slate has a stale fit, even
      -- though UMG still reports the right size after localization.
      step(2,nil,3290)
      local cached=button()
      cached.drawn=24
      generatedCallback(world,cached)
      cached.restoring=true
      local localize=cached.RefreshLocalizedResources
      function cached:RefreshLocalizedResources()
        localize(self)
        self.cachedSize=18
      end
      function cached:SetShrinkWrapWidth(width)
        if width==self.ShrinkWrapWidth then return end
        self.ShrinkWrapWidth,self.cachedSize=width,self:GetFont().Size
      end
      function cached:ForceLayoutPrepass() self.drawn=self.cachedSize end
      for j,face in ipairs({2,3,2,2}) do
        step(face,nil,3290+j)
        assert(cached:GetFont().Size==24 and cached.drawn==24 and cached.ShrinkWrapWidth==150,
            "stale live fit when size matching is off")
      end
      step(0)
      assert(cached.drawn==24 and cached.ShrinkWrapWidth==150)
      cached.dead=true
    end
    -- Preserve the game's wrap budget until the native layout binding
    -- is ready. A missing setter must never let a caption span two tiles.
    formats[1]=match
    layoutStatus=0
    step(0x100002,nil,3296)
    hint.caption="Summon Mount"
    generatedCallback(world,hint)
    assert(hint.lines==2 and hint.ShrinkWrapWidth==150)
    layoutStatus=1
    ticker.fn(ticker,.01)
    assert(hint.lines==2 and math.abs(hint.drawn-18*ratio)<.0001 and hint.liveWrap==150)
    step(0)
    assert(hint.WrapTextAt==0 and hint.liveWrap==0 and hint.ShrinkWrapWidth==150)
    hint.noWrapSetter=true
    step(0x100002,nil,3297)
    generatedCallback(world,hint)
    assert(hint.lines==2 and hint.ShrinkWrapWidth==150)
    hint.noWrapSetter=nil
    step(0)
    assert(hint.WrapTextAt==0 and hint.ShrinkWrapWidth==150)
    -- Anonymous composites can omit the Canvas reference size. Use a
    -- private, pinned measuring face without editing either visible font.
    original.LegacyFontSize,original.FontCacheType=0,UE.EFontCacheType.Runtime
    original.CompositeFont={DefaultTypeface={Fonts={Length=function() return 1 end}}}
    formats[1]=match
    step(0x100002,nil,3262)
    assert(copies==1 and probe.LegacyFontSize==36 and original.LegacyFontSize==0 and pins==2)
    hint.caption="Summon Mount"
    generatedCallback(world,hint)
    assert(hint.lines==2 and math.abs(hint.drawn-18*ratio)<.0001)
    w.OverFlowStrategy=4
    generatedCallback(world,row)
    assert(w.lines==2 and math.abs(w.drawn-24*ratio)<.0001)
    assert(copies==1 and target.LegacyFontSize==9)
    formats[1]=nil
    step(0)
    assert(w.OverFlowStrategy==4 and w.ShrinkWrapWidth==150 and pins==0)
    original.CompositeFont,original.FontCacheType=nil,nil
    UE.NewObject=create
    original.LegacyFontSize,target.LegacyFontSize=nil,nil
  end
  -- Some canvas paths measure a single line even when given a newline.
  -- Use comparable metrics for the pair even if only one face does this.
  local canvasObject=UE.NewObject
  local oneLine={[originals[0]]=15,[originals[1]]=20}
  UE.NewObject=function(class,outer)
    if class~=UE.UCanvas then return canvasObject(class,outer) end
    return {K2_TextSize=function(_,font,text)
      local y=oneLine[font] or 0
      if font==originals[0] and text:find("\n",1,true) then y=y+16 end
      return {Y=y}
    end}
  end
  diagnostic=nil
  step(2)
  checkHeight(store.Text_Name,.75)
  assert(not diagnostic,diagnostic)
  formats[1]=(108 << 8) | (100 << 24)
  step(0x100002,nil,3003)
  checkHeight(store.Text_Name,.75)
  formats[1]=nil
  step(0)
  checkHeight(store.Text_Name,1)
  -- A failed measurement must never prevent the font swap itself.
  oneLine[originals[1]]=0
  diagnostic=nil
  step(2)
  checkHeight(store.Text_Name,1)
  assert(map[0]==originals[1] and not diagnostic)
  -- The face was still loading when the manager was bound. Recover
  -- while the menu remains open, without relocalizing its children.
  local refreshes=store.Text_Name.refreshes
  oneLine[originals[1]]=20
  ticker.fn(ticker,.016)
  checkHeight(store.Text_Name,.75)
  assert(store.Text_Name.refreshes==refreshes)
  ticker.fn(ticker,.3)
  checkHeight(store.Text_Name,.75)
  step(0)
  checkHeight(store.Text_Name,1)
  oneLine[originals[1]]=0
  step(2)
  for i=1,8 do ticker.fn(ticker,1) end
  assert(diagnostic and diagnostic:find("Default") and diagnostic:find("Serif"))
  step(0)
  diagnostic=nil
  UE.NewObject,UE.UCanvas,UE.FVector2D=newObject,nil,nil
  ui.UIManager.GetTopControllerID,ui.UIManager.GetUserWidget=nil,nil
  ui.UIManager.OnUserWidgetClassReady,ui.UIManager.WidgetPreparationOutUserWidgetByMarkID=nil,nil
  ui.FindControllerByID=findController
  formats[1],_SP.DelegateEntry,_SP.OwningGameInstance=nil,nil,nil
end
-- Styling alone must work on all five original faces and must not
-- accumulate on subsequent passes or after changing to a loose file.
for i=1,5 do
  local label=widget("text",(i-1)%4)
  children[10]=label
  local f=label:GetFont()
  f.FontObject=i==5 and common[6] or originals[i-1]
  f.Size,f.LetterSpacing,f.TypefaceFontName=20,5,"Regular"
  f.OutlineSettings={OutlineSize=0,OutlineColor={R=0,G=0,B=0,A=1}}
  label.ColorAndOpacity={SpecifiedColor={R=.8,G=.7,B=.1,A=1}}
  formats[i]=120 | (80 << 8) | (100 << 17)
  for _,mode in ipairs({0x100000,0x100000,0x100000 | (5 << (4*(i-1)))}) do
    step(mode,"C:/Windows/Fonts/georgia.ttf",55)
    assert(f.Size==24 and f.LetterSpacing==-15 and f.OutlineSettings.OutlineSize==4, i)
    assert(f.OutlineSettings.OutlineColor.G==.7 and not key.resized)
  end
  formats[i]=nil
  step(0)
  assert(f.Size==20 and f.LetterSpacing==5 and f.OutlineSettings.OutlineSize==0)
  assert(f.OutlineSettings.OutlineColor.G==0 and f.TypefaceFontName=="Regular")
  children[10]=nil
end
do
  local label=widget("text",2)
  children[10]=label
  local f=label:GetFont()
  f.TypefaceFontName="Regular"
  f.OutlineSettings={OutlineSize=0,OutlineColor={R=0,G=0,B=0,A=1}}
  label.ColorAndOpacity={SpecifiedColor={R=.9,G=.8,B=.7,A=1}}
  for _,n in ipairs({1,17,18,50,100}) do
    formats[3]=110 | (100 << 8) | (n << 17) | (100 << 24)
    step(0x100000,nil,500+n)
    assert(f.TypefaceFontName=="Regular" and f.Size==20.9)
    assert(f.OutlineSettings.OutlineSize==math.ceil(n/25) and f.OutlineSettings.OutlineColor.G==.8)
    assert(f.OutlineSettings.OutlineColor.A==n/100)
  end
  f.Size=32
  formats[3]=nil
  step(0)
  assert(f.TypefaceFontName=="Regular" and f.Size==32 and f.OutlineSettings.OutlineSize==0)
  children[10]=nil
end
local pinsApi=UnLua
for _,useManager in ipairs({true,false}) do
  UnLua=useManager and pinsApi or nil
  for i=0,3 do
    local label=widget("text",i)
    children[10]=label
    local anonymous=widget("plain")
    anonymous:GetFont().FontObject=originals[i]
    children[11]=anonymous
    for target=1,6 do
      step(target << (4*i),"C:/Windows/Fonts/georgia.ttf",9)
      local expected=target==5 and custom or (target==i+1 and "original" or
        (common[target] or (not useManager and target==2 and replacement or originals[target-1])))
      assert(label:GetFont().FontObject==expected, "role "..i.." target "..target)
      assert(anonymous:GetFont().FontObject==(target==i+1 and originals[i] or expected),
        "anonymous role "..i.." target "..target)
      for j=0,3 do if i~=j then assert(map[j]==originals[j]) end end
      step(0)
      assert(label:GetFont().FontObject=="original" and pins==0)
    end
  end
end
children[11]=nil
UnLua=pinsApi
-- A single shared pack should work in all four roles. File mode 5 stays independent.
local beforeMartian=martianLoads
step(0x6666)
assert(martianLoads==beforeMartian+1)
for i=0,3 do assert(map[i]==common[6]) end
step(0x6565,"D:/Fonts/Test.ttf",9)
assert(map[0]==custom and map[1]==common[6] and map[2]==custom and map[3]==common[6])
step(0)
local loader=UE.LoadObject
UE.LoadObject=function() return nil end
step(6)
assert(result==-2 and map[0]==originals[0] and normal:GetFont().FontObject=="original")
step(0)
UE.LoadObject=loader
-- The fifth row controls the standalone asset without writing a fifth
-- ESPFontTheme slot or switching the game into Martian mode.
local standalone=widget("plain")
local fixedMartian=widget("text",0)
local richMartian=widget("rich",1)
standalone:GetFont().FontObject=common[6]
fixedMartian:GetFont().FontObject=common[6]
fixedMartian.FontLocalizationPolicy=1
richMartian.bOverrideFontFamily,richMartian.OverrideFontFamily=true,common[6]
children[10],children[11],children[12]=standalone,fixedMartian,richMartian
function fm:IsMartianTextModeEnabled() return self.martian end
function fm:EnableMartianTextMode() error("must not change the game mode") end
function fm:DisableMartianTextMode() error("must not change the game mode") end
martianFile="D:/Fonts/Martian.ttf"
for mode,expected in ipairs({originals[0],replacement,common[3],common[4],custom,common[6]}) do
  step(mode << 16,nil,20)
  assert(standalone:GetFont().FontObject==expected and fixedMartian:GetFont().FontObject==expected)
  assert(richMartian.OverrideFontFamily==expected)
  assert(normal:GetFont().FontObject=="original" and pins==(mode==5 and 1 or 0))
  if mode==5 then assert(custom.CompositeFont.DefaultTypeface.Fonts[1].Font.FontFilename==martianFile) end
end
step(0x50006,nil,21)
assert(map[0]==common[6] and normal:GetFont().FontObject==common[6])
assert(standalone:GetFont().FontObject==custom and fixedMartian:GetFont().FontObject==custom)
fm.martian=true
step(0x50006,nil,21)
assert(normal:GetFont().FontObject==custom and map[0]==originals[0] and pins==1)
fm.martian=false
step(0x50006,nil,21)
assert(normal:GetFont().FontObject==common[6] and standalone:GetFont().FontObject==custom)
step(0)
assert(map[0]==originals[0] and pins==0 and standalone:GetFont().FontObject==common[6])
assert(fixedMartian:GetFont().FontObject==common[6] and fixedMartian.FontLocalizationPolicy==1)
assert(richMartian.OverrideFontFamily==common[6] and richMartian.bOverrideFontFamily)
children[10],children[11],children[12],martianFile=nil,nil,nil,nil
-- Replacement identities are local to the current font binding. Preserve
-- fallback faces and use a new character-list key on Refresh.
do
  local create=UE.NewObject
  local source=originals[1]
  local face,extra={},{}
  local function composite()
    local entries={{Font={FontFaceAsset=face}},Length=function() return 1 end}
    return {DefaultTypeface={Fonts=entries},SubTypefaces={extra},Copy=composite}
  end
  source.CompositeFont,source.FontCacheType,source.LegacyFontSize=composite(),UE.EFontCacheType.Runtime,18
  UE.NewObject=function(class,outer)
    if class~=UE.UFont then return create(class,outer) end
    local result=widget("font")
    local entries={Length=function(t) return #t end,Add=function(t,v) t[1]=v end,Get=function(t,i) return t[i] end}
    result.CompositeFont={DefaultTypeface={Fonts=entries}}
    return result
  end
  step(2,nil,5000)
  local first=map[0]
  assert(first~=source and first~=originals[0] and first.CompositeFont~=source.CompositeFont)
  assert(first.CompositeFont.DefaultTypeface.Fonts[1].Font.FontFaceAsset==face)
  assert(first.CompositeFont.SubTypefaces[1]==extra and first.LegacyFontSize==18)
  assert(first.FontCacheType==UE.EFontCacheType.Runtime and map[1]==source and pins==2)
  step(2,nil,5000)
  assert(map[0]==first,"unchanged face regenerated between frames")
  step(2,nil,5001)
  assert(map[0]~=first and map[0]~=source and map[1]==source and pins==2)
  step(5,"C:/Fonts/Test.ttf",5002)
  local fileFont=map[0]
  step(5,"C:/Fonts/Test.ttf",5003)
  assert(map[0]~=fileFont and map[0].CompositeFont.DefaultTypeface.Fonts[1].Font.FontFilename=="C:/Fonts/Test.ttf")
  step(0)
  assert(map[0]==originals[0] and map[1]==source and pins==0)
  source.CompositeFont,source.FontCacheType,source.LegacyFontSize=nil,nil,nil
  UE.NewObject=create
end
-- A cached game face must not need a fallback source asset or local file.
do
  local count=0
  local loadObject=UE.LoadObject
  UE.LoadObject=function(path)
    if path:find("SPUIFace_",1,true) then count=count+1 end
    return loadObject(path)
  end
  local done=false
  residentRequest=function(slot,pack,face,ver,manager)
    if slot==0 then return end
    assert(manager==holder(fm) and slot==1 and face==0 and ver==revision and pack==0x454e)
    return done and "C:/Temp/generated.ttf" or 0
  end
  formats[1]=(1<<32) | (60<<17) | (100<<8) | (100<<24)
  step(0x100002,"",5050)
  ticker.fn(ticker,.2)
  assert(preparing==1 and map[0]==originals[1])
  done=true
  ticker.fn(ticker,.05)
  assert(map[0]==custom and lighter==1 and count==0)
  assert(custom.CompositeFont.DefaultTypeface.Fonts[1].Font.FontFilename=="C:/Temp/generated.ttf")
  step(0)
  assert(map[0]==originals[0] and pins==0)
  residentRequest,formats[1],UE.LoadObject=nil,nil,loadObject
end
-- No Windows or Fonts-folder counterpart. A cold face may become available
-- after the first frame and its worker must publish without a new edit.
do
  local loadObject,language=UE.LoadObject,fm.GetActiveLanguageCode
  local asset=widget("font")
  local path,languageCode,ready,submitted,calls,resets=nil,"EN",false,false,0,0
  local output="C:/Temp/weighted-game.ttf"
  UE.LoadObject=function(name)
    if name==path then calls=calls+1 return asset end
    return loadObject(name)
  end
  residentRequest=function(slot,pack,handle,version)
    if slot==0 then resets=resets+1 submitted=false return end
    assert(slot==1 and pack==(languageCode:byte(1)<<8 | languageCode:byte(2)) and version==revision)
    if not submitted then
      if handle==0 then return end
      assert(handle==holder(asset))
      if calls==1 then return end -- the first read missed
      submitted=true
    end
    return ready and output or 0
  end
  formats[1]=(1<<32) | (70<<17) | (100<<8) | (100<<24)
  for j,case in ipairs({{0,"Packs/en","EN_Default"},{2,"Packs/en","EN_Serif"},
      {3,"Packs/Common","Common_Art"},{4,"Packs/Common","Common_Numeric"},
      {6,"Common/Martian","Martian"},{1,"Packs/JA","JA_Default"}}) do
    languageCode=j==6 and "JA" or "EN"
    fm.GetActiveLanguageCode=function() return "c_"..languageCode:lower() end
    local name="SPUIFace_"..case[3]
    path="/Game/Font/"..case[2].."/"..name.."."..name
    calls,ready=0,false
    step(0x100000+case[1],"",5100+j)
    for k=1,3 do ticker.fn(ticker,.2) end
    assert(submitted and calls==2 and preparing==1 and lighter==0,"missing resident face "..name)
    ready=true
    ticker.fn(ticker,.05)
    assert(map[0]==custom and lighter==1 and preparing==0 and calls==2)
    local data=custom.CompositeFont.DefaultTypeface.Fonts[1].Font
    assert(data.FontFilename==output and data.Hinting==UE.EFontHinting.AutoLight)
    if j==2 then
      ready=false
      formats[1]=formats[1]-(10<<17)
      step(0x100002,"",5150)
      assert(map[0]==custom and preparing==1 and lighter==1,"lost the active face while dragging")
      ready,output=true,"C:/Temp/new-weight.ttf"
      ticker.fn(ticker,.05)
      assert(custom.CompositeFont.DefaultTypeface.Fonts[1].Font.FontFilename==output)
    end
    step(0)
    assert(map[0]==originals[0] and pins==0 and resets==j)
  end
  ready=false
  step(0x100000,"",5200)
  ticker.fn(ticker,.1)
  assert(submitted)
  step(0)
  ready=true
  ticker.fn(ticker,1)
  assert(map[0]==originals[0] and not submitted and pins==0)
  -- No resident data. Stop polling instead of chasing a streamed face
  -- every tick, and keep the original family available for rendering.
  local misses=0
  residentRequest=function() misses=misses+1 end
  step(0x100000,"",5201)
  for _=1,10 do ticker.fn(ticker,2) end
  local stopped=misses
  ticker.fn(ticker,10)
  assert(stopped>0 and misses==stopped and lighter==0 and preparing==0 and map[0]==originals[0])
  step(0)
  UE.LoadObject,fm.GetActiveLanguageCode,residentRequest,formats[1]=loadObject,language,nil,nil
end
-- A thinned, local counterpart is still a selection of the game face.
-- Reset and changes in the game's language must never pin the English face.
do
  local originalLanguage=fm.GetActiveLanguageCode
  local negative=(1<<33) | (1<<32) | (100<<17) | (100<<8)
  formats[1],formats[2]=negative,negative
  for _,choice in ipairs({0x100000,0x100012,0x100043,0x100066,0x100055}) do
    step(choice,"C:/Temp/thin.ttf",4000)
    assert(map[0]==custom and map[1]==custom)
    assert(custom.CompositeFont.DefaultTypeface.Fonts[1].Font.FontFilename=="C:/Temp/thin.ttf")
    assert(lighter==3 and custom.CompositeFont.DefaultTypeface.Fonts[1].Font.Hinting==UE.EFontHinting.AutoLight)
    step(0)
    assert(map[0]==originals[0] and map[1]==originals[1] and pins==0)
  end
  fm.GetActiveLanguageCode=function() return "c_ja" end
  step(0x100030,"C:/Temp/thin.ttf",4001)
  assert(map[0]==originals[0] and map[1]==custom and lighter==2)
  fm.GetActiveLanguageCode=originalLanguage
  step(0x100030,"C:/Temp/thin.ttf",4001)
  assert(map[0]==custom and map[1]==custom)
  formats[1],formats[2]=nil,nil
  step(0)
end
-- Negative weight must use a distinct face, never a tint change or a
-- similarly named alias for the original glyphs. Exercise all five slots.
do
  local labels={}
  local bold,regular,light={},{},{}
  local data={{"Bold",bold},{"SemiBold",bold},{"Regular",regular},{"Light",light},{"ThinItalic",{}}}
  local entries={Length=function() return #data end,
    Get=function(_,i) return {Name=data[i][1],Font={FontFaceAsset=data[i][2]}} end}
  for i=1,5 do
    local w=widget(i==4 and "rich" or "text",i-1)
    if i==4 then w.bOverrideDefaultStyle=true; w.SetDefaultFont=w.SetFont end
    local f=w:GetFont()
    f.FontObject=i==5 and common[6] or originals[i-1]
    f.FontObject.CompositeFont={DefaultTypeface={Fonts=entries}}
    f.OutlineSettings={OutlineSize=4,OutlineColor={R=.3,G=.2,B=.6,A=.85},bSeparateFillAlpha=true}
    if i==3 then f.OutlineSettings.OutlineMaterial={} end
    w.LineHeightPercentage=.875
    children[9+i],labels[i]=w,w
  end
  for j,amount in ipairs({1,50,100,25,100}) do
    for i=1,5 do formats[i]=(1<<32) | (100<<24) | (amount<<17) | (107<<8) | 105 end
    step(0x100000,nil,4000+j)
    assert(lighter==31,"missing negative weight support in a category")
    for i,w in ipairs(labels) do
      local f=w:GetFont()
      assert(f.TypefaceFontName==(amount==100 and "Light" or "Regular"))
      assert(f.Size==19.95 and f.LetterSpacing==7 and w.LineHeightPercentage==.875)
      local o=f.OutlineSettings
      assert(o.OutlineSize==(i==3 and 4 or 4-math.ceil(4*amount/100)))
      assert(o.OutlineColor.G==.2 and o.OutlineColor.A==.85 and o.bSeparateFillAlpha)
    end
  end
  local pooled=labels[2]:GetFont()
  pooled.TypefaceFontName,pooled.OutlineSettings.OutlineSize="Bold",4
  step(0x100000,nil,4005)
  assert(pooled.TypefaceFontName=="Light" and pooled.OutlineSettings.OutlineSize==0)
  for i=1,5 do formats[i]=(100<<8) | (25<<17) end
  step(0x100000,nil,4006)
  for i,w in ipairs(labels) do
    assert(w:GetFont().TypefaceFontName=="Bold" and w:GetFont().OutlineSettings.OutlineSize==(i==3 and 4 or 5))
    formats[i]=(1<<32) | (100<<24) | (100<<17) | (100<<8)
  end
  step(0x100000,nil,4007)
  step(0)
  for i,w in ipairs(labels) do
    local f=w:GetFont()
    assert(f.TypefaceFontName=="Bold" and f.Size==19 and f.OutlineSettings.OutlineSize==4)
    f.FontObject.CompositeFont=nil
    children[9+i],formats[i]=nil,nil
  end
end
-- Change both categories in place without resetting between clicks.
local title=widget("text",1)
children[10]=title
-- A widget may request Bold even when the English pack only supplies
-- Regular. An alias named Bold may also point at that same face.
for i,label in ipairs({normal,title}) do
  local f=label:GetFont()
  f.TypefaceFontName=i==1 and "Bold" or "Regular"
  f.OutlineSettings={OutlineSize=0,OutlineColor={R=0,G=0,B=0,A=1},
                     bSeparateFillAlpha=true,bApplyOutlineToDropShadows=true}
  label.ColorAndOpacity={SpecifiedColor={R=.9,G=.8,B=.7,A=1}}
  local face={}
  originals[i-1].CompositeFont={DefaultTypeface={Fonts={
    Length=function() return 2 end,
    Get=function(_,j) return {Name=j==1 and "Default" or "Bold",Font={FontFaceAsset=face}} end}}}
  formats[i]=(100 << 8) | (100 << 17)
end
for _,mode in ipairs({0x100000,0x100012,0x100012,0}) do
  step(mode)
  for i,label in ipairs({normal,title}) do
    local f=label:GetFont()
    local o=f.OutlineSettings
    assert(f.TypefaceFontName==(mode==0x100012 and "Default" or i==1 and "Bold" or "Regular"))
    assert(o.OutlineSize==(mode==0 and 0 or 4))
    assert(o.bSeparateFillAlpha==(mode==0) and o.bApplyOutlineToDropShadows==(mode==0))
    assert(o.OutlineColor.G==(mode==0 and 0 or .8))
  end
end
formats[1],formats[2]=(1<<32) | (100<<17) | (100<<8),(1<<32) | (100<<17) | (100<<8)
step(0x100012,nil,4010)
assert(lighter==0,"an alias was counted as a lighter weight")
for _,label in ipairs({normal,title}) do
  local f=label:GetFont()
  assert(f.TypefaceFontName=="Default" and f.OutlineSettings.OutlineSize==0)
end
step(0)
for i,label in ipairs({normal,title}) do
  formats[i], originals[i-1].CompositeFont=nil,nil
  label:GetFont().TypefaceFontName="Bold"
  label:GetFont().OutlineSettings,label.ColorAndOpacity=nil,nil
end
step(0x55,"C:/Windows/Fonts/georgia.ttf",10)
assert(map[0]==custom and map[1]==custom)
for _,pair in ipairs({0x33,0x43,0x44,0x34,0x33}) do
  step(pair)
  local menuFont, titleFont=common[pair & 15],common[pair >> 4]
  assert(map[0]==menuFont and map[1]==titleFont)
  assert(normal:GetFont().FontObject==menuFont and title:GetFont().FontObject==titleFont)
  assert(standard.Font.FontObject==menuFont and styled.rendered==menuFont)
  assert(map[2]==originals[2] and map[3]==originals[3])
end
-- Explicit selections also use the original shared faces if the source
-- categories have their own overrides.
step(0x5543,"C:/Windows/Fonts/georgia.ttf",11)
assert(map[0]==common[3] and map[1]==common[4] and map[2]==custom and map[3]==custom)
assert(normal:GetFont().FontObject==common[3] and title:GetFont().FontObject==common[4])
step(0)
assert(map[0]==originals[0] and map[1]==originals[1] and pins==0)

-- Every category keeps its own authored style, including after a pooled
-- row changes category or the game updates a property during an override.
local shared={}
for i=1,4 do
  local label=widget(i==4 and "rich" or "text",i-1)
  if i==4 then
    label.bOverrideDefaultStyle=true
    function label:RefreshTextLayout()
      self.rendered=fm:ResolveFontInfo({},0,self.FontTheme).FontObject
    end
  end
  local f=label:GetFont()
  f.Size,f.LetterSpacing=15+i,10*i-25
  f.FontObject=i%2==1 and custom or original
  f.OutlineSettings={OutlineSize=i-1,OutlineColor={R=.2,G=.5,B=.8,A=1}}
  f.FontMaterial="material"..i
  shared[i],children[9+i]=label,label
end
for j=1,2 do
  step(0x5555,"D:/Fonts/Same.ttf",19)
  for i,label in ipairs(shared) do
    local f=label:GetFont()
    assert((label.rendered or f.FontObject)==custom and f.Size==15+i and f.LetterSpacing==10*i-25)
    if i==4 then assert(f.FontObject==original) end
    assert(f.OutlineSettings.OutlineSize==i-1 and f.OutlineSettings.OutlineColor.G==.5)
    assert(f.FontMaterial=="material"..i)
  end
end
-- Different bundled replacements while retaining the same widgets.
step(0x1234)
assert(shared[1]:GetFont().FontObject==common[4] and shared[2]:GetFont().FontObject==common[3])
shared[1].FontTheme,shared[2].FontTheme=1,0
step(0x1234)
assert(shared[1]:GetFont().FontObject==common[3] and shared[2]:GetFont().FontObject==common[4])
shared[1]:GetFont().Size=27
shared[2]:GetFont().LetterSpacing=42
step(0)
for i,label in ipairs(shared) do
  local f=label:GetFont()
  assert(f.Size==(i==1 and 27 or 15+i) and f.LetterSpacing==(i==2 and 42 or 10*i-25))
  assert(f.OutlineSettings.OutlineSize==i-1 and f.FontMaterial=="material"..i)
  children[9+i]=nil
end
local readyLabel=widget("text",0)
readyLabel:GetFont().FontObject=custom
children[10]=readyLabel
step(0x5555,"C:/Windows/Fonts/segoeui.ttf",10)
assert(not readyLabel.refreshes)
-- A recycled widget may restore its authored face after initialization.
readyLabel:GetFont().FontObject=originals[0]
step(0x5555,"C:/Windows/Fonts/segoeui.ttf",10)
assert(readyLabel:GetFont().FontObject==custom)
children[10]=nil
assert(native==4 and not fm:GetGlobalFont() and styled.rendered==custom and pins==5)
assert(standard.Font.FontObject==custom and standard.Font.Size==23)
assert(styled.text=="<S_Yellow20_B>Personality</>" and not styled.bOverrideFontFamily)
for n=1,3 do
  step(0)
  assert(not key.refreshes and not key.resized and not promptImage.refreshes and pins==0)
  step(0x5555,"C:/Windows/Fonts/segoeui.ttf",10)
  assert(native==4 and pins==5 and styled.rendered==custom)
end
local v=fm.version
step(0x5555,"C:/Windows/Fonts/segoeui.ttf",10)
assert(fm.version==v)
step(5,"C:/Windows/Fonts/georgia.ttf",11)
assert(native==1 and not fm:GetGlobalFont() and map[0]==custom and pins==2)
assert(styled.rendered==custom and map[1]==originals[1] and styled:GetFont().Size==19)
step(0x12)
assert(native==2 and map[0]==originals[1] and map[1]==originals[0] and pins==2)
local other={}
map[1]=other
step(0)
assert(map[1]==other and map[0]==originals[0] and pins==0 and styled.rendered==originals[0])
assert(standard.Font.FontObject==original)
assert(mixed.refreshes and not key.refreshes and not key.resized and not promptImage.refreshes)
step(0x5555,"C:/Windows/Fonts/segoeui.ttf",12)
fm.DebugOverrideFont=other
step(0)
assert(fm.DebugOverrideFont==other)
fm.DebugOverrideFont=nil
function fm:ResolveFontInfo() return {FontObject=other} end
step(5,"C:/Windows/Fonts/georgia.ttf",13)
assert(native==0 and map[0]==originals[0] and pins==1 and normal:GetFont().FontObject==custom)
step(0)
-- A failed profile probe, font resolver, or menu delegate must not
-- take the previously working widget path down with it.
local function broken() error("manager unavailable") end
fm.GetFontVersion=broken
step(0x5555,"C:/Windows/Fonts/comic.ttf",14)
assert(diagnostic:find("manager unavailable") and result>0 and native==0)
assert(normal:GetFont().FontObject==custom and standard.Font.FontObject==custom)
assert(custom.CompositeFont.DefaultTypeface.Fonts[1].Font.FontFilename=="C:/Windows/Fonts/comic.ttf")
step(0)
assert(normal:GetFont().FontObject=="original" and standard.Font.FontObject==original)
fm.GetFontVersion=nil
fm.ResolveFontInfo=broken
step(0x5555,"D:/Fonts/Test.ttf",15)
assert(diagnostic:find("Font binding") and result>0 and native==0 and normal:GetFont().FontObject==custom)
step(0)
_SP.UIManager.RegisterListenOnWidgetOpened=broken
UE.UWidgetBlueprintLibrary.GetAllWidgetsOfClass=broken
step(5,"C:/Windows/Fonts/comic.ttf",16)
assert(result>0 and native==0 and normal:GetFont().FontObject==custom)
step(0)
_SP.UIManager.GetMainWidget=broken
step(5,"C:/Windows/Fonts/comic.ttf",17)
assert(result==-3 and diagnostic:find("Text widgets") and #diagnostic<=160)
step(0)
assert(not key.refreshes and not key.resized and not promptImage.refreshes and not key.OverrideFontFamily)
print("Font manager, menu preparation, native line spacing, named styles, file selection, list events and restoration passed")
