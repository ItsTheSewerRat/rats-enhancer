#pragma once

#include <string>

namespace endfield::tracker {
// Read-only getters used by AdventureDaily, AdventureRacingDungeon and MoneyCell.
// Hex strings preserve localized UTF-8 through the existing ASCII Lua bridge.
inline constexpr char kSnapshotScript[] = R"lua(
local ok, result = pcall(function()
    if not GameInstance or not GameInstance.player or not Utils or not DateTimeUtils then
        local depots=rawget(_G,'__renodxTrackerDepots')
        if depots then depots.manager:Unregister(depots.key);_G.__renodxTrackerDepots=nil end
        local trial=rawget(_G,'__renodxTrackerTrial')
        if trial then trial.manager:Unregister(trial.key);trial.manager:Unregister(trial.clearKey);_G.__renodxTrackerTrial=nil end
        local events=rawget(_G,'__renodxTrackerEvents')
        if events then
            for _,key in ipairs(events.keys) do events.manager:Unregister(key) end
            _G.__renodxTrackerEvents=nil
        end
        _G.__renodxTrackerSettlements = nil
        _G.__renodxTrackerGathering = nil
        _G.__renodxTrackerText = nil
        return ''
    end
    local player = GameInstance.player
    local account = tostring(player.roleId)
    -- Pure text transforms are safe to reuse even for live labels: the complete
    -- source string is the key. Bound memory and reset across sessions/tables.
    local textCache = rawget(_G, '__renodxTrackerText')
    if not textCache or textCache.player ~= player or textCache.account ~= account or textCache.tables ~= Tables then
        textCache = {player=player,account=account,tables=Tables,hex={},plain={},count=0}
        _G.__renodxTrackerText = textCache
    end
    local function hex(value)
        value = tostring(value)
        local cached = textCache.hex[value]
        if cached then return cached end
        if textCache.count >= 4096 then textCache.hex={};textCache.plain={};textCache.count=0 end
        cached = value:gsub('.', function(c) return string.format('%02x', string.byte(c)) end)
        textCache.hex[value]=cached;textCache.count=textCache.count+1
        return cached
    end
    local clock = CS and CS.UnityEngine and CS.UnityEngine.Time
    -- Return between batches instead of suspending the game's Lua/native call
    -- stack. A batch contains plain IDs; all managed iterators finish locally.
    local function lookup(values, id)
        if values.TryGetValue then
            local found,value=values:TryGetValue(id)
            return found and value or nil
        end
        return values[id]
    end
    local deadline
    local function batch(ids, visit, finish)
        local cursor=0
        local advance
        advance=function()
            for _=1,8 do
                cursor=cursor+1
                if cursor>#ids then
                    if finish then finish() end
                    return
                end
                visit(ids[cursor])
                if deadline and clock.realtimeSinceStartupAsDouble>=deadline then break end
            end
            return advance
        end
        return advance
    end
    local dailyReset, weeklyReset = Utils.getNextCommonServerRefreshTime(), Utils.getNextWeeklyServerRefreshTime()
    local now = DateTimeUtils.GetCurrentTimestampBySeconds()
    -- Subscribe to the same data notifications as the native daily/mission/BP
    -- panels. Callbacks only invalidate; getters stay in the bounded queue.
    local events=rawget(_G,'__renodxTrackerEvents')
    local subscriptionsChanged=false
    if events then
        for name in pairs(events.missing) do
            if MessageConst and MessageConst[name]~=nil then subscriptionsChanged=true;break end
        end
    end
    if events and (events.player~=player or events.account~=account or events.reset~=dailyReset
        or events.tables~=Tables or events.manager~=MessageManager or events.mission~=player.mission
        or events.bp~=player.battlePassSystem or events.adventure~=player.adventure
        or events.map~=player.mapManager or events.doodad~=player.doodadSystem
        or events.ship~=player.spaceship or events.activity~=player.activitySystem or events.shop~=player.shopSystem
        or events.inventory~=player.inventory
        or events.constants~=MessageConst or subscriptionsChanged) then
        for _,key in ipairs(events.keys) do events.manager:Unregister(key) end
        _G.__renodxTrackerEvents=nil;events=nil
    end
    if not events and MessageManager and MessageConst then
        events={player=player,account=account,reset=dailyReset,tables=Tables,manager=MessageManager,
            mission=player.mission,bp=player.battlePassSystem,adventure=player.adventure,
            map=player.mapManager,doodad=player.doodadSystem,ship=player.spaceship,
            activity=player.activitySystem,shop=player.shopSystem,inventory=player.inventory,
            constants=MessageConst,missing={},keys={},revision={daily=0,battlepass=0,gathering=0,events=0,shops=0,growth=0,cabins=0,reception=0,resources=0},enabled={},entries={}}
        _G.__renodxTrackerEvents=events
        for group,names in pairs({
            events={'ON_ACTIVITY_UPDATED','ON_CONDITIONAL_MULTI_STAGE_UPDATE','ON_CONDITIONAL_MULTI_STAGE_PROGRESS_CHANGE',
                'ON_CONDITIONAL_MULTI_STAGE_TASK_PROGRESS_CHANGE','ON_ACHIEVEMENT_UPDATE','ON_SHOP_REFRESH','ON_BUY_ITEM_SUCC',
                'ON_SHOP_GOODS_CONDITION_SYNC','ON_SYSTEM_UNLOCK_CHANGED','ON_UI_PANEL_OPENED'},
            shops={'ON_SHOP_REFRESH','ON_BUY_ITEM_SUCC','ON_SHOP_FREQUENCY_LIMIT_CHANGE','ON_SHOP_GOODS_MANUAL_REFRESH','ON_SYSTEM_UNLOCK_CHANGED'},
            growth={'ON_SPACESHIP_GROW_CABIN_MODIFY','ON_SPACESHIP_GROW_CABIN_BREED','ON_SPACESHIP_ASSIST_DATA_MODIFY','SPACESHIP_ON_SYNC_ROOM_STATION','ON_CHANGE_SPACESHIP_DOMAIN_ID'},
            cabins={'ON_SPACESHIP_MANUFACTURING_STATION_SYNC','ON_SPACESHIP_MANUFACTURING_STATION_COLLECT','ON_SPACESHIP_ASSIST_DATA_MODIFY','SPACESHIP_ON_SYNC_ROOM_STATION','ON_CHANGE_SPACESHIP_DOMAIN_ID'},
            reception={'ON_SPACESHIP_CLUE_INFO_CHANGE','SPACESHIP_ON_SYNC_ROOM_STATION','ON_CHANGE_SPACESHIP_DOMAIN_ID'},
            resources={'ON_STAMINA_CHANGED'},
            gathering={'ON_DOODAD_GROUP_DATA_CHANGE','ON_MAP_MARK_RUNTIME_DATA_CHANGED','ON_MAP_MARK_RUNTIME_DATA_MODIFY'},
            daily={'ON_ADVENTURE_TASK_MODIFY','ON_DAILY_ACTIVATION_MODIFY','ON_SYNC_ALL_MISSION','ON_MISSION_STATE_CHANGE'},
            battlepass={'ON_BATTLE_PASS_SEASON_UPDATE','ON_BATTLE_PASS_LEVEL_UPDATE','ON_BATTLE_PASS_TRACK_UPDATE',
                'ON_BATTLE_PASS_TASK_UPDATE','ON_BATTLE_PASS_TASK_BASIC_INFO_UPDATE','ON_BATTLE_PASS_TASK_READ_UPDATE',
                'ON_BATTLE_PASS_TAKE_REWARD_RESPONSE'}
        }) do
            local available=true
            for _,name in ipairs(names) do if MessageConst[name]==nil then available=false;events.missing[name]=true end end
            if available then
                local first=#events.keys
                local registered=pcall(function()
                    for _,name in ipairs(names) do
                        local key=assert(MessageManager:Register(MessageConst[name],function()
                            events.revision[group]=events.revision[group]+1
                            if group=='gathering' and name~='ON_DOODAD_GROUP_DATA_CHANGE' then events.mapRevision=(events.mapRevision or 0)+1 end
                        end))
                        events.keys[#events.keys+1]=key
                    end
                end)
                if registered then events.enabled[group]=true
                else
                    for i=#events.keys,first+1,-1 do events.manager:Unregister(events.keys[i]);events.keys[i]=nil end
                end
            end
        end
        if MessageConst.ON_SWITCH_LANGUAGE then
            events.keys[#events.keys+1]=MessageManager:Register(MessageConst.ON_SWITCH_LANGUAGE,function()
                for group,revision in pairs(events.revision) do events.revision[group]=revision+1 end
                events.languageDirty=true
            end)
        end
    end
    if events and events.languageDirty then
        textCache.daily=nil;textCache.battlepass=nil;textCache.missions=nil
        _G.__renodxTrackerGathering=nil;events.languageDirty=nil
    end
    if events and events.missionRevision~=events.revision.daily then
        textCache.missions=nil;events.missionRevision=events.revision.daily
    end
    local lines = {string.format('T\t%.0f\t%.0f\t%.0f', now,
        Utils.getNextCommonServerRefreshTime(), Utils.getNextWeeklyServerRefreshTime())}
    if player.roleId then lines[#lines + 1] = 'A\t' .. hex(player.roleId) end
    local hasSeasonEnd, seasonEnd = pcall(function()
        if BattlePassUtils.CheckBattlePassSeasonValid() then
            return player.battlePassSystem.seasonData.closeTime
        end
    end)
    if hasSeasonEnd and type(seasonEnd) == 'number' and seasonEnd > 0 then
        lines[#lines + 1] = string.format('C\tbattlepass\t%.0f', seasonEnd)
    end
    local function row(group, id, name, current, target, state, nextTime, refill, detail, order, region)
        assert(type(current) == 'number' and current == current and current >= 0 and current < math.huge,
            group .. ': invalid current progress')
        assert(type(target) == 'number' and target == target and target >= 0 and target < math.huge,
            group .. ': invalid target progress')
        local rawName = tostring(name)
        local plainName = textCache.plain[rawName]
        if not plainName then
            if textCache.count >= 4096 then textCache.hex={};textCache.plain={};textCache.count=0 end
            plainName=rawName:gsub('<[^>]+>', '')
            textCache.plain[rawName]=plainName;textCache.count=textCache.count+1
        end
        assert(id ~= nil and tostring(id) ~= '' and name ~= nil and plainName ~= '',
            group .. ': missing row identity or label')
        lines[#lines + 1] = table.concat({detail and 'D' or 'R', group, hex(id), hex(plainName),
            (string.format('%.17g', current):gsub(',', '.')), (string.format('%.17g', target):gsub(',', '.')),
            string.format('%.0f', state), string.format('%.0f', nextTime or 0), string.format('%.0f', refill or 0)}, '\t') .. (order and ('\t' .. string.format('%.0f', order)) or '')
        if region and Tables.domainDataTable[region] then
            lines[#lines+1]=table.concat({'G',group,hex(id),hex(region),hex(Tables.domainDataTable[region].domainName)}, '\t')
        end
    end
    local providers={}
    local function section(group, fn)
        local key=#providers+1
        local revision=events and events.revision[group]
        if (group=='daily' or group=='battlepass' or group=='gathering' or group=='events' or group=='shops'
            or group=='growth' or group=='cabins' or group=='reception' or group=='resources') and not (events and events.enabled[group]) then
            fn=function() error('Live update events unavailable: '..group,0) end
        end
        local cached=revision and events.entries[key]
        if cached and cached.revision==revision and now<cached.refresh then
            providers[key]={group=group,run=function()
                for _,line in ipairs(cached.lines) do lines[#lines+1]=line end
            end}
        else
            providers[key]={group=group,run=fn,cacheKey=revision and key,revision=revision}
        end
    end
    section('daily', function()
        local data = player.adventure.adventureBookData
        local metadata=textCache.daily
        if not metadata or metadata.tasks~=Tables.adventureTaskTable or metadata.rewards~=Tables.dailyActivationRewardTable
            or now>=metadata.refresh then
            metadata={tasks=Tables.adventureTaskTable,rewards=Tables.dailyActivationRewardTable,maximum=0,entries={},refresh=now+30}
            for _, reward in pairs(metadata.rewards) do

                metadata.maximum=math.max(metadata.maximum,reward.activation)
            end
            for id,cfg in pairs(metadata.tasks) do

                if cfg.taskType==GEnums.AdventureTaskType.Daily then metadata.entries[#metadata.entries+1]={id=id,cfg=cfg} end
            end
            textCache.daily=metadata
        end
        local maxActivation = metadata.maximum
        local activation = data.dailyActivation
        if data.dailyActivation < maxActivation then
            for _,entry in ipairs(metadata.entries) do

                local found, task = data.adventureTasks:TryGetValue(entry.id)
                if found and task then
                    if task.isComplete and not task.isRewarded then
                        activation = activation + UIUtils.getRewardFirstItem(entry.cfg.rewardId).count
                    end
                    row('daily', entry.id, entry.cfg.taskDesc, task.progress, task.targetProgress,
                        task.isRewarded and 2 or (task.isComplete and 3 or 0), 0, 0, true)
                end
            end
        end
        activation = math.min(activation, maxActivation)
        row('daily', 'activation', 'Daily Activity', activation, maxActivation,
            data.dailyRewardedActivation >= maxActivation and 2 or (activation >= maxActivation and 1 or 0))
    end)
    section('daily', function()
        local system = player.mission
        local states = CS.Beyond.Gameplay.MissionSystem.MissionState
        -- Only cache negative name classification. Daily progress and visibility
        -- stay live; state/acceptance changes invalidate negatives immediately.
        local previous=textCache.missions
        if not previous or previous.system~=system or previous.reset~=dailyReset then
            previous={entries={}}
        end
        local nextEntries={}
        local ids={}
        for id in pairs(system.missions) do ids[#ids+1]=id end
        return batch(ids, function(id)
            local data=lookup(system.missions,id)
            if not data then return end

            local state = data.missionState
            local complete = state == states.Completed
            local accepted = tonumber(data.acceptTime) or 0
            if accepted > 1e11 then accepted = accepted / 1000 end
            if state == states.Processing or (complete and accepted >= dailyReset - 86400) then
                local cached=previous.entries[id]
                if cached and cached.state==state and cached.accepted==accepted and now<cached.refresh then
                    nextEntries[id]=cached
                    return
                end
                local info = system:GetMissionInfo(id)
                if info and info.isVisible then
                    local name = info.missionName:GetText():gsub('<[^>]+>', '')
                    -- No public client accessor for the server-selected daily mission ID.
                    local daily = name:match('^Daily%s*:') or name:find('\230\151\165\229\184\184\239\188\154', 1, true) == 1
                        or name:find('\230\175\143\230\151\165\239\188\154', 1, true) == 1
                    if daily then
                        row('daily', 'dailyquest:' .. id, name, complete and 1 or 0, 1, complete and 2 or 0, dailyReset)
                    elseif name~='' then
                        nextEntries[id]={state=state,accepted=accepted,refresh=now+30}
                    end
                end
            end
        end, function()
            textCache.missions={system=system,reset=dailyReset,entries=nextEntries}
        end)
    end)
    section('echoes', function()
        local system = player.seasonTowerSystem
        if system.currentSeasonId <= 0 or system.currentWeekId <= 0 then return end
        local cfg = Tables.seasonTowerTable[system.currentSeasonId].weeks[system.currentWeekId]
        local deadline = system.weekEndTime
        if deadline <= now then return end
        local id = 'echoes:' .. system.currentSeasonId .. ':' .. system.currentWeekId
        local stars, maximum = 0, 0
        for _, levelId in pairs(cfg.includeGameIdList) do

            local found, record = system.weekRecord.levelRecords:TryGetValue(levelId)
            local count = found and record.starNum or 0
            maximum, stars = maximum + 3, stars + count -- Native HUD has three stars per group.
            row('echoes', id .. ':' .. levelId, Tables.gameMechanicGroupTable[levelId].gameGroupName,
                count, 3, count >= 3 and 3 or 0, deadline)
        end
        row('echoes', id .. ':cycle', cfg.weekShowName, stars, maximum, 0, deadline, 0, true)
    end)
    section('events', function()
        for _, activity in cs_pairs(player.activitySystem:GetAllActivities()) do

            local found, cfg = Tables.activityTable:TryGetValue(activity.id)
            local weekly = Tables.activityWeeklyTaskMileStoneTable:TryGetValue(activity.id)
            if found and activity.endTime and activity.endTime > now and ActivityUtils.isActivityUnlocked(activity.id)
                and not weekly then
                local id, deadline = tostring(activity.id), activity.endTime
                -- Same server-owned flag used by the native All Claimed banner.
                local claimed = activity.receiveAllReward
                local shopDeadline = 0
                local hasFormula, formula = Tables.activityLimitedFormulaTable:TryGetValue(id)
                if hasFormula then
                    local stages = Tables.activityConditionalMultiStageTable[id]
                    local productionEnd = Utils.getTimeIdOpenTimeStamp(stages.stageList[formula.endStageId].timeId)
                    if productionEnd > now then shopDeadline, deadline = deadline, productionEnd end
                end
                local function component(key, fn)
                    local start = #lines
                    local ok, reason = pcall(fn)
                    if not ok then
                        while #lines > start do table.remove(lines) end
                        row('events', id .. ':' .. key, 'Progress unavailable: ' .. key .. ' - ' .. tostring(reason):sub(1, 256), 0, 0, 7, deadline, 0, true)
                    end
                end
                component('tasks', function()
                    local hasTasks, tasks = Tables.activityConditionalMultiStageTaskConfigTable:TryGetValue(id)
                    if not hasTasks then return end
                    local states = GEnums.ActivityConditionalTaskState
                    for taskId in pairs(activity.taskDataDict or tasks.TaskConfigMap) do

                        local task = tasks.TaskConfigMap[taskId]
                        local data = activity:GetTaskData(taskId)
                        if data then
                            local status = states.__CastFrom(data.Status)
                            do
                                local current, target = 0, 0
                                if task.isToggle then target = 1
                                else
                                    for _, conditionId in pairs(task.completeConditionId) do

                                        target = target + Tables.activityConditionalMultiStageTaskCompleteConditionTable[conditionId].progressToCompare
                                        if status == states.Unlocked and data.Conditions then
                                            local hasValue, value = data.Conditions.Values:TryGetValue(conditionId)
                                            current = current + (hasValue and value or 0)
                                        end
                                    end
                                end
                                local claimed, claimable = status == states.Rewarded, status == states.Completed
                                row('events', id .. ':task:' .. taskId, task.desc,
                                    (claimed or claimable) and target or current, target,
                                    claimed and 2 or claimable and 1 or 0, deadline, 0, true)
                            end
                        end
                    end
                end)
                component('medals', function()
                    local medalIds = {}
                    local hasMedal, association = Tables.activityAchievementDataTable:TryGetValue(id)
                    if hasMedal and association.achievementId and association.achievementId ~= '' then
                        medalIds[association.achievementId] = true
                    end
                    -- Native event controllers sometimes capture medal IDs directly instead
                    -- of registering a common-table association. Inspect loaded closures only;
                    -- never execute a panel or match display names/ID prefixes.
                    local controller = cfg.panelId and rawget(_G, cfg.panelId .. "Ctrl")
                    -- Module environments do not necessarily export their class through _G.
                    -- HL.GetType closes over the actual loaded-class registry.
                    if not controller and cfg.panelId and HL and type(HL.GetType) == 'function'
                        and debug and type(debug.getupvalue) == 'function' then
                        for i = 1, 32 do

                            local name, registry = debug.getupvalue(HL.GetType, i)
                            if not name then break end
                            if name == "HyperLuaClasses" and type(registry) == 'table' then
                                controller = registry[cfg.panelId .. "Ctrl"]
                                break
                            end
                        end
                    end
                    if controller and debug and type(debug.getupvalue) == 'function' then
                        local visited, budget = {}, 128
                        local function inspect(fn, depth)
                            if type(fn) ~= 'function' or visited[fn] or depth > 8 or budget <= 0 then return end
                            visited[fn], budget = true, budget - 1
                            for i = 1, 128 do

                                local name, value = debug.getupvalue(fn, i)
                                if not name then break end
                                if type(value) == 'string' then
                                    local valid = Tables.achievementTable:TryGetValue(value)
                                    if valid then medalIds[value] = true end
                                elseif type(value) == 'function' then inspect(value, depth + 1) end
                            end
                        end
                        inspect(controller.OnCreate, 0)
                        inspect(controller.OnShow, 0)
                    end
                    for medalId in pairs(medalIds) do

                        local hasDefinition, medal = Tables.achievementTable:TryGetValue(medalId)
                        if hasDefinition then
                            local obtained, data = player.achievementSystem.achievementData.achievementInfos:TryGetValue(medalId)
                            local normal = obtained and data.level >= medal.initLevel
                            if not normal then claimed = false end
                            row('events', id .. ':medal:' .. medalId, 'Normal Medal', normal and 1 or 0, 1, normal and 2 or 0, deadline, 0, true)
                            if medal.canBePlated then
                                local trimmed = obtained and data.isPlated
                                if not trimmed then claimed = false end
                                row('events', id .. ':trimmed:' .. medalId, 'Trimmed Medal', trimmed and 1 or 0, 1, trimmed and 2 or 0, deadline, 0, true)
                            end
                        end
                    end
                end)
                component('shop', function()
                    local shopSystem = player.shopSystem
                    for shopGroupId, association in pairs(Tables.ActivityShopAdditionalTable) do

                        if association.activityId == id then
                            local group = shopSystem:GetShopGroupData(shopGroupId)
                            for _, shopId in pairs(group.shopIdList) do

                                local total, sold = 0, 0
                                local shop = shopSystem:GetShopData(shopId)
                                for goodsId in pairs(shop.goodsDic) do

                                    local remaining = shopSystem:GetRemainCountByGoodsId(shopId, goodsId)
                                    -- Unlimited exchanges cannot sell out; locked limited stock still counts.
                                    if remaining >= 0 then
                                        total = total + 1
                                        if remaining == 0 then sold = sold + 1 end
                                    end
                                end
                                if total > 0 then
                                    row('events', id .. ':shop:' .. shopId, 'Limited Shop Stock', sold, total,
                                        sold == total and 2 or 0, deadline, 0, true)
                                end
                            end
                        end
                    end
                end)
                row('events', id, cfg.name, claimed and 1 or 0, 1,
                    claimed and 2 or type(claimed) == 'boolean' and 0 or 7, deadline, shopDeadline)
            end
        end
    end)
    section('weekly', function()
        for id, cfg in pairs(Tables.activityWeeklyTaskMileStoneTable) do

            local activity = player.activitySystem:GetActivity(id)
            if activity and ActivityUtils.isActivityUnlocked(id) then
                local maximum, reached, count = 0, 0, 0
                for _, milestone in pairs(cfg.mileStones) do

                    maximum = math.max(maximum, milestone.score)
                    count = count + 1
                    if activity.score >= milestone.score then reached = reached + 1 end
                end
                row('weekly', 'milestones:' .. id, 'Weekly milestones', reached, count,
                    reached >= count and 3 or 0, 0, 0, true)
                row('weekly', id, 'Weekly Routine', activity.score, maximum,
                    maximum > 0 and activity.score >= maximum and 3 or 0)
                if activity.score < maximum then
                    for taskId, task in pairs(activity.taskInfo) do

                        local found, taskCfg = Tables.activityWeeklyTaskTable:TryGetValue(taskId)
                        if found then
                            local target = math.floor(taskCfg.progressToCompare * taskCfg.displayFactor + 1e-6)
                            local complete = task.Item1 >= GEnums.ActivityConditionalStageState.Completed:GetHashCode()
                            row('weekly', id .. ':' .. taskId, string.format(taskCfg.desc, target),
                                complete and target or math.floor(task.Item2 * taskCfg.displayFactor + 1e-6),
                                target, complete and 3 or 0, 0, 0, true)
                        end
                    end
                end
            end
        end
    end)
    -- Same depot and instance expiry fields as StaminaPopUpCtrl._UpdateItemData.
    -- Keep this independent so an inventory error cannot erase Weekly Routine.
    section('weekly', function()
        local inventory = player.inventory
        local kind = GEnums.ItemValuableDepotType.CommercialItem
        local remaining, expiry = 0, 0
        if inventory.valuableDepots:ContainsKey(kind) then
            local depot = inventory.valuableDepots[kind]:GetOrFallback(CS.Beyond.Gameplay.Scope.Create(GEnums.ScopeName.Main))
            if depot then
                for _, item in pairs(depot.instItems) do

                    local ts = item.instData.expireTs
                    if Tables.recoverApItemTable[item.id] and item.count > 0 and ts > now
                        and ts <= Utils.getNextWeeklyServerRefreshTime() then
                        remaining = remaining + item.count
                        expiry = expiry == 0 and ts or math.min(expiry, ts)
                    end
                end
            end
        end
        row('weekly', 'boosters', 'Weekly Sanity Boosters', remaining, 1, remaining > 0 and 0 or 3, expiry)
    end)
    section('swordmancy', function()
        local trial = player.simulationTrainingSystem
        if trial.curLevel <= 0 then return end
        local events=rawget(_G,'__renodxTrackerTrial')
        if not events or events.player~=player or events.account~=account or events.reset~=dailyReset then
            if events then events.manager:Unregister(events.key);events.manager:Unregister(events.clearKey) end
            events={player=player,account=account,reset=dailyReset,manager=MessageManager,abandons=0,clears=0}
            events.key=MessageManager:Register(MessageConst.ON_SIMULATION_TRAINING_GIVE_UP,function()
                if GameInstance.player==player and tostring(player.roleId)==account
                    and Utils.getNextCommonServerRefreshTime()==dailyReset then events.abandons=events.abandons+1 end
            end)
            events.clearKey=MessageManager:Register(MessageConst.ON_SIMULATION_TRAINING_BATTLE_COMPLETE,function()
                if GameInstance.player==player and tostring(player.roleId)==account
                    and Utils.getNextCommonServerRefreshTime()==dailyReset and not trial.deadInGame then
                    events.clears=events.clears+1
                end
            end)
            _G.__renodxTrackerTrial=events
        end
        local maximum = Tables.simulationTrainingConst.playTimesLimit
        row('swordmancy', 'daily', 'Trial of Swordmancy', events.clears, maximum, 0,0,events.abandons)
    end)
    section('resources', function()
        local current, maximum = player.inventory.curStamina, player.inventory.maxStamina
        row('resources', 'sanity', 'Sanity', current, maximum, current >= maximum and 4 or 0,
            current < maximum and now + math.max(0, Utils.fullStaminaRecoverLeftTime()) or 0)
    end)
    section('archery', function()
        local data=player.typhoeaArcherySystem.archeryData
        if data.lv <= 0 then return end
        local total=data.perLevelStarCount
        local stars=math.max(0,math.min(total,data.dailyStarCount-(data.lv-1)*total))
        row('archery','daily','Daily Training',stars,total,stars>=total and 3 or 0)
    end)
    section('monitoring', function()
        local system=player.kiteStationSystem
        local states=CS.Proto.KITE_STATION_ENTRUST_TASK_STATUS
        local stations=system:GetKiteStationMapList()
        for i=0,stations.Count-1 do

            local stationId=stations[i].Item1
            local data=system:GetKiteStationDataByInstId(stationId)
            if data.level>0 then
                local cfg=Tables.kiteStationLevelTable[stationId]
                local capacity=cfg.list[data.level].entrustSlotCnt
                -- GetEntrustIdx clears a shared list retained by the native menu.
                -- The integer level lookup returns -1 for absent tasks; querying their
                -- enum state directly throws in XLua before Lua can inspect it.
                local available,active=0,0
                for taskIndex,task in pairs(Tables.kiteStationEntrustTasksTable[stationId].list) do

                    local state=system:GetEntrustLevel(stationId,taskIndex)>=0 and system:GetEntrustState(stationId,taskIndex) or -1
                    assert(state==-1 or state==states.Create or state==states.Processing or state==states.Completed,'Monitoring mission state unavailable')
                    if state==states.Create or state==states.Processing then
                        if state==states.Create then available=available+1 else active=active+1 end
                        row('monitoring',stationId .. ':' .. tostring(taskIndex),task.name,0,1,
                            state==states.Create and 1 or 0,0,0,true)
                    end
                end
                assert(capacity>0 and available+active<=capacity,'Invalid monitoring slot count')
                row('monitoring',stationId,cfg.name,available+active,capacity,available+active>0 and 0 or 3,
                    available+active<capacity and math.max(0,data.nextRefreshTimeStamp) or 0,
                    available,false,active,cfg.domainId)
            end
        end
    end)
    section('cabins', function()
        local ship=player.spaceship
        assert(not ship.isViewingFriend,'Own Dijiang data unavailable while visiting a friend')
        local rooms=ship:GetRoomsWithSort()
        for i=0,rooms.Count-1 do

            local room=rooms[i]
            if room.type==GEnums.SpaceshipRoomType.ManufacturingStation then
                local item,count=ship:GetManufacturingStationProduct(room.id)
                local name=SpaceshipUtils.getFormatCabinSerialNum(room.id,room.serialNum)
                local formulaId=ship:GetManufacturingStationRemainFormulaId(room.id)
                local nextTime=0
                if formulaId and formulaId~='' then
                    local formula=Tables.spaceshipManufactureFormulaTable[formulaId]
                    name=name .. ' - ' .. Tables.itemTable[formula.outcomeItemId].name
                    local rate=ship:GetRoomProduceRate(room.id,formula.roomAttrType)
                    if rate>0 and ship:IsManufacturingStateProducing(room.id) and ship:GetManufacturingStationRemainProduceCount(room.id)>0 then
                        local progress=ship:GetManufacturingStationCurProgress(room.id)+(now-ship:GetManufacturingStationLastSyncTime(room.id))*rate
                        nextTime=now+math.ceil(math.max(0,formula.totalProgress-progress)/rate)
                    end
                elseif item and item~='' and count>0 then name=name .. ' - ' .. Tables.itemTable[item].name end
                row('cabins',room.id,name,count,1,count>0 and 4 or (nextTime>0 and 5 or 6),nextTime)
            end
        end
    end)
    section('reception', function()
        local ship=player.spaceship
        assert(not ship.isViewingFriend,'Own Dijiang data unavailable while visiting a friend')
        local found=ship:TryGetRoom(Tables.spaceshipConst.guestRoomClueExtensionId)
        if not found then return end
        local data=assert(ship:GetClueData(),'Reception clue data unavailable')
        local total=Tables.spaceshipConst.spaceshipGuestRoomClueTypeTotalCount
        local available=0
        for i=1,total do

            local placed=ship:GetSpaceshipRoomClueDataByCluePlaceIndex(i)
            if (placed and (placed.expireTs==0 or placed.expireTs>now)) or ship:CheckClueCanPlaceByIndex(i) then available=available+1 end
        end
        local state=ship:CheckClueCollectionState()
        local waiting=state==CS.Beyond.Gameplay.SpaceshipClueState.WaitingPrice
        local exchanging=ship:CheckClueCollectionIsExchangeState()
        row('reception',Tables.spaceshipConst.guestRoomClueExtensionId,'Clue exchange',available,total,
            waiting and 4 or (exchanging and 5 or (available>=total and 1 or 0)),
            exchanging and data.infoExchangeExpireTs or 0)
    end)
    section('growth', function()
        local ship=player.spaceship
        assert(not ship.isViewingFriend,'Own Dijiang data unavailable while visiting a friend')
        local rooms=ship:GetRoomsWithSort()
        for i=0,rooms.Count-1 do

            local room=rooms[i]
            if room.type==GEnums.SpaceshipRoomType.GrowCabin then
                for boxId,box in pairs(ship:GetGrowCabinBoxes(room.id)) do

                    local name=SpaceshipUtils.getFormatCabinSerialNum(room.id,room.serialNum) .. ' / Slot ' .. tostring(boxId+1)
                    local state,nextTime=6,0
                    if box.hasFormula then
                        local formula=Tables.spaceshipGrowCabinFormulaTable[box.scdMsg.RecipeId]
                        name=name .. ' - ' .. Tables.itemTable[formula.outcomeItemId].name
                        state=box.scdMsg.IsReady and 4 or 5
                        local rate=ship:GetRoomProduceRate(room.id,formula.roomAttrType)
                        if state~=4 and rate>0 and ship:IsGrowCabinBoxStateProducing(room.id,boxId) then
                            local progress=box.scdMsg.Progress+(now-box.lastSyncTime)*rate
                            nextTime=now+math.ceil(math.max(0,formula.totalProgress-progress)/rate)
                        end
                    end
                    row('growth',room.id .. ':' .. tostring(boxId),name,state==4 and 1 or 0,1,state,nextTime)
                end
            end
        end
    end)
    section('battlepass', function()
        if not BattlePassUtils.CheckBattlePassSeasonValid() then return end
        local bp = player.battlePassSystem
        local season = Tables.battlePassSeasonTable[bp.seasonData.seasonId]
        local level = bp.levelData.currLevel
        row('battlepass', 'level', 'Level', math.min(level, season.maxLevel), season.maxLevel,
            level >= season.maxLevel and 3 or 0)
        if level >= season.maxLevel then
            local found, nextLevel = Tables.battlePassLevelTable[season.levelGroupId].levelInfos:TryGetValue(season.maxLevel + 1)
            if found and nextLevel.levelExp > 0 then
                local repeats = math.floor(bp.levelData.currExp / nextLevel.levelExp)
                row('battlepass', 'repeat', 'Limitless repeats completed: ' .. tostring(repeats),
                    bp.levelData.currExp % nextLevel.levelExp, nextLevel.levelExp, 0, 0, repeats)
            end
        end
        local metadata=textCache.battlepass
        if not metadata or metadata.season~=bp.seasonData.seasonId or metadata.tasks~=Tables.battlePassTaskTable
            or metadata.conditions~=Tables.battlePassConditionTable or now>=metadata.refresh then
            metadata={season=bp.seasonData.seasonId,tasks=Tables.battlePassTaskTable,
                conditions=Tables.battlePassConditionTable,entries={},refresh=now+30}
            textCache.battlepass=metadata
        end
        local totals = {}
        -- Shared labels/groups are evaluated once per cycle, including false.
        -- Never retain their dynamic visibility across snapshots.
        local labels,groups={},{}
        local function visible(cache,id,check)
            if cache[id]==nil then
                local valid,timeVisible,conditionVisible=check(id)
                cache[id]=not not (valid and timeVisible and conditionVisible)
            end
            return cache[id]
        end
        local ids={}
        for id in pairs(bp.taskData.taskInfos) do ids[#ids+1]=id end
        return batch(ids, function(id)
            local task=lookup(bp.taskData.taskInfos,id)
            if not task then return end

            local found, cfg = Tables.battlePassTaskTable:TryGetValue(id)
            local valid, timeVisible, conditionVisible = BattlePassUtils.CheckTaskVisible(id)
            if found and valid and timeVisible and conditionVisible then
                local cached=metadata.entries[id]
                if not cached or cached.cfg~=cfg then
                    local target,formatVal=0,nil
                    local count=cfg.conditionIds.Count
                    for i=0,count-1 do
                        local exists,condition=Tables.battlePassConditionTable:TryGetValue(cfg.conditionIds[i])
                        if exists then
                            target=target+(count==1 and condition.progressToCompare or 1)
                            if i==0 then formatVal=condition.progressToCompare end
                        end
                    end
                    if cfg.opType==GEnums.BoolOperator.Or then target=1 end
                    cached={cfg=cfg,target=target,formatVal=formatVal or target}
                    metadata.entries[id]=cached
                end
                local target=cached.target
                local progress = 0
                if task.taskState == CS.Proto.BP_TASK_STATE.TakeReward then progress = target
                elseif task.taskState == CS.Proto.BP_TASK_STATE.HasCompleted then progress = target
                elseif task.taskState == CS.Proto.BP_TASK_STATE.InProcessing then
                    if cfg.opType == GEnums.BoolOperator.And then progress = task.completeConditions:GetAndConditionVal()
                    elseif cfg.opType == GEnums.BoolOperator.Or then progress = task.completeConditions:GetOrConditionVal() end
                end
                if task.hostLabel and target > 0 then
                    local labelId = task.hostLabel.labelId
                    local labelVisible=visible(labels,labelId,BattlePassUtils.CheckLabelVisible)
                    local groupVisible=true
                    if task.hostGroup then
                        groupVisible=visible(groups,task.hostGroup.taskGroupId,BattlePassUtils.CheckGroupVisible)
                    end
                    local sub, parent = Tables.battlePassTaskSubLabelMapTable:TryGetValue(labelId)
                    if sub then labelId = parent.parentLabelId end
                    local parentVisible=visible(labels,labelId,BattlePassUtils.CheckLabelVisible)
                    if labelVisible and parentVisible and groupVisible then
                        local total = totals[labelId] or {sum=0, count=0,claimed=0,deadline=bp.seasonData.closeTime or 0}
                        total.sum = total.sum + math.max(0, math.min(1, progress / target))
                        total.count = total.count + 1
                        local claimed=task.taskState==CS.Proto.BP_TASK_STATE.TakeReward
                        if claimed then total.claimed=total.claimed+1 end
                        local deadline=task.hostGroup and task.hostGroup.disableTime or total.deadline
                        if deadline and deadline>now and (total.deadline<=0 or deadline<total.deadline) then total.deadline=deadline end
                        row('battlepass','missions:' .. labelId .. ':' .. id,
                            cfg.formatType and string.format(cfg.name,cached.formatVal) or cfg.name,
                            math.min(progress,target),target,claimed and 2 or (progress>=target and 1 or 0),deadline,0,true)
                        totals[labelId] = total
                    end
                end
            end
        end, function()
        for id, total in pairs(totals) do

            row('battlepass', 'missions:' .. id, Tables.battlePassTaskLabelTable[id].name,
                total.sum / total.count * 100, 100, total.claimed == total.count and 2 or (total.sum >= total.count and 1 or 0), total.deadline, 0, false, Tables.battlePassTaskLabelTable[id].sortId)
        end
        end)
    end)
    section('battlepass', function()
        if not BattlePassUtils.CheckBattlePassSeasonValid() then return end
        local bp=player.battlePassSystem
        local season=Tables.battlePassSeasonTable[bp.seasonData.seasonId]
        local claimable,limitless=0,0
        local overrideLoaded,hasOverride,overrides=false,false,nil
        local currentLevel,currentExp=bp.levelData.currLevel,bp.levelData.currExp
        for trackId,track in pairs(bp.trackData.trackRewards) do

            local found,trackCfg=Tables.battlePassTrackTable:TryGetValue(trackId)
            if found then
                if not overrideLoaded then
                    hasOverride,overrides=Tables.battlePassOverrideLevelTable:TryGetValue(season.ovrLvRewardGroupId)
                    overrideLoaded=true
                end
                for level,cfg in pairs(Tables.battlePassLevelTable[season.levelGroupId].levelInfos) do

                    local rewardCfg=cfg
                    if hasOverride then
                        local exists,value=overrides.levelInfos:TryGetValue(level)
                        if exists then rewardCfg=value end
                    end
                    local rewardId=trackCfg.trackType==GEnums.BPTrackType.FREE and rewardCfg.freeRewardId
                        or trackCfg.trackType==GEnums.BPTrackType.ORIGINIUM and rewardCfg.originiumRewardId
                        or trackCfg.trackType==GEnums.BPTrackType.PAY and rewardCfg.payRewardId
                    local hasReward,reward=Tables.rewardTable:TryGetValue(rewardId or '')
                    if hasReward and reward.itemBundles.Count>0 then
                        if cfg.isRecurring and currentLevel>=season.maxLevel and cfg.levelExp>0 then
                            local count=math.max(0,math.floor(currentExp/cfg.levelExp)-track.recurringTimes)
                            limitless=limitless+count;claimable=claimable+count
                        elseif not cfg.isRecurring and level<=currentLevel and not track.rewardGainedLevel:Contains(level) then
                            claimable=claimable+1
                        end
                    end
                end
            end
        end
        row('battlepass','rewards','Claim Rewards',claimable,math.max(1,claimable),claimable>0 and 1 or 2,
            bp.seasonData.closeTime,limitless)
    end)
    section('depots', function()
        local system = player.domainDepotSystem
        local taken, limit = system.dailyTakeDelegateCount, Tables.domainDepotConst.dailyTakeDelegateCount
        local active = system.deliverInstId ~= 0 and system:GetDomainDepotDeliverInfoByInstId(system.deliverInstId) or nil
        local pending = active or system.m_currAcceptedRemoteDeliver
        local states = GEnums.DomainDepotPackageProgress
        local unfinishedRemote = pending and pending.delegateFromOther
            and pending.packageProgress ~= states.WaitingRecvFinalPayment
            and pending.packageProgress ~= states.ProcessFinish
        local notifications = rawget(_G, '__renodxTrackerDepots')
        if not notifications or notifications.player ~= player or notifications.account ~= account or notifications.reset ~= dailyReset then
            if notifications then notifications.manager:Unregister(notifications.key) end
            notifications = {player=player, account=account, reset=dailyReset, manager=MessageManager,
                deliveries={}, completed=0, sampledTaken=taken}
            notifications.key = MessageManager:Register(MessageConst.ON_FINISH_DOMAIN_DEPOT_DELIVER, function(args)
                -- Same success flag used by DomainDepotDeliverToast. Never
                -- infer a hand-in merely because a delivery disappeared.
                if args and args[1] == true and GameInstance.player == player and tostring(player.roleId) == account
                    and Utils.getNextCommonServerRefreshTime() == notifications.reset then
                    local delivery = system.deliverInstId ~= 0 and system:GetDomainDepotDeliverInfoByInstId(system.deliverInstId) or nil
                    local id = delivery and (delivery.delegateFromOther and 'jobs' or delivery.domainDepotId)
                        or notifications.active or 'jobs'
                    notifications.deliveries[id] = (notifications.deliveries[id] or 0) + 1
                    notifications.completed = math.min(limit, notifications.completed + 1)
                end
            end)
            _G.__renodxTrackerDepots = notifications
        end
        -- Login can expose the system before its server quota arrives. Do not
        -- permanently freeze the zero baseline from that early snapshot.
        -- A live package establishes the pending work; without one, wait for
        -- two consistent quota samples before importing historical completions.
        if not notifications.baselineReady and taken > 0 then
            if pending or notifications.sampledTaken == taken then
                notifications.completed = math.max(notifications.completed, math.max(0, taken - (unfinishedRemote and 1 or 0)))
                notifications.baselineReady = true
            end
        end
        notifications.sampledTaken = taken
        -- The daily counter advances on acceptance, not hand-in. Keep the
        -- accepted remote job pending through pickup and delivery, even at cap.
        -- Own packages also use the delivery limit when finished.
        local job = active
        if active then notifications.active = active.delegateFromOther and 'jobs' or active.domainDepotId end
        local completed = math.min(math.max(0, taken - (unfinishedRemote and 1 or 0)), notifications.completed)
        local stage, jobState = 0, completed >= limit and 3 or 0
        if job then
            local progress = GEnums.DomainDepotPackageProgress
            if job.packageProgress == progress.WaitingRecvPackage then
                stage, jobState = 1, 8
            elseif job.packageProgress == progress.WaitingSendPackage then
                stage, jobState = 2, 8
            elseif job.packageProgress == progress.SendPackageTimeout then
                stage, jobState = 3, 6
            elseif job.packageProgress ~= progress.WaitingRecvFinalPayment
                and job.packageProgress ~= progress.ProcessFinish then
                jobState = 7
            end
        end
        row('depots', 'jobs', 'Daily Deliveries', completed, limit, jobState, 0, notifications.deliveries.jobs or 0, false, stage)
        for id, cfg in pairs(Tables.domainDepotTable) do

            local data = system:GetDomainDepotDataById(id)
            if data and data.level > 0 then
                local level = Tables.domainDepotLevelTable[id].levelList[data.level]
                if level.deliverItemTypeList.Count > 0 then
                    local delivery = system:GetDomainDepotDeliverInfoByDepotId(id)
                    local state = 3
                    if data.canPack then state = 4
                    elseif delivery and not delivery.delegateToOther and not delivery.delegateFromOther then state = 8 end
                    row('depots', id, system:GetDomainDepotName(id), state == 3 and 1 or 0, 1, state,
                        state == 3 and Utils.getNextCommonServerRefreshTime() or 0, notifications.deliveries[id] or 0, false, nil, cfg.domainId)
                end
            end
        end
    end)
    section('settlements', function()
        if not _G.__renodxTrackerSettlements or _G.__renodxTrackerSettlements.player ~= player then
            _G.__renodxTrackerSettlements = {player=player, entries={}}
        end
        for id, cfg in pairs(Tables.settlementBasicDataTable) do

            local data = player.settlementSystem:GetUnlockSettlementData(id)
            if data then
                local level = cfg.settlementLevelMap[data.level]
                local system = player.settlementSystem
                local officer = system:GetSettlementOfficerId(id)
                local bonus = data.tdGainEffect + DomainPOIUtils.getSettlementMoneyActivityEffectInfo(id)
                if officer and officer ~= '' then
                    for _, tag in pairs(cfg.wantTagIdGroup) do

                        if system:IsCharMatchSettlementTag(officer, tag) then
                            bonus = bonus + Tables.settlementTagTable[tag].enhanceMoneyProduceSpeedRate
                        end
                    end
                end
                local base = level.moneyPeriod * 3600 / Tables.settlementConst.produceMoneyDurationPerLoop
                local speed = math.floor(base * (100 + bonus) / 100)
                local remaining = math.max(0, level.moneyMax - data.remainMoney)
                local seconds = 0
                if now < data.tdGainEffectExpirationTs then
                    local boosted = math.floor(base * (100 + bonus + data.timeLimitTdGainEffect) / 100)
                    local duration = data.tdGainEffectExpirationTs - now
                    if boosted > 0 then
                        seconds = math.min(duration, remaining * 3600 / boosted)
                        remaining = math.max(0, remaining - seconds * boosted / 3600)
                    end
                end
                if remaining > 0 and speed > 0 then seconds = seconds + remaining * 3600 / speed end
                local signature = table.concat({data.remainMoney, level.moneyMax, speed,
                    data.timeLimitTdGainEffect, data.tdGainEffectExpirationTs}, ':')
                local cached = _G.__renodxTrackerSettlements.entries[id]
                if not cached or cached.signature ~= signature then
                    cached = {signature=signature, cap=now + math.ceil(seconds)}
                    _G.__renodxTrackerSettlements.entries[id] = cached
                end
                row('settlements', id, cfg.settlementName, data.remainMoney,
                    level.moneyMax, data.remainMoney > 0 and 4 or 5,
                    data.remainMoney < level.moneyMax and speed > 0 and cached.cap or 0, 0, false, nil, cfg.domainId)

            end
        end
    end)
    section('shops', function()
        for _, id in ipairs(DomainShopUtils.getAllLocalUnlockRandomShopIds()) do

            local shop = player.shopSystem:GetShopData(id)
            if not shop then error('Shop data not synchronized') end
            local domain = DomainShopUtils.getDomainIdByDomainShopId(id)
            local domainName = Tables.domainDataTable[domain].domainName
            local allowance = player.shopSystem:GetRemainLimitCountByShopId(id)
            local group = player.shopSystem:GetShopGroupData(player.shopSystem:GetShopGroupIdByShopId(id))
            local maximum = group.domainChannelData.buyRandomGoodsLimitCount
            row('shops', id .. ':allowance', domainName,
                allowance, maximum, allowance > 0 and 4 or 5, Utils.getNextCommonServerRefreshTime(),
                group.domainChannelData.buyRandomGoodsLimitUpCount, false, nil, domain)
        end
    end)
    section('recycling', function()
        for id, data in pairs(player.recycleBinSystem.recycleBins) do

            local cfg = Tables.recycleBinTable[id]
            local cooldown = math.max(0, data:GetCoolDownBySeconds())
            local location = Tables.domainDataTable[cfg.domainId].domainName
            if cfg.levelId and Tables.levelDescTable[cfg.levelId] then
                location = location .. ' - ' .. Tables.levelDescTable[cfg.levelId].showName
            end
            row('recycling', id, location .. ' - Station ' .. tostring(cfg.serialId),
                cooldown <= 0 and 1 or 0, 1, cooldown <= 0 and 4 or 5, cooldown > 0 and now + cooldown or 0, 0, false, nil, cfg.domainId)
        end
    end)
    section('farms', function()
        for chapterId, types in pairs(player.facSoilSystem.regionNodes) do

          local domain = ScopeUtil.ChapterIdInt2Str(chapterId)
          local regionName = Tables.domainDataTable[domain].domainName
          local plots = {}
          for _, nodes in pairs(types) do

            for nodeId, soil in pairs(nodes) do

                plots[#plots+1]={id=nodeId,soil=soil} end
          end
          table.sort(plots,function(a,b) return a.id < b.id end)
          for plotNumber, plot in ipairs(plots) do

                local nodeId, soil = plot.id, plot.soil
                local name = regionName .. ' - Plot ' .. tostring(plotNumber)
                local state, progress, nextTime, phase = 6, 0, 0, 0
                local hasConfig, cfg = Tables.plantingDataTable:TryGetValue(soil.dataId)
                if hasConfig then
                    local step = cfg.plantingSteps[soil.soilStage]
                    local reward = Tables.rewardSoilTable[cfg.rewardId].itemBundles[0]
                    name = name .. ' - ' .. Tables.itemTable[reward.id].name
                    progress = soil.soilStage / math.max(1, cfg.plantingSteps.Count - 1)
                    if step.plantingStepType == GEnums.PlantingStepType.Harvest then state = 4
                    elseif step.plantingStepType == GEnums.PlantingStepType.Grow then state = 5
                    elseif step.plantingStepType == GEnums.PlantingStepType.Water then
                        local automated = soil.isWaterGunWorking or soil.waterBehaviorType == CS.Beyond.Gameplay.EWaterBehaviorType.WaterGun
                        state = automated and 5 or 4
                        phase = automated and 3 or 1
                    else state = 6; phase = 2 end
                    -- Sum remaining growth across the whole planting sequence.
                    -- Manual tending and irrigation waits can delay this estimate.
                    local timerOk, remaining = pcall(function()
                        if step.plantingStepType == GEnums.PlantingStepType.Harvest then return 0 end
                        local seconds = 0
                        for index=soil.soilStage,cfg.plantingSteps.Count-1 do

                            local stage = cfg.plantingSteps[index]
                            if stage.plantingStepType == GEnums.PlantingStepType.Harvest then break end
                            if stage.plantingStepType == GEnums.PlantingStepType.Grow then
                                if index == soil.soilStage then
                                    local show = player.facSoilSystem:GetSoilShow(nodeId)
                                    if show and show.soilNode and show.soilNode:Equals(soil) then
                                        seconds = seconds + math.max(0, show:GetRemainTime())
                                    else
                                        -- GrowOperationProgress uses the saved accumulated growth
                                        -- plus elapsed server milliseconds since recordTime.
                                        local elapsed = tonumber(soil.growTime) + DateTimeUtils.GetCurrentTimestampByMilliseconds() - tonumber(soil.recordTime)
                                        seconds = seconds + math.max(0, math.ceil(stage.plantingStepParameter.valueIntList[0] - elapsed / 1000))
                                    end
                                else
                                    seconds = seconds + math.max(0, stage.plantingStepParameter.valueIntList[0])
                                end
                            end
                        end
                        return seconds
                    end)
                    if timerOk and remaining and remaining > 0 then nextTime = now + remaining end
                elseif soil.hasSeed then
                    name = name .. ' - ' .. Tables.itemTable[soil.seedItemId].name
                    state = soil.canHarvest and 4 or 5
                    progress = math.max(0, math.min(1, soil.progressRatio))
                    if not soil.canHarvest then nextTime = now + math.max(0, soil.harvestRemainTime) end
                end
                row('farms', tostring(chapterId) .. ':' .. tostring(nodeId), name, progress * 100, 100, state, nextTime, 0, false, phase, domain)
          end
        end
    end)
    section('gathering', function()
        -- Map dictionaries contain thousands of unrelated marks. Cache only
        -- their rare-node identities; counts/capacity/timers refresh on native
        -- gathering/map events or a known refill deadline.
        local cache = rawget(_G, '__renodxTrackerGathering')
        if not cache or cache.account ~= player.roleId or cache.manager ~= player.mapManager
            or cache.catalog ~= Tables.levelDescTable then
            cache = {account=player.roleId,manager=player.mapManager,catalog=Tables.levelDescTable,levels={}}
            for levelId, level in pairs(Tables.levelDescTable) do

                local found, cfg = Utils.getLevelConfig(levelId)
                if found then cache.levels[#cache.levels+1]={id=levelId,map=cfg.mapIdStr,name=level.showName,nodes={}} end
            end
            _G.__renodxTrackerGathering=cache
        end
        local seen = {}
        for _, level in ipairs(cache.levels) do

            local available, marks = player.mapManager:GetLevelMarkData(level.map, level.id)
            if available then
                -- Map events invalidate discovery; collection events read only
                -- known nodes. No rotating full-map recovery scan.
                local count = marks.Count
                if marks ~= level.marks or count ~= level.count or level.revision~=(events.mapRevision or 0) then
                    local nodes = {}
                    for markId, mark in pairs(marks) do

                        local hasTemplate, template = Tables.mapMarkTempTable:TryGetValue(mark.templateId)
                        if hasTemplate and template.markType == GEnums.MarkType.DoodadGroup then
                            nodes[#nodes+1]={id=markId,item=mark.detail.displayItemId}
                        end
                    end
                    level.nodes=nodes;level.marks=marks;level.count=count;level.revision=events.mapRevision or 0
                end
                for _, node in ipairs(level.nodes) do

                    local data = player.doodadSystem:GetDoodadSystemDataByMarkInst(node.id)
                    if data and data.msgData and not seen[tostring(node.id)] then
                        row('gathering', node.id, level.name .. ' - ' .. Tables.itemTable[node.item].name,
                            data.curCount, data.maxCount, data.curCount > 0 and 4 or 5,
                            not data.isMax and math.max(now, data.nextRefreshTime) or 0, 0, false, nil,
                            DataManager.levelBasicInfoTable:get_Item(level.id).domainName)
                        seen[tostring(node.id)] = true
                    end
                end
            else
                level.nodes={};level.marks=nil;level.count=nil
            end
        end
    end)
    section('credits', function()
        local known, value = player.globalVar:TryGetServerVar(GEnums.ServerGameVarEnum.SpaceShipDailyCreditReward)
        row('credits', 'daily', 'Daily credit reward', known and value == 1 and 1 or 0, 1,
            not known and 7 or (value == 1 and 2 or 1))
    end)
    section('harvesting', function()
        local known, count = player.globalVar:TryGetServerVar(GEnums.ServerGameVarEnum.PoopCowInteractCount)
        row('harvesting', 'muck', 'Muck Collection', known and count or 0, 1,
            not known and 7 or (count > 0 and 3 or 0))
    end)
    local index=1
    local function step()
        -- Coalesce cheap phases under one shared budget instead of one bridge
        -- invocation per eight IDs. Bound work even if no Unity clock is available.
        deadline=clock and clock.realtimeSinceStartupAsDouble+.00075
        for _=1,clock and 32 or 4 do
            local current=DateTimeUtils.GetCurrentTimestampBySeconds()
            if not GameInstance or player~=GameInstance.player or tostring(player.roleId)~=account
                or current>=math.min(dailyReset,weeklyReset) or current-now>2 then return true,'' end
            local provider=providers[index]
            if not provider then return true,table.concat(lines,'\n') end
            provider.start=provider.start or #lines
            local started=clock and clock.realtimeSinceStartupAsDouble
            local available,continuation=pcall(provider.run)
            local finished=clock and clock.realtimeSinceStartupAsDouble
            if started then provider.ms=(provider.ms or 0)+math.max(0,(finished-started)*1000) end
            if not available then
                while #lines>provider.start do table.remove(lines) end
                lines[#lines+1]='E\t' .. provider.group .. '\t' .. hex(tostring(continuation):sub(1,512))
            end
            if available and type(continuation)=='function' then
                provider.run=continuation
            else
                if provider.cacheKey then
                    local saved={}
                    local refresh=math.huge
                    for i=provider.start+1,#lines do
                        saved[#saved+1]=lines[i]
                        -- Re-read when a published task/reward deadline expires.
                        local nextTime=tonumber(lines[i]:match('^[RD]\t[^\t]*\t[^\t]*\t[^\t]*\t[^\t]*\t[^\t]*\t[^\t]*\t([^\t]*)'))
                        if nextTime and nextTime>now then refresh=math.min(refresh,nextTime) end
                    end
                    events.entries[provider.cacheKey]={revision=provider.revision,lines=saved,refresh=refresh}
                end
                if provider.ms then lines[#lines+1]=string.format('P\t%s\t%.6f',provider.group,provider.ms):gsub(',', '.') end
                providers[index]=false;index=index+1
            end
            if deadline and finished>=deadline then break end
        end
        return false
    end
    if incremental then return {step=step} end
    while true do
        local done,payload=step()
        if done then return payload end
    end
end)
return true, ok and '' or tostring(result):sub(1, 1024), ok and result or ''
)lua";

// Keep the compiled collector in the Lua environment. Each step returns fully
// before the next game tick; publish only complete packets. No coroutine stacks
// or managed iterators survive across steps, and no game objects cross threads.
inline const std::string kSnapshotInstallScript =
    "_G.__renodxTrackerSamplerV1={run=function() local incremental=true\n"
    + std::string(kSnapshotScript) + "\nend}; return true";
inline constexpr char kSnapshotCleanupScript[] = R"cleanup(
local events=rawget(_G,'__renodxTrackerEvents')
if events then
    for _,key in ipairs(events.keys) do events.manager:Unregister(key) end
    _G.__renodxTrackerEvents=nil
end
local depots=rawget(_G,'__renodxTrackerDepots')
if depots then depots.manager:Unregister(depots.key) end
local trial=rawget(_G,'__renodxTrackerTrial')
if trial then trial.manager:Unregister(trial.key);trial.manager:Unregister(trial.clearKey) end
_G.__renodxTrackerTrial=nil
_G.__renodxTrackerDepots=nil
_G.__renodxTrackerSamplerV1=nil
_G.__renodxTrackerSettlements=nil
_G.__renodxTrackerGathering=nil
_G.__renodxTrackerText=nil
return true
)cleanup";
// No activity providers run while paused. Check identity as well as reset so
// another account can never inherit a completed day's sleep state.
inline constexpr char kResetCheckScript[] = R"reset(
local player=GameInstance and GameInstance.player
if not player then return true,'','' end
local account=tostring(player.roleId):gsub('.',function(c)return string.format('%02x',string.byte(c))end)
return true,'',account .. ':' .. string.format('%.0f',Utils.getNextCommonServerRefreshTime())
)reset";
inline constexpr char kSnapshotResumeScript[] = R"resume(
local s=rawget(_G,'__renodxTrackerSamplerV1')
if not s then return false end
local player=GameInstance and GameInstance.player
local account=player and tostring(player.roleId)
if not s.batch or s.player~=player or s.account~=account then
    s.player=player;s.account=account
    local ack,err,payload=s.run()
    if not ack or err~='' or type(payload)~='table' then s.batch=nil;return ack,err,payload end
    s.batch=payload
end
local ok,done,payload=pcall(s.batch.step)
if not ok then s.batch=nil;return true,tostring(done),'' end
if not done then return true,'','~pending' end
s.batch=nil
return true,'',payload
)resume";
}
