-- SPDX-License-Identifier: MIT
local delay = ...
if not (_SP and _SP.MakeClass and type(delay) == "function" and _SP.DataManager
    and _SP.DataManager.DataEnumTypeConfig and _SP.DataManager.DataEnumTypeConfig.NodeContentType) then
  return 0
end

local path = "Module/CommonSubModule/SubModule_Scenario/ModuleSystem/ScenarioPlayer/"
local ok, player = pcall(require, path .. "CScenarioPlayer")
if not ok or type(player) ~= "table" then return 0 end
local ownOptions = rawget(player, "PlayNodePlayerChoose")
local ownCountdown = rawget(player, "GetOptionAutoChooseCountdown")
local options = ownOptions or player.Super.PlayNodePlayerChoose
local countdown = ownCountdown or player.Super.GetOptionAutoChooseCountdown
local supported = type(options) == "function" and type(countdown) == "function"
local function availability()
  if type(player.CanAutoChooseOption) ~= "function" then return 2 end
  return supported and 1 or 3
end
if rawget(player, "__silverPalaceAutoplay") then return availability() end

local function spokenLine(self, content)
  if not content or not self.NodeTable or not self.ScenarioSys or self.bRecycled
      or self.IsInOption or self.bWaitQTE or self.ShowCommonQTEOption or self.ShowScenarioPOVOption
      or (self.ScenarioUISys and self.ScenarioUISys.SimulateTest)
      or not self.ScenarioSys:GetIsCTypeAutoPlay() then return false end

  -- Animation data may be prepared one line ahead of the active timer.
  local node = self.NodeTable[self.CurrentNode]
  local current = node and self.NodeContentTable and self.NodeContentTable[node.NodeContent] == content
  if not current then node = self.NodeTable[content.ID] end
  if not node or node.NodeContentType ~= _SP.DataManager.DataEnumTypeConfig.NodeContentType.Normal
      or node.bForbidAutoPlay or node.bNodeEndWait then return false end
  if (content.TextID or 0) > 0 and content.UIStyle ~= 10000 and content.UIStyle ~= 10001 then return true end
  local audio = self:GetNodeAudioData(content)
  return audio and (audio.AudioPlotID or 0) > 0
end

local original = player.GetNodeAudioTransData or player.Super.GetNodeAudioTransData
local begin = player.PreCurrentNodeStart
local ownPlay = rawget(player, "PlayNormalNode")
local play = ownPlay or player.Super.PlayNormalNode
if type(original) ~= "function" or type(begin) ~= "function" then return -1 end
local attached = true
-- Both the countdown and re-enabling Auto consult this predicate.
local choose = rawget(player, "CanAutoChooseOption")
local function regular(self)
  return attached and not (self.bRecycled or self.bWaitQTE or self.ShowCommonQTEOption or self.ShowScenarioPOVOption)
      and not (self.ScenarioUISys and self.ScenarioUISys.SimulateTest)
end
local function canChoose(self, ...)
  if self.IsInOption and regular(self) and delay(2) == 1 then return false end
  return choose(self, ...)
end

-- ShowOptions can ask for the total before the native timer is created.
-- Snapshot the extension once per choice and apply it only to that new
-- timer. The player default and the shared scenario data stay untouched.
local choices = setmetatable({}, {__mode="k"})
local function clearChoice(self)
  local entry = choices[self]
  if not entry then return end
  choices[self] = nil
  if entry.binding then entry.ui:UnRegisterOnAutoBtnClickedEvent(entry.binding) end
  if entry.paused and entry.timer == self.PlayerChooseNodeTimer and entry.timer:IsStart() then
    entry.timer:Continue()
  end
end
local function optionCountdown(self)
  local active, index, total = countdown(self)
  local entry = choices[self]
  if active and entry and regular(self) and entry.node == self.CurrentNode then
    if not entry.timer then total = total + entry.extra
    elseif entry.timer == self.PlayerChooseNodeTimer and entry.timer:IsStart() then total = entry.timer.Time end
  end
  return active, index, total
end

