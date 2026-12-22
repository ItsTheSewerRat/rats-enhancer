-- SPDX-License-Identifier: MIT
-- FastTick owns game objects. XInput receives only menu state and shortcut bits.
local request = ...
local ticker = _SP and _SP.LuaCoreTicker
if not ticker or not ticker.FastTickProxy or type(request) ~= "function" then return 0 end
if rawget(ticker,"__silverPalaceDpad") == ticker.FastTickProxy then return 1 end

local keys,owner,lastId
local owned = {}
local status

local function valid(obj)
  return obj and UE.UKismetSystemLibrary.IsValid(obj)
end

local function restore()
  if owner and valid(owner) then
    local map = owner.CurrentContextData.InputKeyToNavigateTargetMap
    for key,value in pairs(owned) do
      if map:Find(key) == value then
        map:Remove(key)
        if map:Find(key) ~= nil then return false end
      end
      owned[key] = nil
    end
  end
  owner,lastId = nil,nil
  if next(owned) then owned = {} end
  return true
end

-- Map actual menu actions to XInput bits. Ordinary focus targets and
-- scroll commands stay on the stick path even when bound to the D-pad.
local page,logicBits
local function navigationKeys()
  local enum = UE.EUINavigationInputKey
  local directions = {}
  for index,dir in ipairs({"Top","Bottom","Left","Right"}) do
    local pad,stick = enum["DPad_"..dir],enum["LThumbstick_"..dir]
    if not pad or not stick or pad == stick then return end
    directions[pad] = {stick=stick,bit=1 << (index-1)}
  end
  keys = directions
end

local function direction(key)
  if not logicBits then
    local inputKeys = UE.ELogicKey
    logicBits = {
      [inputKeys.LK_Gamepad_D_Up]=1, [inputKeys.LK_Gamepad_D_Down]=2,
      [inputKeys.LK_Gamepad_D_Left]=4, [inputKeys.LK_Gamepad_D_Right]=8
    }
  end
  return logicBits[key] or 0
end

local function actionDirection(input,action)
  local claims = action and action ~= "" and action ~= "None" and input and input.ActionClaimMap
  local binding = claims and claims:Find(action)
  return binding and direction(binding.LogicKey) or 0
end

local function registered(input,id)
  if not input or not id or id <= 0 then return 0 end
  local registry = input.UserWidgetInputBindingInfo or (input.GetAllRegisterInfo and input:GetAllRegisterInfo())
  local info = registry and registry:Find(id)
  local bindings = info and info.InputBindingList
  local bits = 0
  if bindings then
    for i=1,bindings:Length() do
      local binding = bindings:Get(i)
      if binding.Route == UE.ESPUIInputRoute.VM then
        local bit = direction(binding.LogicKey)
        if bit == 0 then bit = actionDirection(input,binding.InputAction) end
        bits = bits | bit
      end
    end
  end
  return bits
end

local function commandBits(nav,id)
  local views = nav and nav.NavigationIDToViewMap
  local node = id and views and views:Find(id)
  local bits = 0
  for depth=1,32 do
    if not valid(node) or node.bIsPendingKillView or node.bIsUninitializedView then break end
    local commands = node.CurrentContextData.InputKeyToExecuteCommandData
    for pad,key in pairs(keys) do
      local entry = commands:Find(pad)
      local actions = entry and entry.CommandDataArray
      if actions then
        for i=1,actions:Length() do
          local item = actions:Get(i)
          local kind = item.ExecuteCommandType
          local types = UE.EUINavigationViewType
          local target = item.TargetInfo and item.TargetInfo.ViewType
          if kind == UE.EUINavExecuteCommand.Rollback or
              (kind == UE.EUINavExecuteCommand.UIComponentAction and
              (target == types.HandleInputWidget or target == types.UIComponent_Button
                or target == types.UIComponent_CheckBox or target == types.CustomizeFunction)) then
            bits = bits | key.bit
            break
          end
        end
      end
    end
    node = node.InnerParentView
  end
  return bits
end

-- Only keep prompts owned by the active page or its subcontrollers.
local function onPage(ui,id,top)
  for depth=1,16 do
    if not id or id <= 0 then return false end
    if id == top then return true end
    local root = ui.GetUserWidget and ui:GetUserWidget(id)
    if not valid(root) or not root.GetParentUserWidgetID then return false end
    id = root:GetParentUserWidgetID()
  end
  return false
end

