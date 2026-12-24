-- SPDX-License-Identifier: MIT
-- The player camera proxy is also used during non-gameplay sequences.
local gameplay = ...
local ticker = _SP and _SP.LuaCoreTicker
if not ticker or not ticker.FastTickProxy or type(gameplay) ~= "function" then return 0 end
if rawget(ticker, "__silverPalaceGameplay") == ticker.FastTickProxy then return 1 end

local current, retry, failure, shadowMode = nil, 0, 0, 2
local BODY, FULL = 1, 2
local VIEW, WORLD, INSET = "view", "world", "inset"

local function valid(obj)
  return obj ~= nil and UE.UKismetSystemLibrary.IsValid(obj)
end

local function find(list, item)
  for i = list:Length(), 1, -1 do
    if list:Get(i) == item then return i end
  end
end

-- Hidden by this controller, the leader can otherwise skip bone refreshes
-- even though its pose is the one the player is looking through.
local function fullRate(mesh, saved)
  local mode = UE.EVisibilityBasedAnimTickOption
  local always = mode and mode.AlwaysTickPoseAndRefreshBones
  if always and mesh.VisibilityBasedAnimTickOption ~= nil and mesh.VisibilityBasedAnimTickOption ~= always then
    saved.visibility = mesh.VisibilityBasedAnimTickOption
    mesh.VisibilityBasedAnimTickOption = always
  end
  if mesh.bEnableUpdateRateOptimizations then
    saved.optimized = true
    mesh.bEnableUpdateRateOptimizations = false
  end
  local interval = mesh:GetComponentTickInterval()
  if interval > 0 then
    saved.interval = interval
    mesh:SetComponentTickIntervalAndCooldown(0)
  end
end

local function restoreRate(s)
  local mesh, saved = s.source, s.timing
  if not saved or not valid(mesh) or mesh:GetOwner() ~= s.actor then return end
  if saved.visibility ~= nil and mesh.VisibilityBasedAnimTickOption == UE.EVisibilityBasedAnimTickOption.AlwaysTickPoseAndRefreshBones then
    mesh.VisibilityBasedAnimTickOption = saved.visibility
  end
  if saved.optimized and mesh.bEnableUpdateRateOptimizations == false then mesh.bEnableUpdateRateOptimizations = true end
  if saved.interval and mesh:GetComponentTickInterval() == 0 then mesh:SetComponentTickIntervalAndCooldown(saved.interval) end
  s.timing = nil
end

-- Undo only exclusions we added. Other systems can edit the same list
-- between ticks. Always find the component again instead of saving indices.
local function include(s, hidden, part)
  if not s.excluded[part] then return end
  if valid(part) then
    local index = find(hidden, part)
    if index then hidden:Remove(index) end
  end
  s.excluded[part] = nil
end

local function restore(s)
  if valid(s.controller) then
    local hidden = s.controller.HiddenPrimitiveComponents
    for part in pairs(s.excluded) do include(s, hidden, part) end
  end
end

local function destroy(s, part)
  if not valid(part) then return end
  if part:GetOwner() ~= s.actor then return end
  part:SetVisibility(false, false)
  part:K2_DestroyComponent(s.actor)
end

local function release()
  local s = current
  if not s then return true end
  s.releasing = true
  local ok = pcall(restore, s)
  if not pcall(restoreRate, s) then ok = false end
  for i = #s.copies, 1, -1 do
    if pcall(destroy, s, s.copies[i]) then table.remove(s.copies, i) else ok = false end
  end
  if ok then current = nil end
  return ok
end

local function mountedRider(horse, name)
  if not valid(horse) then return end
  -- The camera can resolve the rider via its owner while both pawn
  -- lookups return the horse. Follow only direct attachments to that mount.
  local function matches(actor)
    return valid(actor) and actor:GetName() == name and actor:GetAttachParentActor() == horse
  end
  if current and matches(current.actor) then return current.actor end
  local attached = UE.TArray(UE.AActor)
  horse:GetAttachedActors(attached, true, false)
  for i = 1, attached:Length() do
    local actor = attached:Get(i)
    if matches(actor) then return actor end
  end
end

local function localPlayer(name, controllerName, riding)
  local world = _SP.GetWorld()
  local pc = UE.UGameplayStatics.GetPlayerController(world, 0)
  assert(valid(pc) and pc:GetName() == controllerName)
  local actor = UE.UGameplayStatics.GetPlayerCharacter(world, 0)
  if not valid(actor) or actor:GetName() ~= name then
    -- The possessed pawn on horseback is not necessarily the rider.
    if riding then failure = -8 end
    local systems = UE.USPGameSystemManager.Get(_SP.OwningGameInstance)
    local role = systems:GetGameSystem(UE.USPRoleManagerSystem.StaticClass())
    actor = role:Ca_GetCurrentCharacter()
    if riding and (not valid(actor) or actor:GetName() ~= name) then
      local horse = role:GetHorseActor()
      if not valid(horse) then horse = UE.UGameplayStatics.GetPlayerPawn(world, 0) end
      actor = mountedRider(horse, name)
    end
  end
  assert(valid(actor) and actor:GetName() == name)
  return actor, pc
end

