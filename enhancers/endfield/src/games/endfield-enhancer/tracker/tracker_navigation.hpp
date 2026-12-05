#pragma once

namespace endfield::tracker {
// Native UI navigation only. No collection, purchases, claims, or teleport requests.
inline constexpr char kNavigationScript[] = R"lua(
function __RenoDXTrackerNavigate(link,account,reset,archeryMenu)
 local ok,result=pcall(function()
  local group,encoded=link:match('^open:([a-z]+):(%x*)$')
  if not group or #encoded%2~=0 or #encoded>2048 then return false end
  local function decode(value)return (value:gsub('%x%x',function(pair)return string.char(tonumber(pair,16))end))end
  local player=GameInstance and GameInstance.player
  if not player or tostring(player.roleId)~=decode(account) or Utils.getNextCommonServerRefreshTime()~=reset then return false end
  if _G.__RenoDXTrackerMissionNavigation then _G.__RenoDXTrackerMissionNavigation.pending=nil end
  local id=decode(encoded)
  local phase,args,mark= nil,nil,nil
  local missionLabel=nil
  if group=='daily' and id:match('^dailyquest:') then
   phase=PhaseId.Mission;args={autoSelect=id:sub(12)}
  elseif group=='daily' then phase=PhaseId.AdventureBook;args={panelId='AdventureDaily'}
  elseif group=='echoes' then phase=PhaseId.SeasonTowerMainHud;args={}
  elseif group=='weekly' then
   if id:match('^echoes:') then phase=PhaseId.SeasonTowerMainHud;args={}
   elseif id=='boosters' then phase=PhaseId.StaminaPopUp;args={}
   else
    local activityId=id:match('^([^:]+)')
    if not activityId or activityId=='' then
     for key in pairs(Tables.activityWeeklyTaskMileStoneTable) do
      if player.activitySystem:GetActivity(key) and ActivityUtils.isActivityUnlocked(key) then activityId=key;break end
     end
    end
    if not activityId or not ActivityUtils.isActivityUnlocked(activityId) then return false end
    phase=PhaseId.ActivityCenter;args={gotoCenter=true,activityId=activityId}
   end
  elseif group=='dailyquests' then
   if id=='' or not player.mission:GetMissionInfo(id) then return false end
   phase=PhaseId.Mission;args={autoSelect=id}
  elseif group=='events' then
   if id=='' then phase=PhaseId.ActivityCenter;args={}
   else
    if not player.activitySystem:GetActivity(id) or not ActivityUtils.isActivityUnlocked(id) then return false end
    phase=PhaseId.ActivityCenter;args={gotoCenter=true,activityId=id}
   end
  elseif group=='battlepass' then
   missionLabel=id:match('^missions:(.+)$')
   phase=PhaseId.BattlePass;args={panelId=missionLabel and 'BattlePassTask' or 'BattlePassPlan'}
  elseif group=='resources' then phase=PhaseId.AdventureBook;args={panelId='AdventureDungeon'}
  elseif group=='credits' then phase=PhaseId.CashShop;args={shopGroupId=CashShopConst.CashShopCategoryType.Credit}
  elseif group=='archery' then
   local data=player.typhoeaArcherySystem.archeryData
   if data.lv<=0 then return false end
   if archeryMenu then phase=PhaseId.TyphoeaArcheryTrain;args={panelId=PanelId.TyphoeaArcheryDailyTrain}
   else
    local found,value=player.mapManager:GetMapMarkInstId(GEnums.MarkType.TyphoeaArchery,data.instId)
    if not found or not value or value=='' then return false end
    mark=value;phase=PhaseId.Map
   end
  elseif group=='monitoring' then
   local system=player.kiteStationSystem
   local stationId,taskIndex=id:match('^(.*):(%d+)$')
   stationId=stationId or id
   local states=CS.Proto.KITE_STATION_ENTRUST_TASK_STATUS
   local selectedStation,selectedConfig=nil,nil
   for station,cfg in pairs(Tables.kiteStationLevelTable) do
    if (stationId=='' or station==stationId) and system:GetKiteStationDataByInstId(station).level>0
        and (not selectedConfig or cfg.sort<selectedConfig.sort) then
     selectedStation=station;selectedConfig=cfg
    end
   end
   if not selectedStation then return false end
   local selectedIndex=taskIndex and tonumber(taskIndex) or nil
   local task=selectedIndex and Tables.kiteStationEntrustTasksTable[selectedStation].list[selectedIndex] or nil
   local selectedState=task and system:GetEntrustLevel(selectedStation,selectedIndex)>=0
       and system:GetEntrustState(selectedStation,selectedIndex) or nil
   if selectedIndex and (not task or (selectedState~=states.Create and selectedState~=states.Processing)) then return false end
   if not selectedIndex or selectedState==states.Create then
    local target={kiteStationId=selectedStation}
    if not PhaseManager:CheckCanOpenPhase(PhaseId.KiteStation,target) then return false end
    return PhaseManager:OpenPhase(PhaseId.KiteStation,target)
   end
   -- Accepted missions retain the native track-confirmation/map-marker flow.
   local info=player.mission:GetMissionInfo(task.missionId)
   if not info or info.isBlocked or not PhaseManager:CheckCanOpenPhase(PhaseId.Map,{}) then return false end
   local function openMissionMap()
    if GameInstance.player~=player or tostring(player.roleId)~=decode(account)
        or Utils.getNextCommonServerRefreshTime()~=reset
        or system:GetEntrustState(selectedStation,selectedIndex)~=states.Processing
        or player.mission:GetTrackMissionId()~=task.missionId
        or (UIUtils and UIUtils.IsPhaseLevelOnTop and not UIUtils.IsPhaseLevelOnTop()) then return false end
    local info=player.mission:GetMissionInfo(task.missionId)
    if not info or info.isBlocked then return false end
    local jump=player.mission:GetTrackJumpInfoForMission(task.missionId)
    if jump.jumpType~=CS.Beyond.Gameplay.MissionSystem.TrackJumpType.MapTracker then return false end
    local marker=player.mapManager:GetMissionTrackingMarkInstIdByTrackId(jump.mapTrackerId)
    if not marker or marker=='' then return false end
    local found,data=player.mapManager:GetMarkInstRuntimeData(marker)
    if not found then return false end
    local target={instId=marker,levelId=data.levelId}
    if not PhaseManager:CheckCanOpenPhase(PhaseId.Map,target) then return false end
    return PhaseManager:OpenPhase(PhaseId.Map,target)
   end
   if player.mission:GetTrackMissionId()==task.missionId then return openMissionMap() end
   local navigation=_G.__RenoDXTrackerMissionNavigation
   if not navigation then
    navigation={}
    navigation.listener=MessageManager:Register(MessageConst.ON_TRACK_MISSION_JUMP_READY,function()
     local pending=navigation.pending
     navigation.pending=nil
     if pending and CS.UnityEngine.Time.unscaledTime<=pending.expires then pcall(pending.open) end
    end)
    if not navigation.listener then return false end
    _G.__RenoDXTrackerMissionNavigation=navigation
   end
   navigation.pending={open=openMissionMap,expires=CS.UnityEngine.Time.unscaledTime+10}
   player.mission:PushSkipNextTrackInOrOut(task.missionId)
   player.mission:TrackMission(task.missionId)
   return true
  elseif group=='cabins' or group=='growth' or group=='reception' then
   phase=PhaseId.SpaceshipControlCenter
  elseif group=='shops' then
   local shopId=id:match('^(.-):allowance$')
   phase=PhaseId.ShopTrade;args={domainId=shopId and DomainShopUtils.getDomainIdByDomainShopId(shopId) or Utils.getCurDomainId()}
  elseif group=='settlements' then
   if id=='' then phase=PhaseId.SettlementMain;args=Utils.getCurDomainId()
   else
    local found,cfg=Tables.settlementBasicDataTable:TryGetValue(id)
    if not found or not player.settlementSystem:GetUnlockSettlementData(id) then return false end
    phase=PhaseId.SettlementMain;args={domainId=cfg.domainId,poiId=id}
   end
  elseif group=='depots' then
   local domain=Utils.getCurDomainId()
   if id~='' and id~='jobs' then
    local found,cfg=Tables.domainDepotTable:TryGetValue(id)
    if not found then return false end
    domain=cfg.domainId
   end
   phase=PhaseId.DomainDepotPackage;args={domainId=domain}
  elseif group=='gathering' then
   if id~='' then mark=id end
   phase=PhaseId.Map
  elseif group=='recycling' then
   if id~='' then
    local found,value=player.mapManager:GetMapMarkInstId(GEnums.MarkType.Recycler,id)
    if not found or not value or value=='' then return false end
    mark=value
   end
   phase=PhaseId.Map
  elseif group=='farms' then
   if id~='' then
    -- Match live keys instead of converting 64-bit node IDs through a Lua double.
    for chapter,types in pairs(player.facSoilSystem.regionNodes) do
     for _,nodes in pairs(types) do
      for node in pairs(nodes) do
       if tostring(chapter)..':'..tostring(node)==id then
        local found,value=player.mapManager:GetFacMarkInstIdByNodeId(chapter,node)
        if found then mark=value end
       end
      end
     end
    end
    if not mark or mark=='' then return false end
   end
   phase=PhaseId.Map
  elseif group=='swordmancy' then
   local found,value=player.mapManager:GetMapMarkInstId(GEnums.MarkType.SimulationTraining,player.simulationTrainingSystem:GetInstId())
   if not found or not value or value=='' then return false end
   mark=value
   phase=PhaseId.Map
  else return false end
  if mark then
   local found,data=player.mapManager:GetMarkInstRuntimeData(mark)
   if not found then return false end
   args={instId=mark,levelId=data.levelId}
  end
  if not phase or not PhaseManager:CheckCanOpenPhase(phase,args) then return false end
  return PhaseManager:OpenPhase(phase,args,missionLabel and function()
   -- Use the native panel's loaded order, including its visibility and forecast
   -- filtering. Static table indices do not match the player's visible tabs.
   pcall(function()
    if GameInstance.player~=player or tostring(player.roleId)~=decode(account)
        or Utils.getNextCommonServerRefreshTime()~=reset then return end
    local panel=UIManager.m_openedPanels[PanelId.BattlePassTask]
    if not panel or not panel.m_labelInfos then return end
    for index,info in ipairs(panel.m_labelInfos) do
     if info.labelId==missionLabel then
      panel:_RecoverState({selectedLabelIndex=index,selectedSubLabelIndex=1})
      panel:_RenderViews()
      panel:_RecoverScrollPosition()
      break
     end
    end
   end)
  end or nil)
 end)
 if not ok then return false,tostring(result) end
 return result
end
)lua";
}
