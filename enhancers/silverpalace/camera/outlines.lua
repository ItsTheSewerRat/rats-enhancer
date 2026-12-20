-- SPDX-License-Identifier: MIT
-- Run independently of the first-person camera. Scene geometry, UI strokes
-- and the post-process highlight on interactable objects are left alone.
local request = ...
local ticker = _SP and _SP.LuaCoreTicker
if not ticker or not ticker.FastTickProxy or type(request) ~= "function" then return 0 end
if rawget(ticker, "__silverPalaceOutlines") == ticker.FastTickProxy then return 1 end

local function valid(obj)
  return obj ~= nil and UE.UKismetSystemLibrary.IsValid(obj)
end

-- Prefer an authored scalar on the material instance or its parents.
-- Only change one multiplier per material, never distance, depth or masks.
local names = {
  "OutlineWidthScale", "OutlineThicknessScale", "OutlineStrength", "OutlineScale",
  "OutlineWidth", "OutlineThickness", "OutlineSize", "Outline Width", "Outline_Width",
  "OutlineIntensity", "描边宽度", "描边粗细", "描边强度", "描边缩放", "描边大小"
}
local rank = {}
local function normalize(key)
  return (key:lower():gsub("[ _%-]", ""))
end
for i, key in ipairs(names) do rank[normalize(key)] = i end

local function authored(source)
  local best, priority = nil, math.huge
  for _ = 1, 8 do
    if not valid(source) or not source:IsA(UE.UMaterialInstance.StaticClass()) then break end
    local values = source.ScalarParameterValues
    if values then
      for i = 1, values:Length() do
        local info = values:Get(i).ParameterInfo
        local key = info and tostring(info.Name)
        local score = key and rank[normalize(key)]
        if score and score < priority then best, priority = key, score end
      end
    end
    source = source.Parent
  end
  return best
end

local function positive(n)
  return type(n) == "number" and n > 0 and n < math.huge
end

local function identify(mid, source)
  local ok, key = pcall(authored, source)
  if ok and key then
    local value = mid:K2_GetScalarParameterValue(key)
    if positive(value) then return key, value end
  end
  -- Inherited defaults need not appear in ScalarParameterValues. UE
  -- returns zero for an unknown name. Never write a speculative parameter.
  for _, name in ipairs(names) do
    local value = mid:K2_GetScalarParameterValue(name)
    if positive(value) then return name, value end
  end
end

local hidden, scaled, attached = {}, {}, {}
local unavailable = setmetatable({}, {__mode="k"})
local world, groups, player, groupIndex, cursor
local revision, wait, last = 0, 0, 100

local function adjust(mid, rec, strength)
  if rec.lost then return false end
  local value = mid:K2_GetScalarParameterValue(rec.name)
  if value ~= rec.applied then rec.lost = true; return false end
  if rec.percent ~= strength then
    local desired = rec.original * strength / 100
    mid:SetScalarParameterValue(rec.name, desired)
    rec.applied = mid:K2_GetScalarParameterValue(rec.name)
    if math.abs(desired - rec.applied) > math.max(0.000001, desired * 0.00001) then return false end
    rec.percent = strength
  end
  return true
end

local function scale(mesh, slot, strength)
  local source = mesh:GetMaterial(slot)
  if not valid(source) then return false end
  local rec = scaled[source]
  if not rec then
    if unavailable[source] then return false end
    local mid = source
    local dynamic = source:IsA(UE.UMaterialInstanceDynamic.StaticClass())
    if not dynamic then
      -- Probe a detached instance first. Never replace a stock material
      -- merely to find out whether it has an outline parameter.
      mid = UE.UKismetMaterialLibrary.CreateDynamicMaterialInstance(world, source, "None", 0)
      if not valid(mid) then return false end
    end
    local name, original = identify(mid, source)
    if not name then unavailable[source] = true; return false end
    if not dynamic then
      if mesh:GetMaterial(slot) ~= source then return false end
      attached[mid] = {mesh=mesh, slot=slot, original=source}
      mesh:SetMaterial(slot, mid)
      if mesh:GetMaterial(slot) ~= mid then attached[mid] = nil; return false end
    end
    rec = {name=name, original=original, applied=original}
    scaled[mid] = rec
    source = mid
  end
  rec.seen = revision
  return adjust(source, rec, strength)
end

