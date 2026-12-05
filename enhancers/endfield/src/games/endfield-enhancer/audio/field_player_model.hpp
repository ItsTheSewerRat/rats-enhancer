#pragma once
namespace endfield::field_player {
// The transport owns only the playing ID returned for its selected, unlocked track.
inline constexpr char kModelScript[] = R"lua(
RenoDXFieldPlayerModel={}
function RenoDXFieldPlayerModel.Create(env)
 local s={tracks={},byId={},index=1,playing=0,paused=false,position=0,status='Ready',muted=false,preferences={},source='all',shuffle=false,repeatMode=0,played={}}
 function s.restore(value)
  for account,shuffle,repeatMode,list,favs in (value or ''):gmatch('([%w_-]+);([01]);([012]);([%w_,%-]*);([%w_,%-]*)|')do
   local p={playlist={},favourites={},shuffle=shuffle=='1',repeatMode=tonumber(repeatMode)}
   for id in list:gmatch('[%w_-]+')do p.playlist[#p.playlist+1]=id end
   for id in favs:gmatch('[%w_-]+')do p.favourites[id]=true end
   s.preferences[account]=p
  end
  for account,index,list in (value or ''):gmatch('!([%w_-]+);(%d+);([%w_,%-]*)!')do
   local p=s.preferences[account]
   if p and tonumber(index)>1 and tonumber(index)<=32 then
    p.lists=p.lists or {p.playlist};local ids={}
    for id in list:gmatch('[%w_-]+')do ids[#ids+1]=id end
    p.lists[tonumber(index)]=ids
   end
  end
  for account,index in (value or ''):gmatch('@([%w_-]+);(%d+)@')do
   local p=s.preferences[account];if p then p.active=tonumber(index)end
  end
  for account,index,name in (value or ''):gmatch('#([%w_-]+);(%d+);(%x+)#')do
   local p=s.preferences[account];if p and tonumber(index)<=32 and #name<=384 and #name%2==0 then
    p.names=p.names or {};p.names[tonumber(index)]=(name:gsub('%x%x',function(v)return string.char(tonumber(v,16))end))
   end
  end
  for account,id,position,state,source in (value or ''):gmatch('%$([%w_-]+);([%w_-]+);(%d+);([012]);(%a+)%$')do
   local p=s.preferences[account]
   if p and (source=='all' or source=='playlist' or source=='favourites')then p.playback={id=id,position=math.min(86400,tonumber(position)),state=tonumber(state),source=source}end
  end
  local x,y=(value or ''):match('~(%d+);(%d+)~');if x then s.dock={x=math.min(1,tonumber(x)/10000),y=math.min(1,tonumber(y)/10000)}end
 end
 function s.serialize()
  local rows={}
  if s.prefs and s.selected and not s.restorePlayback then
   s.prefs.playback={id=s.selected,position=math.floor(math.max(0,s.pendingSeek or s.resumePosition or s.savedPosition or s.position)/5)*5,
    state=(s.paused or s.savedPosition~=nil)and 2 or (s.playing~=0 or s.resumeAfterLoad)and 1 or 0,source=s.source}
  end
  for account,p in pairs(s.preferences)do
   local favs={};for id in pairs(p.favourites)do favs[#favs+1]=id end;table.sort(favs)
   rows[#rows+1]=account..';'..(p.shuffle and '1' or '0')..';'..p.repeatMode..';'..table.concat(p.lists and p.lists[1]or p.playlist,',')..';'..table.concat(favs,',')..'|'
   for i,list in ipairs(p.lists or {})do if i>1 then rows[#rows+1]='!'..account..';'..i..';'..table.concat(list,',')..'!'end end
   if p.playback then local r=p.playback;rows[#rows+1]='$'..account..';'..r.id..';'..r.position..';'..r.state..';'..r.source..'$'end
   rows[#rows+1]='@'..account..';'..(p.active or 1)..'@'
   for i,name in pairs(p.names or {})do rows[#rows+1]='#'..account..';'..i..';'..(name:gsub('.',function(v)return string.format('%02x',string.byte(v))end))..'#'end
  end
  if s.dock then rows[#rows+1]='~'..math.floor(s.dock.x*10000)..';'..math.floor(s.dock.y*10000)..'~'end
  table.sort(rows);return table.concat(rows)
 end
 function s.selectPlaylist(index)
  if s.prefs.lists[index]then s.prefs.active=index;s.prefs.playlist=s.prefs.lists[index];s.source='playlist';s.played={}end
 end
 function s.renamePlaylist(index,name)
  name=(name or ''):gsub('%c',' '):match('^%s*(.-)%s*$')
  if name=='' or #name>192 or not s.prefs.lists[index]then return false end
  s.prefs.names[index]=name;return true
 end
 function s.createPlaylist(name)
  name=(name or ''):gsub('%c',' '):match('^%s*(.-)%s*$')
  if name=='' or #name>192 or #s.prefs.lists>=32 then return false end
  s.prefs.lists[#s.prefs.lists+1]={};s.selectPlaylist(#s.prefs.lists);s.prefs.names[s.prefs.active]=name;return true
 end
 function s.deletePlaylist(index)
  if not s.prefs.lists[index]then return end
  table.remove(s.prefs.lists,index)
  local names={};for i,name in pairs(s.prefs.names)do if i~=index then names[i>index and i-1 or i]=name end end;s.prefs.names=names
  if #s.prefs.lists==0 then s.prefs.lists={{}}end
  s.selectPlaylist(math.max(1,math.min(#s.prefs.lists,s.prefs.active-(index<s.prefs.active and 1 or 0))))
 end
 function s.collection()
  if s.source=='all' then return s.tracks end
  local result={};if not s.prefs then return result end
  if s.source=='playlist' then
   for _,id in ipairs(s.prefs.playlist)do if s.byId[id]then result[#result+1]=s.byId[id]end end
  else for _,track in ipairs(s.tracks)do if s.prefs.favourites[track.id]then result[#result+1]=track end end end
  return result
 end
 function s.favourite(id)
  if s.byId[id]then s.prefs.favourites[id]=not s.prefs.favourites[id]or nil end
 end
 function s.enqueue(id)
  if not s.byId[id]then return end
  for i,v in ipairs(s.prefs.playlist)do if v==id then table.remove(s.prefs.playlist,i);return end end
  s.prefs.playlist[#s.prefs.playlist+1]=id
 end
 function s.stop()
  s.savedPosition=nil;s.resumeAfterLoad=nil;s.resumePosition=nil;s.pendingSeek=nil;s.seekTarget=nil;s.recoveryUntil=nil;s.retries=0
  local id=s.playing
  local ok,err=true,nil
  if id~=0 then ok,err=pcall(env.stop,id) end
  if ok then s.playing=0;s.paused=false;s.position=0 end
  if s.muted then
   local restored,why=pcall(env.unmute)
   if restored then s.muted=false elseif ok then ok,err=false,why end
  end
  s.status='Ready'
  if not ok then error(err) end
 end
 function s.setLoading(loading)
  if loading and not s.loading then
   local resume=s.playing~=0 and not s.paused and s.selected or s.resumeAfterLoad
   local position=s.pendingSeek or s.resumePosition or s.position
   s.stop();s.resumeAfterLoad=resume;s.resumePosition=resume and position or nil;s.status='Loading music'
  elseif not loading and s.loading and s.resumeAfterLoad then
   s.resumeAt=env.now()+1;s.recoveryUntil=env.now()+20;s.retries=0
  end
  s.loading=loading
 end
 function s.refresh()
  local account,tracks=env.library()
  if not account then return false end
  if account~=s.account then
   s.stop();s.selected=nil;s.account=account;s.source='all';s.played={};s.restorePlayback=true
   s.preferences[account or 'unknown']=s.preferences[account or 'unknown']or {playlist={},favourites={},shuffle=false,repeatMode=0}
   s.prefs=s.preferences[account or 'unknown'];s.shuffle=s.prefs.shuffle;s.repeatMode=s.prefs.repeatMode
   s.prefs.lists=s.prefs.lists or {s.prefs.playlist};s.prefs.active=s.prefs.lists[s.prefs.active or 1]and(s.prefs.active or 1)or 1
   s.prefs.playlist=s.prefs.lists[s.prefs.active];s.prefs.names=s.prefs.names or {}
  end
  local byId={}
  for _,track in ipairs(tracks) do
   if not byId[track.id] and type(track.event)=='string' and track.event~='' then byId[track.id]=track end
  end
  s.byId=byId;s.tracks={}
  for _,track in pairs(byId) do s.tracks[#s.tracks+1]=track end
  table.sort(s.tracks,function(a,b)
   if a.albumOrder~=b.albumOrder then return a.albumOrder<b.albumOrder end
   if a.order~=b.order then return a.order<b.order end
   return a.id<b.id
  end)
  if s.restorePlayback and #s.tracks>0 then
   s.restorePlayback=nil
   local r=s.prefs.playback
   if r and byId[r.id]then
    s.selected=r.id;s.source=r.source
    local position=math.min(r.position,math.max(0,(byId[r.id].duration or 0)-.05))
    if r.state==1 then
     s.resumeAfterLoad=r.id;s.resumePosition=position;s.resumeAt=env.now()+1;s.recoveryUntil=env.now()+20
    elseif r.state==2 then s.savedPosition=position;s.position=position;s.status='Paused'end
   end
  end
  if s.selected and not byId[s.selected] then s.stop();s.selected=nil end
  if not s.selected and s.tracks[1] then s.selected=s.tracks[1].id end
  for i,track in ipairs(s.tracks) do if track.id==s.selected then s.index=i end end
  if #s.tracks==0 then s.status='No unlocked music' end
  return true
 end
 function s.play(id)
  -- Re-read the player's OWN collection at the point of use, never trust UI rows.
  if not s.refresh()then return false end
  local track=s.byId[id]
  if not track then return false end
  s.stop();s.selected=id;s.played[id]=true;s.diagnostic=nil
  local ok,err=pcall(function()
   s.muted=true;env.mute()
   s.playing=env.play(track.event)
   if not s.playing or s.playing==0 then s.playing=0;error('Music playback could not start') end
   s.started=env.now();s.hadPosition=false;s.status='Loading music'
   s.diagnostic='Posted music event '..track.event..' id='..tostring(s.playing)
  end)
  if not ok then pcall(s.stop);s.status='Playback unavailable';s.error=tostring(err);return false end
  for i,v in ipairs(s.tracks) do if v.id==id then s.index=i end end
  s.error=nil;return true
 end
 function s.toggle()
  if s.playing==0 then
   local position=s.savedPosition
   if s.selected and s.play(s.selected)then s.pendingSeek=position;return true end
   return false
  end
  s.refresh();if s.playing==0 then return end
  if s.paused then s.muted=true;env.mute();env.resume(s.playing);s.status='Playing'
  else env.pause(s.playing);env.unmute();s.muted=false;s.status='Paused' end
  s.paused=not s.paused
 end
 function s.seek(seconds)
  if not s.refresh()then return false end;local track=s.byId[s.selected]
  if s.playing==0 or not track or not track.duration or track.duration<=0 or type(seconds)~='number' or seconds~=seconds then return false end
  s.pendingSeek=math.max(0,math.min(track.duration-.05,seconds))
  if s.hadPosition then
   env.seek(s.playing,math.floor(s.pendingSeek*1000));s.seekTarget=s.pendingSeek;s.seekDeadline=env.now()+3;s.pendingSeek=nil
   s.diagnostic='Seek requested id='..s.playing..' seconds='..s.seekTarget
  end
  return true
 end
 function s.step(delta,automatic)
  s.refresh();local queue=s.collection();if #queue==0 then s.stop();return end
  local index=0;for i,track in ipairs(queue)do if track.id==s.selected then index=i end end
  if automatic and s.repeatMode==2 and s.byId[s.selected]then return s.play(s.selected)end
  local nextIndex=index+delta
  if s.shuffle then
   local choices={};for i,track in ipairs(queue)do if not s.played[track.id]then choices[#choices+1]=i end end
   if #choices==0 then
    if automatic and s.repeatMode==0 then s.stop();return end
    s.played={};for i,track in ipairs(queue)do if track.id~=s.selected or #queue==1 then choices[#choices+1]=i end end
   end
   nextIndex=choices[math.random(1,#choices)]
  elseif automatic and nextIndex>#queue and s.repeatMode==0 then s.stop();return end
  return s.play(queue[(nextIndex-1)%#queue+1].id)
 end
 function s.poll()
  if s.loading then return end
  if s.resumeAfterLoad and env.now()>=(s.resumeAt or 0)then
   local id,deadline,retries,position=s.resumeAfterLoad,s.recoveryUntil,(s.retries or 0)+1,s.resumePosition
   s.resumeAfterLoad=nil
   if not s.play(id)then
    if deadline and env.now()<deadline and retries<3 and s.account then
     s.resumeAfterLoad=id;s.resumePosition=position;s.resumeAt=env.now()+2;s.recoveryUntil=deadline;s.retries=retries
    end
    return
   end
   s.recoveryUntil=deadline;s.retries=retries;s.pendingSeek=position
  end
  if s.playing==0 or s.paused then return end
  local valid,ms=env.position(s.playing)
  if valid then
   if s.pendingSeek then
    env.seek(s.playing,math.floor(s.pendingSeek*1000));s.seekTarget=s.pendingSeek;s.seekDeadline=env.now()+3;s.pendingSeek=nil;s.hadPosition=true;s.status='Playing';s.diagnostic='Resume seek requested id='..s.playing..' seconds='..s.seekTarget;return
   end
   if s.seekTarget then
    local actual=math.max(0,ms/1000)
    if math.abs(actual-s.seekTarget)<2 then
     s.diagnostic='Seek confirmed id='..s.playing..' target='..s.seekTarget..' actual='..actual;s.seekTarget=nil
    elseif env.now()>=s.seekDeadline then
     s.diagnostic='Seek not honored id='..s.playing..' target='..s.seekTarget..' actual='..actual;s.seekTarget=nil
    end
    s.position=actual;return
   end
   local duration=s.byId[s.selected]and s.byId[s.selected].duration or 0
   if s.hadPosition and duration>0 and s.position>=duration-1 and ms/1000<s.position-1 then s.step(1,true);return end
   if not s.hadPosition then s.diagnostic='Confirmed music segment id='..tostring(s.playing)end
   s.position=math.max(0,ms/1000);s.hadPosition=true;s.status='Playing'
  elseif s.hadPosition or env.now()-s.started>5 then
   -- A missing source must not leave the game's soundtrack muted indefinitely.
   local completed=s.hadPosition and s.byId[s.selected] and s.position>=math.max(0,(s.byId[s.selected].duration or math.huge)-2)
   local id,deadline,retries,position=s.selected,s.recoveryUntil,s.retries or 0,s.pendingSeek or s.position
   s.stop();s.hadPosition=false
   if completed then s.step(1,true)
   elseif deadline and env.now()<deadline and retries<3 then
    s.resumeAfterLoad=id;s.resumePosition=position;s.recoveryUntil=deadline;s.retries=retries;s.resumeAt=env.now()+2;s.status='Loading music'
   else s.status='Playback unavailable';s.diagnostic='Music source unavailable: '..tostring(s.selected)end
  end
 end
 return s
end
)lua";
}
