"""Management/team integration against the real wheel controller and mocked game APIs."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'native_menu'))
from unity_fixture import FIXTURE
from lupa import LuaRuntime

ROOT = Path(__file__).resolve().parents[2]

def script(path, delimiter='lua'):
    return path.read_text().split(f'R"{delimiter}(', 1)[1].split(f'){delimiter}"', 1)[0]

FRAMEWORK = script(ROOT / 'ui/native_menu/unity.hpp') + script(ROOT / 'ui/native_menu/endfield_wheel.hpp')
INSTALL = script(ROOT / 'ui/utility_wheel.hpp')
UPDATE = (ROOT / 'ui/utility_wheel.hpp').read_text().split('R"lua(', 2)[2].split(')lua"', 1)[0]
STOP = script(ROOT / 'ui/utility_wheel.hpp', 'stop')
NEXT_PAGE = script(ROOT / 'ui/utility_wheel.hpp', 'page')

class UtilityWheelTests(unittest.TestCase):
    def setUp(self):
        self.lua = LuaRuntime(unpack_returned_tuples=True)
        self.lua.execute(FIXTURE)
        self.lua.execute('''
          function dict(t) function t:TryGetValue(k) return self[k]~=nil,self[k] end;return t end
          GEnums={CharTeamType={Main=0,Temp=1},DomainPoiType={Settlement=1,DomainShop=2,DomainDepot=3,KiteStation=4},SpaceshipRoomType={ControlCenter=1}}
          PhaseId={CharFormation=16,SpaceshipControlCenter=11,SettlementMain=12,ShopTrade=13,DomainDepotPackage=14,KiteStation=15}
          Tables={globalConst={totalSquadNum=5},domainPoiTable=dict({}),domainDataTable=dict({domain_2={domainPoiTypeGroup={2,3,4}}}),spaceshipRoomTypeTable={[1]={icon='control'}}}
          for i,phase in ipairs({'SettlementMain','ShopTrade','DomainDepotPackage','KiteStation'}) do
            Tables.domainPoiTable[i]={phaseId=phase,icon='poi'..i,unlockSystemType=i}
          end
          GameInstance={player={domainDevelopmentSystem={domainDevDataDic=dict({domain_2={}})}}}
          bag={teamList={Count=5},curTeamIndex=0,curTeamType=0};requests={};dead={};Language={}
          for i=0,4 do
            bag.teamList[i]={name=i==0 and 'Custom name' or '',leader=i*2+1,memberList={Count=2,[0]=i*2+1,[1]=i*2+2}}
            Language['LUA_TEAM_NUM_'..(i+1)]='Team '..(i+1)
          end
          function bag:SendSetActiveTeam(index)table.insert(requests,index)end
          GameInstance.player.charBag=bag
          GameInstance.player.squadManager={isWaitingNewSelfInfo=false,isSquadLoading=false}
          ForbidType={ForbidSetSquad=1}
          Utils.isForbidden=function()return forbidden==true end
          Utils.isInDungeon=function()return dungeon==true end
          Utils.isCurSquadAllDead=function()return allDead==true end
          CharInfoUtils={isCharDead=function(id)return dead[id]==true end,
            getPlayerCharInfoByInstId=function(id)assert(id>0);return {templateId='char_'..id}end}
          locked={};blocked={};poiBlocked={};opened={};loaded={}
          Utils.isSystemUnlocked=function(id)return not locked[id]end
          UIConst={UI_SPRITE_CHAR_HEAD_RECTANGLE='Heads',UI_CHAR_HEAD_SQUARE_PREFIX='head_',UI_SPRITE_DOMAIN='Domain',UI_SPRITE_SPACESHIP_ROOM='Spaceship/SpaceshipRoom'}
          DomainPOIUtils={CheckCanOpenPOIFunc={[2]='shop',[3]='depot',[4]='environment'}}
          for id,name in pairs(DomainPOIUtils.CheckCanOpenPOIFunc) do
            DomainPOIUtils[name]=function(domain)assert(domain=='domain_2');return not poiBlocked[id]end
          end
          PhaseManager={}
          function PhaseManager:CheckCanOpenPhase(phase,args)return not blocked[phase]end
          function PhaseManager:OpenPhase(phase,args)table.insert(opened,{phase=phase,args=args})end
          w=makeWheel(8)
          for i=1,8 do
            w.m_abilityCells:Get(i).ability.view.icon.transform.bounds.center={x=math.sin((i-1)*math.pi/4)*300,y=math.cos((i-1)*math.pi/4)*300}
          end
          function w:LoadSprite(path,name)local sprite=path..'/'..name;loaded[sprite]=true;return sprite end
        ''')
        self.lua.execute(FRAMEWORK)
        self.assertEqual(self.lua.execute(INSTALL), (True, None))
        self.lua.execute('s=__RenoDXUtilityWheel;callbacks[1]();s.selectWheelPage(2)')

    def test_shortcut_cycles_and_wraps_without_activating_entries(self):
        for expected in (3, 1, 2):
            self.lua.execute('CS.UnityEngine.Time.unscaledTime=CS.UnityEngine.Time.unscaledTime+.01')
            self.assertEqual(self.lua.execute(NEXT_PAGE), (True, None))
            self.assertEqual(self.lua.eval('s.wheelPageIndex'), expected)
        self.lua.execute('assert(#opened==0 and #requests==0)')

    def test_shortcut_ignores_closed_replaced_and_destroyed_wheel(self):
        for change in ('w.m_isSelectorShown=false',
                       'w.m_isSelectorShown=true;UIManager.m_openedPanels[PanelId.GeneralAbility]=nil',
                       'UIManager.m_openedPanels[PanelId.GeneralAbility]=w;s.destroy()'):
            self.lua.execute(change)
            self.assertEqual(self.lua.execute(NEXT_PAGE), (True, None))
            self.assertEqual(self.lua.eval('s.wheelPageIndex'), 2)
        self.lua.execute('assert(#opened==0 and #requests==0)')

    def test_shortcut_respects_enabled_pages_and_order(self):
        self.lua.execute('page_mask=6;page_order=5;remember_page=false')
        self.lua.execute(UPDATE)
        self.lua.execute('callbacks[1]();assert(s.wheelPages[1].id=="teams")')
        for expected in ('management', 'teams'):
            self.lua.execute('CS.UnityEngine.Time.unscaledTime=CS.UnityEngine.Time.unscaledTime+.01')
            self.assertEqual(self.lua.execute(NEXT_PAGE), (True, None))
            self.assertEqual(self.lua.eval('s.wheelPages[s.wheelPageIndex].id'), expected)
        for mask in (2, 1, 0):
            self.lua.execute(f'page_mask={mask}')
            self.lua.execute(UPDATE)
            self.lua.execute('callbacks[1]()')
            self.assertEqual(self.lua.execute(NEXT_PAGE), (True, None))
            self.assertEqual(self.lua.eval('s.wheelPageIndex'), 1)

    def test_five_native_icons_in_requested_order(self):
        self.lua.execute('''
          assert(#s.wheelEntries==5 and s.wheelPageLabel.text=='2 / 3')
          local labels={'Dijiang Control Nexus','Wuling Outpost Management','Wuling Stock Redistribution','Wuling Depot Node','Wuling Environment Monitoring'}
          for i,v in ipairs(s.wheelEntries) do
            assert(v.entry.slot==i and v.entry.label==labels[i])
            local expected=i==1 and 'Spaceship/SpaceshipRoom/control' or 'Domain/poi'..(i-1)
            assert(v.cell.ability.view.icon.sprite==expected and v.cell.shadowAbility.view.icon.sprite==expected)
          end
        ''')

    def test_all_actions_use_correct_phase_and_region(self):
        self.lua.execute('''
          for _,entry in ipairs(s.wheelPages[2].entries) do entry.action() end
          assert(#opened==5 and opened[1].phase==11 and opened[1].args==nil)
          assert(opened[2].phase==12 and opened[2].args=='domain_2')
          for i=3,5 do assert(opened[i].phase==10+i and opened[i].args.domainId=='domain_2')end
        ''')

    def test_actions_wait_until_selector_animation_ends(self):
        self.lua.execute('''
          function w:_RefreshWheelShownState(v) self.m_isSelectorShown=v end
          s.finishWheel(s.wheelPages[2].entries[3]);callbacks[1]();assert(#opened==0)
          w.view.selectorAnim.gameObject:SetActive(false);callbacks[1]()
          assert(#opened==1 and opened[1].phase==13 and opened[1].args.domainId=='domain_2')
        ''')

    def test_native_first_page_restored(self):
        self.lua.execute('''
          s.selectWheelPage(1);assert(not s.pageTwo and w.m_canReleaseCloseSelector)
          for i=1,8 do local c=w.m_abilityCells:Get(i);assert(c.button.enabled and c.ability.view.icon.sprite=='original')end
        ''')

    def test_region_locked_keeps_only_dijiang(self):
        self.lua.execute("GameInstance.player.domainDevelopmentSystem.domainDevDataDic.domain_2=nil;s.selectWheelPage(2);assert(#s.wheelEntries==1)")

    def test_native_unlock_and_poi_checks(self):
        self.lua.execute('''
          locked[1]=true;poiBlocked[2]=true;blocked[14]=true;poiBlocked[4]=true
          s.selectWheelPage(2);assert(#s.wheelEntries==1)
          for i=2,5 do s.wheelPages[2].entries[i].action()end;assert(#opened==0)
        ''')

    def test_action_rechecks_state_after_close(self):
        self.lua.execute('''
          s.finishWheel(s.wheelPages[2].entries[4]);poiBlocked[3]=true
          callbacks[1]();assert(#opened==0)
        ''')

    def test_missing_poi_or_membership_is_not_opened(self):
        self.lua.execute('''
          Tables.domainPoiTable[2]=nil;Tables.domainDataTable.domain_2.domainPoiTypeGroup={2,3}
          s.selectWheelPage(2);assert(#s.wheelEntries==3)
        ''')

    def test_heartbeat_loss_cancels_pending_action_and_restores(self):
        self.lua.execute('''
          s.finishWheel(s.wheelPages[2].entries[3]);CS.UnityEngine.Time.unscaledTime=10;callbacks[1]()
          assert(#opened==0 and not s.pageTwo and not s.wheelRoot)
        ''')
        self.assertEqual(self.lua.execute(UPDATE), (True, None))

    def test_reinstallation_reuses_controller(self):
        self.assertEqual(self.lua.execute(INSTALL), (True, None))
        self.lua.execute('assert(s==__RenoDXUtilityWheel and #callbacks==1);s.destroy();assert(__RenoDXUtilityWheel==nil)')
        self.assertFalse(self.lua.execute(UPDATE))

    def test_compatibility_lock_cancels_action_and_restores_native_wheel(self):
        self.lua.execute('s.finishWheel(s.wheelPages[2].entries[3])')
        self.assertEqual(self.lua.execute(STOP), (True, None))
        self.lua.execute('''
          assert(s.destroyed and not s.pendingWheelAction and not s.wheelRoot)
          assert(__RenoDXUtilityWheel==nil and #opened==0)
          for i=1,8 do
            local cell=w.m_abilityCells:Get(i)
            assert(cell.button.enabled and cell.ability.view.icon.sprite=='original')
          end
        ''')
        self.assertFalse(self.lua.execute(UPDATE))
        self.assertEqual(self.lua.execute(STOP), (True, None))
        self.assertEqual(self.lua.execute(INSTALL), (True, None))

    def test_install_waits_for_game_session(self):
        self.lua.execute(STOP)
        self.lua.execute('GameInstance.player=nil')
        self.assertEqual(self.lua.execute(INSTALL), (False, None))
        self.lua.execute('assert(__RenoDXUtilityWheel==nil)')

    def test_team_data_arriving_while_page_open_refreshes_entries(self):
        self.lua.execute("""
          local populated=bag.teamList
          bag.teamList={Count=0};s.selectWheelPage(3);assert(#s.wheelEntries==0)
          bag.teamList=populated
          CS.UnityEngine.Time.unscaledTime=.3;s.keepAlive();callbacks[1]()
          assert(#s.wheelEntries==5 and not s.error)
        """)

    def test_native_cell_pool_rebuild_refreshes_custom_page(self):
        self.lua.execute("""
          s.selectWheelPage(3)
          local replacement=makeWheel(8)
          w.m_abilityCells=replacement.m_abilityCells
          UIManager.m_openedPanels[PanelId.GeneralAbility]=w
          callbacks[1]();callbacks[1]()
          local current={}
          for i=1,w.m_abilityCells:GetCount() do current[w.m_abilityCells:Get(i)]=true end
          assert(#s.wheelEntries==5 and not s.error)
          for _,item in ipairs(s.wheelEntries) do assert(current[item.cell]) end
        """)

    def test_team_names_portraits_and_existing_slots(self):
        self.lua.execute('''
          s.selectWheelPage(3)
          assert(s.wheelPageLabel.text=='3 / 3' and #s.wheelEntries==5)
          assert(s.wheelEntries[1].entry.label()=='1 - Custom name (Active)')
          assert(s.wheelEntries[2].entry.label()=='2 - Team 2')
          assert(s.wheelEntries[2].cell.ability.view.icon.sprite=='Heads/head_char_3')
          bag.teamList[1].name='Renamed';assert(s.wheelEntries[2].entry.label()=='2 - Renamed')
          bag.teamList.Count=2;s.selectWheelPage(3);assert(#s.wheelEntries==2)
          assert(#requests==0)
        ''')

    def test_native_team_activation_only_after_close(self):
        self.lua.execute('''
          s.selectWheelPage(3)
          function w:_RefreshWheelShownState(v) self.m_isSelectorShown=v end
          s.finishWheel(s.wheelPages[3].entries[2]);callbacks[1]();assert(#requests==0)
          w.view.selectorAnim.gameObject:SetActive(false);callbacks[1]()
          assert(#requests==1 and requests[1]==1 and bag.curTeamIndex==0)
          assert(bag.teamList[1].memberList[0]==3 and bag.teamList[1].name=='')
        ''')

    def test_active_team_and_duplicate_requests_do_nothing(self):
        self.lua.execute('''
          s.selectWheelPage(3)
          s.wheelPages[3].entries[1].action();assert(#requests==0)
          s.wheelPages[3].entries[2].action()
          s.wheelPages[3].entries[2].action();s.wheelPages[3].entries[3].action()
          assert(#requests==1)
          bag.curTeamIndex=1
          GameInstance.player.squadManager.isSquadLoading=true
          s.wheelPages[3].entries[3].action();assert(#requests==1)
          GameInstance.player.squadManager.isSquadLoading=false
          s.wheelPages[3].entries[3].action();assert(#requests==2 and requests[2]==2)
        ''')

    def test_restrictions_and_target_survivors(self):
        self.lua.execute('''
          s.selectWheelPage(3);e=s.wheelPages[3].entries[2]
          forbidden=true;e.action();forbidden=false
          dungeon=true;e.action();dungeon=false
          allDead=true;e.action();allDead=false
          bag.curTeamType=1;e.action();bag.curTeamType=0
          blocked[16]=true;e.action();blocked[16]=nil
          GameInstance.player.squadManager.isWaitingNewSelfInfo=true;e.action()
          GameInstance.player.squadManager.isWaitingNewSelfInfo=false
          dead[3]=true;dead[4]=true;e.action();assert(#requests==0)
          dead[4]=false;e.action();assert(#requests==1 and requests[1]==1)
        ''')

    def test_state_rechecked_after_selection(self):
        self.lua.execute('''
          s.selectWheelPage(3);s.finishWheel(s.wheelPages[3].entries[2]);forbidden=true
          w.m_isSelectorShown=false;w.view.selectorAnim.gameObject:SetActive(false);callbacks[1]()
          assert(#requests==0)
        ''')

    def test_queued_switch_cannot_cross_session(self):
        self.lua.execute('''
          s.selectWheelPage(3);s.finishWheel(s.wheelPages[3].entries[2])
          GameInstance.player.charBag=setmetatable({},{__index=bag})
          w.m_isSelectorShown=false;w.view.selectorAnim.gameObject:SetActive(false);callbacks[1]()
          assert(#requests==0)
        ''')

    def test_manual_retry_after_timeout_never_auto_resends(self):
        self.lua.execute('''
          s.selectWheelPage(3);e=s.wheelPages[3].entries[2];e.action()
          CS.UnityEngine.Time.unscaledTime=11;s.keepAlive();callbacks[1]();assert(#requests==1)
          e.action();assert(#requests==2)
        ''')

    def test_empty_team_is_hidden_and_invalid_leader_falls_back(self):
        self.lua.execute('''
          bag.teamList[0].memberList={Count=2,[0]=0,[1]=0}
          bag.teamList[1].memberList[0]=0;bag.teamList[1].leader=nil
          s.selectWheelPage(3);assert(#s.wheelEntries==4)
          assert(s.wheelEntries[1].cell.ability.view.icon.sprite=='Heads/head_char_4')
        ''')

    def test_team_page_localization_preserves_dynamic_names(self):
        self.lua.execute("s.selectWheelPage(3);language=1;translations={['53656c656374205465616d']='45717569706573',['416374697665']='4163746966'}")
        self.assertEqual(self.lua.execute(UPDATE), (True, None))
        self.lua.execute("assert(s.wheelPages[3].label=='Equipes');assert(s.wheelPages[3].entries[1].label()=='1 - Custom name (Actif)')")

    def test_disabled_team_is_dimmed_and_cannot_be_selected(self):
        self.lua.execute('''
          s.selectWheelPage(3);mouseY=300;callbacks[1]()
          local cell=s.wheelEntries[1].cell
          assert(cell.ability.view.normalNodeCanvasGroup.alpha==.35)
          assert(w.view.hoverAbilityNameTxt.text=='1 - Custom name (Active)')
          bag.teamList[0].name='Updated';callbacks[1]()
          assert(w.view.hoverAbilityNameTxt.text=='1 - Updated (Active)')
          s.finishWheel(s.wheelPages[3].entries[1]);assert(not s.pendingWheelAction)
          s.restoreWheel();assert(cell.ability.view.normalNodeCanvasGroup.alpha==.3)
        ''')

    def test_switch_exception_is_not_retried_by_ticks_or_clicks(self):
        self.lua.execute('''
          s.selectWheelPage(3)
          function bag:SendSetActiveTeam(index)table.insert(requests,index);error('native refusal')end
          local ok=pcall(s.wheelPages[3].entries[2].action);assert(not ok and #requests==1)
          s.wheelPages[3].entries[2].action();callbacks[1]();assert(#requests==1)
        ''')

    def test_scripts_stay_ascii_for_native_bridge(self):
        self.assertTrue(INSTALL.isascii() and UPDATE.isascii())

    def test_native_team_leader_id_can_be_second_member(self):
        self.lua.execute('''
          bag.teamList[1].leader=4
          s.selectWheelPage(1)
          local cell=w.m_abilityCells:Get(2)
          cell.ability.view.icon.preserveAspect=false
          cell.shadowAbility.view.icon.preserveAspect=true
          s.selectWheelPage(3);callbacks[1]()
          assert(not s.error and #s.wheelEntries==5)
          assert(s.wheelEntries[2].cell.ability.view.icon.sprite=='Heads/head_char_4')
          assert(cell.ability.view.icon.preserveAspect and cell.shadowAbility.view.icon.preserveAspect)
          s.selectWheelPage(2);callbacks[1]();assert(not s.error and #s.wheelEntries==5)
          assert(not cell.ability.view.icon.preserveAspect and cell.shadowAbility.view.icon.preserveAspect)
          s.selectWheelPage(1);callbacks[1]();assert(not s.error and not s.pageTwo)
        ''')

    def test_all_page_orders_and_visibility_combinations(self):
        orders = ((1,2,3),(1,3,2),(2,1,3),(2,3,1),(3,1,2),(3,2,1))
        for order, indices in enumerate(orders):
            for mask in range(8):
                with self.subTest(order=order, mask=mask):
                    self.lua.globals().page_order=order
                    self.lua.globals().page_mask=mask
                    self.assertEqual(self.lua.execute(UPDATE), (True, None))
                    expected=[('tools','management','teams')[i-1] for i in indices if mask & (1 << (i-1))]
                    actual=self.lua.eval('function() local ids={} for _,p in ipairs(s.wheelPages)do table.insert(ids,p.id)end return table.concat(ids,",") end')()
                    self.assertEqual(actual, ','.join(expected))
                    self.lua.execute('callbacks[1]();assert(not s.error)')
                    if not expected or expected==['tools']:
                        self.lua.execute('assert(not s.wheelRoot and not w.pcSuspended)')
                    else:
                        self.lua.execute('s.selectWheelPage(1);callbacks[1]();assert(not s.error)')
                        if len(expected)==1:
                            self.lua.execute('assert(not s.wheelNavRoot.activeSelf);s.navigateWheel(1);assert(s.wheelPageIndex==1)')

    def test_page_changes_cancel_queued_team_action(self):
        self.lua.execute('s.selectWheelPage(3);s.finishWheel(s.wheelPages[3].entries[2]);page_mask=3')
        self.assertEqual(self.lua.execute(UPDATE), (True, None))
        self.lua.execute('''
          assert(not s.pendingWheelAction and s.wheelPageIndex==1)
          w.m_isSelectorShown=false;w.view.selectorAnim.gameObject:SetActive(false);callbacks[1]()
          assert(#requests==0)
        ''')

    def test_sort_preserves_selected_page_by_identity(self):
        self.lua.execute('s.selectWheelPage(3);page_order=5')
        self.assertEqual(self.lua.execute(UPDATE), (True, None))
        self.lua.execute("assert(s.wheelPageIndex==1 and s.wheelPages[1].id=='teams');callbacks[1]();assert(#s.wheelEntries==5)")
        self.lua.execute('page_order=2')
        self.assertEqual(self.lua.execute(UPDATE), (True, None))
        self.lua.execute("assert(s.wheelPageIndex==3 and s.wheelPages[3].id=='teams')")

    def test_remember_page_off_reopens_first_configured_page(self):
        self.lua.execute('remember_page=false;page_order=4')
        self.assertEqual(self.lua.execute(UPDATE), (True, None))
        self.lua.execute('''
          callbacks[1]();s.selectWheelPage(3);s.restoreWheel()
          assert(s.wheelPageIndex==1);callbacks[1]()
          assert(s.wheelPages[s.wheelPageIndex].id=='teams' and #s.wheelEntries==5)
        ''')

    def test_hidden_pages_are_translated_before_reenabling(self):
        self.lua.execute("page_mask=1;language=1;translations={['53656c656374205465616d']='45717569706573'}")
        self.assertEqual(self.lua.execute(UPDATE), (True, None))
        self.lua.execute('page_mask=7')
        self.assertEqual(self.lua.execute(UPDATE), (True, None))
        self.lua.execute("assert(s.wheelPages[3].label=='Equipes')")

if __name__ == '__main__':
    unittest.main()
