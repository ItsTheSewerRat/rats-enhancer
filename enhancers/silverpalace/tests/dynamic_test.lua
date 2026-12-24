-- SPDX-License-Identifier: MIT
local tick, state, gait, fight, target, request, mode, bars, previous
local viewport = {X=3440,Y=1440}
local ticker = {FastTickProxy={},RegisterLuaCoreTick_FastTick=function(_,_,cb) tick=cb return true end}
local reads,lookups,body=0,0,-2
local input = {GetCurrentInputState=function() reads=reads+1 return state end}
local info = {GetCurControlCharacterMoveState=function() return gait end,GetIsInFight=function() return fight end}
local system = {GetGameSystem=function() return info end}
local pc = {GetViewTarget=function() return target end}
local function class(name) return {StaticClass=function() return name end} end
UE = {
  ESPInputStateGroup={BigWorld=1,Fighting=2,DungeonNormal=3,DramaState=4,Riding=5,RadialMenu=6,UISystem=7},
  ESPMoveState={Walk=10,Run=20,Sprint=30,Fall=40,Float=50,Strafe=60},
  USPCharacterInfoFacade=class("info"), USPGameSystemManager={Get=function() return system end},
  UKismetSystemLibrary={IsValid=function(obj) return not obj.dead end},
  UGameplayStatics={GetPlayerController=function() return pc end},
  ACameraActor=class("actor"), UCameraComponent=class("camera"),
  UWidgetLayoutLibrary={GetViewportSize=function() return viewport end}
}
_SP = {LuaCoreTicker=ticker, GetWorld=function() return {} end,
  ModuleManager={GetSubModule=function() lookups=lookups+1 return input end}}
local function bridge(a,b,menu)
  if menu~=nil then return end
  if a then mode,bars=a,b return end
  return body,0,0,0,request,previous
end
assert(assert(loadfile("camera/gameplay.lua"))(bridge)==1)
local function step(group, movement, fighting, flags, expected, result)
  previous = mode
  state,gait,fight,request,mode,bars=group,movement,fighting,flags,nil,nil
  tick(ticker,0.016)
  assert(mode==expected and bars==result, ("state %s, gait %s: expected %s, got %s"):format(group,movement,expected,mode))
end
-- No takeoff sample on a cold start. Each ground profile must then
-- survive a long jump, including opening the wheel before landing.
step(1,40,false,1,0,0)
for i,ground in ipairs({10,20,30}) do
  step(1,ground,false,1,i,0)
  for j=1,60 do step(1,40,false,1,i,0) end
  step(6,nil,false,1,i,0)
  step(1,50,false,1,i,0)
  step(1,20,false,1,2,0)
end
step(3,30,false,1,3,0)
step(3,40,true,1,4,0)
step(6,nil,false,1,4,0)
step(3,10,false,1,1,0)
step(7,nil,false,1,0,0)
step(6,nil,false,1,0,0)
step(1,20,false,1,2,0)
step(1,60,false,1,0,0)
step(1,40,false,1,0,0)
step(1,30,false,1,3,0)
step(1,30,false,nil,nil,nil)
step(1,40,false,1,0,0)
step(1,10,false,1,1,0)
step(1,20,false,1,2,0)
step(3,30,false,1,3,0)
step(1,30,true,1,4,0)
step(2,10,false,1,4,0)
step(5,10,true,1,0,0)
step(1,nil,false,1,0,0)
local function camera()
  return {AspectRatio=16/9,bConstrainAspectRatio=true,IsActive=function() return true end,
    SetConstraintAspectRatio=function(self,v) assert(not self.dead) self.bConstrainAspectRatio=v end}
end
local first, second = camera(),camera()
local function actor(cam)
  return {IsA=function(_,cls) return cls=="actor" end,GetComponentByClass=function() return cam end}
end
target=actor(first)
step(1,10,false,3,1,0)
assert(first.bConstrainAspectRatio)
step(4,nil,false,3,0,1)
assert(not first.bConstrainAspectRatio)
target=actor(second)
step(4,nil,false,2,0,1)
assert(first.bConstrainAspectRatio and not second.bConstrainAspectRatio)
viewport.X=2560
step(4,nil,false,2,0,0)
assert(second.bConstrainAspectRatio)
viewport.X=3440
step(4,nil,false,2,0,1)
step(4,nil,false,nil,nil,nil)
assert(second.bConstrainAspectRatio)
second.bConstrainAspectRatio=false
step(4,nil,false,2,0,0)
step(1,nil,false,2,0,0)
assert(not second.bConstrainAspectRatio)
target=actor(first)
step(4,nil,false,2,0,1)
first.dead=true
target=nil
step(4,nil,false,2,0,0)
print("Movement, combat priority, camera replacement, resizing and restoration passed")
-- Active routing can coincide with a camera handoff or a menu heartbeat.
-- Sample the input system once per frame, never cache it across ticks.
reads,lookups=0,0
for i=1,120 do
  body=i%2
  step(1,10,false,1,1,0)
end
assert(reads==120 and lookups==120,("input reads %d, lookups %d"):format(reads,lookups))
body=-2
step(1,10,false,nil,nil,nil)
assert(reads==120 and lookups==120)
input={GetCurrentInputState=function() return 5 end}
step(1,10,false,1,0,0)
