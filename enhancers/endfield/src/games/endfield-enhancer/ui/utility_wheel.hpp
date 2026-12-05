#pragma once

#include <atomic>
#include <cmath>
#include "localization/localization.hpp"
#include "./native_menu/endfield_wheel.hpp"

namespace endfield::utility_wheel {
inline float enabled = 0.f;
inline float tools_page = 1.f, management_page = 1.f, teams_page = 1.f;
inline float page_order = 0.f, remember_page = 1.f;
inline std::atomic_uint32_t configuration{7u | 64u};
inline std::atomic_bool requested = false;
inline std::atomic_uint64_t next_page_request = 0;
inline void PublishConfiguration() {
  const uint32_t order = std::isfinite(page_order) && page_order >= 0.f && page_order <= 5.f
                             ? static_cast<uint32_t>(page_order) : 0u;
  configuration.store((tools_page >= .5f ? 1u : 0u) | (management_page >= .5f ? 2u : 0u)
                          | (teams_page >= .5f ? 4u : 0u) | (order << 3) | (remember_page >= .5f ? 64u : 0u),
                      std::memory_order_release);
}
inline const std::string kInstallScript = renodx::mods::native_menu::endfield_wheel::kScript + R"lua(
local ok,ready=pcall(function()
 if not GameInstance or not GameInstance.player or not PhaseManager or not Tables or not GEnums then return false end
 if rawget(_G,'__RenoDXUtilityWheel') then return true end
 if not Tables.globalConst or not GameInstance.player.charBag then return false end
 local domainId='domain_2'
 local entries={
  {id='control_nexus',slot=1,label='Dijiang Control Nexus',phase='SpaceshipControlCenter'},
  {id='outposts',slot=2,label='Wuling Outpost Management',phase='SettlementMain',poi=GEnums.DomainPoiType.Settlement},
  {id='stock',slot=3,label='Wuling Stock Redistribution',poi=GEnums.DomainPoiType.DomainShop},
  {id='depot',slot=4,label='Wuling Depot Node',poi=GEnums.DomainPoiType.DomainDepot},
  {id='environment',slot=5,label='Wuling Environment Monitoring',poi=GEnums.DomainPoiType.KiteStation},
 }
 -- Resolve the same POI configuration and unlock predicates as DomainMain.
 -- Regional shortcuts always target Wuling, even when used from another region.
 local function resolve(entry)
  if not GameInstance.player then return end
  if not entry.poi then return PhaseId[entry.phase],nil end
  local hasDomain=GameInstance.player.domainDevelopmentSystem.domainDevDataDic:TryGetValue(domainId)
  local hasConfig,domain=Tables.domainDataTable:TryGetValue(domainId)
  if not hasDomain or not hasConfig then return end
  if entry.poi~=GEnums.DomainPoiType.Settlement then
   local included=false
   for _,poi in pairs(domain.domainPoiTypeGroup) do if poi==entry.poi then included=true;break end end
   if not included then return end
  end
  local found,poi=Tables.domainPoiTable:TryGetValue(entry.poi)
  if not found or not Utils.isSystemUnlocked(poi.unlockSystemType) then return end
  if entry.poi==GEnums.DomainPoiType.Settlement then return PhaseId.SettlementMain,domainId end
  local check=DomainPOIUtils.CheckCanOpenPOIFunc[entry.poi]
  if not check or not DomainPOIUtils[check](domainId) then return end
  return PhaseId[poi.phaseId],{domainId=domainId}
 end
 for _,entry in ipairs(entries) do
  entry.available=function()
   local phase,args=resolve(entry)
   return phase~=nil and PhaseManager:CheckCanOpenPhase(phase,args)
  end
  entry.action=function()
   local phase,args=resolve(entry)
   if phase and PhaseManager:CheckCanOpenPhase(phase,args) then PhaseManager:OpenPhase(phase,args) end
  end
  entry.icon=function()
   local wheel=UIManager.m_openedPanels[PanelId.GeneralAbility]
   if entry.poi then
    local found,poi=Tables.domainPoiTable:TryGetValue(entry.poi)
    if found then return wheel:LoadSprite(UIConst.UI_SPRITE_DOMAIN,poi.icon) end
   else
    local room=Tables.spaceshipRoomTypeTable[GEnums.SpaceshipRoomType.ControlCenter]
    if room then return wheel:LoadSprite(UIConst.UI_SPRITE_SPACESHIP_ROOM,room.icon) end
   end
  end
 end
 local teams={}
 local teamText={active='Active',unavailable='Unavailable'}
 local pending
 local function teamAt(index)
  local bag=GameInstance.player and GameInstance.player.charBag
  if not bag or not bag.teamList or index<0 or index>=bag.teamList.Count
   or index>=Tables.globalConst.totalSquadNum then return end
  return bag,bag.teamList[index]
 end
 local function canSwitch(index)
  local bag,team=teamAt(index)
  if not team then return false end
  local squad=GameInstance.player.squadManager
  if pending then
   if pending.bag~=bag or bag.curTeamIndex==pending.index or CS.UnityEngine.Time.unscaledTime>=pending.expires then pending=nil
   else return false end
  end
  if bag.curTeamIndex==index or not squad or squad.isWaitingNewSelfInfo or squad.isSquadLoading
   or bag.curTeamType~=GEnums.CharTeamType.Main or Utils.isInDungeon()
   or Utils.isForbidden(ForbidType.ForbidSetSquad) or Utils.isCurSquadAllDead()
   or not PhaseManager:CheckCanOpenPhase(PhaseId.CharFormation) then return false end
  for i=0,team.memberList.Count-1 do
   local id=team.memberList[i]
   if id>0 and not CharInfoUtils.isCharDead(id) then return true end
  end
  return false
 end
 for number=1,Tables.globalConst.totalSquadNum do
  local index=number-1
  local entry={id='team_'..number,slot=number,preserveAspect=true}
  entry.available=function()
   local bag,team=teamAt(index)
   if team then
    for i=0,team.memberList.Count-1 do if team.memberList[i]>0 then return true end end
   end
   return false
  end
  entry.enabled=function()return canSwitch(index)end
  entry.label=function()
   local bag,team=teamAt(index)
   if not team then return '' end
   local name=team.name
   if not name or name=='' then name=Language['LUA_TEAM_NUM_'..number] end
   name=tostring(number)..' - '..(name or tostring(number))
   if bag.curTeamType==GEnums.CharTeamType.Main and bag.curTeamIndex==index then return name..' ('..teamText.active..')' end
   return canSwitch(index) and name or name..' ('..teamText.unavailable..')'
  end
  entry.icon=function()
   local bag,team=teamAt(index)
   if not team then return end
   -- Bind a displayed entry to this session; a queued click must not cross login.
   entry.sourceBag=bag
   -- teamList holds TeamInfo (leader is an instance ID), not a runtime squad
   -- with a leaderIndex. Missing/empty leader data falls back to a member.
   local id=team.leader
   if not id or id<=0 then
    for i=0,team.memberList.Count-1 do if team.memberList[i]>0 then id=team.memberList[i];break end end
   end
   if not id or id<=0 then return end
   local info=CharInfoUtils.getPlayerCharInfoByInstId(id)
   if info then
    return UIManager.m_openedPanels[PanelId.GeneralAbility]:LoadSprite(UIConst.UI_SPRITE_CHAR_HEAD_RECTANGLE,
     UIConst.UI_CHAR_HEAD_SQUARE_PREFIX..info.templateId)
   end
  end
  entry.action=function()
   local bag=teamAt(index)
   if bag~=entry.sourceBag or not canSwitch(index) then return end
   -- Only activate an existing slot. Native code owns the request and response.
   -- Timeout permits a manual retry after rejection/loss; it never resends.
   pending={bag=bag,index=index,expires=CS.UnityEngine.Time.unscaledTime+10}
   bag:SendSetActiveTeam(index)
  end
  table.insert(teams,entry)
 end
 local function teamRevision()
  local bag=GameInstance.player and GameInstance.player.charBag
  local list=bag and bag.teamList
  if not list then return 'waiting' end
  local parts={tostring(list.Count)}
  for i=0,math.min(list.Count,Tables.globalConst.totalSquadNum)-1 do
   local team=list[i]
   parts[#parts+1]=tostring(team.leader)
   parts[#parts+1]=tostring(team.memberList.Count)
   for j=0,team.memberList.Count-1 do parts[#parts+1]=tostring(team.memberList[j]) end
  end
  return table.concat(parts,':')
 end
 local wheel=RenoDXEndfieldWheel.Create({id='__RenoDXUtilityWheel',pages={
  {id='tools',label='Select Tool',native=true},
  {id='management',label='Select Management',entries=entries},
  {id='teams',label='Select Team',entries=teams,revision=teamRevision},
 }})
 wheel.teamText=teamText
 wheel.allPages=wheel.wheelPages
 return true
end)
return ok and ready,not ok and tostring(ready) or nil
)lua";

inline constexpr const char* kUpdateScript = R"lua(
local s=rawget(_G,'__RenoDXUtilityWheel')
if not s or s.destroyed then return false end
local function decode(value)
 return (value:gsub('%x%x',function(pair)return string.char(tonumber(pair,16))end))
end
local text={}
for key,value in pairs(translations or {}) do text[decode(key)]=decode(value) end
local function tr(english) return text[english] or english end
if s.language~=(language or 0) then
 local labels={control_nexus=tr('Dijiang Control Nexus'),outposts=tr('Wuling Outpost Management'),
  stock=tr('Wuling Stock Redistribution'),depot=tr('Wuling Depot Node'),environment=tr('Wuling Environment Monitoring')}
 for _,page in ipairs(s.allPages) do
  page.label=page.native and tr('Select Tool') or (page.id=='teams' and tr('Select Team') or tr('Select Management'))
  for _,entry in ipairs(page.entries or {}) do entry.label=labels[entry.id] or entry.label end
 end
 s.teamText.active=tr('Active');s.teamText.unavailable=tr('Unavailable')
 s.nativePrompts={'Select Tool',tr('Select Tool')}
 for _,value in ipairs(native_prompts or {}) do table.insert(s.nativePrompts,decode(value)) end
 if s.pageTwo then
  for _,prompt in ipairs(s.wheelPrompts or {}) do
   if not IsNull(prompt.text) then prompt.text.text=s.wheelPages[s.wheelPageIndex].label end
  end
 end
 s.language=language or 0
end
local mask=page_mask or 7
local order=page_order or 0
local remember=remember_page~=false
local key=tostring(mask)..':'..tostring(order)..':'..tostring(remember)
if s.configuration~=key then
 local selected=s.wheelPages[s.wheelPageIndex]
 -- Cancel queued actions and restore borrowed widgets before changing pages.
 s.restoreWheel()
 local orders={{1,2,3},{1,3,2},{2,1,3},{2,3,1},{3,1,2},{3,2,1}}
 local pages={}
 for _,index in ipairs(orders[order+1] or orders[1]) do
  if math.floor(mask/2^(index-1))%2==1 then table.insert(pages,s.allPages[index]) end
 end
 s.wheelPages=pages;s.wheelPageIndex=1;s.rememberPage=remember
 if remember and selected then
  for index,page in ipairs(pages) do if page.id==selected.id then s.wheelPageIndex=index;break end end
 end
 s.configuration=key
end
s.keepAlive()
return true,s.error
)lua";

// Called on the existing game-thread bridge, consuming an atomic UI snapshot.
inline const std::string& UpdateScript() {
  static int previous = -1;
  static uint32_t previous_configuration = UINT32_MAX;
  static std::string script;
  const int selected = localization::native_language.load(std::memory_order_relaxed);
  const uint32_t current = configuration.load(std::memory_order_acquire);
  if (previous != selected || previous_configuration != current) {
    script = "local translations=" + localization::LuaTable(localization::lua_wheel_keys, selected)
        + ";local language=" + std::to_string(selected) + ";local native_prompts={";
    for (size_t i = 0; i < std::size(localization::catalogs); ++i) {
      script += "'" + localization::HexText(localization::Translate("Select Tool", static_cast<float>(i))) + "',";
    }
    script += "};local page_mask=" + std::to_string(current & 7u)
        + ";local page_order=" + std::to_string((current >> 3) & 7u)
        + ";local remember_page=" + ((current & 64u) ? "true" : "false") + "\n";
    script += kUpdateScript;
    previous = selected;
    previous_configuration = current;
  }
  return script;
}
inline constexpr const char* kNextPageScript = R"page(
local ok,err=pcall(function()
 local s=rawget(_G,'__RenoDXUtilityWheel')
 if s and not s.destroyed and s.wheel and UIManager and PanelId
  and UIManager.m_openedPanels[PanelId.GeneralAbility]==s.wheel then s.navigateWheel(1) end
end)
return ok,not ok and tostring(err) or nil
)page";
inline constexpr const char* kStopScript = R"stop(
local ok,err=pcall(function()
 local s=rawget(_G,'__RenoDXUtilityWheel')
 if s then s.destroy() end
end)
return ok,not ok and tostring(err) or nil
)stop";
}
