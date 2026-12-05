"""Exercise native HUD ownership and lifecycle with the embedded Lua renderer."""
from pathlib import Path
import sys
import unittest
from lupa import LuaRuntime

SOURCE = (Path(__file__).parents[2] / 'tracker/tracker_hud_script.hpp').read_text().split('R"lua(', 1)[1].split(')lua"', 1)[0]
CLEANUP = (Path(__file__).parents[2] / 'tracker/tracker_script.hpp').read_text().split('R"cleanup(', 1)[1].split(')cleanup"', 1)[0]
STOP = 'local ok,err=pcall(function()\n(function()\n' + CLEANUP + (Path(__file__).parents[2] / 'tracker/tracker_hud_script.hpp').read_text().split('R"stop(', 1)[1].split(')stop"', 1)[0]
FIXTURE = '''
objects={};callbacks={};nextTick=0
typeof=function(v) return v end
IsNull=function(v) return v==nil or v.destroyed end
local function vector(x,y,z) return {x=x,y=y,z=z} end
local function object(name)
 local o={name=name,layer=5,activeInHierarchy=true,components={}}
 local r={gameObject=o,rect={height=1080,width=1920,yMax=540}}
 function r:SetParent(p) self.parent=p end
 o.transform=r
 function o:AddComponent(t)
   local c
   if t=='Rect' then c=r else c={rectTransform=r,gameObject=self,preferredHeight=600} end
   if t=='Text' and name=='Text3' then
     c.preferredHeight=nil
     setmetatable(c,{__index=function(self,key)
       if key=='preferredHeight' then
         return (select(2,(self.text or ''):gsub('\\n',''))+1)*22-((self.text or ''):find('<size=13>',1,true) and 5 or 0)
       end
     end})
   end
   if t=='CanvasGroup' then c.alpha=1;c.interactable=true;c.blocksRaycasts=true end
   self.components[t]=c
   return c
 end
 function o:GetComponent(t) return self.components[t] end
 function r:GetComponent(t) return o:GetComponent(t) end
 function o:SetActive(v) self.activeInHierarchy=v end
 table.insert(objects,o)
 return o
end
CS={UnityEngine={GameObject=object,RectTransform='Rect',CanvasGroup='CanvasGroup',Vector2=vector,Vector2Int=vector,Vector3=vector,
 Color=function(r,g,b,a) return {r=r,g=g,b=b,a=a} end,
 UI={Image='Image',RawImage='RawImage',RectMask2D='Mask'},Time={unscaledTime=0},Object={Destroy=function(o) o.destroyed=true end}},
 TMPro={TextMeshProUGUI='Text',TextOverflowModes={Truncate=0}}}
CS.UnityEngine.TextureFormat={RGBA32=1}
CS.UnityEngine.TextureWrapMode={Clamp=1}
CS.UnityEngine.FilterMode={Bilinear=1}
CS.UnityEngine.Texture2D=function(w,h,format,mips)
 local t={pixels={}}
 function t:SetPixel(x,y,c) self.pixels[y*w+x]=c end
 function t:Apply(_,_) self.applied=true end
 return t
end
LuaUpdate={Add=function(_,kind,fn) assert(kind=='Tick');nextTick=nextTick+1;callbacks[nextTick]=fn;return nextTick end,
 Remove=function(_,id) callbacks[id]=nil end}
local root=object('GameHUD');root:AddComponent('Rect')
font={name='game-font'};material={name='game-material'}
PanelId={MainHud=1,UIDPanel=2,LevelCamera=3}
UIManager={m_openedPanels={[1]={view={panelCanvas={transform=root.transform}}},
 [2]={view={text={font=font,fontSharedMaterial=material}}}}}
DeviceInfo={usingKeyboard=true};InputManager={mousePosition={x=0,y=0},cursorVisible=true}
mouseDown=false;hitLink=-1
InputManager.GetMouseButton=function() return mouseDown end
CS.TMPro.TMP_TextUtilities={FindIntersectingLink=function() return hitLink end}
hover=false;hoverBody=true;zoomCalls=0
UIUtils={isScreenPosInRectTransform=function(_,r) return hover and (r==__RenoDXTrackerHud.rect or hoverBody) end}
local listeners={}
touch={onZoom={AddListener=function(_,f) listeners[f]=true end,RemoveListener=function(_,f) listeners[f]=nil end}}
function zoom(delta) for f in pairs(listeners) do f(delta) end end
originalZoom=function(_) zoomCalls=zoomCalls+1 end
camera={m_onZoom=originalZoom,view={panelCanvas={gameObject=root}}}
UIManager.m_openedPanels[3]=camera;UIManager.commonTouchPanel=touch
touch.onZoom:AddListener(originalZoom)
spec={show=true,scale=1,opacity=.85,rows=2,timers='54494d455253',totals='544f54414c53',body='424f4459'}
'''

