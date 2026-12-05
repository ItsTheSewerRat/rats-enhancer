"""Native navigation routing, identity validation, and exact map targets."""
from pathlib import Path
import unittest
from lupa import LuaRuntime

SOURCE=(Path(__file__).parents[2]/'tracker/tracker_navigation.hpp').read_text().split('R"lua(',1)[1].split(')lua"',1)[0]

class NavigationTests(unittest.TestCase):
 def setUp(self):
  self.lua=LuaRuntime(unpack_returned_tuples=True)
  self.lua.execute('''
   function dict(t)function t:TryGetValue(k)return self[k]~=nil,self[k]end;return t end
   PhaseId={AdventureBook=1,ActivityCenter=2,BattlePass=3,StaminaPopUp=4,ShopCreditPointsPopUp=5,ShopTrade=6,SettlementMain=7,DomainDepotPackage=8,Map=9,CashShop=10}
   CashShopConst={CashShopCategoryType={Credit='shop_spaceship_credit'}}
   PhaseId.TyphoeaArcheryTrain=11;PhaseId.SpaceshipControlCenter=12
   PanelId={TyphoeaArcheryDailyTrain=31}
   opened={};blocked=false
   PhaseManager={CheckCanOpenPhase=function(_,p,a)return not blocked end,OpenPhase=function(_,p,a,callback)table.insert(opened,{phase=p,args=a});onOpened=callback;return not rejectOpen end}
   Utils={getNextCommonServerRefreshTime=function()return 1000 end,getCurDomainId=function()return 'current-region'end}
   ActivityUtils={isActivityUnlocked=function(id)return id=='routine'end}
   DomainShopUtils={getDomainIdByDomainShopId=function(id)assert(id=='goods');return 'shop-region'end}
   GEnums={MarkType={Recycler=21,SimulationTraining=22,TyphoeaArchery=23}}
   Tables={activityWeeklyTaskMileStoneTable={routine={}},settlementBasicDataTable=dict({town={domainId='settlement-region'}}),domainDepotTable=dict({depot={domainId='depot-region'}})}
   local map={}
   function map:GetMapMarkInstId(kind,id)if kind==21 and id=='recycle' then return true,'recycle-mark' elseif kind==22 and id=='sword' then return true,'sword-mark' elseif kind==23 and id=='range' then return true,'range-mark' end;return false,''end
   function map:GetFacMarkInstIdByNodeId(chapter,node)assert(chapter=='chapter' and node=='18446744073709551614');return true,'farm-mark'end
   function map:GetMarkInstRuntimeData(id)assert(type(id)=='string');if id=='gone' then return false,nil end;return true,{levelId='level:'..id}end
   GameInstance={player={roleId='AB',mapManager=map,activitySystem={GetActivity=function(_,id)return id=='routine'end},settlementSystem={GetUnlockSettlementData=function(_,id)return id=='town'end},facSoilSystem={regionNodes={chapter={soil={['18446744073709551614']={}}}}},simulationTrainingSystem={GetInstId=function()return 'sword'end}}}
   GameInstance.player.typhoeaArcherySystem={archeryData={lv=2,instId='range'}}
   CS={Proto={KITE_STATION_ENTRUST_TASK_STATUS={Create=1,Processing=2,Completed=3}},Beyond={Gameplay={MissionSystem={TrackJumpType={MapTracker=1}}}}}
   monitoringStates={[10]=1,[11]=2};monitoringLevel=1
   GameInstance.player.kiteStationSystem={GetKiteStationMapList=function()return {Count=1,[0]={Item1='outpost'}}end,
    GetKiteStationDataByInstId=function()return {level=monitoringLevel}end,
    GetEntrustIdx=function()error('shared native menu list must not be touched')end,
    GetEntrustLevel=function(_,station,id)return monitoringStates[id] and 0 or -1 end,
    GetEntrustState=function(_,station,id)assert(monitoringStates[id],'Enum not found value -1');return monitoringStates[id]end}
   Tables.kiteStationEntrustTasksTable={outpost={list={[10]={missionId='photo-a'},[11]={missionId='photo-b'}}}}
   Tables.kiteStationLevelTable={outpost={sort=1}};PhaseId.KiteStation=14;PhaseId.Mission=13;PanelId.Mission=32;trackedMission='unrelated-quest';trackCalls=0
   GameInstance.player.mission={GetMissionInfo=function()return {isBlocked=missionBlocked}end,
    GetTrackMissionId=function()return trackedMission end,
    PushSkipNextTrackInOrOut=function(_,id)skipTrack=id end,
    TrackMission=function(_,id)requestedTrack=id;trackCalls=trackCalls+1 end}
   CS.UnityEngine={Time={unscaledTime=0}}
   MessageConst={ON_TRACK_MISSION_JUMP_READY=1}
   MessageManager={Register=function(_,msg,callback)readyCallback=callback;return 1 end}
   function GameInstance.player.mission:GetTrackJumpInfoForMission(id)
    assert(trackedMission==id);return {jumpType=1,mapTrackerId=id}
   end
   function map:GetMissionTrackingMarkInstIdByTrackId(id)return id..'-mark'end
   function confirmTracking()trackedMission=requestedTrack;readyCallback()end
  ''')
  self.lua.execute(SOURCE)
 def navigate(self,group,id='',account='4142',reset=1000):
  return self.lua.globals()['__RenoDXTrackerNavigate']('open:'+group+':'+id.encode().hex(),account,reset)
 def test_new_activity_pages(self):
  self.lua.execute('PhaseId.SeasonTowerMainHud=15')
  self.assertTrue(self.navigate('echoes','echoes:1:2:a'))
  self.assertTrue(self.navigate('daily','dailyquest:daily-id'))
  self.assertTrue(self.navigate('events','routine'))
  self.assertFalse(self.navigate('events','missing'))
  self.lua.execute("assert(opened[1].phase==15);assert(opened[2].args.autoSelect=='daily-id');assert(opened[3].args.activityId=='routine')")
 def test_daily_and_weekly_pages(self):
  self.assertTrue(self.navigate('daily','mission'))
  self.assertTrue(self.navigate('weekly','routine:task'))
  self.assertTrue(self.navigate('weekly'))
  self.lua.execute("assert(opened[1].args.panelId=='AdventureDaily');assert(opened[2].args.activityId=='routine' and opened[2].args.gotoCenter and opened[3].args.activityId=='routine')")
 def test_archery_daily_tab_and_dijiang_control_center(self):
  self.assertTrue(self.navigate('archery','daily'))
  self.lua.execute("assert(opened[1].phase==PhaseId.Map and opened[1].args.instId=='range-mark' and opened[1].args.levelId=='level:range-mark')")
  for group in ('cabins','reception','growth'):
   self.assertTrue(self.navigate(group))
   self.assertTrue(self.navigate(group,'room:0'))
  self.lua.execute('for i=2,7 do assert(opened[i].phase==PhaseId.SpaceshipControlCenter) end;blocked=true')
  self.assertFalse(self.navigate('reception'))
 def test_archery_menu_option_and_missing_map_target(self):
  self.assertTrue(self.lua.globals()['__RenoDXTrackerNavigate']('open:archery:','4142',1000,True))
  self.lua.execute('assert(opened[1].phase==PhaseId.TyphoeaArcheryTrain and opened[1].args.panelId==PanelId.TyphoeaArcheryDailyTrain)')
  self.lua.execute("GameInstance.player.typhoeaArcherySystem.archeryData.instId='missing'")
  self.assertFalse(self.navigate('archery'))
  self.lua.execute('GameInstance.player.typhoeaArcherySystem.archeryData.lv=0')
  self.assertFalse(self.navigate('archery'))
 def test_monitoring_waits_for_selected_mission_tracking_confirmation(self):
  self.lua.execute('monitoringStates[10]=2')
  self.assertTrue(self.navigate('monitoring','outpost:10'))
  self.lua.execute("assert(#opened==0 and trackCalls==1 and requestedTrack=='photo-a' and skipTrack=='photo-a');confirmTracking();assert(#opened==1 and opened[1].phase==PhaseId.Map and opened[1].args.instId=='photo-a-mark')")
 def test_monitoring_menu_and_unaccepted_task_open_station(self):
  for target in ('','outpost','outpost:10'):
   self.assertTrue(self.navigate('monitoring',target))
  self.lua.execute("assert(#opened==3 and trackCalls==0);for _,v in ipairs(opened) do assert(v.phase==PhaseId.KiteStation and v.args.kiteStationId=='outpost') end")
 def test_monitoring_already_tracked_opens_location(self):
  self.lua.execute("trackedMission='photo-b'")
  self.assertTrue(self.navigate('monitoring','outpost:11'))
  self.lua.execute("assert(opened[1].args.instId=='photo-b-mark' and trackCalls==0)")
 def test_monitoring_callback_revalidates_identity_and_lifecycle(self):
  for change in ("GameInstance.player.roleId='changed'",'monitoringStates[11]=3',
                 'missionBlocked=true','CS.UnityEngine.Time.unscaledTime=11','blocked=true',
                 "UIUtils={IsPhaseLevelOnTop=function()return false end}"):
   with self.subTest(change=change):
    self.setUp()
    self.assertTrue(self.navigate('monitoring','outpost:11'))
    self.lua.execute(change+';confirmTracking();assert(#opened==0)')
 def test_monitoring_pending_jump_cancelled_by_other_navigation(self):
  self.assertTrue(self.navigate('monitoring','outpost:11'))
  self.assertTrue(self.navigate('daily'))
  self.lua.execute('confirmTracking();assert(#opened==1 and opened[1].phase==PhaseId.AdventureBook)')
 def test_monitoring_refuses_unrelated_confirmation_or_missing_marker(self):
  self.assertTrue(self.navigate('monitoring','outpost:11'))
  self.lua.execute("trackedMission='unrelated';readyCallback();assert(#opened==0)")
  self.lua.execute("trackedMission='photo-b';GameInstance.player.mapManager.GetMissionTrackingMarkInstIdByTrackId=function()return ''end")
  self.assertFalse(self.navigate('monitoring','outpost:11'))
  self.lua.execute('assert(#opened==0)')
 def test_monitoring_rejects_stale_completed_locked_or_unaccepted_missions(self):
  self.assertFalse(self.navigate('monitoring','outpost:99'))
  self.assertFalse(self.navigate('monitoring','other:10'))
  self.lua.execute('monitoringStates[10]=3')
  self.assertFalse(self.navigate('monitoring','outpost:10'))
  self.lua.execute('monitoringLevel=0')
  self.assertFalse(self.navigate('monitoring'))
  self.lua.execute('monitoringLevel=1;missionBlocked=true')
  self.assertFalse(self.navigate('monitoring','outpost:11'))
  self.lua.execute('missionBlocked=false;blocked=true')
  self.assertFalse(self.navigate('monitoring'))
  self.lua.execute('assert(#opened==0)')
 def test_protocol_pass_plan_and_tasks(self):
  self.assertTrue(self.navigate('battlepass'))
  self.assertTrue(self.navigate('battlepass','missions:weekly'))
  self.lua.execute("assert(opened[1].args.panelId=='BattlePassPlan' and opened[2].args.panelId=='BattlePassTask')")
 def test_mission_section_selected_after_native_panel_loads(self):
  for label in ('current', 'event'):
   self.assertTrue(self.navigate('battlepass','missions:'+label))
   self.lua.execute('''
    PanelId={BattlePassTask=23};UIManager={m_openedPanels={}}
    taskPanel={m_labelInfos={{labelId='forecast'},{labelId='event'},{labelId='current'}}}
    function taskPanel:_RecoverState(args)self.selection=args end
    function taskPanel:_RenderViews()self.rendered=true end
    function taskPanel:_RecoverScrollPosition()self.scrolled=true end
    UIManager.m_openedPanels[23]=taskPanel
    onOpened()
    assert(taskPanel.rendered and taskPanel.scrolled and taskPanel.selection.selectedSubLabelIndex==1)
   ''')
   self.assertEqual(self.lua.eval('taskPanel.selection.selectedLabelIndex'),3 if label=='current' else 2)
 def test_mission_callback_ignores_stale_identity_or_missing_section(self):
  self.assertTrue(self.navigate('battlepass','missions:gone'))
  self.lua.execute("PanelId={BattlePassTask=23};UIManager={m_openedPanels={[23]={m_labelInfos={}}}};onOpened();GameInstance.player.roleId='changed';onOpened()")
 def test_harvesting_has_no_navigation(self):
  self.assertFalse(self.navigate('harvesting'))
  self.assertFalse(self.navigate('harvesting','daily'))
  self.lua.execute('assert(#opened==0)')
 def test_exact_gathering_and_recycling_marks(self):
  self.assertTrue(self.navigate('gathering','node-23'))
  self.assertTrue(self.navigate('recycling','recycle'))
  self.lua.execute("assert(opened[1].args.instId=='node-23' and opened[1].args.levelId=='level:node-23');assert(opened[2].args.instId=='recycle-mark')")
 def test_farm_preserves_full_node_identity(self):
  self.assertTrue(self.navigate('farms','chapter:18446744073709551614'))
  self.lua.execute("assert(opened[1].args.instId=='farm-mark')")
  self.assertFalse(self.navigate('farms','chapter:18446744073709551615'))
 def test_failed_marker_lookup_never_uses_out_value_or_opens_a_menu(self):
  for result in ("false,'stale-marker'", "true,''", 'true,nil'):
   self.lua.execute('GameInstance.player.mapManager.GetMapMarkInstId=function()return '+result+' end')
   self.assertFalse(self.navigate('swordmancy','daily'))
   self.assertFalse(self.navigate('recycling','recycle'))
  self.lua.execute('assert(#opened==0)')
 def test_region_specific_management(self):
  for group,id in [('settlements','town'),('shops','goods:allowance'),('depots','depot')]:self.assertTrue(self.navigate(group,id))
  self.lua.execute("assert(opened[1].args.domainId=='settlement-region' and opened[1].args.poiId=='town');assert(opened[2].args.domainId=='shop-region');assert(opened[3].args.domainId=='depot-region')")
 def test_sanity_and_weekly_boosters(self):
  self.assertTrue(self.navigate('resources','sanity'))
  self.assertTrue(self.navigate('weekly','boosters'))
  self.lua.execute("assert(opened[1].phase==1 and opened[1].args.panelId=='AdventureDungeon' and opened[2].phase==4)")
 def test_daily_credits_and_swordmancy(self):
  self.assertTrue(self.navigate('credits','daily'))
  self.assertTrue(self.navigate('swordmancy','daily'))
  self.assertTrue(self.navigate('swordmancy'))
  self.lua.execute("assert(opened[1].phase==PhaseId.CashShop and opened[1].args.shopGroupId==CashShopConst.CashShopCategoryType.Credit);for i=2,3 do assert(opened[i].phase==9 and opened[i].args.instId=='sword-mark' and opened[i].args.levelId=='level:sword-mark')end")
  self.lua.execute("GameInstance.player.simulationTrainingSystem.GetInstId=function()return 'gone'end")
  self.assertFalse(self.navigate('swordmancy'))
 def test_rejected_open_is_reported(self):
  self.lua.execute('rejectOpen=true')
  self.assertFalse(self.navigate('resources'))
 def test_stale_account_and_reset(self):
  self.assertFalse(self.navigate('daily',account='4344'))
  self.assertFalse(self.navigate('daily',reset=999))
  self.lua.execute('assert(#opened==0)')
 def test_missing_targets_never_open_unfocused_map(self):
  for group,id in [('gathering','gone'),('recycling','gone'),('farms','missing'),('depots','gone'),('settlements','gone')]:self.assertFalse(self.navigate(group,id))
  self.lua.execute('assert(#opened==0)')
 def test_native_restrictions_respected(self):
  self.lua.execute('blocked=true')
  self.assertFalse(self.navigate('daily'))
  self.assertFalse(self.navigate('gathering','node'))
  self.lua.execute('assert(#opened==0)')
 def test_malformed_unknown_and_lua_like_ids(self):
  nav=self.lua.globals()['__RenoDXTrackerNavigate']
  for link in ['open:daily:f','open:daily:zz','open:unknown:','loadstring:','open:daily:'+('a'*2050)]:self.assertFalse(nav(link,'4142',1000))
  self.assertTrue(self.navigate('gathering',"';error('injected')"))
  self.lua.execute('assert(#opened==1)')
 def test_lookup_error_is_contained(self):
  self.lua.execute("GameInstance.player.mapManager.GetMarkInstRuntimeData=function()error('unsynchronized')end")
  result=self.navigate('gathering','node')
  self.assertFalse(result[0]);self.assertIn('unsynchronized',result[1])

if __name__=='__main__':unittest.main()
