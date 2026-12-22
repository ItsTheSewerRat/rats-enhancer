-- SPDX-License-Identifier: MIT
local manual, auto, extra = false, true, 0
local player = {Super={}, PreCurrentNodeStart=function() end, OnExit=function() return true end,
  GetNodeAudioTransData=function() return {1}, {2} end,
  CanAutoChooseOption=function() return auto end}
function player.Super:GetOptionAutoChooseCountdown()
  if not self:CanAutoChooseOption() then return false, -1, 0 end
  return true, 1, self.AutoChooseNodeWaitTime
end
function player.Super:PlayNodePlayerChoose(id)
  self.IsInOption = true
  self.displayed = select(3, self:GetOptionAutoChooseCountdown())
  if not self.skip then
    self.PlayerChooseNodeTimer = {Time=self.AutoChooseNodeWaitTime, Timer=0, IsStart=function() return true end,
      Pause=function(t) t.bPause=true end, Continue=function(t) t.bPause=false end}
  end
end
player.__index = player
local path = "Module/CommonSubModule/SubModule_Scenario/ModuleSystem/ScenarioPlayer/CScenarioPlayer"
package.loaded[path] = player
local instance = setmetatable({IsInOption=true,CanAutoChooseOption=player.CanAutoChooseOption},player)
instance.OnExit = player.OnExit
instance.PlayNodePlayerChoose = player.Super.PlayNodePlayerChoose
instance.GetOptionAutoChooseCountdown = player.Super.GetOptionAutoChooseCountdown
local system = {Players={instance}, GetIsCTypeAutoPlay=function() return true end}
_SP = {MakeClass=true, DataManager={DataEnumTypeConfig={NodeContentType={Normal=1},VoiceTypeEnum={c_zh=1},
  ESettingID={VoiceLanguage=1}}}, GameSettingSystem={GetSettingValue=function() return 1 end},
  ModuleManager={CurrentModule={SubModules={ScenarioModule={SubSystems={ScenarioSys=system}}}}}}
local function request(kind)
  if kind == 2 then return manual and 1 or 0 end
  if kind == 3 then return extra end
  return 1000
end
local load = assert(loadfile("dialogue/autoplay.lua"))
local original = player.CanAutoChooseOption
assert(load(request)==1 and load(request)==1)
assert(instance:CanAutoChooseOption())
manual = true
assert(not instance:CanAutoChooseOption())
assert(not setmetatable({IsInOption=true}, player):CanAutoChooseOption())
for _, key in ipairs({"bWaitQTE","ShowCommonQTEOption","ShowScenarioPOVOption"}) do
  instance[key] = true
  assert(instance:CanAutoChooseOption())
  instance[key] = nil
end
manual, auto = false, false
assert(not instance:CanAutoChooseOption())
auto = true
assert(instance:CanAutoChooseOption())
instance.AutoChooseNodeWaitTime, instance.CurrentNode = 2, 7
instance:PlayNodePlayerChoose(7)
assert(instance.displayed==2 and instance.PlayerChooseNodeTimer.Time==2)
extra = 10
instance:PlayNodePlayerChoose(7)
assert(instance.displayed==12 and instance.PlayerChooseNodeTimer.Time==12 and instance.AutoChooseNodeWaitTime==2)
extra = 30
assert(select(3, instance:GetOptionAutoChooseCountdown())==12)
instance.skip = true
instance:PlayNodePlayerChoose(7)
assert(instance.PlayerChooseNodeTimer.Time==12)
instance.skip = false
for _, key in ipairs({"bWaitQTE","ShowCommonQTEOption","ShowScenarioPOVOption"}) do
  instance[key] = true
  instance:PlayNodePlayerChoose(7)
  assert(instance.displayed==2 and instance.PlayerChooseNodeTimer.Time==2)
  instance[key] = nil
end
manual = true
instance:PlayNodePlayerChoose(7)
assert(instance.displayed==0 and instance.PlayerChooseNodeTimer.Time==2 and not instance:CanAutoChooseOption())
instance.IsInOption = false
instance.ScenarioSys = system
local line = {TextID=10}
instance.NodeTable,instance.NodeContentTable,instance.CurrentNode = {{NodeContent=1,NodeContentType=1}},{line},1
local _,times = instance:GetNodeAudioTransData(line)
assert(times[1]==3)

-- The native menu loses the second and third return values on Auto resume.
local callback
local list = {GetEntryWidgetFromItem=function(_, index) assert(index==0) end}
local view = {WidgetBP={UniFallView_Interacting=list},
  StartOptionAutoChooseCountdown=function(self) self.OnOptionCountdownTickHandle=1 end,
  OnOptionAutoChooseCountdownTick=function(self)
    local timer = instance.PlayerChooseNodeTimer
    self.progress = (timer.Time-timer.Timer)/self.OptionCountdownTotal
  end}
local module = _SP.ModuleManager.CurrentModule.SubModules.ScenarioModule
module.GetViewModel = function() return {GetWidgetLuaObject=function() return view end} end
system.OnlyPlayingPlayer = instance
instance.ScenarioUISys = {ParentSubModule=module,
  RegisterOnAutoBtnClickedEvent=function(_,owner,fn)
    assert(owner==instance and not callback)
    callback=fn
    return 17
  end,
  UnRegisterOnAutoBtnClickedEvent=function(_,id) assert(id==17 and callback) callback=nil end}
local function toggle(enabled)
  auto = enabled
  view.OptionAutoChooseIndex, view.OptionCountdownTotal, view.OnOptionCountdownTickHandle = -1, 0, nil
  callback(instance, enabled)
end
manual, auto, extra = false, false, 10
instance:PlayNodePlayerChoose(1)
local timer = instance.PlayerChooseNodeTimer
assert(timer.bPause and timer.Time==12 and instance.displayed==0)
toggle(true)
assert(not timer.bPause and view.OptionAutoChooseIndex==1 and view.OptionCountdownTotal==12)
assert(view.progress==1 and view.OnOptionCountdownTickHandle)
timer.Timer = 3
toggle(false)
assert(timer.bPause)
toggle(true)
assert(not timer.bPause and view.progress==0.75 and timer.Time==12)
instance:PreCurrentNodeStart()
assert(not callback)
instance.NodeTable[1].bNotAutoChoose = true
instance:PlayNodePlayerChoose(1)
assert(not callback and instance.PlayerChooseNodeTimer.Time==2)
instance.NodeTable[1].bNotAutoChoose = nil
instance:PlayNodePlayerChoose(1)
assert(callback and instance:OnExit() and not callback)
instance:PlayNodePlayerChoose(1)
toggle(false)
player.__silverPalaceAutoplay()
assert(not callback and not instance.PlayerChooseNodeTimer.bPause and instance.OnExit==player.OnExit)
assert(instance.CanAutoChooseOption == original and player.CanAutoChooseOption == original)
assert(instance.PlayNodePlayerChoose==player.Super.PlayNodePlayerChoose and player.PlayNodePlayerChoose==nil)
assert(instance.GetOptionAutoChooseCountdown==player.Super.GetOptionAutoChooseCountdown)
print("Dialogue choices, timer, progress, exceptions, line timing and restoration passed")
