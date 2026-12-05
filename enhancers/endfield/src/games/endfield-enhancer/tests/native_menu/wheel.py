"""Standalone wheel regression tests without a settings-menu instance."""
from pathlib import Path
import sys, unittest
from lupa import LuaRuntime
from unity_fixture import FIXTURE
ROOT=Path(__file__).resolve().parents[2]
def script(path):
 return path.read_text().split('R"lua(',1)[1].split(')lua"',1)[0]
SOURCE=script(ROOT/'ui/native_menu/unity.hpp')+script(ROOT/'ui/native_menu/endfield_wheel.hpp')
class WheelTests(unittest.TestCase):
 def setUp(self):
  self.lua=LuaRuntime(unpack_returned_tuples=True);self.lua.execute(FIXTURE);self.lua.execute(SOURCE)
  self.lua.execute("""
   testWheel=RenoDXEndfieldWheel.Create({id='testWheel',pages={
    {id='native',native=true,label='Select Tool'},
    {id='example',label='Select Shortcut',entries={{id='example',slot=1,label='Example Action',icon=function()return testWheel.wheelSprite or 'example' end,action=function()testWheel.open=true end}}},
   }})
  """)
 def test_wheel_second_page_has_one_launcher(self):
   self.lua.execute("local w,cell=makeWheel();callbacks[1]();local s=testWheel;s.wheelArrows[2].onClick.fn();CS.UnityEngine.Time.unscaledTime=CS.UnityEngine.Time.unscaledTime+.016;assert(s.pageTwo and cell.activeSelf and not binding[42] and w.pcSuspended and not w.m_canReleaseCloseSelector);local n=0;for _,c in ipairs(s.wheelPage.transform.children)do if c.gameObject.components.Button then n=n+1;mouseY=300;callbacks[1]();c.gameObject.components.Button.onClick.fn();CS.UnityEngine.Time.unscaledTime=CS.UnityEngine.Time.unscaledTime+.016;callbacks[1]() end end;assert(n==1 and s.open and not w.m_isSelectorShown and cell.activeSelf)")
 def test_page_button_does_not_select_tool(self):
   self.lua.execute("makeWheel();overNav=true;callbacks[1]();assert(not binding[42]);overNav=false;mouseX=400;callbacks[1]();assert(binding[42]);UIManager.m_openedPanels[3]:_RefreshWheelShownState(false);callbacks[1]();assert(testWheel.wheelRoot==nil)")
 def test_page_navigation_clears_expanded_selection(self):
   self.lua.execute("""
    local w=makeWheel()
    local bounds={extents={x=180},min={y=-65},center={y=0}}
    w.view.middleAnim.transform.bounds=bounds
    w.view.hoverAbilityNameTxt={transform={bounds=bounds}}
    CS.UnityEngine.RectTransformUtility={CalculateRelativeRectTransformBounds=function(_,t)return t.bounds or {center={x=0,y=300}} end}
    callbacks[1]()
    local s=testWheel
    assert(not s.error)
    local left=s.wheelArrows[1].transform.anchoredPosition
    local right=s.wheelArrows[2].transform.anchoredPosition
    assert(left.x+22<400-180 and right.x>400+180 and left.y==right.y and left.y==-400)
    local initial=s.wheelPageLabel.rectTransform.anchoredPosition.y
    bounds.min.y=-105
    callbacks[1]()
    local expanded=s.wheelPageLabel.rectTransform.anchoredPosition.y
    assert(expanded<initial and expanded>-600)
    s.wheelArrows[1].onClick.fn();CS.UnityEngine.Time.unscaledTime=CS.UnityEngine.Time.unscaledTime+.016
    assert(s.wheelPageLabel.text=='2 / 2')
    s.wheelArrows[2].onClick.fn();CS.UnityEngine.Time.unscaledTime=CS.UnityEngine.Time.unscaledTime+.016
    assert(s.wheelPageLabel.text=='1 / 2')
   """)
 def test_page_two_empty_release_never_selects_native_tool(self):
   self.lua.execute("local w=makeWheel();callbacks[1]();local s=testWheel;s.wheelArrows[2].onClick.fn();CS.UnityEngine.Time.unscaledTime=CS.UnityEngine.Time.unscaledTime+.016;mouseX=300;mouseY=0;callbacks[1]();assert(w.m_hoverSelectorType==-1 and w.pcSuspended);w.startPress=false;callbacks[1]();callbacks[1]();assert(not w.m_isSelectorShown and not s.open and not s.error and w.m_canReleaseCloseSelector)")
 def test_page_two_hover_release_uses_native_presentation(self):
   self.lua.execute("local w=makeWheel();callbacks[1]();local s=testWheel;s.wheelArrows[2].onClick.fn();CS.UnityEngine.Time.unscaledTime=CS.UnityEngine.Time.unscaledTime+.016;mouseY=300;callbacks[1]();assert(w.view.hoverAbilityNameTxt.text=='Example Action' and w.view.middleStateCtrl.state=='SelectState');assert(s.nativeCell.animationWrapper.animation=='generalability_selector_cell_highlight');w.startPress=false;callbacks[1]();callbacks[1]();assert(s.open and not s.error)")
 def test_page_two_cancel_restores_icon_without_opening(self):
   self.lua.execute("local w=makeWheel();callbacks[1]();local s=testWheel;s.wheelSprite='renodx';s.wheelArrows[2].onClick.fn();CS.UnityEngine.Time.unscaledTime=CS.UnityEngine.Time.unscaledTime+.016;local cell=s.nativeCell;assert(cell.ability.view.icon.sprite=='renodx');mouseY=300;callbacks[1]();w:_RefreshWheelShownState(false);callbacks[1]();assert(not s.open and cell.ability.view.icon.sprite=='original' and cell.button.enabled and cell.ability.view.normalNodeCanvasGroup.alpha==.3 and cell.ability.view.lockedNode.gameObject.activeSelf and not s.error)")
 def test_center_and_arrow_approach_do_not_select_tools(self):
   self.lua.execute("local w=makeWheel();callbacks[1]();assert(w.pcSuspended and not binding[42]);mouseX=400;callbacks[1]();assert(w.m_hoverSelectorType==12);mouseX=270;callbacks[1]();assert(w.m_hoverSelectorType==12 and binding[42]);overNav=true;callbacks[1]();assert(w.m_hoverSelectorType==-1 and not binding[42]);overNav=false;mouseX=0;mouseY=200;callbacks[1]();assert(w.m_hoverSelectorType==-1);mouseY=300;callbacks[1]();assert(w.m_hoverSelectorType==12)")
 def test_page_two_requires_pointer_near_outer_ring(self):
   self.lua.execute("local w=makeWheel();callbacks[1]();local s=testWheel;s.wheelArrows[2].onClick.fn();CS.UnityEngine.Time.unscaledTime=CS.UnityEngine.Time.unscaledTime+.016;mouseY=150;callbacks[1]();assert(not s.launcherHovered);mouseY=260;callbacks[1]();assert(s.launcherHovered)")
 def test_arrow_without_sprite_uses_two_strokes(self):
   self.lua.execute("makeWheel();callbacks[1]();for _,m in ipairs(testWheel.wheelMotions) do assert(m.graphic.enabled==false and #m.parts==2);assert(m.parts[1].transform.localRotation.z==-45 and m.parts[2].transform.localRotation.z==45);assert(m.parts[1].transform.sizeDelta.x==17 and m.parts[1].transform.sizeDelta.y==3)end;overNav=true;callbacks[1]();local m=testWheel.wheelMotions[1];assert(m.parts[1].color==m.graphic.color and m.parts[2].color==m.graphic.color)")
 def test_arrow_has_visible_hover_and_press_motion(self):
   self.lua.execute("makeWheel();callbacks[1]();local s=testWheel;local b=s.wheelArrows[1];local motion=s.wheelMotions[1];overNav=true;for i=1,12 do callbacks[1]() end;assert(motion.visual.localScale.y>1.25 and motion.graphic.color[4]>.95);assert(b:GetComponent('Image').color[4]==0);b.onClick.fn();CS.UnityEngine.Time.unscaledTime=CS.UnityEngine.Time.unscaledTime+.016;for i=1,10 do callbacks[1]() end;assert(motion.visual.localScale.y<.8);assert(b:GetComponent('Image').color[4]==0)")
 def test_supplied_arrow_sprite_is_preserved(self):
   self.lua.execute("testWheel.arrowSprite='native-arrow';makeWheel();callbacks[1]();for _,m in ipairs(testWheel.wheelMotions) do assert(m.graphic.sprite=='native-arrow' and m.graphic.enabled~=false and m.parts==nil)end")
 def test_multiple_pages_entries_actions_and_last_page(self):
   self.lua.execute("""
    local w=makeWheel(4);local s=testWheel
    table.insert(s.wheelPages,{id='extra',label='Select Menu',entries={
     {id='a',slot=1,label='First',icon=function()return 'a'end,action=function()selected='a'end},
     {id='b',slot=2,label='Second',icon=function()return 'b'end,action=function()selected='b'end},
     {id='c',slot=3,label='Hidden',available=function()return false end,icon=function()return 'c'end,action=function()error('hidden')end},
    }})
    callbacks[1]();s.wheelArrows[2].onClick.fn();CS.UnityEngine.Time.unscaledTime=CS.UnityEngine.Time.unscaledTime+.016;s.wheelArrows[2].onClick.fn();CS.UnityEngine.Time.unscaledTime=CS.UnityEngine.Time.unscaledTime+.016
    assert(s.wheelPageIndex==3 and #s.wheelEntries==2 and s.wheelPageLabel.text=='3 / 3');for i=1,4 do assert(w.m_abilityCells:Get(i).gameObject.activeSelf and not w.m_abilityCells:Get(i).button.enabled)end;assert(not w.m_abilityCells:Get(3).ability.view.gameObject.activeSelf);assert(s.wheelEntries[2].cell.shadowAbility.view.gameObject.activeSelf and s.wheelEntries[2].cell.ability.view.normalNode.gameObject.activeSelf)
    mouseX=300;callbacks[1]();assert(w.view.hoverAbilityNameTxt.text=='Second')
    w.startPress=false;callbacks[1]();callbacks[1]();assert(selected=='b' and not s.error)
    w:_RefreshWheelShownState(true);w.startPress=true;callbacks[1]()
    assert(s.wheelPageIndex==3 and #s.wheelEntries==2)
    s.wheelArrows[2].onClick.fn();CS.UnityEngine.Time.unscaledTime=CS.UnityEngine.Time.unscaledTime+.016;assert(s.wheelPageIndex==1 and not s.pageTwo and w.tempRestored)
   """)
 def test_native_animation_parent_and_deferred_action(self):
   self.lua.execute("""
    local w=makeWheel();local s=testWheel;callbacks[1]()
    assert(s.wheelRoot.transform.parent==w.m_abilityCells:Get(1).transform.parent);assert(s.wheelNavRoot.transform.parent==w.view.middleAnim.transform);assert(s.wheelPageLabel.rectTransform.parent==s.wheelNavRoot.transform)
    s.wheelArrows[2].onClick.fn();CS.UnityEngine.Time.unscaledTime=CS.UnityEngine.Time.unscaledTime+.016;mouseY=300;callbacks[1]()
    local cell=s.nativeCell
    function w:_RefreshWheelShownState(v)self.m_isSelectorShown=v end
    w.startPress=false;callbacks[1]();callbacks[1]()
    assert(not s.open and s.wheelRoot and s.pageTwo and not cell.button.enabled)
    w.view.selectorAnim.gameObject:SetActive(false);callbacks[1]()
    assert(s.open and cell.button.enabled and not s.wheelRoot and not s.error)
   """)
 def test_custom_idle_prompt_restored_on_native_page(self):
   self.lua.execute("""
    local w=makeWheel();local prompt={text='- Select Tool -'}
    w.view.middleAnim.GetComponentsInChildren=function()return {[0]=prompt,Length=1}end
    local s=testWheel;callbacks[1]();s.wheelArrows[2].onClick.fn();CS.UnityEngine.Time.unscaledTime=CS.UnityEngine.Time.unscaledTime+.016
    assert(prompt.text=='Select Shortcut')
    s.wheelArrows[2].onClick.fn();CS.UnityEngine.Time.unscaledTime=CS.UnityEngine.Time.unscaledTime+.016;assert(prompt.text=='- Select Tool -' and not s.error)
   """)
 def test_rotated_rendered_slot_still_hovers_and_clicks(self):
   self.lua.execute("""
    local w=makeWheel(4);callbacks[1]();local s=testWheel;s.wheelArrows[2].onClick.fn();CS.UnityEngine.Time.unscaledTime=CS.UnityEngine.Time.unscaledTime+.016
    local cell=s.nativeCell
    cell.ability.view.icon.transform.bounds.center={x=300,y=0}
    mouseX=300;mouseY=0;callbacks[1]();assert(s.hoveredEntry and s.hoveredEntry.cell==cell)
    for _,child in ipairs(s.wheelPage.transform.children)do
     local button=child.gameObject.components.Button
     if button then button.onClick.fn() end
    end
    callbacks[1]();assert(s.open and not s.error)
   """)
 def test_arrow_click_wins_over_stale_launcher_hover(self):
   self.lua.execute("""
    local w=makeWheel();local s=testWheel;callbacks[1]()
    s.wheelArrows[2].onClick.fn();CS.UnityEngine.Time.unscaledTime=.1
    mouseY=300;callbacks[1]();assert(s.hoveredEntry)
    local hit=s.wheelPage.transform.children[1].gameObject.components.Button
    -- EventSystem dispatch precedes Tick, leaving the old entry hovered.
    overNav=true;hit.onClick.fn()
    assert(s.wheelPageIndex==1 and w.m_isSelectorShown and not s.pendingWheelAction and not s.open)
    s.wheelArrows[1].onClick.fn()
    assert(s.wheelPageIndex==1) -- same pointer event cannot navigate twice
    hit.onClick.fn();assert(not s.open and w.m_isSelectorShown)
   """)
 def test_custom_ring_completes_and_restores_native_gap(self):
   self.lua.execute("""
    local w=makeWheel();local ring={type=3,fillMethod=4,fillAmount=.3,rectTransform={rect={width=800,height=800}}}
    ringImages={[0]=ring,Length=1};local s=testWheel;callbacks[1]()
    s.wheelArrows[2].onClick.fn();CS.UnityEngine.Time.unscaledTime=.1;callbacks[1]();assert(ring.fillAmount==.3)
    ring.fillAmount=.875;callbacks[1]();assert(ring.fillAmount==1)
    s.wheelArrows[2].onClick.fn();assert(ring.fillAmount==.875 and not s.pageTwo)
   """)
 def test_native_hover_sound_fires_only_on_entry(self):
   self.lua.execute("""
    local w=makeWheel();local s=testWheel;callbacks[1]()
    s.wheelArrows[2].onClick.fn();CS.UnityEngine.Time.unscaledTime=.1
    mouseY=300;callbacks[1]();assert(#sounds==1 and sounds[1]=='Au_UI_Hover_GeneralAbility')
    for i=1,10 do callbacks[1]() end;assert(#sounds==1)
    mouseY=0;callbacks[1]();assert(#sounds==1)
    mouseY=300;callbacks[1]();assert(#sounds==2)
    mouseY=0
    UIUtils.isScreenPosInRectTransform=function(_,rect)return rect==s.wheelArrows[1].transform end
    callbacks[1]();assert(#sounds==3 and sounds[3]=='Au_UI_Hover_GeneralAbility')
    for i=1,10 do callbacks[1]() end;assert(#sounds==3)
    UIUtils.isScreenPosInRectTransform=function()return false end
    callbacks[1]();assert(#sounds==3)
   """)
 def test_watchdog_and_destroy_restore_native_ownership(self):
  self.lua.execute("""
   local w,cell=makeWheel();callbacks[1]();testWheel.wheelArrows[2].onClick.fn()
   assert(testWheel.pageTwo and not binding[42])
   CS.UnityEngine.Time.unscaledTime=4;callbacks[1]()
   assert(not testWheel.wheel and binding[42] and w.m_abilityCells:Get(1).button.enabled)
   testWheel.keepAlive();callbacks[1]();assert(testWheel.wheel)
   local instance=testWheel;instance.destroy();instance.destroy()
   assert(not _G.testWheel and not callbacks[1] and binding[42])
  """)
 def test_duplicate_slots_rejected(self):
  self.lua.execute("""
   local ok=pcall(RenoDXEndfieldWheel.Create,{id='bad',pages={{id='native',native=true},{id='custom',entries={
    {slot=1,icon=function()end,action=function()end},{slot=1,icon=function()end,action=function()end},
   }}}})
   assert(not ok and not _G.bad)
  """)

 def test_restore_failure_releases_hooks_and_retries_saved_widgets(self):
  self.lua.execute("""
   local w=makeWheel();local class=HL.GetType(w);local original=class._InitSelectorCells
   callbacks[1]();local s=testWheel;s.selectWheelPage(2)
   local cell=w.m_abilityCells:Get(1);local play=cell.animationWrapper.PlayWithTween
   cell.animationWrapper.PlayWithTween=function()error('temporary animation failure')end
   assert(not pcall(s.restoreWheel))
   assert(class._InitSelectorCells==original and s.wheelCells)
   cell.animationWrapper.PlayWithTween=play
   s.restoreWheel()
   assert(not s.wheelRoot and not s.wheelCells and not w.pcSuspended)
   assert(cell.button.enabled and cell.ability.view.icon.sprite=='original')
  """)

 def test_destroyed_borrowed_node_does_not_abort_restoration(self):
  self.lua.execute("""
   local w=makeWheel();callbacks[1]();local s=testWheel;s.selectWheelPage(2)
   local node=s.wheelIcons[1].nodes[1].object
   node.destroyed=true;node.SetActive=function()error('destroyed widget')end
   s.restoreWheel()
   assert(not s.wheelRoot and not s.pageTwo and not w.pcSuspended)
  """)

 def test_page_icon_error_restores_native_wheel_immediately(self):
  self.lua.execute("""
   local w,cell=makeWheel();callbacks[1]();local s=testWheel
   s.wheelPages[2].entries[1].icon=function()error('portrait unavailable')end
   s.navigateWheel(1)
   assert(s.error:find('portrait unavailable',1,true))
   assert(not s.wheelRoot and not s.pageTwo and not s.pendingWheelAction)
   assert(w.m_abilityCells:Get(1).button.enabled and not w.pcSuspended)
   assert(w.m_abilityCells:Get(1).ability.view.icon.sprite=='original')
  """)

 def test_native_refreshes_are_deferred_and_rebuilt_from_latest_data(self):
  self.lua.execute("""
   local w=makeWheel(3);local s=testWheel;callbacks[1]();s.selectWheelPage(2)
   local used=w.m_abilityCells:Get(1);local empty=w.m_abilityCells:Get(3)
   w.nativeSprites={[1]='new-native-tool',[3]='new-unlocked-tool'}
   w:_UpdateSelectorCellInfo(used,1);w:_UpdateSelectorCellInfo(empty,3)
   w:_InitSelectorCells();w:_InitDecoCells();w:_UpdateTempAbilityState(true);w:_TempAbilityAnim(true)
   w:_RefreshMidHoverInfo(99)
   assert(used.ability.view.icon.sprite=='example' and not empty.ability.view.gameObject.activeSelf)
   assert(not w.selectorRefreshes and not w.tempAnimationShown and not used.button.enabled)
   s.selectWheelPage(1)
   assert(used.ability.view.icon.sprite=='new-native-tool' and empty.ability.view.icon.sprite=='new-unlocked-tool')
   assert(empty.ability.view.gameObject.activeSelf and empty.button.enabled and w.tempAnimationShown)
  """)

 def test_water_badges_stay_on_native_page_while_hud_remains_live(self):
  self.lua.execute("""
   local w=makeWheel(3);local s=testWheel;callbacks[1]()
   w.nearWater=true;w:_RefreshGasAndWaterTipShownState()
   s.selectWheelPage(2)
   for i=1,3 do assert(not w.m_abilityCells:Get(i).waterFillingNode.gameObject.activeSelf) end
   for _,near in ipairs({false,true,false,true}) do
    w.nearWater=near;w:_RefreshGasAndWaterTipShownState()
    assert(w.hudWaterTip==near)
    for i=1,3 do assert(not w.m_abilityCells:Get(i).waterFillingNode.gameObject.activeSelf) end
   end
   s.selectWheelPage(1)
   assert(w.m_abilityCells:Get(3).waterFillingNode.gameObject.activeSelf)
   w.nearWater=false;w:_RefreshGasAndWaterTipShownState()
   assert(not w.m_abilityCells:Get(3).waterFillingNode.gameObject.activeSelf)
  """)

 def test_special_slot_tint_and_loop_are_cleared_then_restored(self):
  self.lua.execute("""
   local w=makeWheel();local s=testWheel;callbacks[1]();local c=w.m_abilityCells:Get(1)
   w.m_tempSelectCell=c;w.nativeTint='gold';w.nativeSprites={[1]='special-tool'}
   local foreground={r=1,g=1,b=1,a=1};local shadow={r=0,g=0,b=0,a=.6}
   c.ability.view.icon.color=foreground;c.shadowAbility.view.icon.color=shadow
   w:_UpdateSelectorCellInfo(c,1);s.selectWheelPage(2)
   assert(c.ability.view.normalNodeCanvasGroup.color=='white' and c.shadowAbility.view.normalNodeCanvasGroup.color=='white')
   assert(c.ability.view.icon.color==foreground and c.shadowAbility.view.icon.color==shadow)
   assert(c.rotateNodeAnimationWrapper.cleared and c.rotateNodeAnimationWrapper.clip=='generalability_temp_out')
   assert(c.rotateNodeAnimationWrapper.percent==1)
   w:_UpdateSelectorCellInfo(c,1);assert(c.ability.view.normalNodeCanvasGroup.color=='white')
   s.selectWheelPage(1);assert(c.ability.view.normalNodeCanvasGroup.color=='gold' and w.tempAnimationShown)
   assert(c.ability.view.icon.color==foreground and c.shadowAbility.view.icon.color==shadow)
  """)

 def test_hooks_are_scoped_and_restored_on_destroy(self):
  self.lua.execute("""
   local w=makeWheel();local s=testWheel;callbacks[1]();local class=HL.GetType(w)
   local original=class._UpdateSelectorCellInfo;s.selectWheelPage(2)
   assert(class._UpdateSelectorCellInfo~=original)
   local other=setmetatable({nativeSprites={[1]='other-tool'}},{__index=class})
   local cell={ability={view={icon={},gameObject={SetActive=function()end},normalNodeCanvasGroup={}}},
    shadowAbility={view={icon={},gameObject={SetActive=function()end},normalNodeCanvasGroup={}}},button={}}
   other:_UpdateSelectorCellInfo(cell,1);assert(cell.ability.view.icon.sprite=='other-tool')
   s.destroy();assert(class._UpdateSelectorCellInfo==original)
  """)

 def test_partial_hook_install_failure_rolls_back(self):
  self.lua.execute("""
   local w=makeWheel();local s=testWheel;callbacks[1]();local class=HL.GetType(w)
   local original=class._InitSelectorCells;rejectHook='_UpdateSelectorCellInfo'
   s.navigateWheel(1)
   assert(s.error and not s.wheelRoot and not s.pageTwo and class._InitSelectorCells==original)
   assert(not w.pcSuspended)
  """)

if __name__=='__main__':unittest.main()
