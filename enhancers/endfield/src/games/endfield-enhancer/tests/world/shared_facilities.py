"""Isolated Lua policy tests; requires lupa. Does not simulate XLua's bindings."""
from pathlib import Path
import sys
import unittest

from lupa import LuaRuntime

SOURCE = (Path(__file__).parents[2] / 'world/shared_facilities.hpp').read_text().split('R"lua(', 1)[1].split(')lua"', 1)[0]
FIXTURE = r'''
Time = {realtimeSinceStartup = 0}
LuaUpdate = {callbacks = {}, counter = 0}
function LuaUpdate:Add(_, fn) self.counter=self.counter+1; self.callbacks[self.counter]=fn; return self.counter end
function LuaUpdate:Remove(id) self.callbacks[id]=nil end
function tick(seconds)
  Time.realtimeSinceStartup=Time.realtimeSinceStartup+seconds
  for _, fn in pairs(LuaUpdate.callbacks) do fn() end
end
entities = {}
calls = {}
em = {}
function em:Equals(other) return self == other end
function em:HasEntity(e) return entities[e.globalIndex] == e end
function entity(id, category, owner)
  local e={globalIndex=id, version=1, category=category, owner=owner or 2, states={}}
  for _, t in ipairs({1,2,4}) do
    e.states[t]={ours=true, native=true, invisibleSubCount=0, GetVisible=function(self) return self.ours end}
  end
  entities[id]=e
  return e
end
local ext = {}
function ext.GetExtData(e) return {visibility=e.states[1],additiveMatVisibility=e.states[2],colliderVisibility=e.states[4]} end
function ext.SetVisibilityWithNotify(e, _, visible, reason, t, list)
  assert(reason==1073741824 and list==nil)
  calls[#calls+1]={entity=e, visible=visible, type=t}
  e.states[t].ours=visible
  if e.failOnce then e.failOnce=false; error('injected failure after mutation') end
end
local cast={__CastFrom=function(x) return x end}
local factory={
  Unsafe={EntityExtensions=ext}, Visibility={EFlag=cast,Type=cast}, SocialFragment={EOwner=cast},
  FactoryUtil={GetFCNodeType=function(t) return true,t end},
  EntityExtensions={IsNodeType=function(e,t) return e.category==t end}}
local action={FacSearchSocialEntitiesInCurMap=function(owner)
  assert(owner==2)
  local result={Count=0}
  for _,e in pairs(entities) do
    if e.owner==owner then result[result.Count]=e; result.Count=result.Count+1 end
  end
  return result
end}
CS={Beyond={Gameplay={Factory=factory,Actions={GameAction=action},GameInstance={player={}}},
  GEnums={FacBuildingType={TravelPole=1,PowerPole=2,Battle=3,Sign=4,DepositBeacon=5}}},
  UnityEngine={HyperGryph={ECS={EntityManager={GetGameplayEntityManager=function() return em end}}}}}
'''

TRAVEL_FIXTURE = r'''
function IsNull(object) return object==nil or object.destroyed==true end
function travelTarget(id)
  return {id=id, Equals=function(self,other) return self.id==other.id end}
end
function travelLine(id,visible)
  return {target=travelTarget(id), isVisible=visible~=false, markInvalid=false}
end
function managedList(ids)
  local list={Count=0}
  function list:GetType() return 'LinkInfoList' end
  function list:Add(info) self[self.Count]=info; self.Count=self.Count+1 end
  for _,id in ipairs(ids or {}) do
    list:Add({logicId=id, targetEntity={isValid=true}, line=travelLine(id),
      RefreshLine=function(self) if self.replacement then self.line=self.replacement end end})
  end
  return list
end
CS.System={Activator={CreateInstance=function(t) assert(t=='LinkInfoList'); return managedList() end}}
CS.Beyond.Gameplay.Factory.FactoryUtil.GetNodeIdByLogicId=function(id) return id end
FactoryUtils={isOthersSocialBuilding=function(id) return id==2 or id==4 end}
travelClass={}
function travelClass:_UpdateTrackers()
  self.icons={}
  if self.m_linkInfoList then
    for i=0,self.m_linkInfoList.Count-1 do self.icons[#self.icons+1]=self.m_linkInfoList[i].logicId end
  end
  self.m_currentAimingLogicId=self.icons[1] or 0
end
function travelClass:_BeginTravel(id) self.travelled=id end
function travelClass:_OnButtonLink() self.linked=self.m_currentAimingLogicId end
function travelClass:_OnButtonLeave() self.leftCount=self.m_linkInfoList.Count end
originalTravelUpdate=travelClass._UpdateTrackers
HL={GetType=function(_) return travelClass end}
package.preload.HyperLua=function() return {
  GetMethodInfo=function(_,name) return {name=name} end,
  HotReplaceMethod=function(class,name,kind,fn,info,subtypes)
    assert(kind==3 and info.name==name and #subtypes==0)
    if name==failHook then return false end
    class[name]=fn; return true
  end}
end
PanelId={PowerPoleFastTravel=1}
UIManager={m_openedPanels={}}
function openTravel(ids)
  local panel=setmetatable({m_linkInfoList=managedList(ids),m_currentAimingLogicId=2},{__index=travelClass})
  UIManager.m_openedPanels[1]=panel
  return panel
end
'''


