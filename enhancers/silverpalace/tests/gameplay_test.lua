-- SPDX-License-Identifier: MIT
-- Run from enhancers/silverpalace with Lua 5.4.
local state, request, pc, pawn, rider, result, active
local ticker = {FastTickProxy={}}
function ticker:RegisterLuaCoreTick_FastTick(selfRef, fn)
  assert(selfRef == self and not self.fn)
  self.fn = fn
  return 7
end
local input = {GetCurrentInputState=function() return state end}
local function array(t)
  function t:Get(i) assert(i > 0 and i <= #self) return self[i] end
  function t:Length() return #self end
  function t:Add(item) table.insert(self, item) end
  function t:Remove(i) table.remove(self, i) end
  return t
end
local function class(name) return {StaticClass=function() return name end} end
local role = {Ca_GetCurrentCharacter=function() return rider end, GetHorseActor=function() return pawn end}
UE = {
  ESPInputStateGroup={BigWorld=1,Fighting=2,DungeonNormal=3,Climbing=4,Riding=5,Fetching=6,FlyingRiding=7,
    UISystem=8,HorseRace=9,DramaState=10,Focus=11},
  TArray=function() return array({}) end,
  FTransform=function() return {} end, FVector=function(x,y,z) return {X=x,Y=y,Z=z} end,
  ECollisionEnabled={NoCollision=0}, EAttachmentRule={SnapToTarget=2}, EBoneSpaces={ComponentSpace=1},
  EDitherByCameraOption={ForceOff=2}, EVisibilityBasedAnimTickOption={AlwaysTickPoseAndRefreshBones=0},
  UKismetSystemLibrary={IsValid=function(obj) return not obj.dead end},
  UGameplayStatics={GetPlayerController=function() return pc end,GetPlayerCharacter=function() return pawn end,
    GetPlayerPawn=function() return pawn end},
  USPRoleManagerSystem=class("role"), USPPawnAvatarComponent=class("avatar"),
  USPGameSystemManager={Get=function() return {GetGameSystem=function() return role end} end},
  UMeshComponent=class("mesh"), UStaticMeshComponent=class("static"), UChildActorComponent=class("child"),
  USkeletalMeshComponent=class("skin"), UPoseableMeshComponent=class("pose")
}
_SP = {GetWorld=function() return {} end, LuaCoreTicker=ticker,
  ModuleManager={GetSubModule=function(_, n) assert(n=="InputSystem") return input end}}

local created, alive, fault = 0, 0
local component = {}
function component:GetName() return self.name end
function component:GetComponentTickInterval() return self.interval end
function component:SetComponentTickIntervalAndCooldown(interval) self.interval=interval end
function component:AddTickPrerequisiteComponent(leader)
  assert(self.copy and leader ~= self)
  self.after=leader
end
function component:GetOwner() return self.actor end
function component:GetAttachParent() return self.parent end
function component:GetAttachSocketName() return self.socket or "None" end
function component:IsVisible() return self.Visibility end
function component:IsA(t) return self.class == t end
function component:GetSkinnedAsset() return self.asset end
function component:GetNumMaterials() return #self.asset.slots end
function component:GetMaterial(i) assert(i>=0 and i<self:GetNumMaterials()) return self.material end
function component:GetMaterialSlotNames() return self.asset.slots end
function component:GetOverlayMaterial() return self.OverlayMaterial end
function component:GetTriggerConditionalMask() return self.TriggerConditionalMask end
function component:GetForcedLOD() return self.ForcedLOD or 0 end
function component:GetNumLODs() return 2 end
function component:GetPredictedLODLevel() return self.lod or 0 end
function component:IsMaterialSectionShown(i,lod) return self.sections[lod][i] ~= false end
function component:ShowMaterialSection(i,section,show,lod)
  assert(self.copy and i==section and type(show)=="boolean")
  self.sections[lod][i] = show
end
function component:GetSocketBoneName(socket)
  return socket=="Slot_07" and "joint_3" or socket
end
function component:GetBoneIndex(key) return ({neck_01=3,head=4,joint_3=5,hand_r=6})[key] or -1 end
local bones = {"root","pelvis","spine","neck_01","head","joint_3","hand_r","coat_root","coat_tip","hair"}
function component:GetNumBones() return #bones end
function component:GetBoneName(index) return assert(bones[index+1]) end
function component:GetParentBone(bone)
  return ({head="neck_01",neck_01="spine",joint_3="head",coat_root="neck_01",
    coat_tip="coat_root",hair="neck_01"})[bone] or "None"
end
function component:GetBoneTransformByName(bone,space)
  assert(self.copy and not self.cut and bone=="coat_root" and space==1)
  return {frame=self.frame}
end
function component:GetBoneTransform(bone,space)
  assert(not self.copy and bone=="coat_root" and space==2)
  return {frame=self.frame}
end
function component:SetBoneTransformByName(bone,transform,space)
  assert(self.copy and self.cut=="neck_01" and bone=="coat_root" and space==1)
  self.coatFrame = transform.frame
end
function component:BoneIsChildOf(b,p) return b=="joint_3" and p=="head" end
function component:SetLightingChannels(a,b,c)
  assert(self.copy)
  self.LightingChannels = {bChannel0=a,bChannel1=b,bChannel2=c}
end
function component:SetVLMLightingChannels(a,b,c)
  assert(self.copy)
  self.VLMLightingChannels = {bChannel0=a,bChannel1=b,bChannel2=c}
end
function component:SetCustomPrimitiveDataFloat(index,n)
  assert(self.copy and index>=0)
  self.CustomPrimitiveDataInternal.Data[index+1]=n
end
function component:SetHiddenInGame(v,propagate)
  assert(self.copy and not propagate)
  self.bHiddenInGame=v
end
function component:SetStaticMesh(asset) assert(self.copy) self.StaticMesh,self.asset=asset,asset end
function component:K2_AttachToComponent(p, _, x,y,z,weld)
  assert(self.copy and x==2 and y==2 and z==2 and not weld)
  self.parent = p
  return true
end
function component:SetMaterial(_, value) assert(self.copy) self.material = value end
function component:SetSkinnedAssetAndUpdate(a) assert(self.copy) self.asset = a end
local invalidLinks = 0
function component:SetLeaderPoseComponent(p, force, tick)
  -- A poseable component is not a valid skeletal animation leader in this game.
  if not p or p.class~="skin" or p.copy or p==self then
    invalidLinks = invalidLinks+1
    error("Invalid animation leader")
  end
  assert(self.copy and force and not tick and (not self.CastShadow or fault ~= "shadow"))
  self.leader = p
end
function component:CopyPoseFromSkeletalComponent(p)
  assert(self.copy and self.class=="pose" and self.asset==p.asset and fault ~= "pose")
  self.frame, self.cut, self.coatFrame = p.frame, nil, nil
end
function component:SetBoneScaleByName(bone, scale, space)
  assert(self.copy and self.class=="pose" and bone=="neck_01" and scale.Z<0.01 and space==1)
  self.cut = bone
end
function component:GetBoneScaleByName(bone,space)
  assert(self.cut==bone and space==1)
  return {Z=fault=="scale" and 1 or 0.001}
end
function component:K2_DestroyComponent(actor)
  assert(self.copy and actor == self.actor and not self.dead)
  self.dead = true
  alive = alive - 1
end
for _, key in ipairs({"Visibility","GenerateOverlapEvents","CollisionEnabled","CastShadow","VisibleInRayTracing",
    "HiddenInSceneCapture","HiddenInReflectionAndSkyLightCapture","ShadowGroupId","OverlayMaterial",
    "ForcedLOD","TriggerConditionalMask","DitherByCameraOption","CustomDepthStencilWriteMask",
    "CustomDepthStencilValue"}) do
  component["Set"..key] = function(self, value) assert(self.copy) self[key] = value end
end

for _, key in ipairs({"CastHiddenShadow","ExcludeFromLightAttachmentGroup","ShadowGroupRoot","CastInsetShadow","CastContactShadow",
    "AffectDynamicIndirectLighting","AffectIndirectLightingWhileHidden",
    "RenderToonMainLight","ReceivesDecals","SingleSampleShadowFromStationaryLights","RenderCustomDepth"}) do
  component["Set"..key] = function(self, value)
    assert(self.copy)
    self["b"..key] = value
  end
end
local function model(name)
  return {GetName=function() return name end, slots=array({"Surface"}), cloth=array({}),
    GetMeshClothingAssets=function(self) return self.cloth end}
end

local function hero(name)
  local actor = {name=name, all={}, avatar={}}
  function actor:GetName() return self.name end
  function actor:GetComponentByClass(k) assert(k == "avatar") return self.avatar end
  function actor:part(label, kind, copy)
    local p = setmetatable({actor=self,name=label,class=kind or "skin",Visibility=true,asset=model(label),material={},
      copy=copy,frame=0,sections={[0]={},[1]={}}, ShadowGroupId=copy and 0 or 26,
      SeqLightMatchTag=copy and "" or "HeroLight",
      VisibilityBasedAnimTickOption=3, bEnableUpdateRateOptimizations=true, interval=.05,
      bCastInsetShadow=not copy,bRenderToonMainLight=not copy,bRenderInMainPass=true,bRenderInDepthPass=true,
      bUseAttachParentBound=false,CastShadow=not copy,bSelfShadowOnly=false,
      bCastContactShadow=not copy,bExcludeFromLightAttachmentGroup=false,
      bAffectDynamicIndirectLighting=not copy,bAffectIndirectLightingWhileHidden=false,bShadowGroupRoot=false,
      LightingChannels={bChannel0=copy==true,bChannel1=not copy,bChannel2=false},
      VLMLightingChannels={bChannel0=copy==true,bChannel1=false,bChannel2=not copy},
      bSingleSampleShadowFromStationaryLights=not copy,bReceivesDecals=copy==true,bRenderCustomDepth=not copy,
      CustomDepthStencilWriteMask=copy and 0 or 4,CustomDepthStencilValue=copy and 0 or 73,
      CustomPrimitiveDataInternal={Data=array({})}}, {__index=component})
    table.insert(self.all,p)
    return p
  end
  function actor:K2_GetComponentsByClass(k)
    if k=="child" then return self.children or array({}) end
    assert(k == "mesh")
    local out = array({})
    for _,p in ipairs(self.all) do if not p.dead then out:Add(p) end end
    return out
  end
  function actor:AddComponentByClass(k,manual,_,defer)
    assert(manual and not defer and fault ~= "spawn")
    created, alive = created+1, alive+1
    return self:part("view", k, true)
  end
  actor.Mesh = actor:part("body")
  actor.Mesh.bShadowGroupRoot=true
  local a = actor.avatar
  a.MainBody, a.Face, a.Hair = actor.Mesh, actor:part("A"), actor:part("B")
  a.MainBodyAlias, a.HairAlias = a.MainBody,a.Hair
  a.SpecialGlasses = actor:part("C")
  actor.cap = actor:part("D","static")
  actor.cap.parent, actor.cap.socket, actor.cap.StaticMesh = a.MainBody,"head",actor.cap.asset
  actor.weapon = actor:part("weapon")
  actor.weapon.parent, actor.weapon.socket = a.MainBody,"hand_r"
  function a:GetSkeletalMeshPartComponent(label) return self[label] end
  function a:GetAllAvatarPartName()
    return array({"MainBody","Face","Hair","HairAlias","MainBodyAlias","SpecialGlasses"})
  end
  return actor
end
local function controller()
  return {GetName=function() return "Controller" end,HiddenPrimitiveComponents=array({})}
end
local headShadows, mounted = true, nil
local menuMode
local function gameplay(feet, status, mode)
  menuMode = mode
  if feet then active, result = feet, status return end
  if request then return request, "Controller", headShadows and 1 or 0, mounted and 1 or 0 end
end
local script = assert(loadfile("camera/gameplay.lua"))
assert(script(gameplay)==1 and script(gameplay)==1)
local function step(name, group, expected, dt)
  request, state, result, active = name, group, nil, nil
  ticker.fn(ticker,dt or 0.016)
  assert(result==expected, ("expected %s, got %s"):format(expected, result))
  if request then assert(active == ((request~=0 and state<=6 and state~=5 and not mounted) and 1 or 0)) end
end

pc, pawn = controller(), hero("Hero")
local hidden = pc.HiddenPrimitiveComponents
hidden:Add(pawn.weapon)
-- A socket hat has the component default group. The hair has the
-- character's group but needs its parent's per-character shadow.
pawn.cap.ShadowGroupId, pawn.cap.bCastInsetShadow = 0, false
pawn.avatar.Hair.bCastInsetShadow = false
step(nil,1,nil)
assert(created == 0)
step("Hero",1,5)
assert(alive==6 and #hidden==6)
local torso
for _, p in ipairs(pawn.all) do
  if p.copy then
    assert(p.Visibility and p.bRenderToonMainLight and p.LightingChannels.bChannel1)
    assert(p.CollisionEnabled == 0 and not p.GenerateOverlapEvents)
    assert(p.DitherByCameraOption==2 and not p.parent.DitherByCameraOption)
    assert(p.material == p.parent.material)
    if p.class=="pose" then
      torso=p
      assert(p.after==pawn.Mesh and p.interval==0 and p.bUseAttachParentBound)
      assert(p.HiddenInSceneCapture and p.HiddenInReflectionAndSkyLightCapture and not p.bHiddenInGame)
      assert(p.cut=="neck_01" and p.CastShadow and p.bSelfShadowOnly and not p.VisibleInRayTracing)
      assert(p.ShadowGroupId==26 and p.bShadowGroupRoot and p.bCastInsetShadow)
      assert(p.SeqLightMatchTag=="HeroLight")
      assert(p.VLMLightingChannels.bChannel2 and not p.VLMLightingChannels.bChannel0)
      assert(p.bSingleSampleShadowFromStationaryLights and not p.bReceivesDecals)
      assert(p.bRenderCustomDepth and p.CustomDepthStencilWriteMask==4 and p.CustomDepthStencilValue==73)
    else
      assert(p.CastShadow and p.VisibleInRayTracing and p.bRenderInMainPass and p.bRenderInDepthPass)
      assert(p.bHiddenInGame and p.bCastHiddenShadow and not p.bSelfShadowOnly)
      assert(not p.bExcludeFromLightAttachmentGroup)
      assert(p.ShadowGroupId==26 and p.bCastInsetShadow and not p.bShadowGroupRoot)
      assert(p.bAffectDynamicIndirectLighting and p.bAffectIndirectLightingWhileHidden)
      assert(not p.bRenderCustomDepth)
      assert(p.class=="static" or p.leader==p.parent)
    end
  end
end
for i=1,90 do
  assert(pawn.Mesh.VisibilityBasedAnimTickOption==0 and pawn.Mesh.interval==0 and not pawn.Mesh.bEnableUpdateRateOptimizations)
  pawn.Mesh.frame = i
  step("Hero",1,5)
  assert(torso.frame==i and torso.coatFrame==i and created==6)
end
local other = hero("Other")
-- Only the inset shadow changes. Every world caster stays complete.
local function checkView(view, group)
  assert(view.CastShadow and view.bSelfShadowOnly and view.bCastInsetShadow and not view.VisibleInRayTracing)
  assert(view.ShadowGroupId==(headShadows and group or 0) and view.bExcludeFromLightAttachmentGroup==(not headShadows))
  assert(view.bShadowGroupRoot==(headShadows and view.class=="pose"))
end
local function checkWorld(p, body, group)
  assert(p.Visibility and p.CastShadow and p.bHiddenInGame and p.bCastHiddenShadow and not p.bSelfShadowOnly)
  assert(p.VisibleInRayTracing and p.bAffectIndirectLightingWhileHidden and p.ShadowGroupId==group)
  assert(p.bShadowGroupRoot==(p.parent==body and not headShadows))
end
local face, hair = pawn.avatar.Face, pawn.avatar.Hair
hair.ForcedLOD = 2
local function checkShadowMode()
  checkView(torso,26)
  assert(not pawn.Mesh.bSelfShadowOnly and pawn.Mesh.CastShadow)
  assert(torso.bUseAttachParentBound and not torso.dead)
  local count = 0
  for _, p in ipairs(pawn.all) do
    if p.copy and p.bHiddenInGame then
      count = count+1
      checkWorld(p,pawn.Mesh,26)
      if p.parent==pawn.Mesh then
        assert(p.leader==pawn.Mesh and p.CastShadow~=torso.VisibleInRayTracing)
        assert(torso.cut=="neck_01" and torso.coatFrame==pawn.Mesh.frame)
      end
      assert(p.bCastInsetShadow and p.bCastContactShadow and p.parent.CastShadow)
      assert(not p.bExcludeFromLightAttachmentGroup)
      if p.class~="static" then assert(p:GetForcedLOD()==(p.parent==hair and 2 or 0)) end
    end
  end
  assert(count==5 and created==6 and face:GetForcedLOD()==0 and hair:GetForcedLOD()==2)
  assert(#hidden==6 and pawn.cap.ShadowGroupId==0 and not pawn.cap.bCastInsetShadow and not hair.bCastInsetShadow)
end
pawn.Mesh.bEnableUpdateRateOptimizations = true
headShadows = false
for i=1,64 do
  pawn.Mesh.frame = math.floor((i-1)/2)
  step("Hero",1,5,1/64)
  assert(torso.frame==pawn.Mesh.frame and not pawn.Mesh.bEnableUpdateRateOptimizations)
  checkShadowMode()
end
headShadows = true
step("Hero",1,5)
checkShadowMode()
-- Before the player receives a group ID, only one body copy can
-- own the group. The other must never cast onto the ground.
for _,p in ipairs(pawn.all) do if not p.copy then p.ShadowGroupId=0 end end
for _, enabled in ipairs({false,true}) do
  headShadows = enabled
  step("Hero",1,5,0.3)
  checkView(torso,0)
  for _,p in ipairs(pawn.all) do
    if p.copy and p.bHiddenInGame then checkWorld(p,pawn.Mesh,0) end
  end
end
for _,p in ipairs(pawn.all) do if not p.copy and p~=pawn.cap then p.ShadowGroupId=26 end end
-- An explicit exclusion or a separate shadow group stays authoritative.
local hatShadow, hairShadow
for _, p in ipairs(pawn.all) do
  if p.copy and p.parent==pawn.cap then hatShadow=p end
  if p.copy and p.parent==hair then hairShadow=p end
end
pawn.cap.bExcludeFromLightAttachmentGroup, hair.ShadowGroupId = true, 72
step("Hero",1,5,0.3)
assert(hatShadow.bExcludeFromLightAttachmentGroup and hatShadow.ShadowGroupId==0 and not hatShadow.bCastInsetShadow)
assert(hairShadow.ShadowGroupId==72 and not hairShadow.bCastInsetShadow)
pawn.cap.bExcludeFromLightAttachmentGroup, hair.ShadowGroupId = false, 26
step("Hero",1,5,0.3)
checkShadowMode()
-- Never cast a second world silhouette when the self-only flag is absent.
torso.bSelfShadowOnly = nil
step("Hero",1,5,0.3)
assert(not torso.CastShadow and torso.bSelfShadowOnly==nil)
torso.bSelfShadowOnly = false
step("Hero",1,5,0.3)
checkShadowMode()
-- Inspect and grab share Focus and can reset the controller's hidden list.
for _, enabled in ipairs({false,true}) do
  headShadows = enabled
  hidden:Remove(2)
  step("Hero",11,5)
  checkShadowMode()
  step("Hero",6,5)
  step("Hero",11,5)
  step("Hero",1,5)
  checkShadowMode()
end
hidden:Add(other.Mesh)
pawn.avatar.Face.Visibility = false
step("Hero",2,4,0.3)
assert(alive==5 and not torso.dead and created==6)
for i=1,10 do
  pawn.Mesh.frame=90+i
  pawn.avatar.Face.Visibility=i%2==1
  step("Hero",2,4+i%2,0.3)
  assert(torso.frame==90+i and not torso.dead and alive==5+i%2)
end
step("Hero",8,0)
assert(#hidden==2 and hidden[1]==pawn.weapon and hidden[2]==other.Mesh and alive==0)
assert(torso.dead and pawn.Mesh.interval==.05 and pawn.Mesh.bEnableUpdateRateOptimizations and pawn.Mesh.VisibilityBasedAnimTickOption==3)
rider, pawn = pawn, hero("Horse")
step("Hero",5,4)
assert(alive==5 and #hidden==6)
-- Both pawn lookups can point to the horse. Validate the rider on a
-- live handoff, cold entry, and after a missed attachment during mounting.
local heroRider, horse = rider, pawn
rider = horse
local parent = horse
function heroRider:GetAttachParentActor() return parent end
function horse:GetAttachedActors(out,reset,recursive)
  assert(reset and not recursive)
  out:Add(other)
  out:Add(heroRider)
end
local before, horseParts = created, #horse.all
step("Hero",7,4)
step("Hero",9,4)
assert(alive==5 and created==before and #horse.all==horseParts)
step(nil,1,nil)
for _, enabled in ipairs({false,true}) do
  headShadows = enabled
  parent = other
  step("Hero",5,-8)
  assert(alive==0 and #hidden==2)
  parent = horse
  step("Hero",5,4,0.09)
  assert(alive==5 and #hidden==6)
  for i=3,#hidden do assert(hidden[i]:GetOwner()==heroRider) end
  for _, p in ipairs(heroRider.all) do
    if p.copy and not p.dead and p.bHiddenInGame then
      checkWorld(p,heroRider.Mesh,26)
      if p.parent==heroRider.Mesh then assert(p.leader==heroRider.Mesh) end
    elseif p.copy and not p.dead and p.parent==heroRider.Mesh then
      checkView(p,26)
      assert(p.cut=="neck_01")
    end
  end
  step(nil,1,nil)
  -- The camera has a rider before input switches from BigWorld.
  mounted = true
  step("Hero",1,4)
  step("Hero",5,4)
  step("Hero",8,0)
  assert(alive==0 and #hidden==2)
  mounted = nil
end
rider = heroRider
step("Hero",5,4)
pc, pawn = controller(), hero("Next")
pawn.Mesh.LeaderPoseComponent=pawn:part("leader")
pawn.Mesh.ShadowGroupId, pawn.Mesh.bShadowGroupRoot, pawn.Mesh.bCastInsetShadow = 0, false, false
pawn.Mesh.LeaderPoseComponent.bShadowGroupRoot=true
step("Next",1,5)
assert(#hidden==2 and alive==6)
local function checkModularShadow()
  local roots, casters = 0, 0
  for _, p in ipairs(pawn.all) do
    if p.copy and p.Visibility and not p.dead then
      if p.bHiddenInGame then
        checkWorld(p,pawn.Mesh,26)
        if p.parent==pawn.Mesh then assert(p.leader==pawn.Mesh.LeaderPoseComponent) end
        casters = casters+1
      else
        checkView(p,26)
        assert(p.parent==pawn.Mesh and p.class=="pose" and p.cut=="neck_01")
        roots = roots+1
      end
    end
  end
  assert(roots==1 and casters==5 and not pawn.Mesh.bShadowGroupRoot and pawn.Mesh.ShadowGroupId==0)
end
checkModularShadow()
for _, enabled in ipairs({false,true}) do
  headShadows = enabled
  step("Next",1,5)
  checkModularShadow()
end
step("Next",10,0)
assert(alive==0 and #pc.HiddenPrimitiveComponents==0)
step("Wrong",1,-1)
step(nil,1,nil)
for reason, code in pairs({spawn=-3,shadow=-5,pose=-4,scale=-4}) do
  fault=reason
  step("Next",1,code)
  assert(alive==0 and #pc.HiddenPrimitiveComponents==0)
  assert(pawn.Mesh.LeaderPoseComponent.interval==.05 and pawn.Mesh.LeaderPoseComponent.bEnableUpdateRateOptimizations)
  fault=nil
  step(nil,1,nil)
end
step("Next",1,5)
fault="pose"
step("Next",1,-4)
assert(alive==0 and #pc.HiddenPrimitiveComponents==0)
fault=nil
step("Next",1,5,1.1)
step(nil,1,nil)
assert(alive==0 and #pc.HiddenPrimitiveComponents==0)
-- A rejected weak reference and an already hidden head must survive cleanup.
local exclusions = pc.HiddenPrimitiveComponents
exclusions:Add(other.Mesh)
local normal = exclusions.Add
function exclusions:Add(item)
  normal(self,#self==2 and {} or item)
end
step("Next",1,-6)
assert(alive==0 and #exclusions==1 and exclusions[1]==other.Mesh)
step(nil,1,nil)
exclusions.Add=normal
exclusions:Add(pawn.avatar.Face)
step("Next",1,4)
table.insert(exclusions,1,rider.Mesh)
step(nil,1,nil)
assert(alive==0 and #exclusions==3 and exclusions[1]==rider.Mesh and exclusions[3]==pawn.avatar.Face)
-- Loading with the setting off still needs the complete ground shadow.
-- Every follower must use an original skeletal leader, never the pose.
pc, pawn = controller(), hero("Login")
headShadows = false
step("Login",1,5)
local loginView
for _, p in ipairs(pawn.all) do
  if p.copy and p.bHiddenInGame then
    checkWorld(p,pawn.Mesh,26)
    assert(p.class=="static" or p.leader==p.parent)
  elseif p.copy then loginView=p end
end
checkView(loginView,26)
assert(alive==6 and loginView.cut=="neck_01" and #pc.HiddenPrimitiveComponents==5)
step("Login",1,5,0.3)
headShadows = true
step("Login",1,5)
checkView(loginView,26)
assert(alive==6 and not loginView.dead)
step(nil,1,nil)
assert(alive==0 and #pc.HiddenPrimitiveComponents==0)
-- Reject an unsupported leader before entering native code, even when
-- the game supplies one. A failed initialization must clean up.
pawn.avatar.Hair.LeaderPoseComponent=pawn:part("Invalid","pose")
step("Login",1,-5)
assert(invalidLinks==0 and alive==0 and #pc.HiddenPrimitiveComponents==0)
step(nil,1,nil)
print("Separate body, animation, shadow copies, attachments, ownership, restoration and rollback passed")

-- Hidden sections and accessory slots belong to a LOD. The outer panel
-- has a separate overlay and mask. Both can change without a new mesh.
pc, pawn = controller(), hero("Coat")
UE.ERelativeTransformSpace={RTS_Component=2}
local body = pawn.Mesh
local hair = pawn.avatar.Hair
hair.asset.slots = array({"Hair","Coat_Outer","Coat_Lining","Glasses"})
body.asset.slots = array({"Coat_Surface","Lining","Tiara_01","OuterPanel_Mask","Crown_Cape","Hair_Clothing_FX","Head","Neck_01","Face"})
body.asset.cloth:Add({})
body.sections[0][1] = false
body.sections[1][1] = false
body.OverlayMaterial, body.TriggerConditionalMask, body.ForcedLOD = {}, true, 1
body.CustomPrimitiveDataInternal.Data = array({0.75,0,1})
local ornament = pawn:part("Accessory")
ornament.parent, ornament.socket = body, "Slot_07"
local extra = pawn:part("Equipment")
extra.asset=model("SK_Tiara_02")
local child = hero("Child")
function child:GetParentActor() return pawn end
pawn.children = array({{ChildActor=child}})
child.Mesh.parent, child.Mesh.socket = body, "Slot_07"
-- Unrelated meshes on the child aren't attached to the player's head.
child.cap.parent = nil
local outside = pawn:part("Fabric_Surface")
outside.parent, outside.socket = body,"hand_r"
outside.asset=model("SK_Crown")
local collar=pawn:part("Collar")
collar.parent, collar.socket = body,"neck_01"
local coat=pawn:part("Costume")
coat.parent, coat.asset=hair,model("SK_Part_02")
local tail=pawn:part("Lower")
tail.parent, tail.asset=hair,model("SK_Hair_Coat")
pawn.avatar.Outfit=coat
local names=pawn.avatar.GetAllAvatarPartName
function pawn.avatar:GetAllAvatarPartName()
  local all=names(self)
  all:Add("Outfit")
  return all
end
step("Coat",1,8)
local view, shadow, panel
for _, p in ipairs(pawn.all) do
  if p.copy and p.parent==hair and not p.bHiddenInGame then panel=p end
  if p.copy and p.parent==body then
    if p.bHiddenInGame then shadow=p else view=p end
  end
end
local seen = {}
for _,part in ipairs(pc.HiddenPrimitiveComponents) do seen[part]=true end
assert(seen[ornament] and seen[extra] and seen[child.Mesh] and not seen[child.cap])
assert(not seen[outside] and not seen[pawn.weapon] and not seen[child.weapon] and not body.bHiddenInGame)
assert(not seen[collar] and not seen[coat] and not seen[tail])
assert(seen[hair] and panel.Visibility and panel.leader==hair and panel.HiddenInSceneCapture)
assert(not panel:IsMaterialSectionShown(0,0) and not panel:IsMaterialSectionShown(3,0))
assert(panel:IsMaterialSectionShown(1,0) and panel:IsMaterialSectionShown(2,0))
assert(not panel:IsMaterialSectionShown(0,1) and panel:IsMaterialSectionShown(1,1))
assert(view.Visibility and view.cut=="neck_01" and shadow.leader==body)
assert(view.bShadowGroupRoot and not panel.bShadowGroupRoot and not shadow.bShadowGroupRoot)
assert(view.after==body and view.interval==0 and view.bUseAttachParentBound)
assert(view:IsMaterialSectionShown(4,0) and view:IsMaterialSectionShown(5,0))
assert(not view:IsMaterialSectionShown(2,0) and shadow:IsMaterialSectionShown(2,0))
for _, p in ipairs({view,shadow}) do
  assert(p:IsMaterialSectionShown(0,0) and not p:IsMaterialSectionShown(1,0) and p:IsMaterialSectionShown(3,0))
  assert(p.OverlayMaterial==body.OverlayMaterial and p.TriggerConditionalMask and p.ForcedLOD==1)
  assert(p.CustomPrimitiveDataInternal.Data[1]==0.75 and p.CustomPrimitiveDataInternal.Data[3]==1)
end
body.lod, body.ForcedLOD, body.ShadowGroupId = 1, 2, 55
body.SeqLightMatchTag = "CoatLight"
body.VLMLightingChannels = {bChannel0=true,bChannel1=true,bChannel2=false}
body.bRenderCustomDepth, body.bReceivesDecals = false, true
hair.ShadowGroupId, hair.CustomDepthStencilValue = 41, 96
body.sections[0][1]=true
body.OverlayMaterial, body.TriggerConditionalMask = nil, false
body.CustomPrimitiveDataInternal.Data = array({1})
step("Coat",1,8,0.3)
assert(not view.dead and shadow.ShadowGroupId==55 and view.ForcedLOD==2)
assert(view.ShadowGroupId==55 and not view.bRenderCustomDepth and view.bReceivesDecals)
assert(view.SeqLightMatchTag=="CoatLight")
assert(view.VLMLightingChannels.bChannel1 and not view.VLMLightingChannels.bChannel2)
assert(panel.ShadowGroupId==41 and panel.bRenderCustomDepth and panel.CustomDepthStencilValue==96)
assert(view:IsMaterialSectionShown(1,0) and not view:IsMaterialSectionShown(1,1))
assert(not view:IsMaterialSectionShown(2,1) and body:IsMaterialSectionShown(2,1))
assert(not view.OverlayMaterial and not view.TriggerConditionalMask)
assert(view.CustomPrimitiveDataInternal.Data[1]==1 and view.CustomPrimitiveDataInternal.Data[3]==0)
headShadows = false
step("Coat",1,8)
assert(shadow.ForcedLOD==2 and view.SeqLightMatchTag=="CoatLight")
local coatShadow
for _, p in ipairs(pawn.all) do
  if p.copy and p.bHiddenInGame and p.parent==hair then coatShadow=p end
end
for _, enabled in ipairs({false,true,false,true}) do
  headShadows = enabled
  step("Coat",1,8)
  checkWorld(coatShadow,body,41)
  checkWorld(shadow,body,55)
  checkView(view,55)
  checkView(panel,41)
  assert(shadow.leader==body and view.cut=="neck_01")
  for lod=0,1 do
    assert(not view:IsMaterialSectionShown(2,lod))
    for _, i in ipairs({2,6,7,8}) do
      assert(shadow:IsMaterialSectionShown(i,lod) and body:IsMaterialSectionShown(i,lod))
    end
    for _, i in ipairs({0,3}) do
      assert(coatShadow:IsMaterialSectionShown(i,lod) and not panel:IsMaterialSectionShown(i,lod))
    end
    for _, i in ipairs({1,2}) do
      assert(coatShadow:IsMaterialSectionShown(i,lod) and panel:IsMaterialSectionShown(i,lod))
    end
    for _, i in ipairs({0,3,4,5}) do assert(shadow:IsMaterialSectionShown(i,lod)) end
  end
end
-- If the game resets the component flags, replace the unsafe shadow copy.
shadow.bHiddenInGame = false
step("Coat",1,8,0.3)
assert(shadow.dead and not body.bHiddenInGame and not view.dead)
hair.Visibility = false
step("Coat",1,7,0.3)
assert(panel.dead and not view.dead)
body.interval=.1
body.VisibilityBasedAnimTickOption=2
step(nil,1,nil)
assert(body.interval==.1 and body.VisibilityBasedAnimTickOption==2 and body.bEnableUpdateRateOptimizations)
assert(alive==0 and #pc.HiddenPrimitiveComponents==0)
print("Lighting, optional shadows, clothing, focus, rider handoffs and child attachments passed")
for _, provider in ipairs({2,3,4}) do
  _SP.GraphicsSettingSystem = {_sessionLoadedFGMode=provider}
  step(0,8,0)
  assert(menuMode==provider and alive==0)
  step(0,10,0)
  assert(menuMode==0)
  step(0,2,0)
  assert(menuMode==0)
  step("Coat",8,0)
  assert(menuMode==provider and alive==0)
end
step(nil,1,nil)
local notify
function input:RegisterOnInputStateChanged(owner, callback)
  assert(owner == ticker and not notify)
  notify = callback
  return 42
end
function input:UnRegisterOnInputStateChanged(id)
  assert(id == 42 and notify)
  notify = nil
end
step(0, 1, 0)
request = -1
for i = 1, 120 do
  result = nil
  ticker.fn(ticker, 0.001)
  assert(result == nil)
end
state = 8
notify(ticker, 1, 8)
ticker.fn(ticker, 0.001)
assert(menuMode == 4)
-- A forced sample repairs a missed exit event.
step(0, 1, 0)
assert(menuMode == 0)
step(nil, 1, nil)
assert(not notify)
input.RegisterOnInputStateChanged = nil
step(0, 1, 0)
state, request = 8, -1
ticker.fn(ticker, 0.001)
assert(menuMode == 4)
step(nil, 1, nil)
print("Menu events, idle ticks, heartbeat, cleanup and polling fallback passed")