-- Register after the player and option list. The native list's "Player and
-- Player:GetOptionAutoChooseCountdown()" discards the index and total on resume.
local function autoChanged(self, enabled)
  local entry = choices[self]
  if not entry or entry.node ~= self.CurrentNode or not self.IsInOption or not regular(self)
      or entry.timer ~= self.PlayerChooseNodeTimer or not entry.timer:IsStart() then return end
  if not enabled then
    if not entry.timer.bPause and entry.timer.Pause and entry.timer.Continue then
      entry.timer:Pause()
      entry.paused = true
    end
    return
  end
  if entry.paused then
    entry.timer:Continue()
    entry.paused = false
  end
  local active, index, total = optionCountdown(self)
  local module = entry.ui.ParentSubModule
  local sys = module and module.SubSystems and module.SubSystems.ScenarioSys
  if not active or not sys or sys.OnlyPlayingPlayer ~= self then return end
  local model = module.GetViewModel and module:GetViewModel()
  local view = model and model.GetWidgetLuaObject and model:GetWidgetLuaObject("UMG_Scenario_InteractingObjectList")
  local list = view and view.WidgetBP and view.WidgetBP.UniFallView_Interacting
  if not list or not view.StartOptionAutoChooseCountdown or not view.OnOptionAutoChooseCountdownTick then return end
  view.OptionAutoChooseIndex, view.OptionCountdownTotal = index, total
  local item = list:GetEntryWidgetFromItem(index - 1)
  if item and item.Panel_Countdown then
    item.Panel_Countdown:SetVisibility(UE.ESlateVisibility.SelfHitTestInvisible)
  end
  if not view.OnOptionCountdownTickHandle then view:StartOptionAutoChooseCountdown() end
  view:OnOptionAutoChooseCountdownTick()
end

local function showOptions(self, id)
  clearChoice(self)
  local extra = regular(self) and delay(2) ~= 1 and delay(3) or 0
  local node = self.NodeTable and self.NodeTable[id]
  if extra <= 0 or (node and node.bNotAutoChoose) then return options(self, id) end
  local entry = {node=id, extra=extra}
  local previous = self.PlayerChooseNodeTimer
  choices[self] = entry
  options(self, id)
  if choices[self] ~= entry then return end
  local timer = self.PlayerChooseNodeTimer
  if self.CurrentNode == id and self.IsInOption and regular(self) and timer and timer ~= previous
      and timer:IsStart() and timer.Time == self.AutoChooseNodeWaitTime then
    timer.Time = timer.Time + extra
    entry.timer = timer
    local ui = self.ScenarioUISys
    if ui and ui.RegisterOnAutoBtnClickedEvent and ui.UnRegisterOnAutoBtnClickedEvent then
      entry.ui = ui
      local binding = ui:RegisterOnAutoBtnClickedEvent(self, autoChanged)
      if binding and binding > 0 then entry.binding = binding end
      -- A native timer also runs with Auto off. Don't let it expire before
      -- the user enables Auto, which would select the reply immediately.
      if entry.binding and not choose(self) then autoChanged(self, false) end
    end
  else
    choices[self] = nil
  end
end
local lines = setmetatable({}, { __mode = "k" })

-- The player samples the same duration for its animation rate, camera and
-- timer. Keep that input stable even if Auto changes during the line.
local function translated(self, content)
  local types, times = original(self, content)
  if not attached or not content or not types or not times then return types, times end
  local line = lines[self]
  if line and line.content == content and line.node == self.CurrentNode then
    return types, line.times or times
  end
  local node = self.NodeTable and self.NodeTable[self.CurrentNode]
  local current = node and self.NodeContentTable and self.NodeContentTable[node.NodeContent] == content
  if current then
    line = {content = content, node = self.CurrentNode}
    lines[self] = line
  end
  if not spokenLine(self, content) then return types, times end
  local ms = delay()
  if ms <= 0 then return types, times end
  local enums = _SP.DataManager.DataEnumTypeConfig
  local language = _SP.GameSettingSystem:GetSettingValue(enums.ESettingID.VoiceLanguage)
  for i, voice in ipairs(types) do
    if voice == language then
      if not times[i] or times[i] <= 0 then break end
      local duration = times[i] + ms * 0.001
      -- At the minimum play rate the game extends the line timer, but
      -- speaker motion and its root curve still finish at the authored cut.
      -- Keep moving lines inside that cut without shortening a real voice.
      if content.ShiftedSpeakerIDs and #content.ShiftedSpeakerIDs > 0 then
        local minimum = self:GetScenarioConfigValue("NodeContentMixSpeedScale", 0.7)
        if not content.ContentTime or not minimum or minimum <= 0 then break end
        duration = math.min(duration, content.ContentTime / minimum)
        if duration <= times[i] then break end
      end
      -- Only the timing query sees this change. Leave shared audio data intact.
      local adjusted = {}
      for j, seconds in ipairs(times) do adjusted[j] = seconds end
      adjusted[i] = duration
      if current and language ~= enums.VoiceTypeEnum.c_zh then delay(true) end
      if current then line.times = adjusted end
      return types, adjusted
    end
  end
  return types, times
