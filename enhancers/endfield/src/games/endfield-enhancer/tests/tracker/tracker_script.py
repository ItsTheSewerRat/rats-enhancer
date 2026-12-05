"""Run the embedded read-only snapshot against mocked game APIs (requires lupa)."""
from pathlib import Path
import sys
import unittest

from lupa import LuaRuntime

SOURCE = (Path(__file__).parents[2] / 'tracker/tracker_script.hpp').read_text(encoding='utf-8').split('R"lua(', 1)[1].split(')lua"', 1)[0]
FIXTURE = r'''
function dict(t) return setmetatable(t,{__index={TryGetValue=function(self,k) return self[k]~=nil,self[k] end}}) end
cs_pairs = pairs
function list(t)
    local n=#t;local result={};for i,v in ipairs(t) do result[i-1]=v end
    return setmetatable(result,{__index={Count=n}})
end
DateTimeUtils = {GetCurrentTimestampBySeconds=function() return 100000 end}
Utils = {getNextCommonServerRefreshTime=function() return 180000 end,
         getNextWeeklyServerRefreshTime=function() return 700000 end,
         fullStaminaRecoverLeftTime=function() return 1000 end}
GEnums = {AdventureTaskType={Daily=1}, BoolOperator={And=1,Or=2},
    MarkType={DoodadGroup=1}, ServerGameVarEnum={SpaceShipDailyCreditReward=1,PoopCowInteractCount=2},
    PlantingStepType={Harvest=1,Grow=2,Water=3}}
CS={Proto={BP_TASK_STATE={TakeReward=3,HasCompleted=2,InProcessing=1}}}
BattlePassUtils={CheckBattlePassSeasonValid=function() return false end}
Tables = {dailyActivationRewardTable={{activation=100}},
          adventureTaskTable={a={taskType=1,taskDesc='Localized Ã¦â€”Â¥Ã¥Â¸Â¸'},b={taskType=2}}}
task = {progress=4,targetProgress=10,isRewarded=false,isComplete=false}
GameInstance={player={roleId='accountA',adventure={adventureBookData={dailyActivation=40,dailyRewardedActivation=20,
    adventureTasks={TryGetValue=function(_,id) return id=='a',task end}}},
    weekRaidSystem={battlePassScore=50,battlePassMaxScore=100},
    inventory={curStamina=150,maxStamina=240}}}
GEnums.ItemValuableDepotType={CommercialItem=1};GEnums.ScopeName={Main=1}
CS.Beyond={Gameplay={EWaterBehaviorType={Manual=1,WaterGun=2},Scope={Create=function() return 1 end}}}
boosterItems={}
GameInstance.player.inventory.valuableDepots={ContainsKey=function() return true end,
 [1]={GetOrFallback=function() return {instItems=boosterItems} end}}
Tables.recoverApItemTable={booster={apRecoverValue=40}}
GameInstance.player.simulationTrainingSystem={curLevel=0,dailyPlayCnt=2}
Tables.simulationTrainingConst={playTimesLimit=2}
Tables.domainDepotConst={dailyTakeDelegateCount=3}
GEnums.DomainDepotPackageProgress={WaitingRecvPackage=1,WaitingSendPackage=2,
    WaitingRecvFinalPayment=3,SendPackageTimeout=4,ProcessFinish=5}
Tables.domainDepotTable={depot={domainId='domain'}}
Tables.domainDepotLevelTable={depot={levelList={[1]={deliverItemTypeList=list({'x'})}}}}
depotData={level=1,canPack=true}
depotDelivery=nil
MessageConst={ON_FINISH_DOMAIN_DEPOT_DELIVER=42,ON_SIMULATION_TRAINING_GIVE_UP=43,ON_SIMULATION_TRAINING_BATTLE_COMPLETE=44}
for i,event in ipairs({'ON_ADVENTURE_TASK_MODIFY','ON_DAILY_ACTIVATION_MODIFY','ON_SYNC_ALL_MISSION','ON_MISSION_STATE_CHANGE',
 'ON_BATTLE_PASS_SEASON_UPDATE','ON_BATTLE_PASS_LEVEL_UPDATE','ON_BATTLE_PASS_TRACK_UPDATE','ON_BATTLE_PASS_TASK_UPDATE',
 'ON_BATTLE_PASS_TASK_BASIC_INFO_UPDATE','ON_BATTLE_PASS_TASK_READ_UPDATE','ON_BATTLE_PASS_TAKE_REWARD_RESPONSE','ON_DOODAD_GROUP_DATA_CHANGE','ON_MAP_MARK_RUNTIME_DATA_CHANGED','ON_MAP_MARK_RUNTIME_DATA_MODIFY',
 'ON_ACTIVITY_UPDATED','ON_CONDITIONAL_MULTI_STAGE_UPDATE','ON_CONDITIONAL_MULTI_STAGE_PROGRESS_CHANGE',
 'ON_CONDITIONAL_MULTI_STAGE_TASK_PROGRESS_CHANGE','ON_ACHIEVEMENT_UPDATE','ON_SHOP_REFRESH','ON_BUY_ITEM_SUCC',
 'ON_SHOP_GOODS_CONDITION_SYNC','ON_SYSTEM_UNLOCK_CHANGED','ON_UI_PANEL_OPENED','ON_SHOP_FREQUENCY_LIMIT_CHANGE',
 'ON_SHOP_GOODS_MANUAL_REFRESH','ON_SPACESHIP_GROW_CABIN_MODIFY','ON_SPACESHIP_GROW_CABIN_BREED',
 'ON_SPACESHIP_ASSIST_DATA_MODIFY','SPACESHIP_ON_SYNC_ROOM_STATION','ON_CHANGE_SPACESHIP_DOMAIN_ID',
 'ON_SPACESHIP_MANUFACTURING_STATION_SYNC','ON_SPACESHIP_MANUFACTURING_STATION_COLLECT','ON_SPACESHIP_CLUE_INFO_CHANGE',
 'ON_STAMINA_CHANGED'}) do MessageConst[event]=100+i end
listeners={};nextListener=0
MessageManager={Register=function(_,msg,fn) nextListener=nextListener+1;listeners[nextListener]=function(args,event) if event==msg then fn(args) end end;return nextListener end,
 Unregister=function(_,key) listeners[key]=nil end}
function deliveryFinished(success) for _,fn in pairs(listeners) do fn({success},42) end end
GameInstance.player.domainDepotSystem={dailyTakeDelegateCount=1,deliverInstId=10,
    GetDomainDepotDeliverInfoByInstId=function() return activeJob end,
    GetDomainDepotDataById=function() return depotData end,
    GetDomainDepotDeliverInfoByDepotId=function() return depotDelivery end,
    GetDomainDepotName=function() return 'Local depot' end}
Tables.settlementConst={produceMoneyDurationPerLoop=3600}
Tables.settlementBasicDataTable={stl={domainId='domain',settlementName='Settlement',wantTagIdGroup={},settlementLevelMap={[1]={moneyMax=100,moneyPeriod=25}}}}
DomainPOIUtils={getSettlementMoneyActivityEffectInfo=function() return 0 end}
Tables.activityWeeklyTaskMileStoneTable=dict({routine={mileStones={{score=2},{score=4},{score=6},{score=8},{score=10}}}})
ActivityUtils={isActivityUnlocked=function() return true end}
GameInstance.player.activitySystem={GetActivity=function() return {score=6,taskInfo={}} end}
settlement={level=1,remainMoney=25,tdGainEffect=0,timeLimitTdGainEffect=0,tdGainEffectExpirationTs=0}
GameInstance.player.settlementSystem={GetUnlockSettlementData=function() return settlement end,
    GetSettlementOfficerId=function() return '' end}
Tables.domainDataTable={domain={domainName='Valley IV'},wuling={domainName='Wuling'}}
ScopeUtil={ChapterIdInt2Str=function(id) return id==1 and 'domain' or 'wuling' end}
DataManager={levelBasicInfoTable={get_Item=function() return {domainName='domain'} end}}
Tables.shopGoodsTable={goods={rewardId='reward',limitCount=10}}
Tables.itemTable={item={name='Crop'}}
DomainShopUtils={getAllLocalUnlockRandomShopIds=function() return {'shop'} end,
    getDomainIdByDomainShopId=function() return 'domain' end}
GameInstance.player.shopSystem={GetShopData=function() return {goodsDic={},goodList={{goodsTemplateId='goods',goodsId='instance'}}} end,
    GetRemainLimitCountByShopId=function() return 8 end,
    GetShopGroupIdByShopId=function() return 'group' end,
    GetShopGroupData=function() return {domainChannelData={buyRandomGoodsLimitCount=20,buyRandomGoodsLimitUpCount=10}} end,
    CheckGoodsUnlocked=function() return true end,
    GetRemainCountByGoodsId=function(_,shop,template) assert(template=='goods');return 3 end}
UIUtils={getRewardFirstItem=function() return {id='item'} end}
Tables.recycleBinTable={bin={domainId='domain',serialId=1}}
cooldown=30
GameInstance.player.recycleBinSystem={recycleBins={bin={GetCoolDownBySeconds=function() return cooldown end}}}
Tables.plantingDataTable=dict({})
soil={dataId='soil',hasSeed=true,seedItemId='item',canHarvest=false,progressRatio=.5,harvestRemainTime=60}
GameInstance.player.facSoilSystem={regionNodes={[1]={Soil={[123]=soil}}}}
Tables.levelDescTable={level={showName='Level'}}
Utils.getLevelConfig=function() return true,{mapIdStr='map'} end
Tables.mapMarkTempTable=dict({template={markType=1}})
GameInstance.player.mapManager={GetLevelMarkData=function() return true,{mark={templateId='template',detail={displayItemId='item'}}} end}
doodad={msgData={},curCount=2,maxCount=5,isMax=false,nextRefreshTime=100120}
GameInstance.player.doodadSystem={GetDoodadSystemDataByMarkInst=function() return doodad end}
creditClaimed=0
GameInstance.player.globalVar={TryGetServerVar=function(_,id) return true,id==1 and creditClaimed or 2 end}
GameInstance.player.typhoeaArcherySystem={archeryData={lv=0,perLevelStarCount=3,dailyStarCount=0}}
GEnums.SpaceshipRoomType={ManufacturingStation=1,GrowCabin=2}
CS.Beyond.Gameplay.SpaceshipClueState={WaitingPrice=4}
Tables.spaceshipConst={guestRoomClueExtensionId='reception',spaceshipGuestRoomClueTypeTotalCount=7}
Tables.spaceshipManufactureFormulaTable={recipe={outcomeItemId='item',roomAttrType=1,totalProgress=3600}}
Tables.spaceshipGrowCabinFormulaTable=Tables.spaceshipManufactureFormulaTable
SpaceshipUtils={getFormatCabinSerialNum=function(id) return id end}
rooms=list({});boxes={};productCount=2;producing=true;receptionUnlocked=false;clueCount=3;exchange=false;waiting=false
GameInstance.player.spaceship={GetRoomsWithSort=function() return rooms end,
 TryGetRoom=function() return receptionUnlocked end,
 GetManufacturingStationProduct=function() return 'item',productCount end,
 GetManufacturingStationRemainFormulaId=function() return 'recipe' end,
 GetManufacturingStationRemainProduceCount=function() return 10 end,
 GetManufacturingStationCurProgress=function() return 0 end,
 GetManufacturingStationLastSyncTime=function() return 100000 end,
 GetRoomProduceRate=function() return 1 end,
 IsManufacturingStateProducing=function() return producing end,
 GetGrowCabinBoxes=function() return boxes end,
 IsGrowCabinBoxStateProducing=function() return producing end,
 GetClueData=function() return {infoExchangeExpireTs=120000} end,
 GetSpaceshipRoomClueDataByCluePlaceIndex=function()return nil end,
 CheckClueCanPlaceByIndex=function(_,i)return i<=clueCount end,
 CheckClueCollectionState=function()return waiting and 4 or 0 end,
 CheckClueCollectionIsExchangeState=function()return exchange end}
monitoringStations=list({});monitoringIds=list({});monitoringStates={};monitoringLevel=1
CS.Proto.KITE_STATION_ENTRUST_TASK_STATUS={Create=1,Processing=2,Completed=3}
Tables.kiteStationLevelTable={outpost={name='Wuling Outpost',domainId='wuling',list={[1]={entrustSlotCnt=3}}}}
Tables.kiteStationEntrustTasksTable={outpost={list={[10]={name='Photo A'},[11]={name='Photo B'},[12]={name='Photo C'}}}}
GameInstance.player.kiteStationSystem={GetKiteStationMapList=function()return monitoringStations end,
 GetKiteStationDataByInstId=function()return {level=monitoringLevel,nextRefreshTimeStamp=110000} end,
 GetEntrustIdx=function()error('tracker mutated native menu list')end,
 GetEntrustLevel=function(_,station,id)return monitoringStates[id] and monitoringStates[id]~=-1 and 0 or -1 end,
 GetEntrustState=function(_,station,id)assert(monitoringStates[id] and monitoringStates[id]~=-1,'Enum not found value -1');return monitoringStates[id] end}
'''