-- Match complete equipment tokens. "Surface" can be part of a garment.
local headTokens = {
  head=true, hair=true, face=true, helmet=true, mask=true, glasses=true, hat=true,
  earring=true, earrings=true, eyebrow=true, eyelash=true, beard=true, veil=true,
  crown=true, tiara=true, headdress=true, headwear=true, hairpin=true, goggles=true,
  monocle=true, eyepatch=true, hairworld=true, hairfight=true, hairincombat=true
}
local neckTokens = {neck=true}
local garmentTokens = {
  cape=true, cloak=true, coat=true, coattail=true, coattails=true, mantle=true,
  jacket=true, dress=true, skirt=true, garment=true, clothing=true, outfit=true, tunic=true
}
local function matches(name, tokens)
  for token in tostring(name):gsub("(%l)(%u)", "%1 %2"):lower():gmatch("%a+") do
    if tokens[token] then return true end
  end
  return false
end
local function headPart(name)
  return matches(name, headTokens) and not matches(name, garmentTokens)
end

-- Body materials can be shared by clothing and head pieces. Only a
-- dedicated accessory slot can be hidden independently of the neck pose.
local accessorySlots = {hat=true, helmet=true, tiara=true, glasses=true, goggles=true,
  monocle=true, earrings=true, earring=true, hairpin=true, eyepatch=true}

-- Socket aliases need not contain the name of the bone they follow.
local function attachedToHead(part, body, parts)
  local node = part
  for depth = 1, 12 do
    if not valid(node) or node == body then break end
    local socket = node:GetAttachSocketName()
    node = node:GetAttachParent()
    if not valid(node) then break end
    if socket and socket ~= "None" and (node == body or node:IsA(UE.USkeletalMeshComponent.StaticClass())) then
      local bone = node:GetSocketBoneName(socket)
      if not bone or bone == "None" then bone = socket end
      if node:GetBoneIndex(bone) >= 0 then
        if bone == "head" or node:BoneIsChildOf(bone, "head") then return true end
        -- A collar or cape can attach to the neck without being headgear.
        if bone == "neck_01" then return nil end
        -- A hand socket on a complete secondary skeleton takes priority
        -- over a more distant attachment higher up the chain.
        if node == body or node:GetBoneIndex("head") >= 0 then return false end
      elseif headPart(socket) then
        return true
      end
    end
    if node ~= body and parts[node] then return true end
  end
  return nil
end

local function partNames(avatar)
  local names = avatar:GetAllAvatarPartName()
  return names, names:Length()
end

local function visible(part)
  return valid(part) and part:IsVisible() and not part.bHiddenInGame
    and not part.bVisibleInSceneCaptureOnly
end

-- Discover the equipped parts, then follow attachments (including static
-- hats and glasses) that are not in the avatar's named skeletal part map.
local function collect(actor, hidden)
  local avatar = actor:GetComponentByClass(UE.USPPawnAvatarComponent.StaticClass())
  assert(valid(avatar))
  local body = avatar:GetSkeletalMeshPartComponent("MainBody")
  if not valid(body) then body = actor.Mesh end
  assert(visible(body) and body:GetOwner() == actor and body:IsA(UE.USkeletalMeshComponent.StaticClass()))
  local parts = {}
  local function add(part, static, owner)
    if not visible(part) or part:GetOwner() ~= (owner or actor) or parts[part] then return end
    if find(hidden, part) and not (current and current.excluded[part]) then return end
    local asset
    if static then asset = part.StaticMesh else asset = part:GetSkinnedAsset() end
    if valid(asset) then parts[part] = {asset=asset, static=static} end
  end
  add(body, false)
  assert(parts[body])
  local equipment, garments = {}, {}
  local ok, names, count = pcall(partNames, avatar)
  local function named(name)
    local part = avatar:GetSkeletalMeshPartComponent(name)
    if not valid(part) or part == body then return end
    if matches(name, garmentTokens) then garments[part] = true end
    equipment[part] = equipment[part] or headPart(name)
  end
  if ok and count > 0 then
    for i = 1, count do named(names:Get(i)) end
  else
    for _, key in ipairs({"Face","Head","Hair","Hat","Hair2","HairWorld","HairFight","HairInCombat"}) do named(key) end
  end
  for part, head in pairs(equipment) do
    if head and not garments[part] and attachedToHead(part, body, parts) ~= false then add(part, false) end
  end
  local function inspect(owner)
    local attached = owner:K2_GetComponentsByClass(UE.UMeshComponent.StaticClass())
    for i = 1, attached:Length() do
      local part = attached:Get(i)
      if not parts[part] and not garments[part] and not (current and current.created[part]) and visible(part) then
        local static = part:IsA(UE.UStaticMeshComponent.StaticClass())
        if static or part:IsA(UE.USkeletalMeshComponent.StaticClass()) then
          local asset
          if static then asset = part.StaticMesh else asset = part:GetSkinnedAsset() end
          local head = attachedToHead(part, body, parts)
          -- Even a garment parented to a hair component can be a separate
          -- mesh. Keep its original renderer and secondary motion intact.
          if valid(asset) and head ~= false then
            local label, model = part:GetName(), asset:GetName()
            if not matches(model, garmentTokens) and not matches(label, garmentTokens)
                and (head or (owner == actor and equipment[part] == nil
                  and (matches(label, headTokens) or matches(model, headTokens)))) then
              add(part, static, owner)
            end
          end
        end
      end
    end
  end
  inspect(actor)
  -- A child actor may own the actual mesh under a socket. Never walk
  -- arbitrary nearby actors or a separately possessed mount.
  local children = actor:K2_GetComponentsByClass(UE.UChildActorComponent.StaticClass())
  for i = 1, children:Length() do
    local child = children:Get(i).ChildActor
    if valid(child) and child:GetParentActor() == actor then inspect(child) end
  end
  return body, parts, avatar
