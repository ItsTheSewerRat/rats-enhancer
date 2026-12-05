"""Offline lifecycle/input tests; does not establish XLua/native runtime compatibility."""
from pathlib import Path
import sys
import unittest
from lupa import LuaRuntime

SOURCE = (Path(__file__).parents[1] / "camera/mouse_smoothing.hpp").read_text().split('R"lua(', 1)[1].split(')lua"', 1)[0]

FIXTURE = r"""
Time={realtimeSinceStartup=0,deltaTime=1/60}
DeviceInfo={usingKeyboard=true,usingController=false}
InputManagerInst={usingController=false}
InputManager={cursorVisible=false}
function IsNull(x) return x==nil end
function typeof(x) return x end
CS={Beyond={Gameplay={View={CameraControlParam={}}}}}
xlua={private_accessible=function() end}
LuaUpdate={callbacks={},next=0}
function LuaUpdate:Add(kind,fn) self.next=self.next+1;self.callbacks[self.next]=fn;return self.next end
function LuaUpdate:Remove(id) self.callbacks[id]=nil end
function tick() for _,fn in pairs(LuaUpdate.callbacks) do fn() end end
local speeds={horizontalTweenSpeed=8,verticalTweenSpeed=9}
writes={};throwTween=false;throwRestore=false
config=setmetatable({}, {__index=speeds,__newindex=function(_,k,v)
    if throwRestore and v~=1 then error('restore failed') end
    speeds[k]=v;writes[#writes+1]={k,v}
end})
param={horizontalAngle=0,verticalValue=0,currHorizontalAngle=0,currVerticalValue=0,
       clampedHorizontalAngle=0,clampedVerticalValue=0,config=config,zoomScale=3,currZoomScale=2}
function param:_TweenHorizontalAngle(dt)
    assert(config.horizontalTweenSpeed==1)
    if throwTween then error('tween failed') end
    self.currHorizontalAngle=self.currHorizontalAngle+(self.horizontalAngle-self.currHorizontalAngle)*math.min(1,config.horizontalTweenSpeed*dt)
end
function param:_TweenVerticalValue(dt)
    assert(config.verticalTweenSpeed==1)
    self.currVerticalValue=self.currVerticalValue+(self.verticalValue-self.currVerticalValue)*math.min(1,config.verticalTweenSpeed*dt)
end
status={ignoreInput=false,setByAnimatedCamera=false,inLockEntering=false,recenterInThisFrame=false,targetLockedByWaterDrone=false}
camera={param=param,gameplayStatus=status,isMotionSmoothingPaused=false,followDamping=0.4}
CameraManager={curController=camera,curActiveController=camera,cinemachineBrainCpt={IsBlending=false}}
function CameraManager:GetMainLevelCameraController() return camera end
PanelId={LevelCamera=1}
UIManager={m_openedPanels={},commonTouchPanel={groupEnabled=true}}
x=10;y=5;calls=0;allowMove=true;limit=false;switchDuringInput=false
panel={}
function panel:CanMoveCam() return allowMove end
function panel:_MoveCamera()
    if not self:CanMoveCam() then return end
    param.horizontalAngle=param.horizontalAngle+x;param.verticalValue=param.verticalValue+y
    param.clampedHorizontalAngle=limit and 1 or param.horizontalAngle
    param.clampedVerticalValue=limit and 1 or param.verticalValue
end
original=function(self)
    calls=calls+1
    if not InputManager.cursorVisible and UIManager.commonTouchPanel.groupEnabled then self:_MoveCamera() end
    if switchDuringInput then CameraManager.curController={} end
end
-- Exercise an inherited HL-style method, so cleanup must remove the raw override.
setmetatable(panel,{__index={_UpdateCamera=original}})
UIManager.m_openedPanels[1]=panel
LuaUpdate.m_groups={Tick={m_bindingActions=LuaUpdate.callbacks,m_lazyDelActions={}}}
function schedulePanel(p)
    local factory=assert(load("return function(self) return function() self:_UpdateCamera() end end", "@UI/Panels/LevelCamera/LevelCameraCtrl.lua"))()
    p.m_updateKey=LuaUpdate:Add('Tick',factory(p))
end
schedulePanel(panel)
camera_action=LuaUpdate.callbacks[panel.m_updateKey]
function drive() return LuaUpdate.callbacks[panel.m_updateKey]() end
"""

