"""Native player library/transport regressions. Requires lupa; no game process."""
from pathlib import Path
import re
import unittest
from lupa import LuaRuntime
ROOT=Path(__file__).resolve().parents[2]
def script(path):
    return re.search(r'R"lua\((.*?)\)lua"', (ROOT/path).read_text(encoding='utf-8-sig'),re.S)[1]
class FieldPlayerTests(unittest.TestCase):
    def setUp(self):
        self.lua=LuaRuntime(unpack_returned_tuples=True)
        self.lua.execute(script('audio/field_player_model.hpp'))
        self.lua.execute('''
        now=0;account='self';stopped={};muted=false;plays={};live={};own={{id='a',event='full_a',name='A',albumOrder=1,order=1},{id='b',event='full_b',name='B',albumOrder=1,order=2}}
        env={
         now=function()return now end,library=function()return account,own end,
         play=function(event)plays[#plays+1]=event;live[#plays]=true;return #plays end,
         stop=function(id)if stopFails then error('stop failed')end;stopped[#stopped+1]=id;live[id]=nil end,
         pause=function(id)paused=id end,resume=function(id)resumed=id end,
         mute=function()muted=true end,unmute=function()muted=false end,
         position=function(id)return live[id]and true or false,12345 end,
         seek=function(id,ms)seekId=id;seekMs=ms end,
        };model=RenoDXFieldPlayerModel.Create(env)
        model.refresh()
        ''')
    def test_restart_restores_song_queue_and_position(self):
        self.lua.execute("own[2].duration=180;model.play('b');model.source='favourites';model.poll();local saved=model.serialize();model.stop();model=RenoDXFieldPlayerModel.Create(env);model.restore(saved);model.refresh();assert(model.selected=='b' and model.source=='favourites' and model.resumePosition==10 and model.playing==0);now=2;model.poll();assert(model.playing~=0 and seekMs==10000)")
    def test_restart_keeps_paused_and_stopped_music_silent(self):
        self.lua.execute("own[1].duration=180;model.play('a');model.poll();model.toggle();local saved=model.serialize();model.stop();model=RenoDXFieldPlayerModel.Create(env);model.restore(saved);model.refresh();now=2;model.poll();assert(model.playing==0 and model.savedPosition==10);assert(model.toggle());model.poll();assert(seekMs==10000);model.stop();saved=model.serialize();model=RenoDXFieldPlayerModel.Create(env);model.restore(saved);model.refresh();now=4;model.poll();assert(model.playing==0 and not model.resumeAfterLoad and model.savedPosition==nil)")
    def test_restart_waits_for_library_and_rejects_locked_song(self):
        self.lua.execute("model.play('b');local saved=model.serialize();model.stop();model=RenoDXFieldPlayerModel.Create(env);model.restore(saved);own={};model.refresh();assert(model.restorePlayback and model.playing==0);own={{id='a',event='full_a',albumOrder=1,order=1}};model.refresh();now=2;model.poll();assert(model.playing==0 and not model.resumeAfterLoad)")
    def test_restart_does_not_resume_another_accounts_song(self):
        self.lua.execute("model.play('b');local saved=model.serialize();model.stop();account='other';model=RenoDXFieldPlayerModel.Create(env);model.restore(saved);model.refresh();now=2;model.poll();assert(model.playing==0 and not model.resumeAfterLoad)")
    def test_unknown_track_cannot_play(self):
        self.lua.execute("assert(not model.play('locked'));assert(#plays==0 and not muted)")
    def test_switch_stops_only_owned_playing_id(self):
        self.lua.execute("assert(model.play('a'));assert(model.play('b'));assert(stopped[1]==1 and model.playing==2 and #stopped==1)")
    def test_pause_and_resume_restore_background_music(self):
        self.lua.execute("model.play('a');model.toggle();assert(paused==1 and not muted and model.paused);model.toggle();assert(resumed==1 and muted and not model.paused);model.stop();assert(not muted and #stopped==1)")
    def test_revoked_unlock_stops_even_while_paused(self):
        self.lua.execute("model.play('a');model.toggle();own={own[2]};model.refresh();assert(model.playing==0 and not muted and model.selected=='b');assert(not model.play('a'))")
    def test_account_change_does_not_keep_previous_music(self):
        self.lua.execute("model.play('a');account='other';own={};model.refresh();assert(model.playing==0 and #model.tracks==0 and not muted)")
    def test_position_query_controls_progress(self):
        self.lua.execute("model.play('a');model.poll();assert(model.position==12.345);live[1]=nil;model.poll();assert(model.playing==0 and not muted)")
    def test_missing_audio_source_restores_music_after_grace(self):
        self.lua.execute("model.play('a');live[1]=nil;now=6;model.poll();assert(model.playing==0 and not muted)")
    def test_failed_stop_retains_owned_id_for_retry(self):
        self.lua.execute("model.play('a');stopFails=true;assert(not pcall(model.stop));assert(model.playing==1 and not muted);stopFails=false;model.stop();assert(model.playing==0 and stopped[1]==1)")
    def test_playlist_and_favourites_survive_restore_and_filter_unlocks(self):
        self.lua.execute("model.enqueue('b');model.enqueue('a');model.favourite('b');local saved=model.serialize();model.preferences={};model.restore(saved);model.account=nil;model.refresh();model.source='playlist';assert(model.collection()[1].id=='b');own={own[1]};model.refresh();assert(#model.collection()==1);model.source='favourites';assert(#model.collection()==0)")
    def test_playlist_end_and_repeat_modes(self):
        self.lua.execute("model.enqueue('a');model.enqueue('b');model.source='playlist';model.play('b');model.step(1,true);assert(model.playing==0);model.repeatMode=1;model.step(1,true);assert(model.selected=='a' and model.playing~=0);model.repeatMode=2;model.step(1,true);assert(model.selected=='a')")
    def test_shuffle_exhausts_queue_before_repeating(self):
        self.lua.execute("model.shuffle=true;model.play('a');model.step(1,true);assert(model.selected=='b');model.step(1,true);assert(model.playing==0);model.repeatMode=1;model.step(1,true);assert(model.playing~=0)")
    def test_full_track_end_advances_playlist(self):
        self.lua.execute("own[1].duration=13;model.play('a');model.poll();live[1]=nil;model.poll();assert(model.selected=='b' and model.playing==2)")
    def test_multiple_playlists_restore_independently(self):
        self.lua.execute("model.enqueue('a');model.createPlaylist('Travel');model.enqueue('b');local saved=model.serialize();model.preferences={};model.restore(saved);model.account=nil;model.refresh();assert(model.prefs.active==2);model.source='playlist';assert(model.collection()[1].id=='b');model.selectPlaylist(1);assert(model.collection()[1].id=='a')")
    def test_loading_resumes_only_previously_playing_music(self):
        self.lua.execute("model.play('a');model.setLoading(true);assert(model.playing==0 and not muted);now=30;model.poll();assert(#plays==1);model.setLoading(false);now=32;model.poll();assert(model.playing==2 and muted);model.toggle();model.setLoading(true);model.setLoading(false);now=34;model.poll();assert(model.playing==0 and #plays==2)")
    def test_manual_stop_cancels_loading_resume(self):
        self.lua.execute("model.play('a');model.setLoading(true);model.stop();model.setLoading(false);now=30;model.poll();assert(model.playing==0 and #plays==1)")
    def test_loading_retry_is_bounded(self):
        self.lua.execute("model.play('a');model.setLoading(true);model.setLoading(false);now=2;model.poll();live={};now=8;model.poll();assert(model.resumeAfterLoad=='a' and not muted);now=10;model.poll();live={};now=16;model.poll();now=18;model.poll();live={};now=24;model.poll();assert(not model.resumeAfterLoad and not muted and #plays==4)")
    def test_playlist_creation_requires_explicit_nonempty_name(self):
        self.lua.execute("for i=1,100 do assert(not model.createPlaylist('  '));model.refresh()end;assert(#model.prefs.lists==1);assert(model.createPlaylist('Journey'));assert(model.renamePlaylist(2,'Quiet hours'));assert(model.prefs.names[2]=='Quiet hours')")
    def test_named_playlists_roundtrip_and_delete(self):
        self.lua.execute("model.createPlaylist('\u65c5\u9014 | # ;');model.enqueue('a');model.createPlaylist('Night');model.enqueue('b');local saved=model.serialize();model.preferences={};model.restore(saved);model.account=nil;model.refresh();assert(model.prefs.names[2]=='\u65c5\u9014 | # ;');model.deletePlaylist(2);assert(model.prefs.active==2 and model.prefs.names[2]=='Night' and model.prefs.playlist[1]=='b');model.deletePlaylist(2);model.deletePlaylist(1);assert(#model.prefs.lists==1 and #model.prefs.playlist==0)")
    def test_seek_is_clamped_and_owns_only_live_track(self):
        self.lua.execute("own[1].duration=100;assert(not model.seek(40));model.play('a');model.poll();assert(model.seek(48));assert(seekId==1 and seekMs==48000);model.seek(-2);assert(seekMs==0);model.seek(200);assert(seekMs==99950);model.toggle();model.seek(30);assert(model.paused and seekMs==30000);own={own[2]};assert(not model.seek(1));assert(model.playing==0)")
    def test_map_resume_seeks_after_source_is_ready(self):
        self.lua.execute("own[1].duration=200;model.play('a');model.poll();model.setLoading(true);assert(model.resumePosition==12.345);model.setLoading(false);now=2;model.poll();assert(seekId==2 and seekMs==12345 and model.seekTarget==12.345)")
    def test_loading_retry_preserves_pending_position(self):
        self.lua.execute("model.play('a');model.poll();model.setLoading(true);model.setLoading(false);live={};now=2;model.poll();live={};model.pendingSeek=48;now=8;model.poll();assert(model.resumePosition==48);now=10;model.poll();assert(seekMs==48000 and seekId==3)")
    def test_rejected_seek_does_not_fake_progress_or_advance_track(self):
        self.lua.execute("own[1].duration=100;model.play('a');model.poll();model.seek(99.95);model.poll();assert(model.selected=='a' and model.position==12.345 and model.seekTarget);now=4;model.poll();assert(not model.seekTarget and model.diagnostic:find('Seek not honored'))")
    def test_dock_position_survives_restore(self):
        self.lua.execute("model.dock={x=.275,y=.81};local saved=model.serialize();model.dock=nil;model.restore(saved);assert(model.dock.x==.275 and model.dock.y==.81)")
    def test_loading_does_not_discard_resume_when_library_temporarily_absent(self):
        self.lua.execute("model.play('a');model.poll();model.setLoading(true);account=nil;model.refresh();assert(model.resumeAfterLoad=='a' and model.resumePosition==12.345);model.setLoading(false);now=2;model.poll();assert(model.resumeAfterLoad=='a');account='self';now=4;model.poll();assert(seekMs==12345)")
    def test_native_adapter_uses_self_collection_and_full_event(self):
        self.lua.execute('''
        translations={};SELF={};calls={};
        CS={UnityEngine={Time={unscaledTime=0}},Beyond={Gameplay={SpaceshipEnums={SpaceshipDataType={Self=SELF}}},Audio={AudioCallbackType={AU_EnableGetMusicPlayPosition=1},AudioAdapter={
         SeekOnEvent=function(event,ms,marker,id)assert(event=='au_music_dijiang_player_play' and id==41 and not marker);calls.seek=ms end,
         TryGetMusicPlayingPosition=function(id,extrapolate)assert(id==41 and extrapolate);return true,1000 end,
         PostEvent=function(event,flags,callback,cookie)
          if event=='full_owned' then assert(flags==nil);calls.selected=true;return 40 end
          assert(event=='au_music_dijiang_player_play' and flags==1 and calls.selected);return 41
         end,
         StopByPlayingId=function(id)assert(id==41 or id==40);calls.stop=true end,
         PauseByPlayingId=function(id)assert(id==41)end,ResumeByPlayingId=function(id)assert(id==41)end}}}}
        GameInstance={player={roleId='self',spaceship={GetUnlockMusicIds=function(self,kind)assert(kind==SELF);return {Count=1,[0]='owned'}end}},audioManager={music={MuteMusic=function(self,id)assert(id=='RenoDX.FieldPlayer');calls.mute=true end,UnmuteMusic=function(self,id)assert(id=='RenoDX.FieldPlayer');calls.unmute=true end}}}
        local data={owned={musicEvent='full_owned',musicEventSample='preview_only',albumId='album',duration=149,order=1}}
        Tables={spaceshipMusicTable={TryGetValue=function(self,id)return data[id]~=nil,data[id]end},itemTable={TryGetValue=function(self,id)return id=='owned',{name='Owned'}end},spaceshipAlbumTable={TryGetValue=function()return true,{albumName='Album',icon='cover',order=1}end}}
        UIManager={};LuaUpdate={Add=function(self,kind,fn)calls.tick=fn;return fn end,Remove=function()end}
        ''')
        result=self.lua.execute(script('audio/field_player_script.hpp'))
        self.assertEqual(result,(True,None))
        self.lua.execute("local s=__RenoDXFieldPlayer;assert(#s.model.tracks==1);assert(not s.model.play('locked'));assert(s.model.play('owned'));s.model.poll();assert(s.model.position==1);s.destroy();assert(calls.stop and calls.unmute and not __RenoDXFieldPlayer)")
        # Exercise actual view construction/tick against a small Unity object fixture.
        self.lua.execute('''
        typeof=function(v)return v end;IsNull=function(v)return v==nil end
        local U=CS.UnityEngine
        U.Vector2=function(x,y)return {x=x,y=y}end;U.Vector3=function(x,y,z)return {x=x,y=y,z=z}end
        U.Rect=function(x,y,w,h)return {x=x,y=y,width=w,height=h}end
        U.Color=function(r,g,b,a)return {r=r,g=g,b=b,a=a}end
        local function component(owner)
         local c={gameObject=owner,transform=owner.transform,rect={width=1920,height=1080,xMin=0,yMax=0},alpha=1,interactable=true,Select=function()end,ActivateInputField=function()end,DeactivateInputField=function()end}
         c.SetParent=function(self,parent)self.parent=parent end
         c.onClick={AddListener=function(self,fn)self.fn=fn end,Invoke=function(self)self.fn()end}
         return c
        end
        U.GameObject=function()
         local o={layer=1,activeInHierarchy=true}
         o.transform=component(o)
         o.AddComponent=function(self,kind)local c=component(self);if kind==U.RectTransform then self.transform=c;c.transform=c end;return c end
         o.SetActive=function(self,v)self.activeInHierarchy=v end
         return o
        end
        U.Object={Destroy=function()end};U.Texture2D=function()return {}end
        U.TextureFormat={RGBA32=1};U.ImageConversion={LoadImage=function()end}
        U.UI={RawImage=1,Image=2,Button=3,RectMask2D=4};U.CanvasGroup=5;U.RectTransform=6
        CS.TMPro={TextMeshProUGUI=1,TextAlignmentOptions={Center=1,MidlineRight=2},TextOverflowModes={Ellipsis=1}}
        CS.System={Convert={FromBase64String=function()return ''end}}
        PanelId={MainHud=1,UIDPanel=2,TemporaryEmptyFreezeWorld=3};UIConst={UI_SPRITE_SPACESHIP_MUSIC_PLAYER='art'}
        UIManager.m_openedPanels={[1]={view={panelCanvas=U.GameObject()},LoadSprite=function()return {}end},[2]={view={text={font=1,fontSharedMaterial=2}}}}
        InputManager={cursorVisible=true,GetMouseButton=function()return false end};UIUtils={IsPhaseLevelOnTop=function()return true end,isScreenPosInRectTransform=function()return false end}
        UIManager.IsOpen=function(self,id)return self.m_openedPanels[id]~=nil end
        UIManager.Open=function(self,id)assert(id==3);local host={view={panelCanvas=U.GameObject()},ChangePanelCfg=function(self,key,value)assert(key=='blockKeyboardEvent' and value);calls.blockKeys=true end};self.m_openedPanels[id]=host;return host end
        UIManager.Close=function(self,id)assert(id==3);self.m_openedPanels[id]=nil;calls.blockKeys=false end
        InputManagerInst={SetCursorShowRequest=function(self,id,on)assert(id=='RenoDX.FieldPlayer.Editor');calls.cursor=on;InputManager.cursorVisible=on end,GetKeyDown=function()return escapePressed end}
        MessageConst={TOGGLE_LEVEL_CAMERA_MOVE=1};Notify=function(event,args)assert(args[1]=='RenoDX.FieldPlayer.Editor');calls.camera=args[2]end
        CS.Beyond.Input={KeyboardKeyCode={EscapeOnly=1}}
        U.Time.unscaledDeltaTime=.016;backdropAsset=''
        ''')
        self.lua.execute(script('ui/native_menu/unity.hpp'))
        self.assertEqual(self.lua.execute(script('audio/field_player_script.hpp')),(True,None))
        self.lua.execute("""
        local s=__RenoDXFieldPlayer;s.tick();assert(not s.error,s.error)
        assert(s.compact.activeInHierarchy and not s.full.activeInHierarchy)
        s.expanded=true;s.tick();assert(not s.error,s.error);assert(s.full.activeInHierarchy)
        s.group.alpha=1
        for i=1,20 do s.miniButtons[8].button.onClick:Invoke()end
        assert(s.editing and #s.model.prefs.lists==1,'Opening the editor must never create playlists')
        s.tick();assert(not s.error,s.error);assert(calls.cursor and not calls.camera and s.editing and calls.blockKeys and s.rect.parent==s.editHost.view.panelCanvas.transform);s.group.alpha=1;s.nameInput.text='Travel'
        s.nameLabel.ForceMeshUpdate=function()end
        s.nameLabel.textInfo={characterCount=2,characterInfo={[0]={origin=0,xAdvance=9,ascender=-12,descender=-29},[1]={origin=9,xAdvance=18,ascender=-12,descender=-29}}}
        s.nameInput.isFocused=true;s.nameInput.caretPosition=2;s.tick();assert(not s.error,s.error)
        assert(s.nameCaretRect.anchoredPosition.x==18 and s.nameCaretRect.anchoredPosition.y==-12 and s.nameCaretRect.sizeDelta.y==17,'Caret must follow the text glyph baseline')
        s.nameInput.caretPosition=0;s.tick();assert(s.nameCaretRect.anchoredPosition.x==0)
        s.nameInput.isFocused=false;s.group.alpha=1
        local save;for _,b in ipairs(s.buttons)do if b.visual==s.saveName.transform.parent then save=b.button end end
        assert(save);save.onClick:Invoke();save.onClick:Invoke()
        assert(#s.model.prefs.lists==2 and s.model.prefs.names[2]=='Travel','Repeated activation must create only once')
        assert(not calls.cursor and calls.camera and not s.editing and not calls.blockKeys);InputManager.cursorVisible=true
        s.miniButtons[8].button.onClick:Invoke();escapePressed=true;s.tick();escapePressed=false;assert(not calls.cursor and calls.camera and not s.editing and not calls.blockKeys);InputManager.cursorVisible=true
        s.model.play('owned');s.model.poll();s.model.seek(48);assert(calls.seek==48000)
        s.tick();assert(not s.error,s.error);assert(s.time.text=='00:01 / 02:29');assert(s.miniProgress.sizeDelta.x>0)
        s.alpha=1;InputManager.mousePosition={x=750,y=-96};InputManager.GetMouseButton=function()return mouseDown==true end
        UIUtils.isScreenPosInRectTransform=function()return true end;UIUtils.screenPointToUI=function(point)return point end
        mouseDown=true;s.tick();InputManager.mousePosition={x=1100,y=-240};s.tick();assert(s.model.dock and s.model.dock.x>0.5)
        InputManager.mousePosition={x=100000,y=-100000};s.tick();assert(s.model.dock.x<=1 and s.model.dock.y<=1)
        mouseDown=false;s.tick();assert(not s.dragging)
        InputManager.cursorVisible=false;s.tick();assert(not s.expanded and s.compact.activeInHierarchy)
        -- Compact dragging reaches every edge, even with a centered HUD canvas.
        InputManager.cursorVisible=true;s.expanded=false;s.height=96;s.alpha=1
        s.parent.rect.xMin=-960;s.parent.rect.yMax=540
        for _,point in ipairs({{x=100000,y=-100000},{x=-100000,y=100000}})do
         mouseDown=false;s.tick();InputManager.mousePosition={x=s.parent.rect.xMin+s.rect.anchoredPosition.x,y=s.parent.rect.yMax+s.rect.anchoredPosition.y}
         mouseDown=true;s.tick();InputManager.mousePosition=point;s.tick();assert(not s.error,s.error)
         local right=point.x>0
         assert(math.abs(s.rect.anchoredPosition.x-(right and 1488 or 12))<.001)
         assert(math.abs(s.rect.anchoredPosition.y+(right and 972 or 12))<.001)
         mouseDown=false;s.tick()
        end
        s.model.dock={x=1,y=1};s.expanded=true;s.height=644;s.tick()
        assert(s.rect.anchoredPosition.y==-424 and s.model.dock.y==1,'Expansion must stay visible without overwriting the compact dock')
        s.expanded=false;s.height=96;s.tick();assert(s.rect.anchoredPosition.y==-972)
        s.model.dock.y=800/972;s.expanded=true;s.height=644;s.tick()
        assert(math.abs(s.rect.anchoredPosition.y+252)<.001,'Overflowing playlist must expand upward from the mini player bottom, not the screen bottom')
        s.model.dock.y=96/972;s.tick();assert(math.abs(s.rect.anchoredPosition.y+96)<.001,'Playlist near the top must expand downward')
        s.expanded=true;s.listPicker=false;s.model.source='playlist';s.tick()
        assert(s.playlistsBack.transform.parent.gameObject.activeInHierarchy)
        for _,b in ipairs(s.buttons)do if b.visual==s.playlistsBack.transform.parent then b.button.onClick:Invoke()end end
        s.tick();assert(s.listPicker and not s.playlistsBack.transform.parent.gameObject.activeInHierarchy)

        """)
        self.lua.execute("GameInstance.audioManager.music={MuteMusic=function()end,UnmuteMusic=function()end}")
        self.assertEqual(self.lua.execute(script('audio/field_player.hpp')),(False,None))
        self.lua.execute("assert(__RenoDXFieldPlayerTransfer.position==1 and not __RenoDXFieldPlayer)")
        self.assertEqual(self.lua.execute(script('audio/field_player_script.hpp')),(True,None))
        self.lua.execute("local s=__RenoDXFieldPlayer;assert(s.model.resumeAfterLoad=='owned' and s.model.resumePosition==1);CS.UnityEngine.Time.unscaledTime=2;s.model.poll();assert(calls.seek==1000 and s.model.prefs.names[2]=='Travel')")
        self.lua.execute("""
        local s=__RenoDXFieldPlayer;s.updated=2;s.tick();assert(not s.error,s.error)
        InputManager.cursorVisible=true;UIUtils.isScreenPosInRectTransform=function()return false end
        s.alpha=1;s.lastInteraction=-20;s.options={autoHide=true,idleSeconds=3,revealHover=true}
        s.tick();assert(not s.error,s.error);assert(s.alpha<1 and s.model.playing==41 and not s.group.interactable)
        local faded=s.alpha;UIUtils.isScreenPosInRectTransform=function()return true end
        s.tick();assert(s.alpha>faded and s.lastInteraction==2)
        s.options.hidden=true;s.alpha=1;s.tick();assert(s.alpha<1 and s.model.playing==41)
        Utils={isInFight=function()return true end,isInFactoryMode=function()return true end,isInSpaceShip=function()return true end,isInDungeon=function()return true end}
        for _,key in ipairs({'hideCombat','hideAic','hideDijiang','hideOutside'})do
         s.options={[key]=true};s.alpha=1;s.tick();assert(not s.error,s.error);assert(s.alpha<1 and s.model.playing==41,key)
        end
        s.options={};s.alpha=1;s.tick();assert(s.alpha==1)
        s.destroy()
        """)

if __name__=='__main__':unittest.main()
