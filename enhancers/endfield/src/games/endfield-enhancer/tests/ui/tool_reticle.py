"""Cursor reticle positioning and restoration without altering native state."""
from pathlib import Path
import unittest
from lupa import LuaRuntime
SOURCE=(Path(__file__).parents[2]/'ui/tool_reticle.hpp').read_text().split('R"lua(',1)[1].split(')lua"',1)[0]
class Reticle(unittest.TestCase):
 def setUp(self):
  self.lua=LuaRuntime(unpack_returned_tuples=True)
  self.lua.execute("""
function IsNull(v) return not v or v.dead end
function Vector2(x,y) return {x=x,y=y} end
function Vector3(x,y,z) return {x=x,y=y,z=z} end
Time={realtimeSinceStartup=0}
LuaUpdate={Add=function(_,phase,fn) assert(phase=='TailTick');tick=fn;return 1 end,Remove=function() tick=nil end}
PanelId={WaterDroneAim=1};UIManager={m_openedPanels={}}
InputManager={mousePosition=Vector3(640,360,0)}
UIUtils={screenPointToUI=function(p,c,parent) return Vector2(p.x-parent.x,p.y-parent.y) end}
function aim() return {activeInHierarchy=true,transform={parent={x=320,y=180},localPosition=Vector3(0,0,2)}} end
first=aim();panel={m_curActiveAim=first,uiCamera={}};UIManager.m_openedPanels[1]=panel
""")
  self.assertTrue(self.lua.execute(SOURCE))
 def test_tracks_cursor_and_restores_on_close(self):
  self.lua.execute("tick();assert(first.transform.localPosition.x==320 and first.transform.localPosition.y==180)")
  self.lua.execute("InputManager.mousePosition.x=800;tick();assert(first.transform.localPosition.x==480)")
  self.lua.execute("UIManager.m_openedPanels[1]=nil;tick();assert(first.transform.localPosition.x==0 and first.transform.localPosition.z==2)")
 def test_native_state_change_hidden_ui_and_timeout(self):
  self.lua.execute("tick();second=aim();panel.m_curActiveAim=second;tick();assert(first.transform.localPosition.x==0 and second.transform.localPosition.x==320)")
  self.lua.execute("second.activeInHierarchy=false;tick();assert(not second.activeInHierarchy and second.transform.localPosition.x==0)")
  self.lua.execute("second.activeInHierarchy=true;tick();Time.realtimeSinceStartup=1;tick();assert(tick==nil and second.transform.localPosition.x==0)")
 def test_does_not_overwrite_other_owner_on_restore(self):
  self.lua.execute("tick();first.transform.localPosition=Vector3(12,34,2);__RenoDXToolReticle.stop();assert(first.transform.localPosition.x==12)")
 def test_heartbeat_does_not_duplicate_callback(self):
  self.lua.execute("old=tick;Time.realtimeSinceStartup=.4")
  self.assertTrue(self.lua.execute(SOURCE))
  self.lua.execute("assert(tick==old);Time.realtimeSinceStartup=.6;tick();assert(tick~=nil)")
if __name__=='__main__':unittest.main()