class MouseSmoothing(unittest.TestCase):
    def setUp(self):
        self.lua=LuaRuntime(unpack_returned_tuples=True)
        self.lua.execute(FIXTURE)
        self.assertTrue(self.lua.execute(SOURCE))
        self.assertTrue(self.lua.execute("return __RenoDXMouseSmoothing.set(true)"))

    def run_lua(self, code):
        return self.lua.execute(code)

    def test_actual_game_mouse_callback(self):
        game=Path('artifacts/endfield-enhancer/ui-visibility-research/patch-lua/Lua/Data/LuaScripts/UI/Panels/LevelCamera/LevelCameraCtrl.lua').read_text()
        body=game.split('LevelCameraCtrl._UpdateCamera = HL.Method() << ',1)[1].split('LevelCameraCtrl._MoveCamera =',1)[0].strip()
        self.run_lua("__RenoDXMouseSmoothing.set(false);CAM_SPEED_NO_CURSOR={speed_x=0.9,speed_y=0.63};Vector2=function(x,y) return {x=x,y=y} end;function InputManagerInst:GetAxis(axis) if axis=='Mouse X' or axis=='View X' then return x else return y end end;function panel:_MoveCamera(d) if not self:CanMoveCam() then return end;param.horizontalAngle=param.horizontalAngle+d.x;param.verticalValue=param.verticalValue+d.y;param.clampedHorizontalAngle=param.horizontalAngle;param.clampedVerticalValue=param.verticalValue end")
        self.run_lua('panel._UpdateCamera='+body)
        self.assertTrue(self.lua.execute(SOURCE))
        self.run_lua("assert(__RenoDXMouseSmoothing.set(true));drive();assert(param.currHorizontalAngle==9 and math.abs(param.currVerticalValue-3.15)<1e-6);DeviceInfo.usingKeyboard=false;DeviceInfo.usingController=true;drive();assert(#writes==4 and param.currHorizontalAngle==9)")

    def test_mouse_and_restore(self):
        self.run_lua("drive(); assert(param.currHorizontalAngle==10 and param.currVerticalValue==5); assert(config.horizontalTweenSpeed==8 and config.verticalTweenSpeed==9); assert(#writes==4 and calls==1); assert(camera.followDamping==0.4 and param.currZoomScale==2)")
        self.run_lua("drive();assert(param.currHorizontalAngle==20 and param.currVerticalValue==10)")

    def test_gates_leave_vanilla(self):
        for gate in ['DeviceInfo.usingKeyboard=false', 'InputManagerInst.usingController=true',
                     'InputManager.cursorVisible=true','allowMove=false','UIManager.commonTouchPanel.groupEnabled=false',
                     'CameraManager.curController={}', 'CameraManager.curActiveController={}',
                     'CameraManager.cinemachineBrainCpt.IsBlending=true','camera.isMotionSmoothingPaused=true',
                     'status.ignoreInput=true','status.setByAnimatedCamera=true','status.inLockEntering=true',
                     'status.recenterInThisFrame=true','status.targetLockedByWaterDrone=true']:
            with self.subTest(gate=gate):
                self.setUp();self.run_lua(gate+";drive();assert(#writes==0 and calls==1 and param.currHorizontalAngle==0)")

    def test_no_input_no_write(self):
        self.run_lua("x=0;y=0;drive();assert(#writes==0)")

    def test_existing_tween_is_preserved_per_axis(self):
        self.run_lua("param.horizontalAngle=20;drive();assert(param.currHorizontalAngle==0 and param.currVerticalValue==5);assert(#writes==2)")

    def test_limits(self):
        self.run_lua("limit=true;drive();assert(#writes==0)")

    def test_script_message_not_wrapped(self):
        self.run_lua("panel:_MoveCamera();assert(#writes==0 and param.currHorizontalAngle==0)")

    def test_camera_switch_during_input(self):
        self.run_lua("switchDuringInput=true;drive();assert(#writes==0)")

    def test_failure_restores_and_does_not_repeat(self):
        self.run_lua("throwTween=true;drive();assert(config.horizontalTweenSpeed==8);assert(__RenoDXMouseSmoothing.failure);drive();assert(#writes==2 and calls==2)")

    def test_restoration_retry(self):
        self.run_lua("throwRestore=true;drive();assert(__RenoDXMouseSmoothing.restore);throwRestore=false;assert(__RenoDXMouseSmoothing.set(false));assert(config.horizontalTweenSpeed==8 and panel._UpdateCamera==original)")

    def test_disable_and_expiry(self):
        self.run_lua("assert(__RenoDXMouseSmoothing.set(false));assert(LuaUpdate.callbacks[panel.m_updateKey]==camera_action);drive();assert(#writes==0)")
        self.setUp();self.run_lua("Time.realtimeSinceStartup=2;drive();assert(#writes==0);tick();assert(LuaUpdate.callbacks[panel.m_updateKey]==camera_action and __RenoDXMouseSmoothing==nil)")

    def test_panel_recreation_and_ownership(self):
        self.run_lua("old=panel;panel=setmetatable({},{__index=old});schedulePanel(panel);UIManager.m_openedPanels[1]=panel;assert(__RenoDXMouseSmoothing.set(true));assert(LuaUpdate.callbacks[old.m_updateKey]==camera_action);replacement=function() end;LuaUpdate.callbacks[panel.m_updateKey]=replacement;__RenoDXMouseSmoothing.set(false);assert(LuaUpdate.callbacks[panel.m_updateKey]==replacement)")

    def test_callback_reregistered_same_panel(self):
        self.run_lua("oldkey=panel.m_updateKey;LuaUpdate:Remove(oldkey);schedulePanel(panel);assert(__RenoDXMouseSmoothing.set(true));drive();assert(param.currHorizontalAngle==10 and LuaUpdate.callbacks[oldkey]==nil)")

    def test_generic_chunk_name(self):
        self.run_lua("__RenoDXMouseSmoothing.set(false);local factory=assert(load('return function(owner) return function() owner:_UpdateCamera() end end','chunk'))();LuaUpdate.callbacks[panel.m_updateKey]=factory(panel)")
        self.assertTrue(self.lua.execute(SOURCE))
        self.run_lua("assert(__RenoDXMouseSmoothing.set(true));drive();assert(param.currHorizontalAngle==10 and config.horizontalTweenSpeed==8)")

    def test_stripped_callback_debug_info(self):
        self.run_lua("__RenoDXMouseSmoothing.set(false);local original=LuaUpdate.callbacks[panel.m_updateKey];local stripped=assert(load(string.dump(original,true),'chunk'));assert(debug.setupvalue(stripped,1,panel));LuaUpdate.callbacks[panel.m_updateKey]=stripped")
        self.assertTrue(self.lua.execute(SOURCE))
        self.run_lua("assert(__RenoDXMouseSmoothing.set(true));drive();assert(param.currHorizontalAngle==10 and config.horizontalTweenSpeed==8)")

    def test_report_measures_effect_and_blocked_axes(self):
        self.run_lua("param.horizontalAngle=20;drive();local s=__RenoDXMouseSmoothing;assert(s.hitsH==0 and s.hitsV==1 and s.pendingH==1 and s.gapH==20);assert(math.abs(s.blendV-9/60)<1e-6);assert(s.report():find('changed H/V=0/1',1,true))")

    def test_report_detects_already_immediate_vanilla(self):
        self.run_lua("config.horizontalTweenSpeed=10000;drive();assert(__RenoDXMouseSmoothing.blendH==1 and config.horizontalTweenSpeed==10000)")

    def test_foreign_callback_refused(self):
        self.run_lua("replacement=function() end;LuaUpdate.callbacks[panel.m_updateKey]=replacement;local ok=__RenoDXMouseSmoothing.set(true);assert(not ok and LuaUpdate.callbacks[panel.m_updateKey]==replacement)")

    def test_snapshot_failure_passes_input(self):
        self.run_lua("camera.param=nil;drive();assert(calls==1 and #writes==0)")

if __name__ == '__main__':
    unittest.main()