class HudTests(unittest.TestCase):
    def setUp(self):
        self.lua=LuaRuntime(unpack_returned_tuples=True)
        self.lua.execute(FIXTURE)

    def test_incremental_heartbeat_preserves_observations_actions_and_recreation(self):
        transport=(Path(__file__).parents[2]/'tracker/tracker_hud_transport.hpp').read_text()
        begin=transport.split('R"begin(',1)[1].split(')begin"',1)[0]
        end=transport.split('R"finish(',1)[1].split(')finish"',1)[0]
        self.lua.execute("spec.activities={{key='test',name='54657374',due=true,done=false}}")
        self.render()
        self.lua.execute("_G.__RenoDXTrackerSpec=spec;_G.__RenoDXTrackerRenderV2=function(spec)\n"+SOURCE+"\nend")
        self.lua.execute("savedItem=__RenoDXTrackerHud.activityState.test;savedActivities=spec.activities;CS.UnityEngine.Time.unscaledTime=2;__RenoDXTrackerHud.action='clicked'")
        self.assertEqual(self.lua.execute(begin+end),(True,'','clicked'))
        self.lua.execute("assert(__RenoDXTrackerHud.updated==2 and __RenoDXTrackerHud.activityState.test==savedItem)")
        self.assertEqual(self.lua.execute(begin+"spec.timers='4e4557'\n"+end)[:2],(True,''))
        self.lua.execute("assert(__RenoDXTrackerHud.labels[2].text=='NEW' and __RenoDXTrackerSpec.activities==savedActivities)")
        self.lua.execute("savedSpec=__RenoDXTrackerSpec;__RenoDXTrackerSpec=nil")
        self.assertFalse(self.lua.execute(begin+end))
        self.lua.execute("__RenoDXTrackerSpec={};__RenoDXTrackerHud.root.destroyed=true")
        self.assertEqual(self.lua.execute(begin+"for k,v in pairs(savedSpec) do spec[k]=v end\n"+end)[:2],(True,''))
        self.lua.execute("assert(__RenoDXTrackerHud.labels[2].text=='NEW' and not __RenoDXTrackerHud.root.destroyed)")

    def test_failed_patch_does_not_acknowledge_partial_state(self):
        transport=(Path(__file__).parents[2]/'tracker/tracker_hud_transport.hpp').read_text()
        begin=transport.split('R"begin(',1)[1].split(')begin"',1)[0]
        end=transport.split('R"finish(',1)[1].split(')finish"',1)[0]
        self.lua.execute("__RenoDXTrackerSpec={body='old'};__RenoDXTrackerRenderV2=function() return true,'injected failure' end")
        self.assertEqual(self.lua.execute(begin+"spec.body='new'\n"+end)[:2],(True,'injected failure'))
        self.assertEqual(self.lua.eval('__RenoDXTrackerSpec.body'),'old')

    def test_link_feedback_reuses_formatted_text_until_interaction_changes(self):
        self.render()
        self.lua.execute("""local s=__RenoDXTrackerHud
          s.linkText[4]='<link="open:daily">Daily</link>';s.hoverLabel=4;s.hoverLink='open:daily'
          s.refreshLinkFeedback();cached=s.feedback[4]
          for i=1,240 do s.refreshLinkFeedback() end
          assert(s.feedback[4]==cached)
          s.mouseDown=true;s.pressedLink='open:daily';s.refreshLinkFeedback()
          assert(s.feedback[4]~=cached and s.labels[4].text:find('#FFFFFF',1,true))
          cached=s.feedback[4];s.linkText[4]='<link="open:daily">Updated</link>';s.refreshLinkFeedback()
          assert(s.feedback[4]~=cached and s.labels[4].text:find('Updated',1,true))""")

    def test_byte_codec_reuse_and_mixed_case_hex(self):
        self.render()
        self.lua.execute("""savedCodec=__RenoDXTrackerTextCodec
          for i=0,255 do
            local hex=string.format('%02x',i)
            assert(savedCodec.decode[hex]==string.char(i))
            assert(savedCodec.decode[hex:upper()]==string.char(i))
            assert(savedCodec.decode[hex:sub(1,1):upper()..hex:sub(2)]==string.char(i))
            assert(savedCodec.encode[string.char(i)]==hex)
          end
          spec.body='e4B8ade69687'""")
        self.render()
        self.lua.execute('assert(savedCodec==__RenoDXTrackerTextCodec)')
        self.assertIn('中文',self.lua.eval('__RenoDXTrackerHud.labels[4].text'))

    def test_hud_visibility_checks_are_shared_within_one_frame(self):
        self.lua.execute('CS.UnityEngine.Time.frameCount=1')
        self.render()
        self.lua.execute("""local s=__RenoDXTrackerHud
          local calls=0;local check=UIUtils.isScreenPosInRectTransform
          UIUtils.isScreenPosInRectTransform=function(...)calls=calls+1;return check(...)end
          CS.UnityEngine.Time.frameCount=2;s.syncVisibility();local once=calls
          for i=1,100 do s.syncVisibility() end
          assert(calls==once)
          CS.UnityEngine.Time.frameCount=3;s.syncVisibility();assert(calls>once)""")

    def test_bounds_and_text_measurement_cache_invalidates_on_live_changes(self):
        self.lua.execute("""boundsReads=0
          local node=CS.UnityEngine.GameObject('Buttons');node:AddComponent('Rect');node.transform.position={x=0,y=0}
          UIManager.m_openedPanels[1].view.topRightBtns=node
          CS.UnityEngine.RectTransformUtility={CalculateRelativeRectTransformBounds=function()
            boundsReads=boundsReads+1;return {min={y=300},max={y=350}} end}""")
        self.render()
        self.lua.execute("""heightReads=0;local label=__RenoDXTrackerHud.labels[3];local index=getmetatable(label).__index
          getmetatable(label).__index=function(self,key) if key=='preferredHeight' then heightReads=heightReads+1 end;return index(self,key) end""")
        self.render()
        self.lua.execute('assert(boundsReads==1 and heightReads==0)')
        self.lua.execute("UIManager.m_openedPanels[1].view.topRightBtns.transform.position.y=10;spec.totals='4e4557'")
        self.render()
        self.lua.execute('assert(boundsReads==2 and heightReads==1);CS.UnityEngine.Time.unscaledTime=1.1')
        self.render()
        self.lua.execute('assert(boundsReads==2 and heightReads==1)')

    def render(self):
        self.assertEqual(self.lua.execute(SOURCE), (True, ''))

    def test_compatibility_lock_removes_hud_collectors_and_pending_navigation(self):
        self.lua.execute('__RenoDXTrackerRenderV2=function(spec)\n' + SOURCE + '\nend')
        self.render()
        self.lua.execute('''
          previousHud=__RenoDXTrackerHud
          removed={}
          local manager={Unregister=function(_,key)removed[key]=true end}
          __renodxTrackerDepots={manager=manager,key='depots'}
          __renodxTrackerTrial={manager=manager,key='trial',clearKey='clear'}
          __renodxTrackerSamplerV1={thread=coroutine.create(function()end)}
          __RenoDXTrackerMissionNavigation={pending={open=function()error('Must not navigate')end}}
        ''')
        self.assertEqual(self.lua.execute(STOP), (True, None))
        self.lua.execute('''
          assert(removed.depots and removed.trial and removed.clear)
          assert(__renodxTrackerSamplerV1==nil and __RenoDXTrackerHud==nil)
          assert(previousHud.root.destroyed and callbacks[previousHud.tick]==nil)
          assert(__RenoDXTrackerMissionNavigation.pending==nil)
        ''')
        self.assertEqual(self.lua.execute(STOP), (True, None))
        self.render()
        self.lua.execute('assert(__RenoDXTrackerHud~=previousHud)')

    def test_daily_pause_waits_for_completion_effect(self):
        self.lua.execute("spec.effects=true;spec.revealProgress=true;spec.activities={{key='a',name='41',due=true,done=false}}")
        self.render()
        self.lua.execute('spec.activities[1].done=true;spec.pauseAfterDone=true')
        self.render()
        self.lua.execute('assert(__RenoDXTrackerHud.event)')
        for i in range(1,26):
            self.lua.execute(f'CS.UnityEngine.Time.unscaledTime={i/10}')
            self.render()
        result=None
        for i in range(26,40):
            self.lua.execute(f'CS.UnityEngine.Time.unscaledTime={i/10}')
            result=self.lua.execute(SOURCE)
        self.assertEqual(result,(True,'','~sleep'))

    def test_compact_mode_removes_pending_but_keeps_skip_and_timers(self):
        body='<size=15>Farm</size>\n<size=12>Daily Pending</size>\n<size=12>Daily Pending  <link="skip">[Skip today]</link></size>\nHarvest 2h\n'
        self.lua.globals().spec.body=body.encode().hex()
        self.lua.execute('spec.compact=true')
        self.render()
        self.lua.execute("assert(not __RenoDXTrackerHud.labels[4].text:find('Daily Pending'));assert(__RenoDXTrackerHud.labels[4].text:find('Skip today'));assert(__RenoDXTrackerHud.labels[4].text:find('Harvest 2h'));assert(__RenoDXTrackerHud.labels[4].text:find('line%-height=18'))")
        self.lua.execute('spec.compact=false')
        self.render()
        self.lua.execute("assert(__RenoDXTrackerHud.labels[4].text:find('Daily Pending'))")

    def test_reward_header_reserves_three_lines(self):
        self.lua.globals().spec.totals='DAILY 2 / 15  WEEKLY 5 / 5\nPROTOCOL PASS 51 / 60\n<size=13>0 Rewards Claimable</size>'.encode().hex()
        self.render()
        self.lua.execute('assert(__RenoDXTrackerHud.headerExtra==24);assert(__RenoDXTrackerHud.labels[3].rectTransform.sizeDelta.y==63);assert(__RenoDXTrackerHud.viewport.anchoredPosition.y==-190)')

    def test_completion_holds_in_place_then_clears_with_last_daily_autohide(self):
        self.lua.execute("spec.effects=true;spec.autoHide=true;spec.revealProgress=true;spec.idle=1;spec.activities={{key='farm',name='4661726d',link='open:farms:61',due=true,done=false}}")
        self.render()
        self.lua.execute('''
        local s=__RenoDXTrackerHud
        assert(not s.event and #s.events==0)
        s.labels[4].textInfo={linkCount=1,linkInfo={[0]={GetLinkID=function()return 'open:farms:61'end,linkTextfirstCharacterIndex=0}},characterInfo={[0]={topLeft={y=-100}}}}
        spec.activities[1].done=true;spec.dailiesDone=true
        ''')
        self.render()
        self.lua.execute("assert(__RenoDXTrackerHud.event.done);assert(__RenoDXTrackerHud.event.origin);assert(__RenoDXTrackerHud.eventLabel.text:find('DAILY COMPLETE'))")
        for i in range(1,26):
            self.lua.execute(f'CS.UnityEngine.Time.unscaledTime={i/10}')
            self.render()
        self.lua.execute('assert(__RenoDXTrackerHud.event and __RenoDXTrackerHud.visibility.alpha==1 and __RenoDXTrackerHud.viewport.anchoredPosition.y==-166-__RenoDXTrackerHud.headerExtra)')
        for i in range(26,39):
            self.lua.execute(f'CS.UnityEngine.Time.unscaledTime={i/10}')
            self.render()
        self.lua.execute('assert(not __RenoDXTrackerHud.event and #__RenoDXTrackerHud.events==0 and __RenoDXTrackerHud.eventAlpha.alpha==0 and __RenoDXTrackerHud.visibility.alpha==0)')

    def test_added_effect_waits_for_native_screen_and_resets_with_account(self):
        self.lua.execute("spec.effects=true;spec.account='a';spec.activities={{key='farm',name='4661726d',link='open:farms:61',due=false,done=false}}")
        self.render()
        self.lua.execute('gameplay=false;UIUtils.IsPhaseLevelOnTop=function()return gameplay end;spec.activities[1].due=true')
        self.render()
        self.lua.execute('assert(not __RenoDXTrackerHud.event and #__RenoDXTrackerHud.events==1);gameplay=true')
        self.render()
        self.lua.execute("assert(__RenoDXTrackerHud.event and not __RenoDXTrackerHud.event.done);assert(__RenoDXTrackerHud.eventLabel.text:find('ADDED TO DAILIES'));spec.account='b'")
        self.render()
        self.lua.execute('assert(not __RenoDXTrackerHud.event and #__RenoDXTrackerHud.events==0)')

    def test_effects_do_not_reveal_when_progress_reveal_is_disabled(self):
        self.lua.execute("spec.effects=true;spec.autoHide=true;spec.idle=1;spec.activities={{key='farm',name='4661726d',link='open:farms:61',due=true,done=false}}")
        self.render()
        self.lua.execute('CS.UnityEngine.Time.unscaledTime=2')
        self.render()
        self.lua.execute('spec.activities[1].done=true')
        self.render()
        self.lua.execute('assert(__RenoDXTrackerHud.visibility.alpha==0 and not __RenoDXTrackerHud.event and #__RenoDXTrackerHud.events==1);spec.effects=false')
        self.render()
        self.lua.execute('assert(#__RenoDXTrackerHud.events==0)')

    def test_effect_queue_does_not_overlap_and_pauses_behind_native_ui(self):
        self.lua.execute("spec.effects=true;spec.activities={{key='a',name='41',link='open:daily:61',due=true,done=false},{key='b',name='42',link='open:daily:62',due=false,done=false}}")
        self.render()
        self.lua.execute('spec.activities[1].done=true;spec.activities[2].due=true')
        self.render()
        self.lua.execute("assert(__RenoDXTrackerHud.event.name=='A' and #__RenoDXTrackerHud.events==1);gameplay=false;UIUtils.IsPhaseLevelOnTop=function()return gameplay end;CS.UnityEngine.Time.unscaledTime=1")
        self.render()
        self.lua.execute('assert(__RenoDXTrackerHud.event.elapsed==0 and __RenoDXTrackerHud.eventAlpha.alpha==0);gameplay=true')
        for i in range(1,36):
            self.lua.execute(f'CS.UnityEngine.Time.unscaledTime={1+i/10}')
            self.render()
        self.lua.execute("assert(__RenoDXTrackerHud.event.name=='B' and #__RenoDXTrackerHud.events==0)")

    def test_completion_survives_loading_timeout(self):
        self.lua.execute("spec.effects=true;spec.account='a';spec.reset=1;spec.activities={{key='a',name='41',due=true,done=false}}")
        self.render()
        self.lua.execute('CS.UnityEngine.Time.unscaledTime=4;callbacks[1]();assert(__RenoDXTrackerHud==nil);spec.activities[1].done=true')
        self.render()
        self.lua.execute('assert(__RenoDXTrackerHud.event and __RenoDXTrackerHud.event.done and __RenoDXTrackerHud.event.elapsed==0)')

    def test_active_effect_survives_suspended_hud_and_restarts_visible(self):
        self.lua.execute("spec.effects=true;spec.account='a';spec.reset=1;spec.activities={{key='a',name='41',due=true,done=false}}")
        self.render()
        self.lua.execute('spec.activities[1].done=true')
        self.render()
        self.lua.execute('spec.show=false;spec.preserveEffects=true')
        self.render()
        self.lua.execute('assert(__RenoDXTrackerHud==nil);CS.UnityEngine.Time.unscaledTime=20;spec.show=true')
        self.render()
        self.lua.execute('assert(__RenoDXTrackerHud.event.done and __RenoDXTrackerHud.event.elapsed==0)')
        self.lua.execute('spec.show=false;spec.preserveEffects=false')
        self.render()
        self.lua.execute('assert(__RenoDXTrackerEffects==nil)')

    def test_effect_time_does_not_advance_while_panel_is_transparent(self):
        self.lua.execute("spec.effects=true;spec.activities={{key='a',name='41',due=true,done=false}}")
        self.render()
        self.lua.execute('spec.activities[1].done=true')
        self.render()
        self.lua.execute('local s=__RenoDXTrackerHud;s.visibility.alpha=0;CS.UnityEngine.Time.unscaledTime=1;s.animateEvents(1,1);assert(s.event.elapsed==0);s.visibility.alpha=1;s.animateEvents(10,1);assert(s.event.elapsed==0);s.animateEvents(10.1,1);assert(s.event.elapsed>0)')

    def test_completion_uses_heading_when_objective_has_no_visible_link(self):
        self.lua.execute("spec.effects=true;spec.activities={{key='a',name='41',link='open:daily:61',section='open:daily:',due=true,done=false}}")
        self.render()
        self.lua.execute("local s=__RenoDXTrackerHud;s.labels[4].textInfo={linkCount=1,linkInfo={[0]={GetLinkID=function()return 'open:daily:' end,linkTextfirstCharacterIndex=0}},characterInfo={[0]={topLeft={y=0}}}};spec.activities[1].done=true")
        self.render()
        self.lua.execute('local s=__RenoDXTrackerHud;assert(s.event.origin==s.viewport.anchoredPosition.y-18-24);assert(s.eventRect.anchoredPosition.y==s.event.origin)')

    def test_completion_without_visible_origin_does_not_invent_bottom_position(self):
        self.lua.execute("spec.effects=true;spec.activities={{key='a',name='41',link='open:daily:61',due=true,done=false}}")
        self.render()
        self.lua.execute('spec.activities[1].done=true')
        self.render()
        self.lua.execute('local s=__RenoDXTrackerHud;assert(s.event.origin==nil and s.eventRect.anchoredPosition.y==-166-s.headerExtra-18-24)')

    def test_grouped_harvest_preserves_crop_name_and_visible_origin(self):
        self.lua.execute("spec.effects=true;spec.activities={{key='a',name='52696365',link='open:growth:61',section='open:growth:',merge=true,due=true,done=false},{key='b',name='52696365',link='open:growth:61',section='open:growth:',merge=true,due=true,done=false}}")
        self.render()
        self.lua.execute("local s=__RenoDXTrackerHud;s.labels[4].textInfo={linkCount=1,linkInfo={[0]={GetLinkID=function()return 'open:growth:61' end,linkTextfirstCharacterIndex=0}},characterInfo={[0]={topLeft={y=-70}}}};for _,item in ipairs(spec.activities) do item.done=true;item.name='456d707479';item.link='open:growth:62' end")
        self.render()
        self.lua.execute("local s=__RenoDXTrackerHud;assert(s.event.name=='Rice' and s.event.count==2 and #s.events==0 and s.event.origin);assert(s.eventLabel.text:find('Rice x2'));spec.show=false;spec.preserveEffects=true")
        self.render()
        self.lua.execute('spec.show=true')
        self.render()
        self.lua.execute("assert(__RenoDXTrackerHud.eventLabel.text:find('Rice x2'))")

    def test_different_crop_groups_remain_separate(self):
        self.lua.execute("spec.effects=true;spec.activities={{key='a',name='41',link='open:growth:61',merge=true,due=true,done=false},{key='b',name='42',link='open:growth:62',merge=true,due=true,done=false}}")
        self.render()
        self.lua.execute('for _,item in ipairs(spec.activities) do item.done=true end')
        self.render()
        self.lua.execute("local s=__RenoDXTrackerHud;assert(s.event.name=='A' and s.event.count==1 and #s.events==1 and s.events[1].name=='B')")

    def test_completion_keeps_row_and_viewport_in_place(self):
        self.lua.execute("spec.effects=true;spec.activities={{key='a',name='41',link='open:daily:61',due=true,done=false}}")
        self.render()
        self.lua.execute("local s=__RenoDXTrackerHud;oldBody=s.body;oldY=s.viewport.anchoredPosition.y;oldHeight=s.viewport.sizeDelta.y;s.labels[4].textInfo={linkCount=1,linkInfo={[0]={GetLinkID=function()return 'open:daily:61' end,linkTextfirstCharacterIndex=0}},characterInfo={[0]={topLeft={y=-60}}}};spec.activities[1].done=true;spec.body='4e4557'")
        self.render()
        for i in range(1,26):
            self.lua.execute(f'CS.UnityEngine.Time.unscaledTime={i/10}')
            self.render()
            self.lua.execute('local s=__RenoDXTrackerHud;assert(s.body==oldBody and s.viewport.anchoredPosition.y==oldY and s.viewport.sizeDelta.y==oldHeight and s.eventRect.anchoredPosition.y==s.event.origin)')
        for i in range(26,40):
            self.lua.execute(f'CS.UnityEngine.Time.unscaledTime={i/10}')
            self.render()
        self.lua.execute('assert(__RenoDXTrackerHud.body==spec.body)')

    def test_changed_category_temporarily_moves_first_then_restores_order(self):
        body='<color=#FFF000><link="open:daily:">Daily</link></color>\nDaily row\n<color=#FFF000><link="open:depots:">Depots</link></color>\nDepot row\n'
        self.lua.globals().spec.body=body.encode().hex()
        self.lua.execute("spec.effects=true;spec.activities={{key='a',name='41',link='open:depots:61',section='open:depots:',due=true,done=false}}")
        self.render()
        self.lua.execute('spec.activities[1].done=true')
        self.render()
        self.lua.execute("local s=__RenoDXTrackerHud;assert(s.labels[4].text:find('Depots')<s.labels[4].text:find('Daily'));assert(s.offset==0 and s.focusedSection=='open:depots:');assert(s.eventRect.anchoredPosition.y==s.viewport.anchoredPosition.y-18-24)")
        for i in range(1,40):
            self.lua.execute(f'CS.UnityEngine.Time.unscaledTime={i/10}')
            self.render()
        self.lua.execute("local s=__RenoDXTrackerHud;assert(not s.event and s.focusedSection==nil);assert(s.labels[4].text:find('Daily')<s.labels[4].text:find('Depots'))")

    def test_keep_updated_category_first_can_be_disabled(self):
        body='<color=#FFF000><link="open:daily:">Daily</link></color>\nDaily row\n<color=#FFF000><link="open:depots:">Depots</link></color>\nDepot row\n'
        self.lua.globals().spec.body=body.encode().hex()
        self.lua.execute("spec.effects=true;spec.keepUpdated=true;spec.activities={{key='a',name='41',section='open:depots:',link='open:depots:61',due=true,done=false}}")
        self.render()
        self.lua.execute('spec.activities[1].done=true')
        self.render()
        for i in range(1,40):
            self.lua.execute(f'CS.UnityEngine.Time.unscaledTime={i/10}')
            self.render()
        self.lua.execute("local s=__RenoDXTrackerHud;assert(not s.event);assert(s.labels[4].text:find('Depots')<s.labels[4].text:find('Daily'));spec.keepUpdated=false")
        self.render()
        self.lua.execute("local s=__RenoDXTrackerHud;assert(s.labels[4].text:find('Daily')<s.labels[4].text:find('Depots'))")

    def test_delivery_notification_animates_even_when_counters_and_done_are_unchanged(self):
        self.lua.execute("spec.effects=true;spec.activities={{key='jobs',name='4465706f74204a6f6273',revision='same',deliveries=0,due=true,done=true}}")
        self.render()
        self.lua.execute('spec.activities[1].deliveries=1')
        self.render()
        self.lua.execute("local s=__RenoDXTrackerHud;assert(s.event.delivery);assert(s.eventLabel.text:find('DELIVERY COMPLETE'))")
        self.render()
        self.lua.execute('assert(#__RenoDXTrackerHud.events==0)')

    def test_daily_delivery_effect_describes_the_action_and_count(self):
        for stage, count, deliveries, expected in [(1,0,0,'Delivery Accepted'),(2,0,0,'Package Picked Up'),(0,1,1,'Delivery Completed'),(3,0,0,'Delivery Expired')]:
            with self.subTest(action=expected):
                self.setUp()
                self.lua.execute("spec.effects=true;spec.activities={{key='jobs',name='4461696c792044656c69766572696573',revision='initial',deliveries=0,deliveryStage=0,deliveredCount=0,deliveryGoal=3,due=true,done=false}}")
                self.render()
                self.lua.execute(f"local a=spec.activities[1];a.revision='updated';a.deliveryStage={stage};a.deliveredCount={count};a.deliveries={deliveries}")
                self.render()
                self.lua.execute(f"assert(__RenoDXTrackerHud.event.name=='{expected} - {count} / 3')")

    def test_abandon_is_named_even_without_counter_change_or_when_last_attempt_used(self):
        for done in (False,True):
            self.setUp()
            self.lua.execute("spec.effects=true;spec.activities={{key='trial',kind='swordmancy',name='547269616c',revision='0',amount=0,goal=2,state=0,step=0,secondary=0,abandons=0,due=true,done=false}}")
            self.render()
            self.lua.execute("local a=spec.activities[1];a.abandons=1;a.done="+str(done).lower())
            self.render()
            self.lua.execute("local e=__RenoDXTrackerHud.event;assert(e.name=='Trial Abandoned' and e.heading=='TRIAL ABANDONED');assert(not __RenoDXTrackerHud.eventLabel.text:find('PROGRESS UPDATED'))")
            self.render()
            self.lua.execute('assert(#__RenoDXTrackerHud.events==0)')

    def test_activity_effects_describe_observed_changes(self):
        cases=[('growth',5,6,0,0,'Growing Cancelled'),('growth',4,6,0,0,'Growth Chamber Harvested'),
               ('farms',4,6,0,2,'Crop Harvested'),('farms',6,5,2,0,'Soil Cultivated'),
               ('farms',6,5,0,0,'Crop Planted'),('reception',0,5,0,0,'Clue Exchange Started'),
               ('archery',0,0,0,0,'Daily Training: 1 / 3 Stars'),('battlepass',0,0,0,0,'Mission Progress: 1 / 3'),
               ('settlements',0,0,0,0,'Test'),('shops',0,0,0,0,'Trade Allowance: 1 / 3')]
        for kind,before,after,oldstep,step,expected in cases:
            with self.subTest(kind=kind,action=expected):
                self.setUp()
                self.lua.execute(f"spec.effects=true;spec.activities={{{{key='a',kind='{kind}',name='54657374',objective='78',revision='old',amount=0,goal=3,state={before},step={oldstep},secondary=0,due=true,done=false}}}}")
                self.render()
                self.lua.execute(f"local a=spec.activities[1];a.revision='new';a.amount=1;a.state={after};a.step={step}")
                self.render()
                self.lua.execute(f"assert(__RenoDXTrackerHud.event.name:find('{expected}',1,true));assert(__RenoDXTrackerHud.event.heading=='ACTIVITY UPDATED')")

    def test_settlement_completion_omits_funds(self):
        self.lua.execute("spec.effects=true;spec.activities={{key='a',kind='settlements',name='54657374',revision='old',amount=2500000,goal=2500000,countText='2.5m / 2.5m',state=0,step=0,secondary=0,due=true,done=false}}")
        self.render()
        self.lua.execute("local a=spec.activities[1];a.amount=38;a.countText='38 / 2.5m';a.done=true")
        self.render()
        self.lua.execute("assert(__RenoDXTrackerHud.event.name=='Test');assert(__RenoDXTrackerHud.event.heading=='DAILY COMPLETE')")

    def test_swordmancy_clear_names_the_result_and_total(self):
        self.lua.execute("spec.effects=true;spec.activities={{key='trial',kind='swordmancy',name='547269616c',revision='0',amount=0,goal=2,state=0,step=0,secondary=0,abandons=0,due=true,done=false}}")
        self.render()
        self.lua.execute("local a=spec.activities[1];a.amount=1;a.revision='1'")
        self.render()
        self.lua.execute("local e=__RenoDXTrackerHud.event;assert(e.name=='Swordmancy Trial Cleared: 1 / 2' and e.heading=='TRIAL CLEARED')")

    def test_muck_completion_uses_current_goal_count(self):
        self.lua.execute("spec.effects=true;spec.activities={{key='muck',name='34202f2035',revision='4',liveName=true,due=true,done=false}}")
        self.render()
        self.lua.execute("spec.activities[1].name='35202f2035';spec.activities[1].done=true")
        self.render()
        self.lua.execute("assert(__RenoDXTrackerHud.eventLabel.text:find('5 / 5'))")

    def test_meaningful_progress_queues_update_without_completion(self):
        self.lua.execute("spec.effects=true;spec.activities={{key='a',name='41',revision='water',due=true,done=false}}")
        self.render()
        self.lua.execute("spec.activities[1].revision='cultivate'")
        self.render()
        self.lua.execute("local s=__RenoDXTrackerHud;assert(s.event.progress and not s.event.done);assert(s.eventLabel.text:find('PROGRESS UPDATED'))")
        self.render()
        self.lua.execute('assert(#__RenoDXTrackerHud.events==0)')

    def test_scroll_meets_category_then_moves_with_effect_in_both_directions(self):
        for distance in (20,200):
            with self.subTest(distance=distance):
                self.setUp()
                body='<color=#FFF000><link="open:daily:">Daily</link></color>\nDaily row\n<color=#FFF000><link="open:depots:">Depots</link></color>\nDepot row\n'
                self.lua.globals().spec.body=body.encode().hex()
                self.lua.execute("spec.effects=true;spec.keepUpdated=true;spec.activities={{key='a',name='41',section='open:depots:',link='open:depots:61',due=true,done=false}}")
                self.render()
                self.lua.execute("local s=__RenoDXTrackerHud;s.offset=100;s.labels[4].textInfo={linkCount=1,linkInfo={[0]={GetLinkID=function()return 'open:depots:'end,linkTextfirstCharacterIndex=0}},characterInfo={[0]={topLeft={y=-"+str(distance)+"}}}};spec.activities[1].done=true")
                self.render()
                self.lua.execute('assert(__RenoDXTrackerHud.offset==100 and __RenoDXTrackerHud.categoryObject.activeInHierarchy)')
                self.lua.execute('CS.UnityEngine.Time.unscaledTime=.1;callbacks[1]()')
                if distance<100:
                    self.lua.execute('local s=__RenoDXTrackerHud;assert(s.offset<100 and s.offset>20 and s.scrollToTop.y>0)')
                else:
                    self.lua.execute('local s=__RenoDXTrackerHud;assert(s.offset==100 and s.scrollToTop.y>-100 and s.scrollToTop.y<0)')
                for i in range(2,6):
                    self.lua.execute(f'CS.UnityEngine.Time.unscaledTime={i/10};callbacks[1]()')
                self.lua.execute('local s=__RenoDXTrackerHud;assert(s.offset>0 and s.scrollToTop.y==0 and s.event.elapsed>0);assert(s.eventRect.anchoredPosition.y==s.viewport.anchoredPosition.y-18-24)')
                for i in range(6,10):
                    self.lua.execute(f'CS.UnityEngine.Time.unscaledTime={i/10};callbacks[1]()')
                self.lua.execute("local s=__RenoDXTrackerHud;assert(s.offset==0 and s.scrollToTop==nil and not s.categoryObject.activeInHierarchy);assert(s.eventAccentImage.color.r==1 and s.eventAccentImage.color.b==0 and s.eventRect.localScale.x==1);assert(s.eventLabel.text:find('/// DAILY COMPLETE'))")

    def test_moving_copy_hides_nested_colors_and_cleans_up_on_cancel(self):
        body='<color=#FFF000><link="open:depots:">Depots</link></color>\n<color=#CDD0D4>Value <color=#FFF000>nested</color> more</color>\n'
        self.lua.globals().spec.body=body.encode().hex()
        self.lua.execute("spec.effects=true;spec.keepUpdated=true;spec.activities={{key='a',name='41',section='open:depots:',link='open:depots:61',due=true,done=false}}")
        self.render()
        self.lua.execute('local s=__RenoDXTrackerHud;s.labels[4].ForceMeshUpdate=function(self) self.renderedText=self.text;meshUpdates=(meshUpdates or 0)+1 end;s.offset=100;spec.activities[1].done=true')
        self.render()
        self.lua.execute('updatesBefore=meshUpdates')
        self.render()
        self.lua.execute('assert(meshUpdates==updatesBefore)')
        self.lua.execute("local s=__RenoDXTrackerHud;assert(s.categoryObject.activeInHierarchy and s.categoryMasked);local hidden=s.labels[4].text:match('<color=#00000000>(.-)</color>');assert(hidden:find('nested') and not hidden:find('<color') and not hidden:find('<alpha'));assert(s.labels[4].renderedText==s.labels[4].text);spec.effects=false")
        self.render()
        self.lua.execute('local s=__RenoDXTrackerHud;assert(not s.categoryObject.activeInHierarchy and not s.categoryMasked and s.scrollToTop==nil);assert(s.labels[4].renderedText==s.linkText[4])')

    def test_account_change_removes_floating_category(self):
        body='<color=#FFF000><link="open:depots:">Depots</link></color>\nRow\n'
        self.lua.globals().spec.body=body.encode().hex()
        self.lua.execute("spec.effects=true;spec.account='a';spec.activities={{key='a',name='41',section='open:depots:',link='open:depots:61',due=true,done=false}}")
        self.render()
        self.lua.execute('local s=__RenoDXTrackerHud;s.offset=100;spec.activities[1].done=true')
        self.render()
        self.lua.execute("assert(__RenoDXTrackerHud.categoryObject.activeInHierarchy);spec.account='b'")
        self.render()
        self.lua.execute('assert(not __RenoDXTrackerHud.categoryObject.activeInHierarchy and not __RenoDXTrackerHud.categoryMasked)')

    def test_skip_link_requires_visible_cursor_and_same_link_press_release(self):
        self.lua.execute("spec.account='4142';spec.reset=1000")
        self.render()
        self.lua.execute('''
        local s=__RenoDXTrackerHud
        s.labels[4].textInfo={linkInfo={[0]={GetLinkID=function() return 'shops_61' end}}}
        hover=true;hitLink=0;mouseDown=true;InputManager.cursorVisible=false;callbacks[1]()
        mouseDown=false;callbacks[1]();assert(s.action==nil)
        InputManager.cursorVisible=true;mouseDown=true;callbacks[1]()
        hoverBody=false;mouseDown=false;callbacks[1]();assert(s.action==nil)
        hoverBody=true;mouseDown=true;callbacks[1]();mouseDown=false;callbacks[1]()
        assert(s.action=='4142 1000 shops_61')
        ''')
        self.assertEqual(self.lua.execute(SOURCE),(True,'','4142 1000 shops_61'))
        self.render()  # Action is drained once.
        self.lua.execute("mouseDown=true;callbacks[1]();spec.reset=2000")
        self.render()
        self.lua.execute("mouseDown=false;callbacks[1]();assert(__RenoDXTrackerHud.action==nil)")

    def test_navigation_links_on_header_and_body(self):
        self.lua.execute("spec.account='4142';spec.reset=1000;navCount=0;function __RenoDXTrackerNavigate(link,account,reset)navCount=navCount+1;navLink=link;assert(account=='4142' and reset==1000);return true end")
        self.render()
        self.lua.execute("local s=__RenoDXTrackerHud;s.labels[3].textInfo={linkInfo={[0]={GetLinkID=function()return 'open:daily:'end}}};hover=true;hitLink=0;mouseDown=true;callbacks[1]();mouseDown=false;callbacks[1]();assert(navCount==1 and navLink=='open:daily:' and not s.action)")
        self.lua.execute("local s=__RenoDXTrackerHud;s.labels[3].textInfo={};s.labels[4].textInfo={linkInfo={[0]={GetLinkID=function()return 'open:gathering:61'end}}};mouseDown=true;callbacks[1]();mouseDown=false;callbacks[1]();assert(navCount==2 and navLink=='open:gathering:61')")

    def test_drag_or_scroll_cancels_click(self):
        self.lua.execute("spec.account='4142';spec.reset=1000")
        self.render()
        self.lua.execute("local s=__RenoDXTrackerHud;s.labels[4].textInfo={linkInfo={[0]={GetLinkID=function()return 'shops_61'end}}};hover=true;hitLink=0;mouseDown=true;callbacks[1]();InputManager.mousePosition.x=20;callbacks[1]();InputManager.mousePosition.x=0;mouseDown=false;callbacks[1]();assert(not s.action);mouseDown=true;callbacks[1]();s.offset=30;mouseDown=false;callbacks[1]();assert(not s.action)")

    def test_hidden_parents_and_menus_reject_clicks_and_wheel(self):
        for hide in ('group.alpha=0', 'group.alpha=.5', 'group.interactable=false',
                     'group.blocksRaycasts=false', 'objects[1]:SetActive(false)',
                     'UIUtils.IsPhaseLevelOnTop=function()return false end'):
            with self.subTest(hide=hide):
                self.setUp()
                self.lua.execute("spec.account='4142';spec.reset=1000")
                self.render()
                self.lua.execute('''
                s=__RenoDXTrackerHud
                group=objects[1]:AddComponent('CanvasGroup')
                s.labels[4].textInfo={linkInfo={[0]={GetLinkID=function()return 'shops_61'end}}}
                hover=true;hitLink=0;mouseDown=true;s.handleClick()
                assert(s.pressedLink=='shops_61')
                ''')
                self.lua.execute(hide)
                self.lua.execute('''
                s.handleClick();assert(not s.pressedLink)
                mouseDown=false;s.handleClick();assert(not s.action)
                mouseDown=true;s.handleClick();mouseDown=false;s.handleClick()
                zoom(1);assert(not s.action and s.offset==0 and zoomCalls==1)
                group.alpha=1;group.interactable=true;group.blocksRaycasts=true
                objects[1]:SetActive(true);UIUtils.IsPhaseLevelOnTop=function()return true end
                mouseDown=true;s.handleClick();mouseDown=false;s.handleClick()
                assert(s.action=='4142 1000 shops_61')
                ''')

    def test_drag_does_not_move_panel_or_scroll_content(self):
        self.render()
        self.lua.execute('''
        local s=__RenoDXTrackerHud
        local x,y=s.rect.anchoredPosition.x,s.rect.anchoredPosition.y
        hover=true;mouseDown=true;s.handleClick()
        InputManager.mousePosition.x=100;InputManager.mousePosition.y=100
        zoom(1);s.handleClick()
        assert(s.rect.anchoredPosition.x==x and s.rect.anchoredPosition.y==y and s.offset==0)
        mouseDown=false;s.handleClick();zoom(1)
        assert(s.offset==44 and zoomCalls==0)
        ''')

    def test_body_layout_is_cached_until_text_changes(self):
        self.render()
        self.lua.execute('__RenoDXTrackerHud.labels[4].preferredHeight=900')
        self.render()
        self.lua.execute('assert(__RenoDXTrackerHud.contentHeight==626)')
        self.lua.execute("spec.body='6368616e676564'")
        self.render()
        self.lua.execute('assert(__RenoDXTrackerHud.contentHeight==926)')

    def test_hover_press_and_release_feedback_on_navigation_and_skip(self):
        for label_index, link in ((3, 'open:daily:'), (4, 'open:gathering:61'), (4, 'shops_61')):
            with self.subTest(link=link):
                self.setUp()
                caption = 'Skip today' if link == 'shops_61' else 'Activity'
                text = f'<link="{link}"><color=#FFF000>{caption}</color></link> unchanged'
                self.lua.globals().spec['totals' if label_index == 3 else 'body'] = text.encode().hex()
                self.lua.execute("spec.account='4142';spec.reset=1000;function __RenoDXTrackerNavigate()return true end")
                self.render()
                self.lua.globals().feedbackIndex = label_index
                self.lua.globals().feedbackLink = link
                self.lua.execute('''
                local s=__RenoDXTrackerHud
                original=s.labels[feedbackIndex].text;layout=s.layout
                s.labels[feedbackIndex].textInfo={linkInfo={[0]={GetLinkID=function()return feedbackLink end}}}
                hover=true;hitLink=0;s.handleClick()
                assert(s.labels[feedbackIndex].text:find('<color=#FFF000><u>',1,true))
                mouseDown=true;s.handleClick()
                assert(s.labels[feedbackIndex].text:find('<color=#FFFFFF><u>',1,true))
                mouseDown=false;s.handleClick()
                assert(s.labels[feedbackIndex].text:find('<color=#FFFFFF><u>',1,true))
                CS.UnityEngine.Time.unscaledTime=.2;s.handleClick()
                assert(s.labels[feedbackIndex].text:find('<color=#FFF000><u>',1,true))
                assert(s.layout==layout and s.offset==0)
                InputManager.cursorVisible=false;s.handleClick()
                assert(s.labels[feedbackIndex].text==original)
                InputManager.cursorVisible=true;hover=false;s.handleClick()
                assert(s.labels[feedbackIndex].text==original)
                ''')

    def test_hover_survives_text_refresh_without_accumulating_tags(self):
        self.lua.globals().spec.body = '<link="shops_61">Skip today</link>'.encode().hex()
        self.render()
        self.lua.execute('''
        local s=__RenoDXTrackerHud
        s.labels[4].textInfo={linkInfo={[0]={GetLinkID=function()return 'shops_61' end}}}
        hover=true;hitLink=0;s.handleClick()
        hovered=s.labels[4].text;layout=s.layout
        for i=1,10 do s.handleClick() end
        assert(s.labels[4].text==hovered)
        ''')
        self.render()
        self.lua.execute('assert(__RenoDXTrackerHud.labels[4].text==hovered and __RenoDXTrackerHud.layout==layout)')
        self.lua.globals().spec.body = '<link="shops_61">Updated skip</link>'.encode().hex()
        self.render()
        self.lua.execute('''
        local s=__RenoDXTrackerHud
        assert(s.labels[4].text:find('<u>Updated skip</u>',1,true))
        hover=false;s.handleClick()
        assert(s.labels[4].text=='<line-height=22><link="shops_61">Updated skip</link></line-height>')
        ''')

    def test_aic_mode_hides_and_exit_reveals(self):
        self.lua.execute('aic=true;Utils={isInFactoryMode=function() return aic end};spec.hideAic=false')
        self.render()
        self.lua.execute('assert(__RenoDXTrackerHud.visibility.alpha==1);spec.hideAic=true;CS.UnityEngine.Time.unscaledTime=.3;hover=true;spec.revealHover=true')
        self.render()
        self.lua.execute('assert(__RenoDXTrackerHud.visibility.alpha==0);aic=false;CS.UnityEngine.Time.unscaledTime=.6')
        self.render()
        self.lua.execute('assert(__RenoDXTrackerHud.visibility.alpha==1)')

    def test_dailies_complete_hides_and_reset_reveals(self):
        self.lua.execute('spec.dailiesDone=true;spec.revealHover=true;hover=true')
        self.render()
        self.lua.execute('CS.UnityEngine.Time.unscaledTime=.3')
        self.render()
        self.lua.execute('assert(__RenoDXTrackerHud.visibility.alpha==0);spec.dailiesDone=false;CS.UnityEngine.Time.unscaledTime=1')
        self.render()
        self.lua.execute('assert(__RenoDXTrackerHud.visibility.alpha==1)')

    def test_cached_renderer_reuses_layout_and_survives_recreation(self):
        apply = (Path(__file__).parents[2] / 'tracker/tracker_hud_script.hpp').read_text().split('R"apply(', 1)[1].split(')apply"', 1)[0]
        self.assertFalse(self.lua.execute(apply))
        self.lua.execute('_G.__RenoDXTrackerRenderV2=function(spec)\n' + SOURCE + '\nend')
        self.assertEqual(self.lua.execute(apply), (True, ''))
        self.lua.execute('savedLayout=__RenoDXTrackerHud.layout;savedSize=__RenoDXTrackerHud.rect.sizeDelta')
        self.assertEqual(self.lua.execute(apply), (True, ''))
        self.lua.execute('assert(__RenoDXTrackerHud.layout==savedLayout and __RenoDXTrackerHud.rect.sizeDelta==savedSize);spec.scale=1.2')
        self.assertEqual(self.lua.execute(apply), (True, ''))
        self.lua.execute('assert(__RenoDXTrackerHud.layout~=savedLayout);spec.show=false')
        self.assertEqual(self.lua.execute(apply), (True, ''))
        self.lua.execute('assert(__RenoDXTrackerHud==nil);spec.show=true')
        self.assertEqual(self.lua.execute(apply), (True, ''))
        self.lua.execute('assert(__RenoDXTrackerHud~=nil)')

    def test_font_fixed_anchor_and_noninteractive(self):
        self.render()
        self.lua.execute('''
        local s=__RenoDXTrackerHud
        assert(s.labels[1].font==font and s.labels[1].fontSharedMaterial==material)
        assert(s.rect.anchorMin.x==1 and s.rect.pivot.x==1)
        assert(s.labels[2].text=='TIMERS')
        for _,o in ipairs(objects) do for kind,c in pairs(o.components) do
            if kind=='Text' or kind=='Image' or kind=='RawImage' then assert(c.raycastTarget==false) end
        end end
        savedRoot=s.root
        ''')
        self.render()
        self.lua.execute('assert(__RenoDXTrackerHud.root==savedRoot)')

    def test_battlepass_header_keeps_body_below_totals(self):
        self.lua.execute("spec.totals='4441494c590a424154544c4550415353'")
        self.render()
        self.lua.execute('''
        local s=__RenoDXTrackerHud
        assert(s.viewport.anchoredPosition.y==-173)
        assert(s.divider.anchoredPosition.y==-166)
        assert(s.labels[3].rectTransform.sizeDelta.y==46)
        ''')

    def test_native_menu_fade_and_return(self):
        self.lua.execute('''
        native=CS.UnityEngine.GameObject('NativeTopHUD')
        native.transform:SetParent(objects[1].transform,false)
        nativeGroup=native:AddComponent('CanvasGroup');nativeGroup.alpha=1
        UIManager.m_openedPanels[1].view.topNode=native
        ''')
        self.render()
        self.lua.execute('''
        local s=__RenoDXTrackerHud
        nativeGroup.alpha=.35;callbacks[1]()
        assert(s.visibility.alpha==.35)
        hover=true;zoom(1);assert(zoomCalls==1 and s.offset==0)
        native:SetActive(false);callbacks[1]();assert(s.visibility.alpha==0)
        native:SetActive(true);nativeGroup.alpha=.7;callbacks[1]()
        assert(s.visibility.alpha==.7)
        nativeGroup.alpha=1;callbacks[1]();zoom(1)
        assert(s.visibility.alpha==1 and s.offset==44 and zoomCalls==1)
        ''')

    def test_shared_canvas_alpha_is_not_applied_twice(self):
        self.lua.execute('''
        objects[1]:AddComponent('CanvasGroup').alpha=.5
        native=CS.UnityEngine.GameObject('NativeTopHUD')
        native.transform:SetParent(objects[1].transform,false)
        native:AddComponent('CanvasGroup').alpha=.6
        UIManager.m_openedPanels[1].view.topNode=native
        ''')
        self.render()
        self.lua.execute('assert(__RenoDXTrackerHud.visibility.alpha==.6)')

    def test_scroll_only_body_and_consume_camera_zoom(self):
        self.render()
        self.lua.execute('''
        local s=__RenoDXTrackerHud
        assert(s.labels[4].rectTransform.anchoredPosition.y<=-s.mask.softness.y)
        hover=true;zoom(1)
        assert(s.offset==44 and zoomCalls==0)
        assert(s.labels[4].rectTransform.anchoredPosition.y==26)
        assert(s.labels[1].rectTransform.anchoredPosition.y==-14)
        hoverBody=false;zoom(1);assert(s.offset==44 and zoomCalls==0)
        hover=false;zoom(1);assert(zoomCalls==1)
        hover=true;hoverBody=true
        for i=1,100 do zoom(1) end
        assert(s.offset==s.maxOffset)
        spec.show=false
        ''')
        self.render()
        self.lua.execute('zoom(1);assert(zoomCalls==2 and camera.m_onZoom==originalZoom)')

    def test_layout_reserves_native_controls(self):
        self.lua.execute('''
        local view=UIManager.m_openedPanels[1].view
        view.topRightBtns=CS.UnityEngine.GameObject('top')
        view.bottomRightNode=CS.UnityEngine.GameObject('bottom')
        CS.UnityEngine.RectTransformUtility={CalculateRelativeRectTransformBounds=function(_,t)
            if t==view.topRightBtns.transform then return {min={y=300},max={y=540}} end
            return {min={y=-540},max={y=-110}}
        end}
        ''')
        self.render()
        self.lua.execute('''
        local s=__RenoDXTrackerHud
        assert(-s.rect.anchoredPosition.y==1080*.28)
        assert(-s.rect.anchoredPosition.y+s.rect.sizeDelta.y<=638)
        ''')

    def test_opacity_controls_darkest_part_and_preserves_fade(self):
        self.lua.execute('spec.opacity=1')
        self.render()
        self.lua.execute('local s=__RenoDXTrackerHud;texture=s.shadowTexture;assert(s.shadow.color.a*s.shadowTexture.pixels[32*128+4].a==1 and s.shadowTexture.pixels[32*128+64].a<1)')
        self.lua.execute('spec.opacity=.5')
        self.render()
        self.lua.execute('local s=__RenoDXTrackerHud;assert(s.shadowTexture==texture and s.shadow.color.a==.5)')

    def test_fade_width_changes_start_position_independently_from_opacity(self):
        self.lua.execute('spec.opacity=.6;spec.backgroundFade=0')
        self.render()
        self.lua.execute('local s=__RenoDXTrackerHud;assert(s.shadow.color.a==.6 and s.shadowTexture.pixels[32*128+64].a==1)')
        self.lua.execute('spec.backgroundFade=1')
        self.render()
        self.lua.execute('local s=__RenoDXTrackerHud;gradient=s.shadowTexture.pixels[32*128+64].a;assert(gradient<1 and s.shadow.color.a==.6)')
        self.lua.execute('spec.backgroundFade=.5')
        self.render()
        self.lua.execute('local s=__RenoDXTrackerHud;assert(s.shadowTexture.pixels[32*128+64].a==1 and s.shadowTexture.pixels[32*128+96].a<1 and s.shadow.color.a==.6)')

    def test_shadow_and_bounded_viewport(self):
        self.render()
        self.lua.execute('''
        local s=__RenoDXTrackerHud
        assert(s.viewport.sizeDelta.y < s.labels[4].preferredHeight)
        assert(s.mask.softness.y==18)
        assert(-s.rect.anchoredPosition.y+s.rect.sizeDelta.y <=1080*.76+1)
        assert(s.shadowTexture.applied and s.shadow.color.a==spec.opacity)
        assert(s.shadowTexture.pixels[32*128+8].a > s.shadowTexture.pixels[32*128+64].a)
        assert(s.shadowTexture.pixels[32*128+127].a==0)
        assert(s.shadowTexture.pixels[0].a==0)
        assert(s.rect.anchoredPosition.x==-1080*.035)
        ''')

    def test_idle_hide_and_hover_reveal(self):
        self.lua.execute('spec.autoHide=true;spec.idle=3;spec.revealHover=true')
        self.render()
        self.lua.execute('CS.UnityEngine.Time.unscaledTime=4')
        self.render()
        self.lua.execute('assert(__RenoDXTrackerHud.visibility.alpha==0);hover=true;CS.UnityEngine.Time.unscaledTime=4.3')
        self.render()
        self.lua.execute('assert(__RenoDXTrackerHud.visibility.alpha==1)')

    def test_return_from_native_screen_requires_fresh_hover_entry(self):
        for interruption in ('nativeGroup.alpha=0', 'gameplay=false', 'objects[1]:SetActive(false)'):
            with self.subTest(interruption=interruption):
                self.setUp()
                self.lua.execute('''
                spec.autoHide=true;spec.idle=3;spec.revealHover=true;spec.revealMenus=false
                gameplay=true;UIUtils.IsPhaseLevelOnTop=function() return gameplay end
                native=CS.UnityEngine.GameObject('NativeTopHUD')
                native.transform:SetParent(objects[1].transform,false)
                nativeGroup=native:AddComponent('CanvasGroup');nativeGroup.alpha=1
                UIManager.m_openedPanels[1].view.topNode=native
                ''')
                self.render()
                self.lua.execute('CS.UnityEngine.Time.unscaledTime=4')
                self.render()
                self.lua.execute(interruption+';hover=true')
                self.render()
                self.lua.execute('nativeGroup.alpha=1;gameplay=true;objects[1]:SetActive(true);CS.UnityEngine.Time.unscaledTime=4.3')
                self.render()
                self.lua.execute('assert(__RenoDXTrackerHud.visibility.alpha==0);hover=false')
                self.render()
                self.lua.execute('hover=true;CS.UnityEngine.Time.unscaledTime=4.6')
                self.render()
                self.lua.execute('assert(__RenoDXTrackerHud.visibility.alpha==1)')

    def test_conditions_override_hover_and_progress(self):
        self.lua.execute('''
        combat=true;ship=false;dungeon=false;overworld=true
        Utils={isInFight=function() return combat end,isInSpaceShip=function() return ship end,isInDungeon=function() return dungeon end}
        UIUtils.IsPhaseLevelOnTop=function() return overworld end
        spec.hideCombat=true;spec.hideDijiang=true;spec.hideOutside=true
        spec.revealHover=true;spec.revealProgress=true;spec.revealConditions=true;spec.change=1
        ''')
        self.render()
        self.lua.execute('CS.UnityEngine.Time.unscaledTime=.3;hover=true;spec.change=2')
        self.render()
        self.lua.execute('assert(__RenoDXTrackerHud.visibility.alpha==0);combat=false;CS.UnityEngine.Time.unscaledTime=.6')
        self.render()
        self.lua.execute('assert(__RenoDXTrackerHud.visibility.alpha==1);ship=true;CS.UnityEngine.Time.unscaledTime=.9')
        self.render()
        self.lua.execute('assert(__RenoDXTrackerHud.visibility.alpha==0);ship=false;dungeon=true;CS.UnityEngine.Time.unscaledTime=1.2')
        self.render()
        self.lua.execute('assert(__RenoDXTrackerHud.visibility.alpha==0);dungeon=false;overworld=false;CS.UnityEngine.Time.unscaledTime=1.5')
        self.render()
        self.lua.execute('assert(__RenoDXTrackerHud.visibility.alpha==0)')

    def test_combat_reveal_keeps_record_visible_and_conflict_favors_reveal(self):
        self.lua.execute("combat=false;Utils={isInFight=function()return combat end};spec.autoHide=true;spec.idle=3;spec.hideCombat=true;spec.revealCombat=true")
        self.render()
        self.lua.execute('CS.UnityEngine.Time.unscaledTime=4')
        self.render()
        self.lua.execute('assert(__RenoDXTrackerHud.visibility.alpha==0);combat=true;CS.UnityEngine.Time.unscaledTime=4.3')
        self.render()
        self.lua.execute('assert(__RenoDXTrackerHud.visibility.alpha==1);CS.UnityEngine.Time.unscaledTime=20')
        self.render()
        self.lua.execute('assert(__RenoDXTrackerHud.visibility.alpha==1);combat=false;CS.UnityEngine.Time.unscaledTime=24')
        self.render()
        self.lua.execute('assert(__RenoDXTrackerHud.visibility.alpha==0)')

    def test_condition_exit_always_restarts_timeout(self):
        self.lua.execute('''
        combat=true;Utils={isInFight=function() return combat end}
        spec.hideCombat=true;spec.autoHide=true;spec.idle=3
        ''')
        self.render()
        self.lua.execute('CS.UnityEngine.Time.unscaledTime=4')
        self.render()
        self.lua.execute('combat=false;CS.UnityEngine.Time.unscaledTime=4.3')
        self.render()
        self.lua.execute('assert(__RenoDXTrackerHud.visibility.alpha==1)')

    def test_hidden_cursor_never_reveals_or_captures_wheel(self):
        self.lua.execute('spec.autoHide=true;spec.idle=3;spec.revealHover=true;InputManager.cursorVisible=false;hover=true')
        self.render()
        self.lua.execute('zoom(1);assert(zoomCalls==1 and __RenoDXTrackerHud.offset==0);CS.UnityEngine.Time.unscaledTime=4')
        self.render()
        self.lua.execute('assert(__RenoDXTrackerHud.visibility.alpha==0);InputManager.cursorVisible=true;CS.UnityEngine.Time.unscaledTime=4.3')
        self.render()
        self.lua.execute('assert(__RenoDXTrackerHud.visibility.alpha==0);hover=false')
        self.render()
        self.lua.execute('hover=true;CS.UnityEngine.Time.unscaledTime=4.6')
        self.render()
        self.lua.execute('assert(__RenoDXTrackerHud.visibility.alpha==1)')

    def test_progress_reveal_is_optional(self):
        self.lua.execute('spec.autoHide=true;spec.idle=3;spec.change=1')
        self.render()
        self.lua.execute('CS.UnityEngine.Time.unscaledTime=4;spec.change=2')
        self.render()
        self.lua.execute('assert(__RenoDXTrackerHud.visibility.alpha==0);spec.revealProgress=true;spec.change=3;CS.UnityEngine.Time.unscaledTime=4.3')
        self.render()
        self.lua.execute('assert(__RenoDXTrackerHud.visibility.alpha==1)')

    def test_auto_hidden_does_not_capture_zoom(self):
        self.lua.execute('spec.autoHide=true;spec.idle=3;spec.revealHover=false')
        self.render()
        self.lua.execute('CS.UnityEngine.Time.unscaledTime=4')
        self.render()
        self.lua.execute('hover=true;zoom(1);assert(zoomCalls==1 and __RenoDXTrackerHud.offset==0)')

    def test_disable_destroys_only_owned_ui(self):
        self.render()
        self.lua.execute('owned=__RenoDXTrackerHud.root;texture=__RenoDXTrackerHud.shadowTexture;spec.show=false')
        self.render()
        self.lua.execute('assert(texture.destroyed and owned.destroyed and not objects[1].destroyed and __RenoDXTrackerHud==nil and next(callbacks)==nil)')

    def test_stale_heartbeat_cleans_up(self):
        self.render()
        self.lua.execute('CS.UnityEngine.Time.unscaledTime=4;callbacks[1]();assert(__RenoDXTrackerHud==nil and next(callbacks)==nil)')

    def test_missing_game_hud_does_not_create_panel(self):
        self.lua.execute('UIManager.m_openedPanels[1]=nil')
        self.render()
        self.lua.execute('assert(__RenoDXTrackerHud==nil and #objects==1)')

    def test_creation_failure_cleans_partial_panel(self):
        self.lua.execute('CS.TMPro=nil')
        ok,error=self.lua.execute(SOURCE)
        self.assertTrue(ok)
        self.assertTrue(error)
        self.lua.execute('assert(__RenoDXTrackerHud==nil and objects[2].destroyed)')

if __name__=='__main__': unittest.main()
