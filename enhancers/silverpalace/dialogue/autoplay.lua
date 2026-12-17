-- SPDX-License-Identifier: MIT
local delay = ...
if not (_SP and _SP.MakeClass and type(delay) == "function" and _SP.DataManager
    and _SP.DataManager.DataEnumTypeConfig and _SP.DataManager.DataEnumTypeConfig.NodeContentType) then
  return 0
end

local path = "Module/CommonSubModule/SubModule_Scenario/ModuleSystem/ScenarioPlayer/"
local ok, player = pcall(require, path .. "CScenarioPlayer")
if not ok or type(player) ~= "table" then return 0 end
if rawget(player, "__silverPalaceAutoplay") then return 1 end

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
  return begin(self, ...)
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
      if rawget(instance, "GetNodeAudioTransData") == from then instance.GetNodeAudioTransData = to end
      if rawget(instance, "PreCurrentNodeStart") == previous then instance.PreCurrentNodeStart = nextStart end
      if play and rawget(instance, "PlayNormalNode") == (attached and play or playLine) then
        instance.PlayNormalNode = attached and playLine or play
      end
    end
  end
end

local own = rawget(player, "GetNodeAudioTransData")
player.GetNodeAudioTransData = translated
player.PreCurrentNodeStart = start
if play then player.PlayNormalNode = playLine end
updateInstances(original, translated, begin, start)
function player.__silverPalaceAutoplay()
  attached = false
  player.__silverPalaceAutoplay = nil
  updateInstances(translated, original, start, begin)
  if player.GetNodeAudioTransData == translated then player.GetNodeAudioTransData = own end
  if player.PreCurrentNodeStart == start then player.PreCurrentNodeStart = begin end
  if player.PlayNormalNode == playLine then player.PlayNormalNode = ownPlay end
end
return 1
