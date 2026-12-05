#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

#include "./shared_facility_combat.hpp"

namespace endfield::shared_facilities {
inline std::array<float, 4> hide{};
inline std::atomic_uint32_t requested = 0;
inline std::atomic_bool unavailable = false;
inline void OnPresent() {
  uint32_t mask = 0;
  for (size_t i = 0; i < hide.size(); ++i) {
    if (hide[i] >= .5f) mask |= 1u << i;
  }
  if (mask && !compatibility::Require(compatibility::Feature::Facilities)) mask = 0;
  if (!combat::OnPresent((mask & 2u) && !unavailable.load())) mask &= ~2u;
  requested.store(mask, std::memory_order_release);
}

// Runs in the centrally validated LuaManager bridge. The Lua heartbeat
// restores state on the game thread after unload or a lost native heartbeat.
inline constexpr char kScript[] = R"lua(
local ok, result = xpcall(function()
if not LuaUpdate or not Time then return false end
local name = '__RenoDXMiniSharedFacilities'
if rawget(_G, name) then return true end
local factory = CS.Beyond.Gameplay.Factory
local extension = factory.Unsafe.EntityExtensions
local getExtData = extension.GetExtData
local setVisibility = extension.SetVisibilityWithNotify
if type(getExtData) ~= 'function' then error('GetExtData is not exposed to Lua') end
if type(setVisibility) ~= 'function' then error('SetVisibilityWithNotify is not exposed to Lua') end
local manager = CS.UnityEngine.HyperGryph.ECS.EntityManager
local game = CS.Beyond.Gameplay.GameInstance
local visibility = factory.Visibility
-- The inspected setter operates on all 32 bits. Do not borrow EXTERNAL:
-- cutscenes use it. Never acquire an already-cleared bit from another mod.
local reason = visibility.EFlag.__CastFrom(1073741824)
local types = { visibility.Type.__CastFrom(1), visibility.Type.__CastFrom(2), visibility.Type.__CastFrom(4) }
local fields = { 'visibility', 'additiveMatVisibility', 'colliderVisibility' }
local owner = factory.SocialFragment.EOwner.__CastFrom(2)
local categories = { 'TravelPole', 'Battle', 'Sign', 'DepositBeacon' }
local nodeTypes = {}
for i, category in ipairs(categories) do
    local ok, nodeType = factory.FactoryUtil.GetFCNodeType(CS.Beyond.GEnums.FacBuildingType[category])
    if not ok then error('Cannot resolve shared facility type: ' .. category) end
    nodeTypes[i] = nodeType
end
local s = { mask = 0, saved = {}, categories = {}, expires = 0, nextApply = 0 }
local function enabled(mask, bit) return math.floor(mask / bit) % 2 == 1 end
local function key(entity) return tostring(entity.globalIndex) .. ':' .. tostring(entity.version) end
-- Fast-travel trackers and aiming use their own linked-pole list, independent
-- of factory mesh/collider visibility. Filter a UI-owned copy, never the brain's
-- list or the saved network links. Keep its zero-based managed-list indexing.
local travelHooks = {}
local travelPanels = setmetatable({}, { __mode = 'k' })
local travelLines = {}
local function restoreTravelLines(wanted)
    for line, target in pairs(travelLines) do
        -- Lines can be destroyed or recycled for another destination. Never
        -- restore a pooled effect that no longer belongs to our saved target.
        if IsNull(line) or line.markInvalid or not line.target:Equals(target) then
            travelLines[line] = nil
        elseif not wanted[line] then
            line.isVisible = true
            travelLines[line] = nil
        end
    end
end
local function travelHidden(logicId)
    return enabled(s.mask, 1) and not s.failure and game.player ~= nil
        and Time.realtimeSinceStartup <= s.expires and logicId ~= nil and logicId ~= 0
        and FactoryUtils.isOthersSocialBuilding(factory.FactoryUtil.GetNodeIdByLogicId(logicId))
end
local function filterTravel(panel)
    local current = panel.m_linkInfoList
    local cached = travelPanels[panel]
    local source = cached and current == cached.filtered and cached.source or current
    if not source then travelPanels[panel] = nil; restoreTravelLines({}); return end
    local excluded = {}
    local hiddenLines = {}
    for i = 0, source.Count - 1 do
        local link = source[i]
        if travelHidden(link.logicId) then
            excluded[#excluded + 1] = i
            if link.targetEntity.isValid then
                -- Excluded entries no longer reach the vanilla tracker loop,
                -- so refresh their independently managed line effects here.
                link:RefreshLine()
                local line = link.line
                if not IsNull(line) and not line.markInvalid then
                    hiddenLines[line] = true
                    if travelLines[line] and not line.target:Equals(travelLines[line]) then travelLines[line] = nil end
                    if line.isVisible then
                        travelLines[line] = line.target
                        line.isVisible = false
                    end
                end
            end
        end
    end
    restoreTravelLines(hiddenLines)
    if #excluded == 0 then
        panel.m_linkInfoList = source
        travelPanels[panel] = nil
    else
        local signature = table.concat(excluded, ',')
        if not cached or cached.source ~= source or cached.count ~= source.Count or cached.signature ~= signature then
            local filtered = CS.System.Activator.CreateInstance(source:GetType())
            local skip = 1
            for i = 0, source.Count - 1 do
                if excluded[skip] == i then skip = skip + 1 else filtered:Add(source[i]) end
            end
            cached = { source = source, filtered = filtered, count = source.Count, signature = signature }
            travelPanels[panel] = cached
        end
        panel.m_linkInfoList = cached.filtered
    end
    if travelHidden(panel.m_currentAimingLogicId) then panel.m_currentAimingLogicId = 0 end
end
local function updateTravelHooks()
    if not enabled(s.mask, 1) or s.failure then
        restoreTravelLines({})
        for panel, cached in pairs(travelPanels) do
            if panel.m_linkInfoList == cached.filtered then panel.m_linkInfoList = cached.source end
            travelPanels[panel] = nil
        end
        for i = #travelHooks, 1, -1 do
            local hook = travelHooks[i]
            if hook.class[hook.name] == hook.wrapper then
                if not hook.api.HotReplaceMethod(hook.class, hook.name, 3, hook.original, hook.info, {}) then
                    error('Cannot restore travel-pole UI method: ' .. hook.name)
                end
            end
            travelHooks[i] = nil
        end
        return
    end
    -- Panels load lazily. Retry until the real HyperLua class is available.
    if #travelHooks ~= 0 or not UIManager or not PanelId then return end
    local panel = UIManager.m_openedPanels[PanelId.PowerPoleFastTravel]
    if not panel then return end
    local class = HL.GetType(panel)
    local api = require('HyperLua')
    local names = { '_UpdateTrackers', '_BeginTravel', '_OnButtonLink', '_OnButtonLeave' }
    for _, method in ipairs(names) do
        if type(class[method]) ~= 'function' then error('Missing travel-pole UI method: ' .. method) end
    end
    for _, method in ipairs(names) do
        local original = class[method]
        local hook = { class = class, name = method, original = original, api = api, info = api.GetMethodInfo(class, method) }
        hook.wrapper = function(self, ...)
            local ok, err = pcall(filterTravel, self)
            if not ok then
                s.failure = tostring(err)
                s.mask = 0
                pcall(updateTravelHooks)
            end
            -- Also reject default-next and delayed confirmation callbacks,
            -- which can bypass the current aim target.
            if method == '_BeginTravel' and travelHidden((...)) then return end
            if method == '_OnButtonLink' and self.m_currentAimingLogicId == 0 then return end
            return original(self, ...)
        end
        travelHooks[#travelHooks + 1] = hook
        if not api.HotReplaceMethod(class, method, 3, hook.wrapper, hook.info, {}) then
            error('Cannot filter travel-pole UI method: ' .. method)
        end
    end
    filterTravel(panel)
    panel:_UpdateTrackers()
end
local function change(em, entry, data, index, hidden)
    -- GetVisibility returns only a boolean; the reason masks live in ext data.
    local state = data[fields[index]]
    -- The native setter also updates sub-renderer masks. Leave facilities
    -- with partial visibility to their existing owner until that state ends.
    if state.invisibleSubCount ~= 0 then return end
    if hidden then
        if state:GetVisible(reason) then
            entry[index] = true -- record before the call so exceptions can roll back
            setVisibility(entry.entity, em, false, reason, types[index], nil)
        end
    elseif entry[index] then
        setVisibility(entry.entity, em, true, reason, types[index], nil)
        entry[index] = nil
    end
end
local function restore(em, entry)
    -- HasEntity checks the generation, not just the recycled entity index.
    if not em:HasEntity(entry.entity) then return true end
    local data = getExtData(entry.entity, em)
    for i = 1, 3 do change(em, entry, data, i, false) end
    return not entry[1] and not entry[2] and not entry[3]
end
local function apply()
    updateTravelHooks()
    -- LuaManager ticks before login finishes and during teardown. The native
    -- current-map search dereferences GameInstance.player to obtain roleId.
    -- Do not query ECS or discard pending restoration while the player is absent.
    if not game.player then return end
    local em = manager.GetGameplayEntityManager()
    -- A replacement ECS world may recycle entity IDs. Never carry ownership
    -- of a visibility reason into that new world.
    if s.manager and not em:Equals(s.manager) then s.saved = {}; s.categories = {} end
    s.manager = em
    local profile = s.profile
    local clock = profile and (CS.UnityEngine.Time or Time)
    local started = profile and (clock.realtimeSinceStartupAsDouble or clock.realtimeSinceStartup)
    local searched, classified = started, started
    local wanted, categories = {}, {}
    if s.mask ~= 0 and not s.failure then
        -- GameAction now converts this query to List<UnitId>. Visibility and
        -- restoration require the original generation-bearing ECS entities.
        local remote = game.remoteFactoryManager
        if not remote then return end
        local entities = remote:GetLogicSocialEntityInCurMap(em, owner, nil)
        if profile then searched=clock.realtimeSinceStartupAsDouble or clock.realtimeSinceStartup end
        if entities then
            for i = 0, entities.Count - 1 do
                local entity = entities[i]
                if em:HasEntity(entity) then
                    local id = key(entity)
                    local category = s.categories[id]
                    if category == nil then
                        category = 0
                        for j, nodeType in ipairs(nodeTypes) do
                            if factory.EntityExtensions.IsNodeType(entity, nodeType) then category = j; break end
                        end
                    end
                    categories[id] = category
                    if category ~= 0 and enabled(s.mask, 2 ^ (category - 1)) then
                        wanted[id] = s.saved[id] or { entity = entity, battle = category == 2 }
                    end
                end
            end
        end
    end
    if profile then classified=clock.realtimeSinceStartupAsDouble or clock.realtimeSinceStartup end
    s.categories = categories -- Prune departed entities; world and generation are part of the cache identity.
    -- Restore deselections before applying new ones; never retain native pointers.
    local restoreError
    for id, entry in pairs(s.saved) do
        if not wanted[id] then
            local ok, done = pcall(restore, em, entry)
            if ok and done then s.saved[id] = nil elseif not ok then restoreError = done end
        end
    end
    if restoreError then error(restoreError) end
    for id, candidate in pairs(wanted) do
        local entry = s.saved[id]
        if not entry then entry = candidate; s.saved[id] = entry end
        local data = getExtData(entry.entity, em)
        for i = 1, 3 do change(em, entry, data, i, true) end
    end
    if profile then
        local finished=clock.realtimeSinceStartupAsDouble or clock.realtimeSinceStartup
        profile.count=profile.count+1
        profile.search=profile.search+searched-started
        profile.classify=profile.classify+classified-searched
        profile.visibility=profile.visibility+finished-classified
        profile.peak=math.max(profile.peak,finished-started)
    end
end
local function report()
    local p=s.profile
    if not p or p.count==0 then return end
    print(string.format('Endfield perf facilities | count=%d search_avg_ms=%.4f classify_avg_ms=%.4f visibility_avg_ms=%.4f max_ms=%.4f',
        p.count,p.search*1000/p.count,p.classify*1000/p.count,p.visibility*1000/p.count,p.peak*1000))
    p.count=0;p.search=0;p.classify=0;p.visibility=0;p.peak=0;p.nextReport=Time.realtimeSinceStartup+5
end
local function guardedApply()
    -- The native heartbeat and TailTick share one deadline. A settings change
    -- bypasses it; an unchanged heartbeat only renews the lease.
    s.nextApply = Time.realtimeSinceStartup + 0.25
    local ok, err = xpcall(apply, debug.traceback)
    if not ok then
        s.failure = tostring(err)
        print('RenoDX shared facilities: ' .. s.failure)
        s.mask = 0
        -- Keep the cleanup callback alive even if a transient restore fails.
        pcall(apply)
    end
end
function s.set(mask, capture)
    if s.capture ~= (capture or 0) then
        report()
        s.capture=capture or 0
        s.profile=s.capture~=0 and {count=0,search=0,classify=0,visibility=0,peak=0,nextReport=Time.realtimeSinceStartup+5} or nil
    end
    if s.failure then return false, s.failure end
    local changed = s.mask ~= mask
    s.mask = mask
    s.expires = Time.realtimeSinceStartup + 2
    if changed or Time.realtimeSinceStartup >= s.nextApply then guardedApply() end
    if s.failure then return false, s.failure end
    if s.profile and Time.realtimeSinceStartup>=s.profile.nextReport then report() end
    local blocked = {}
    if game.player then
        for _, entry in pairs(s.saved) do
            if entry.battle and entry[1] then
                blocked[#blocked + 1] = string.format('%u:%u', entry.entity.globalIndex, entry.entity.version)
            end
        end
    end
    return true, nil, table.concat(blocked, ',')
end
rawset(_G, name, s)
s.callback = LuaUpdate:Add('TailTick', function()
    local now = Time.realtimeSinceStartup
    if now < s.nextApply then return end
    if now > s.expires then s.mask = 0 end
    guardedApply()
    if s.mask == 0 and next(s.saved) == nil then
        LuaUpdate:Remove(s.callback)
        if not s.failure and rawget(_G, name) == s then rawset(_G, name, nil) end
    end
end)
return true
end, debug.traceback)
if not ok then print('RenoDX shared facilities: ' .. tostring(result)) end
if not ok then return false, tostring(result) end
return result
)lua";
}  // namespace endfield::shared_facilities
