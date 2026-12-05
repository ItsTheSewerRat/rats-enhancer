"""Observed visibility and transparent reveal regressions for HUD hotkeys."""
from pathlib import Path
import sys
import types
import unittest


enhancer = Path(__file__).resolve().parents[1]
fixture = Path(__file__).parent / 'fixtures/ui/auto_hide.py'
base = types.ModuleType('hud_fixture')
base.__file__ = str(fixture)
exec(compile(fixture.read_text().replace('__RenoDXUIVisibility', '__RenoDXMiniUIVisibility'),
             str(fixture), 'exec'), base.__dict__)
base.SOURCE = (enhancer / 'ui/ui_visibility_script.hpp').read_text().split('R"lua(', 1)[1].split(')lua"', 1)[0]


class NativeVisibilityTests(unittest.TestCase):
    setUp = base.AutoHideTests.setUp
    check = base.AutoHideTests.check

    def test_snapshot_tracks_auto_hide_and_hover_reveal(self):
        self.check('''step(0)
            assert(__RenoDXMiniUIVisibility.visibility():find('16=0;',1,true))
            step(4)
            assert(__RenoDXMiniUIVisibility.visibility():find('16=1;',1,true))
            questRect.inside=true;step(5)
            assert(__RenoDXMiniUIVisibility.visibility():find('16=0;',1,true))
        ''')

    def test_transparency_survives_manual_show_and_resume_auto_hide(self):
        self.check('''questGraphic.color.a=.8
            ruleset={[16]={transparency=50,autoHide=true,idle=3,revealHover=true}}
            step(0);step(4);assert(questGraphic.color.a==0)
            ruleset={[16]={transparency=50,hidden=false,autoHide=false}}
            step(5);step(6)
            assert(math.abs(questGraphic.color.a-.4)<.0001 and questGraphic.enabled)
            ruleset={[16]={transparency=50,autoHide=true,idle=3,revealHover=true}}
            step(7);step(8);assert(math.abs(questGraphic.color.a-.4)<.0001)
            step(11);assert(questGraphic.color.a==0)
            step(12,0,{})
            assert(questGraphic.color.a==.8 and questGraphic.enabled)
        ''')

    def test_unavailable_widget_is_not_reported_as_hidden(self):
        self.check('''step(0);step(4);panels[2]=nil;step(5)
            assert(not __RenoDXMiniUIVisibility.visibility():find('16=',1,true))
        ''')


class ElementVisibilityTests(unittest.TestCase):
    setUp = base.ElementVisibilityTests.setUp
    check = base.AutoHideTests.check

    def test_group_snapshot_includes_visible_independent_child(self):
        self.check('''ruleset.inventory.hidden=true;ruleset.character.hidden=false
            step(0)
            local report=__RenoDXMiniUIVisibility.visibility()
            assert(report:find('inventory=1;',1,true))
            assert(report:find('character=0;',1,true))
            assert(report:find('128=0;',1,true))
        ''')

    def test_transparent_child_reveals_without_revealing_sibling(self):
        self.check('''ruleset.inventory.autoHide=true;ruleset.inventory.idle=3
            ruleset.inventory.transparency=25;ruleset.inventory.revealHover=true
            ruleset.character.autoHide=true;ruleset.character.idle=3
            step(0);step(4);step(4.2)
            inventory.inside=true;step(5);step(5.2)
            assert(math.abs(inventoryGraphic.color.a-.75)<.0001)
            assert(not charactersGraphic.enabled or charactersGraphic.color.a==0)
            local report=__RenoDXMiniUIVisibility.visibility()
            assert(report:find('inventory=0;',1,true) and report:find('character=1;',1,true))
        ''')


if __name__ == '__main__':
    unittest.main()