NEW_FIXTURE = r'''
CS.Beyond.Gameplay.MissionSystem={MissionState={Processing=1,Completed=2}}
missionData={};missionNames={}
GameInstance.player.mission={missions=missionData,GetMissionInfo=function(_,id)
 return {isVisible=true,missionName={GetText=function()return missionNames[id]end}} end}
GameInstance.player.seasonTowerSystem={currentSeasonId=0,currentWeekId=0}
activities={}
GameInstance.player.activitySystem.GetAllActivities=function()return activities end
Tables.activityTable=dict({})
Tables.activityConditionalMultiStageTaskConfigTable=dict({})
Tables.activityAchievementDataTable=dict({})
Tables.ActivityShopAdditionalTable={}
Tables.activityLimitedFormulaTable=dict({})
'''

class SnapshotTests(unittest.TestCase):
    def setUp(self):
        self.lua = LuaRuntime(unpack_returned_tuples=True)
        self.lua.execute(FIXTURE + NEW_FIXTURE)

    def snapshot(self):
        # Provider unit tests explicitly request a fresh read. Event integration
        # tests retain production caching and emit the native notifications.
        if not getattr(self,'event_driven',False):
            self.lua.execute('if __renodxTrackerEvents then __renodxTrackerEvents.entries={} end')
        ok, error, payload = self.lua.execute(SOURCE)
        self.assertTrue(ok)
        self.assertEqual(error, '')
        return payload

    def rows(self, group, detail=False):
        result = {}
        for line in self.snapshot().splitlines():
            cells = line.split('\t')
            if cells[:2] == ['D' if detail else 'R', group]:
                result[bytes.fromhex(cells[2]).decode()] = cells
        return result

    def test_snapshot_source_preserves_ascii_loader_contract(self):
        # Execute compares managed UTF-16 characters against source bytes.
        self.assertTrue(SOURCE.isascii())

    def test_chinese_daily_prefix_survives_ascii_transport(self):
        self.lua.execute("missionNames.a='日常：测试';missionNames.b='每日：测试';missionData.a={missionState=1};missionData.b={missionState=1}")
        self.assertEqual(set({k.removeprefix('dailyquest:'): v for k,v in self.rows('daily').items() if k.startswith('dailyquest:')}), {'a', 'b'})

    def test_daily_quest_active_and_completed_today_only(self):
        self.lua.execute("""
          missionNames.a='Daily: Sky Pole Tracking';missionNames.b='Ordinary Daily: Quest'
          missionNames.c='Daily: Yesterday';missionNames.d='Daily: Done'
          missionData.a={missionState=1,acceptTime=90000}
          missionData.b={missionState=1,acceptTime=90000}
          missionData.c={missionState=2,acceptTime=1}
          missionData.d={missionState=2,acceptTime=99000}
        """)
        rows={k.removeprefix('dailyquest:'): v for k,v in self.rows('daily').items() if k.startswith('dailyquest:')}
        self.assertEqual(set(rows), {'a','d'})
        self.assertEqual(rows['a'][4:8], ['0','1','0','180000'])
        self.assertEqual(rows['d'][4:7], ['1','1','2'])
        self.lua.execute("""
          Utils.getNextCommonServerRefreshTime=function()return 1700006400 end
          missionData.a={missionState=2,acceptTime=1699999900000}
        """)
        self.assertEqual({k.removeprefix('dailyquest:'): v for k,v in self.rows('daily').items() if k.startswith('dailyquest:')}['a'][4:8], ['1','1','2','1700006400'])

    def test_echoes_cycle_has_its_own_deadline_and_stars(self):
        self.lua.execute("""
          GameInstance.player.seasonTowerSystem={currentSeasonId=1,currentWeekId=2,weekEndTime=150000,
            weekRecord={levelRecords=dict({a={starNum=3}})}}
          Tables.seasonTowerTable={[1]={weeks={[2]={weekShowName='Cycle of Illusion I',includeGameIdList=list({'a','b','c'})}}}}
          Tables.gameMechanicGroupTable={a={gameGroupName='Arena A'},b={gameGroupName='Arena B'},c={gameGroupName='Arena C'}}
        """)
        self.assertEqual(len(self.rows('echoes')), 3)
        self.assertEqual(self.rows('echoes')['echoes:1:2:a'][4:8], ['3','3','3','150000'])
        self.assertEqual(self.rows('echoes')['echoes:1:2:b'][4:6], ['0','3'])
        self.lua.execute('GameInstance.player.seasonTowerSystem.weekEndTime=99999')
        self.assertEqual(self.rows('echoes'), {})

    def event(self):
        self.lua.execute("""
          activities={event={id='event',endTime=200000}}
          Tables.activityTable.event={name='Dynamic Event'}
        """)

    def test_event_weekly_exclusion_uses_optional_lookup(self):
        self.event()
        self.lua.execute("""
          local original=Tables.activityWeeklyTaskMileStoneTable
          Tables.activityWeeklyTaskMileStoneTable=setmetatable({}, {__pairs=function()return pairs(original)end,
            __index=function(_,key)
              if key=='TryGetValue' then return function(_,id)return original[id]~=nil,original[id]end end
              error('native map missing key: '..key)
            end})
        """)
        self.assertIn('event', self.rows('events'))

    def test_unknown_event_is_timer_only_and_expired_events_disappear(self):
        self.event()
        self.assertEqual(self.rows('events')['event'][4:8], ['0','1','7','200000'])
        self.assertEqual(self.rows('events',True), {})
        self.lua.execute('activities.event.endTime=99999')
        self.assertEqual(self.rows('events'), {})

    def test_native_all_claimed_controls_event_completion(self):
        self.event()
        self.lua.execute('activities.event.receiveAllReward=false')
        self.assertEqual(self.rows('events')['event'][4:7], ['0','1','0'])
        self.lua.execute('activities.event.receiveAllReward=true')
        self.assertEqual(self.rows('events')['event'][4:7], ['1','1','2'])

    def test_empty_medal_association_is_not_an_error(self):
        self.event()
        self.lua.execute("Tables.activityAchievementDataTable.event={achievementId='',taskJumpId='trial'}")
        self.assertEqual(self.rows('events',True), {})

    def test_event_tasks_keep_claimable_distinct_from_claimed(self):
        self.event()
        self.lua.execute("""
          GEnums.ActivityConditionalTaskState={Locked=0,Unlocked=1,Completed=2,Rewarded=3,__CastFrom=function(v)return v end}
          taskState=2
          activities.event.GetTaskData=function()return {Status=taskState}end
          Tables.activityConditionalMultiStageTaskConfigTable.event={TaskConfigMap={a={desc='Event Mission',isToggle=true}}}
        """)
        self.assertEqual(self.rows('events',True)['event:task:a'][4:7], ['1','1','1'])
        self.lua.execute('taskState=3')
        self.assertEqual(self.rows('events',True)['event:task:a'][6], '2')
        self.lua.execute('taskState=0')
        self.assertEqual(self.rows('events',True)['event:task:a'][6], '0')

    def test_trial_includes_pending_zero_progress_and_locked_tasks(self):
        self.event()
        self.lua.execute("""
          GEnums.ActivityConditionalTaskState={Locked=0,Unlocked=1,Completed=2,Rewarded=3,__CastFrom=function(v)return v end}
          activities.event.taskDataDict={a={Status=1},b={Status=0},c={Status=3}}
          activities.event.GetTaskData=function(self,id)return self.taskDataDict[id]end
          Tables.activityConditionalMultiStageTaskConfigTable.event={TaskConfigMap={
            a={desc='Pending trial',isToggle=true},b={desc='Locked trial',isToggle=true},c={desc='Claimed trial',isToggle=true}}}
        """)
        rows=self.rows('events',True)
        self.assertEqual(len(rows),3)
        self.assertEqual(rows['event:task:a'][4:7], ['0','1','0'])
        self.assertEqual(rows['event:task:b'][4:7], ['0','1','0'])
        self.assertEqual(rows['event:task:c'][4:7], ['1','1','2'])

    def test_medals_discovered_after_controller_load_without_executing_it(self):
        self.event()
        self.lua.execute("""
          Tables.activityTable.event.panelId='NewEventPanel'
          Tables.achievementTable=dict({first={initLevel=1,canBePlated=true},second={initLevel=1,canBePlated=false}})
          GameInstance.player.achievementSystem={achievementData={achievementInfos=dict({})}}
        """)
        self.assertEqual(self.rows('events',True), {})
        self.lua.execute("""
          local a,b='first','second'
          local original=function()error('controller must never execute');return a,b end
          NewEventPanelCtrl={OnCreate=function()return original()end,OnShow=original}
          Tables.activityAchievementDataTable.event={achievementId='first'}
        """)
        rows=self.rows('events',True)
        self.assertEqual(set(rows), {'event:medal:first','event:trimmed:first','event:medal:second'})

    def test_loaded_hyperlua_registry_without_global_controller(self):
        self.event()
        self.lua.execute("""
          Tables.activityTable.event.panelId='PrivateEvent'
          Tables.achievementTable=dict({private_medal={initLevel=1,canBePlated=true}})
          GameInstance.player.achievementSystem={achievementData={achievementInfos=dict({})}}
          local medalId='private_medal'
          local HyperLuaClasses={PrivateEventCtrl={OnCreate=function()return medalId end}}
          HL={GetType=function(object)return HyperLuaClasses[object]end}
          assert(rawget(_G,'PrivateEventCtrl')==nil)
        """)
        self.assertEqual(set(self.rows('events',True)), {'event:medal:private_medal','event:trimmed:private_medal'})

    def test_production_panel_medal_and_trim_and_phase_deadline(self):
        self.event()
        self.lua.execute("""
          Tables.activityTable.event.panelId='FutureProduction'
          local medalId='future_medal';FutureProductionCtrl={OnCreate=function()return medalId end}
          Tables.activityLimitedFormulaTable=dict({event={endStageId='shop'}})
          Tables.activityConditionalMultiStageTable={event={stageList={shop={timeId='shop-time'}}}}
          Utils.getTimeIdOpenTimeStamp=function()return 150000 end
          Tables.achievementTable=dict({future_medal={initLevel=1,canBePlated=true}})
          medalInfo={level=0,isPlated=false}
          GameInstance.player.achievementSystem={achievementData={achievementInfos=dict({future_medal=medalInfo})}}
          activities.event.receiveAllReward=true
        """)
        rows=self.rows('events',True)
        self.assertEqual(rows['event:medal:future_medal'][4:7],['0','1','0'])
        self.assertEqual(rows['event:trimmed:future_medal'][4:7],['0','1','0'])
        self.assertEqual(self.rows('events')['event'][6:9],['0','150000','200000'])
        self.lua.execute('medalInfo.level=1')
        self.assertEqual(self.rows('events')['event'][6],'0')
        self.lua.execute('medalInfo.isPlated=true;Utils.getTimeIdOpenTimeStamp=function()return 99999 end')
        self.assertEqual(self.rows('events')['event'][6:9],['2','200000','0'])

    def test_event_medals_and_limited_shop_stock(self):
        self.event()
        self.lua.execute("""
          Tables.activityAchievementDataTable.event={achievementId='medal'}
          Tables.achievementTable=dict({medal={initLevel=1,canBePlated=true}})
          GameInstance.player.achievementSystem={achievementData={achievementInfos=dict({medal={level=1,isPlated=false}})}}
          Tables.ActivityShopAdditionalTable={group={activityId='event'}}
          GameInstance.player.shopSystem.GetShopGroupData=function()return {shopIdList=list({'eventshop'})}end
          GameInstance.player.shopSystem.GetShopData=function()return {goodsDic={sold={},locked={},infinite={}}}end
          GameInstance.player.shopSystem.GetRemainCountByGoodsId=function(_,shop,id)return ({sold=0,locked=2,infinite=-1})[id]end
        """)
        rows=self.rows('events',True)
        self.assertEqual(rows['event:medal:medal'][4:7], ['1','1','2'])
        self.assertEqual(rows['event:trimmed:medal'][4:7], ['0','1','0'])
        self.assertEqual(rows['event:shop:eventshop'][4:7], ['1','2','0'])
        self.lua.execute('Tables.activityConditionalMultiStageTaskConfigTable=nil')
        rows=self.rows('events',True)
        self.assertEqual(rows['event:tasks'][6], '7')
        self.assertIn('event:medal:medal', rows)
        self.assertIn('event:shop:eventshop', rows)

    def test_weekly_boosters_exclude_later_and_permanent(self):
        self.lua.execute("boosterItems={a={id='booster',count=12,instData={expireTs=200000}},b={id='booster',count=5,instData={expireTs=800000}},c={id='booster',count=9,instData={expireTs=0}}}")
        self.assertIn('12\t1\t0\t200000', self.snapshot())
        self.lua.execute('boosterItems.a.count=0')
        self.assertIn('0\t1\t3\t0', self.snapshot())

    def test_depot_jobs_follow_pickup_and_hand_in_at_unchanged_acceptance_count(self):
        prefix='R\tdepots\t'+b'jobs'.hex()+'\t'+b'Daily Deliveries'.hex()+'\t'
        self.lua.execute('activeJob={packageProgress=1,delegateFromOther=true}')
        self.assertIn(prefix+'0\t3\t8\t0\t0\t1', self.snapshot())
        self.lua.execute('activeJob.packageProgress=2')
        self.assertIn(prefix+'0\t3\t8\t0\t0\t2', self.snapshot())
        self.lua.execute('activeJob=nil;deliveryFinished(true)')
        self.assertIn(prefix+'1\t3\t0\t0\t1\t0', self.snapshot())

    def test_third_delivery_requires_hand_in(self):
        prefix='R\tdepots\t'+b'jobs'.hex()+'\t'+b'Daily Deliveries'.hex()+'\t'
        self.lua.execute('GameInstance.player.domainDepotSystem.dailyTakeDelegateCount=3')
        for stage, state, order in [(1,8,1),(2,8,2),(4,6,3),(3,0,0),(5,0,0)]:
            self.lua.execute('activeJob={delegateFromOther=true,packageProgress='+str(stage)+'}')
            self.assertIn(prefix+f'2\t3\t{state}\t0\t0\t{order}', self.snapshot())
        self.lua.execute('activeJob=nil;deliveryFinished(true);depotDelivery={delegateToOther=false,delegateFromOther=false}')
        self.assertIn(prefix+'3\t3\t3\t0\t1\t0', self.snapshot())

    def test_depot_restart_recovers_delayed_quota_with_third_delivery_pending(self):
        self.lua.execute('GameInstance.player.domainDepotSystem.dailyTakeDelegateCount=0')
        self.snapshot()
        self.lua.execute('GameInstance.player.domainDepotSystem.dailyTakeDelegateCount=3;activeJob={delegateFromOther=true,packageProgress=2}')
        prefix='R\tdepots\t'+b'jobs'.hex()+'\t'+b'Daily Deliveries'.hex()+'\t'
        self.assertIn(prefix+'2\t3\t8', self.snapshot())
        self.assertIn(prefix+'2\t3\t8', self.snapshot())
        self.lua.execute('activeJob=nil;deliveryFinished(true)')
        self.assertIn(prefix+'3\t3\t3', self.snapshot())

    def test_depot_restart_recovers_delayed_already_finished_quota(self):
        self.lua.execute('GameInstance.player.domainDepotSystem.dailyTakeDelegateCount=0')
        self.snapshot()
        self.lua.execute('GameInstance.player.domainDepotSystem.dailyTakeDelegateCount=3')
        self.snapshot()
        prefix='R\tdepots\t'+b'jobs'.hex()+'\t'+b'Daily Deliveries'.hex()+'\t'
        self.assertIn(prefix+'3\t3\t3', self.snapshot())

    def test_pending_delivery_arriving_after_quota_still_excludes_third_completion(self):
        self.lua.execute('GameInstance.player.domainDepotSystem.dailyTakeDelegateCount=3')
        self.snapshot()
        self.lua.execute('activeJob={delegateFromOther=true,packageProgress=2}')
        prefix='R\tdepots\t'+b'jobs'.hex()+'\t'+b'Daily Deliveries'.hex()+'\t'
        self.assertIn(prefix+'2\t3\t8', self.snapshot())

    def test_acceptance_at_cap_never_advances_delivery_completion(self):
        self.lua.execute('GameInstance.player.domainDepotSystem.dailyTakeDelegateCount=0')
        self.snapshot()
        prefix='R\tdepots\t'+b'jobs'.hex()+'\t'+b'Daily Deliveries'.hex()+'\t'
        for taken in range(1,4):
            self.lua.execute('GameInstance.player.domainDepotSystem.dailyTakeDelegateCount='+str(taken))
            # Even if the active-delivery getter lags behind acceptance.
            self.assertIn(prefix+f'{taken-1}\t3\t0', self.snapshot())
            self.lua.execute('deliveryFinished(true)')
            self.assertIn(prefix+f'{taken}\t3\t'+('3' if taken==3 else '0'), self.snapshot())

    def test_depot_success_notification_survives_unchanged_snapshots(self):
        prefix='R\tdepots\t'+b'jobs'.hex()+'\t'+b'Daily Deliveries'.hex()+'\t'
        self.snapshot()
        self.lua.execute('deliveryFinished(false)')
        self.assertIn(prefix+'1\t3\t0\t0\t0\t0', self.snapshot())
        self.lua.execute('deliveryFinished(true)')
        self.assertIn(prefix+'1\t3\t0\t0\t1\t0', self.snapshot())
        self.assertIn(prefix+'1\t3\t0\t0\t1\t0', self.snapshot())
        self.lua.execute('assert(nextListener==#__renodxTrackerEvents.keys+1);deliveryFinished(true)')
        self.assertIn(prefix+'1\t3\t0\t0\t2\t0', self.snapshot())

    def test_depot_own_delivery_notifies_its_objective(self):
        self.lua.execute("activeJob={domainDepotId='depot',packageProgress=2,delegateFromOther=false}")
        self.assertIn('1\t3\t8\t0\t0\t2', self.snapshot())
        self.lua.execute('activeJob=nil;deliveryFinished(true)')
        payload=self.snapshot()
        own=next(line for line in payload.splitlines() if line.startswith('R\tdepots\t'+b'depot'.hex()+'\t'))
        self.assertEqual(own.split('\t')[8], '1')

    def test_depot_notifications_reset_and_unregister_when_stopped(self):
        self.snapshot()
        self.lua.execute('deliveryFinished(true);GameInstance.player.roleId="accountB"')
        # Account identity changes must replace listeners even on a reused player.
        self.snapshot()
        self.lua.execute('assert(__renodxTrackerDepots.deliveries.jobs==nil)')
        cleanup=(Path(__file__).parents[2] / 'tracker/tracker_script.hpp').read_text(encoding='utf-8').split('R"cleanup(',1)[1].split(')cleanup"',1)[0]
        self.lua.execute(cleanup)
        self.lua.execute('assert(next(listeners)==nil and __renodxTrackerDepots==nil)')

    def test_swordmancy_counts_battle_clears_not_used_attempts_or_death(self):
        self.lua.execute('GameInstance.player.simulationTrainingSystem.curLevel=1;GameInstance.player.simulationTrainingSystem.dailyPlayCnt=0')
        prefix='R\tswordmancy\t'+b'daily'.hex()+'\t'+b'Trial of Swordmancy'.hex()+'\t'
        self.assertIn(prefix+'0\t2\t0',self.snapshot())
        self.lua.execute('for _,fn in pairs(listeners) do fn(nil,43) end')
        self.assertIn(prefix+'0\t2\t0',self.snapshot())
        self.lua.execute('GameInstance.player.simulationTrainingSystem.deadInGame=true;for _,fn in pairs(listeners) do fn(nil,44) end')
        self.assertIn(prefix+'0\t2\t0',self.snapshot())
        self.lua.execute('GameInstance.player.simulationTrainingSystem.deadInGame=false;for _,fn in pairs(listeners) do fn(nil,44) end')
        self.assertIn(prefix+'1\t2\t0',self.snapshot())
        self.assertIn(prefix+'1\t2\t0',self.snapshot())

    def test_swordmancy_abandon_event_is_retained_without_spending_attempt(self):
        self.lua.execute('GameInstance.player.simulationTrainingSystem.curLevel=1')
        self.snapshot()
        self.lua.execute('for _,fn in pairs(listeners) do fn(nil,43) end')
        prefix='R\tswordmancy\t'+b'daily'.hex()+'\t'+b'Trial of Swordmancy'.hex()+'\t'
        self.assertIn(prefix+'0\t2\t0\t0\t1', self.snapshot())
        self.assertIn(prefix+'0\t2\t0\t0\t1', self.snapshot())
        cleanup=(Path(__file__).parents[2] / 'tracker/tracker_script.hpp').read_text(encoding='utf-8').split('R"cleanup(',1)[1].split(')cleanup"',1)[0]
        self.lua.execute(cleanup)
        self.lua.execute('assert(next(listeners)==nil and __renodxTrackerTrial==nil)')

    def test_archery_counts_unlocked_daily_stars(self):
        self.assertNotIn('R\tarchery',self.snapshot())
        self.lua.execute('GameInstance.player.typhoeaArcherySystem.archeryData.lv=2')
        self.assertIn('0\t3\t0',self.snapshot())
        self.lua.execute('GameInstance.player.typhoeaArcherySystem.archeryData.dailyStarCount=3')
        self.assertIn('0\t3\t0',self.snapshot())
        self.lua.execute('GameInstance.player.typhoeaArcherySystem.archeryData.dailyStarCount=5')
        self.assertIn('2\t3\t0',self.snapshot())
        self.lua.execute('GameInstance.player.typhoeaArcherySystem.archeryData.dailyStarCount=6')
        self.assertIn('3\t3\t3',self.snapshot())

    def test_monitoring_outstanding_slots_timer_and_missions(self):
        self.assertNotIn('R\tmonitoring',self.snapshot())
        self.lua.execute("monitoringStations=list({{Item1='outpost'}});monitoringIds=list({10,11,12});monitoringStates={[10]=1,[11]=2,[12]=3}")
        payload=self.snapshot()
        self.assertIn('2\t3\t0\t110000\t1\t1',payload)
        self.assertEqual(payload.count('D\tmonitoring'),2)
        self.assertIn('G\tmonitoring',payload)
        self.lua.execute('monitoringStates[11]=1;monitoringStates[12]=1')
        self.assertIn('3\t3\t0\t0\t3\t0',self.snapshot())
        self.lua.execute('monitoringStates[10]=3;monitoringStates[11]=3;monitoringStates[12]=3')
        payload=self.snapshot()
        self.assertIn('0\t3\t3\t110000\t0\t0',payload)
        self.assertNotIn('D\tmonitoring',payload)

    def test_monitoring_skips_tasks_outside_current_rotation_without_shared_list(self):
        self.lua.execute("monitoringStations=list({{Item1='outpost'}});monitoringStates={[10]=1,[11]=-1,[12]=3}")
        payload=self.snapshot()
        self.assertNotIn('E\tmonitoring',payload)
        self.assertEqual(payload.count('D\tmonitoring'),1)

    def test_monitoring_locked_or_invalid_state(self):
        self.lua.execute("monitoringStations=list({{Item1='outpost'}});monitoringLevel=0")
        self.assertNotIn('R\tmonitoring',self.snapshot())
        self.lua.execute('monitoringLevel=1;monitoringIds=list({10});monitoringStates[10]=99')
        payload=self.snapshot()
        self.assertIn('E\tmonitoring',payload)
        self.assertNotIn('R\tmonitoring',payload)

    def test_cabin_output_and_next_production(self):
        self.lua.execute("rooms=list({{id='cabin',type=1,serialNum=1}})")
        payload=self.snapshot()
        self.assertIn('R\tcabins',payload)
        self.assertIn('2\t1\t4\t103600',payload)
        self.lua.execute('productCount=0;producing=false')
        self.assertIn('0\t1\t6\t0',self.snapshot())

    def test_growth_keeps_empty_slots_and_paused_timer_is_unknown(self):
        self.lua.execute("rooms=list({{id='growth',type=2,serialNum=1}});boxes={[0]={hasFormula=true,lastSyncTime=100000,scdMsg={RecipeId='recipe',Progress=0,IsReady=false}},[1]={hasFormula=false}}")
        payload=self.snapshot()
        self.assertEqual(payload.count('R\tgrowth'),2)
        self.assertIn('0\t1\t5\t103600',payload)
        self.assertIn('0\t1\t6\t0',payload)
        self.lua.execute('producing=false')
        self.assertIn('0\t1\t5\t0',self.snapshot())
        self.lua.execute('boxes[0].scdMsg.IsReady=true')
        self.assertIn('1\t1\t4\t0',self.snapshot())

    def test_reception_missing_clues_active_timer_and_reward(self):
        self.lua.execute('receptionUnlocked=true')
        self.assertIn('3\t7\t0\t0',self.snapshot())
        self.lua.execute('clueCount=7')
        self.assertIn('7\t7\t1\t0',self.snapshot())
        self.lua.execute('exchange=true')
        self.assertIn('7\t7\t5\t120000',self.snapshot())
        self.lua.execute('exchange=false;waiting=true')
        self.assertIn('7\t7\t4\t0',self.snapshot())

    def test_friend_ship_does_not_replace_own_room_progress(self):
        self.lua.execute('GameInstance.player.spaceship.isViewingFriend=true')
        payload=self.snapshot()
        for group in ('cabins','growth','reception'):
            self.assertIn('E\t'+group,payload)
            self.assertNotIn('R\t'+group,payload)

    def test_swordmancy_used_reward_attempts_do_not_prove_clears(self):
        self.assertNotIn('R\tswordmancy', self.snapshot())
        self.lua.execute('GameInstance.player.simulationTrainingSystem.curLevel=1')
        self.assertIn('0\t2\t0', self.snapshot())
        self.lua.execute('GameInstance.player.simulationTrainingSystem.dailyPlayCnt=0')
        self.assertIn('0\t2\t0', self.snapshot())
        self.lua.execute('GameInstance.player.simulationTrainingSystem.dailyPlayCnt=2')
        self.assertIn('0\t2\t0', self.snapshot())

    def test_gathering_catalog_cache_preserves_live_counts_and_expansion(self):
        self.lua.execute('''
        Tables.levelDescTable={a={showName='A'},b={showName='B'},c={showName='C'}}
        marksByLevel={};templateReads=0
        for _,id in ipairs({'a','b','c'}) do
            marksByLevel[id]=setmetatable({[id]={templateId='template',detail={displayItemId='item'}}},
                {__index=function(t,k) if k=='Count' then local n=0;for _ in pairs(t) do n=n+1 end;return n end end})
        end
        Tables.mapMarkTempTable={TryGetValue=function() templateReads=templateReads+1;return true,{markType=1} end}
        GameInstance.player.mapManager.GetLevelMarkData=function(_,map,level) return true,marksByLevel[level] end
        ''')
        self.assertEqual(self.snapshot().count('R\tgathering\t'),3)
        self.lua.execute('templateReads=0;doodad.curCount=0')
        payload=self.snapshot()
        self.assertEqual(self.lua.eval('templateReads'),0) # No idle rotating catalog rescan.
        self.assertIn('0\t5\t5',payload) # Every cached node still reads live progress.
        self.lua.execute("marksByLevel.a.new={templateId='template',detail={displayItemId='item'}}")
        self.assertEqual(self.snapshot().count('R\tgathering\t'),4) # Count change refreshes immediately.
        self.lua.execute("marksByLevel.a.new=nil;marksByLevel.a.replacement={templateId='template',detail={displayItemId='item'}}")
        self.lua.execute('for _,fn in pairs(listeners) do fn(nil,MessageConst.ON_MAP_MARK_RUNTIME_DATA_MODIFY) end')
        payload=self.snapshot()
        self.assertIn('replacement'.encode().hex(),payload) # Same-count edits invalidate through a map-data event.
        self.assertNotIn('R\tgathering\t'+ 'new'.encode().hex()+'\t',payload)
        self.lua.execute("templateReads=0;GameInstance.player.roleId='accountB'")
        self.assertEqual(self.snapshot().count('R\tgathering\t'),4)
        self.assertEqual(self.lua.eval('templateReads'),4) # Account change discards cache.
        self.lua.execute('GameInstance.player=nil')
        self.snapshot()
        self.assertTrue(self.lua.eval('__renodxTrackerGathering==nil'))

    def test_incremental_sampler_publishes_only_complete_account_snapshots(self):
        resume=(Path(__file__).parents[2]/'tracker/tracker_script.hpp').read_text(encoding='utf-8').split('R"resume(',1)[1].split(')resume"',1)[0]
        self.assertFalse(self.lua.execute(resume))
        self.lua.execute("_G.__renodxTrackerSamplerV1={run=function() local incremental=true\n"+SOURCE+"\nend}")
        pending=0
        for _ in range(32):
            ok,error,payload=self.lua.execute(resume)
            self.assertTrue(ok);self.assertEqual(error,'')
            if payload!='~pending': break
            pending+=1
        self.assertGreaterEqual(pending,1)
        self.assertLessEqual(pending,7) # Cheap phases share a bounded bridge call.
        self.assertIn('R\tdaily',payload);self.assertIn('R\tgathering',payload)
        self.assertEqual(self.lua.execute(resume)[2],'~pending')
        self.lua.execute("GameInstance.player.roleId='otherAccount'")
        for _ in range(32):
            ok,error,payload=self.lua.execute(resume)
            self.assertEqual(error,'')
            if payload!='~pending':break
        self.assertIn('otherAccount'.encode().hex(),payload)
        self.assertNotIn('accountA'.encode().hex(),payload)
        self.lua.execute("DateTimeUtils.GetCurrentTimestampBySeconds=function() return 179999 end")
        self.assertEqual(self.lua.execute(resume)[2],'~pending')
        self.lua.execute("DateTimeUtils.GetCurrentTimestampBySeconds=function() return 180001 end")
        for _ in range(32):
            ok,error,payload=self.lua.execute(resume)
            if payload!='~pending':break
        self.assertEqual(payload,'') # Reset crossed during collection: never publish mixed-day totals.

    def test_queue_never_suspends_native_iterators_or_uses_coroutines(self):
        self.lua.execute("""coroutine=nil;iteratorDepth=0
          local originalPairs=pairs
          local missions={};for i=1,24 do missions[i]={missionState=1} end
          CS.Beyond={Gameplay={MissionSystem={MissionState={Processing=1,Completed=2}}}}
          GameInstance.player.mission={missions=missions,GetMissionInfo=function(_,id)
            return {isVisible=true,missionName={GetText=function() return 'Daily: task '..id end}} end}
          pairs=function(value)
            local iter,state,key=originalPairs(value)
            if value~=missions then return iter,state,key end
            iteratorDepth=iteratorDepth+1
            return function(s,k)
              local nextKey,nextValue=iter(s,k)
              if nextKey==nil then iteratorDepth=iteratorDepth-1 end
              return nextKey,nextValue
            end,state,key
          end""")
        resume=(Path(__file__).parents[2]/'tracker/tracker_script.hpp').read_text().split('R"resume(',1)[1].split(')resume"',1)[0]
        self.lua.execute('_G.__renodxTrackerSamplerV1={run=function() local incremental=true\n'+SOURCE+'\nend}')
        for _ in range(100):
            ok,error,payload=self.lua.execute(resume)
            self.assertTrue(ok);self.assertEqual(error,'')
            self.assertEqual(self.lua.eval('iteratorDepth'),0)
            self.lua.execute("collectgarbage('collect')")
            if payload!='~pending':break
        self.assertEqual(payload.count('R\tdaily\t'),25)
        self.assertTrue(self.lua.eval('__renodxTrackerSamplerV1.batch==nil'))

    def test_failed_late_batch_rolls_back_the_whole_provider(self):
        self.lua.execute("""local missions={};for i=1,24 do missions[i]={missionState=1} end
          CS.Beyond={Gameplay={MissionSystem={MissionState={Processing=1,Completed=2}}}}
          GameInstance.player.mission={missions=missions,GetMissionInfo=function(_,id)
            if id==20 then error('late batch failure') end
            return {isVisible=true,missionName={GetText=function() return 'Daily: task '..id end}} end}""")
        resume=(Path(__file__).parents[2]/'tracker/tracker_script.hpp').read_text().split('R"resume(',1)[1].split(')resume"',1)[0]
        self.lua.execute('_G.__renodxTrackerSamplerV1={run=function() local incremental=true\n'+SOURCE+'\nend}')
        for _ in range(100):
            ok,error,payload=self.lua.execute(resume)
            self.assertEqual(error,'')
            if payload!='~pending':break
        self.assertIn('E\tdaily\t',payload)
        self.assertEqual(payload.count('R\tdaily\t'),1) # Other daily provider survives.
        self.assertIn('R\tgathering\t',payload)

    def test_expired_batch_is_discarded_before_another_getter(self):
        resume=(Path(__file__).parents[2]/'tracker/tracker_script.hpp').read_text().split('R"resume(',1)[1].split(')resume"',1)[0]
        self.lua.execute('_G.__renodxTrackerSamplerV1={run=function() local incremental=true\n'+SOURCE+'\nend}')
        self.assertEqual(self.lua.execute(resume)[2],'~pending')
        self.lua.execute("DateTimeUtils.GetCurrentTimestampBySeconds=function() return 100003 end;GameInstance.player.mission=setmetatable({},{__index=function() error('stale access') end})")
        self.assertEqual(self.lua.execute(resume),(True,'',''))
        self.assertTrue(self.lua.eval('__renodxTrackerSamplerV1.batch==nil'))

    def test_budget_slices_inside_a_provider_and_excludes_suspended_time(self):
        self.lua.execute("""cpuTime=0;reads=0
          CS.UnityEngine={Time=setmetatable({},{__index=function() return cpuTime end})}
          CS.Beyond={Gameplay={MissionSystem={MissionState={Processing=1,Completed=2}}}}
          local missions={};for i=1,240 do missions[i]={missionState=1} end
          GameInstance.player.mission={missions=missions,GetMissionInfo=function(_,id)
            cpuTime=cpuTime+.00015;reads=reads+1
            return {isVisible=true,missionName={GetText=function() return 'Daily: task '..id end}}
          end}""")
        resume=(Path(__file__).parents[2]/'tracker/tracker_script.hpp').read_text(encoding="utf-8").split('R"resume(',1)[1].split(')resume"',1)[0]
        self.lua.execute('_G.__renodxTrackerSamplerV1={run=function() local incremental=true\n'+SOURCE+'\nend}')
        slices=0;peak=0;partial=False
        for _ in range(200):
            before=self.lua.eval('cpuTime')
            ok,error,payload=self.lua.execute(resume)
            peak=max(peak,self.lua.eval('cpuTime')-before)
            self.assertTrue(ok);self.assertEqual(error,'')
            if payload!='~pending':break
            partial |= 0<self.lua.eval('reads')<240
            slices+=1
            self.lua.execute('cpuTime=cpuTime+.008333')
        self.assertTrue(partial);self.assertGreater(slices,20)
        self.assertLessEqual(peak,.00195) # Soft .75 ms budget plus up to eight indivisible getters.
        self.assertEqual(payload.count('R\tdaily\t'),241)
        times=[float(line.split('\t')[2]) for line in payload.splitlines() if line.startswith('P\tdaily\t')]
        self.assertAlmostEqual(sum(times),36,places=3) # Frame waits are not provider CPU time.

    def enable_events(self):
        self.event_driven=True
        self.lua.execute("""local names={'ON_ADVENTURE_TASK_MODIFY','ON_DAILY_ACTIVATION_MODIFY','ON_SYNC_ALL_MISSION','ON_MISSION_STATE_CHANGE',
          'ON_BATTLE_PASS_SEASON_UPDATE','ON_BATTLE_PASS_LEVEL_UPDATE','ON_BATTLE_PASS_TRACK_UPDATE','ON_BATTLE_PASS_TASK_UPDATE',
          'ON_BATTLE_PASS_TASK_BASIC_INFO_UPDATE','ON_BATTLE_PASS_TASK_READ_UPDATE','ON_BATTLE_PASS_TAKE_REWARD_RESPONSE'}
          for i,name in ipairs(names) do MessageConst[name]=100+i end
          function emit(name) for _,fn in pairs(listeners) do fn(nil,MessageConst[name]) end end
          missionReads=0;missionName='Daily: task'
          CS.Beyond.Gameplay.MissionSystem={MissionState={Processing=1,Completed=2}}
          GameInstance.player.mission={missions={one={missionState=1}},GetMissionInfo=function()
            missionReads=missionReads+1
            return {isVisible=true,missionName={GetText=function() return missionName end}} end}""")

    def test_events_cache_idle_categories_and_refresh_only_affected_data(self):
        self.enable_events()
        first=self.snapshot()
        for _ in range(20): self.assertEqual(self.snapshot(),first)
        self.assertEqual(self.lua.eval('missionReads'),1)
        self.lua.execute("task.progress=9;emit('ON_BATTLE_PASS_TASK_UPDATE')")
        self.assertEqual(self.snapshot(),first)
        self.lua.execute("emit('ON_ADVENTURE_TASK_MODIFY');emit('ON_MISSION_STATE_CHANGE')")
        self.assertIn('9\t10\t0',self.snapshot())
        self.assertEqual(self.lua.eval('missionReads'),2)
        for timestamp in (100031,100038,100060,100300,103600):
            self.lua.execute(f'DateTimeUtils.GetCurrentTimestampBySeconds=function() return {timestamp} end')
            self.snapshot()
            self.assertEqual(self.lua.eval('missionReads'),2)
        self.lua.execute("missionName='Daily: changed';emit('ON_MISSION_STATE_CHANGE')")
        self.assertIn('Daily: changed'.encode().hex(),self.snapshot())

    def test_gathering_events_and_deadline_replace_idle_scans(self):
        self.enable_events()
        self.lua.execute("""gatherReads=0;local get=GameInstance.player.doodadSystem.GetDoodadSystemDataByMarkInst
          GameInstance.player.doodadSystem.GetDoodadSystemDataByMarkInst=function(...)
            gatherReads=gatherReads+1;return get(...) end""")
        self.snapshot()
        for timestamp in (100001,100030,100060,100119):
            self.lua.execute(f'DateTimeUtils.GetCurrentTimestampBySeconds=function()return {timestamp} end')
            self.snapshot()
        self.assertEqual(self.lua.eval('gatherReads'),1)
        self.lua.execute('DateTimeUtils.GetCurrentTimestampBySeconds=function()return 100121 end')
        self.snapshot();self.snapshot()
        self.assertEqual(self.lua.eval('gatherReads'),2)
        self.lua.execute("doodad.curCount=0;emit('ON_DOODAD_GROUP_DATA_CHANGE')")
        self.assertIn('0\t5\t5',self.snapshot())
        self.assertEqual(self.lua.eval('gatherReads'),3)
        self.lua.execute("emit('ON_MAP_MARK_RUNTIME_DATA_CHANGED')")
        self.snapshot()
        self.assertEqual(self.lua.eval('gatherReads'),4)

    def test_extended_categories_stay_idle_and_refresh_independently(self):
        self.enable_events()
        self.lua.execute("""activityReads=0;shopReads=0;roomReads=0
          local getActivities=GameInstance.player.activitySystem.GetAllActivities
          GameInstance.player.activitySystem.GetAllActivities=function(...)
            activityReads=activityReads+1;return getActivities(...) end
          local getShop=GameInstance.player.shopSystem.GetShopData
          GameInstance.player.shopSystem.GetShopData=function(...)
            shopReads=shopReads+1;return getShop(...) end
          GameInstance.player.spaceship={isViewingFriend=false,GetRoomsWithSort=function()
            roomReads=roomReads+1;return list({}) end,TryGetRoom=function()return false end}
          Tables.spaceshipConst={guestRoomClueExtensionId='guest'}""")
        self.snapshot()
        reads=self.lua.eval('{activityReads,shopReads,roomReads}')
        expected=[reads[i] for i in range(1,4)]
        self.assertEqual(expected,[1,1,2])
        for _ in range(60): self.snapshot()
        self.assertEqual([self.lua.eval(v) for v in ('activityReads','shopReads','roomReads')],expected)
        self.lua.execute("emit('ON_ACTIVITY_UPDATED')")
        self.snapshot()
        self.assertEqual(self.lua.eval('activityReads'),2)
        self.assertEqual(self.lua.eval('shopReads'),1)
        self.lua.execute("emit('ON_BUY_ITEM_SUCC')")
        self.snapshot()
        self.assertEqual(self.lua.eval('shopReads'),2)
        self.lua.execute("emit('ON_SPACESHIP_GROW_CABIN_MODIFY')")
        self.snapshot()
        self.assertEqual(self.lua.eval('roomReads'),3)
        self.lua.execute("emit('ON_SPACESHIP_MANUFACTURING_STATION_COLLECT')")
        self.snapshot()
        self.assertEqual(self.lua.eval('roomReads'),4)
        self.lua.execute("GameInstance.player.inventory.curStamina=151;emit('ON_STAMINA_CHANGED')")
        self.assertIn('151\t240',self.snapshot())

    def test_language_event_refreshes_cached_rows_and_metadata(self):
        self.enable_events()
        self.lua.execute("MessageConst.ON_SWITCH_LANGUAGE=9999")
        self.snapshot()
        self.lua.execute("missionName='Daily: localized';emit('ON_SWITCH_LANGUAGE')")
        self.assertIn('Daily: localized'.encode().hex(),self.snapshot())
        self.assertEqual(self.lua.eval('missionReads'),2)
        self.snapshot()
        self.assertEqual(self.lua.eval('missionReads'),2)
        self.assertTrue(self.lua.eval('__renodxTrackerEvents.languageDirty==nil'))

    def test_event_during_collection_is_not_acknowledged_as_collected(self):
        self.enable_events()
        self.lua.execute("""local get=GameInstance.player.mission.GetMissionInfo;once=true
          GameInstance.player.mission.GetMissionInfo=function(...)
            if once then once=false;emit('ON_MISSION_STATE_CHANGE') end
            return get(...) end""")
        self.snapshot();self.snapshot();self.snapshot()
        self.assertEqual(self.lua.eval('missionReads'),2)

    def test_event_subscriptions_reset_and_cleanup_without_leaks(self):
        self.enable_events();self.snapshot()
        self.lua.execute("oldEvents=__renodxTrackerEvents;GameInstance.player.roleId='other'")
        self.snapshot()
        self.assertTrue(self.lua.eval('oldEvents~=__renodxTrackerEvents'))
        self.assertTrue(self.lua.eval('(function() for _,key in ipairs(oldEvents.keys) do if listeners[key] then return false end end return true end)()'))
        cleanup=(Path(__file__).parents[2]/'tracker/tracker_script.hpp').read_text(encoding='utf-8').split('R"cleanup(',1)[1].split(')cleanup"',1)[0]
        self.lua.execute(cleanup)
        self.assertTrue(self.lua.eval('__renodxTrackerEvents==nil and next(listeners)==nil'))

    def test_battlepass_rewards_refresh_on_confirmed_claim_event(self):
        self.enable_events()
        self.lua.execute("""BattlePassUtils.CheckBattlePassSeasonValid=function() return true end
          GEnums.BPTrackType={FREE=1};claimed=false
          Tables.battlePassSeasonTable={season={maxLevel=2,levelGroupId='levels',ovrLvRewardGroupId='override'}}
          Tables.battlePassLevelTable={levels={levelInfos=dict({[1]={freeRewardId='reward'}})}}
          Tables.battlePassOverrideLevelTable=dict({})
          Tables.battlePassTrackTable=dict({free={trackType=1}})
          Tables.rewardTable=dict({reward={itemBundles=list({{id='item',count=10}})}})
          GameInstance.player.battlePassSystem={seasonData={seasonId='season',closeTime=100005},
            levelData={currLevel=1,currExp=0},taskData={taskInfos={}},trackData={trackRewards={free={
              recurringTimes=0,rewardGainedLevel={Contains=function()return claimed end}}}}}""")
        self.assertIn('1\t1\t1\t100005',self.snapshot())
        self.lua.execute('claimed=true')
        self.assertIn('1\t1\t1\t100005',self.snapshot())
        self.lua.execute("emit('ON_BATTLE_PASS_TAKE_REWARD_RESPONSE')")
        self.assertIn('0\t1\t2\t100005',self.snapshot())
        self.lua.execute('claimed=false;DateTimeUtils.GetCurrentTimestampBySeconds=function()return 100006 end')
        self.assertIn('1\t1\t1\t100005',self.snapshot()) # Published deadline bypasses recovery wait.

    def test_failed_provider_is_retried_and_logout_unsubscribes_events(self):
        self.enable_events()
        self.lua.execute('oldGetter=GameInstance.player.mission.GetMissionInfo;GameInstance.player.mission.GetMissionInfo=function()error("not ready")end')
        self.assertIn('E\tdaily',self.snapshot())
        self.lua.execute('GameInstance.player.mission.GetMissionInfo=oldGetter;emit("ON_MISSION_STATE_CHANGE")')
        self.assertNotIn('E\tdaily',self.snapshot())
        self.lua.execute('oldKeys=__renodxTrackerEvents.keys;GameInstance.player=nil')
        self.assertEqual(self.snapshot(),'')
        self.assertTrue(self.lua.eval('__renodxTrackerEvents==nil and next(listeners)==nil'))

    def test_missing_event_reports_unavailable_without_polling(self):
        self.enable_events()
        self.lua.execute('MessageConst.ON_MISSION_STATE_CHANGE=nil')
        self.snapshot();self.snapshot()
        self.assertEqual(self.lua.eval('missionReads'),0)
        self.assertIn('E\tdaily',self.snapshot())
        self.lua.execute('MessageConst.ON_MISSION_STATE_CHANGE=104;DateTimeUtils.GetCurrentTimestampBySeconds=function() return 100031 end')
        self.snapshot();self.snapshot()
        self.assertEqual(self.lua.eval('missionReads'),1)

    def test_negative_mission_cache_reduces_calls_and_keeps_daily_live(self):
        self.lua.execute("""reads=0
          CS.Beyond={Gameplay={MissionSystem={MissionState={Processing=1,Completed=2}}}}
          local missions={};for i=1,240 do missions[i]={missionState=1,acceptTime=100000} end
          GameInstance.player.mission={missions=missions,GetMissionInfo=function(_,id)
            reads=reads+1
            return {isVisible=true,missionName={GetText=function()
              return id==1 and 'Daily: live' or 'Ordinary quest' end}} end}""")
        self.snapshot()
        self.assertEqual(self.lua.eval('reads'),240)
        for _ in range(29): self.snapshot()
        self.assertEqual(self.lua.eval('reads'),269) # Previously 7,200 native info/name lookups.
        self.lua.execute('GameInstance.player.mission.missions[1].missionState=2')
        self.assertIn('dailyquest:1'.encode().hex(),self.snapshot())
        self.assertEqual(self.lua.eval('reads'),270)
        self.lua.execute('GameInstance.player.mission.missions[2].missionState=2;GameInstance.player.mission.missions[3].acceptTime=100001')
        self.snapshot()
        self.assertEqual(self.lua.eval('reads'),273)
        self.lua.execute('GameInstance.player.mission.missions[241]={missionState=1};GameInstance.player.mission.missions[4]=nil')
        self.snapshot()
        self.assertEqual(self.lua.eval('reads'),275)
        self.assertTrue(self.lua.eval('__renodxTrackerText.missions.entries[4]==nil'))
        self.lua.execute('DateTimeUtils.GetCurrentTimestampBySeconds=function() return 100031 end')
        self.snapshot()
        self.assertEqual(self.lua.eval('reads'),515)
        self.lua.execute("GameInstance.player.roleId='newAccount'")
        self.snapshot()
        self.assertEqual(self.lua.eval('reads'),755)
        self.lua.execute('Utils.getNextCommonServerRefreshTime=function() return 180001 end')
        self.snapshot()
        self.assertEqual(self.lua.eval('reads'),995)
        self.lua.execute('local old=GameInstance.player.mission;GameInstance.player.mission={missions=old.missions,GetMissionInfo=old.GetMissionInfo}')
        self.snapshot()
        self.assertEqual(self.lua.eval('reads'),1235)

    def test_cheap_mission_batches_share_bridge_calls(self):
        self.lua.execute("""CS.UnityEngine={Time={realtimeSinceStartupAsDouble=0}}
          CS.Beyond={Gameplay={MissionSystem={MissionState={Processing=1,Completed=2}}}}
          local missions={};for i=1,240 do missions[i]={missionState=1} end
          GameInstance.player.mission={missions=missions,GetMissionInfo=function()
            return {isVisible=true,missionName={GetText=function() return 'Ordinary quest' end}} end}""")
        resume=(Path(__file__).parents[2]/'tracker/tracker_script.hpp').read_text(encoding='utf-8').split('R"resume(',1)[1].split(')resume"',1)[0]
        self.lua.execute('_G.__renodxTrackerSamplerV1={run=function() local incremental=true\n'+SOURCE+'\nend}')
        for calls in range(1,5):
            ok,error,payload=self.lua.execute(resume)
            self.assertTrue(ok);self.assertEqual(error,'')
            if payload!='~pending':break
        self.assertEqual(calls,2)
        self.assertIn('R\tgathering',payload)

    def test_static_daily_metadata_refreshes_without_freezing_live_task_progress(self):
        self.snapshot()
        self.lua.execute("""Tables.adventureTaskTable.c={taskType=1,taskDesc='New task'}
          GameInstance.player.adventure.adventureBookData.adventureTasks.TryGetValue=function() return true,task end
          task.progress=8""")
        payload=self.snapshot()
        self.assertEqual(payload.count('D\tdaily\t'),1)
        self.assertIn('8\t10\t0',payload)
        self.lua.execute('DateTimeUtils.GetCurrentTimestampBySeconds=function() return 100031 end')
        self.assertEqual(self.snapshot().count('D\tdaily\t'),2)
        self.lua.execute("Tables.adventureTaskTable=dict({a=Tables.adventureTaskTable.a})")
        self.assertEqual(self.snapshot().count('D\tdaily\t'),1)

    def test_text_cache_bounds_rich_text_variants_even_when_plain_text_is_unchanged(self):
        self.snapshot()
        self.lua.execute("__renodxTrackerText.count=4096;__renodxTrackerText.plain.obsolete='old';Tables.adventureTaskTable.a.taskDesc='<b>Changed markup</b>'")
        self.snapshot()
        self.assertTrue(self.lua.eval('__renodxTrackerText.plain.obsolete==nil and __renodxTrackerText.count<4096'))

    def test_cached_encoding_reads_live_progress_and_resets_on_account_change(self):
        self.snapshot()
        self.lua.execute("""hexCalls=0;local format=string.format
          string.format=function(pattern,...) if pattern=='%02x' then hexCalls=hexCalls+1 end;return format(pattern,...) end
          task.progress=7""")
        payload=self.snapshot()
        self.assertIn('7\t10\t0',payload)
        self.assertEqual(self.lua.eval('hexCalls'),0)
        self.lua.execute("GameInstance.player.roleId='otherAccount'")
        self.snapshot()
        self.assertGreater(self.lua.eval('hexCalls'),0)

    def test_provider_timings_keep_activity_data(self):
        self.lua.execute("local t=0;CS.UnityEngine={Time=setmetatable({},{__index=function() t=t+.001;return t end})}")
        payload=self.snapshot()
        self.assertIn('P\tdaily\t1.000000',payload)
        self.assertIn('R\tdaily',payload)
        self.assertIn('P\tgathering',payload)
        self.assertNotIn('E\t',payload)

    def test_actual_progress_and_localization(self):
        result = self.snapshot()
        self.assertNotIn('E\t', result)
        self.assertIn('40\t100\t0', result)
        self.assertEqual(result.count('R\tdaily\t'), 1)
        self.assertIn('6\t10\t0', result)

    def test_mission_details_do_not_replace_totals(self):
        payload=self.snapshot()
        self.assertIn('D\tdaily\t',payload)
        self.assertIn('4\t10\t0',payload)
        self.assertIn('3\t5\t0',payload)
        self.lua.execute('GameInstance.player.adventure.adventureBookData.dailyActivation=100')
        self.assertNotIn('D\tdaily\t',self.snapshot())

    def test_weekly_mission_details_and_goal(self):
        self.lua.execute('''
        GEnums.ActivityConditionalStageState={Completed={GetHashCode=function() return 2 end}}
        Tables.activityWeeklyTaskTable=dict({t={desc='Use %d sanity',progressToCompare=1500,displayFactor=1}})
        weekly={score=6,taskInfo={t={Item1=1,Item2=960}}}
        GameInstance.player.activitySystem.GetActivity=function() return weekly end
        ''')
        payload=self.snapshot()
        self.assertIn('960\t1500\t0',payload)
        self.lua.execute('weekly.score=10')
        payload=self.snapshot()
        self.assertNotIn('960\t1500',payload)
        self.assertIn('5\t5\t3',payload)

    def test_region_metadata_and_numbered_farm_plots(self):
        self.lua.execute('GameInstance.player.facSoilSystem.regionNodes[1].Soil[456]=soil;GameInstance.player.facSoilSystem.regionNodes[2]={Soil={[999]=soil}}')
        payload=self.snapshot()
        names=[bytes.fromhex(line.split('\t')[3]).decode() for line in payload.splitlines() if line.startswith('R\tfarms\t')]
        self.assertTrue(any('Valley IV - Plot 1' in name for name in names))
        self.assertTrue(any('Valley IV - Plot 2' in name for name in names))
        self.assertTrue(any('Wuling - Plot 1' in name for name in names))
        self.assertFalse(any('456' in name or '999' in name for name in names))
        for group in ['depots','settlements','shops','recycling','gathering','farms']:
            self.assertIn('G\t'+group+'\t',payload)

    def test_claimed_and_claimable_are_distinct(self):
        self.lua.execute('''
        UIUtils={getRewardFirstItem=function() return {count=60} end}
        task.isComplete=true
        ''')
        self.assertIn('100\t100\t1', self.snapshot())
        self.lua.execute('task.isRewarded=true')
        self.assertIn('40\t100\t0', self.snapshot())
        self.lua.execute('GameInstance.player.adventure.adventureBookData.dailyActivation=100')
        self.assertIn('100\t100\t1', self.snapshot())
        self.lua.execute('GameInstance.player.adventure.adventureBookData.dailyRewardedActivation=100')
        self.assertIn('100\t100\t2', self.snapshot())

    def test_logout_clears_data(self):
        self.lua.execute('GameInstance.player=nil')
        self.assertEqual(self.snapshot(), '')

    def test_battle_pass_deadline_is_independent_of_mission_provider(self):
        self.lua.execute('''
        BattlePassUtils.CheckBattlePassSeasonValid=function() return true end
        GameInstance.player.battlePassSystem={seasonData={closeTime=2000000}}
        ''')
        payload = self.snapshot()
        self.assertIn('C\tbattlepass\t2000000', payload)
        self.assertIn('E\tbattlepass', payload)
        self.lua.execute('BattlePassUtils.CheckBattlePassSeasonValid=function() return false end')
        self.assertNotIn('C\tbattlepass', self.snapshot())

    def test_clock_failure_is_reported(self):
        self.lua.execute("Utils.getNextCommonServerRefreshTime=function() error('clock unavailable') end")
        ok, error, payload = self.lua.execute(SOURCE)
        self.assertTrue(ok)
        self.assertIn('clock unavailable', error)
        self.assertEqual(payload, '')

    def test_invalid_progress_is_isolated_to_its_provider(self):
        self.lua.execute('GameInstance.player.adventure.adventureBookData.dailyActivation=nil')
        payload = self.snapshot()
        self.assertIn('E\tdaily', payload)
        self.assertNotIn('R\tdaily', payload)
        self.assertIn('R\tweekly', payload)

    def test_one_failed_provider_does_not_hide_others(self):
        self.lua.execute('GameInstance.player.adventure=nil')
        result = self.snapshot()
        self.assertIn('E\tdaily', result)
        self.assertNotIn('R\tdaily', result)
        self.assertIn('R\tweekly', result)

    def test_missing_clock_invalidates_snapshot(self):
        self.lua.execute('Utils.getNextCommonServerRefreshTime=nil')
        ok, error, payload = self.lua.execute(SOURCE)
        self.assertTrue(ok)
        self.assertIn('getNextCommonServerRefreshTime', error)
        self.assertEqual(payload, '')

    def test_world_cooldowns_and_farm_readiness(self):
        result = self.snapshot()
        self.assertIn('0\t1\t5\t100030', result)
        self.assertIn('50\t100\t5\t100060', result)
        self.assertIn('2\t5\t4\t100120', result)
        self.lua.execute('cooldown=0;soil.canHarvest=true;soil.progressRatio=1')
        result = self.snapshot()
        self.assertIn('1\t1\t4\t0', result)
        self.assertIn('100\t100\t4\t0', result)

    def test_levels_sharing_map_marks_do_not_duplicate_nodes(self):
        self.lua.execute("Tables.levelDescTable.other={showName='Other level'}")
        self.assertEqual(self.snapshot().count('R\tgathering\t'), 1)

    def test_delivery_in_progress_is_not_finished(self):
        self.lua.execute('depotData.canPack=false;depotDelivery={delegateToOther=false,delegateFromOther=false}')
        self.assertIn('0\t1\t8\t0', self.snapshot())
        self.lua.execute('depotDelivery=nil')
        self.assertIn('1\t1\t3\t180000', self.snapshot())

    def test_depleted_nodes_keep_replenishment_timer(self):
        self.lua.execute('doodad.curCount=0')
        self.assertIn('0\t5\t5\t100120', self.snapshot())

    def test_unknown_credit_data_is_not_claimed(self):
        self.lua.execute('GameInstance.player.globalVar.TryGetServerVar=function() return false,0 end')
        self.assertIn('0\t1\t7\t0', self.snapshot())

    def test_staged_cultivation(self):
        self.lua.execute('''
        soil.soilStage=0
        Tables.plantingDataTable=dict({soil={plantingSteps=list({{plantingStepType=2},{plantingStepType=1}}),rewardId='reward'}})
        Tables.rewardSoilTable={reward={itemBundles=list({{id='item'}})}}
        GameInstance.player.facSoilSystem.GetSoilShow=function() return nil end
        ''')
        self.assertIn('0\t100\t5\t0', self.snapshot())
        self.lua.execute('soil.soilStage=1')
        self.assertIn('100\t100\t4\t0', self.snapshot())

    def test_farm_harvest_estimate_includes_future_growth(self):
        self.lua.execute('''
        soil.soilStage=0
        local grow={plantingStepType=2,plantingStepParameter={valueIntList=list({3600})}}
        Tables.plantingDataTable=dict({soil={plantingSteps=list({grow,{plantingStepType=3},grow,{plantingStepType=1}}),rewardId='reward'}})
        Tables.rewardSoilTable={reward={itemBundles=list({{id='item'}})}}
        function soil:Equals(other) return self==other end
        GameInstance.player.facSoilSystem.GetSoilShow=function() return {soilNode=soil,GetRemainTime=function() return 600 end} end
        ''')
        self.assertIn('100\t5\t104200',self.snapshot())
        self.lua.execute('''
        GameInstance.player.facSoilSystem.GetSoilShow=function() return nil end
        soil.growTime=2400000;soil.recordTime=99400000
        DateTimeUtils.GetCurrentTimestampByMilliseconds=function() return 100000000 end
        ''')
        self.assertIn('100\t5\t104200',self.snapshot())
        self.lua.execute('DateTimeUtils.GetCurrentTimestampByMilliseconds=function() return 100060000 end')
        self.assertIn('100\t5\t104140',self.snapshot())
        self.lua.execute('soil.growTime=4000000')
        self.assertIn('100\t5\t103600',self.snapshot())
        self.lua.execute('soil.soilStage=1')
        self.assertIn('100\t4\t103600',self.snapshot())
        self.lua.execute('soil.isWaterGunWorking=true')
        self.assertIn('100\t5\t103600\t0\t3',self.snapshot())
        self.lua.execute('soil.isWaterGunWorking=false;soil.waterBehaviorType=2')
        self.assertIn('100\t5\t103600\t0\t3',self.snapshot())
        self.lua.execute('soil.waterBehaviorType=1')
        self.assertIn('100\t4\t103600\t0\t1',self.snapshot())
        self.lua.execute('soil.soilStage=3')
        self.assertIn('100\t100\t4\t0',self.snapshot())
        self.assertNotIn(' - Harvest'.encode().hex(),self.snapshot())

    def test_empty_farm_is_available_for_replant_tracking(self):
        self.lua.execute('soil.hasSeed=false;Tables.plantingDataTable=dict({})')
        rows=[line for line in self.snapshot().splitlines() if line.startswith('R\tfarms\t')]
        self.assertTrue(rows)
        self.assertTrue(all(line.split('\t')[6]=='6' for line in rows))

    def test_elastic_goods_only_shows_regional_allowance(self):
        payload = self.snapshot()
        self.assertEqual(payload.count('R\tshops\t'), 1)
        self.assertIn('shop:allowance'.encode().hex(), payload)
        self.assertNotIn('shop:instance'.encode().hex(), payload)
        self.assertIn('8\t20\t4\t180000', payload)
        self.assertIn('8\t20\t4\t180000\t10', payload)
        self.assertIn('A\t' + 'accountA'.encode().hex(), payload)
        self.assertNotIn('raid_score'.encode().hex(), payload)

    def test_settlement_cap_timer(self):
        self.assertIn('25\t100\t4\t110800', self.snapshot())
        self.lua.execute('DateTimeUtils.GetCurrentTimestampBySeconds=function() return 100001 end')
        self.assertIn('25\t100\t4\t110800', self.snapshot())
        self.lua.execute('DateTimeUtils.GetCurrentTimestampBySeconds=function() return 100000 end')
        self.lua.execute('settlement.timeLimitTdGainEffect=100;settlement.tdGainEffectExpirationTs=103600')
        self.assertIn('25\t100\t4\t107200', self.snapshot())

    def test_protocol_pass_claimable_rewards_subtract_collected_repeats(self):
        self.lua.execute('''
        BattlePassUtils.CheckBattlePassSeasonValid=function()return true end
        GEnums.BPTrackType={FREE=1,ORIGINIUM=2,PAY=3}
        Tables.battlePassSeasonTable={season={maxLevel=2,levelGroupId='levels',ovrLvRewardGroupId='override'}}
        Tables.battlePassLevelTable={levels={levelInfos=dict({
          [1]={freeRewardId='reward',payRewardId='reward'},
          [2]={freeRewardId='reward',payRewardId='reward'},
          [3]={freeRewardId='reward',payRewardId='reward',isRecurring=true,levelExp=1000}})}}
        Tables.battlePassOverrideLevelTable=dict({})
        Tables.battlePassTrackTable=dict({free={trackType=1},paid={trackType=3}})
        Tables.rewardTable=dict({reward={itemBundles=list({{id='item',count=10}})}})
        free={recurringTimes=1,rewardGainedLevel={Contains=function()return false end}}
        paid={recurringTimes=0,rewardGainedLevel={Contains=function(_,level)return level==1 end}}
        GameInstance.player.battlePassSystem={seasonData={seasonId='season',closeTime=150000},
          levelData={currLevel=2,currExp=3500},trackData={trackRewards={free=free}},taskData={taskInfos={}}}
        ''')
        self.assertIn('4\t4\t1\t150000\t2',self.snapshot())
        self.lua.execute('GameInstance.player.battlePassSystem.trackData.trackRewards.paid=paid')
        self.assertIn('8\t8\t1\t150000\t5',self.snapshot())
        self.lua.execute('free.recurringTimes=3;paid.recurringTimes=3;free.rewardGainedLevel.Contains=function()return true end;paid.rewardGainedLevel.Contains=function()return true end')
        self.assertIn('0\t1\t2\t150000\t0',self.snapshot())

    def test_battle_pass_conditions_and_rewards(self):
        self.lua.execute('''
        BattlePassUtils.CheckBattlePassSeasonValid=function() return true end
        BattlePassUtils.CheckTaskVisible=function() return true,true,true end
        BattlePassUtils.CheckLabelVisible=function() return true,true,true end
        Tables.battlePassTaskSubLabelMapTable=dict({})
        Tables.battlePassTaskLabelTable={weekly={name='Weekly missions'}}
        Tables.battlePassSeasonTable={season={maxLevel=60,levelGroupId='levels'}}
        Tables.battlePassLevelTable={levels={levelInfos=dict({[61]={levelExp=1000}})}}
        bpTask={hostLabel={labelId='weekly'},taskState=1,completeConditions={GetAndConditionVal=function() return 3 end}}
        GameInstance.player.battlePassSystem={seasonData={seasonId='season'},levelData={currLevel=41,currExp=0},trackData={trackRewards={}},taskData={taskInfos={bp=bpTask}}}
        Tables.battlePassTaskTable=dict({bp={opType=1,conditionIds=list({'c'}),name='Do %d things',formatType=true}})
        Tables.battlePassConditionTable=dict({c={progressToCompare=10}})
        ''')
        self.lua.execute("""labelReads=0;conditionReads=0
          BattlePassUtils.CheckLabelVisible=function() labelReads=labelReads+1;return true,true,true end
          local get=Tables.battlePassConditionTable.TryGetValue
          Tables.battlePassConditionTable.TryGetValue=function(...) conditionReads=conditionReads+1;return get(...) end""")
        self.assertIn('30\t100\t0\t0', self.snapshot())
        self.assertIn('Do 10 things'.encode().hex(),self.snapshot())
        self.assertEqual(self.lua.eval('labelReads'),2) # One per cycle; parent is the same label.
        self.assertEqual(self.lua.eval('conditionReads'),1) # Target and formatted goal share metadata.
        self.lua.execute('bpTask.hostGroup={taskGroupId=1,disableTime=150000};BattlePassUtils.CheckGroupVisible=function()return true,true,true end')
        self.assertIn('30\t100\t0\t150000',self.snapshot())
        self.lua.execute('bpTask.hostGroup=nil')
        self.assertIn('41\t60\t0\t0', self.snapshot())
        self.lua.execute('bpTask.taskState=2')
        self.assertIn('100\t100\t1\t0', self.snapshot())
        self.lua.execute('bpTask.taskState=3')
        self.assertIn('100\t100\t2\t0', self.snapshot())
        self.lua.execute('GameInstance.player.battlePassSystem.levelData={currLevel=60,currExp=3500}')
        self.assertIn('Limitless repeats completed: 3'.encode().hex(), self.snapshot())
        self.assertIn('500\t1000\t0\t0', self.snapshot())
        self.lua.execute('''
        Tables.battlePassTaskLabelTable.current={name='Current missions'}
        Tables.battlePassTaskLabelTable.event={name='Event missions'}
        Tables.battlePassTaskSubLabelMapTable.sub={parentLabelId='weekly'}
        for id,label in pairs({second='sub',third='current',fourth='event',hidden='event'}) do
            Tables.battlePassTaskTable[id]=Tables.battlePassTaskTable.bp
            GameInstance.player.battlePassSystem.taskData.taskInfos[id]={hostLabel={labelId=label},taskState=1,
                completeConditions={GetAndConditionVal=function() return 5 end}}
        end
        BattlePassUtils.CheckTaskVisible=function(id) return true,id~='hidden',true end
        ''')
        payload = self.snapshot()
        self.assertEqual(payload.count('R\tbattlepass\t'), 6)  # Level, repeats, three category summaries.
        self.assertIn('75\t100\t0\t0', payload)
        self.assertEqual(sum(line.endswith('50\t100\t0\t0\t0') for line in payload.splitlines()
                             if line.startswith('R\tbattlepass\t')), 2)
        self.lua.execute('Tables.battlePassTaskLabelTable.weekly.sortId=1;Tables.battlePassTaskLabelTable.current.sortId=2;Tables.battlePassTaskLabelTable.event.sortId=3')
        ordered=self.snapshot()
        for label,order in [('weekly',1),('current',2),('event',3)]:
            entry=next(line for line in ordered.splitlines() if line.startswith('R\tbattlepass\t'+('missions:'+label).encode().hex()+'\t'))
            self.assertTrue(entry.endswith('\t'+str(order)))

        self.lua.execute("""groupReads=0;labelReads=0;hiddenGroup=false
          for _,task in pairs(GameInstance.player.battlePassSystem.taskData.taskInfos) do
            task.hostGroup={taskGroupId='shared',disableTime=150000}
          end
          BattlePassUtils.CheckGroupVisible=function() groupReads=groupReads+1;return true,true,not hiddenGroup end""")
        self.snapshot()
        self.assertEqual(self.lua.eval('groupReads'),1)
        self.assertEqual(self.lua.eval('labelReads'),4)
        self.lua.execute('hiddenGroup=true')
        self.assertNotIn('D\tbattlepass',self.snapshot())
        self.assertEqual(self.lua.eval('groupReads'),2) # False cached too, refreshed next cycle.
        self.lua.execute('hiddenGroup=false;Tables.battlePassConditionTable.c.progressToCompare=20;DateTimeUtils.GetCurrentTimestampBySeconds=function() return 100031 end')
        self.assertIn('Do 20 things'.encode().hex(),self.snapshot())



class ResetCheckTests(unittest.TestCase):
    def test_reset_check_uses_only_account_and_reset(self):
        lua=LuaRuntime(unpack_returned_tuples=True)
        lua.execute("GameInstance={player={roleId='A'}};reset=180000;Utils={getNextCommonServerRefreshTime=function()return reset end}")
        script=(Path(__file__).parents[2]/'tracker/tracker_script.hpp').read_text(encoding='utf-8').split('R"reset(',1)[1].split(')reset"',1)[0]
        self.assertEqual(lua.execute(script),(True,'','41:180000'))
        lua.execute('reset=266400')
        self.assertEqual(lua.execute(script),(True,'','41:266400'))
        lua.execute("GameInstance.player.roleId='B'")
        self.assertEqual(lua.execute(script),(True,'','42:266400'))
        lua.execute('GameInstance.player=nil')
        self.assertEqual(lua.execute(script),(True,'',''))

if __name__ == '__main__':
    if len(sys.argv) == 3 and sys.argv[1] == '--write-fixture':
        lua = LuaRuntime(unpack_returned_tuples=True)
        lua.execute(FIXTURE)
        Path(sys.argv[2]).write_text(lua.execute(SOURCE)[2], encoding='utf-8')
    else:
        unittest.main()
