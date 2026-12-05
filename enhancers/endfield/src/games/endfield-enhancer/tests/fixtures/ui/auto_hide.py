"""Native HUD auto-hide, reveal events, and lifecycle restoration."""
from pathlib import Path
import unittest
from lupa import LuaRuntime

SOURCE = (Path(__file__).parents[3] / 'ui/ui_visibility_script.hpp').read_text(encoding='utf-8').split('R"lua(', 1)[1].split(')lua"', 1)[0]

class AutoHideTests(unittest.TestCase):
    def setUp(self):
        self.lua = LuaRuntime(unpack_returned_tuples=True)
        self.lua.execute(r'''
            function IsNull(x) return x==nil or x.dead end
            function typeof(x) return x end
            CS={Beyond={UI={UIAnimationWrapper='wrapper',UIConst={AnimationState={In=2,Out=4}}}},UnityEngine={Canvas='canvas',CanvasGroup='group',UI={Graphic='graphic'}}}
            Time={realtimeSinceStartup=0}
            callbacks={};nextCallback=0
            LuaUpdate={Add=function(_,phase,fn) nextCallback=nextCallback+1;callbacks[nextCallback]={phase,fn};return nextCallback end,
                Remove=function(_,id) callbacks[id]=nil end}
            PanelId={MainHud=1,MissionHud=2,MissionHudMini=3,MiniMap=4,SNSHud=5,GeneralAbility=6,UIDPanel=7,CommonHudToast=8}
            panels={};UIManager={m_openedPanels=panels}
            CameraManager={uiCamera={cullingMask=1},AddUICamCullingMaskConfig=function(self)self.uiCamera.cullingMask=0 end,
                RemoveUICamCullingMaskConfig=function(self)self.uiCamera.cullingMask=1 end}
            function node(parent)
                local n={enabled=true,activeInHierarchy=true,graphics={Length=0},parent=parent,inside=false}
                n.gameObject=n;n.transform=n
                function n:GetComponent(kind) if kind=='group' then return self.group elseif kind=='canvas' then return self.canvas elseif kind=='wrapper' then return self.wrapper end end
                function n:IsChildOf(other) local t=self;while t do if t==other then return true end;t=t.parent end;return false end
                function n:GetComponentsInChildren(kind) if kind=='wrapper' then return {Length=0} end;return self.graphics end
                return n
            end
            function graphic(parent)
                local n=node(parent)
                n.color={r=1,g=1,b=1,a=1}
                n.graphics={Length=1,[0]=n}
                local t=parent
                while t do local g=t.graphics;g[g.Length]=n;g.Length=g.Length+1;t=t.parent end
                return n
            end
            hud=node();quest=node();questRect=node(quest);questGraphic=graphic(questRect)
            questButton=node(quest);questButton.GetOutClipLength=function()return 0 end;questButton.GetInClipLength=function()return 0 end;questButtonGraphic=graphic(questButton)
            quest.canvas=quest
            map=node();map.canvas=map;mapRect=node(map);mapGraphic=graphic(mapRect)
            left=node(hud);leftGraphic=graphic(left);right=node(hud);rightGraphic=graphic(right)
            simple=node(hud);simpleGraphic=graphic(simple)
            utility=node();utilityGraphic=graphic(utility)
            uid=node();uidGraphic=graphic(uid);ping=node();barGraphic=graphic(ping);pingGraphic=graphic(ping)
            panels[1]={view={panelCanvas=hud,topLeftBtns=left,topRightBtns=right,simpleMenuBtnForForbidden=simple},panelCfg={}}
            panels[2]={view={panelCanvas=quest,leftNode=questRect,openMissionPanelBtnWrapper=questButton},panelCfg={}}
            panels[4]={view={panelCanvas=map,main=mapRect},panelCfg={}}
            panels[6]={view={panelCanvas=utility,selectedCanvasGroup=utility},panelCfg={}}
            panels[7]={view={panelCanvas=uid,text=uidGraphic,pingCon=ping,pingNubTxt=pingGraphic},panelCfg={}}
            combat=false;aic=false;ship=false;dungeon=false;level=true
            Utils={isInFight=function()return combat end,isInFactoryMode=function()return aic end,
                isInSpaceShip=function()return ship end,isInDungeon=function()return dungeon end}
            UIUtils={IsPhaseLevelOnTop=function()return level end,isScreenPosInRectTransform=function(_,t)return t.inside end}
            DeviceInfo={usingKeyboard=true};InputManager={cursorVisible=true,mousePosition={}}
            MessageConst={ON_HUD_ORDER_ENQUEUE=1,ON_MISSION_STATE_CHANGE=2,ON_TRACK_MISSION_CHANGE=3,ON_TRACKING_SNS=4,ON_TRACKING_TO_UI=5}
            listeners={};nextListener=0
            MessageManager={Register=function(_,event,fn)nextListener=nextListener+1;listeners[nextListener]={event,fn};return nextListener end,
                Unregister=function(_,id)listeners[id]=nil end}
            function emit(event)for _,entry in pairs(listeners)do if entry[1]==event then entry[2]() end end end
            function step(t,mask,rules)
                Time.realtimeSinceStartup=t
                __RenoDXUIVisibility.set(mask or 1024,rules or ruleset)
                for _,entry in pairs(callbacks)do if entry[1]=='TailTick' then entry[2]() end end
                assert(not __RenoDXUIVisibility or not __RenoDXUIVisibility.failure,__RenoDXUIVisibility and __RenoDXUIVisibility.failure)
            end
            ruleset={[16]={autoHide=true,idle=3,revealProgress=true,revealHover=true}}
        ''')
        self.assertTrue(self.lua.execute(SOURCE))

    def check(self, code):
        self.lua.execute(code)

    def test_native_quest_and_minimap_transparency(self):
        self.check("""
            mini=node();miniGraphic=graphic(mini)
            panels[3]={view={panelCanvas=mini,miniPanel=mini},panelCfg={}}
            questGraphic.color.a=.8;mapGraphic.color.a=.6
            ruleset={detailed=true,[16]={transparency=50},[32]={transparency=100}}
            step(0);step(1)
            assert(math.abs(questGraphic.color.a-.4)<.0001 and miniGraphic.color.a==.5)
            assert(mapGraphic.color.a==0 and map.enabled)
            assert(questButtonGraphic.color.a==1)
            ruleset[16].transparency=100;ruleset[32].transparency=50;step(2)
            assert(questGraphic.color.a==0 and miniGraphic.color.a==0)
            assert(math.abs(mapGraphic.color.a-.3)<.0001)
            ruleset[16].transparency=0;ruleset[32].transparency=0;step(3)
            assert(questGraphic.color.a==.8 and mapGraphic.color.a==.6 and miniGraphic.color.a==1)
            assert(next(__RenoDXUIVisibility.fades)==nil)
        """)

    def test_native_panel_transparency_composes_with_hiding(self):
        self.check("""
            ruleset={detailed=true,[16]={transparency=50,autoHide=true,idle=3,revealHover=true},
                [32]={transparency=50,autoHide=true,idle=3,revealCombat=true}}
            step(0);assert(questGraphic.color.a==.5 and mapGraphic.color.a==.5)
            step(4);assert((questGraphic.enabled and questGraphic.color.a==0) and not map.enabled)
            questRect.inside=true;combat=true;step(5)
            assert(questGraphic.enabled and map.enabled)
            assert(questGraphic.color.a==.5 and mapGraphic.color.a==.5)
            step(6,0,{})
            assert(questGraphic.color.a==1 and mapGraphic.color.a==1)
        """)

    def test_native_animated_transparency_reapplies_every_frame(self):
        self.check("""
            ruleset={detailed=true,[16]={transparency=50},[32]={transparency=50}}
            step(0)
            for frame=1,12 do
                questGraphic.color.a=.8;mapGraphic.color.a=.6
                step(frame/240)
                assert(math.abs(questGraphic.color.a-.4)<.0001)
                assert(math.abs(mapGraphic.color.a-.3)<.0001)
            end
            ruleset={detailed=true,[16]={transparency=0},[32]={transparency=0}}
            step(.06)
            assert(next(__RenoDXUIVisibility.fadeJobs)==nil)
            questGraphic.color.a=.9;mapGraphic.color.a=.7;step(.065)
            assert(questGraphic.color.a==.9 and mapGraphic.color.a==.7)
        """)

    def test_idle_quest_hides_content_but_preserves_shortcut(self):
        self.check('step(0);step(4);assert((questGraphic.enabled and questGraphic.color.a==0) and questButtonGraphic.enabled)')

    def test_progress_reveals_and_holds_through_native_animation(self):
        self.check('''step(0);step(4);emit(1);step(5);assert(questGraphic.enabled)
            panels[2].m_isOrderPlaying=true;step(20);assert(questGraphic.enabled)
            panels[2].m_isOrderPlaying=false;step(22);assert(questGraphic.enabled)
            step(24);assert((questGraphic.enabled and questGraphic.color.a==0))''')

    def test_progress_waits_through_menu_and_native_alpha(self):
        self.check('''step(0);step(4);level=false;emit(2);step(10);step(30)
            assert((questGraphic.enabled and questGraphic.color.a==0));level=true;quest.group={alpha=0};step(31)
            assert((questGraphic.enabled and questGraphic.color.a==0));quest.group.alpha=1;step(40);assert(questGraphic.enabled)
            step(44);assert((questGraphic.enabled and questGraphic.color.a==0))''')

    def test_progress_waits_for_native_canvas(self):
        self.check("step(0);step(4);quest.enabled=false;emit(1);step(20);assert((questGraphic.enabled and questGraphic.color.a==0));quest.enabled=true;step(30);assert(questGraphic.enabled)")

    def test_combat_reveal_and_explicit_hide_priority(self):
        self.check('''ruleset={[32]={autoHide=true,idle=3,revealCombat=true}}
            step(0);step(4);assert(not map.enabled);combat=true;step(10);assert(map.enabled)
            step(20,1056);assert(not map.enabled);step(21);assert(map.enabled)
            combat=false;step(25);assert(not map.enabled)''')

    def test_context_hide_does_not_activate_native_panels(self):
        self.check('''ruleset={[16]={hideAic=true,hideDijiang=true,hideOutside=true}}
            step(0);aic=true;step(1);assert((questGraphic.enabled and questGraphic.color.a==0))
            aic=false;ship=true;step(2);assert((questGraphic.enabled and questGraphic.color.a==0))
            ship=false;dungeon=true;step(3);assert((questGraphic.enabled and questGraphic.color.a==0))
            dungeon=false;step(4);assert(questGraphic.enabled)
            utility.activeInHierarchy=false;step(5);assert(not utility.activeInHierarchy)''')

    def test_hover_requires_entering_after_menu(self):
        self.check('''step(0);step(4);level=false;questRect.inside=true;step(5)
            level=true;step(6);assert((questGraphic.enabled and questGraphic.color.a==0))
            questRect.inside=false;step(7);questRect.inside=true;step(8);assert(questGraphic.enabled)''')

    def test_menu_return_opt_in(self):
        self.check('''ruleset[16].revealMenus=true;step(0);step(4);level=false;step(5)
            level=true;step(6);assert(questGraphic.enabled)''')

    def test_all_toggle_and_late_progress(self):
        self.check('''step(0);step(4,1025);emit(1);step(20,1025)
            assert(CameraManager.uiCamera.cullingMask==0)
            step(30);assert(questGraphic.enabled and CameraManager.uiCamera.cullingMask==1)''')

    def test_disable_restores_and_unsubscribes(self):
        self.check('''step(0);step(4);assert(next(listeners));step(5,0,{})
            assert(questGraphic.enabled and next(listeners)==nil and next(callbacks)==nil and __RenoDXUIVisibility==nil)''')

    def test_heartbeat_expiry_restores(self):
        self.check('''step(0);step(4);Time.realtimeSinceStartup=6
            for _,entry in pairs(callbacks)do if entry[1]=='Tick' then entry[2]() end end
            assert(questGraphic.enabled and next(listeners)==nil and __RenoDXUIVisibility==nil)''')

    def test_rules_off_preserve_originally_disabled_graphic(self):
        self.check('''questGraphic.enabled=false;step(0);step(4);step(5,0,{})
            assert(not questGraphic.enabled)''')

    def test_each_element_idle_and_restore(self):
        for bit, target in [(16,'questGraphic'),(32,'map'),(64,'leftGraphic'),(128,'rightGraphic')]:
            with self.subTest(bit=bit):
                self.setUp()
                hidden = f'{target}.enabled and {target}.color.a==0' if bit==16 else f'not {target}.enabled'
                self.check(f'ruleset={{[{bit}]={{autoHide=true,idle=3}}}};step(0);step(4);step(4.3);assert({hidden});step(5,0,{{}});assert({target}.enabled)')

    def test_disabling_progress_unsubscribes(self):
        self.check('step(0);ruleset[16].revealProgress=false;step(1);assert(next(listeners)==nil)')

    def add_animation(self):
        self.check("""
            w={outCalls=0,inCalls=0,curStateName='idle',animationIn={name='in'},animationOut={name='out'}}
            function w:GetOutClipLength()return .5 end
            function w:GetInClipLength()return .5 end
            function w:ClearTween()self.curTween=nil end
            function w:SampleToInAnimationEnd()quest.group={alpha=1};self.curStateName='in' end
            function w:PlayOutAnimation(cb)self.outCalls=self.outCalls+1;self.curStateName='out';self.curTween={};self.finish=cb end
            function w:PlayInAnimation(cb)self.inCalls=self.inCalls+1;self.curStateName='in';self.curTween={};self.finish=cb end
            function w:PlayWithTween(clip,cb,state)
                self.requestedState=state
                if clip=='out' then self:PlayOutAnimation(cb) else self:PlayInAnimation(cb) end
            end
            panels[2].animationWrapper=w
        """)

    def test_animation_metadata_is_not_queried_every_policy_pass(self):
        self.add_animation()
        self.check("""clipReads=0
            function w:GetOutClipLength()clipReads=clipReads+1;return .5 end
            function w:GetInClipLength()clipReads=clipReads+1;return .5 end
            ruleset[16].idle=120
            step(0)
            for i=1,100 do step(i*.11) end
            assert(clipReads==2)
            emit(1);step(12);assert(clipReads==4)
        """)

    def test_resting_hover_geometry_has_no_interval_rescan(self):
        self.check("""rectReads=0;InputManager.mousePosition={x=100,y=100}
            CS.Beyond.UI.UIUtils={RectTransformToScreenRect=function(rect)
              rectReads=rectReads+1;return {xMin=0,yMin=0,xMax=20,yMax=20} end}
            questRect.position={x=0,y=0};questRect.rect={width=20,height=20}
            ruleset[16].idle=120
            step(0);local initial=rectReads;assert(initial>0)
            for i=1,100 do step(i*.11) end
            assert(rectReads==initial)
            questRect.position.x=5;step(12);assert(rectReads>initial)
        """)

    def test_native_out_completes_before_hiding_and_progress_plays_in(self):
        self.add_animation()
        self.check("""step(0);step(4);assert(w.outCalls==1 and questGraphic.enabled)
            step(4.2);assert(w.outCalls==1);quest.group={alpha=0};w.curTween=nil;w.finish()
            step(5);assert((questGraphic.enabled and questGraphic.color.a==0));emit(1);step(6)
            assert(w.inCalls==1 and questGraphic.enabled);step(6.2);assert(w.inCalls==1)
        """)

    def test_interrupted_out_callback_cannot_hide_revealed_element(self):
        self.add_animation()
        self.check("""step(0);step(4);local old=w.finish;emit(1);step(4.2);old();step(4.4)
            assert(w.inCalls==1 and questGraphic.enabled)
        """)

    def test_animation_cleanup_restores_native_pose(self):
        self.add_animation()
        self.check("""step(0);step(4);quest.group={alpha=0};w.finish();step(5);step(6,0,{})
            assert(questGraphic.enabled and quest.group.alpha==1 and w.curTween==nil)
        """)

    def test_quest_progress_keeps_native_update_animation(self):
        self.add_animation()
        self.check("""step(0);step(4);w.curStateName='quest-update';w.curTween={};local nativeTween=w.curTween
            emit(1);step(5);assert(w.inCalls==0 and w.curTween==nativeTween and questGraphic.enabled)
        """)

    def test_hidden_quest_keeps_native_layout_sizes_across_wheel_recovery(self):
        self.add_animation()
        self.check("""questGraphic.preferredHeight=205.68
            local function rebuild()
                quest.contentHeight=questGraphic.enabled and questGraphic.preferredHeight or 136
                quest.maskHeight=quest.contentHeight+5
            end
            step(0);step(4);w.finish();step(5)
            assert(questGraphic.enabled and questGraphic.color.a==0)
            rebuild();assert(quest.contentHeight==205.68 and quest.maskHeight==210.68)
            step(6);assert(questGraphic.color.a==0) -- Wheel opening does not reveal it.
            emit(1);step(7)
            assert(w.inCalls==1 and questGraphic.enabled and questGraphic.color.a==1)
            assert(quest.maskHeight>=questGraphic.preferredHeight)
        """)

    def test_cleanup_does_not_cancel_game_owned_animation(self):
        self.add_animation()
        self.check("""step(0);step(4);w.curStateName='native-menu';w.curTween={};local nativeTween=w.curTween
            step(5,0,{});assert(w.curTween==nativeTween and w.curStateName=='native-menu')
        """)

    def test_button_sections_use_separate_button_rectangles(self):
        self.check("""
            CS.UnityEngine.UI.Selectable='selectable'
            CS.Beyond.UI.UIUtils={RectTransformToScreenRect=function(rect)return rect.screenRect end}
            function button(x)
                local b=node()
                b.screenRect={xMin=x,yMin=0,xMax=x+20,yMax=20}
                return b
            end
            left.button=button(0);right.button=button(100)
            for _,n in ipairs({left,right,simple,questButton})do
                function n:GetComponentsInChildren(kind)
                    if kind=='wrapper' then return {Length=0} end
                    if kind=='selectable' then return self.button and {Length=1,[0]=self.button} or {Length=0} end
                    return self.graphics
                end
            end
            InputManager.mousePosition={x=50,y=50}
            ruleset={[64]={autoHide=true,idle=3,revealHover=true},[128]={autoHide=true,idle=3,revealHover=true}}
            step(0);step(4);step(4.3);assert(not leftGraphic.enabled and not rightGraphic.enabled)
            InputManager.mousePosition={x=10,y=10};step(5);assert(leftGraphic.enabled and not rightGraphic.enabled)
            InputManager.mousePosition={x=110,y=10};step(9);step(9.3);assert(not leftGraphic.enabled and rightGraphic.enabled)
        """)

    def test_map_uses_full_resting_area_and_accepts_partial_alpha(self):
        self.check("""
            CS.Beyond.UI.UIUtils={RectTransformToScreenRect=function(rect)return rect.screenRect end}
            mapRect.screenRect={xMin=0,yMin=0,xMax=100,yMax=100}
            map.group={alpha=.8};InputManager.mousePosition={x=200,y=200}
            ruleset={[32]={autoHide=true,idle=3,revealHover=true}}
            step(0);step(4);assert(not map.enabled)
            InputManager.mousePosition={x=80,y=80};step(5);assert(map.enabled)
        """)

    def test_missing_animation_binding_is_reported_once(self):
        self.check("step(0);step(4);assert(string.find(__RenoDXUIVisibility.report(),'wrapper=false',1,true));step(5);assert(__RenoDXUIVisibility.report()=='')")

    def test_removed_auto_hide_rules_are_ignored_but_manual_hide_works(self):
        self.check("""ruleset={[2]={autoHide=true,idle=3},[4]={autoHide=true,idle=3},[8]={autoHide=true,idle=3},[256]={autoHide=true,idle=3}}
            step(0);step(4);assert(uidGraphic.enabled and barGraphic.enabled and pingGraphic.enabled and utilityGraphic.enabled)
            step(5,270);assert(not uidGraphic.enabled and not barGraphic.enabled and not pingGraphic.enabled and not utilityGraphic.enabled)
        """)

    def test_loading_does_not_consume_first_visible_idle_interval(self):
        self.check("""level=false;quest.activeInHierarchy=false;step(0);step(30)
            level=true;quest.activeInHierarchy=true;step(40)
            assert(questGraphic.enabled)
            step(44);assert((questGraphic.enabled and questGraphic.color.a==0))
            questRect.inside=true;step(45);assert(questGraphic.enabled)
        """)

    def test_quest_hover_uses_content_when_layout_rect_is_empty(self):
        self.check("""
            CS.Beyond.UI.UIUtils={RectTransformToScreenRect=function(rect)return rect.screenRect end}
            questRect.screenRect={xMin=0,yMin=0,xMax=0,yMax=0}
            questGraphic.screenRect={xMin=40,yMin=400,xMax=400,yMax=450}
            InputManager.mousePosition={x=900,y=900}
            step(0);step(4);InputManager.mousePosition={x=100,y=420};step(5)
            assert(questGraphic.enabled)
        """)

    def test_completed_native_clip_can_clear_state_without_losing_hover(self):
        self.add_animation()
        self.check("""step(0);step(4);quest.group={alpha=0};w.finish();w.curStateName='';w.curTween=nil
            step(5);questRect.inside=true;step(6)
            assert(w.inCalls==1 and questGraphic.enabled)
        """)

    def test_button_fade_is_continuous_and_reversible(self):
        self.check("""
            rightGraphic.color={r=.2,g=.3,b=.4,a=.8}
            ruleset={[128]={autoHide=true,idle=3}}
            step(0);step(4);step(4.1);assert(rightGraphic.color.a>0 and rightGraphic.color.a<.8 and rightGraphic.enabled)
            step(4.3);assert(not rightGraphic.enabled and rightGraphic.color.a==0)
            step(5,0,{});assert(rightGraphic.enabled and rightGraphic.color.a==.8)
        """)

    def test_dialogue_hides_only_controls_and_optional_gradient_graphics(self):
        self.check("""
            PanelId.Dialog=9;PanelId.DialogTimeline=10
            dialog=node();log=node(dialog);logGraphic=graphic(log)
            subtitle=graphic(dialog);special=graphic(dialog);choice=graphic(dialog)
            top=graphic(dialog);bottom=graphic(dialog);backdrop=graphic(dialog)
            function top:GetComponent(kind)if kind=='graphic' then return self end end
            function bottom:GetComponent(kind)if kind=='graphic' then return self end end
            panels[9]={view={panelCanvas=dialog,buttonLog=log,top=top,bottomMask=bottom,
                topTrunkNode=special,bottomLayout=subtitle,optionList=choice,bgSprite=backdrop}}
            ruleset={[2048]={autoHide=true,idle=3,dialogue=true,topGradient=true,bottomGradient=true}}
            level=false;step(0);step(4);step(4.3)
            assert(not logGraphic.enabled and not top.enabled and not bottom.enabled)
            assert(subtitle.enabled and special.enabled and choice.enabled and backdrop.enabled)
            ruleset[2048].topGradient=false;step(5);assert(top.enabled and not bottom.enabled)
            ruleset[2048].topGradient=true;ruleset[2048].bottomGradient=false;step(5.2)
            assert(not top.enabled and bottom.enabled)
            step(6,0,{});assert(logGraphic.enabled)
        """)

    def test_ui_failure_returns_local_error_and_restores_owned_graphics(self):
        self.check("""
            step(0);step(4);assert((questGraphic.enabled and questGraphic.color.a==0))
            ruleset[128]={autoHide=true,idle=3}
            rightGraphic.color=nil -- Simulate an unavailable UI binding.
            Time.realtimeSinceStartup=5
            local ok,err=__RenoDXUIVisibility.set(1152,ruleset)
            assert(ok) -- Manual menu hiding does not use the fade binding.
            Time.realtimeSinceStartup=6
            ok,err=__RenoDXUIVisibility.set(1024,ruleset)
            assert(ok) -- Fully visible graphics no longer need an alpha binding.
            Time.realtimeSinceStartup=10
            for _,entry in pairs(callbacks)do if entry[1]=='TailTick' then entry[2]() end end
            ok,err=__RenoDXUIVisibility.set(1024,ruleset)
            assert(ok==false and string.find(err,'color'))
            assert(questGraphic.enabled)
            local called,result,message=pcall(__RenoDXUIVisibility.set,1024,ruleset)
            assert(called and result==false and message==err)
            __RenoDXUIVisibility.stop();assert(next(callbacks)==nil)
        """)

    def test_map_waits_for_registered_widget_exit(self):
        self.add_animation()
        self.check("""
            panels[2].animationWrapper=nil
            local rootWrapper=w
            panels[4].animationWrapper=rootWrapper
        """)
        self.add_animation()
        self.check("""
            panels[2].animationWrapper=nil
            child=node(map);child.wrapper=w
            panels[4].m_needPlayOutAnimWidgets={[{transform=child}]=true}
            ruleset={[32]={autoHide=true,idle=3}}
            step(0);step(4)
            assert(w.outCalls==1 and panels[4].animationWrapper.outCalls==1)
            assert(w.requestedState==4 and panels[4].animationWrapper.requestedState==4)
            panels[4].animationWrapper.finish();step(4.2);assert(map.enabled)
            w.finish();step(4.4);assert(not map.enabled)
        """)

    def test_dialogue_hides_immediately_then_times_hover_reveal(self):
        self.check("""
            PanelId.Dialog=9
            dialog=node();log=node(dialog);logGraphic=graphic(log)
            panels[9]={view={panelCanvas=dialog,buttonLog=log}}
            ruleset={[2048]={autoHide=true,idle=3,dialogue=true,revealHover=true}}
            level=false;step(0);assert(not logGraphic.enabled)
            log.inside=true;step(1);assert(logGraphic.enabled)
            log.inside=false;step(3);assert(logGraphic.enabled)
            step(5);assert(not logGraphic.enabled)
            dialog.activeInHierarchy=false;step(6);dialog.activeInHierarchy=true;step(7)
            assert(not logGraphic.enabled)
        """)

