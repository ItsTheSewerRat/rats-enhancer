// SPDX-License-Identifier: MIT
#include "../cvars/alteria.hpp"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <sstream>
#include <map>

namespace console { enum class Kind { Integer, Float, String, Boolean }; }
constexpr char kCVarWaitingStatus[]="Waiting";
#include <rats/cvars/settings.inl>
struct SharedCVar : CVarConfiguration {};
namespace alteria=wuwa::alteria;
#include "../menu/alteria_controls.inl"

int main(int argc,char** argv){
    using namespace wuwa::alteria;
    Source source;
    assert(source.Load("alteria.3") && source.tier==3 && source.Key()=="alteria.3");
    assert(!source.Load("alteria.5") && !source.Load("alteria.0.1.invalid"));
    source={4,std::string(40,'a')};
    auto key=source.Key();
    assert(source.Load(key) && source.revision==std::string(40,'a'));
    assert(source.Load("alteria.1.1.bundled") && source.Key()=="alteria.1");
    assert(source.Load("alteria.2.0."+std::string(40,'b')) && source.Key()=="alteria.2."+std::string(40,'b'));
    Files files;
    files.fill("\xef\xbb\xbf[Core.System]\r\nPaths=ignore\n[SystemSettings]\r\n"
        ";r.Disabled=1\nr.VRS.Enable=0\nr.Shadow.DistanceScale=3\nr.KuroDownsampleTranslucencyFullRes=true\n"
        "wp.Runtime.PlannedLoadingRangeScaleExtra=1.15\nr.Streaming.UsingKuroStreamingPriority=0\n"
        "r.A=0\nr.B=2\nr.C=1\nr.D=-1.25 ; comment\nr.E=1\nfoliage.CullAll=false\n"
        "[/Script/Engine.RendererSettings]\nr.MaxAnisotropy=16\nr.RayTracing.LoadConfig=1\n[LogFiles]\nPurgeLogsDays=1");
    Library data;
    assert(Parse(files,data) && data.configs[0].size()==11);
    assert(data.configs[0][1].number==1 && data.configs[0][2].decimal);
    const auto rows=AlteriaRows(&data,0,{});
    assert(rows.size()==18 && rows[0].name=="r.Shadow.MaxCSMResolution");
    assert(rows[7].name=="r.Shadow.DistanceScale" && rows[7].value==3);
    Library incoming_vrs;
    incoming_vrs.configs[0].push_back({"r.VRS.EnableImage",0,false});
    assert(AlteriaRows(&incoming_vrs,0,{}).back().category=="AlteriaX / Variable rate shading");
    assert(rows[8].widget==GraphicsWidget::Toggle);
    assert(rows[9].widget==GraphicsWidget::Slider && !rows[9].whole_numbers);
    for(const auto& row:rows)assert(!Excluded(row.name) && CVarCategoryRoot(row.category)=="AlteriaX");
    assert(rows[0].category=="AlteriaX / Shadows" && CVarCategoryRoot("AlteriaX custom")!="AlteriaX");
    console_graphics_settings.resize(2);
    for(auto& c:console_graphics_settings)c.saved=true;
    console_graphics_settings[0].name="r.A";
    console_graphics_settings[1].name="r.Streaming.PoolSize";
    console_graphics_settings[1].linked_to=0;
    assert(AlteriaKeep().empty());
    console_graphics_settings[1].name="r.VRS.Enable";
    const auto keep=AlteriaKeep();
    assert(keep.size()==2);
    bool streaming=false;
    for(const auto& row:AlteriaRows(&data,0,keep)){
        assert(row.name!="r.A" && row.name!="r.VRS.Enable");
        if(row.name=="r.Streaming.UsingKuroStreamingPriority")streaming=true;
    }
    assert(streaming);
    for(int tier=0;tier<5;++tier){
        const auto bundled=AlteriaRows(nullptr,tier,{});
        const auto range=std::find_if(bundled.begin(),bundled.end(),[](const auto& row){
            return row.name=="wp.Runtime.PlannedLoadingRangeScale";
        });
        constexpr double expected[]={1.0,1.0,0.9,0.6,0.4};
        assert(range!=bundled.end() && range->value==expected[tier] && range->enabled);
    }
    for(const auto bad:{"r.A=4","r.bad=NaN","r.bad=1;disabled\nbad key","r.bad=1.2x","r.bad=1e40","exec=1"}){
        auto invalid=files;
        invalid[4].insert(invalid[4].find("r.A="),std::string(bad)+"\n");
        assert(!Parse(invalid,data) && data.configs[0].size()==11);
    }
    auto expanded=files;
    expanded[4].insert(expanded[4].find("r.A="),"kuro.BirdFlock.Enable=0\nother.Unrelated=skip\n");
    Library filtered,reloaded;
    Files cleaned;
    assert(Parse(expanded,filtered,&cleaned) && filtered.configs[4].size()==12);
    assert(cleaned[4].starts_with("[SystemSettings]\n") && cleaned[4].find("kuro.BirdFlock.Enable=0\n")!=std::string::npos);
    for(const auto token:{"Paths","r.RayTracing.LoadConfig","[LogFiles]","other.Unrelated","r.VRS.Enable"})
        assert(cleaned[4].find(token)==std::string::npos);
    assert(Parse(cleaned,reloaded) && reloaded.configs[4].size()==12);
    const auto tier=AlteriaRows(&reloaded,4,{});
    assert(std::any_of(tier.begin(),tier.end(),[](const auto& row){
        return row.name=="kuro.BirdFlock.Enable" && row.widget==GraphicsWidget::Toggle && row.enabled && row.value==0;
    }));
    Library retired;
    const auto withoutExtra=AlteriaRows(&retired,0,{},&data);
    assert(std::none_of(withoutExtra.begin(),withoutExtra.end(),[](const auto& row){
        return row.name=="r.Shadow.DistanceScale";
    }));
    // Retire only old preset entries. Existing personal controls, linked
    // controls, changed values and a user-deleted entry must remain untouched.
    console_graphics_settings.clear();
    std::vector<SharedCVar> before,after;
    for(const char* name:{"r.Old","r.Updated","r.Edited","r.Linked","r.Personal","r.Collision"}){
        auto& entry=console_graphics_settings.emplace_back();
        entry.name=name;entry.saved=true;
        entry.category=entry.name=="r.Collision" || entry.name=="r.Personal"?"Custom":"AlteriaX / Shadows";
        if(entry.name=="r.Linked")entry.combined=true;
    }
    for(const char* name:{"r.Old","r.Updated","r.Edited","r.Linked","r.Deleted"})before.emplace_back().name=name;
    for(const char* name:{"r.Updated","r.Edited","r.Collision","r.Deleted","r.New"})after.emplace_back().name=name;
    std::set<std::string> preserve;
    const auto incoming=after;
    std::vector<AlteriaConflict> conflicts;
    PlanAlteriaUpdate(before,&after,&preserve,[](size_t i,const auto&){return i!=2;},false,&conflicts);
    assert(conflicts.size()==1 && conflicts.front().name=="r.Collision" && conflicts.front().category=="Custom");
    assert(preserve.size()==4 && preserve.contains("r.Personal") && preserve.contains("r.Collision")
        && preserve.contains("r.Linked") && preserve.contains("r.Edited") && !preserve.contains("r.Old"));
    assert(after.size()==2 && after[0].name=="r.Updated" && after[1].name=="r.New");
    after=incoming;
    conflicts.clear();preserve.clear();
    PlanAlteriaUpdate(before,&after,&preserve,[](size_t,const auto&){return false;},true,&conflicts);
    assert(conflicts.size()==1 && preserve.contains("r.Collision") && !preserve.contains("r.Edited"));
    assert(std::any_of(after.begin(),after.end(),[](const auto& row){return row.name=="r.Deleted";}));
    before.emplace_back().name="r.Personal";
    after=incoming;
    conflicts.clear();preserve.clear();
    PlanAlteriaUpdate(before,&after,&preserve,[](size_t,const auto&){return true;},false,&conflicts,{"r.Collision"});
    assert(conflicts.empty() && preserve.contains("r.Personal") && !preserve.contains("r.Collision"));
    assert(std::any_of(after.begin(),after.end(),[](const auto& row){return row.name=="r.Collision";}));
    Snapshot offline;
    offline.latest=std::string(40,'b');
    const auto download=detail::Publish(offline,files,{});
    assert(!std::strcmp(download,"Preset library downloaded.") && offline.library && offline.pending_cache);
    offline.latest=std::string(40,'c');
    const auto update=detail::Publish(offline,expanded,{});
    assert(!std::strcmp(update,"Preset library updated.") && offline.library->revision==offline.latest);
    auto previous=offline.library;
    files[4].clear();
    detail::Publish(offline,files,{});
    assert(offline.library==previous);
    assert(detail::Update(offline,false,{})==nullptr && offline.library && offline.pending_cache);
    if(argc>1) {
        Snapshot online,cached;
        Source applied;
        if(argc>2 && !applied.Load(argv[2]))return 1;
        const auto status=detail::Update(online,true,argv[1],applied);
        std::printf("%s %s\n",status,online.latest.c_str());
        if(!online.library || online.latest.empty() || online.pending_cache)return 1;
        if(!applied.revision.empty() && applied.revision!=online.latest) {
            assert(online.previous && online.previous->revision==applied.revision);
            assert(!online.previous->configs[applied.tier].empty());
            std::printf("Verified applied Config %d at %s\n",applied.tier+1,applied.revision.c_str());
        }
        detail::Update(cached,false,argv[1]);
        assert(cached.library && cached.library->revision==online.latest);
        for(int i=0;i<5;++i){
            const auto imported=AlteriaRows(cached.library.get(),i,{});
            std::printf("Config %d: %zu source entries, %zu controls\n",i+1,cached.library->configs[i].size(),imported.size());
            for(const auto& row:imported)assert(!Excluded(row.name) && row.value_valid);
            for(const auto& value:cached.library->configs[i]){
                assert(std::any_of(imported.begin(),imported.end(),[&](const auto& row){
                    return !_stricmp(row.name.c_str(),value.name.c_str()) && row.value==value.number;
                }));
            }
        }
    }
}
