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
    UISystem=8,HorseRace=9,DramaState=10,Focus=11,RadialMenu=12},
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
  return {Z=(fault=="scale" or (fault=="insetScale" and self.bSelfShadowOnly)) and 1 or 0.001}
end
function component:K2_DestroyComponent(actor)
  assert(self.copy and actor == self.actor and not self.dead)
  self.dead = true
  alive = alive - 1
end
function component:SetVisibility(value,propagate)
  assert(self.copy and not propagate)
  if value and self.CastShadow then
    assert(not self.bHiddenInGame and not self.bRenderInMainPass and not self.bRenderInDepthPass and not self.bRenderCustomDepth)
    assert(self.bCastDynamicShadow and self.bNeverCullShadow, "shadow flags missing on first show")
  end
  if value and self.class=="pose" then
    assert(self.cut=="neck_01" and self.frame==self.coatFrame, "unposed mesh submitted")
  end
  self.Visibility=value
end
for _, key in ipairs({"GenerateOverlapEvents","CollisionEnabled","CastShadow","VisibleInRayTracing",
    "HiddenInSceneCapture","HiddenInReflectionAndSkyLightCapture","ShadowGroupId","OverlayMaterial",
    "ForcedLOD","TriggerConditionalMask","DitherByCameraOption","CustomDepthStencilWriteMask",
    "CustomDepthStencilValue"}) do
  component["Set"..key] = function(self, value) assert(self.copy) self[key] = value end
end

