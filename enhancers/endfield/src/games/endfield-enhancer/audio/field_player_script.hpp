#pragma once
namespace endfield::field_player {
inline constexpr char kViewScript[] = R"lua(
local ok,ready=pcall(function()
 local U=CS.UnityEngine
 local function decode(v)return(v:gsub('%x%x',function(p)return string.char(tonumber(p,16))end))end
 local dict={};for k,v in pairs(translations)do dict[decode(k)]=decode(v)end
 local s=rawget(_G,'__RenoDXFieldPlayer')
 if s then s.updated=U.Time.unscaledTime;s.dictionary=dict;return true end
 if not GameInstance or not GameInstance.player or not GameInstance.player.spaceship or not GameInstance.audioManager then return false end
 if not UIManager or not LuaUpdate or not Tables then return false end
 local music=GameInstance.audioManager.music
 local A=CS.Beyond.Audio.AudioAdapter
 if not music or not A or not A.TryGetMusicPlayingPosition then return false end
 s={music=music,updated=U.Time.unscaledTime,dictionary=dict,options=playerOptions or {},expanded=false,page=0,buttons={},alpha=0}
 _G.__RenoDXFieldPlayer=s
 s.model=RenoDXFieldPlayerModel.Create({
  now=function()return U.Time.unscaledTime end,
  library=function()
   local player=GameInstance.player
   if not player or not player.spaceship then return nil,{} end
   local tracks={}
   local ids=player.spaceship:GetUnlockMusicIds(CS.Beyond.Gameplay.SpaceshipEnums.SpaceshipDataType.Self)
   if ids then for i=0,ids.Count-1 do
    local id=ids[i]
    local found,data=Tables.spaceshipMusicTable:TryGetValue(id)
    local hasItem,item=Tables.itemTable:TryGetValue(id)
    if found and hasItem then
     local hasAlbum,album=Tables.spaceshipAlbumTable:TryGetValue(data.albumId)
     tracks[#tracks+1]={id=id,event=data.musicEvent,name=item.name,duration=data.duration,order=data.order,
      album=hasAlbum and album.albumName or '',icon=hasAlbum and album.icon or '',albumOrder=hasAlbum and album.order or 0}
    end
   end end
   return tostring(player.roleId),tracks
  end,
  play=function(event)
   -- Native capture: the table event selects a song; this separate event owns
   -- the audible music segment. Never stop the room player's global event.
   s.selectionId=A.PostEvent(event)
   local posted,id=pcall(A.PostEvent,'au_music_dijiang_player_play',CS.Beyond.Audio.AudioCallbackType.AU_EnableGetMusicPlayPosition,nil,nil)
   if not posted or not id or id==0 then
    if s.selectionId and s.selectionId~=0 then A.StopByPlayingId(s.selectionId,0)end
    s.selectionId=nil
    error(posted and 'Phonograph playback could not start' or tostring(id))
   end
   return id
  end,
  stop=function(id)
   A.StopByPlayingId(id,150)
   if s.selectionId and s.selectionId~=0 then A.StopByPlayingId(s.selectionId,0)end
   s.selectionId=nil
  end,
  pause=function(id)A.PauseByPlayingId(id,100)end,
  resume=function(id)A.ResumeByPlayingId(id,100)end,
  mute=function()music:MuteMusic('RenoDX.FieldPlayer',false,false,false)end,
  unmute=function()music:UnmuteMusic('RenoDX.FieldPlayer')end,
  seek=function(id,ms)A.SeekOnEvent('au_music_dijiang_player_play',ms,false,id)end,
  position=function(id)return A.TryGetMusicPlayingPosition(id,true)end,
 })
 local m=s.model
 local transfer=rawget(_G,'__RenoDXFieldPlayerTransfer');_G.__RenoDXFieldPlayerTransfer=nil
 m.restore(transfer and transfer.preferences or playerSaved)
 s.endEdit=function()
  s.editing=false;s.focusName=nil
  if s.nameInput and not IsNull(s.nameInput)then s.nameInput:DeactivateInputField()end
  if s.editHost then
   if s.root and not IsNull(s.root)and s.parent and not IsNull(s.parent)then s.rect:SetParent(s.parent,false)end
   if UIManager.m_openedPanels[PanelId.TemporaryEmptyFreezeWorld]==s.editHost then UIManager:Close(PanelId.TemporaryEmptyFreezeWorld)end
   s.editHost=nil
  end
  if s.editCursor then InputManagerInst:SetCursorShowRequest('RenoDX.FieldPlayer.Editor',false);s.editCursor=nil end
  if s.editCamera then Notify(MessageConst.TOGGLE_LEVEL_CAMERA_MOVE,{'RenoDX.FieldPlayer.Editor',true});s.editCamera=nil end
 end
 s.destroy=function()
  s.endEdit()
  local stopped,why=pcall(m.stop)
  if not stopped then error(why)end
  if s.tick then LuaUpdate:Remove(s.tick);s.tick=nil end
  if s.root and not IsNull(s.root) then U.Object.Destroy(s.root)end
  if s.backdropTexture then U.Object.Destroy(s.backdropTexture);s.backdropTexture=nil end
  if s.controlTexture then U.Object.Destroy(s.controlTexture);s.controlTexture=nil end
  _G.__RenoDXFieldPlayer=nil
 end
 local function safe(action)
  return function()
   if not s.group or s.group.alpha<.99 or not InputManager.cursorVisible or not UIUtils.IsPhaseLevelOnTop() then return end
   local worked,why=pcall(action)
   if not worked then pcall(s.endEdit);pcall(m.stop);m.status='Playback unavailable';m.error=tostring(why)end
   if m.error then s.error=m.error end
   s.dirty=true
  end
 end
 local function playlistName(index)
  return m.prefs.names[index]or (s.dictionary['Playlist']or 'Playlist')..' '..index
 end
 local function editPlaylist(index)
  if not s.editHost then
   -- Own a modal input layer: cursor visibility alone does not consume shortcuts.
   if UIManager:IsOpen(PanelId.TemporaryEmptyFreezeWorld)then return end
   s.editHost=UIManager:Open(PanelId.TemporaryEmptyFreezeWorld)
   if not s.editHost then return end
   s.editHost:ChangePanelCfg('blockKeyboardEvent',true)
   s.rect:SetParent(s.editHost.view.panelCanvas.transform,false)
  end
  s.editCursor=true;InputManagerInst:SetCursorShowRequest('RenoDX.FieldPlayer.Editor',true)
  s.editCamera=true;Notify(MessageConst.TOGGLE_LEVEL_CAMERA_MOVE,{'RenoDX.FieldPlayer.Editor',false})
  s.focusName=true;s.editAccount=m.account
  s.editorIndex=index;s.editing=true;s.expanded=true;s.listPicker=false;s.page=0
  if s.nameInput then s.nameInput.text=index and playlistName(index)or ''end
 end
 local function build(hud,uid)
  local function tr(v)return s.dictionary[v]or v end
  if s.root and not IsNull(s.root)then U.Object.Destroy(s.root)end
  s.buttons={};s.font=uid.view.text.font;s.material=uid.view.text.fontSharedMaterial
  s.parent=hud.view.panelCanvas.transform
  s.ui=RenoDXUnityUI.Create(s)
  local ui=s.ui;local C=U.Color
  s.root,s.rect=ui.rect('RenoDX.FieldPlayer',s.parent,38,350,420,246)
  s.group=s.root:AddComponent(typeof(U.CanvasGroup));s.group.alpha=0
  s.root:AddComponent(typeof(U.UI.RectMask2D))
  if not s.backdropTexture then
   s.backdropTexture=U.Texture2D(2,2,U.TextureFormat.RGBA32,false)
   U.ImageConversion.LoadImage(s.backdropTexture,CS.System.Convert.FromBase64String(backdropAsset))
  end
  local function backdrop(parent,height)
   local o=ui.rect('Soft backdrop',parent,0,0,420,height)
   local image=o:AddComponent(typeof(U.UI.RawImage));image.texture=s.backdropTexture;image.raycastTarget=false
  end
  local compact,compactRect=ui.rect('Now playing dock',s.rect,0,0,420,96);s.compact=compact
  backdrop(compactRect,96)
  local _,_,indicator=ui.image(compactRect,20,14,4,18,C(1,.94,0,1));s.indicator=indicator
  ui.image(compactRect,28,14,4,18,C(.94,.94,.91,.55))
  ui.image(compactRect,36,14,4,18,C(.94,.94,.91,.3))
  s.miniDrag=ui.button(compactRect,8,4,38,32,'',function()end)
  -- Fine transport rules retain the game's open HUD composition.
  ui.image(compactRect,54,33,354,1,C(.9,.9,.87,.4))
  local _,miniProgress=ui.image(compactRect,54,84,0,2,C(1,.94,0,1));s.miniProgress=miniProgress
  ui.image(compactRect,54,83,354,1,C(.9,.9,.87,.35))
  if not s.controlTexture then
   s.controlTexture=U.Texture2D(2,2,U.TextureFormat.RGBA32,false)
   U.ImageConversion.LoadImage(s.controlTexture,CS.System.Convert.FromBase64String(controlAsset))
  end
  s.miniButtons={}
  local function mini(x,index,label,action)
   local o,r=ui.rect('Transport',compactRect,x,37,30,30)
   local icon=o:AddComponent(typeof(U.UI.RawImage));icon.texture=s.controlTexture;icon.uvRect=U.Rect(index/10,0,.1,1);icon.raycastTarget=false
   local button=ui.button(compactRect,x-3,34,36,36,'',safe(action))
   s.miniButtons[#s.miniButtons+1]={button=button,label=label,icon=icon}
   return icon
  end
  s.compactTitle=ui.text(compactRect,54,4,230,25,'',16,C(.97,.97,.94,1))
  s.compactTitle.enableWordWrapping=false;s.compactTitle.overflowMode=CS.TMPro.TextOverflowModes.Ellipsis
  ui.button(compactRect,54,0,230,32,'',safe(function()s.listPicker=false;s.expanded=true end))
  s.miniLists=ui.text(compactRect,291,6,117,23,'',12,C(.87,.87,.84,1));s.miniLists.alignment=CS.TMPro.TextAlignmentOptions.MidlineRight
  s.miniLists.enableWordWrapping=false;s.miniLists.overflowMode=CS.TMPro.TextOverflowModes.Ellipsis
  ui.button(compactRect,287,0,125,32,'',safe(function()s.listPicker=true;s.page=0;s.expanded=true end))
  mini(54,0,tr('Previous'),function()m.step(-1)end)
  s.compactPlay=mini(94,1,tr('Play / Pause'),function()m.toggle()end)
  mini(134,3,tr('Next'),function()m.step(1)end)
  s.miniShuffle=mini(184,4,tr('Shuffle'),function()m.shuffle=not m.shuffle;m.prefs.shuffle=m.shuffle end)
  s.miniRepeat=mini(224,5,tr('Repeat'),function()m.repeatMode=(m.repeatMode+1)%3;m.prefs.repeatMode=m.repeatMode end)
  s.repeatOne=ui.text(compactRect,247,53,12,14,'1',10,C(1,.94,0,1))
  mini(274,6,tr('Songs'),function()s.listPicker=false;s.expanded=true end)
  mini(314,7,tr('Select a playlist'),function()s.listPicker=true;s.page=0;s.expanded=true end)
  mini(354,8,tr('New list'),function()editPlaylist(nil)end)
  s.miniFavorite=mini(386,9,tr('Favorites'),function()if m.selected then m.favourite(m.selected)end end)
  s.compactStatus=ui.text(compactRect,54,65,354,14,'',10,C(.8,.8,.77,.85))
  local full,fullRect=ui.rect('Phonograph deck',s.rect,0,0,420,644);s.full=full
  backdrop(fullRect,644)
  local panelRect=s.rect;s.rect=fullRect
  s.fullDrag=ui.button(fullRect,12,0,356,36,'',function()end)
  ui.text(s.rect,16,7,345,24,'// '..tr('FIELD PLAYER MK-I'),16,C(.97,.97,.94,1))
  ui.image(s.rect,16,36,388,1,C(.9,.9,.87,.45))
  ui.image(s.rect,16,36,48,2,C(1,.94,0,1))
  local function control(x,y,w,label,action,accent)
   local _,r=ui.rect('Player control',s.rect,x,y,w,28)
   local t=ui.text(r,0,0,w,28,label,13,accent and C(1,.94,0,1)or C(.96,.96,.93,1));t.alignment=CS.TMPro.TextAlignmentOptions.Center
   ui.button(r,0,0,w,28,'',safe(action));s.buttons[#s.buttons].visual=r
   return t
  end
  s.expand=control(380,4,30,'+',function()s.expanded=not s.expanded;if not s.expanded then s.endEdit()end end)
  local _,_,signal=ui.image(s.rect,16,132,4,18,C(1,.94,0,1));s.fullIndicator=signal
  ui.text(s.rect,25,126,50,28,'//',20,C(.94,.94,.91,.6))
  local _,_,cover=ui.image(s.rect,16,55,48,48,C(.15,.15,.13,1));s.cover=cover;s.cover.preserveAspect=true
  s.album=ui.text(s.rect,80,53,324,23,'',12,C(.72,.71,.66,1))
  s.title=ui.text(s.rect,80,80,324,54,'',21,C(.94,.93,.89,1))
  s.title.enableWordWrapping=true
  s.title.overflowMode=CS.TMPro.TextOverflowModes.Ellipsis
  s.status=ui.text(s.rect,80,145,160,18,'',11,C(.72,.71,.66,1))
  s.time=ui.text(s.rect,278,154,126,18,'',12,C(.85,.84,.79,1));s.time.alignment=CS.TMPro.TextAlignmentOptions.MidlineRight
  ui.image(s.rect,16,184,388,2,C(.28,.28,.25,1))
  local _,progress=ui.image(s.rect,16,184,0,2,C(1,.94,0,1));s.progress=progress
  control(16,200,34,'|<',function()m.step(-1)end)
  s.play=control(56,200,64,tr('Play'),function()m.toggle()end,true)
  control(126,200,48,tr('Stop'),function()m.stop()end)
  control(180,200,34,'>|',function()m.step(1)end)
  s.shuffle=control(226,200,80,tr('Shuffle'),function()m.shuffle=not m.shuffle;m.prefs.shuffle=m.shuffle end)
  s.repeatButton=control(312,200,92,tr('Repeat off'),function()m.repeatMode=(m.repeatMode+1)%3;m.prefs.repeatMode=m.repeatMode end)
  ui.image(s.rect,16,246,388,1,C(.43,.42,.37,1))
  s.tabs={}
  for i,tab in ipairs({{'all',tr('Collection')},{'favourites',tr('Favorites')},{'playlist',tr('Playlist')}})do
   s.tabs[i]={id=tab[1],text=control(16+(i-1)*132,259,124,tab[2],function()s.endEdit();m.source=tab[1];m.played={};s.page=0;s.listPicker=tab[1]=='playlist' end)}
  end
  s.playlistsBack=control(16,291,100,tr('< Playlists'),function()s.endEdit();s.listPicker=true;s.page=0 end)
  s.library=ui.text(s.rect,124,291,280,23,'',12,C(.67,.66,.61,1))
  s.library.enableWordWrapping=false;s.library.overflowMode=CS.TMPro.TextOverflowModes.Ellipsis
  s.rows={}
  for i=1,6 do
   local y=326+(i-1)*42
   local _,_,surface=ui.image(s.rect,16,y,388,39,C(.12,.12,.105,.9))
   local title=ui.text(s.rect,25,y+2,289,21,'',16,C(.94,.94,.93,1));title.enableWordWrapping=false;title.overflowMode=CS.TMPro.TextOverflowModes.Ellipsis
   local album=ui.text(s.rect,25,y+23,289,15,'',11,C(.57,.59,.65,1))
   local row={title=title,album=album,surface=surface}
   row.button=ui.button(s.rect,16,y,300,39,'',safe(function()
    if row.playlistIndex then m.selectPlaylist(row.playlistIndex);s.listPicker=false;s.page=0
    elseif row.id then m.play(row.id)end
   end))
   row.fav=control(322,y+5,32,'*',function()if row.id then m.favourite(row.id)end end)
   row.add=control(364,y+5,32,'+',function()if row.id then m.enqueue(row.id)end end)
   s.rows[i]=row
  end
  s.management={}
  s.management[1]=control(16,572,82,tr('New list'),function()editPlaylist(nil)end)
  s.management[2]=control(104,572,82,tr('Rename'),function()editPlaylist(m.prefs.active)end)
  s.management[3]=control(192,572,92,tr('Delete'),function()
   if s.deleteConfirm==m.prefs.active then m.deletePlaylist(m.prefs.active);s.deleteConfirm=nil;s.page=0
   else s.deleteConfirm=m.prefs.active end
  end)
  s.management[4]=control(290,572,114,tr('Add songs'),function()m.source='all';s.listPicker=false;s.page=0 end)
  local editor,editorRect=ui.rect('Playlist editor',s.rect,16,322,388,240);s.editor=editor
  ui.text(editorRect,8,8,370,25,tr('Playlist name'),16,C(.97,.97,.94,1))
  local input,inputRect,inputImage=ui.image(editorRect,8,45,370,38,C(.06,.07,.08,.85));input:SetActive(false);inputImage.raycastTarget=true
  local _,viewport=ui.rect('Name viewport',inputRect,8,0,354,38);viewport.gameObject:AddComponent(typeof(U.UI.RectMask2D))
  local nameLabel=ui.text(viewport,0,0,354,38,'',16,C(.97,.97,.94,1));s.nameLabel=nameLabel;nameLabel.alignment=CS.TMPro.TextAlignmentOptions.MidlineLeft
  s.nameInput=input:AddComponent(typeof(CS.TMPro.TMP_InputField));s.nameInput.textComponent=nameLabel;s.nameInput.textViewport=viewport;s.nameInput.targetGraphic=inputImage
  s.nameInput.characterLimit=48;s.nameInput.customCaretColor=true;s.nameInput.caretColor=C(1,.94,0,1);s.nameInput.caretWidth=0;s.nameInput.caretBlinkRate=0
  s.nameCaret,s.nameCaretRect=ui.image(nameLabel.transform,0,11,2,16,C(1,.94,0,1));s.nameCaret:SetActive(false)
  s.nameInput.text=s.editorIndex and playlistName(s.editorIndex)or '';input:SetActive(true)
  local savedRect=s.rect;s.rect=editorRect
  s.saveName=control(8,100,176,tr('Create'),function()
   if not s.editing then return end
   local saved=s.editorIndex and m.renamePlaylist(s.editorIndex,s.nameInput.text)or (not s.editorIndex and m.createPlaylist(s.nameInput.text))
   if saved then s.endEdit();s.listPicker=false;m.source='playlist';s.page=0 end
  end,true)
  control(202,100,176,tr('Cancel'),function()s.endEdit();s.listPicker=true end)
  s.rect=savedRect
  control(16,604,36,'<',function()s.page=math.max(0,s.page-1)end)
  s.pages=ui.text(s.rect,65,607,288,22,'',13,C(.64,.66,.7,1));s.pages.alignment=CS.TMPro.TextAlignmentOptions.Center
  control(368,604,36,'>',function()s.page=math.min(math.max(0,math.ceil((s.listPicker and #m.prefs.lists or #m.collection())/6)-1),s.page+1)end)
  s.rect=panelRect
  if s.editHost then s.rect:SetParent(s.editHost.view.panelCanvas.transform,false)end
  s.art=nil;s.dirty=true;s.alpha=0;s.height=96;s.lastInteraction=U.Time.unscaledTime
 end
 local function render(hud)
  local tr=function(v)return s.dictionary[v]or v end
  local track=m.byId[m.selected]
  local queue=m.collection()
  if s.listPicker then queue={};for i in ipairs(m.prefs.lists)do queue[#queue+1]={playlistIndex=i,name=playlistName(i),album=tostring(#m.prefs.lists[i])..' '..tr('Songs')}end end
  s.page=math.min(s.page,math.max(0,math.ceil(#queue/6)-1))
  s.title.text=track and track.name or tr('No unlocked music')
  s.album.text=track and track.album or tr('Collect music at the Phonograph')
  s.play.text=m.playing==0 and tr('Play')or m.paused and tr('Resume')or tr('Pause')
  s.expand.text=s.expanded and '-' or '+'
  s.playlistsBack.transform.parent.gameObject:SetActive(not s.editing and not s.listPicker and m.source=='playlist')
  s.library.transform.anchoredPosition=U.Vector2(not s.editing and not s.listPicker and m.source=='playlist'and 124 or 16,-291)
  s.library.text=s.editing and tr('Name the playlist, then select Create or Save')or s.listPicker and tr('Select a playlist')or tr('+ / - Edit playlist')..': '..playlistName(m.prefs.active)
  s.editor:SetActive(s.editing==true)
  if s.editing and s.focusName then s.nameInput:Select();s.nameInput:ActivateInputField();s.focusName=nil end
  if s.editing and s.nameInput.isFocused then
   s.nameLabel:ForceMeshUpdate()
   local info=s.nameLabel.textInfo;local position=s.nameInput.caretPosition or 0
   local x,top,bottom=0,-11,-27
   if info.characterCount>0 then
    local character=info.characterInfo[math.max(0,math.min(position-1,info.characterCount-1))]
    x=position==0 and character.origin or character.xAdvance;top=character.ascender;bottom=character.descender
   end
   if position~=s.lastCaret then s.lastCaret=position;s.caretBlink=U.Time.unscaledTime end
   s.nameCaretRect.anchoredPosition=U.Vector2(x,top);s.nameCaretRect.sizeDelta=U.Vector2(2,math.max(16,top-bottom))
   s.nameCaret:SetActive((U.Time.unscaledTime-(s.caretBlink or 0))%1.1<.55)
  else s.nameCaret:SetActive(false)end
  s.saveName.text=s.editorIndex and tr('Save')or tr('Create')
  s.management[3].text=s.deleteConfirm==m.prefs.active and tr('Confirm')or tr('Delete')
  for _,label in ipairs(s.management)do label.transform.parent.gameObject:SetActive(not s.editing)end
  s.pages.text=tostring(s.page+1)..' / '..tostring(math.max(1,math.ceil(#queue/6)))
  s.shuffle.text=tr('Shuffle')..(m.shuffle and ' +'or '')
  s.repeatButton.text=m.repeatMode==0 and tr('Repeat off')or m.repeatMode==1 and tr('Repeat all')or tr('Repeat one')
  s.miniShuffle.color=m.shuffle and U.Color(1,.94,0,1)or U.Color(.94,.94,.91,1)
  s.miniRepeat.color=m.repeatMode~=0 and U.Color(1,.94,0,1)or U.Color(.94,.94,.91,1)
  s.repeatOne.text=m.repeatMode==2 and '1'or ''
  s.miniFavorite.color=m.selected and m.prefs.favourites[m.selected]and U.Color(1,.94,0,1)or U.Color(.94,.94,.91,1)
  s.miniLists.text=playlistName(m.prefs.active)
  for _,tab in ipairs(s.tabs)do tab.text.color=not s.listPicker and tab.id==m.source and U.Color(1,.94,0,1)or U.Color(.96,.96,.93,1)end
  local statuses={['Ready']=tr('Ready'),['Loading music']=tr('Loading music'),['Playing']=tr('Playing'),['Paused']=tr('Paused'),['No unlocked music']=tr('No unlocked music'),['Playback unavailable']=tr('Playback unavailable')}
  s.status.text=statuses[m.status]or m.status
  s.compactTitle.text=s.title.text;s.compactStatus.text=s.status.text..'  /  '..s.time.text
  s.compactPlay.uvRect=U.Rect((m.playing~=0 and not m.paused and 2 or 1)/10,0,.1,1)
  for _,control in ipairs(s.miniButtons)do if control.button.isPointerInside then s.compactStatus.text=control.label end end
  if track and s.art~=track.icon then
   s.art=track.icon
   if track.icon~='' then s.cover.sprite=hud:LoadSprite(UIConst.UI_SPRITE_SPACESHIP_MUSIC_PLAYER,track.icon);s.cover.color=U.Color(1,1,1,1)end
  end
  for i,row in ipairs(s.rows)do
   local data=not s.editing and queue[s.page*6+i]or nil;row.id=data and data.id or nil;row.playlistIndex=data and data.playlistIndex or nil
   row.title.text=data and data.name or '';row.album.text=data and data.album or ''
   row.button.interactable=data~=nil
   row.surface.gameObject:SetActive(not s.editing);row.button.gameObject:SetActive(not s.editing)
   row.fav.transform.parent.gameObject:SetActive(not s.editing);row.add.transform.parent.gameObject:SetActive(not s.editing)
   local selected=data and (data.playlistIndex==m.prefs.active or data.id and data.id==m.selected)
   row.surface.color=selected and U.Color(.85,.84,.81,.94)or U.Color(.08,.08,.08,.55)
   row.title.color=selected and U.Color(.075,.075,.065,1)or U.Color(.91,.90,.86,1)
   row.fav.text=data and data.id and (m.prefs.favourites[data.id]and '*'or '-')or ''
   row.fav.color=selected and U.Color(.08,.08,.08,1)or U.Color(.96,.96,.93,1);row.add.color=row.fav.color
   local queued=false;for _,id in ipairs(m.prefs.playlist)do if data and id==data.id then queued=true;break end end
   row.add.text=data and data.id and (queued and '-'or '+')or ''
  end
 end
 s.tick=LuaUpdate:Add('Tick',function()
  local worked,why=pcall(function()
   local now=U.Time.unscaledTime
   -- A synchronous map load can stall Lua and its native heartbeat together.
   -- Allow one resumed frame for the bridge to refresh; a disabled bridge still
   -- expires on the following frame and releases owned audio.
   local stalled=now-(s.lastTick or now)>1;s.lastTick=now
   if now-s.updated>3 and not stalled then s.destroy();return end
   if stalled and m.playing~=0 and not m.paused then m.recoveryUntil=now+20;m.retries=0 end
   local panels=UIManager.m_openedPanels
   if s.editHost and panels[PanelId.TemporaryEmptyFreezeWorld]~=s.editHost then s.endEdit()end
   m.setLoading((GameWorld and GameWorld.levelLoader and GameWorld.levelLoader.isLoading)or panels[PanelId.Loading]~=nil or panels[PanelId.TeleportLoading]~=nil)
   if not m.loading and now>=(s.nextScan or 0)then
    s.nextScan=now+2;m.refresh();s.dirty=true
   end
   if now>=(s.nextPosition or 0)then s.nextPosition=now+.2;m.poll()end
   local hud=UIManager.m_openedPanels[PanelId.MainHud]
   local uid=UIManager.m_openedPanels[PanelId.UIDPanel]
   if not hud or not uid or IsNull(hud.view.panelCanvas) or IsNull(uid.view.text) then
    s.endEdit()
    if s.root and not IsNull(s.root)then s.root:SetActive(false)end
    return
   end
   if not s.root or IsNull(s.root) or s.parent~=hud.view.panelCanvas.transform or s.rebuild then s.rebuild=false;build(hud,uid)end
   s.root:SetActive(true)
   local options=s.options
   local phase=UIUtils.IsPhaseLevelOnTop()
   if options.revealMenus and phase and s.wasPhase==false then s.lastInteraction=now end;s.wasPhase=phase
   local contextual=(options.hideCombat and Utils.isInFight())or (options.hideAic and Utils.isInFactoryMode())
    or (options.hideDijiang and Utils.isInSpaceShip())or (options.hideOutside and (Utils.isInDungeon()or Utils.isInSpaceShip()))
   local hover=InputManager.cursorVisible and UIUtils.isScreenPosInRectTransform(InputManager.mousePosition,s.rect,hud.uiCamera)
   if s.editing or (hover and (s.alpha>.99 or options.revealHover))then s.lastInteraction=now end
   local idle=options.autoHide and now-(s.lastInteraction or now)>=(options.idleSeconds or 15)and not s.editing
   local visible=phase and not m.loading and not options.hidden and not contextual and not idle
   local alpha=visible and 1 or 0
   local top=not s.editHost and hud.view.topNode or nil
   if not IsNull(top)then
    if not top.gameObject.activeInHierarchy then alpha=0
    else local cg=top:GetComponent(typeof(U.CanvasGroup));if not IsNull(cg)then alpha=alpha*cg.alpha end end
   end
   if s.editing and (alpha<.99 or m.loading or m.account~=s.editAccount or InputManagerInst:GetKeyDown(CS.Beyond.Input.KeyboardKeyCode.EscapeOnly))then s.endEdit()end
   local blend=1-math.exp(-18*math.min(U.Time.unscaledDeltaTime,.1))
   s.alpha=s.alpha+(alpha-s.alpha)*blend;s.group.alpha=s.alpha
   s.group.interactable=visible and s.alpha>.99 and InputManager.cursorVisible
   s.group.blocksRaycasts=s.group.interactable
   if not InputManager.cursorVisible and not s.editing then s.expanded=false;s.dragging=nil;s.deleteConfirm=nil end
   s.compact:SetActive(not s.expanded);s.full:SetActive(s.expanded)
   s.height=s.height+((s.expanded and 644 or 96)-s.height)*blend
   local scale=math.min(1,math.max(.5,(s.parent.rect.height-180)/644))
   s.rect.localScale=U.Vector3(scale,scale,1)
   s.rect.sizeDelta=U.Vector2(420,s.height)
   local maxX=math.max(0,s.parent.rect.width-420*scale-12);local maxY=math.max(0,s.parent.rect.height-96*scale-12)
   local dock=m.dock or {x=.5,y=math.min(1,96/math.max(1,maxY))}
   local x,y=math.max(12,dock.x*maxX),math.max(12,dock.y*maxY)
   local down=InputManager.GetMouseButton(0)
   if down and not s.mouseDown and s.group.interactable then
    local handle=s.expanded and s.fullDrag or s.miniDrag
    if UIUtils.isScreenPosInRectTransform(InputManager.mousePosition,handle.transform,hud.uiCamera)then
     local point=UIUtils.screenPointToUI(U.Vector2(InputManager.mousePosition.x,InputManager.mousePosition.y),hud.uiCamera,s.parent)
     s.dragging={x=point.x-s.parent.rect.xMin-x,y=s.parent.rect.yMax-point.y+s.rect.anchoredPosition.y}
    end
   end
   if s.dragging and down and s.group.interactable then
    local point=UIUtils.screenPointToUI(U.Vector2(InputManager.mousePosition.x,InputManager.mousePosition.y),hud.uiCamera,s.parent)
    x=math.max(12,math.min(maxX,point.x-s.parent.rect.xMin-s.dragging.x));y=math.max(12,math.min(maxY,s.parent.rect.yMax-point.y-s.dragging.y))
    m.dock={x=x/math.max(12,maxX),y=y/math.max(12,maxY)}
   else s.dragging=nil end
   s.mouseDown=down
   -- Keep the compact dock fixed. Near the bottom, grow upward from its
   -- bottom edge; use the full target height so direction never flips mid-animation.
   local drawY=y
   if y+644*scale>s.parent.rect.height-12 then drawY=math.max(12,y-(s.height-96)*scale)end
   s.rect.anchoredPosition=U.Vector2(x,-drawY+(1-s.alpha)*12)
   local playing=m.playing~=0 and not m.paused and m.hadPosition
   local glow=playing and (.7+.3*math.sin(now*3))or .3
   s.indicator.color=U.Color(1,.94,0,glow);s.fullIndicator.color=s.indicator.color
   local track=m.byId[m.selected];local duration=track and track.duration or 0
   s.progress.sizeDelta=U.Vector2(duration>0 and 388*math.min(1,m.position/duration)or 0,2)
   s.miniProgress.sizeDelta=U.Vector2(duration>0 and 354*math.min(1,m.position/duration)or 0,2)
   s.time.text=string.format('%02d:%02d / %02d:%02d',math.floor(m.position/60),math.floor(m.position%60),math.floor(duration/60),math.floor(duration%60))
   render(hud);s.ui.update()
  end)
  if not worked then s.error=tostring(why);pcall(s.endEdit);pcall(m.stop);if s.root and not IsNull(s.root)then s.root:SetActive(false)end end
 end)
 m.refresh()
 if transfer and transfer.account==m.account and transfer.id and m.byId[transfer.id]and U.Time.unscaledTime-transfer.at<60 then
  m.resumeAfterLoad=transfer.id;m.resumePosition=transfer.position;m.resumeAt=U.Time.unscaledTime+1;m.recoveryUntil=U.Time.unscaledTime+20
 end
 return true
end)
if not ok then
 local s=rawget(_G,'__RenoDXFieldPlayer');if s and s.destroy then pcall(s.destroy)end
 return false,tostring(ready)
end
local s=rawget(_G,'__RenoDXFieldPlayer')
if s and s.error then local why=s.error;pcall(s.destroy);return false,why end
return ready,nil
)lua";
}
