// SPDX-License-Identifier: MIT
#include <imgui.h>
#include <rats/cvars/hotkeys.hpp>
#include <algorithm>
#include <cassert>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iomanip>
#include <locale>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

// Persistence is deliberately inactive: these fixtures exercise the real batch,
// clipboard and import-review code without a running game or user configuration.
namespace reshade {
template<class T> void set_config_value(void*,const char*,const char*,const T&) {}
template<class T> bool get_config_value(void*,const char*,const char*,T&) { return false; }
bool get_config_value(void*,const char*,const char*,char*,size_t*) { return false; }
}
namespace console { enum class Kind {Integer,Float,String,Boolean}; }
namespace hotkeys = rats::cvars::hotkeys;
namespace i18n { const char* Tr(const char* v){return v;} const char* Label(const char* v){return v;} }
constexpr char kCVarWaitingStatus[]="Waiting for runtime";
#include <rats/cvars/settings.inl>
const char* kConfigSection="test";
const char* kCVarSharePrefix="WuWa-CVars";
const char* kCVarShareName="WuWa";
struct GraphicsControl { std::string key;double value=0;bool enabled=false;uint32_t hotkey=0; };
constexpr size_t kConsoleGraphicsControlBase=0;
std::vector<GraphicsControl> graphics_controls;
int hotkey_capture=-2;
#include <rats/cvars/config.inl>
bool ConflictsWithGameHotkeys(const std::set<uint32_t>& keys){return keys.contains(0x141);}
void DrawPresetDescription(size_t){}
#include <rats/cvars/share.inl>

int main() {
    std::vector<CVarDraft> drafts;
    std::string error;
    assert(ParseCVarBatch("r.Color.OutputSaturation=0.25, r.Color.OutputContrast 1.2\ns.Example=1,2,3",&drafts,&error));
    assert(drafts.size()==3 && drafts[0].value==.25 && drafts[1].value==1.2);
    assert(drafts[2].text && drafts[2].literal=="1,2,3");
    assert(ParseCVarBatch("s.Example=\" 1,2,3 \"\nr.ReadOnly",&drafts,&error));
    assert(drafts[0].literal==" 1,2,3 " && !drafts[1].has_value && !drafts[1].enabled);
    assert(!ParseCVarBatch("r.Test=1\nR.Test=2",&drafts,&error));
    assert(!ParseCVarBatch("r.Test=\"unfinished",&drafts,&error));
    assert(!ParseCVarBatch("r.Test=nan",&drafts,&error));
    const auto first=AddCVar("r.Color.OutputSaturation");
    const auto second=AddCVar("r.Color.OutputContrast");
    const auto third=AddCVar("s.Example");
    auto& a=console_graphics_settings[first];
    a.saved=true;a.value=.25;a.value_valid=true;a.enabled=true;a.widget=GraphicsWidget::Slider;
    a.label="Saturation";a.category="Color";a.minimum=0;a.maximum=2;
    a.combined=true;a.group_value=.25;
    graphics_controls[first].hotkey=0x142;
    auto& b=console_graphics_settings[second];
    b.saved=true;b.value=1;b.value_valid=true;b.linked_to=first;b.linked_scale=2;b.linked_offset=.5;
    b.category="Color";
    auto& c=console_graphics_settings[third];
    c.saved=true;c.kind=console::Kind::String;c.text=std::make_unique<CVarText>();c.text->value=" 1,2,3 ";
    c.category="Text";
    cvar_control_order={"s.Example","r.Color.OutputSaturation"};cvar_category_order={"Text","Color"};
    cvar_control_reverse=true;cvar_category_sort=1;
    std::vector<SharedCVar> rows;
    SharedCVarLayout layout;
    const auto legacy=ExportCVarSetup();
    assert(legacy.starts_with("WuWa-CVars/2 "));
    assert(ParseCVarSetup(legacy.c_str(),&rows,&error,&layout));
    assert(rows.size()==3 && rows[0].hotkey==0x142 && rows[1].linked_to==0 && rows[1].linked_scale==2);
    assert(rows[2].is_text && rows[2].text==" 1,2,3 " && layout.controls[0]=="s.Example");
    assert(layout.control_reverse && layout.category_sort==1);
    assert(ReviewCVarImport(&rows,false,false).error.empty());
    rows[0].hotkey=0x141;
    assert(!ReviewCVarImport(&rows,false,false).error.empty());
    a.custom_description="custom \"description\"";a.show_game_description=true;a.group_description="linked group";
    kCVarSharePrefix="SilverPalace-CVars";kCVarShareName="Silver Palace";
    const auto current=ExportCVarSetup();
    assert(current.starts_with("SilverPalace-CVars/3 "));
    assert(ParseCVarSetup(current.c_str(),&rows,&error,&layout));
    assert(rows[0].custom_description==a.custom_description && rows[0].show_game_description && rows[0].group_description=="linked group");
    assert(!ParseCVarSetup(legacy.c_str(),&rows,&error));
    assert(!ParseCVarSetup((current+" trailing").c_str(),&rows,&error));
    assert(!ParseCVarSetup(current.substr(0,current.size()-8).c_str(),&rows,&error));
    std::puts("Shared CVar batch, clipboard, links and hotkey review: PASS");
}