for _, key in ipairs({"CastHiddenShadow","ExcludeFromLightAttachmentGroup","ShadowGroupRoot","CastInsetShadow","CastContactShadow",
    "AffectDynamicIndirectLighting","AffectIndirectLightingWhileHidden",
    "RenderInMainPass","RenderInDepthPass","RenderToonMainLight","ReceivesDecals","SingleSampleShadowFromStationaryLights","RenderCustomDepth"}) do
  component["Set"..key] = function(self, value)
    assert(self.copy)
    if fault=="depth" and key=="RenderInDepthPass" then return end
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
      bCastDynamicShadow=not copy,bNeverCullShadow=false,
      bCastContactShadow=not copy,bExcludeFromLightAttachmentGroup=false,
      bAffectDynamicIndirectLighting=not copy,bAffectIndirectLightingWhileHidden=false,bShadowGroupRoot=false,
      LightingChannels={bChannel0=copy==true,bChannel1=not copy,bChannel2=false},
      VLMLightingChannels={bChannel0=copy==true,bChannel1=false,bChannel2=not copy},
      bSingleSampleShadowFromStationaryLights=not copy,bReceivesDecals=copy==true,bRenderCustomDepth=not copy,
      CustomDepthStencilWriteMask=copy and 0 or 4,CustomDepthStencilValue=copy and 0 or 73,
      CustomPrimitiveDataInternal={Data=array({})}}, {__index=component})
    if copy and fault=="noSelfOnly" then p.bSelfShadowOnly=nil end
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
local headShadows, mounted, selfShadowsOff = true, nil, false
local menuMode
local function gameplay(feet, status, mode)
  menuMode = mode
  if feet then active, result = feet, status return end
  if request then return request, "Controller", selfShadowsOff and 0 or headShadows and 2 or 1, mounted and 1 or 0 end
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
assert(alive==11 and #hidden==6)
local torso
local copyGroup = 10000 + pawn.Mesh.ShadowGroupId
local viewGroup = copyGroup + 10000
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
      assert(p.cut=="neck_01" and not p.CastShadow and not p.bSelfShadowOnly and not p.VisibleInRayTracing)
      assert(p.ShadowGroupId==viewGroup and not p.bShadowGroupRoot and p.bCastInsetShadow)
      assert(p.SeqLightMatchTag=="HeroLight")
      assert(p.VLMLightingChannels.bChannel2 and not p.VLMLightingChannels.bChannel0)
      assert(p.bSingleSampleShadowFromStationaryLights and not p.bReceivesDecals)
      assert(p.bRenderCustomDepth and p.CustomDepthStencilWriteMask==4 and p.CustomDepthStencilValue==73)
    else
      assert(p.CastShadow and not p.bRenderInMainPass and not p.bRenderInDepthPass)
      assert(not p.bHiddenInGame and p.bCastHiddenShadow and not p.bExcludeFromLightAttachmentGroup)
      assert(p.ShadowGroupId==(p.bSelfShadowOnly and viewGroup or copyGroup))
      assert(p.bCastInsetShadow and p.bShadowGroupRoot==(p.parent==pawn.Mesh))
      assert(p.VisibleInRayTracing~=p.bSelfShadowOnly)
      assert(p.bAffectDynamicIndirectLighting==p.VisibleInRayTracing and p.bAffectIndirectLightingWhileHidden==p.VisibleInRayTracing)
      assert(not p.bRenderCustomDepth)
      assert(p.class=="static" or p.leader==p.parent)
    end
  end
end
for i=1,90 do
  assert(pawn.Mesh.VisibilityBasedAnimTickOption==0 and pawn.Mesh.interval==0 and not pawn.Mesh.bEnableUpdateRateOptimizations)
  pawn.Mesh.frame = i
  step("Hero",1,5)
  assert(torso.frame==i and torso.coatFrame==i and created==11)
end
local other = hero("Other")
-- Only the inset shadow changes. Every world caster stays complete.
local function checkView(view)
  assert(not view.CastShadow and not view.bSelfShadowOnly)
  assert(view.bCastInsetShadow and not view.VisibleInRayTracing)
  assert(view.ShadowGroupId==viewGroup and view.bRenderInMainPass and view.bRenderInDepthPass)
  assert(not view.bExcludeFromLightAttachmentGroup)
  assert(not view.bShadowGroupRoot)
end
-- A single "Surface" material covers both the coat and neck here.
-- Following the live skeleton would leave the uncut neck in the inset
-- and advance it independently when the leader finishes a later pose.
local function checkBodyInset(p, body)
  assert(p.parent.class=="pose" and p.parent.parent==body and p.ShadowGroupId==viewGroup and p.bShadowGroupRoot)
  assert(p.class=="pose" and p.cut=="neck_01" and not p.leader, "uncut neck in body shadow")
  assert(p.frame==body.frame and p.coatFrame==body.frame, "stale clothing shadow")
  assert(p.interval==0 and p.bUseAttachParentBound and p.after==(body.LeaderPoseComponent or body))
end
local function checkCaster(p, body, group)
  assert(p.Visibility and p.CastShadow and not p.bHiddenInGame and p.bCastHiddenShadow)
  assert(not p.bRenderInMainPass and not p.bRenderInDepthPass and not p.bRenderCustomDepth)
  assert(p.bCastDynamicShadow and p.bNeverCullShadow)
  if p.ShadowGroupId==viewGroup then
    assert(p.bSelfShadowOnly and p.bCastInsetShadow and not p.VisibleInRayTracing and not selfShadowsOff)
    if headShadows then
      assert(p.class=="static" or p.leader==(p.parent.LeaderPoseComponent or p.parent))
    else
      checkBodyInset(p,body)
    end
  else
    assert(not p.bSelfShadowOnly and p.VisibleInRayTracing and p.bAffectIndirectLightingWhileHidden and p.ShadowGroupId==group)
  end
  assert(p.bShadowGroupRoot==(p.parent==body or p.class=="pose"))
end
local face, hair = pawn.avatar.Face, pawn.avatar.Hair
hair.ForcedLOD = 2
local function checkShadowMode()
  checkView(torso)
  assert(not pawn.Mesh.bSelfShadowOnly and pawn.Mesh.CastShadow)
  assert(torso.bUseAttachParentBound and not torso.dead)
  local count = 0
  for _, p in ipairs(pawn.all) do
    if p.copy and not p.dead and not p.bRenderInMainPass then
      count = count+1
      checkCaster(p,pawn.Mesh,copyGroup)
      if p.parent==pawn.Mesh or p.class=="pose" then
        assert(p.CastShadow~=torso.VisibleInRayTracing)
        if p.class~="pose" then assert(p.leader==pawn.Mesh)
        else assert(p.frame==torso.frame and p.coatFrame==torso.coatFrame) end
        assert(torso.cut=="neck_01" and torso.coatFrame==pawn.Mesh.frame)
      end
      assert(p.bCastInsetShadow and p.bCastContactShadow and (p.class=="pose" or p.parent.CastShadow))
      assert(not p.bExcludeFromLightAttachmentGroup)
      if p.class~="static" then assert(p:GetForcedLOD()==(p.parent==hair and 2 or 0)) end
    end
  end
  assert(count==(headShadows and 10 or 6) and alive==count+1 and face:GetForcedLOD()==0 and hair:GetForcedLOD()==2)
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
  checkView(torso)
  for _,p in ipairs(pawn.all) do
    if p.copy and not p.dead and not p.bRenderInMainPass then checkCaster(p,pawn.Mesh,copyGroup) end
  end
end
for _,p in ipairs(pawn.all) do if not p.copy and p~=pawn.cap then p.ShadowGroupId=26 end end
-- An explicit exclusion or a separate shadow group stays authoritative.
local hatShadow, hairShadow
for _, p in ipairs(pawn.all) do
  if p.copy and p.parent==pawn.cap and not p.bSelfShadowOnly then hatShadow=p end
  if p.copy and p.parent==hair and not p.bSelfShadowOnly then hairShadow=p end
end
pawn.cap.bExcludeFromLightAttachmentGroup, hair.ShadowGroupId = true, 72
step("Hero",1,5,0.3)
assert(hatShadow.bExcludeFromLightAttachmentGroup and hatShadow.ShadowGroupId==0 and not hatShadow.bCastInsetShadow)
assert(hairShadow.ShadowGroupId==72 and not hairShadow.bCastInsetShadow)
pawn.cap.bExcludeFromLightAttachmentGroup, hair.ShadowGroupId = false, 26
step("Hero",1,5,0.3)
checkShadowMode()
-- The visible torso never casts, even if it lacks the self-only flag.
-- Each active inset has its own root independent of the world group.
torso.bSelfShadowOnly = nil
for _, enabled in ipairs({true,false,true}) do
  headShadows = enabled
  step("Hero",1,5,0.3)
  checkShadowMode()
  local roots = 0
  for _,p in ipairs(pawn.all) do
    if p.copy and not p.dead and p.ShadowGroupId==torso.ShadowGroupId and p.bShadowGroupRoot then
      assert(p.CastShadow and p.bSelfShadowOnly and p.bCastInsetShadow)
      assert(not p.bHiddenInGame and (enabled and p.leader==pawn.Mesh or not enabled and p.class=="pose"))
      roots = roots+1
    end
  end
  assert(roots==1 and torso.bSelfShadowOnly==nil)
end
torso.bSelfShadowOnly = false
step("Hero",1,5,0.3)
checkShadowMode()
-- Exercise Full -> Off and Full -> Body without leaving first person.
-- The same five untrimmed meshes must cast onto the ground throughout.
local worldParts = {}
for _,mode in ipairs({0,2,0,1,2,1,2,0,2}) do
  selfShadowsOff, headShadows = mode==0, mode==2
  step("Hero",1,5)
  checkView(torso)
  local world, inset = {}, {}
  for _,p in ipairs(pawn.all) do
    if p.copy and not p.dead and p.CastShadow then
      checkCaster(p,pawn.Mesh,copyGroup)
      local group = p.bSelfShadowOnly and inset or world
      local source = p.class=="pose" and p.parent.parent or p.parent
      assert(not group[source])
      group[source] = p
    end
  end
  for _,source in ipairs({pawn.Mesh,face,hair,pawn.cap,pawn.avatar.SpecialGlasses}) do
    local part = assert(world[source], "missing ground caster for "..source.name)
    assert(part.asset==source.asset and not part.cut and part.ShadowGroupId==copyGroup)
    assert(part.bShadowGroupRoot==(source==pawn.Mesh))
    worldParts[source] = worldParts[source] or part
    assert(worldParts[source]==part, "ground caster replaced on a live mode change")
    if headShadows then
      assert(inset[source].asset==source.asset and not inset[source].cut)
    else
      assert((inset[source]~=nil)==(mode==1 and source==pawn.Mesh))
    end
  end
end
-- A body using ordinary shadow maps must not move to inset-only casting.
pawn.Mesh.bCastInsetShadow = false
hatShadow.bCastDynamicShadow, hairShadow.bNeverCullShadow = false, false
for _, mode in ipairs({2,1,0,2}) do
  selfShadowsOff, headShadows = mode==0, mode==2
  step("Hero",1,5,0.3)
  assert(not torso.CastShadow and not torso.bNeverCullShadow)
  assert(torso.bCastInsetShadow and torso.ShadowGroupId==viewGroup)
  local world, filtered = 0, 0
  for _, p in ipairs(pawn.all) do
    if p.copy and not p.dead and not p.bRenderInMainPass then
      checkCaster(p,pawn.Mesh,copyGroup)
      if p.ShadowGroupId==copyGroup then
        assert(not p.bCastInsetShadow, "forced inset on the world shadow")
        world=world+1
      else
        assert(p.ShadowGroupId==viewGroup and p.bCastInsetShadow)
        filtered=filtered+1
      end
    end
  end
  assert(world==5 and filtered==(mode==2 and 5 or mode==1 and 1 or 0))
  assert(not pawn.Mesh.bCastInsetShadow and not pawn.Mesh.bNeverCullShadow)
end
pawn.Mesh.bCastInsetShadow = true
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
-- Holding the function wheel outlasts the short possession handoff.
-- It owns input, but the same first-person body should keep animating.
local beforeWheel = created
hidden:Remove(2)
for i=1,120 do
  pawn.Mesh.frame = i
  step("Hero",UE.ESPInputStateGroup.RadialMenu,5)
  assert(active==0 and menuMode==0 and created==beforeWheel and torso.frame==i)
  checkShadowMode()
end
step("Hero",1,5)
assert(created==beforeWheel)
hidden:Add(other.Mesh)
pawn.avatar.Face.Visibility = false
step("Hero",2,4,0.3)
assert(alive==9 and not torso.dead)
for i=1,10 do
  pawn.Mesh.frame=90+i
  pawn.avatar.Face.Visibility=i%2==1
  step("Hero",2,4+i%2,0.3)
  assert(torso.frame==90+i and not torso.dead and alive==9+2*(i%2))
end
step("Hero",8,0)
assert(#hidden==2 and hidden[1]==pawn.weapon and hidden[2]==other.Mesh and alive==0)
assert(torso.dead and pawn.Mesh.interval==.05 and pawn.Mesh.bEnableUpdateRateOptimizations and pawn.Mesh.VisibilityBasedAnimTickOption==3)
rider, pawn = pawn, hero("Horse")
step("Hero",5,4)
assert(alive==9 and #hidden==6)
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
assert(alive==9 and created==before and #horse.all==horseParts)
step(nil,1,nil)
for _, enabled in ipairs({false,true}) do
  headShadows = enabled
  parent = other
  step("Hero",5,-8)
  assert(alive==0 and #hidden==2)
  parent = horse
  step("Hero",5,4,0.09)
  assert(alive==(enabled and 9 or 6) and #hidden==6)
  parent = other
  hidden:Remove(3)
  step("Hero",7,4)
  assert(#hidden==6)
  parent = horse
  step("Hero",5,4)
  for i=3,#hidden do assert(hidden[i]:GetOwner()==heroRider) end
  for _, p in ipairs(heroRider.all) do
    if p.copy and not p.dead and not p.bRenderInMainPass then
      checkCaster(p,heroRider.Mesh,copyGroup)
      if p.parent==heroRider.Mesh and p.ShadowGroupId==copyGroup then assert(p.leader==heroRider.Mesh) end
    elseif p.copy and not p.dead and p.parent==heroRider.Mesh then
      checkView(p)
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
assert(#hidden==2 and alive==11)
local function checkModularShadow()
  local roots, casters = 0, 0
  for _, p in ipairs(pawn.all) do
    if p.copy and p.Visibility and not p.dead then
      if not p.bRenderInMainPass then
        checkCaster(p,pawn.Mesh,copyGroup)
        if p.parent==pawn.Mesh and p.ShadowGroupId==copyGroup then
          assert(p.leader==pawn.Mesh.LeaderPoseComponent and p.bCastInsetShadow==p.leader.bCastInsetShadow)
        end
        casters = casters+1
      else
        checkView(p)
        assert(p.parent==pawn.Mesh and p.class=="pose" and p.cut=="neck_01")
        roots = roots+1
      end
    end
  end
  assert(roots==1 and casters==(headShadows and 10 or 6) and not pawn.Mesh.bShadowGroupRoot and pawn.Mesh.ShadowGroupId==0)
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
for reason, code in pairs({spawn=-3,shadow=-5,pose=-4,scale=-4,depth=-5}) do
  fault=reason
  step("Next",1,code)
  assert(alive==0 and #pc.HiddenPrimitiveComponents==0)
  assert(pawn.Mesh.LeaderPoseComponent.interval==.05 and pawn.Mesh.LeaderPoseComponent.bEnableUpdateRateOptimizations)
  fault=nil
  step(nil,1,nil)
end
-- Unsupported self-only flags cannot turn the headless mesh into a
-- second world caster. Reusing the set after parking must stay safe.
headShadows, fault = false, "noSelfOnly"
for i=1,2 do
  step("Next",1,5)
  local ground, inactive = 0, 0
  for _,p in ipairs(pawn.all) do
    if p.copy and not p.dead and not p.bRenderInMainPass then
      if p.ShadowGroupId==viewGroup then
        assert(not p.CastShadow and not p.VisibleInRayTracing)
        inactive=inactive+1
      else
        assert(p.CastShadow and not p.cut)
        ground=ground+1
      end
    end
  end
  assert(ground==5 and inactive==1)
  step(0,1,0)
end
step(nil,1,nil)
headShadows, fault = true, nil
step("Next",1,5)
fault="pose"
step("Next",1,-4)
assert(alive==0 and #pc.HiddenPrimitiveComponents==0)
fault=nil
step("Next",1,5,1.1)
step(nil,1,nil)
assert(alive==0 and #pc.HiddenPrimitiveComponents==0)
-- A failed inset setup during a live switch must undo the view exclusions
-- and clean up both shadow groups before the next attempt.
step("Next",1,5)
headShadows, fault = false, "insetScale"
step("Next",1,-4)
assert(alive==0 and #pc.HiddenPrimitiveComponents==0)
headShadows, fault = true, nil
step("Next",1,5)
checkModularShadow()
step(nil,1,nil)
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
  if p.copy and not p.dead and not p.bRenderInMainPass then
    checkCaster(p,pawn.Mesh,copyGroup)
    if p.ShadowGroupId==copyGroup then assert(p.class=="static" or p.leader==p.parent) end
  elseif p.copy then loginView=p end
end
checkView(loginView)
assert(alive==7 and loginView.cut=="neck_01" and #pc.HiddenPrimitiveComponents==5)
step("Login",1,5,0.3)
headShadows = true
step("Login",1,5)
checkView(loginView)
assert(alive==11 and not loginView.dead)
step(nil,1,nil)
assert(alive==0 and #pc.HiddenPrimitiveComponents==0)
-- A camera gap holds the local head exclusion briefly. Explicit switches
-- restore the native meshes and reuse the whole set on rapid re-entry.
step("Login",1,5)
local warm=created
step(1,5,5,0.016)
step("Login",5,5)
assert(#pc.HiddenPrimitiveComponents==5 and created==warm)
pc.HiddenPrimitiveComponents:Remove(1)
step("Login",5,5)
assert(#pc.HiddenPrimitiveComponents==5)
for i=1,16 do
  step(0,1,0)
  assert(#pc.HiddenPrimitiveComponents==0 and pawn.Mesh.interval==.05)
  for _,p in ipairs(pawn.all) do
    if p.copy and not p.dead then assert(not p.Visibility and not p.CastShadow) end
  end
  step("Login",1,5)
  assert(created==warm and #pc.HiddenPrimitiveComponents==5)
end
step(0,1,0)
step(0,1,0,3.1)
assert(alive==0)
step("Login",1,5)
step(1,1,0,0.21)
assert(alive==0 and #pc.HiddenPrimitiveComponents==0)
step(nil,1,nil)
-- Rapid FPV/TPV cycling must never give a temporary root the native ID.
for i=1,12 do
  headShadows = i%2==0
  step("Login",1,5)
  local root
  for _,p in ipairs(pawn.all) do
    if p.copy and not p.dead and p.bShadowGroupRoot and not p.bRenderInMainPass and p.ShadowGroupId==copyGroup then
      assert(not root and p.parent==pawn.Mesh and not p.bHiddenInGame and not p.bSelfShadowOnly)
      assert(p.ShadowGroupId~=pawn.Mesh.ShadowGroupId)
      root=p
    end
  end
  headShadows = not headShadows
  step("Login",1,5)
  assert(root and root.bShadowGroupRoot and not root.dead and root.CastShadow)
  step(nil,1,nil)
  assert(root.dead and alive==0 and #pc.HiddenPrimitiveComponents==0)
  assert(pawn.Mesh.bShadowGroupRoot and pawn.Mesh.CastShadow and pawn.Mesh.ShadowGroupId==26)
end
headShadows = true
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
  if p.copy and p.parent==hair and p.bRenderInMainPass then panel=p end
  if p.copy and p.parent==body and not p.bSelfShadowOnly then
    if not p.bRenderInMainPass then shadow=p else view=p end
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
assert(not view.bShadowGroupRoot and not panel.bShadowGroupRoot and shadow.bShadowGroupRoot)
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
hair.CastShadow, hair.bCastContactShadow = false, false
body.sections[0][1]=true
body.OverlayMaterial, body.TriggerConditionalMask = nil, false
body.CustomPrimitiveDataInternal.Data = array({1})
step("Coat",1,8,0.3)
assert(not view.dead and shadow.ShadowGroupId==copyGroup and view.ForcedLOD==2)
assert(view.ShadowGroupId==viewGroup and not view.bRenderCustomDepth and view.bReceivesDecals)
assert(view.SeqLightMatchTag=="CoatLight")
assert(view.VLMLightingChannels.bChannel1 and not view.VLMLightingChannels.bChannel2)
assert(panel.ShadowGroupId==viewGroup and panel.bRenderCustomDepth and panel.CustomDepthStencilValue==96)
assert(view:IsMaterialSectionShown(1,0) and not view:IsMaterialSectionShown(1,1))
assert(not view:IsMaterialSectionShown(2,1) and body:IsMaterialSectionShown(2,1))
assert(not view.OverlayMaterial and not view.TriggerConditionalMask)
assert(view.CustomPrimitiveDataInternal.Data[1]==1 and view.CustomPrimitiveDataInternal.Data[3]==0)
headShadows = false
step("Coat",1,8)
assert(shadow.ForcedLOD==2 and view.SeqLightMatchTag=="CoatLight")
local coatShadow
for _, p in ipairs(pawn.all) do
  if p.copy and not p.bRenderInMainPass and p.parent==hair and p.ShadowGroupId==41 then coatShadow=p end
end
for _, enabled in ipairs({false,true,false,true}) do
  headShadows = enabled
  step("Coat",1,8)
  checkCaster(coatShadow,body,41)
  checkCaster(shadow,body,copyGroup)
  checkView(view)
  checkView(panel)
  assert(view.ShadowGroupId==panel.ShadowGroupId and panel.bCastContactShadow==body.bCastContactShadow)
  assert(not hair.CastShadow and not hair.bCastContactShadow)
  if not enabled then
    assert(view.ShadowGroupId~=shadow.ShadowGroupId)
    assert(not view.bShadowGroupRoot and not panel.bShadowGroupRoot and shadow.bShadowGroupRoot)
    local found = 0
    for _,p in ipairs(pawn.all) do
      if not p.dead and not p.bRenderInMainPass and p.ShadowGroupId==viewGroup then
        assert(p.CastShadow and p.bCastHiddenShadow)
        if p.class=="pose" then
          checkBodyInset(p,body)
        else
          assert(p.leader==panel.leader and p.bUseAttachParentBound==panel.bUseAttachParentBound)
        end
        assert(p.bSelfShadowOnly and not p.VisibleInRayTracing and not p.bAffectIndirectLightingWhileHidden)
        assert(p.bCastContactShadow==p.parent.bCastContactShadow)
        found=found+1
        for lod=0,1 do
          if p.class=="pose" then
            assert(p.bShadowGroupRoot)
            for _,i in ipairs({2,6,7,8}) do assert(not p:IsMaterialSectionShown(i,lod)) end
            for _,i in ipairs({0,3,4,5}) do assert(p:IsMaterialSectionShown(i,lod)) end
          else
            assert(p.parent==hair and not p.bShadowGroupRoot)
            for i=0,3 do assert(p:IsMaterialSectionShown(i,lod)==panel:IsMaterialSectionShown(i,lod)) end
          end
        end
      end
    end
    assert(found==2)
  end
  assert(view.bRenderToonMainLight==body.bRenderToonMainLight and view.SeqLightMatchTag==body.SeqLightMatchTag)
  assert(view:GetMaterial(0)==body:GetMaterial(0) and view.bCastContactShadow==body.bCastContactShadow)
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
-- Off removes the filtered casters without changing the visible meshes'
-- lighting, materials or group membership from Body and clothing.
for _,mode in ipairs({0,1,0,2,1,2,0,2}) do
  selfShadowsOff, headShadows = mode==0, mode==2
  step("Coat",1,8)
  checkCaster(shadow,body,copyGroup)
  checkCaster(coatShadow,body,41)
  local insets = 0
  for _,p in ipairs(pawn.all) do
    if not p.dead and not p.bRenderInMainPass and p.ShadowGroupId==viewGroup then
      assert(p.bSelfShadowOnly and not p.VisibleInRayTracing and not p.bAffectIndirectLightingWhileHidden)
      assert(p.bCastContactShadow==p.parent.bCastContactShadow and p.bCastHiddenShadow and p.CastShadow)
      insets=insets+1
    end
  end
  assert(insets==(mode==2 and 8 or mode==1 and 2 or 0))
  for _,receiver in ipairs({view,panel}) do
    checkView(receiver)
    assert(receiver.bCastContactShadow==body.bCastContactShadow)
    local source = receiver.parent
    assert(receiver:GetMaterial(0)==source:GetMaterial(0) and receiver.OverlayMaterial==source.OverlayMaterial)
    assert(receiver.bRenderToonMainLight==source.bRenderToonMainLight and receiver.SeqLightMatchTag==source.SeqLightMatchTag)
    for _,channel in ipairs({"bChannel0","bChannel1","bChannel2"}) do
      assert(receiver.LightingChannels[channel]==source.LightingChannels[channel])
      assert(receiver.VLMLightingChannels[channel]==source.VLMLightingChannels[channel])
    end
  end
end
-- Exercise both fast ticks and discovery ticks. The animated coat root
-- must be restored on both copies, including the first frame after a switch.
headShadows=false
local inset
for i=1,75 do
  body.frame=i
  step("Coat",1,8,1/60)
  for _,p in ipairs(pawn.all) do
    if not p.dead and not p.bRenderInMainPass and p.ShadowGroupId==viewGroup and p.class=="pose" then
      assert(not inset or inset==p)
      inset=p
    end
  end
  checkBodyInset(inset,body)
  assert(inset.frame==view.frame and inset.coatFrame==view.coatFrame and inset.ForcedLOD==view.ForcedLOD)
  assert(shadow.leader==body and not shadow.cut)
  body.frame=i+1
  assert(inset.frame==i and view.frame==i)
end
-- Native casting can be disabled while the game uses a separate caster.
body.CastShadow = false
headShadows = false
step("Coat",1,8)
checkView(view)
checkView(panel)
assert(not body.CastShadow and shadow.CastShadow)
body.CastShadow, headShadows = true, true
step("Coat",1,8)
-- If the game resets the component flags, replace the unsafe shadow copy.
shadow.bRenderInMainPass = true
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