-- Discover input widgets on entry and once more after construction.
local function prompts(ui,top,input,discover)
  if discover then
    local world = _SP.GetWorld()
    if not valid(world) then return 0 end
    local found = UE.TArray(UE.UUserWidget)
    UE.UWidgetBlueprintLibrary.GetAllWidgetsOfClass(world,found,UE.USPHandleInputWidget.StaticClass(),false)
    local widgets = {}
    for i=1,found:Length() do
      local w = found:Get(i)
      if valid(w) and onPage(ui,w:GetOwnerUserWidgetID(),top) then
        widgets[#widgets+1] = w
      end
    end
    page.widgets = widgets
  end
  local widgets,bits = page.widgets,0
  if not widgets then return 0 end
  for _,w in ipairs(widgets) do
    if valid(w) then
      local bit = direction(w:GetGamepadObserveKey())
      if bit == 0 and w.GetObserveInputAction then
        bit = actionDirection(input,w:GetObserveInputAction())
      end
      if bit ~= 0 and onPage(ui,w:GetOwnerUserWidgetID(),top)
          and UE.UUWidgetExtensionHelper.IsWidgetRealVisible(w,true,true,true) then
        bits = bits | bit
      end
    end
  end
  return bits
end

local function shortcuts(ui,dt)
  if not ui then return 0 end
  local input,nav = ui.SPUIInputManager,ui.NavigationManager
  local top = ui.GetTopControllerID and ui:GetTopControllerID() or 0
  local exclusive = input and input.GetFullExclusiveControllerID and input:GetFullExclusiveControllerID()
  if exclusive and exclusive > 0 then top = exclusive end
  local focus = nav and nav.CurrentFocusNavigationID
  local id = focus and focus.GlobalID
  local newPage = not page or page.ui ~= ui or page.top ~= top or page.input ~= input or page.nav ~= nav
  if newPage then page = {ui=ui,top=top,input=input,nav=nav,delay=0,settle=.35} end
  page.delay = page.delay-dt
  page.settle = page.settle-dt
  if page.delay > 0 and page.focus == id then return page.bits end
  page.focus,page.delay = id,.06
  local discover = newPage or page.settle <= 0
  if page.settle <= 0 then page.settle = math.huge end
  -- Optional interfaces vary between menu types. A missing source must
  -- not invalidate shortcuts found through the other sources.
  local ok,bits = pcall(registered,input,top)
  if not ok then bits = 0 end
  if nav and keys then
    local success,mask = pcall(commandBits,nav,focus)
    if success then bits = bits | mask end
    local global = nav.GlobalInteractionNavigationID
    if global and (not success or not id or global.GlobalID ~= id) then
      success,mask = pcall(commandBits,nav,global)
      if success then bits = bits | mask end
    end
  end
  if top > 0 then
    local success,mask = pcall(prompts,ui,top,input,discover)
    if success then bits = bits | mask end
  end
  page.bits = bits
  return bits
end

local function update(mode,dt)
  local input = _SP.ModuleManager:GetSubModule("InputSystem")
  local states = UE.ESPInputStateGroup
  local state = input and input:GetCurrentInputState()
  if not state or not states.UISystem then return -1 end
  local ui = _SP.UIManager and _SP.UIManager.UIManager
  if state ~= states.UISystem and not (state == states.PauseGameInput and ui
      and ui.GetTopControllerID and ui:GetTopControllerID() > 0) then return 0 end
  if keys == nil then
    keys = false
    pcall(navigationKeys)
  end
  local ok,reserved = pcall(shortcuts,ui,dt)
  if not ok then reserved = 0 end
  if mode == 2 then
    if owner and not restore() then return -2 end
    return 3,reserved
  end
  -- Controllers outside XInput can still use explicit stick focus targets.
  if not keys then return -1 end
  local manager = ui and ui.NavigationManager
  if not valid(manager) or manager:IsVirtualCursorEnabled()
      or not valid(manager:GetCurrentFocusWidget()) then return 1 end
  local id = manager.CurrentFocusNavigationID
  local view = id and manager.NavigationIDToViewMap:Find(id)
  if not valid(view) or view.bIsPendingKillView or view.bIsUninitializedView then return 1 end
  if owner and (view ~= owner or id.GlobalID ~= lastId) and not restore() then return -2 end
  owner,lastId = view,id.GlobalID
  -- A capture or parent command can change without a focus change.
  local captured = manager.CapturedInputConsumerMap
  for pad,key in pairs(keys) do
    key.blocked = (reserved & key.bit) ~= 0 or captured:Find(pad) ~= nil
  end
  local map,node = nil,view
  for depth=1,32 do
    if not valid(node) then break end
    local data = node.CurrentContextData
    local targets,commands = data.InputKeyToNavigateTargetMap,data.InputKeyToExecuteCommandData
    if node == owner then map = targets end
    for pad,key in pairs(keys) do
      local current = targets:Find(pad)
      if node == owner and current ~= owned[pad] then owned[pad] = nil end
      key.blocked = key.blocked or (current ~= nil and (node ~= owner or not owned[pad]))
          or commands:Find(pad) ~= nil
    end
    node = node.InnerParentView
    if depth == 32 and node then return -1 end
  end
  local count = 0
  for pad,key in pairs(keys) do
    local target = map and map:Find(key.stick)
    if key.blocked or type(target) ~= "number" or target < 0 then target = nil end
    if owned[pad] and owned[pad] ~= target then
      map:Remove(pad)
      if map:Find(pad) ~= nil then return -1 end
      owned[pad] = nil
    end
    if target then
      if not owned[pad] then
        owned[pad] = target
        map:Add(pad,target)
        if view.CurrentContextData.InputKeyToNavigateTargetMap:Find(pad) ~= target then return -1 end
      end
      count = count+1
    end
  end
  return count > 0 and 2 or 1
end

local function tick(_,dt)
  local reserved = 0
  local mode = request()
  if mode then
    local ok,result,mask = pcall(update,mode,tonumber(dt) or .016)
    -- Gameplay stays idle until the next transition. Live menu samples expire.
    if ok and result == 0 and status == 0 then return end
    status,reserved = ok and result or -1,mask or 0
  elseif not owner and (status or 0) == 0 then
    return
  else
    status = 0
  end
  if status ~= 2 and owner then
    local ok,done = pcall(restore)
    if not ok or not done then status = -2 end
  end
  if status <= 0 then page = nil end
  request(status,reserved)
end
if not ticker:RegisterLuaCoreTick_FastTick(ticker,tick) then return 0 end
rawset(ticker,"__silverPalaceDpad",ticker.FastTickProxy)
return 1
