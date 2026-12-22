-- SPDX-License-Identifier: MIT
-- Row 103 keeps its native IDs. Only the two settings dropdowns see the
-- merged list, and only confirmed extra sizes are saved by the enhancer.
local modes = ...
if type(modes) ~= "function" or not _SP then return 0 end
local resolution, display = 100003, 100002
local state = rawget(_SP,"__silverPalaceWindowed")
if not state then
  state = {}
  rawset(_SP,"__silverPalaceWindowed",state)
end

local function windowed()
  local user = UE.UGameUserSettings.GetGameUserSettings()
  if user and user:GetFullscreenMode() == 2 and _SP.GameSettingSystem:GetSettingValue(display) == 2 then
    return user
  end
end

local function size(x,y)
  x,y = tonumber(x),tonumber(y)
  if x and y and x>=320 and y>=200 and x<=16384 and y<=16384 then
    return {x=x,y=y,text=x.."x"..y}
  end
end

local function viewport()
  local v = UE.USPFunctionLibrary.GetViewportSize()
  if v then return size(math.floor(v.X),math.floor(v.Y)) end
end

local function limit(data)
  return size((data or ""):match("^(%d+)x(%d+)#%d+x%d+"))
end

local function fits(item,desktop)
  return item and desktop and item.x<=desktop.x and item.y<=desktop.y
end

local function label(row, text)
  row.combo:GetComboButtonWidget().SPTextBlock_Option:SetText(text)
end

local function select(row)
  row.selecting = true
  pcall(function()
    row.combo:SetSelectedIndex(row.index)
    label(row,row.text)
  end)
  row.selecting = false
end