class SharedFacilitiesTest(unittest.TestCase):
    def setUp(self):
        self.lua = LuaRuntime(unpack_returned_tuples=True)
        self.lua.execute(FIXTURE)
        self.assertIs(self.lua.execute(SOURCE), True)

    def check(self, code):
        self.lua.execute(code)

    def test_optional_profile_counts_both_schedulers_and_stops_cleanly(self):
        self.check("""local e=entity(1,1);assert(__RenoDXSharedFacilities.set(1,7))
          assert(__RenoDXSharedFacilities.profile.count==1)
          tick(.25);assert(__RenoDXSharedFacilities.profile.count==2)
          __RenoDXSharedFacilities.set(1,7);assert(__RenoDXSharedFacilities.profile.count==2)
          assert(__RenoDXSharedFacilities.set(1,0));assert(__RenoDXSharedFacilities.profile==nil)
          tick(.25);assert(not e.states[1].ours)""")

    def test_shared_deadline_caches_classification_and_reads_ext_once(self):
        self.check("""local action=CS.Beyond.Gameplay.Actions.GameAction
          local search=action.FacSearchSocialEntitiesInCurMap
          local classify=CS.Beyond.Gameplay.Factory.EntityExtensions.IsNodeType
          scans=0;classifications=0
          action.FacSearchSocialEntitiesInCurMap=function(...) scans=scans+1;return search(...) end
          CS.Beyond.Gameplay.Factory.EntityExtensions.IsNodeType=function(...) classifications=classifications+1;return classify(...) end
          local e=entity(1,1);assert(__RenoDXSharedFacilities.set(1))
          assert(scans==1 and classifications==1)
          __RenoDXSharedFacilities.set(1);tick(.1);assert(scans==1)
          tick(.15);__RenoDXSharedFacilities.set(1);assert(scans==2 and classifications==1)
          e.states[1].ours=true;tick(.25);assert(not e.states[1].ours and scans==3)
          -- A new generation must be reclassified even when the index is reused.
          local replacement=entity(1,4);replacement.version=2
          tick(.25);assert(replacement.states[1].ours and classifications>1)
          -- Changed settings still apply immediately, before the next deadline.
          assert(__RenoDXSharedFacilities.set(4));assert(not replacement.states[1].ours)
          assert(__RenoDXSharedFacilities.set(0));assert(replacement.states[1].ours)""")

    def test_ext_data_is_read_once_per_entity_per_pass(self):
        lua=LuaRuntime(unpack_returned_tuples=True);lua.execute(FIXTURE)
        lua.execute("""reads=0;local ext=CS.Beyond.Gameplay.Factory.Unsafe.EntityExtensions
          local get=ext.GetExtData;ext.GetExtData=function(...) reads=reads+1;return get(...) end""")
        lua.execute(SOURCE)
        lua.execute("""entity(1,1);__RenoDXSharedFacilities.set(1);assert(reads==1)
          tick(.25);assert(reads==2);__RenoDXSharedFacilities.set(0);assert(reads==3)""")

    def test_travel_filters_icons_aim_and_default_next_without_mutating_source(self):
        self.check(TRAVEL_FIXTURE)
        self.check('''local panel=openTravel({2,1,4,3}); local source=panel.m_linkInfoList
          assert(__RenoDXSharedFacilities.set(1))
          assert(source.Count==4 and source[0].logicId==2)
          assert(table.concat(panel.icons,',')=='1,3' and panel.m_currentAimingLogicId==1)
          panel:_BeginTravel(2); assert(panel.travelled==nil)
          panel:_BeginTravel(1); assert(panel.travelled==1)
          panel.m_currentAimingLogicId=4; panel:_OnButtonLink(); assert(panel.linked==nil)
          panel:_OnButtonLeave(); assert(panel.leftCount==2)
          assert(__RenoDXSharedFacilities.set(0)); panel:_UpdateTrackers()
          assert(panel.m_linkInfoList==source and #panel.icons==4)
          assert(travelClass._UpdateTrackers==originalTravelUpdate)
          panel:_BeginTravel(2); assert(panel.travelled==2)''')

    def test_travel_late_panel_and_list_replacement(self):
        self.check(TRAVEL_FIXTURE)
        self.check('''assert(__RenoDXSharedFacilities.set(1))
          local panel=openTravel({2,4}); tick(.3)
          assert(#panel.icons==0 and panel.m_currentAimingLogicId==0)
          panel.m_linkInfoList=managedList({3,4,1}); panel:_UpdateTrackers()
          assert(table.concat(panel.icons,',')=='3,1')
          local cached=panel.m_linkInfoList; panel:_UpdateTrackers(); assert(panel.m_linkInfoList==cached)
          tick(2); panel:_UpdateTrackers()
          assert(table.concat(panel.icons,',')=='3,4,1' and __RenoDXSharedFacilities==nil)''')

    def test_travel_partial_install_failure_restores_hooks(self):
        self.check(TRAVEL_FIXTURE)
        self.check('''local panel=openTravel({2,1}); failHook='_BeginTravel'
          local ok,err=__RenoDXSharedFacilities.set(1)
          assert(not ok and err:find('Cannot filter travel%-pole'))
          assert(travelClass._UpdateTrackers==originalTravelUpdate and panel.m_linkInfoList.Count==2)''')

    def test_travel_filter_failure_restores_list_and_reports_consumer_failure(self):
        self.check(TRAVEL_FIXTURE)
        self.check('''local panel=openTravel({2,1}); local source=panel.m_linkInfoList
          assert(__RenoDXSharedFacilities.set(1))
          FactoryUtils.isOthersSocialBuilding=function() error('ownership unavailable') end
          panel:_UpdateTrackers()
          assert(panel.m_linkInfoList==source and #panel.icons==2)
          local ok,err=__RenoDXSharedFacilities.set(1)
          assert(not ok and err:find('ownership unavailable'))''')

    def test_travel_expired_heartbeat_cannot_block_before_cleanup_tick(self):
        self.check(TRAVEL_FIXTURE)
        self.check('''local panel=openTravel({2,1}); assert(__RenoDXSharedFacilities.set(1))
          Time.realtimeSinceStartup=3
          panel:_BeginTravel(2); assert(panel.travelled==2 and panel.m_linkInfoList.Count==2)''')

    def test_travel_lines_hide_and_restore_without_showing_previously_hidden_lines(self):
        self.check(TRAVEL_FIXTURE)
        self.check('''local panel=openTravel({2,1,4}); local source=panel.m_linkInfoList
          source[2].line.isVisible=false
          assert(__RenoDXSharedFacilities.set(1))
          assert(not source[0].line.isVisible and source[1].line.isVisible and not source[2].line.isVisible)
          source[0].line.isVisible=true; panel:_UpdateTrackers(); assert(not source[0].line.isVisible)
          assert(__RenoDXSharedFacilities.set(0))
          assert(source[0].line.isVisible and source[1].line.isVisible and not source[2].line.isVisible)''')

    def test_travel_lines_refresh_and_do_not_restore_recycled_or_destroyed_effects(self):
        self.check(TRAVEL_FIXTURE)
        self.check('''local panel=openTravel({2,4}); local source=panel.m_linkInfoList
          assert(__RenoDXSharedFacilities.set(1))
          local old=source[0].line; old.target=travelTarget(99)
          source[0].replacement=travelLine(2); panel:_UpdateTrackers()
          assert(not old.isVisible and not source[0].replacement.isVisible)
          source[1].line.destroyed=true
          tick(2.1)
          assert(not old.isVisible and source[0].replacement.isVisible and not source[1].line.isVisible)''')

    def test_travel_lines_restore_on_filter_failure_and_destination_change(self):
        self.check(TRAVEL_FIXTURE)
        self.check('''local panel=openTravel({2,1}); local source=panel.m_linkInfoList
          assert(__RenoDXSharedFacilities.set(1))
          panel.m_linkInfoList=managedList({4,3}); panel:_UpdateTrackers()
          assert(source[0].line.isVisible)
          FactoryUtils.isOthersSocialBuilding=function() error('ownership unavailable') end
          panel:_UpdateTrackers()
          assert(panel.m_linkInfoList[0].line.isVisible)''')

    def test_attack_snapshot_only_contains_hidden_other_owned_battle_facilities(self):
        self.check('''entity(1,3); entity(2,3,1); entity(3,1)
          local foreign=entity(4,3); foreign.states[1].ours=false
          local partial=entity(5,3); partial.states[1].invisibleSubCount=1
          local ok,err,ids=__RenoDXSharedFacilities.set(15)
          assert(ok and err==nil and ids=='1:1')
          ok,err,ids=__RenoDXSharedFacilities.set(1)
          assert(ok and ids=='')''')

    def test_attack_snapshot_is_empty_without_player(self):
        self.check('''entity(1,3); __RenoDXSharedFacilities.set(2)
          CS.Beyond.Gameplay.GameInstance.player=nil
          local ok,err,ids=__RenoDXSharedFacilities.set(2)
          assert(ok and ids=='')''')

    def test_attack_snapshot_preserves_uint32_fields(self):
        self.check('''local e=entity(4294967295,3); e.version=4294967295
          local ok,err,ids=__RenoDXSharedFacilities.set(2)
          assert(ok and ids=='4294967295:4294967295')''')

    def test_initialization_waits_for_lua_update(self):
        lua = LuaRuntime(unpack_returned_tuples=True)
        lua.execute(FIXTURE)
        lua.execute('savedUpdate=LuaUpdate; LuaUpdate=nil')
        self.assertIs(lua.execute(SOURCE), False)
        lua.execute('LuaUpdate=savedUpdate')
        self.assertIs(lua.execute(SOURCE), True)

    def test_missing_binding_returns_specific_error(self):
        lua = LuaRuntime(unpack_returned_tuples=True)
        lua.execute(FIXTURE)
        lua.execute('CS.Beyond.Gameplay.Factory.Unsafe.EntityExtensions.GetExtData=nil')
        ok, error = lua.execute(SOURCE)
        self.assertFalse(ok)
        self.assertIn('GetExtData is not exposed to Lua', error)

    def test_player_loading_does_not_access_ecs_or_disable_feature(self):
        self.check('''local e=entity(1,1)
          CS.Beyond.Gameplay.GameInstance.player=nil
          local manager=CS.UnityEngine.HyperGryph.ECS.EntityManager
          local getManager=manager.GetGameplayEntityManager
          manager.GetGameplayEntityManager=function() error('ECS accessed before player ready') end
          assert(__RenoDXSharedFacilities.set(1)); tick(.3)
          assert(not __RenoDXSharedFacilities.failure and #calls==0)
          manager.GetGameplayEntityManager=getManager
          CS.Beyond.Gameplay.GameInstance.player={}; tick(.3)
          for _,t in ipairs({1,2,4}) do assert(not e.states[t].ours) end''')

    def test_restore_is_deferred_across_missing_player(self):
        self.check('''local e=entity(1,1); __RenoDXSharedFacilities.set(1)
          CS.Beyond.Gameplay.GameInstance.player=nil
          assert(__RenoDXSharedFacilities.set(0)); tick(.3)
          assert(not e.states[4].ours and not __RenoDXSharedFacilities.failure)
          CS.Beyond.Gameplay.GameInstance.player={}; tick(.3)
          for _,t in ipairs({1,2,4}) do assert(e.states[t].ours) end
          assert(__RenoDXSharedFacilities==nil)''')

    def test_runtime_error_is_returned_to_native_bridge(self):
        ok, error = self.lua.execute('local e=entity(1,1); e.failOnce=true; return __RenoDXSharedFacilities.set(1)')
        self.assertFalse(ok)
        self.assertIn('injected failure after mutation', error)

    def test_hiding_disables_collision_without_extra_flag(self):
        self.check('''local e=entity(1,1); assert(__RenoDXSharedFacilities.set(1))
          for _,t in ipairs({1,2,4}) do assert(not e.states[t].ours) end
          local n=#calls; tick(.3); assert(#calls==n)''')

    def test_removed_types_are_never_selected(self):
        self.check('''local pole=entity(1,2); local other=entity(2,6)
          __RenoDXSharedFacilities.set(15)
          assert(#calls==0 and pole.states[4].ours and other.states[4].ours)''')

    def test_all_categories_and_ownership(self):
        self.check('''for index,category in ipairs({1,3,4,5}) do
          local e=entity(category,category); local mine=entity(category+10,category,1)
          __RenoDXSharedFacilities.set(2^(index-1))
          for _,t in ipairs({1,2,4}) do assert(not e.states[t].ours and mine.states[t].ours) end
          for id,previous in pairs(entities) do
            if id~=category then assert(previous.states[1].ours and previous.states[4].ours) end
          end
        end''')

    def test_off_restores_native_reason(self):
        self.check('''local e=entity(1,1); e.states[1].native=false
          __RenoDXSharedFacilities.set(1); __RenoDXSharedFacilities.set(0)
          for _,t in ipairs({1,2,4}) do assert(e.states[t].ours) end
          assert(not e.states[1].native)''')

    def test_heartbeat_expiry_restores_and_unregisters(self):
        self.check('''local e=entity(1,1); __RenoDXSharedFacilities.set(1); tick(2.1)
          for _,t in ipairs({1,2,4}) do assert(e.states[t].ours) end
          assert(__RenoDXSharedFacilities==nil and next(LuaUpdate.callbacks)==nil)''')

    def test_streaming_and_generation(self):
        self.check('''local old=entity(1,1); __RenoDXSharedFacilities.set(1)
          local new=entity(1,2); new.version=2; local n=#calls; tick(.3)
          assert(#calls==n and new.states[1].ours)
          local streamed=entity(2,1); tick(.3); assert(not streamed.states[1].ours)''')

    def test_foreign_reason_and_partial_visibility_are_preserved(self):
        self.check('''local e=entity(1,1); e.states[1].ours=false; e.states[2].invisibleSubCount=1
          __RenoDXSharedFacilities.set(1); __RenoDXSharedFacilities.set(0)
          assert(#calls==2 and not e.states[1].ours and e.states[2].ours and e.states[4].ours)
          for _,c in ipairs(calls) do assert(c.type==4) end''')

    def test_replaced_world_does_not_restore_recycled_ids(self):
        self.check('''entity(1,1); __RenoDXSharedFacilities.set(1)
          em={HasEntity=em.HasEntity,Equals=em.Equals}
          local new=entity(1,2); local n=#calls; tick(.3)
          assert(#calls==n and new.states[1].ours)''')

    def test_cleanup_waits_for_partial_visibility(self):
        self.check('''local e=entity(1,1); __RenoDXSharedFacilities.set(1)
          e.states[1].invisibleSubCount=1; __RenoDXSharedFacilities.set(0)
          assert(not e.states[1].ours and e.states[4].ours)
          e.states[1].invisibleSubCount=0; tick(.3); assert(e.states[1].ours)''')

    def test_exception_rolls_back_and_stops_applying(self):
        self.check('''local e=entity(1,1); e.failOnce=true
          assert(not __RenoDXSharedFacilities.set(1))
          for _,t in ipairs({1,2,4}) do assert(e.states[t].ours) end
          local n=#calls; tick(.3); assert(#calls==n)''')


if __name__ == '__main__':
    unittest.main()
