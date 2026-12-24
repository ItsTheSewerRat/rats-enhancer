-- SPDX-License-Identifier: MIT
-- Load through the same single-object API as the game's icon loader. A
-- successful list request can return an empty table during startup.
local request = ...
local ticker = _SP and _SP.LuaCoreTicker
if not ticker or not ticker.FastTickProxy or type(request) ~= "function" then return 0 end
if rawget(ticker,"__silverPalaceArtwork") == ticker.FastTickProxy or request() == 0 then return 1 end

local batch = {proxy=ticker.FastTickProxy,items={},delay=0,time=0,attempt=0}

local function release(item)
  local handle = item.handle
  item.handle,item.asset = nil,nil
  if handle and item.loader == _SP.LoadManager then
    pcall(item.loader.ReleaseLoadHandle,item.loader,handle)
  end
end

local function clear()
  if not next(batch.items) then return end
  for _,item in pairs(batch.items) do release(item) end
  batch.items = {}
end

local function finish()
  clear()
  if batch.tick and ticker.FastTickProxy == batch.proxy then
    ticker:UnRegisterLuaCoreTick_FastTick(batch.tick)
  end
  batch.tick = nil
end

local function dimensions(asset)
  return asset:Blueprint_GetSizeX(),asset:Blueprint_GetSizeY()
end

local function accept(item,asset)
  if not asset then return false end
  local ok,w,h = pcall(dimensions,asset)
  if not ok or type(w) ~= "number" or type(h) ~= "number" or w <= 0 or h <= 0 then return false end
  item.asset = asset
  return true
end

local function loaded(item,handle,asset,code)
  if not item.handle or item.handle ~= handle then return end
  item.done,item.code = true,code or 0
  if item.code == 0 then accept(item,asset) end
end

local function loadTexture(loader,path)
  local item = {path=path,loader=loader}
  local ok,asset = pcall(loader.ResolveObject,loader,path)
  if ok and accept(item,asset) then
    item.done = true
  else
    local submitted,handle = pcall(loader.AsyncLoadAsset,loader,path,item,loaded,{},"UIController")
    if submitted and type(handle) == "number" and handle > 0 then
      item.handle = handle
    else
      item.done,item.code = true,-1
    end
  end
  return item
end

-- Check the sky independently while the updater is still running. A
-- valid path alone doesn't prove the texture is mounted. Only expand to
-- the other layers once we have the actual texture or its verified upload.
local function skyAvailable(loader,missing)
  local sky = batch.items[1]
  if not sky and missing & 1 ~= 0 and loader.IsValid then
    local path = request(1)
    if not path then return false end
    local ok,valid = pcall(loader.IsValid,loader,path)
    if not ok or not valid then return false end
    sky = loadTexture(loader,path)
    batch.items[1],batch.time = sky,0
  end
  if not sky then return false end
  if sky.asset or missing & 1 == 0 then return true end
  if sky.done or batch.time >= 8 then release(sky) end
  return false
end

local function begin(loader,missing)
  batch.attempt,batch.time = batch.attempt+1,0
  local sky = batch.items[1]
  if sky and (not sky.asset or missing & 1 == 0) then
    release(sky)
    batch.items[1] = nil
  end
  local i = 0
  while missing > 0 do
    i = i+1
    if missing & 1 ~= 0 and not batch.items[i] then
      local path = request(i)
      if path then batch.items[i] = loadTexture(loader,path) end
    end
    missing = missing >> 1
  end
end

-- The updater records the PSO version in OnMountPakAllDone, before it
-- finishes checking shaders and hands off to the login screen. Read this
-- as a hint only. World packs may still be deferred until login.
local function startupPacksMounted()
  local module = _SP.ModuleManager and _SP.ModuleManager.CurrentModule
  local update = module and module.SubModules and module.SubModules.VersionUpdate
  local system = update and update.SubSystems and update.SubSystems.VersionUpdate
  return system and system.bPSOCacheVersionRecorded
end

local function poll()
  local missing = request()
  if missing == 0 then return finish() end
  local loader = _SP.LoadManager
  if missing < 0 or batch.loader ~= loader then
    clear()
    batch.loader,batch.attempt,batch.early = loader,0,false
    if missing < 0 then batch.delay = .5 return end
  end
  if not loader or not loader.ReleaseLoadHandle or not _SP.DelegateEntry or
     not _SP.DelegateEntry.EventIDTable then return end
  if batch.attempt == 0 then
    -- At most one async pass per milestone. Never let a failed early
    -- request prevent a new attempt when another pack becomes available.
    local version = _SP.VersionUpdateManager
    if version and version.IsWorldPakMountDone and not version:IsWorldPakMountDone() then
      local stage
      if _SP.DataManager and _SP.DataManager.InitPatchVersionFinished then
        stage = 3
      elseif startupPacksMounted() then
        stage = 2
      elseif not batch.early and skyAvailable(loader,missing) then
        stage = 1
      end
      if not stage or stage <= (batch.early or 0) then
        batch.delay = .25
        return
      end
      batch.early = stage
    else
      batch.early = false
    end
    return begin(loader,missing)
  end

  local ready,waiting,unresolved,code = 0,false,0,0
  for i,item in pairs(batch.items) do
    if missing & (1 << (i-1)) == 0 then
      release(item)
      batch.items[i] = nil
    else
      if not item.done and batch.time < 8 then
        waiting = true
      elseif not batch.early and not item.asset and not item.direct and UE and UE.LoadObject then
        -- A failed async request gets one direct lookup. Limit synchronous
        -- work to one missing object per tick, never all fifteen at once.
        item.direct = true
        local ok,asset = pcall(UE.LoadObject,item.path)
        if ok then accept(item,asset) end
        batch.delay = 0
        return
      end
      if item.asset then
        ready = ready+1
      else
        unresolved = unresolved+1
        if code == 0 then code = item.code or -2 end
      end
    end
  end
  if waiting then return end
  if batch.early and unresolved > 0 then
    clear()
    batch.attempt = 0
    return
  end
  -- Hold the objects while the render thread submits their first upload.
  if batch.time < (batch.attempt == 1 and 4 or 8) then return end
  if batch.attempt == 1 and unresolved > 0 then
    clear()
    return begin(loader,missing)
  end
  request(ready,code)
  finish()
end

batch.tick = ticker:RegisterLuaCoreTick_FastTick(batch,function(self,dt)
  self.time,self.delay = self.time+dt,self.delay-dt
  if self.delay > 0 then return end
  self.delay = .15
  if not pcall(poll) then request(0,-3) finish() end
end)
if not batch.tick then return 0 end
rawset(ticker,"__silverPalaceArtwork",batch.proxy)
if not pcall(poll) then request(0,-3) finish() return 0 end
return 1
