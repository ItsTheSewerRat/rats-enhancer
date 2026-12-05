"""Exercise the actual C++ catalog bridge against native HUD and wheel fixtures."""
import json
from pathlib import Path
import subprocess
import sys
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tests/tracker'))
sys.path.insert(0, str(ROOT / 'tests/ui'))
import tracker_hud
import utility_wheel

BRIDGE = subprocess.check_output(['build/endfield-tests/localization.exe', '--lua'], text=True, encoding='ascii')
CATALOG = json.loads((ROOT / 'ui/localization/zh-CN.json').read_text(encoding='utf-8'))


class TranslationTests(unittest.TestCase):
    def setUp(self):
        self.hud = tracker_hud.HudTests()
        self.hud.setUp()
        self.lua = self.hud.lua
        self.lua.execute(BRIDGE)

    def test_bridge_is_inert_utf8_data(self):
        self.assertIsNone(self.lua.globals().injected)
        pairs = list(self.lua.globals().unsafe.items())
        self.assertEqual(len(pairs), 1)
        self.assertEqual(bytes.fromhex(pairs[0][0]), bytes.fromhex(pairs[0][1]))
        for key, value in self.lua.globals().hud_cn.items():
            self.assertEqual(bytes.fromhex(value).decode(), CATALOG[bytes.fromhex(key).decode()])

    def test_open_hud_switches_without_replaying_progress(self):
        self.lua.execute("spec.effects=true;spec.activities={{key='a',kind='daily',name='41',due=true,done=false,state=0,amount=1,goal=2}}")
        self.hud.render()
        original = self.lua.eval('__RenoDXTrackerHud.tick')
        self.lua.execute('spec.language=1;spec.translations=hud_cn')
        self.hud.render()
        self.assertEqual(self.lua.eval('__RenoDXTrackerHud.labels[1].text'), '<color=#FFF000>///</color>  ' + CATALOG['ACTIVITY RECORD'])
        self.assertEqual(self.lua.eval('__RenoDXTrackerHud.tick'), original)
        self.lua.execute('assert(not __RenoDXTrackerHud.event and #__RenoDXTrackerHud.events==0);assert(not __RenoDXTrackerHud.activityState.a.done)')
        self.lua.execute('spec.activities[1].done=true;spec.activities[1].state=2')
        self.hud.render()
        self.assertIn('日常已完成', self.lua.eval('__RenoDXTrackerHud.eventLabel.text'))
        self.assertIn('日常奖励已领取', self.lua.eval('__RenoDXTrackerHud.eventLabel.text'))
        self.lua.execute('spec.language=0;spec.translations=hud_en')
        self.hud.render()
        self.assertIn('ACTIVITY RECORD', self.lua.eval('__RenoDXTrackerHud.labels[1].text'))
        self.lua.execute('assert(not __RenoDXTrackerHud.event and __RenoDXTrackerHud.activityState.a.done)')

    def test_chinese_compact_mode_preserves_navigation(self):
        body='<size=12>日常待完成</size>\n<size=12>日常待完成  <link="farms_stable_id">[今天跳过]</link></size>\n'
        self.lua.globals().spec.body = body.encode().hex()
        self.lua.execute('spec.language=1;spec.translations=hud_cn;spec.compact=true')
        self.hud.render()
        rendered = self.lua.eval('__RenoDXTrackerHud.labels[4].text')
        self.assertNotIn('日常待完成', rendered)
        self.assertIn('[今天跳过]', rendered)
        self.assertIn('link="farms_stable_id"', rendered)

    def test_restored_hud_keeps_chinese_and_observations(self):
        self.lua.execute("spec.language=1;spec.translations=hud_cn;spec.activities={{key='a',name='41',due=true,done=false}}")
        self.hud.render()
        self.lua.execute('spec.show=false;spec.preserveEffects=true')
        self.hud.render()
        self.lua.execute('spec.show=true')
        self.hud.render()
        self.assertIn(CATALOG['ACTIVITY RECORD'], self.lua.eval('__RenoDXTrackerHud.labels[1].text'))
        self.lua.execute('assert(__RenoDXTrackerHud.activityState.a and not __RenoDXTrackerHud.event)')

    def test_wheel_switches_labels_without_recreating_actions(self):
        wheel = utility_wheel.UtilityWheelTests()
        wheel.setUp()
        lua = wheel.lua
        lua.execute(BRIDGE)
        lua.execute(utility_wheel.FRAMEWORK)
        lua.execute(utility_wheel.INSTALL)
        lua.execute('local s=__RenoDXUtilityWheel;originalWheel=s;originalAction=s.wheelPages[2].entries[1].action;language=1;translations=wheel_cn')
        lua.execute(utility_wheel.UPDATE)
        self.assertEqual(lua.eval('__RenoDXUtilityWheel.wheelPages[2].label'), '选择管理功能')
        self.assertEqual(lua.eval('__RenoDXUtilityWheel.wheelPages[2].entries[1].label'), '帝江号控制中枢')
        self.assertEqual(lua.eval('__RenoDXUtilityWheel.wheelPages[3].label'), CATALOG['Select Team'])
        self.assertIn(CATALOG['Active'], lua.eval('__RenoDXUtilityWheel.wheelPages[3].entries[1].label()'))
        lua.execute('language=0;translations=wheel_en')
        lua.execute(utility_wheel.UPDATE)
        self.assertEqual(lua.eval('__RenoDXUtilityWheel.wheelPages[2].label'), 'Select Management')
        lua.execute('assert(originalWheel==__RenoDXUtilityWheel and originalAction==__RenoDXUtilityWheel.wheelPages[2].entries[1].action)')


if __name__ == '__main__':
    unittest.main()