local function visit(actor, strength)
  if not valid(actor) then return 0 end
  local parts = actor:K2_GetComponentsByClass(UE.UMeshComponent.StaticClass())
  local count = 0
  for i = 1, parts:Length() do
    local mesh = parts:Get(i)
    if valid(mesh) then
      if strength == 0 then
        local rec = hidden[mesh]
        if not rec and mesh.bCastOutline == true then
          rec = {}
          hidden[mesh] = rec
          mesh:SetCastOutline(false)
        end
        if rec then
          rec.seen = revision
          if mesh.bCastOutline == false then count = count + 1 end
        end
      elseif mesh.bCastOutline ~= false then
        for slot = 0, mesh:GetNumMaterials() - 1 do
          if scale(mesh, slot, strength) then count = count + 1 end
        end
      end
    end
  end
  return count
end

local function restore(all)
  for mesh, rec in pairs(hidden) do
    if all or rec.seen ~= revision then
      if valid(mesh) and mesh.bCastOutline == false then mesh:SetCastOutline(true) end
      hidden[mesh] = nil
    end
  end
  for mid, rec in pairs(scaled) do
    if all or rec.seen ~= revision then
      if valid(mid) and not rec.lost and mid:K2_GetScalarParameterValue(rec.name) == rec.applied then
        mid:SetScalarParameterValue(rec.name, rec.original)
      end
      scaled[mid] = nil
    end
  end
  for mid, old in pairs(attached) do
    if not scaled[mid] then
      if valid(old.mesh) and valid(old.original) and old.mesh:GetMaterial(old.slot) == mid then
        old.mesh:SetMaterial(old.slot, old.original)
      end
      attached[mid] = nil
    end
  end
end

local total, errors
local function update(strength, dt)
  local live = _SP.GetWorld()
  if strength == 100 or live ~= world or (strength == 0) ~= (last == 0) then
    restore(true)
    groups, player, world, wait = nil, nil, live, 0
  end
  local changed = strength ~= last
  last = strength
  if strength == 100 then world = nil; return end
  if not valid(live) then request(strength, -2); return end
  wait = wait - dt
  if wait > 0 then
    if not changed then return end
    -- While dragging the slider use the existing material bindings. Never
    -- enumerate the world again just because the requested strength changed.
    total = 0
    for mid, rec in pairs(scaled) do
      if valid(mid) then
        local old = attached[mid]
        if not old or (valid(old.mesh) and old.mesh:GetMaterial(old.slot) == mid) then
          if adjust(mid, rec, strength) then total = total + 1 end
        end
      end
    end
    request(strength, total > 0 and total or errors and -3 or 0)
    return
  end
  local function apply(actor)
    local ok, n = pcall(visit, actor, strength)
    if ok then total = total + n else errors = true end
  end
  if not groups then
    revision, groupIndex, cursor, total, errors = revision + 1, 1, 1, 0, false
    player = UE.UGameplayStatics.GetPlayerCharacter(live, 0)
    -- Retain the native query results so each actor crosses into Lua only
    -- when its turn arrives, including on the first frame of a scan.
    groups = {}
    -- Same character classes as the game's character mesh inspector.
    for _, className in ipairs({"ASPGameCharacterBase", "APlotActorBase"}) do
      local class = UE[className]
      if class and class.StaticClass then
        local group = UE.TArray(UE.AActor)
        UE.UGameplayStatics.GetAllActorsOfClass(live, class.StaticClass(), group)
        groups[#groups + 1] = group
      end
    end
    apply(player)
  elseif changed then
    groupIndex, cursor, total, errors = 1, 1, 0, false
    apply(player)
  end
  -- Spread scene maintenance across ticks. The local player always goes first.
  for _ = 1, 3 do
    while groups[groupIndex] and cursor > groups[groupIndex]:Length() do
      groupIndex, cursor = groupIndex + 1, 1
    end
    if not groups[groupIndex] then
      restore(false)
      groups, player, wait = nil, nil, 0.65
      request(strength, total > 0 and total or errors and -3 or 0)
      return
    end
    local actor = groups[groupIndex]:Get(cursor)
    cursor = cursor + 1
    if actor ~= player then apply(actor) end
  end
end

local function tick(_, dt)
  local strength = request()
  if strength == 100 and last == 100 and not next(hidden) and not next(scaled) and not next(attached) then return end
  if not pcall(update, strength, type(dt) == "number" and dt > 0 and dt or 0.016) then
    groups, player = nil, nil
    pcall(restore, true)
    request(strength, -3)
  end
end

if not ticker:RegisterLuaCoreTick_FastTick(ticker, tick) then return 0 end
rawset(ticker, "__silverPalaceOutlines", ticker.FastTickProxy)
return 1
