-- SPDX-License-Identifier: MIT
-- Run from enhancers/silverpalace with Lua 5.4.
local world, player, actors, tick, result, strength, scans = {}, nil, {}, nil, nil, 100, 0
local ticker = {FastTickProxy={}}
function ticker:RegisterLuaCoreTick_FastTick(ref, callback)
  assert(not tick and ref == ticker)
  tick = callback
  return 42
end
_SP = {GetWorld=function() return world end, LuaCoreTicker=ticker}
local actorReads = 0
local function array(t)
  function t:Add(obj) self[#self+1] = obj end
  function t:Get(i)
    if self[i] and self[i].kind then actorReads = actorReads + 1 end
    return self[i]
  end
  function t:Length() return #self end
  return t
end
local function class(name) return {StaticClass=function() return name end} end
local function material(dynamic, key, value)
  local mat = {dynamic=dynamic, key=key, value=value, ScalarParameterValues=array({})}
  function mat:IsA(kind) return kind == "instance" or (kind == "dynamic" and self.dynamic) end
  function mat:K2_GetScalarParameterValue(name)
    assert(self.dynamic)
    return name == self.key and self.value or 0
  end
  function mat:SetScalarParameterValue(name, n)
    assert(self.dynamic and name == self.key)
    self.value = n
  end
  if key then mat.ScalarParameterValues:Add({ParameterInfo={Name=key}}) end
  return mat
end
UE = {
  UMaterialInstance=class("instance"), UMaterialInstanceDynamic=class("dynamic"),
  UKismetSystemLibrary={IsValid=function(obj) return not obj.dead end},
  UMeshComponent=class("mesh"), ASPGameCharacterBase=class("character"), APlotActorBase=class("plot"),
  TArray=function() return array({}) end,
  UKismetMaterialLibrary={CreateDynamicMaterialInstance=function(w, src)
    assert(w == world and not src.dynamic)
    return material(true,src.key,src.value)
  end},
  UGameplayStatics={
    GetPlayerCharacter=function() return player end,
    GetAllActorsOfClass=function(w, kind, list)
      assert(w == world)
      scans = scans+1
      for _, actor in ipairs(actors) do if actor.kind == kind then list:Add(actor) end end
    end
  }
}
local function character(kind, parts)
  local actor = {kind=kind, parts=array(parts)}
  function actor:K2_GetComponentsByClass(t) assert(t=="mesh"); return self.parts end
  return actor
end
local function mesh(materials, flag)
  local part = {materials=materials,bCastOutline=flag}
  function part:SetCastOutline(state) self.bCastOutline=state end
  function part:GetNumMaterials() return #self.materials end
  function part:GetMaterial(i) return self.materials[i+1] end
  function part:SetMaterial(i, mat) self.materials[i+1]=mat end
  return part
end
local function callback(applied, status)
  if not applied then return strength end
  assert(applied == strength)
  result = status
end
local script = assert(loadfile("camera/outlines.lua"))
assert(script(callback)==1 and script(callback)==1)
local function step(percent)
  result, strength = nil, percent
  for i=1,5 do tick(ticker,.016) end
end
local base = material(false, "Outline_Width", 1.6)
local dynamic = material(true, "描边强度", .75)
local unrelated = material(false, "OutlineCullDistance", 7)
local body = mesh({base, dynamic, unrelated}, true)
local hair = mesh({dynamic}, true)
local ignored = mesh({base}, false)
local plot = mesh({base}, true)
local prop = mesh({base}, true)
player = character("character",{body,hair,ignored})
actors = {player,character("plot",{plot}),character("building",{prop})}
step(100)
assert(scans==0)
step(50)
assert(result > 0 and body:GetMaterial(0).value==.8 and dynamic.value==.375)
assert(plot:GetMaterial(0).value==.8 and ignored:GetMaterial(0)==base and prop:GetMaterial(0)==base)
assert(body:GetMaterial(2)==unrelated and base.value==1.6)
step(150)
assert(scans == 2)
assert(math.abs(body:GetMaterial(0).value - 2.4) < 1e-5 and dynamic.value == 1.125)
step(0)
assert(not body.bCastOutline and not hair.bCastOutline and not plot.bCastOutline and prop.bCastOutline)
assert(body:GetMaterial(0)==base and dynamic.value==.75)
step(50)
assert(body.bCastOutline and plot.bCastOutline and not ignored.bCastOutline and dynamic.value==.375)
step(100)
assert(body:GetMaterial(0)==base and dynamic.value==.75)
step(80)
local newer = material(false, "OutlineWidth", 2)
body:SetMaterial(0,newer)
dynamic.value = .25
step(100)
assert(body:GetMaterial(0)==newer and dynamic.value==.25)
step(0)
assert(not body.bCastOutline)
world, player, actors = {},nil,{}
step(0)
assert(body.bCastOutline and plot.bCastOutline and not ignored.bCastOutline)
local unsupported = mesh({unrelated}, true)
player = character("character",{unsupported})
step(85)
assert(result==0 and unsupported:GetMaterial(0)==unrelated)
step(0)
assert(not unsupported.bCastOutline)
step(100)
assert(unsupported.bCastOutline)
for i=1,300 do
  actors[i] = character(i <= 150 and "plot" or "character", {mesh({},true)})
end
strength, result = 0, nil
for i=1,101 do
  actorReads = 0
  tick(ticker,.016)
  assert(actorReads <= 3, "actor reads per tick: "..actorReads)
end
assert(result == 301)
for _, actor in ipairs(actors) do assert(not actor.parts[1].bCastOutline) end
step(100)
for _, actor in ipairs(actors) do assert(actor.parts[1].bCastOutline) end
print("Character outline controls, shared slots, replacements and restoration passed")
