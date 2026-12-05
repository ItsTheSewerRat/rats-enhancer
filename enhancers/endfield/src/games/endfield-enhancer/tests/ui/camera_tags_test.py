from pathlib import Path
import unittest
from lupa import LuaRuntime
SOURCE = (Path(__file__).resolve().parents[2] / 'ui/camera_tags.hpp').read_text().split('R"lua(',1)[1].split(')lua"',1)[0]
class Tags(unittest.TestCase):
    def setUp(self):
        self.lua=LuaRuntime(unpack_returned_tuples=True)
        self.lua.execute("""
          GameWorld={isInited=true,worldInfo={curLevelId='map_internal_123'}}
          GameInstance={playerController={mainCharacter={templateData={id='char_internal_42'}}}}
          Tables={characterTable={char_internal_42={name='Endministrator'}},levelDescTable={map_internal_123={showName='Valley IV'}}}
        """)
    def tag(self,relative):
        return self.lua.execute('local relative='+str(relative).lower()+'\n'+SOURCE)
    def test_display_names(self):
        self.assertEqual(bytes.fromhex(self.tag(True)[2]).decode(), 'Endministrator')
        self.assertEqual(bytes.fromhex(self.tag(False)[2]).decode(), 'Valley IV')
    def test_unicode(self):
        self.lua.execute("Tables.characterTable.char_internal_42.name='管理员'")
        self.assertEqual(bytes.fromhex(self.tag(True)[2]).decode(), '管理员')
    def test_missing_name_fails_without_id_fallback(self):
        self.lua.execute('Tables.levelDescTable.map_internal_123=nil')
        self.assertFalse(self.tag(False)[0])
if __name__=='__main__':unittest.main()
