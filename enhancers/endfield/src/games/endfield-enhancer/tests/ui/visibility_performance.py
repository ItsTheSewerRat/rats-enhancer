"""Production Lua work budgets; mocked Unity calls are not an FPS benchmark."""
import sys, json, time, unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent))
import auto_hide

def measure(fps=60,stress=False,source=None):
    original=auto_hide.SOURCE
    if source is not None: auto_hide.SOURCE=source
    t=auto_hide.ElementVisibilityTests()
    try: t.setUp()
    finally: auto_hide.SOURCE=original
    t.lua.globals().fps=fps;t.lua.globals().stress=stress
    t.check('''
    counts={scan=0,component=0,ancestry=0,context=0,writes=0,reads=0}
    local seen={}
    local function instrument(n)
     if type(n)~='table' or seen[n] then return end;seen[n]=true
     if n.GetComponentsInChildren then
      local original=n.GetComponentsInChildren
      n.GetComponentsInChildren=function(self,...) counts.scan=counts.scan+1;return original(self,...) end
      local component=n.GetComponent
      n.GetComponent=function(self,...) counts.component=counts.component+1;return component(self,...) end
      local ancestry=n.IsChildOf
      n.IsChildOf=function(self,...) counts.ancestry=counts.ancestry+1;return ancestry(self,...) end
      if n.color then
       local c=n.color;n.color=nil
       setmetatable(n,{__index=function(_,k)if k=='color' then counts.reads=counts.reads+1;return {r=c.r,g=c.g,b=c.b,a=c.a} end end,
        __newindex=function(self,k,v)if k=='color' then counts.writes=counts.writes+1;c=v else rawset(self,k,v) end end})
      end
     end
     for _,v in pairs(n) do if type(v)=='table' then instrument(v) end end
    end
    for _,rule in pairs(ruleset) do if type(rule)=='table' and rule.group==128 then rule.autoHide=true;rule.idle=3;rule.revealNotification=true end end
    for i=1,20 do graphic(inventory);graphic(characters);graphic(right) end
    if stress then
     local parent=hud
     for i=1,12 do parent=node(parent) end
     right.parent=parent
     for _,rule in pairs(ruleset) do
      if type(rule)=='table' and rule.group==128 then
       rule.hideCombat=true
       if rule.top and rule.top~='' and not panels[1].m_topBtnDataMap[rule.top] then
        local button=node(right);local dot=node(button);dot.curIsActive=false
        for i=1,32 do graphic(button) end
        panels[1].m_topBtnDataMap[rule.top]={viewNode=button,redDotView=dot}
       end
      end
     end
    end
    instrument(panels)
    for key,fn in pairs(Utils) do Utils[key]=function(...) counts.context=counts.context+1;return fn(...) end end
    function benchmark()
     step(0)
     for i=1,fps*10 do
      Time.realtimeSinceStartup=i/fps
      if stress then combat=math.floor(Time.realtimeSinceStartup/.3)%2==1 end
      if i%(fps/4)==0 then __RenoDXUIVisibility.set(1024,ruleset) end
      for _,entry in pairs(callbacks) do entry[2]() end
      assert(not __RenoDXUIVisibility.failure,__RenoDXUIVisibility.failure)
     end
     counts.policies=__RenoDXUIVisibility.generation
    end
    ''')
    start=time.perf_counter();t.lua.globals().benchmark()
    return dict(t.lua.globals().counts), time.perf_counter()-start

def measure_all_groups(source=None):
    original=auto_hide.SOURCE
    if source is not None: auto_hide.SOURCE=source
    fixture=auto_hide.ElementVisibilityTests()
    try: fixture.setUp()
    finally: auto_hide.SOURCE=original
    auto_hide.AutoHideTests.add_animation(fixture)
    fixture.check("""work={clips=0,rects=0,scans=0}
      InputManager.mousePosition={x=1000,y=1000}
      CS.UnityEngine.UI.Selectable='selectable'
      CS.Beyond.UI.UIUtils={RectTransformToScreenRect=function()
        work.rects=work.rects+1;return {xMin=0,yMin=0,xMax=20,yMax=20} end}
      function w:GetInClipLength()work.clips=work.clips+1;return .5 end
      function w:GetOutClipLength()work.clips=work.clips+1;return .5 end
      panels[4].animationWrapper=w
      ruleset[16]={autoHide=true,idle=120,revealHover=true,revealProgress=true}
      ruleset[32]={autoHide=true,idle=120,revealHover=true}
      ruleset[2048]={autoHide=true,idle=120,revealHover=true}
      for _,rule in pairs(ruleset) do
        if type(rule)=='table' then rule.autoHide=true;rule.idle=120;rule.revealHover=true end
      end
      local visited={}
      local function instrument(value)
        if type(value)~='table' or visited[value] then return end;visited[value]=true
        if value.GetComponentsInChildren then
          local get=value.GetComponentsInChildren
          value.GetComponentsInChildren=function(self,kind,...)
            work.scans=work.scans+1
            if kind=='selectable' then return {Length=0} end
            return get(self,kind,...)
          end
        end
        for _,child in pairs(value) do instrument(child) end
      end
      instrument(panels)
      step(0);for i=1,100 do step(i*.11) end
      assert(not __RenoDXUIVisibility.failure)
    """)
    return dict(fixture.lua.globals().work)

class VisibilityPerformanceTests(unittest.TestCase):
    def test_all_enabled_groups_share_stable_discovery(self):
        counts=measure_all_groups()
        print('all groups',json.dumps(counts,sort_keys=True))
        self.assertEqual(counts['clips'],4)
        self.assertLess(counts['rects'],25)
        self.assertLess(counts['scans'],25)

    def test_bounded_native_work(self):
        counts, elapsed=measure()
        print(json.dumps(counts,sort_keys=True), 'mock seconds', elapsed)
        # A ten-second fixture with 60+ graphics, group remainder, and fade.
        # Assert API work, never wall-clock timings or inferred game FPS.
        for name, budget in dict(scan=90,component=300,context=420,writes=1000,reads=1200,ancestry=1).items():
            self.assertLess(counts[name],budget,name)

    def test_repeated_fades_do_not_scale_policy_work_with_framerate(self):
        for fps in (60,240):
            with self.subTest(fps=fps):
                counts,elapsed=measure(fps,True)
                print('dense HUD',fps,'fps',json.dumps(counts,sort_keys=True),'mock seconds',elapsed)
                self.assertLessEqual(counts['policies'],101)
                self.assertLessEqual(counts['context'],404)
                self.assertLess(counts['component'],2000)
                self.assertEqual(counts['ancestry'],0)
                self.assertLess(counts['writes'],55000)

if __name__=='__main__':
    unittest.main()