class ElementVisibilityTests(unittest.TestCase):
    check = AutoHideTests.check

    def setUp(self):
        AutoHideTests.setUp(self)
        # Use the shipping catalog; tests provide native objects, not duplicate
        # production paths. This catches incorrect descriptors as well as logic.
        import re
        catalog=(Path(__file__).parents[3] / 'ui/ui_visibility_elements.hpp').read_text()
        self.lua.execute('ruleset={detailed=true}')
        for match in re.finditer(r'\{"([^"]+)", "([^"]+)", (\d+), "([^"]+)", "([^"]*)"([^\n]*)',catalog):
            label,identifier,group,panel,path,tail=match.groups()
            literals=re.findall(r'"([^"]*)"',tail)
            self.lua.globals().ruleset[identifier]=self.lua.table_from(dict(
                group=int(group),panel=panel,path=path,top=literals[0] if literals else '',
                badge=literals[1] if len(literals)>1 else '',
                remainder=len(literals)>1 and tail.rstrip().endswith('true},')))
        self.lua.execute('''
            inventory=node(right);inventoryGraphic=graphic(inventory)
            badge=node(right);badgeGraphic=graphic(badge);badge.curIsActive=false
            characters=node(right);charactersGraphic=graphic(characters)
            panels[1].m_topBtnDataMap={inventory={viewNode=inventory,redDotView=badge},character={viewNode=characters}}
            PanelId.BattleAction=10;PanelId.SquadIcon=11
            skill=node();skillGraphic=graphic(skill);ultimate=node();ultimateGraphic=graphic(ultimate)
            hp=node();hpGraphic=graphic(hp);teammate=node();teammateGraphic=graphic(teammate)
            panels[10]={view={skillButton1={normalCanvasGroup=skill,ultimateCanvasGroup=ultimate},hpNode=hp}}
            panels[11]={view={},m_listItems={teammate}}
        ''')

    def test_badge_callback_reveals_before_policy_poll_and_preserves_native_callback(self):
        self.check("""nativeCalls=0;nativeCallback=function()nativeCalls=nativeCalls+1 end
            badge.m_onAfterApplyState=nativeCallback
            ruleset.inventory.autoHide=true;ruleset.inventory.idle=3;ruleset.inventory.revealNotification=true
            ruleset.character.autoHide=true;ruleset.character.idle=3
            step(0);step(4);step(4.3)
            assert(not inventoryGraphic.enabled)
            badge.curIsActive=true;badge.m_onAfterApplyState(badge,true)
            assert(nativeCalls==1 and __RenoDXUIVisibility.nextApply==0)
            step(4.31);step(4.6)
            assert(inventoryGraphic.enabled and not charactersGraphic.enabled)
            __RenoDXUIVisibility.stop()
            assert(badge.m_onAfterApplyState==nativeCallback)
        """)

    def test_badge_callback_cleanup_preserves_new_owner(self):
        self.check("""ruleset.inventory.autoHide=true;ruleset.inventory.revealNotification=true
            step(0);replacement=function()end;badge.m_onAfterApplyState=replacement
            step(1);__RenoDXUIVisibility.stop()
            assert(badge.m_onAfterApplyState==replacement)
        """)

    def test_panel_events_invalidate_discovery_without_periodic_refresh(self):
        self.check("""for i,event in ipairs({'ON_UI_PANEL_OPENED','ON_UI_PANEL_CLOSED','ON_UI_PANEL_SHOW','ON_UI_PANEL_HIDE','ON_UI_CANVAS_SIZE_CHANGED'}) do MessageConst[event]=100+i end
            ruleset.PlayerHealth.hidden=true;step(0)
            assert(__RenoDXUIVisibility.pathCache[panels[10]])
            local old=__RenoDXUIVisibility.pathCache[panels[10]]
            step(.2);assert(__RenoDXUIVisibility.pathCache[panels[10]]==old)
            hp2=node();hp2Graphic=graphic(hp2);panels[10].view.hpNode=hp2
            emit(MessageConst.ON_UI_PANEL_SHOW);step(.21)
            assert(not hp2Graphic.enabled and hpGraphic.enabled)
            assert(__RenoDXUIVisibility.pathCache[panels[10]]~=old)
            local cached=__RenoDXUIVisibility.pathCache[panels[10]]
            step(60);assert(__RenoDXUIVisibility.pathCache[panels[10]]==cached)
            panels[10].view.hpNode=hp;emit(MessageConst.ON_UI_PANEL_SHOW);step(60.1)
            assert(not hpGraphic.enabled and hp2Graphic.enabled)
            __RenoDXUIVisibility.stop();assert(next(listeners)==nil)
        """)

    def test_notification_reveals_only_its_button_and_resets_idle_on_clear(self):
        self.check('''
            ruleset.inventory.autoHide=true;ruleset.inventory.idle=3;ruleset.inventory.revealNotification=true
            ruleset.character.autoHide=true;ruleset.character.idle=3
            step(0);step(4);step(4.3)
            assert(not inventoryGraphic.enabled and not charactersGraphic.enabled)
            badge.curIsActive=true;step(5);step(5.3)
            assert(inventoryGraphic.enabled and badgeGraphic.enabled and not charactersGraphic.enabled)
            step(30);assert(inventoryGraphic.enabled)
            badge.curIsActive=false;step(31);step(33);assert(inventoryGraphic.enabled)
            step(35);step(35.3);assert(not inventoryGraphic.enabled)
        ''')

    def add_overflow(self):
        self.check('''
            overflow=node(right);overflow.m_isExpanded=false;overflow.localScale={x=0,y=0,z=0}
            shop=node(overflow);shopGraphic=graphic(shop);shop.group={alpha=0}
            shop.localPosition={x=10};shop.localRotation={w=1};shop.localScale={x=1,y=1,z=1};shop.index=2
            function shop:GetSiblingIndex() return self.index end
            function shop:SetSiblingIndex(i) self.index=i end
            function shop:SetAsLastSibling() self.index=20 end
            function shop:SetParent(parent,world) assert(world==false);self.parent=parent end
            shopBadge=node(shop);shopBadge.curIsActive=true
            shopInfo={viewNode=shop,redDotView=shopBadge,belongNode={expandNode=overflow},oriParentTrans=right,isOutside=false}
            panels[1].m_topBtnDataMap.cashShop=shopInfo
            ruleset.cashShop.autoHide=true;ruleset.cashShop.idle=3;ruleset.cashShop.revealNotification=true
        ''')

    def test_collapsed_notification_borrows_only_its_button_and_restores(self):
        self.add_overflow()
        self.check('''
            ruleset.character.autoHide=true;ruleset.character.idle=3
            step(0);step(4);step(4.3)
            assert(shop.parent==right and shop.group.alpha==1 and shopGraphic.enabled)
            assert(not overflow.m_isExpanded and overflow.localScale.x==0 and not charactersGraphic.enabled)
            shopBadge.curIsActive=false;step(5);step(7)
            assert(shop.parent==right)
            step(8.2);assert(shop.parent==overflow and shop.index==2 and shop.group.alpha==0)
            assert(shop.localPosition.x==10 and shop.localScale.x==1)
        ''')

    def test_overflow_context_and_explicit_hide_remain_authoritative(self):
        self.add_overflow()
        self.check('''
            ruleset.cashShop.hidden=true;step(0);assert(shop.parent==overflow)
            ruleset.cashShop.hidden=false;ruleset.cashShop.hideCombat=true
            combat=true;step(1);assert(shop.parent==overflow)
            combat=false;step(2);assert(shop.parent==right)
            level=false;step(3);assert(shop.parent==overflow)
            level=true;step(4);assert(shop.parent==right)
            DeviceInfo.usingKeyboard=false;step(5);assert(shop.parent==overflow)
            DeviceInfo.usingKeyboard=true;shop.activeInHierarchy=false;step(6);assert(shop.parent==overflow)
        ''')

    def test_overflow_returns_to_manually_expanded_menu_without_hiding_it(self):
        self.add_overflow()
        self.check('''
            step(0);assert(shop.parent==right)
            overflow.m_isExpanded=true;overflow.localScale={x=1,y=1,z=1}
            step(1);assert(shop.parent==overflow and shop.group.alpha==1 and overflow.m_isExpanded)
        ''')

    def test_overflow_stop_and_option_disable_restore_but_native_reparent_wins(self):
        self.add_overflow()
        self.check('''
            step(0);assert(shop.parent==right)
            ruleset.cashShop.revealNotification=false;step(1)
            assert(shop.parent==overflow and shop.group.alpha==0)
            ruleset.cashShop.revealNotification=true;step(2);assert(shop.parent==right)
            local native=node();shop.parent=native
            step(3,0,{});assert(shop.parent==native)
        ''')
        self.setUp();self.add_overflow()
        self.check('step(0);step(1,0,{});assert(shop.parent==overflow and shop.group.alpha==0)')

    def test_overflow_waits_for_native_animation(self):
        self.add_overflow()
        self.check('''
            overflow.view={animationWrapper={curTween={}}}
            step(0);assert(shop.parent==overflow)
            overflow.view.animationWrapper.curTween=nil
            step(1);assert(shop.parent==right)
        ''')

    def test_overflow_game_default_override_stays_native(self):
        self.add_overflow()
        self.check('''
            ruleset.character.autoHide=true;ruleset.character.idle=3
            ruleset.cashShop.autoHide=false
            step(0);step(4);assert(shop.parent==overflow)
        ''')

    def test_heartbeat_preserves_rules_and_pending_notification(self):
        self.check('''
            ruleset.inventory.autoHide=true;ruleset.inventory.idle=3;ruleset.inventory.revealNotification=true
            step(0);step(4);step(4.3);assert(not inventoryGraphic.enabled)
            badge.curIsActive=true
            Time.realtimeSinceStartup=5
            assert(__RenoDXUIVisibility.set(1024))
            assert(__RenoDXUIVisibility.rules==ruleset)
            for _,entry in pairs(callbacks) do if entry[1]=='TailTick' then entry[2]() end end
            step(5.3);assert(inventoryGraphic.enabled)
        ''')

    def test_optional_capture_reports_policy_time_and_flushes_when_stopped(self):
        self.check('''
            local timer=0
            CS.UnityEngine.Time=setmetatable({}, {__index=function(_,key)
                if key=='realtimeSinceStartupAsDouble' then timer=timer+.002;return timer end
            end})
            __RenoDXUIVisibility.capture=1
            ruleset.inventory.autoHide=true;ruleset.inventory.idle=3
            step(0);assert(__RenoDXUIVisibility.profile.policy.count==1)
            step(4);step(4.05)
            __RenoDXUIVisibility.capture=0
            local report=__RenoDXUIVisibility.report()
            assert(report:find('perf UI policy') and report:find('perf UI fade') and report:find('max_ms=2.0000'))
            step(5);assert(next(__RenoDXUIVisibility.profile)==nil)
        ''')

    def test_fade_frames_do_not_recheck_policy_or_resolve_other_buttons(self):
        self.check('''
            ruleset.inventory.autoHide=true;ruleset.inventory.idle=3
            step(0);step(4)
            local generation=__RenoDXUIVisibility.generation
            panels[1].m_topBtnDataMap=setmetatable({}, {__index=function() error('frame resolved buttons') end})
            Time.realtimeSinceStartup=4.05
            for _,entry in pairs(callbacks) do if entry[1]=='TailTick' then entry[2]() end end
            assert(__RenoDXUIVisibility.generation==generation)
            assert(not __RenoDXUIVisibility.failure)
            assert(inventoryGraphic.color.a>0 and inventoryGraphic.color.a<1)
        ''')

    def test_cached_native_group_alpha_remains_live(self):
        self.check('''
            ruleset.inventory.autoHide=true;ruleset.inventory.idle=3;ruleset.inventory.revealNotification=true
            right.group={alpha=1};step(0);step(4);step(4.3)
            right.group.alpha=0;badge.curIsActive=true;step(4.45)
            assert(not inventoryGraphic.enabled)
            right.group.alpha=1;step(4.6);step(4.9);assert(inventoryGraphic.enabled)
        ''')

    def test_cached_hidden_graphics_refresh_and_restore_removed_children(self):
        self.check('''
            for i,event in ipairs({'ON_UI_PANEL_OPENED','ON_UI_PANEL_CLOSED','ON_UI_PANEL_SHOW','ON_UI_PANEL_HIDE','ON_UI_CANVAS_SIZE_CHANGED'}) do MessageConst[event]=100+i end
            ruleset.inventory.autoHide=true;ruleset.inventory.idle=3
            step(0);step(4);step(4.3)
            local old=inventoryGraphic
            inventory.graphics={Length=0}
            inventoryGraphic=graphic(inventory)
            emit(MessageConst.ON_UI_PANEL_SHOW);step(5);assert(old.enabled and old.color.a==1)
            assert(not inventoryGraphic.enabled) -- No alpha write is needed for a disabled new child.
            inventoryGraphic.enabled=true
            step(5.2);assert(not inventoryGraphic.enabled)
            step(6,0,{});assert(inventoryGraphic.enabled and inventoryGraphic.color.a==1)
        ''')

    def test_hidden_remainder_cache_preserves_independent_controls(self):
        self.check('''
            local scans=0
            local original=right.GetComponentsInChildren
            right.GetComponentsInChildren=function(self,...) scans=scans+1;return original(self,...) end
            for _,rule in pairs(ruleset) do
                if type(rule)=='table' and rule.group==128 and rule.remainder then rule.hidden=true end
            end
            step(0);local initial=scans
            step(.11);step(.22);step(.33);step(.44)
            assert(scans==initial and initial>0)
            assert(not rightGraphic.enabled and inventoryGraphic.enabled and charactersGraphic.enabled)
            step(60);assert(scans==initial)
        ''')

    def test_inactive_group_has_no_native_resolution_and_discards_idle_state(self):
        self.check('''
            ruleset.inventory.autoHide=true;ruleset.inventory.idle=3
            step(0);step(4);step(4.3)
            ruleset.inventory.autoHide=false
            local replacement={};for k,v in pairs(ruleset) do replacement[k]=v end;ruleset=replacement
            panels[1].m_topBtnDataMap=setmetatable({}, {__index=function() error('inactive group resolved') end})
            step(5);assert(__RenoDXUIVisibility.auto.inventory==nil and inventoryGraphic.enabled)
            assert(not __RenoDXUIVisibility.reported['element:inventory'])
        ''')

    def test_enabling_notification_reveal_does_not_restart_other_idle_timers(self):
        self.check('''
            ruleset.inventory.autoHide=true;ruleset.inventory.idle=3
            ruleset.character.autoHide=true;ruleset.character.idle=3
            badge.curIsActive=true
            step(0);step(4);step(4.3)
            assert(not inventoryGraphic.enabled and not charactersGraphic.enabled)
            -- The C++ bridge publishes fresh rule tables when settings change.
            local replacement={detailed=true}
            for id,rule in pairs(ruleset) do
                if type(rule)=='table' then
                    replacement[id]={}
                    for k,v in pairs(rule) do replacement[id][k]=v end
                end
            end
            ruleset=replacement
            ruleset.inventory.revealNotification=true;ruleset.character.revealNotification=true
            step(5);assert(not charactersGraphic.enabled)
            step(5.3);assert(inventoryGraphic.enabled and not charactersGraphic.enabled)
            assert(__RenoDXUIVisibility.auto.character.last==0)
        ''')

    def test_notification_never_overrides_explicit_hide_or_context(self):
        self.check('''
            ruleset.inventory.autoHide=true;ruleset.inventory.idle=3;ruleset.inventory.revealNotification=true
            ruleset.inventory.hidden=true;badge.curIsActive=true
            step(0);assert(not inventoryGraphic.enabled)
            ruleset.inventory.hidden=false;ruleset.inventory.hideCombat=true;combat=true
            step(1);step(1.3);assert(not inventoryGraphic.enabled)
            combat=false;step(2);step(2.3);assert(inventoryGraphic.enabled)
        ''')

    def test_child_exemption_survives_legacy_group_hide(self):
        self.check('''
            ruleset.inventory.hidden=true
            step(0,128+1024)
            assert(not inventoryGraphic.enabled and charactersGraphic.enabled and rightGraphic.enabled)
        ''')

    def test_background_hiding_excludes_overridden_children(self):
        self.check('''
            ruleset.MenuFrame.hidden=true;ruleset.inventory.hidden=true
            step(0,128+1024)
            assert(not rightGraphic.enabled and not inventoryGraphic.enabled and charactersGraphic.enabled)
            ruleset.inventory.hidden=false;step(1,128+1024)
            assert(inventoryGraphic.enabled and not rightGraphic.enabled)
        ''')

    def test_background_hover_uses_buttons_instead_of_screen_sized_root(self):
        self.check('''
            ruleset.MenuFrame.autoHide=true;ruleset.MenuFrame.idle=3;ruleset.MenuFrame.revealHover=true
            step(0);right.inside=true;step(4);step(4.3)
            assert(not rightGraphic.enabled)
            inventory.inside=true;step(5);step(5.3);assert(rightGraphic.enabled)
        ''')

    def test_custom_wheel_navigation_is_independent_of_center(self):
        self.check('''
            center=node();centerGraphic=graphic(center);nav=node(center)
            previous=node(nav);previousGraphic=graphic(previous);nextArrow=node(nav);nextGraphic=graphic(nextArrow)
            panels[6].view.middleAnim=center
            __RenoDXUtilityWheel={wheelNavRoot=nav,wheelArrows={previous,nextArrow}}
            ruleset.WheelCenter.hidden=true;ruleset.WheelPrevious.hidden=true
            step(0);assert(not centerGraphic.enabled and not previousGraphic.enabled and nextGraphic.enabled)
            ruleset.WheelPrevious.hidden=false;step(1);assert(previousGraphic.enabled and not centerGraphic.enabled)
        ''')

    def test_skill_ultimate_health_and_teammates_are_independent(self):
        self.check('''
            ruleset.Skill1.hidden=true;ruleset.Teammate1.hidden=true
            step(0);assert(not skillGraphic.enabled and not teammateGraphic.enabled)
            assert(ultimateGraphic.enabled and hpGraphic.enabled)
            ruleset.Skill1.hidden=false;ruleset.Ultimate1.hidden=true;ruleset.PlayerHealth.hidden=true
            step(1);assert(skillGraphic.enabled and not ultimateGraphic.enabled and not hpGraphic.enabled)
            step(2,0,{});assert(ultimateGraphic.enabled and hpGraphic.enabled and teammateGraphic.enabled)
        ''')

    def test_late_and_recreated_widgets_receive_a_full_idle_interval(self):
        self.check('''
            ruleset.inventory.autoHide=true;ruleset.inventory.idle=3
            panels[1].m_topBtnDataMap.inventory=nil;step(0);step(100)
            panels[1].m_topBtnDataMap.inventory={viewNode=inventory};step(101);assert(inventoryGraphic.enabled)
            step(105);step(105.3);assert(not inventoryGraphic.enabled)
            inventory=node(right);inventoryGraphic=graphic(inventory)
            panels[1].m_topBtnDataMap.inventory.viewNode=inventory
            step(106);assert(inventoryGraphic.enabled)
        ''')

    def test_missing_managed_field_does_not_disable_other_elements(self):
        self.check('''
            panels[10].view.skillButton1=setmetatable({}, {__index=function()error('field unavailable')end})
            ruleset.Skill1.hidden=true;ruleset.inventory.hidden=true
            step(0);assert(not inventoryGraphic.enabled and skillGraphic.enabled)
            assert(__RenoDXUIVisibility.report():find('Skill1'))
        ''')

    def test_latency_and_ping_have_separate_fades(self):
        self.check('''
            ruleset.LatencyBar.autoHide=true;ruleset.LatencyBar.idle=3
            step(0);step(4);step(4.3)
            assert(not barGraphic.enabled and pingGraphic.enabled and pingGraphic.color.a==1)
            ruleset.LatencyBar.autoHide=false;ruleset.Ping.hidden=true
            step(5);assert(barGraphic.enabled and not pingGraphic.enabled and barGraphic.color.a==1)
        ''')

    def test_wheel_cells_are_read_without_creating_or_deactivating_them(self):
        self.check('''
            cell=node();cellGraphic=graphic(cell);other=node();otherGraphic=graphic(other)
            panels[6].m_abilityCells={GetCount=function()return 2 end,GetItem=function(_,i)return i==1 and cell or other end}
            ruleset.WheelSlot1.hidden=true
            step(0);assert(not cellGraphic.enabled and otherGraphic.enabled and cell.activeInHierarchy)
            assert(utilityGraphic.enabled)
            ruleset.WheelSlot1.hidden=false;step(1);assert(cellGraphic.enabled)
        ''')

    def test_rule_removal_restores_enabled_and_native_alpha(self):
        self.check('''
            inventoryGraphic.color.a=.6
            ruleset.inventory.autoHide=true;ruleset.inventory.idle=3
            step(0);step(4);step(4.3);assert(not inventoryGraphic.enabled)
            ruleset.inventory=nil;step(5)
            assert(inventoryGraphic.enabled and math.abs(inventoryGraphic.color.a-.6)<.0001)
        ''')

    def test_native_hidden_element_is_never_activated_by_a_badge(self):
        self.check('''
            ruleset.inventory.autoHide=true;ruleset.inventory.revealNotification=true
            inventory.activeInHierarchy=false;badge.curIsActive=true
            step(0);step(30);assert(not inventory.activeInHierarchy)
        ''')

    def test_independent_hover_does_not_reveal_neighbors(self):
        self.check('''
            ruleset.inventory.autoHide=true;ruleset.inventory.idle=3;ruleset.inventory.revealHover=true
            ruleset.character.autoHide=true;ruleset.character.idle=3;ruleset.character.revealHover=true
            step(0);step(4);step(4.3)
            inventory.inside=true;step(5);step(5.3)
            assert(inventoryGraphic.enabled and not charactersGraphic.enabled)
        ''')

    def test_group_hover_reveals_siblings_and_uses_each_idle_delay(self):
        self.check('''
            ruleset.inventory.autoHide=true;ruleset.inventory.idle=3;ruleset.inventory.revealHover=true
            ruleset.inventory.revealGroupHover=true
            ruleset.character.autoHide=true;ruleset.character.idle=6
            ruleset.Skill1.autoHide=true;ruleset.Skill1.idle=3
            step(0);step(7);step(7.3)
            assert(not inventoryGraphic.enabled and not charactersGraphic.enabled and not skillGraphic.enabled)
            inventory.inside=true;step(8);step(8.3)
            assert(inventoryGraphic.enabled and charactersGraphic.enabled and not skillGraphic.enabled)
            step(20);assert(charactersGraphic.enabled)
            inventory.inside=false;step(24);step(24.3)
            assert(not inventoryGraphic.enabled and charactersGraphic.enabled)
            step(27);step(27.3);assert(not charactersGraphic.enabled)
        ''')

    def test_group_hover_respects_explicit_and_context_hiding(self):
        self.check('''
            ruleset.inventory.autoHide=true;ruleset.inventory.idle=3;ruleset.inventory.revealHover=true
            ruleset.inventory.revealGroupHover=true
            ruleset.character.autoHide=true;ruleset.character.idle=3;ruleset.character.hidden=true
            step(0);step(4);step(4.3);inventory.inside=true;step(5);step(5.3)
            assert(inventoryGraphic.enabled and not charactersGraphic.enabled)
            ruleset.character.hidden=false;ruleset.character.hideCombat=true;combat=true
            step(6);step(6.3);assert(not charactersGraphic.enabled)
            combat=false;step(7);step(7.3);assert(charactersGraphic.enabled)
            ruleset.inventory.hidden=true;step(8);step(12);step(12.3)
            assert(not inventoryGraphic.enabled and not charactersGraphic.enabled)
        ''')

    def test_notifications_and_disabled_hover_do_not_broadcast_group_reveal(self):
        self.check('''
            ruleset.inventory.autoHide=true;ruleset.inventory.idle=3;ruleset.inventory.revealHover=false
            ruleset.inventory.revealGroupHover=true;ruleset.inventory.revealNotification=true
            ruleset.character.autoHide=true;ruleset.character.idle=3
            step(0);step(4);step(4.3)
            badge.curIsActive=true;inventory.inside=true;step(5);step(5.3)
            assert(inventoryGraphic.enabled and not charactersGraphic.enabled)
        ''')


    def test_transparency_all_group_paths_and_animation_refresh(self):
        self.check("""
            PanelId.Dialog=12;dialogue=node();dialogueGraphic=graphic(dialogue)
            panels[12]={view={buttonLog=dialogue},panelCfg={}}
            for _,rule in pairs(ruleset) do
                if type(rule)=='table' then rule.transparency=50 end
            end
            ruleset[16]={transparency=50};ruleset[32]={transparency=50}
            local graphics={questGraphic,mapGraphic,leftGraphic,rightGraphic,inventoryGraphic,
                charactersGraphic,questButtonGraphic,skillGraphic,ultimateGraphic,hpGraphic,
                teammateGraphic,utilityGraphic,uidGraphic,barGraphic,pingGraphic,dialogueGraphic}
            step(0)
            for _,g in ipairs(graphics) do assert(g.color.a==.5) end
            for frame=1,12 do
                for _,g in ipairs(graphics) do g.color.a=.8 end
                step(frame/240)
                for _,g in ipairs(graphics) do assert(math.abs(g.color.a-.4)<.0001) end
            end
            step(.06,0,{})
            for _,g in ipairs(graphics) do assert(math.abs(g.color.a-.8)<.0001) end
        """)

    def test_animated_element_transparency_reapplies_between_policy_ticks(self):
        self.check("""
            ruleset.inventory.transparency=50;step(0)
            for frame=1,12 do
                inventoryGraphic.color.a=.8;step(frame/240)
                assert(math.abs(inventoryGraphic.color.a-.4)<.0001)
            end
            __RenoDXUIVisibility.stop()
            assert(math.abs(inventoryGraphic.color.a-.8)<.0001)
        """)

    def test_transparency_live_changes_restore_original_and_do_not_accumulate(self):
        self.check("""
            inventoryGraphic.color.a=.6;ruleset.inventory.transparency=50
            step(0);step(1);assert(math.abs(inventoryGraphic.color.a-.3)<.0001)
            ruleset.inventory.transparency=100;step(2)
            assert(inventoryGraphic.color.a==0 and inventoryGraphic.enabled)
            ruleset.inventory.transparency=25;step(3)
            assert(math.abs(inventoryGraphic.color.a-.45)<.0001)
            ruleset.inventory.transparency=0;step(4)
            assert(math.abs(inventoryGraphic.color.a-.6)<.0001)
            assert(next(__RenoDXUIVisibility.fades)==nil)
        """)

    def test_transparency_background_excludes_independent_controls(self):
        self.check("""
            ruleset.MenuFrame.transparency=75;ruleset.inventory.transparency=50
            step(0);step(1)
            assert(math.abs(rightGraphic.color.a-.25)<.0001)
            assert(math.abs(inventoryGraphic.color.a-.5)<.0001)
            assert(charactersGraphic.color.a==1)
            __RenoDXUIVisibility.stop()
            assert(rightGraphic.color.a==1 and inventoryGraphic.color.a==1)
        """)

    def test_transparency_composes_with_auto_hide_and_native_alpha(self):
        self.check("""
            ruleset.inventory.transparency=50;ruleset.inventory.autoHide=true
            ruleset.inventory.idle=3;ruleset.inventory.revealHover=true
            step(0);assert(inventoryGraphic.color.a==.5)
            step(4);step(4.1);assert(math.abs(inventoryGraphic.color.a-.25)<.0001)
            step(4.3);assert(not inventoryGraphic.enabled)
            inventory.inside=true;step(5);step(5.3)
            assert(inventoryGraphic.enabled and inventoryGraphic.color.a==.5)
            inventoryGraphic.color.a=.8;step(6)
            assert(math.abs(inventoryGraphic.color.a-.4)<.0001)
            step(7,0,{});assert(math.abs(inventoryGraphic.color.a-.8)<.0001)
        """)

    def test_zero_transparency_does_not_own_alpha_and_cleanup_preserves_new_owner(self):
        self.check("""
            ruleset.inventory.transparency=0;ruleset.character.transparency=50
            step(0);assert(__RenoDXUIVisibility.fades[inventoryGraphic]==nil)
            charactersGraphic.color.a=.7
            __RenoDXUIVisibility.stop()
            assert(charactersGraphic.color.a==.7 and inventoryGraphic.color.a==1)
        """)

    def test_transparency_recreated_panel_restores_old_graphics(self):
        self.check("""
            for i,event in ipairs({'ON_UI_PANEL_OPENED','ON_UI_PANEL_CLOSED','ON_UI_PANEL_SHOW','ON_UI_PANEL_HIDE','ON_UI_CANVAS_SIZE_CHANGED'}) do MessageConst[event]=100+i end
            ruleset.PlayerHealth.transparency=50;step(0)
            hp2=node();hp2Graphic=graphic(hp2);panels[10].view.hpNode=hp2
            emit(MessageConst.ON_UI_PANEL_SHOW);step(1)
            assert(hpGraphic.color.a==1 and hp2Graphic.color.a==.5)
        """)

if __name__ == '__main__':
    unittest.main()
