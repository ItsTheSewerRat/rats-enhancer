-- SPDX-License-Identifier: MIT
local start = assert(loadfile("ui/artwork.lua"))
local paths = {"/Game/Sky.Sky","/Game/City.City",[15]="/Game/Alley.Alley"}
local missing,calls,releases,report
local texture = {Blueprint_GetSizeX=function() return 3360 end,Blueprint_GetSizeY=function() return 1920 end}
local function request(i,code)
  if code then report = {i,code} return end
  if not i then return missing end
  assert(missing & (1 << (i-1)) ~= 0)
  return assert(paths[i])
end
local function setup(mask)
  missing,calls,releases,report = mask,0,0,nil
  local ticker = {FastTickProxy={}}
  function ticker:RegisterLuaCoreTick_FastTick(target,tick)
    assert(not self.tick)
    self.tick = function(dt) tick(target,dt) end
    return 17
  end
  function ticker:UnRegisterLuaCoreTick_FastTick(id)
    assert(id==17 and self.tick)
    self.tick = nil
  end
  local loader = {queue={},resident={}}
  function loader:ResolveObject(path) return self.resident[path] end
  function loader:AsyncLoadAsset(path,owner,callback,args,tag)
    assert(tag=="UIController" and #args==0)
    calls = calls+1
    local handle = 100+calls
    self.queue[handle] = {path=path,done=function(asset,code) callback(owner,handle,asset,code) end}
    return handle
  end
  function loader:ReleaseLoadHandle(handle)
    assert(self.queue[handle])
    self.queue[handle] = nil
    releases = releases+1
  end
  UE = {}
  _SP = {LuaCoreTicker=ticker,LoadManager=loader,DelegateEntry={EventIDTable={}}}
  return ticker,loader
end

-- Resolve resident objects and hold each outstanding load through its upload.
local ticker,loader = setup(3 | (1 << 14))
loader.resident[paths[1]] = texture
assert(start(request)==1 and calls==2)
assert(start(request)==1 and calls==2)
assert(loader.queue[101].path==paths[2] and loader.queue[102].path==paths[15])
loader.queue[102].done(texture,0)
missing = 3
ticker.tick(.3)
assert(releases==1 and loader.queue[101] and not loader.queue[102])
loader.queue[101].done(texture,0)
missing = 0
ticker.tick(.3)
assert(not ticker.tick and releases==2 and not report)
ticker,loader = setup(0)
assert(start(request)==1 and not ticker.tick and calls==0)

-- Delayed startup, cancellation, stale callback and resume with a partial cache.
ticker,loader = setup(-1)
_SP.LoadManager = nil
assert(start(request)==1 and calls==0)
missing = 2
ticker.tick(.6)
_SP.LoadManager = loader
ticker.tick(.3)
assert(calls==1 and loader.queue[101].path==paths[2])
local late = loader.queue[101].done
missing = -1
ticker.tick(.3)
assert(releases==1)
missing = 2
ticker.tick(.6)
late(texture,0)
assert(calls==2)
missing = 0
ticker.tick(.3)
assert(not ticker.tick and releases==2 and not report)

-- Empty success and non-texture results get at most one direct lookup per tick.
ticker,loader = setup(3)
local direct = {}
UE.LoadObject = function(path)
  assert(not direct[path])
  direct[path] = true
  return texture
end
assert(start(request)==1)
loader.queue[101].done(nil,0)
loader.queue[102].done({},0)
ticker.tick(.3)
assert(direct[paths[1]] ~= direct[paths[2]])
ticker.tick(.01)
assert(direct[paths[1]] and direct[paths[2]])
ticker.tick(4)
assert(report[1]==2 and report[2]==0)
assert(calls==2 and releases==2 and not ticker.tick)

-- Lost callbacks time out and a second failure releases everything.
ticker,loader = setup(3)
assert(start(request)==1)
loader.queue[101].done(nil,6)
missing = 2
ticker.tick(9)
assert(calls==3 and releases==2 and loader.queue[103].path==paths[2])
loader.queue[103].done(nil,6)
ticker.tick(9)
assert(report[1]==0 and report[2]==6 and releases==3 and not ticker.tick)

-- A long update or an idle login screen cannot exhaust the load attempts.
-- No world, player, or in-game menu exists at either readiness signal.
ticker,loader = setup(3)
local mounted = false
local version = {IsWorldPakMountDone=function() return mounted end}
_SP.VersionUpdateManager = version
_SP.DataManager = {InitPatchVersionFinished=false}
local directCalls = 0
UE.LoadObject = function() directCalls = directCalls+1 end
assert(start(request)==1)
ticker.tick(180)
assert(calls==0 and ticker.tick)
_SP.DataManager.InitPatchVersionFinished = true
ticker.tick(.26)
assert(calls==2)
loader.queue[101].done(texture,0)
loader.queue[102].done(nil,0)
missing = 2
ticker.tick(.2)
ticker.tick(180)
assert(calls==2 and releases==2 and directCalls==0 and not report)
mounted = true
ticker.tick(.26)
assert(calls==3 and loader.queue[103].path==paths[2])
loader.queue[103].done(texture,0)
missing = 0
ticker.tick(.3)
assert(not ticker.tick and releases==3 and not report)

-- Already mounted at attachment, including a login that skipped the updater.
ticker,loader = setup(1)
_SP.VersionUpdateManager = version
assert(start(request)==1 and calls==1)
missing = 0
ticker.tick(.2)
assert(not ticker.tick and releases==1)

-- A single accessible sky can unlock artwork during the startup sequence.
-- Reuse that request until the renderer has seen the upload.
ticker,loader = setup(3)
mounted = false
_SP.VersionUpdateManager = version
_SP.DataManager = {InitPatchVersionFinished=false}
local available = false
function loader:IsValid(path) assert(path==paths[1]) return available end
assert(start(request)==1 and calls==0)
available = true
ticker.tick(.26)
assert(calls==1 and loader.queue[101].path==paths[1])
ticker.tick(.26)
assert(calls==1)
loader.queue[101].done(texture,0)
ticker.tick(.26)
assert(calls==2 and releases==0 and loader.queue[102].path==paths[2])
missing = 0
ticker.tick(.2)
assert(not ticker.tick and releases==2 and not report)

-- A path can look valid before it is mounted. Do not retry every tick or
-- block the normal version-check pass when that early request fails.
ticker,loader = setup(3)
_SP.VersionUpdateManager = version
_SP.DataManager = {InitPatchVersionFinished=false}
function loader:IsValid() return true end
assert(start(request)==1 and calls==1)
loader.queue[101].done(nil,0)
ticker.tick(.26)
ticker.tick(3)
assert(calls==1 and releases==1)
_SP.DataManager.InitPatchVersionFinished = true
ticker.tick(.26)
assert(calls==3 and loader.queue[102].path==paths[1] and loader.queue[103].path==paths[2])
missing = 0
ticker.tick(.2)
assert(not ticker.tick and releases==3 and not report)

-- All UI packs available before the world packs finish mounting.
ticker,loader = setup(1)
mounted = false
_SP.VersionUpdateManager = version
_SP.DataManager = {InitPatchVersionFinished=true}
assert(start(request)==1 and calls==1)
loader.queue[101].done(texture,0)
missing = 0
ticker.tick(.2)
assert(not ticker.tick and releases==1 and not report)

-- A failed first lookup must not mask the update module's earlier mount.
-- Some packs may still be missing until the handoff to login.
ticker,loader = setup(3)
local update = {bPSOCacheVersionRecorded=false}
_SP.ModuleManager = {CurrentModule={SubModules={VersionUpdate={SubSystems={VersionUpdate=update}}}}}
_SP.VersionUpdateManager = version
_SP.DataManager = {InitPatchVersionFinished=false}
function loader:IsValid() return true end
assert(start(request)==1 and calls==1)
loader.queue[101].done(nil,0)
ticker.tick(.26)
update.bPSOCacheVersionRecorded = true
ticker.tick(.26)
assert(calls==3 and releases==1 and loader.queue[102].path==paths[1])
loader.queue[102].done(texture,0)
loader.queue[103].done(nil,6)
missing = 2
ticker.tick(.26)
ticker.tick(3)
assert(calls==3 and releases==3 and not report)
assert(ticker.tick and not next(loader.queue))
_SP.ModuleManager.CurrentModule = nil
_SP.DataManager.InitPatchVersionFinished = true
ticker.tick(.26)
assert(calls==4 and loader.queue[104].path==paths[2])
missing = 0
ticker.tick(.26)
assert(not ticker.tick and releases==4 and not report)