-- Keep the localized stock label and its original enabled-option index
-- when the same dimensions also occur in the desktop modes or viewport.
local function refresh(row,data)
  local desktop = limit(data)
  local view = viewport()
  local active = view and view.text
  local id = _SP.GameSettingSystem:GetSettingValue(resolution)
  local list,seen = {},{}
  local function add(item)
    if fits(item,desktop) and not seen[item.text] then
      list[#list+1],seen[item.text] = item,true
    end
  end
  if desktop then
    for _,item in ipairs(row.stock) do add(item) end
    for x,y in data:gmatch("(%d+)x(%d+)") do add(size(x,y)) end
    add(view)
    table.sort(list,function(a,b)
      if a.x ~= b.x then return a.x>b.x end
      return a.y>b.y
    end)
  else
    list = row.stock
  end
  local index
  for i,item in ipairs(list) do
    if item.text==active then index=i-1 break end
    if (not view or not desktop) and item.id==id then index=i-1 end
  end
  -- If an oversized window was moved here, no displayed size matches it.
  local item = index and list[index+1]
  row.index,row.text = index or -1,item and (item.label or item.text) or active or ""
  row.list,row.data,row.active,row.desktop = list,data,active,desktop
  row.selecting = true
  local ok = pcall(function()
    row.combo:ClearOptions()
    for _,entry in ipairs(list) do row.combo:AddOption(entry.label or entry.text) end
    if desktop then row.combo:AddOption("Custom (Width x Height)") end
  end)
  row.selecting = false
  if ok then select(row) end
end

local function capture(self,combo,idx,changed)
  if not windowed() then return end
  local row = {combo=combo,stock={},changed=changed,idx=idx}
  for id,enabled in ipairs(_SP.GameSettingSystem:GetSettingOption(resolution).Option) do
    if enabled==1 then
      local text = combo:GetOptionAtIndex(#row.stock)
      local item = size(tostring(text):match("(%d+)%D+(%d+)"))
      if not item then return end
      item.label,item.slot,item.id = text,#row.stock,id
      row.stock[#row.stock+1] = item
    end
  end
  if #row.stock==0 then return end
  self.__windowSizes,state.row = row,row
  refresh(row,modes())
end

local function cancel()
  local pending = state.pending
  state.pending = nil
  if pending and pending.handle then
    pending.ticker:UnRegisterLuaCoreTick_FastTick(pending.handle)
  end
end

local function remember(item)
  state.saved = item
  if item then modes(item.id,item.x,item.y) else modes(0,0,0) end
end

-- ApplyResolutionSettings can finish on a later frame. Leave the old
-- selection in place until the viewport agrees, even if the request fails.
local function check(pending,dt)
  if pending ~= state.pending then return end
  if not windowed() or _SP.GameSettingSystem:GetSettingValue(resolution)~=pending.item.id then
    cancel()
    return
  end
  local item,view = pending.item,viewport()
  local accepted = view and view.text==item.text
  pending.time = pending.time - math.max(dt or 0,0.001)
  if not accepted and pending.time>0 and pending.ticker then return end
  cancel()
  local data = modes()
  if accepted and not pending.native and fits(item,limit(data)) then
    if state.saved~=item then remember(item) end
    local system = _SP.GraphicsSettingSystem
    if system and system._onCurrentResolutionChangedDelegate then
      system._onCurrentResolutionChangedDelegate:Broadcast(item.x,item.y)
    end
  end
  local row = state.row
  if row and not row.handle then refresh(row,data) end
end

local function verify(item,native)
  cancel()
  local pending = {item=item,native=native,time=1.5,ticker=_SP.LuaCoreTicker}
  state.pending = pending
  check(pending,0)
  if pending~=state.pending then return end
  pending.handle = pending.ticker:RegisterLuaCoreTick_FastTick(pending,function(owner,dt)
    if not pcall(check,owner,dt) and owner==state.pending then cancel() end
  end)
  if not pending.handle then
    pending.ticker = nil
    check(pending,0)
  end
end

local function apply(user,item)
  user:SetScreenResolution(UE.FIntPoint(item.x,item.y))
  user:ApplyResolutionSettings(false)
  verify(item,false)
end

local function restore(id)
  local item = state.saved
  if not item or item.id~=id then return end
  local user = windowed()
  if not user or not fits(item,limit(modes())) then return end
  if state.pending and state.pending.item==item then return true end
  local view = viewport()
  if not view or view.text~=item.text then apply(user,item) end
  return true
end

-- The native display-mode transition replays SavedGraphicsSetting.WindowedResolution.
-- Only substitute a confirmed extra for the exact ID it was saved against.
local function installGraphics(system)
  if not system or state.system==system or not system.ProcessResolution then return end
  local process,mode,current = system.ProcessResolution,system.ProcessDisplayMode,system.GetCurrentResolution
  state.system = system
  local id,x,y = (modes(0) or ""):match("^(%d+)@(%d+)x(%d+)$")
  state.saved = size(x,y)
  if state.saved then state.saved.id = tonumber(id) end
  function system:ProcessResolution(feature,value,...)
    if feature==resolution and state.saved then
      local ok,done = pcall(restore,value)
      if ok and done then return end
    end
    return process(self,feature,value,...)
  end
  if mode then
    function system:ProcessDisplayMode(feature,value,...)
      cancel()
      local result = mode(self,feature,value,...)
      if value==2 and result~=false and state.saved then
        pcall(restore,_SP.GameSettingSystem:GetSettingValue(resolution))
      end
      return result
    end
  end
  if current then
    function system:GetCurrentResolution(...)
      if state.saved and windowed() and state.saved.id==_SP.GameSettingSystem:GetSettingValue(resolution) then
        local v = viewport()
        if v then return v.x,v.y end
      end
      return current(self,...)
    end
  end
end

local function finish(self,restoreSelection)
  local row = self.__windowSizes
  if not row or not row.handle then return end
  local handle = row.handle
  row.handle = nil
  _SP.DelegateEntry:UnRegisterCppMulticastDelegate(handle)
  self:SetKeyDownActive(false)
  if restoreSelection then select(row) end
end

local function submit(self,row,item,data)
  local user = windowed()
  if not user then return select(row) end
  local desktop = limit(data)
  if not item or ((row.desktop or desktop) and not fits(item,desktop)) then return refresh(row,data) end
  cancel()
  local id = _SP.GameSettingSystem:GetSettingValue(resolution)
  for _,stock in ipairs(row.stock) do
    if stock.text==item.text then
      if state.saved then remember(nil) end
      -- The native handler counts enabled options in profile order. Give
      -- it that index without temporarily moving the real checkmark.
      local native = {
        GetSelectedIndex=function() return stock.slot end,
        GetComboButtonWidget=function() return row.combo:GetComboButtonWidget() end
      }
      row.changed(self,0,stock.label,{ComboBox_Settings=native},row.idx,false)
      local view = viewport()
      if stock.id==id and (not view or view.text~=stock.text) then
        -- The game skips its setter when returning to the previous native ID.
        _SP.GraphicsSettingSystem:ProcessResolution(resolution,id)
      end
      if state.row==row then
        if _SP.GameSettingSystem:GetSettingValue(resolution)==stock.id then
          verify(stock,true)
        else
          refresh(row,modes())
        end
      end
      return
    end
  end
  select(row)
  if not id or not row.desktop then return end
  item.id = id
  apply(user,item)
end

local digits = {}
for i,name in ipairs({"Zero","One","Two","Three","Four","Five","Six","Seven","Eight","Nine"}) do
  digits[name], digits["NumPad"..name] = tostring(i-1), tostring(i-1)
end

local function keyDown(self)
  local row = self.__windowSizes
  if not row or not row.handle then return end
  local key = self.WidgetBP.ChangeKey.KeyName
  local text = row.input
  if key=="Escape" or not windowed() then
    finish(self,true)
    return
  elseif key=="Enter" then
    local item = size(text:match("^(%d+)x(%d+)$"))
    local data = modes()
    local desktop = limit(data)
    if desktop and not fits(item,desktop) then
      label(row,"320x200 - "..desktop.text)
      row.input = ""
      return
    end
    finish(self,false)
    submit(self,row,item,data)
    return
  elseif key=="BackSpace" then
    text = text:sub(1,-2)
  elseif (key=="X" or key=="Multiply" or key=="SpaceBar") and text:match("^%d+$") then
    text = text.."x"
  elseif digits[key] and #text:match("%d*$")<5 then
    text = text..digits[key]
  else
    return
  end
  row.input = text
  label(row,text.."_")
end

local function choose(self,row)
  finish(self,false)
  local index = row.combo:GetSelectedIndex()
  if index<0 then return end
  local data = modes()
  if index~=#row.list then return submit(self,row,row.list[index+1],data) end
  if not limit(data) then return refresh(row,data) end
  if self.WidgetBP.bKeyDownActive then return select(row) end
  row.input = ""
  row.handle = _SP.DelegateEntry:RegisterMulticastCPPDelegate(self.WidgetBP.OnInputKeyDown,self,function(owner)
    if not pcall(keyDown,owner) then finish(owner,true) end
  end)
  if not row.handle then return select(row) end
  self:SetKeyDownActive(true)
  self.WidgetBP:SetFocus()
  label(row,"Width x Height  (Enter / Esc)")
end

local function release(self)
  finish(self,false)
  if state.row==self.__windowSizes then state.row=nil end
  self.__windowSizes = nil
end

local function install(controller)
  if type(controller)~="table" or controller.__windowSizesInstalled then return end
  local changed = controller.OnComboBoxSelectionChanged
  if type(changed)~="function" then return end
  function controller:OnComboBoxSelectionChanged(id,item,widget,idx,init)
    if self.SettingListIndex2ID[idx]~=resolution then
      return changed(self,id,item,widget,idx,init)
    end
    local combo = widget.ComboBox_Settings
    local row = self.__windowSizes
    if init then
      release(self)
      changed(self,id,item,widget,idx,init)
      pcall(capture,self,combo,idx,changed)
      return
    end
    if not row or row.combo~=combo then return changed(self,id,item,widget,idx,init) end
    if row.selecting then return end
    if not windowed() then return end
    if not pcall(choose,self,row) then
      finish(self,false)
      select(row)
    end
  end
  local opened = controller.OnComboBoxOpened
  if opened then
    function controller:OnComboBoxOpened(id,open,widget,setting)
      if open and setting==resolution then
        local row = self.__windowSizes
        if row and row.combo==widget.ComboBox_Settings and windowed() then
          finish(self,true)
          local data,view = modes(),viewport()
          if data~=row.data or (view and view.text)~=row.active then
            refresh(row,data)
          end
        end
      end
      return opened(self,id,open,widget,setting)
    end
  end
  local released = controller.OnListSettingEntryReleased
  if released then
    function controller:OnListSettingEntryReleased(id,index,widget)
      local row = self.__windowSizes
      if row and row.idx==index+1 and row.combo==widget.ComboBox_Settings then release(self) end
      return released(self,id,index,widget)
    end
  end
  for _,method in ipairs({"OnHidden","ClearData","OnTabClicked","OnInputDeviceChanged"}) do
    local original = controller[method]
    if original then
      controller[method] = function(self,...)
        if method=="OnHidden" or method=="ClearData" then release(self) else finish(self,true) end
        return original(self,...)
      end
    end
  end
  controller.__windowSizesInstalled = true
end

installGraphics(_SP.GraphicsSettingSystem)
for _,suffix in ipairs({"","_StartUp"}) do
  local ok,t = pcall(require,"Module/CommonSubModule/SubModule_GameSettingUI/Controller/c_UMG_Setting_Main"..suffix)
  if ok then install(t) end
end
return 1
