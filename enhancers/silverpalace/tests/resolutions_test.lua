-- SPDX-License-Identifier: MIT
local path = "Module/CommonSubModule/SubModule_GameSettingUI/Controller/c_UMG_Setting_Main"
local install = assert(loadfile("ui/resolutions.lua"))
local custom = "Custom (Width x Height)"
local desktop = "3440x1440#3840x1080#2560x1600#2560x1080#1920x1440#2560x1440#1920x1080#2560x1080"
local labels = {"3840x2160","1920 x 1080","1280x720"}
local ids = {1,3,7}
local config
local function run(suffix,restart)
  local mode,selected,data,requests = 2,3,desktop,0
  local handler,tick,label,requested,defer,notice
  local view = {X=1920,Y=1080}
  local user = {
    GetFullscreenMode=function() return mode end,
    SetScreenResolution=function(_,v) requested=v requests=requests+1 end,
    ApplyResolutionSettings=function(_,save) assert(save==false) if not defer then view=requested end end,
  }
  UE = {UGameUserSettings={GetGameUserSettings=function() return user end},
    USPFunctionLibrary={GetViewportSize=function() return view end},
    FIntPoint=function(x,y) return {X=x,Y=y} end}
  local sys = {
    _onCurrentResolutionChangedDelegate={Broadcast=function(_,x,y) notice=x.."x"..y end},
    GetCurrentResolution=function() return -1,-1 end,
    ProcessDisplayMode=function(_,_,value) mode=value end,
    ProcessResolution=function(_,id,value)
      assert(id==100003)
      local native = {[1]={3840,2160},[3]={1920,1080},[7]={1280,720}}
      user:SetScreenResolution(UE.FIntPoint(table.unpack(native[value])))
      user:ApplyResolutionSettings(false)
    end}
  _SP = {GraphicsSettingSystem=sys,GameSettingSystem={
    GetSettingValue=function(_,id) return id==100002 and mode or selected end,
    GetSettingOption=function() return {Option={1,0,1,0,0,0,1}} end},
    LuaCoreTicker={
      RegisterLuaCoreTick_FastTick=function(_,owner,fn)
        assert(not tick)
        tick=function(dt) fn(owner,dt) end
        return 2
      end,
      UnRegisterLuaCoreTick_FastTick=function(_,id) assert(id==2) tick=nil end},
    DelegateEntry={
      RegisterMulticastCPPDelegate=function(_,_,owner,fn)
        assert(not handler)
        handler=function(key) owner.WidgetBP.ChangeKey={KeyName=key} fn(owner) end
        return 1
      end,
      UnRegisterCppMulticastDelegate=function(_,id) assert(id==1) handler=nil end}}
  local nativeCalls = 0
  local class = {
    OnComboBoxSelectionChanged=function(_,_,item,widget,idx,init)
      local slot = widget.ComboBox_Settings:GetSelectedIndex()+1
      if idx~=1 then nativeCalls=nativeCalls+1 return end
      assert(item==labels[slot] and ids[slot])
      label=item
      if init then return end
      nativeCalls=nativeCalls+1
      if selected~=ids[slot] then selected=ids[slot] sys:ProcessResolution(100003,selected) end
    end,
    SetKeyDownActive=function(self,b) self.WidgetBP.bKeyDownActive=b end,
    OnComboBoxOpened=function() end,
    OnListSettingEntryReleased=function() end,
    OnInputDeviceChanged=function() end,
    OnTabClicked=function() end,
    OnHidden=function() end}
  package.loaded[path..suffix] = class
  local function sizes(id,x,y)
    if not id then return data end
    if not x then return config end
    if id==0 then config=nil else config=id.."@"..x.."x"..y end
  end
  assert(install(sizes)==1)
  local process = sys.ProcessResolution
  assert(install(sizes)==1 and process==sys.ProcessResolution)
  local self = setmetatable({SettingListIndex2ID={100003,100004},WidgetBP={SetFocus=function() end}},{__index=class})
  local combo = {}
  local widget = {ComboBox_Settings=combo}
  function combo:GetSelectedIndex() return self.index end
  function combo:GetOptionAtIndex(i) return self.options[i+1] end
  function combo:AddOption(option) table.insert(self.options,option) end
  function combo:GetComboButtonWidget() return {SPTextBlock_Option={SetText=function(_,t) label=t end}} end
  local function choose(i,init)
    combo.index=i
    self:OnComboBoxSelectionChanged(0,combo:GetOptionAtIndex(i),widget,1,init)
  end
  function combo:SetSelectedIndex(i) if i~=self.index then choose(i,false) end end
  function combo:ClearOptions() self.options={} self:SetSelectedIndex(-1) end
  local function init()
    combo.options={table.unpack(labels)}
    for i,id in ipairs(ids) do if id==selected then choose(i-1,true) return end end
  end
  local function open() self:OnComboBoxOpened(0,true,widget,100003) end
  local function pick(text)
    for i,option in ipairs(combo.options) do if option==text then choose(i-1) return end end
    error("Missing "..text)
  end
  local function typeSize(text)
    local keys = {"Zero","One","Two","Three","Four","Five","Six","Seven","Eight","Nine"}
    pick(custom)
    for ch in text:gmatch(".") do handler(ch=="x" and "X" or keys[tonumber(ch)+1]) end
  end
  local function checked(text)
    assert(combo:GetOptionAtIndex(combo.index)==text and label==text,"Expected "..text..", got "..tostring(label))
  end
  if restart then
    sys:ProcessResolution(100003,selected)
    init()
    checked("1630x905")
    pick("1920 x 1080")
    assert(not config and view.X==1920 and view.Y==1080)
    return
  end

  mode=1
  init()
  assert(#combo.options==3 and requests==0)
  self:OnComboBoxSelectionChanged(0,"other",widget,2,false)
  assert(nativeCalls==1)
  mode=2
  data=""
  init()
  assert(#combo.options==3 and requests==0)
  data=desktop
  open()
  assert(table.concat(combo.options,"|")=="3440x1440|2560x1440|2560x1080|1920x1440|1920 x 1080|1280x720|"..custom)
  checked("1920 x 1080")
  pick("3440x1440")
  assert(view.X==3440 and view.Y==1440 and notice=="3440x1440" and nativeCalls==1)
  pick("1920 x 1080")
  assert(view.X==1920 and not config and nativeCalls==2)
  typeSize("1280x720")
  handler("Enter")
  assert(not handler and not config and selected==7 and nativeCalls==3)
  init()
  checked("1280x720")
  for _,method in ipairs({"OnInputDeviceChanged","OnTabClicked"}) do
    typeSize("144")
    self[method](self)
    assert(not handler and not self.WidgetBP.bKeyDownActive)
    checked("1280x720")
  end
  local before = requests
  typeSize("2400x1300")
  data="1920x1080#1920x1080#1600x900"
  handler("Enter")
  assert(handler and requests==before)
  handler("Escape")
  pick("2560x1080")
  assert(requests==before and #combo.options==4)
  checked("1280x720")
  for _,invalid in ipairs({"","319x200","320x199","1921x900","1600x1081"}) do
    typeSize(invalid)
    handler("Enter")
    assert(handler and requests==before)
    handler("Escape")
  end
  data=""
  open()
  assert(#combo.options==3 and combo.index==2)
  data=desktop
  open()
  defer=true
  pick("1920 x 1080")
  assert(selected==3 and nativeCalls==4)
  view=requested
  tick(0.1)
  checked("1920 x 1080")
  assert(not tick and not config)
  view={X=1411,Y=830}
  open()
  checked("1411x830")
  assert(combo.options[#combo.options]==custom)
  defer,notice=true,nil
  typeSize("1630x905")
  handler("Enter")
  tick(0.1)
  checked("1411x830")
  assert(not config and not notice)
  tick(2)
  assert(not tick and not config and not notice)
  checked("1411x830")
  typeSize("1630x905")
  handler("Enter")
  self:OnListSettingEntryReleased(0,0,widget)
  label="Another setting"
  view=requested
  tick(0.05)
  assert(label=="Another setting")
  init()
  checked("1630x905")
  assert(not tick and config=="3@1630x905" and notice=="1630x905")
  assert(combo.options[#combo.options]==custom and combo.options[combo.index+2]=="1280x720")
  local x,y=sys:GetCurrentResolution()
  assert(x==1630 and y==905)
  defer=false
  self:OnHidden()
  sys:ProcessDisplayMode(100002,1)
  sys:ProcessResolution(100003,1)
  assert(view.X==3840 and sys:GetCurrentResolution()==-1)
  sys:ProcessDisplayMode(100002,2)
  assert(view.X==1630 and view.Y==905)
  data="1366x768#1366x768"
  sys:ProcessResolution(100003,3)
  assert(view.X==1920)
  data=desktop
  sys:ProcessResolution(100003,3)
  assert(view.X==1630 and view.Y==905)
  init()
  typeSize("123")
  self:OnListSettingEntryReleased(0,0,widget)
  assert(not handler and not self.WidgetBP.bKeyDownActive)
  init()
  typeSize("123")
  self:OnHidden()
  assert(not handler and not self.WidgetBP.bKeyDownActive)
end

for _,suffix in ipairs({"","_StartUp"}) do
  run(suffix,false)
  run(suffix,true)
end