end

local function start(self, ...)
  lines[self] = nil
  clearChoice(self)
  return begin(self, ...)
end

local exit = rawget(player, "OnExit")
local function leave(self, ...)
  clearChoice(self)
  return exit(self, ...)
end

-- LuaTimerEvent fires only after elapsed > Time. Include the movement's
-- final frame even when accumulated tick time rounds just below the cut.
local function playLine(self, content, disabled)
  local node = self.CurrentNode
  play(self, content, disabled)
  local line = lines[self]
  if disabled or not attached or self.CurrentNode ~= node or not line or not line.times
      or line.content ~= content or not content.ShiftedSpeakerIDs or #content.ShiftedSpeakerIDs == 0 then return end
  local timer = self.NodeTimer
  if timer and timer:IsStart() and timer.Time == content.ContentTime then
    timer.Time = timer.Time - 0.000001
  end
end

-- LuaClass caches inherited methods on active instances.
local function updateInstances(from, to, previous, nextStart)
  local module = _SP.ModuleManager and _SP.ModuleManager.CurrentModule
  local scenario = module and module.SubModules and module.SubModules.ScenarioModule
  local systems = scenario and scenario.SubSystems
  local sys = systems and systems.ScenarioSys
  if not sys or type(sys.Players) ~= "table" then return end
  for _, instance in pairs(sys.Players) do
    local class = type(instance) == "table" and getmetatable(instance)
    if class == player or (class and class.Super == player) then
      if type(choose) == "function" and rawget(instance, "CanAutoChooseOption") == (attached and choose or canChoose) then
        instance.CanAutoChooseOption = attached and canChoose or choose
      end
      if supported and type(choose) == "function" then
        if exit and rawget(instance, "OnExit") == (attached and exit or leave) then
          instance.OnExit = attached and leave or exit
        end
        if rawget(instance, "PlayNodePlayerChoose") == (attached and options or showOptions) then
          instance.PlayNodePlayerChoose = attached and showOptions or options
        end
        if rawget(instance, "GetOptionAutoChooseCountdown") == (attached and countdown or optionCountdown) then
          instance.GetOptionAutoChooseCountdown = attached and optionCountdown or countdown
        end
      end
      if rawget(instance, "GetNodeAudioTransData") == from then instance.GetNodeAudioTransData = to end
      if rawget(instance, "PreCurrentNodeStart") == previous then instance.PreCurrentNodeStart = nextStart end
      if play and rawget(instance, "PlayNormalNode") == (attached and play or playLine) then
        instance.PlayNormalNode = attached and playLine or play
      end
    end
  end
end

local own = rawget(player, "GetNodeAudioTransData")
if type(choose) == "function" then
  player.CanAutoChooseOption = canChoose
  if supported then
    if exit then player.OnExit = leave end
    player.PlayNodePlayerChoose = showOptions
    player.GetOptionAutoChooseCountdown = optionCountdown
  end
end
player.GetNodeAudioTransData = translated
player.PreCurrentNodeStart = start
if play then player.PlayNormalNode = playLine end
updateInstances(original, translated, begin, start)
function player.__silverPalaceAutoplay()
  attached = false
  for instance in pairs(choices) do clearChoice(instance) end
  player.__silverPalaceAutoplay = nil
  updateInstances(translated, original, start, begin)
  if player.OnExit == leave then player.OnExit = exit end
  if player.PlayNodePlayerChoose == showOptions then player.PlayNodePlayerChoose = ownOptions end
  if player.GetOptionAutoChooseCountdown == optionCountdown then player.GetOptionAutoChooseCountdown = ownCountdown end
  if player.CanAutoChooseOption == canChoose then player.CanAutoChooseOption = choose end
  if player.GetNodeAudioTransData == translated then player.GetNodeAudioTransData = own end
  if player.PreCurrentNodeStart == start then player.PreCurrentNodeStart = begin end
  if player.PlayNormalNode == playLine then player.PlayNormalNode = ownPlay end
end
return availability()