end

-- A new component never participates in collision, gameplay or captures.
-- Keep it invisible until every part is ready to switch in the same tick.
local function spawn(s, class, source, role, parent)
  local part = s.actor:AddComponentByClass(class.StaticClass(), true, UE.FTransform(), false)
  assert(valid(part) and part:GetOwner() == s.actor)
  s.copies[#s.copies+1] = part
  s.created[part] = {defaultGroup=part.ShadowGroupId, role=role}
  part:SetVisibility(false, false)
  part:SetGenerateOverlapEvents(false)
  part:SetCollisionEnabled(UE.ECollisionEnabled.NoCollision)
  -- A camera inside the outfit must not fade the outside of its own
  -- view mesh. This only touches components created for first person.
  local dither = UE.EDitherByCameraOption
  if dither and dither.ForceOff then part:SetDitherByCameraOption(dither.ForceOff) end
  part:SetCastShadow(role == WORLD)
  part:SetVisibleInRayTracing(role == WORLD)
  if role == WORLD then
    if source.bAffectDynamicIndirectLighting ~= false then
      part:SetAffectDynamicIndirectLighting(true)
      part:SetAffectIndirectLightingWhileHidden(true)
    end
  else
    if role == INSET then part:SetAffectDynamicIndirectLighting(false) end
    part:SetHiddenInSceneCapture(true)
    part:SetHiddenInReflectionAndSkyLightCapture(true)
  end
  local snap = UE.EAttachmentRule.SnapToTarget
  assert(part:K2_AttachToComponent(parent or source, "None", snap, snap, snap, false))
  return part
end

-- The character renderer also reads per-component values. Sharing the
-- dynamic material alone leaves conditional outfit layers at their defaults.
local function primitiveData(copy, source)
  local function values(mesh)
    local data = mesh.CustomPrimitiveDataInternal or mesh.CustomPrimitiveData
    return data and data.Data
  end
  local from, to = values(source), values(copy)
  if not from then return end
  local n, old = from:Length(), to and to:Length() or 0
  for i = 1, math.max(n, old) do
    local value = i <= n and from:Get(i) or 0
    if i > old or to:Get(i) ~= value then copy:SetCustomPrimitiveDataFloat(i-1, value) end
  end
end

local function channelsDiffer(src, dst)
  return src and dst and (src.bChannel0 ~= dst.bChannel0 or src.bChannel1 ~= dst.bChannel1
      or src.bChannel2 ~= dst.bChannel2)
end

-- Keep the complete silhouette in the lighting scene even when the
-- player is looking through the head. Suppress color and depth writes
-- without depending on directional lights drawing hidden primitives.
local function shadowOnly(copy)
  return not copy.bHiddenInGame and copy.bRenderInMainPass == false
      and copy.bRenderInDepthPass == false and not copy.bRenderCustomDepth
end

local function appearance(copy, source, static, garment)
  local role = current.created[copy].role
  local torso = role == VIEW
  local count = source:GetNumMaterials()
  for i = 0, count - 1 do
    local material = source:GetMaterial(i)
    if copy:GetMaterial(i) ~= material and (material == nil or valid(material)) then copy:SetMaterial(i, material) end
  end
  local overlay = source:GetOverlayMaterial()
  if copy:GetOverlayMaterial() ~= overlay then copy:SetOverlayMaterial(overlay) end
  local mask = source:GetTriggerConditionalMask()
  if copy:GetTriggerConditionalMask() ~= mask then copy:SetTriggerConditionalMask(mask) end
  -- Some builds expose only the default custom data, or no float array.
  pcall(primitiveData, copy, source)
  if copy.bRenderToonMainLight ~= source.bRenderToonMainLight then
    copy:SetRenderToonMainLight(source.bRenderToonMainLight)
  end
  local src = source.LightingChannels
  if channelsDiffer(src, copy.LightingChannels) then
    copy:SetLightingChannels(src.bChannel0, src.bChannel1, src.bChannel2)
  end
  -- The complete body always leads the world group. Moving the visible
  -- torso into it can lose the entire group until first person restarts.
  local body = current.body
  local worldRoot = body.ShadowGroupId == current.created[current.pose].defaultGroup and current.source or body
  local bodyGroup = worldRoot.ShadowGroupId
  local group = source.ShadowGroupId
  local inset = source.bCastInsetShadow
  local excluded = source.bExcludeFromLightAttachmentGroup == true
  local root = source.bShadowGroupRoot == true
  if role ~= WORLD then
    group, excluded, inset = current.viewGroup, false, true
    root = role == INSET and source == body
  else
    if source == body or (not excluded and not source.bShadowGroupRoot
        and group == current.created[copy].defaultGroup) then
      group = bodyGroup
    end
    if group == bodyGroup and (source == body or not excluded) then
      group = current.shadowGroup
      root = source == body
      inset = worldRoot.bCastInsetShadow ~= false
    end
  end
  if not torso then
    if not shadowOnly(copy) then
      copy:SetRenderInMainPass(false)
      copy:SetRenderInDepthPass(false)
      if copy.bRenderCustomDepth then copy:SetRenderCustomDepth(false) end
      if copy.bHiddenInGame then copy:SetHiddenInGame(false, false) end
      assert(shadowOnly(copy))
    end
    -- A trimmed copy must never project a second, headless silhouette.
    -- Leave it inert if this build refuses the self-only flag.
    if role == INSET and copy.bSelfShadowOnly == false then
      pcall(function() copy.bSelfShadowOnly = true end)
    end
    local cast = role == WORLD or copy.bSelfShadowOnly == true
    if copy.CastShadow ~= cast then copy:SetCastShadow(cast) end
    if not copy.bCastHiddenShadow then copy:SetCastHiddenShadow(true) end
    if copy.bNeverCullShadow == false then pcall(function() copy.bNeverCullShadow = true end) end
    if copy.bCastDynamicShadow == false then pcall(function() copy.bCastDynamicShadow = true end) end
  end
  if copy.bShadowGroupRoot and not root then copy:SetShadowGroupRoot(false) end
  if copy.bExcludeFromLightAttachmentGroup ~= excluded then copy:SetExcludeFromLightAttachmentGroup(excluded) end
  if copy.ShadowGroupId ~= group then copy:SetShadowGroupId(group) end
  if root and not copy.bShadowGroupRoot then copy:SetShadowGroupRoot(true) end
  local caster = torso and body or source
  if copy.bCastContactShadow ~= caster.bCastContactShadow then copy:SetCastContactShadow(caster.bCastContactShadow) end
  if torso then
    if copy.CastShadow then copy:SetCastShadow(false) end
    if source.SeqLightMatchTag ~= nil and copy.SeqLightMatchTag ~= source.SeqLightMatchTag then
      copy.SeqLightMatchTag = source.SeqLightMatchTag
    end
    local vlm = source.VLMLightingChannels
    if channelsDiffer(vlm, copy.VLMLightingChannels) and copy.SetVLMLightingChannels then
      pcall(copy.SetVLMLightingChannels, copy, vlm.bChannel0, vlm.bChannel1, vlm.bChannel2)
    end
    if copy.bSingleSampleShadowFromStationaryLights ~= source.bSingleSampleShadowFromStationaryLights then
      copy:SetSingleSampleShadowFromStationaryLights(source.bSingleSampleShadowFromStationaryLights)
    end
    if copy.bReceivesDecals ~= source.bReceivesDecals then copy:SetReceivesDecals(source.bReceivesDecals) end
    if copy.CustomDepthStencilWriteMask ~= source.CustomDepthStencilWriteMask then
      copy:SetCustomDepthStencilWriteMask(source.CustomDepthStencilWriteMask)
    end
    if copy.CustomDepthStencilValue ~= source.CustomDepthStencilValue then
      copy:SetCustomDepthStencilValue(source.CustomDepthStencilValue)
    end
    if copy.bRenderCustomDepth ~= source.bRenderCustomDepth then copy:SetRenderCustomDepth(source.bRenderCustomDepth) end
  end
  if copy.bCastInsetShadow ~= inset then copy:SetCastInsetShadow(inset) end
  if static then return end
  local forced = source:GetForcedLOD()
  if copy:GetForcedLOD() ~= forced then copy:SetForcedLOD(forced) end
  -- Material visibility is independent of the material pointer. Match the
  -- active LOD on both components, including during a streaming transition.
  local slots = source:GetMaterialSlotNames()
  if not slots then return end
  local function sections(lod)
    if lod < 0 or lod >= source:GetNumLODs() or lod >= copy:GetNumLODs() then return end
    for i = 0, math.min(count, slots:Length()) - 1 do
      local show = source:IsMaterialSectionShown(i, lod)
      if garment then
        show = show and garment[i] == true
      elseif torso and show and count > 1 then
        local slot = tostring(slots:Get(i+1)):lower():match("^([a-z]+)_?%d*$")
        if accessorySlots[slot] then show = false end
      end
      if copy:IsMaterialSectionShown(i, lod) ~= show then copy:ShowMaterialSection(i, i, show, lod) end
    end
  end
  if garment then
    -- A newly streamed LOD must keep the same garment sections.
    for lod = 0, copy:GetNumLODs()-1 do sections(lod) end
  else
    local a, b = source:GetPredictedLODLevel(), copy:GetPredictedLODLevel()
    sections(a)
    if a ~= b then sections(b) end
  end
end

local function leader(part)
  local parent = part.LeaderPoseComponent
  return valid(parent) and parent or part
end

local function follower(s, source, item, role, garment)
  if item.static then
    local copy = spawn(s, UE.UStaticMeshComponent, source, role)
    copy:SetStaticMesh(item.asset)
    assert(copy.StaticMesh == item.asset)
    appearance(copy, source, true)
    return copy
  end
  -- Silver Palace's native leader path assumes a skeletal animation
  -- component. A poseable view mesh here can crash outside Lua's pcall.
  local parent = leader(source)
  assert(valid(parent) and not s.created[parent] and parent:IsA(UE.USkeletalMeshComponent.StaticClass())
    and valid(parent:GetSkinnedAsset()))
  local copy = spawn(s, UE.USkeletalMeshComponent, source, role)
  copy:SetSkinnedAssetAndUpdate(item.asset, true)
  assert(copy:GetSkinnedAsset() == item.asset)
  copy:SetLeaderPoseComponent(parent, true, false)
  appearance(copy, source, false, garment)
  return copy
end

-- Find siblings of the neck-to-head chain once per rig. A collar or
-- coat can be rigged to the base of the neck alongside the skull.
local branches = setmetatable({}, {__mode="k"})
local function neckBranches(s)
  if s.cut == "head" then return {} end
  if branches[s.asset] then return branches[s.asset] end
  local mesh, chain, roots = s.pose, {}, {}
  local index = mesh:GetBoneIndex("head")
  if index < 0 then return roots end
  local head = mesh:GetBoneName(index)
  local cut = mesh:GetBoneName(mesh:GetBoneIndex(s.cut))
  local name = head
  while name and name ~= "None" and name ~= cut and not chain[name] do
    chain[name] = true
    name = mesh:GetParentBone(name)
  end
  if name == cut then
    chain[name] = true
    for i = 0, mesh:GetNumBones()-1 do
      local bone = mesh:GetBoneName(i)
      local parent = mesh:GetParentBone(bone)
      if parent ~= head and chain[parent] and not chain[bone] and not headPart(bone) then
        roots[#roots+1] = bone
      end
    end
  end
  branches[s.asset] = roots
  return roots
end

local function poseableBody(s, shadow)
  -- The camera resolves the single poseable child of MainBody. Attach
  -- the inset one level below it without making the view an animation leader.
  local copy = spawn(s, UE.UPoseableMeshComponent, s.body, shadow and INSET or VIEW, shadow and s.pose)
  fullRate(copy, {})
  copy:AddTickPrerequisiteComponent(s.source)
  copy:SetSkinnedAssetAndUpdate(s.asset, true)
  assert(copy:GetSkinnedAsset() == s.asset)
  copy.bUseAttachParentBound = true
  return copy
end

-- Neck and clothing can share one material. The body inset needs the same
-- bone cut and animation sample as the view, even between equipment checks.
-- Never use the poseable mesh as a native skeletal animation leader.
local function pose(s)
  local view, inset = s.pose, s.trimmed
  assert(valid(view) and (not inset or valid(inset)))
  -- CopyPose requires matching assets. A modular body can use a
  -- different mesh from the skeletal component driving it.
  local source = s.rig == s.asset and s.source or s.body
  view:CopyPoseFromSkeletalComponent(source)
  if inset then inset:CopyPoseFromSkeletalComponent(source) end
  local space = UE.EBoneSpaces.ComponentSpace
  -- The leader already has component-space transforms. Avoid rebuilding
  -- the poseable mesh's bone hierarchy for each garment on every frame.
  if not s.componentSpace then
    for i, bone in ipairs(s.branches) do
      s.transforms[i] = view:GetBoneTransformByName(bone, space)
    end
  end
  view:SetBoneScaleByName(s.cut, s.scale, space)
  if inset then inset:SetBoneScaleByName(s.cut, s.scale, space) end
  for i, bone in ipairs(s.branches) do
    local transform = s.componentSpace and source:GetBoneTransform(bone, s.componentSpace) or s.transforms[i]
    view:SetBoneTransformByName(bone, transform, space)
    if inset then inset:SetBoneTransformByName(bone, transform, space) end
  end
end

-- Hair, headgear and cosmetic effects can come and go during a single
-- animation. Diff these separately so the view mesh never loses its pose.
local function syncParts(s, parts)
  local hidden = s.controller.HiddenPrimitiveComponents
  for source, prev in pairs(s.parts) do
    local item = parts[source]
    local shadow, inset = prev.shadow, prev.inset
    local reuse = item and item.asset == prev.asset and valid(shadow) and shadowOnly(shadow)
        and shadow.bCastHiddenShadow and shadow.CastShadow and not shadow.bSelfShadowOnly
    if reuse then
      item.shadow, item.garment, item.panel = shadow, prev.garment, prev.panel
      item.filter = prev.filter
      if shadowMode == s.insetMode and valid(inset) and shadowOnly(inset) then
        item.inset = inset
      end
    elseif not item then
      include(s, hidden, source)
    end
    if not reuse or (inset and not item.inset) then
      for i = #s.copies, 1, -1 do
        local copy = s.copies[i]
        if copy == inset or (not reuse and (copy == shadow or copy == prev.panel)) then
          destroy(s, copy)
          s.created[copy] = nil
          table.remove(s.copies, i)
        end
      end
    end
  end
  local count = 0
  local function syncPart(source, item)
    failure = -5
    if not item.shadow and not item.static and source ~= s.body then
      -- A hair mesh can carry both sides of a moving coat. Keep its
      -- garment sections on the same skeleton in both views and shadows.
      local slots = source:GetMaterialSlotNames()
      if slots and slots:Length() == source:GetNumMaterials() then
        for i = 1, slots:Length() do
          if matches(slots:Get(i), garmentTokens) then
            item.garment = item.garment or {}
            item.garment[i-1] = true
          end
        end
      end
    end
    -- Never filter sections on the world caster, including mixed
    -- meshes whose headgear and clothing share a single component.
    if item.shadow then
      appearance(item.shadow, source, item.static)
    else
      item.shadow = follower(s, source, item, WORLD)
    end
    if item.garment then
      if valid(item.panel) then
        appearance(item.panel, source, false, item.garment)
      else
        item.panel = follower(s, source, item, VIEW, item.garment)
        item.panel.bUseAttachParentBound = true
      end
      if not item.panel:IsVisible() then item.panel:SetVisibility(true, false) end
    end
    if shadowMode == FULL then
      -- A full inset uses the original skeleton and every source section.
      -- It never becomes a second poseable child of the camera's driver.
      if item.inset then
        appearance(item.inset, source, item.static)
      else
        item.inset = follower(s, source, item, INSET)
      end
    elseif shadowMode == BODY and (source == s.body or item.garment) then
      -- Keep the unfiltered ground caster untouched. Reuse the clothing
      -- mask for mixed hair/coat meshes and exclude named head slots on the body.
      if not item.filter then
        item.filter = item.garment or {}
        if source == s.body then
          local slots = source:GetMaterialSlotNames()
          for i = 1, source:GetNumMaterials() do
            local name = slots and i <= slots:Length() and slots:Get(i) or ""
            -- A mask texture on an outfit is not a wearable face mask.
            local label = tostring(name):gsub("_[Mm][Aa][Ss][Kk]$", "")
            item.filter[i-1] = not headPart(label) and not matches(label, neckTokens)
          end
        end
      end
      if not item.inset and source == s.body then item.inset = poseableBody(s, true) end
      if item.inset then
        appearance(item.inset, source, false, item.filter)
      else
        -- A separate garment panel already follows this skeletal leader.
        item.inset = follower(s, source, item, INSET, item.filter)
        item.inset.bUseAttachParentBound = true
      end
    end
    if item.inset and (shadowMode == FULL or source ~= s.body) and not item.inset:IsVisible() then
      item.inset:SetVisibility(true, false)
    end
    failure = -6
    if not find(hidden, source) then
      -- A weak-object array can reject a component. Undo an empty slot
      -- without taking ownership of another system's exclusions.
      local nextIndex = hidden:Length() + 1
      hidden:Add(source)
      assert(hidden:Length() == nextIndex)
      if hidden:Get(nextIndex) ~= source then
        hidden:Remove(nextIndex)
        error("Invalid player component")
      end
      s.excluded[source] = true
    end
    if not item.shadow:IsVisible() then item.shadow:SetVisibility(true, false) end
    count = count + 1
  end
  -- Register the group roots before attaching face, hair and equipment.
  syncPart(s.body, parts[s.body])
  for source, item in pairs(parts) do
    if source ~= s.body then syncPart(source, item) end
  end
  appearance(s.pose, s.body, false)
  s.insetMode = shadowMode
  s.trimmed = shadowMode == BODY and parts[s.body].inset or nil
  s.parts, s.count = parts, count
end

local function build(s, parts)
  failure = -3
  local body = s.body
  s.source = leader(body)
  assert(s.source:IsA(UE.USkeletalMeshComponent.StaticClass()) and s.source:GetOwner() == s.actor)
  -- Keep the ID stable across outfit changes and late group assignment.
  local id = body.ShadowGroupId
  if id == 0 then id = s.source.ShadowGroupId end
  s.shadowGroup = 10000 + math.max(0, id)
  s.viewGroup = s.shadowGroup + 10000
  s.rig = s.source:GetSkinnedAsset()
  assert(valid(s.rig))
  s.timing = {}
  fullRate(s.source, s.timing)
  s.asset = parts[body].asset
  s.pose = poseableBody(s, false)
  s.cut = s.pose:GetBoneIndex("neck_01") >= 0 and "neck_01" or "head"
  assert(s.pose:GetBoneIndex(s.cut) >= 0)
  s.scale = UE.FVector(0.001, 0.001, 0.001)
  s.branches, s.transforms = neckBranches(s), {}
  s.componentSpace = UE.ERelativeTransformSpace and UE.ERelativeTransformSpace.RTS_Component
end

local function refresh(name, controllerName, riding)
  failure = -1
  local actor, pc = localPlayer(name, controllerName, riding)
  failure = -6
  local hidden = pc.HiddenPrimitiveComponents
  assert(hidden and hidden:Length() >= 0)
  failure = -2
  local body, parts, avatar = collect(actor, hidden)
  local s = current
  if s and actor == s.actor and pc == s.controller and body == s.body and leader(body) == s.source
      and s.asset == parts[body].asset and valid(s.pose) then
    -- A state change can restore the game's idle animation budget.
    fullRate(s.source, s.timing)
    if s.parked then
      for _,copy in ipairs(s.copies) do
        if valid(copy) and s.created[copy].role == WORLD then copy:SetCastShadow(true) end
      end
      s.parked = nil
    end
  else
    failure = -7
    assert(release())
    current = {actor=actor, controller=pc, name=name, controllerName=controllerName, body=body,
      parts={}, created={}, copies={}, excluded={}, count=0}
    build(current, parts)
  end
  current.avatar = avatar
  syncParts(current, parts)
  current.hiddenCount = hidden:Length()
end

-- Don't submit a new view or shadow in its reference pose, even for
-- the first frame after switching from a different self-shadow mode.
local function showBody(mesh, cut)
  if not mesh or mesh:IsVisible() then return end
  local scale = mesh:GetBoneScaleByName(cut, UE.EBoneSpaces.ComponentSpace)
  assert(scale and math.abs(scale.Z) < 0.01)
  mesh:SetVisibility(true, false)
end

local function sync(name, controllerName, dt, riding)
  local s = current
  if s and (s.releasing or name ~= s.name or controllerName ~= s.controllerName or not valid(s.body)
      or not valid(s.controller) or not valid(s.actor) or not valid(s.source) or s.source:GetSkinnedAsset() ~= s.rig
      or (s.body ~= s.source and s.body:GetSkinnedAsset() ~= s.asset)) then
    failure = -7
    assert(release())
    s = nil
  end
  if s then
    s.cooldown = s.cooldown - dt
    if s.cooldown > 0 and not s.parked and valid(s.avatar)
        and s.controller.HiddenPrimitiveComponents:Length() == s.hiddenCount
        and (s.avatar:GetSkeletalMeshPartComponent("MainBody") or s.actor.Mesh) == s.body then
      failure = -4
      pose(s)
      return
    end
  end
  refresh(name, controllerName, riding)
  failure = -4
  pose(current)
  showBody(current.trimmed, current.cut)
  showBody(current.pose, current.cut)
  current.cooldown = 0.25
end

-- The camera needs input every tick. With only menu observation active,
-- let the game's input delegate invalidate the sample between heartbeats.
local observedInput, subscription, dirty
local function changed()
  dirty = true
end
local function unsubscribe()
  local input, id = observedInput, subscription
  observedInput, subscription = nil, nil
  if id then pcall(input.UnRegisterOnInputStateChanged, input, id) end
end

-- Keep a single inactive set for quick camera reversals. Restore native
-- visibility and animation immediately, then retire it after a short idle.
local function park(dt)
  local s = current
  if not s then return end
  if s.releasing or not valid(s.actor) or not valid(s.controller) or not valid(s.body) then
    release()
  elseif not s.parked then
    restore(s)
    restoreRate(s)
    s.timing, s.parked, s.cooldown = {}, 3, 0
    for _,copy in ipairs(s.copies) do
      if valid(copy) then
        copy:SetVisibility(false, false)
        if copy.CastShadow then copy:SetCastShadow(false) end
      end
    end
  else
    s.parked = s.parked - dt
    if s.parked <= 0 then release() end
  end
end

local previousState, previousMount
local grace = 0
local function bridge(name, controllerName, dt)
  grace = grace - dt
  local s = current
  if not s or s.parked or s.releasing or grace <= 0 or not valid(s.actor) or not valid(s.controller)
      or not valid(s.body) or not valid(s.source) or s.body:GetSkinnedAsset() ~= s.asset
      or s.source:GetSkinnedAsset() ~= s.rig or (name ~= 1 and (name ~= s.name or controllerName ~= s.controllerName))
      or UE.UGameplayStatics.GetPlayerController(_SP.GetWorld(),0) ~= s.controller then return false end
  -- The game may clear the camera exclusions before publishing the rider.
  local hidden = s.controller.HiddenPrimitiveComponents
  for source in pairs(s.excluded) do
    if valid(source) and not find(hidden,source) then hidden:Add(source) end
  end
  s.cooldown = 0
  pose(s)
  return true
end
local function update(name, controllerName, dt, shadows, mounted, sampled, input, state)
  dt = type(dt) == "number" and dt > 0 and dt or 0.016
  if name == -2 then
    park(dt)
    retry, grace = 0, 0
    return
  end
  if not sampled then input = _SP.ModuleManager:GetSubModule("InputSystem") end
  if name == 0 and input ~= observedInput then
    unsubscribe()
    if input and input.RegisterOnInputStateChanged and input.UnRegisterOnInputStateChanged then
      local ok, id = pcall(input.RegisterOnInputStateChanged, input, ticker, changed)
      if ok and id then observedInput, subscription = input, id end
    end
  end
  if not sampled then state = input and input:GetCurrentInputState() end
  local states = UE.ESPInputStateGroup
  local menuMode = 0
  if state and state == states.UISystem then
    local graphics = _SP.GraphicsSettingSystem
    menuMode = graphics and graphics._sessionLoadedFGMode or -1
  end
  if name == 0 then
    park(dt)
    retry, grace = 0, 0
    gameplay(0, 0, menuMode)
    return
  end
  local onFoot = state and (state == states.BigWorld or state == states.Fighting or state == states.DungeonNormal
    or state == states.Climbing or state == states.Fetching)
  local active = onFoot and not mounted
  local riding = state and (state == states.Riding or state == states.FlyingRiding or state == states.HorseRace)
  -- Inspect, physics grab and the function wheel keep the player camera
  -- while the game owns facing and input.
  local focus = state and (state == states.Focus or state == states.RadialMenu)
  local result = 0
  if type(name) ~= "string" or not (onFoot or riding or focus) then
    -- Retain only the last verified rider during brief camera handoffs.
    -- Menus and cinematics must still show the complete character.
    if current and current.parked then
      park(dt)
    elseif state ~= states.UISystem and state ~= states.DramaState and bridge(name,controllerName,dt) then
      result = current.count
    elseif not release() then result = -7 end
    retry = 0
  else
    -- Possession and focus changes can rebuild the controller's hidden list.
    if state ~= previousState or mounted ~= previousMount or shadowMode ~= shadows then
      retry = 0
      if current then current.cooldown = 0 end
    end
    previousState, previousMount, shadowMode = state, mounted, shadows
    retry = retry - dt
    if retry <= 0 then
      if pcall(sync, name, controllerName, dt, mounted or riding) then
        grace = 0.18
        result = current.count
      elseif (failure == -8 or failure == -2 or failure == -1) and bridge(name,controllerName,dt) then
        result = current.count
      else
        if not release() then failure = -7 end
        retry = failure == -8 and 0.08 or failure == -2 and 0.05 or 1
        result = failure
      end
    else
      result = failure
    end
  end
  gameplay(active and 1 or 0, result, menuMode)
end

-- Use the same character facade as the game’s gait and fight monitors.
-- The regular run is a jog; Sprint is the fastest on-foot state.
local function activity(state, states, previous)
  if state and state == states.RadialMenu then return previous or 0 end
  if not state or (state ~= states.BigWorld and state ~= states.DungeonNormal and state ~= states.Fighting) then return 0 end
  local manager = UE.USPGameSystemManager.Get(_SP.OwningGameInstance)
  local info = manager and manager:GetGameSystem(UE.USPCharacterInfoFacade.StaticClass())
  if not valid(info) then return 0 end
  if info:GetIsInFight() or state == states.Fighting then return 4 end
  local gait, types = info:GetCurControlCharacterMoveState(), UE.ESPMoveState
  if gait == nil then return 0 end
  if gait == types.Walk then return 1 end
  if gait == types.Run then return 2 end
  if gait == types.Sprint then return 3 end
  -- Keep the takeoff gait until landing. A real fight still takes priority.
  if gait == types.Fall or gait == types.Float then return previous or 0 end
  return 0
end

-- Only a narrower cinematic camera produces side bars. Never stretch a
-- movie, change the scenario safe rect, or touch the gameplay pawn.
local held
local function releaseCamera()
  local camera = held
  if camera and valid(camera) and camera.bConstrainAspectRatio == false then
    camera:SetConstraintAspectRatio(true)
    if camera.bConstrainAspectRatio ~= true then return false end
  end
  held = nil
  return true
end
local function cinematic()
  local world = _SP.GetWorld()
  local pc = world and UE.UGameplayStatics.GetPlayerController(world, 0)
  local actor = valid(pc) and pc:GetViewTarget()
  if not actor or not valid(actor) or not actor:IsA(UE.ACameraActor.StaticClass()) then return nil end
  local camera = actor:GetComponentByClass(UE.UCameraComponent.StaticClass())
  if not valid(camera) or not camera:IsActive() then return nil end
  local size = UE.UWidgetLayoutLibrary.GetViewportSize(world)
  local aspect = camera.AspectRatio
  if size and size.Y > 0 and aspect and aspect > 0 and size.X > size.Y * aspect + 1 then return camera end
end
local function borders(enabled, state, states)
  local camera
  if enabled and state and state == states.DramaState then camera = cinematic() end
  if held ~= camera and not releaseCamera() then return -1 end
  if not camera then return 0 end
  if camera.bConstrainAspectRatio == true then
    held = camera
    camera:SetConstraintAspectRatio(false)
    if camera.bConstrainAspectRatio ~= false then return -1 end
  end
  return held and 1 or 0
end
local function sample(flags, previous)
  local input = _SP.ModuleManager:GetSubModule("InputSystem")
  local state, states = input and input:GetCurrentInputState(), UE.ESPInputStateGroup
  local mode, bars = 0, 0
  if flags % 2 == 1 then
    local ok, route = pcall(activity, state, states, previous)
    mode = ok and route or -1
  end
  if flags >= 2 or held then bars = borders(flags >= 2, state, states) end
  gameplay(mode, bars)
  return input, state
end
local function tick(_, dt)
  local name, controllerName, shadows, mounted, flags, previous = gameplay()
  -- Routing, cutscenes and the body must use the same frame's input.
  local sampled, input, state
  if flags and flags > 0 then
    sampled, input, state = pcall(sample, flags, previous)
    if not sampled then
      pcall(releaseCamera)
      gameplay(-1, -1)
    end
  elseif held then pcall(releaseCamera) end
  if name == -2 and not current and not subscription then return end
  if name == -1 then
    if subscription and not dirty and not current then return end
    name = 0
  end
  if name ~= 0 and subscription then unsubscribe() end
  dirty = false
  if not name then
    if current then release() end
    retry = 0
  elseif not pcall(update, name, controllerName, dt, shadows, mounted == 1, sampled, input, state) then
    release()
    gameplay(0, -1, 0)
  end
end
if not ticker:RegisterLuaCoreTick_FastTick(ticker, tick) then return 0 end
rawset(ticker, "__silverPalaceGameplay", ticker.FastTickProxy)
return 1
