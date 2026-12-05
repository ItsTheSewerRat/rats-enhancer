"""Reusable native menu tests; no Enhancer custom-menu dependency."""
from pathlib import Path
import sys, unittest
from lupa import LuaRuntime
from unity_fixture import FIXTURE
ROOT=Path(__file__).resolve().parents[2]
def script(path):
 return path.read_text().split('R"lua(',1)[1].split(')lua"',1)[0]
BACKEND=script(ROOT/'ui/native_menu/unity.hpp')+script(ROOT/'ui/native_menu/endfield.hpp')
class MenuTests(unittest.TestCase):
 def setUp(self):
  self.lua=LuaRuntime(unpack_returned_tuples=True)
  self.lua.execute(FIXTURE);self.lua.execute(BACKEND)
  self.lua.execute("""
   testMenu=RenoDXEndfieldMenu.Create({id='testMenu',title='Framework Test',pages={{id='System',nativeIcon='gameSetting_other'},{id='Graphics',nativeIcon='gameSetting_video'},{id='Shortcuts'},{id='Tracker'}}})
   testMenu.resetSprite={name='embedded_reset'};testMenu.panelSprite={name='rounded_surface'}
  """)
 def test_open_close_restores_native_state(self):
   self.lua.execute("local s=testMenu;s.apply({toggle=1});assert(s.open and cursor and not camera);s.apply({toggle=2});CS.UnityEngine.Time.unscaledTime=.2;callbacks[1]();assert(not s.open and not cursor and camera and recovered)")
 def test_framework_second_menu_without_enhancer_extensions(self):
   self.lua.globals().exampleMenu=self.lua.execute((ROOT/'ui/native_menu/examples/photo_menu.lua').read_text())
   self.lua.execute(r"""
    local menu=exampleMenu
    menu.apply({toggle=1,rows={
     {id='746f67676c65',page='50686f746f',section='',label='47726964',kind='toggle',value=0,min=0,max=1,step=1,reset=true,display='',tip='',enabled=true,options={}},
     {id='616374696f6e',page='50686f746f',section='',label='43617074757265',kind='action',value=0,min=0,max=1,step=1,reset=false,display='',tip='',enabled=true,options={}},
    }})
    assert(menu.open and menu.nativeView.tabTitleTxt.text=='Photo Tools / Photo')
    assert(not menu.wheelPages and not menu.showRegions and not menu.regionRows)
    menu.controls['746f67676c65'].toggle.fn(true)
    menu.controls['616374696f6e'].button.onClick.fn()
    local _,err,payload=menu.apply({})
    assert(err=='' and payload:find('1 746f67676c65 1',1,true) and payload:find('2 616374696f6e 1',1,true))
    assert(#testMenu.queue==0)
    -- A closed instance's watchdog must not release another menu's cursor/camera.
    CS.UnityEngine.Time.unscaledTime=4;menu.apply({});callbacks[1]()
    assert(cursor and not camera and menu.open)
    testMenu.show();assert(not testMenu.open)
    menu.nav.About.toggle.onValueChanged.fn(true);assert(menu.page=='About' and menu.nativeView.tabTitleTxt.text=='Photo Tools / About')
    local tick=menu.tick;menu.destroy();menu.destroy()
    assert(not _G.__RenoDXPhotoMenuExample and not callbacks[tick] and not menu.open and camera and not cursor)
    assert(menu.apply({toggle=2})==false)
    local replacement=RenoDXEndfieldMenu.Create({id='__RenoDXPhotoMenuExample',title='Replacement',pages={{id='Only'}}})
    assert(replacement~=menu and replacement.page=='Only');replacement.destroy()
   """)
 def test_framework_custom_control_extension(self):
   self.lua.execute(r"""
    local menu=RenoDXEndfieldMenu.Create({id='CustomMenu',title='Custom',pages={{id='A'}},install=function(s,ui)
     s.actions.inspect=function(c) ui.emit(c.row.id,'inspect') end
    end})
    menu.apply({toggle=1,rows={{id='61',page='41',section='',label='41',kind='inspect',value=0,min=0,max=1,step=1,reset=false,display='Inspect',tip='',enabled=true,options={}}}})
    menu.controls['61'].button.onClick.fn()
    assert(menu.queue[1]=='1 61 inspect');menu.destroy()
   """)
 def test_modal_owned_by_game_is_not_closed(self):
   self.lua.execute("UIManager:Open(2);local host=UIManager.m_openedPanels[2];testMenu.apply({toggle=1});assert(not testMenu.open and UIManager.m_openedPanels[2]==host)")
 def test_escape_and_watchdog(self):
   self.lua.execute("local s=testMenu;s.apply({toggle=1});esc=true;callbacks[1]();CS.UnityEngine.Time.unscaledTime=.2;callbacks[1]();assert(not s.open and not cursor);esc=false;s.apply({toggle=2});CS.UnityEngine.Time.unscaledTime=4;callbacks[1]();assert(not s.open and camera)")
 def test_native_prefab_controls_and_close_are_used(self):
   self.lua.execute("local s=testMenu;s.apply({toggle=1});assert(s.root.transform.anchoredPosition3D.z==0 and s.root.components.Canvas.enabled and s.root.components.Canvas.planeDistance==100 and s.root.components.Canvas.sortingOrder==21 and s.root.components.GraphicRaycaster.enabled);assert(s.menuAnimation.entered and s.nav.Graphics.nativeIcon=='icon_settings_video');assert(s.closeButton.targetGraphic==s.nativeView.btnClose.targetGraphic and s.closeButton.colors.highlightedColor[3]==.2);s.closeButton.onClick.fn();CS.UnityEngine.Time.unscaledTime=CS.UnityEngine.Time.unscaledTime+.016;assert(not s.open and not cursor)")
 def test_native_rows_scroll_without_artificial_paging(self):
   self.lua.execute(r"local rows={};for i=1,100 do rows[i]={id=tostring(i),page='53797374656d',section='54657374',label='54657374',display='',tip='',kind='toggle',value=0,min=0,max=1,step=1,enabled=true} end;local s=testMenu;s.apply({toggle=1,rows=rows});assert(s.itemCells.count==100);s.controls['1'].toggle.fn(true);local a,b,c=s.apply({toggle=1});assert(c=='1\n1 1 1');local a,b,c=s.apply({toggle=1,ack=1});assert(c=='1\n')")
 def test_native_slider_and_dropdown_keep_values_without_echo(self):
   self.lua.execute(r"local s=testMenu;local rows={{id='s',page='53797374656d',section='',label='53',display='302e35',tip='',kind='number',value=.5,min=0,max=1,step=.01,enabled=true},{id='c',page='53797374656d',section='',label='43',display='42',tip='',kind='choice',value=1,min=0,max=2,step=1,options={'41','42','43'},enabled=true}};s.apply({toggle=1,rows=rows});assert(s.controls.s.slider.value==.5 and s.controls.s.input.text=='0.5');assert(s.controls.c.dropdown.index==1);assert(#s.queue==0);s.controls.c.dropdown.select(2);s.controls.s.slider.onValueChanged.fn(.75);local a,b,c=s.apply({toggle=1});assert(c=='1\n1 c 2\n2 s 0.75')")
 def test_edits_retry_until_ack_and_ignore_stale_values(self):
   self.lua.execute(r"""
    local s=testMenu
    local function row(v)return {id='value',page='53797374656d',section='',label='56',display=v==.5 and '302e35' or '302e3735',tip='',kind='number',value=v,min=0,max=1,step=.01,enabled=true}end
    s.apply({toggle=1,rows={row(.5)}});s.controls.value.slider.onValueChanged.fn(.75)
    local _,_,first=s.apply({toggle=1,rows={row(.5)},ack=0})
    assert(s.controls.value.slider.value==.75 and s.controls.value.input.text=='0.75')
    local _,_,retry=s.apply({toggle=1});assert(first==retry)
    local _,_,done=s.apply({toggle=1,rows={row(.75)},ack=1})
    assert(done=='1\n' and #s.queue==0 and s.pendingEdits.value==nil and s.controls.value.slider.value==.75)
   """)
 def test_typed_slider_validation_reset_and_key_capture(self):
   self.lua.execute(r"""
    local s=testMenu
    s.apply({toggle=1,rows={
     {id='fps',page='53797374656d',section='',label='465053',display='313230',tip='',kind='number',value=120,min=0,max=480,step=1,enabled=true,reset=true},
     {id='key',page='53797374656d',section='',label='4b6579',display='',tip='',kind='key',value=0,min=0,max=2047,step=1,enabled=true,reset=true}}})
    s.controls.fps.input.onEndEdit.fn('144');assert(s.controls.fps.slider.value==144)
    s.controls.fps.input.onEndEdit.fn('999');assert(s.controls.fps.slider.value==480)
    s.controls.fps.input.onEndEdit.fn('invalid');assert(#s.queue==2)
    s.controls.fps.reset.onClick.fn();s.controls.key.button.onClick.fn()
    assert(s.controls.key.label.text=='Press a key...')
    local _,_,payload=s.apply({toggle=1})
    assert(payload=='1\n1 fps 144\n2 fps 480\n3 fps reset\n4 key capture')
   """)
 def test_collapsed_rows_release_controls_and_text_has_no_button(self):
   self.lua.execute(r"""
    local s=testMenu
    local function header(v)return {id='section:aa',page='53797374656d',section='',label='41626f7574',display='',tip='',kind='section',value=v,min=0,max=1,step=1,enabled=true}end
    s.apply({toggle=1,rows={header(1),{id='info',page='53797374656d',section='',label='475055',display='525458',tip='',kind='text',value=0,min=0,max=0,step=0,enabled=false}}})
    assert(s.controls.info.info.text=='GPU' and s.controls.info.valueText.text=='RTX' and not s.controls.info.button and s.itemCells.count==0 and #s.customRows==2)
    s.apply({toggle=1,rows={header(0)}})
    assert(s.itemCells.count==0 and #s.customRows==1 and s.controls.info==nil and s.controls['section:aa'].section.text=='>  About')
   """)
 def test_headers_have_separate_surface_and_pointer_bounds(self):
   self.lua.execute(r"""
    local s=testMenu;local rows={}
    for i=1,3 do rows[i]={id='section:'..i,page='53797374656d',section='',label='41626f7574',display='',tip='',kind='section',value=0,min=0,max=1,step=1,enabled=true} end
    s.apply({toggle=1,rows=rows})
    assert(s.itemCells.count==0 and #s.customRows==3)
    local previousBottom=0
    for i=1,3 do
     local c=s.controls['section:'..i];local hit=c.header.transform;local card=hit.parent
     local top=-card.anchoredPosition.y
     assert(top>previousBottom and hit.anchoredPosition.y==0 and hit.sizeDelta.y==card.sizeDelta.y)
     assert(s.rowWidth==1800 and c.section.rectTransform.sizeDelta.x==1616);assert(hit.sizeDelta.x==s.rowWidth-96 and hit.pivot.y==1 and card.pivot.y==1)
     assert(c.section.transform.parent==hit and not c.section.raycastTarget)
     assert(c.header.targetGraphic.sprite.name=='rounded_surface');assert(c.header.colors.fadeDuration==0 and c.header.targetGraphic.initialTint==c.header.colors.normalColor);assert(c.header.targetGraphic.raycastTarget and c.header.colors.highlightedColor[1]>c.header.colors.normalColor[1])
     assert(c.header.colors.pressedColor[1]>c.header.colors.highlightedColor[1])
     previousBottom=top+card.sizeDelta.y
    end
    s.controls['section:2'].header.onClick.fn()
    assert(s.queue[1]=='1 @section 2 1')
   """)
 def test_text_rows_share_one_card_and_refresh_together(self):
   self.lua.execute(r"""
    local s=testMenu;local rows={}
    for i=1,5 do rows[i]={id='text'..i,page='53797374656d',section='',label='475055',display='525458',tip='',kind='text',value=0,min=0,max=0,step=0,enabled=false} end
    s.apply({toggle=1,rows=rows})
    assert(s.itemCells.count==0 and #s.customRows==1 and #s.textGroups==1)
    assert(s.controls.text1.group==s.controls.text5.group)
    assert(s.controls.text1.info.text=='GPU' and s.controls.text1.valueText.text=='RTX');assert(s.controls.text1.valueText.rectTransform.anchoredPosition.x==s.controls.text5.valueText.rectTransform.anchoredPosition.x)
    assert(s.customRows[1].transform.sizeDelta.y>=182)
   """)
 def test_search_is_fixed_above_viewport_and_footer_description_hidden(self):
   self.lua.execute(r"""
    local s=testMenu;s.apply({toggle=1})
    local toolbar=s.search.transform.parent;local viewport=s.scroll.viewport
    assert(toolbar.parent==s.root.transform and not toolbar:IsChildOf(viewport))
    assert(layoutResolved and toolbar.anchoredPosition.x==52 and toolbar.anchoredPosition.y==-118 and viewport.offsetMax.y==-88);assert(s.search.transform.sizeDelta.x==560 and s.search.transform.anchoredPosition.x==0 and s.search.textViewport.anchoredPosition.x==42)
    assert(s.nativeView.viewContent.parent==viewport and viewport:GetComponent('Mask').softness.y==24);assert(viewport.parent.offsetMax.y==-110);assert(s.scroll.stopped and s.scroll.verticalNormalizedPosition==1)
    assert(not s.nativeView.footerDescription.gameObject.activeSelf and s.nativeView.resetBtn.gameObject.activeSelf)
   """)
 def test_reset_is_fixed_icon_target_outside_native_control(self):
   self.lua.execute(r"""
    local s=testMenu
    s.apply({toggle=1,rows={{id='fps',page='53797374656d',section='',label='465053',display='313230',tip='',kind='number',value=120,min=0,max=480,step=1,enabled=true,reset=true}}})
    local reset=s.controls.fps.reset;local r=reset.transform
    assert(r.sizeDelta.x==44 and r.sizeDelta.y==44 and r.anchorMin.x==r.anchorMax.x)
    assert(r.anchoredPosition.x==-96 and r.parent==s.itemCells.cells[1].rectTransform)
    assert(r.children[1].gameObject.components.Image.sprite.name=='embedded_reset')
    assert(reset:GetComponentInChildren('Text')==nil and reset:GetComponent('Image').raycastTarget);assert(reset.targetGraphic.sprite.name=='rounded_surface')
    reset.onClick.fn();assert(s.queue[1]=='1 fps reset')
   """)
 def test_slider_field_does_not_cover_track_and_dropdown_has_overlay_canvas(self):
   self.lua.execute(r"""
    local s=testMenu
    s.apply({toggle=1,rows={
     {id='fps',page='53797374656d',section='',label='465053',display='313230',tip='',kind='number',value=120,min=0,max=480,step=1,enabled=true,reset=true},
     {id='quality',page='53797374656d',section='',label='51',display='41',tip='',kind='choice',value=0,min=0,max=1,step=1,options={'41','42'},enabled=true}}})
    local field=s.controls.fps.input;local r=field.transform
    assert(r.anchorMin.x==1 and r.anchorMax.x==1 and r.sizeDelta.x==110)
    assert(s.controls.fps.slider.transform.offsetMax.x==-126)
    assert(field.textViewport~=r and field.textComponent.transform.parent==field.textViewport)
    assert(field.characterValidation==CS.TMPro.TMP_InputField.CharacterValidation.Integer);assert(field.caretWidth==0 and #s.inputs>=2);assert(r.parent==s.itemCells.cells[1].rectTransform)
    field.onSelect.fn();assert(field.isFocused)
    field.caretPosition=1;field.textComponent.textInfo={characterCount=1,characterInfo={[0]={origin=0,xAdvance=18,ascender=-8,descender=-30}}}
    callbacks[1]()
    local caret=s.inputs[#s.inputs];assert(caret.rect.anchoredPosition.x==18 and caret.rect.anchoredPosition.y==-8 and caret.rect.sizeDelta.y==22)
    field.text='';field.caretPosition=0;caret.probe.textInfo={characterCount=1,characterInfo={[0]={origin=0,xAdvance=12,ascender=-9,descender=-29}}}
    callbacks[1]();assert(caret.rect.anchoredPosition.x==0 and caret.rect.anchoredPosition.y==-9 and caret.rect.sizeDelta.y==20)
    s.controls.fps.slider.onValueChanged.fn(160);assert(s.queue[1]=='1 fps 160')
    s.controls.quality.dropdown.onToggleOptList.fn(true)
    local list=s.itemCells.cells[2].itemControl.rectTransform
    assert(list.gameObject:GetComponent(CS.UnityEngine.Canvas).sortingOrder==s.root:GetComponent('Canvas').sortingOrder+20)
    assert(list.gameObject:GetComponent('Raycaster')~=nil)
   """)
 def test_slider_wire_format_with_comma_decimal_locale(self):
   self.lua.execute(r"""
    local s=testMenu
    s.apply({toggle=1,rows={{id='value',page='53797374656d',section='',label='56',display='31',tip='',kind='number',value=1,min=0,max=10,step=.01,enabled=true}}})
    local original=string.format
    string.format=function(fmt,...)local result=original(fmt,...);return (result:gsub('%.',','))end
    assert(not s.controls.value.slider.snapStep and not s.controls.value.slider.wholeNumbers)
    s.controls.value.slider.onValueChanged.fn(9.991)
    string.format=original
    local wire=s.queue[1]:match('^1 value (.+)$')
    assert(wire and not wire:find(',',1,true) and tonumber(wire)==9.99)
    s.apply({toggle=1,ack=0,rows={{id='value',page='53797374656d',section='',label='56',display='31',tip='',kind='number',value=1,min=0,max=10,step=.01,enabled=true}}})
    assert(s.controls.value.slider.value==9.99)
   """)
 def test_search_debounces_typing(self):
   self.lua.execute(r"""
    local s=testMenu;s.apply({toggle=1})
    assert(s.search.placeholder.text=='Search this category...');local outline=s.search.gameObject:GetComponent('Outline');s.search.onSelect.fn();assert(outline.enabled);s.search.onDeselect.fn();assert(not outline.enabled);s.search.onValueChanged.fn('camera');callbacks[1]();assert(#s.queue==0)
    CS.UnityEngine.Time.unscaledTime=.21;callbacks[1]()
    local _,_,payload=s.apply({toggle=1});assert(payload=='1\n1 @search camera')
   """)

if __name__=='__main__':unittest.main()
