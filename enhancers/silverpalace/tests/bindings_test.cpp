// SPDX-License-Identifier: MIT
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "../ui/method.hpp"
#include "../ui/resolutions.hpp"
#include "../camera/method.hpp"
#include "../sound/preset.hpp"
#include "../sound/browser.hpp"
#include "../sound/filter_index.hpp"
#include <cassert>
#include <cstdio>

using namespace silverpalace::engine;

void CheckResolutions() {
    using namespace silverpalace::resolutions;
    struct Request {
        int mode, valid = 1;
        std::string list;
    } request{2, 1, {}};
    Lua api;
    api.to_integer = [](void* state, int index, int* valid) -> int64_t {
        assert(index == 1);
        const auto* args = static_cast<Request*>(state);
        *valid = args->valid;
        return args->mode;
    };
    api.push_string = [](void* state, const char* text) -> const char* {
        static_cast<Request*>(state)->list = text;
        return text;
    };
    api.original = [](void* state) { static_cast<Request*>(state)->list = "native"; return 3; };
    const auto window = reinterpret_cast<HWND>(&request);
    auto query = [&](SIZE size, unsigned expected) {
        request.list.clear();
        unsigned count = 0;
        const auto result = api.Query(&request, window, [&](HWND hwnd) {
            assert(hwnd == window && request.mode == 2 && request.valid);
            return size;
        }, [&](SIZE current, unsigned n) {
            assert(current.cx == size.cx && current.cy == size.cy);
            count = n;
        });
        assert(count == expected);
        if (!expected) {
            assert(result == 3 && request.list == "native");
            return;
        }
        assert(result == 1 && !request.list.empty());
        std::set<std::string> seen;
        for (size_t i = 0; i < request.list.size();) {
            const auto end = request.list.find('#', i);
            const auto label = request.list.substr(i, end-i);
            const auto split = label.find('x');
            assert(split != std::string::npos && seen.insert(label).second);
            assert(std::stoi(label.substr(0, split)) <= size.cx && std::stoi(label.substr(split+1)) <= size.cy);
            if (end == std::string::npos) break;
            i = end+1;
        }
        assert(seen.size() == count);
    };
    query({3440,1440},17);
    assert(request.list.starts_with("2560x1440#") && request.list.ends_with("#1280x720"));
    query({5120,1440},17);
    query({2560,1440},17);
    query({1920,1080},12);
    assert(request.list.starts_with("1920x1080#"));
    query({1280,720},1);
    assert(request.list == "1280x720");
    query({3840,2160},23);
    query({0,0},0);
    query({1280,719},0);
    query({1279,1080},0);
    for (int mode : {0, 1, 3}) { request.mode = mode; query({3440,1440},0); }
    request.mode = 2;
    request.valid = 0;
    query({3440,1440},0);
    assert(api.Query(&request, nullptr, [](HWND) -> SIZE { assert(false); return {}; }, [](SIZE, unsigned) { assert(false); }) == 3);

    const Calls first{{1,2,3}}, second{{2,1,4}}, exclude{{2}};
    assert(first.Shared(second, exclude) == 1);
    assert(!first.Shared(second, {}) && !first.Shared(exclude, exclude));
}

// The executable fixture is mapped as data. Check exports without calling them.
void CheckSoundExports(const unsigned char* bytes, const IMAGE_NT_HEADERS64& nt) {
    const auto& exports = nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    assert(exports.VirtualAddress && exports.Size >= sizeof(IMAGE_EXPORT_DIRECTORY));
    const auto& names = *reinterpret_cast<const IMAGE_EXPORT_DIRECTORY*>(bytes + exports.VirtualAddress);
    const auto strings = reinterpret_cast<const DWORD*>(bytes + names.AddressOfNames);
    const auto ordinals = reinterpret_cast<const WORD*>(bytes + names.AddressOfNameOrdinals);
    const auto addresses = reinterpret_cast<const DWORD*>(bytes + names.AddressOfFunctions);
    silverpalace::sound::Engine api;
    api.Bind([&](const char* name) -> const unsigned char* {
        for (DWORD i = 0; i < names.NumberOfNames; ++i) {
            if (std::strcmp(reinterpret_cast<const char*>(bytes + strings[i]), name) != 0) continue;
            assert(ordinals[i] < names.NumberOfFunctions);
            const auto rva = addresses[ordinals[i]];
            assert(rva && rva < nt.OptionalHeader.SizeOfImage);
            assert(rva < exports.VirtualAddress || rva - exports.VirtualAddress >= exports.Size);
            return bytes + rva;
        }
        return nullptr;
    });
    assert(api.initialized && api.state && api.set_effect);
    assert(api.load && api.unload && api.post && api.positioning);
    std::puts("Wwise mixer, SoundBank exports verified");
}

void CheckAudioInit() {
    using namespace silverpalace::sound;
    // Minimal bus shape with the two HDR properties and center channel setting.
    std::vector<uint8_t> input(32+12+61), result;
    const auto put = [&](size_t pos, auto value) {
        static_assert(sizeof(value)==4);
        std::memcpy(input.data()+pos,&value,4);
    };
    put(0,0x44484b42u); put(4,24u); put(8,154u); put(12,ShortId("init")); put(24,16261u);
    put(32,0x43524948u); put(36,65u); put(40,1u);
    constexpr size_t bus = 44;
    input[bus]=8; put(bus+1,56u); put(bus+5,430599249u); put(bus+9,3803692087u);
    put(bus+13,0x291d1c03u); put(bus+17,2.f); put(bus+21,.08f); put(bus+25,100.f);
    input[bus+29]=1; input[bus+30]=0x15; input[bus+42]=1;
    BankSettings cfg;
    assert(!InitBank::Prepare(input,cfg,&result));
    cfg.bypass=true;
    assert(InitBank::Prepare(input,cfg,&result) && result[bus+42]==0);
    result[bus+42]=1;
    assert(result==input);
    cfg.bypass=false;
    cfg.threshold_override=true;
    cfg.threshold=-6;
    cfg.ratio=3;
    cfg.release=125;
    assert(InitBank::Prepare(input,cfg,&result) && result.size()==input.size()+5);
    assert(InitBank::Word(result,36)==70 && InitBank::Word(result,bus+1)==61);
    assert(InitBank::Word(result,bus+18)==std::bit_cast<uint32_t>(-6.f));
    assert(InitBank::Word(result,bus+22)==std::bit_cast<uint32_t>(3.f));
    assert(InitBank::Word(result,bus+26)==std::bit_cast<uint32_t>(.125f));
    assert(InitBank::Word(result,bus+30)==std::bit_cast<uint32_t>(100.f));
    for (size_t n=0; n<input.size(); ++n)
        assert(!InitBank::Prepare({input.data(),n},cfg,&result));
    cfg.focus_low=0;
    assert(!InitBank::Prepare(input,cfg,&result));
    cfg.focus_low=25;
    input[bus+42]=0;
    assert(!InitBank::Prepare(input,cfg,&result));
}

#include "channels.inl"

void CheckBundledRouting() {
    using namespace silverpalace::sound;
    Catalog bank;
    const auto names=Bundle::Labels();
    assert(names->size()==14178);
    assert(!Bundle::Filters().empty());
    assert(Bundle::Routing().data()==Bundle::Routing().data());
    assert(bank.Seed(Bundle::Routing()));
    CheckChannels(bank);
    MixerIndex tree;
    tree.Rebuild(bank,*names);
    assert(tree.named==1122 && tree.named==bank.buses.size() && tree.order.size()==185);
    assert(tree.entries.at(ShortId("Char_Mov_SP")).groups.size()==4);
    // Each bus stays reachable exactly once in the main view, including
    // technical outputs and the direct elements in the target picker.
    std::set<Id> reached;
    std::set<std::string> titles;
    const auto visit=[&](auto&& self,Id id,Category category)->void {
        const auto& e=tree.entries.at(id);
        assert(e.category==category && category!=Category::other);
        assert(reached.insert(id).second && e.parent==bank.buses.at(id));
        assert(!e.title.empty() && e.title.find('_')==std::string::npos && titles.insert(e.title).second);
        for (auto child:e.groups) if (tree.entries.at(child).category==category) self(self,child,category);
        for (auto leaf:e.leaves) self(self,leaf,category);
    };
    for (size_t i=1;i<tree.roots.size();++i)
        for (auto id:tree.roots[i]) visit(visit,id,static_cast<Category>(i));
    assert(reached.size()==bank.buses.size() && tree.searchable.size()==reached.size());
    const auto has=[&](Category view,std::string_view text,std::string_view raw) {
        const auto hits=tree.Find(view,RouteIndex::Words(text));
        return std::find(hits.begin(),hits.end(),ShortId(raw))!=hits.end();
    };
    assert(has(Category::combat,"combat foley","Char_Skill_FoleyCombat"));
    assert(has(Category::combat,"normal gunshots","Char_Skill_Guns_Normal_Shoot"));
    assert(has(Category::combat,"heavy bullet impacts","Imp_Firearm_Gun_Hvy"));
    assert(has(Category::combat,"Cynthia heavy attacks","Char_Skill_Atk_Hvy_C04"));
    assert(has(Category::combat,"C30","Char_Skill_Atk_Hvy_C30"));
    assert(has(Category::combat,"boss skills","Mon_Boss_Skill"));
    assert(has(Category::combat,"elite enemy skills","Mon_Mob_ME_Skill"));
    assert(has(Category::enemies,"normal projectiles","Mon_Mob_MN_Skill_Launch"));
    assert(has(Category::voices,"elite shouts","Mon_Mob_ME_Shout"));
    assert(has(Category::enemies,"Mon_Mob_MN","Mon_Mob_MN"));
    assert(has(Category::combat,"shouts","VO_Game_Battle_Char_Shout"));
    assert(has(Category::voices,"combat shouts","VO_Game_Battle_Char_Shout"));
    assert(!has(Category::voices,"dialogue","VO_Game_Battle_Char_Shout"));
    assert(has(Category::combat,"music","Mus_Battle"));
    assert(!has(Category::combat,"login","Mus_Login"));
    assert(has(Category::music,"login","Mus_Login"));
    assert(!has(Category::ambience,"login","Mus_Login"));
    assert(has(Category::movement,"footsteps","Char_Mov_Step"));
    assert(has(Category::movement,"Char_Mov_SP_C16","Char_Mov_SP_C16"));
    assert(has(Category::movement,"Morgane","Char_Mov_SP_C17"));
    assert(has(Category::movement,"Susan","Char_Mov_SP_C21"));
    assert(has(Category::all,std::to_string(ShortId("Char_Mov_SP_C04_Pets")),"Char_Mov_SP_C04_Pets"));
    assert(tree.Leaf(ShortId("Mus_Login")) && !tree.Leaf(ShortId("Mus")));
    assert(tree.entries.at(ShortId("Mus_Battle")).parent==ShortId("Mus_Global"));
    assert(tree.entries.at(ShortId("Char_Skill_Atk_Hvy_C31")).title=="Heavy attacks / Character C31");
    assert(names->at(ShortId("AKE_Play_Mus_Login"))=="AKE_Play_Mus_Login");
    assert(bank.effects.size()==244);
    for (const auto& [id,n]:bank.nodes) assert(n.Bus() && n.sources.empty());
    // Simulate an update that removes a route while an event bank stays loaded.
    bank.nodes[101].type=2;
    auto changed=std::vector<uint8_t>(Bundle::Routing().begin(),Bundle::Routing().end());
    Reader data{changed};
    const auto count=data.Word();
    for (Id i=0;i<count;++i) {
        const auto type=data.Byte();
        const auto item=data.Take(data.Word());
        if (type==8 && InitBank::Word(item,0)==ShortId("Char_Mov_SP_C04_Pets"))
            changed[static_cast<size_t>(item.data()-changed.data())-5]=0;
    }
    assert(bank.Read(changed,true));
    assert(!bank.IsBus(ShortId("Char_Mov_SP_C04_Pets")) && bank.nodes.at(101).type==2);
    assert(bank.buses.size()==1121 && bank.cached_buses.empty() && bank.cached_effects.empty());
}

void CheckFilterSources() {
    using namespace silverpalace::sound;
    Catalog bank;
    assert(bank.Seed(Bundle::Routing()));
    FilterIndex filters;
    Mix mix;
    auto& edits=mix.routes.levels;
    assert(filters.Refresh(bank,edits,true));
    assert(!filters.Refresh(bank,edits,true));
    const auto gun=ShortId("Char_Skill_Guns");
    const auto shot=ShortId("Char_Skill_Guns_Normal_Shoot");
    const auto id=filters.groups.at(shot).sources.at(0);
    assert(filters.groups.at(gun).sources.size()==5);
    assert(filters.sources.at(id).cached);
    assert(filters.sources.at(id).game[1]==15 && filters.sources.at(id).game[2]==10);
    for (auto target:filters.groups.at(gun).sources)
        assert(FilterIndex::Set(&edits,target,filters.sources.at(target).game,1,0));
    assert(edits.size()==5 && !edits.contains(gun) && !edits.contains(shot));
    Plan waiting;
    waiting.Resolve(bank,mix);
    assert(waiting.levels.empty());
    // Live definitions override the preview, including a changed filter and output.
    bank.nodes[id].type=7;
    bank.nodes[id].initial={0,22,12};
    bank.nodes[id].output=shot;
    bank.nodes[101].type=2;
    bank.nodes[101].parent=id;
    bank.nodes[101].output=ShortId("Imp_Firearm");
    bank.nodes[101].initial={0,0,9};
    ++bank.revision;
    assert(filters.Refresh(bank,edits,true));
    assert(!filters.sources.at(id).cached && filters.sources.at(id).game[1]==22);
    assert(filters.groups.at(gun).low==0 && filters.groups.at(gun).high==5);
    assert(filters.Parents(bank,101).contains(id));
    assert(!filters.Parents(bank,shot).contains(id));
    assert(!edits.contains(101));
    Plan active;
    active.Resolve(bank,mix);
    assert(active.levels.size()==1 && (active.levels.at(id)==Levels{inherit,0,inherit}));
    edits.at(id)[0]=-5;
    assert(FilterIndex::Set(&edits,id,bank.nodes.at(id).initial,2,63));
    for (auto target:filters.groups.at(gun).sources)
        assert(FilterIndex::Set(&edits,target,filters.sources.at(target).game,1,inherit));
    assert(edits.size()==1 && (edits.at(id)==Levels{-5,inherit,63}));
    assert(FilterIndex::Set(&edits,id,bank.nodes.at(id).initial,2,12));
    assert((edits.at(id)==Levels{-5,inherit,inherit}));
    assert(!FilterIndex::Set(&edits,id,bank.nodes.at(id).initial,2,101));
    bank.nodes[id].output=ShortId("Imp_Firearm");
    ++bank.revision;
    filters.Refresh(bank,edits,true);
    assert(!filters.groups.contains(shot) && filters.groups.at(gun).low==4);
}

void CheckVolumeMixer() {
    using namespace silverpalace::sound;
    Catalog catalog;
    const auto channel=ShortId("Test_NewGroup");
    Mix m;
    auto& levels=m.routes.levels;
    levels[channel]={-6,15,12};
    Plan absent;
    absent.Resolve(catalog,m);
    assert(absent.levels.empty());
    // An event can confirm this output before the full routing bank is available.
    UserBank streamed(911);
    streamed.Object(7,18,912); streamed.Zero(4); streamed.Word(channel); streamed.Zero(6);
    streamed.Finish();
    assert(catalog.Read(Hierarchy(streamed.bytes)));
    assert(catalog.IsBus(channel) && !catalog.IsBus(912));
    assert(catalog.buses.size()==1 && catalog.buses.at(channel)==0);
    const auto rev=catalog.bus_revision;
    assert(catalog.Read(Hierarchy(streamed.bytes)) && catalog.bus_revision==rev);
    Plan early;
    early.Resolve(catalog,m);
    assert(early.levels.size()==1 && early.levels.at(channel)==levels.at(channel));
    control_bank::PageData page;
    const auto data=page.Build(catalog,early,0,{});
    assert(!data.empty() && page.indices.contains(channel) && !page.indices.contains(912));
    catalog.nodes[channel].type=8;
    Plan complete;
    complete.Resolve(catalog,m);
    assert(complete.levels==levels);
    Mix loaded;
    assert(loaded.Decode(m.Encode()) && loaded==m);
    for (float db : {-200.f, -97.f, -96.f, -24.f, 0.f, 24.f, 200.f}) {
        levels[channel][0]=db;
        assert(loaded.Decode(m.Encode()) && loaded==m);
    }
    for (float db : {-200.1f, 200.1f}) {
        levels[channel][0]=db;
        assert(!loaded.Decode(m.Encode()));
    }
    assert(loaded.Decode("v6 0 0 0 2 80 50 20 25 -3 2 1 -97 15 -97 2 -96 -97 10 0 0"));
    assert((loaded.routes.levels.at(1)==Levels{inherit,15,inherit}));
    assert((loaded.routes.levels.at(2)==Levels{-96,inherit,10}));
    levels[channel][0]=inherit;
    assert((levels.at(channel)==Levels{inherit,15,12}));
}

void CheckGroupDiscovery() {
    using namespace silverpalace::sound;
    Catalog bank;
    const auto root=ShortId("Chimes"), branch=ShortId("Chimes_NewSeason");
    const auto leaf=ShortId("Chimes_NewSeason_C32"), other=ShortId("A separate route");
    const auto add=[&](Id id,Id parent) {
        bank.nodes[id].type=8;
        bank.nodes[id].parent=parent;
        bank.buses[id]=parent;
        ++bank.bus_revision;
    };
    add(root,0);
    add(branch,root);
    add(other,root);
    MixerIndex tree;
    tree.Rebuild(bank,{});
    assert(tree.named==0 && tree.order.empty());
    add(leaf,branch);
    Resolver resolver(bank.buses);
    resolver.Observe("/Game/Audio/WwiseAudio/Events/AKE_Play_Chimes_NewSeason_C32_Walk");
    resolver.Observe("AKE_Play_Unrelated_Test");
    resolver.Observe("AKE_Play_Malformed\nName");
    const auto names=resolver.Resolve();
    assert(names.at(branch)=="Chimes_NewSeason" && !names.contains(other));
    assert(!names.contains(ShortId("Unrelated")));
    assert(!names.contains(ShortId("AKE_Play_Malformed\nName")));
    tree.Rebuild(bank,names);
    assert(tree.named==3 && tree.revision==bank.bus_revision);
    assert(tree.entries.at(leaf).parent==branch && tree.entries.at(branch).leaves==std::vector{leaf});
    assert(tree.entries.at(branch).name=="Chimes_NewSeason" && !tree.entries.contains(other));
    assert(tree.Matches(leaf,"season character") && tree.Matches(leaf,"c32 chimes"));
    assert(tree.entries.at(leaf).category==Category::other);
    assert(BusTitle("Char_Skill_Guns_NewMode")=="Gunfire / New Mode");
    assert(BusTitle("Char_Skill_Gunsmith")!="Gunfire");
    assert(Readable("Atk_Hvy")=="Heavy Attack");
    assert(MovementDetail("Char_Mov_CMid_Boots_Step_Run_Metal","Char_Mov_Step_Run")=="Metal / Boots (Medium)");
    assert(MovementDetail("Char_Mov_CMid_Boots_Step_Run_Metal","Char_Mov_Step_Walk").empty());
    assert(MovementDetail("Char_Mov_CHvy_Leather_TDown_Grass_Lit","Char_Mov_TDown_Lit")=="Grass / Leather (Heavy)");
    assert(MovementDetail("Char_Foley_CLit_3C_Cloth_Wall_Enter","Char_Foley_3C_Mid")=="Wall Enter / Cloth (Light)");
    bank.buses.at(leaf)=bank.buses.at(branch)=bank.buses.at(other)=0;
    tree.Rebuild(bank,names);
    assert(tree.flat && !tree.entries.at(leaf).parent && tree.order.size()==3);
    add(ShortId("Master Audio Bus"),0);
    add(ShortId("Music"),ShortId("Master Audio Bus"));
    bank.buses.at(root)=ShortId("Music");
    bank.buses.at(branch)=root;
    bank.buses.at(leaf)=branch;
    auto expanded=names;
    for (auto raw:{"Master Audio Bus","Music"}) expanded.emplace(ShortId(raw),raw);
    tree.Rebuild(bank,expanded);
    assert(!tree.flat && tree.sections==std::vector{ShortId("Music")});
    assert((tree.order==std::vector{root,branch}));
    assert(tree.entries.at(branch).leaves==std::vector{leaf});
    // A single streamed leaf must not replace the four authored parent buses.
    const auto movement=ShortId("Char_Mov_SP");
    expanded[movement]="Char_Mov_SP";
    add(movement,root);
    std::vector<Id> actors;
    for (auto code:{"C04","C16","C17","C21"}) {
        const auto name=std::string("Char_Mov_SP_")+code;
        const auto id=ShortId(name);
        actors.push_back(id);
        expanded[id]=name;
        add(id,movement);
        const auto output=name+(name.ends_with("C17") ? "_Strafe" : "_Spell");
        expanded[ShortId(output)]=output;
        add(ShortId(output),id);
    }
    expanded[ShortId("Char_Mov_SP_C04_Pets")]="Char_Mov_SP_C04_Pets";
    add(ShortId("Char_Mov_SP_C04_Pets"),actors.front());
    bank.outputs.insert(ShortId("Char_Mov_SP_C21_Spell"));
    tree.Rebuild(bank,expanded);
    assert(tree.entries.at(movement).groups==actors);
    assert((tree.entries.at(actors.front()).leaves==std::vector{ShortId("Char_Mov_SP_C04_Pets"),ShortId("Char_Mov_SP_C04_Spell")}));
    assert(tree.entries.at(actors[2]).leaves==std::vector{ShortId("Char_Mov_SP_C17_Strafe")});
    assert(tree.entries.at(actors.back()).leaves==std::vector{ShortId("Char_Mov_SP_C21_Spell")});
    // Two distinct spellings with the same ShortID must not pick a winner by insertion order.
    constexpr auto collision=ShortId("Sys_Show_Creation");
    static_assert(collision==ShortId("RVB_PlotA_SA12"));
    add(collision,root);
    Resolver ambiguous(bank.buses);
    ambiguous.Observe("Sys_Show_Creation");
    ambiguous.Observe("RVB_PlotA_SA12");
    assert(!ambiguous.Resolve().contains(collision));
}

void CheckAudioBrowser() {
    using namespace silverpalace::sound;
    Catalog bank;
    RouteIndex index;
    constexpr auto attack=ShortId("ake_play_char_skill_c01_atk1");
    constexpr auto gun=ShortId("char_skill_guns_normal_shoot_c01");
    constexpr auto foley=ShortId("char_skill_foleycombat");
    constexpr auto hits=ShortId("imp_hit_hvy");
    auto names=std::make_shared<Names>();
    for (auto n:{"AKE_Play_Char_Skill_C01_Atk1","AKE_Play_Char_Skill_C01_Atk2",
                "Char_Skill_Guns_Normal_Shoot_C01","Char_Skill_FoleyCombat","Imp_Hit_Hvy"})
        names->emplace(ShortId(n),n);
    index.names=names;
    // Definitions, events and the initial routing bank can arrive in any order.
    bank.nodes[101].type=2;
    bank.nodes[101].parent=102;
    bank.nodes[101].output=gun;
    bank.nodes[101].sources.insert(12345678);
    ++bank.revision;
    index.Index(bank);
    assert(index.rows.at(101).label=="Normal gunshots / Munin (C01) / Sound");
    bank.nodes[102].type=5;
    bank.nodes[102].parent=103;
    bank.nodes[102].events.insert(attack);
    bank.nodes[103].type=7;
    bank.changed={102,103};
    ++bank.revision;
    index.Index(bank);
    assert(index.rows.at(101).owner==102);
    assert(index.rows.at(101).label=="Munin (C01) / Skill Attack 1 / Normal gunshots / Sound");
    assert(index.grouped.at(103).contains(attack));
    for (auto id:{gun,foley,hits}) {
        bank.nodes[id].type=8;
        bank.changed.insert(id);
    }
    bank.nodes[104].type=2;
    bank.nodes[104].events.insert(ShortId("ake_play_char_skill_c01_atk2"));
    bank.nodes[104].parent=103;
    bank.changed.insert(104);
    ++bank.revision;
    index.Index(bank);
    assert(index.rows.at(101).parent==gun && index.rows.at(101).owner==102);
    assert(index.rows.at(103).label=="Munin (C01) / Skill / Actor-mixer");
    bank.nodes[410].type=7;
    bank.nodes[410].output=foley;
    bank.changed.insert(410);
    ++bank.revision;
    index.Index(bank);
    // An explicit output wins even when the name comes from a different event parent.
    assert(index.Elements(gun,"12345678",bank,{})==std::vector<Id>{101});
    assert(index.Elements(103,"12345678",bank,{}).empty());
    assert(index.Elements(foley,"12345678",bank,{}).empty());
    assert(index.Elements(gun,"atk1 c01",bank,{})==std::vector<Id>{101});
    assert(index.Elements(gun,"gunfire",bank,{})==std::vector<Id>{101});
    assert(index.Elements(gun,"munin gunshots",bank,{})==std::vector<Id>{101});
    // A single event plays objects on unrelated outputs, including two sounds
    // under different parents on the same bus. Only their routes name them.
    bank.nodes[105].type=2;
    bank.nodes[105].output=foley;
    bank.nodes[105].events.insert(attack);
    bank.nodes[106].type=2;
    bank.nodes[106].output=gun;
    bank.nodes[106].events.insert(attack);
    bank.changed={105,106};
    ++bank.revision;
    index.Index(bank);
    assert(index.rows.at(105).label=="Munin (C01) / Skill Attack 1 / Combat foley / Sound");
    assert(index.rows.at(101).label==index.rows.at(106).label);
    assert(index.rows.at(101).variant==1 && index.rows.at(106).variant==2);
    assert(index.Elements(foley,"atk1",bank,{})==std::vector<Id>{105});
    // Unknown groups have no dictionary entry. The bank still determines their membership.
    bank.nodes[417].type=8;
    bank.nodes[417].parent=hits;
    bank.nodes[418].type=8;
    bank.nodes[418].parent=417;
    bank.changed={417,418};
    ++bank.revision;
    index.Index(bank);
    assert(index.Within(418,hits) && !index.Within(418,foley));
    bank.nodes[419].type=2;
    bank.nodes[419].output=418;
    bank.nodes[419].sources.insert(555);
    bank.changed.insert(419);
    ++bank.revision;
    index.Index(bank);
    assert(index.Elements(hits,"555",bank,{})==std::vector<Id>{419});
    assert(index.Elements(gun,"555",bank,{}).empty());
}

void CheckAudioRoutes() {
    using namespace silverpalace::sound;
    Mix saved;
    const auto improved=Legacy{}.Convert();
    assert(saved.Decode(improved.Encode()) && saved==improved);
    assert(!saved.Decode("v1 1") && !saved.Decode(improved.Encode()+" extra") && saved==improved);
    assert(saved.Decode(Mix{}.Encode()) && saved==Mix{});
    assert(saved.Decode("v1 10 1 -10 3 3 10 100 -8 3 3 10 100 -16 3 0 20 100 -16 3 0 20 100 -1 50 0 10 30 "
                        "-1.5 400 0.82 2 3500 0.85 2.5 8000 1 0 0 0 0 0 0 15 15 10 15 10 10") && saved==improved);
    assert(saved.routes.effects.contains({2455545599u,2,1815187648u}));
    assert(!saved.routes.effects.contains({0,group_slot,1815187648u}));
    assert(saved.routes.effects.contains({ShortId("imp"),group_slot,3055875169u}));
    assert(saved.routes.levels.size()==6);

    // Arbitrary ShortIDs and reversed order. No dependency on an exported game catalog.
    UserBank init(ShortId("init"));
    const auto bus=[&](Id id,Id parent,Id fx) {
        init.Object(8,4+4+(parent ? 0 : 4)+6+26+(fx ? 8 : 1),id);
        init.Word(parent);
        if (!parent) init.Word(42);
        init.bytes.push_back(1); init.bytes.push_back(4); init.Float(-2.f);
        init.bytes.push_back(1); init.bytes.push_back(21); init.Zero(24);
        if (fx) {
            init.bytes.push_back(1); init.Zero(1); init.bytes.push_back(5);
            init.Word(fx); init.bytes.push_back(2);
        } else init.Zero(1);
    };
    bus(103,102,777);
    bus(104,101,777);
    bus(105,102,777);
    bus(102,101,0);
    bus(101,0,0);
    init.Object(16,27,777); init.Word(0x008b0003); init.Word(8);
    init.Float(2.f); init.Float(3.f); init.Zero(7);
    init.Finish();
    const auto hierarchy=Hierarchy(init.bytes);
    assert(RoutingCache::Valid(hierarchy));
    assert(!RoutingCache::Valid(hierarchy.first(hierarchy.size()-1)));
    Catalog catalog;
    for (size_t n=0;n<hierarchy.size();++n) {
        assert(!catalog.Read(hierarchy.first(n)));
        assert(catalog.nodes.empty());
    }
    assert(catalog.Read(hierarchy) && catalog.Read(hierarchy));
    assert(catalog.nodes.size()==5 && catalog.effects.size()==1);
    assert(catalog.nodes.at(103).initial[0]==-2.f && catalog.Parent(103)==102);
    assert(catalog.effects.at(777).params.gain==2.f);
    auto invalid=init.bytes;
    invalid[8]=153;
    assert(Hierarchy(invalid).empty());
    invalid[8]=154; invalid[52]=255;
    assert(Hierarchy(invalid).empty());

    Mix m;
    m.routes.effects[{102,group_slot,777}]={Kind::gain,{.gain=-5.f}};
    m.routes.effects[{103,5,777}]={Kind::gain,{.gain=1.f}};
    m.routes.effects[{104,5,778}]={Kind::gain,{.gain=12.f}}; // changed slot
    m.routes.levels[102]={-10,inherit,inherit};
    m.routes.levels[210]={inherit,33,inherit};
    assert(saved.Decode(m.Encode()) && saved==m);
    Plan before;
    before.Resolve(catalog,saved);
    assert(before.levels.size()==1 && before.effects.size()==2);
    assert(before.effects.at({103,5,777}).params.gain==1.f);
    assert(before.effects.at({105,5,777}).params.gain==-5.f);
    m.routes.effects.erase({103,5,777});
    assert(catalog.Resolve(m.routes,{103,5,777})->params.gain==-5.f);
    assert(!catalog.Resolve(m.routes,{104,5,777}));

    UserBank event(900);
    event.Object(4,9,900); event.bytes.push_back(1); event.Word(901);
    event.Object(3,10,901); event.bytes.push_back(3); event.bytes.push_back(4); event.Word(210);
    event.Finish();
    assert(catalog.Read(Hierarchy(event.bytes)));
    assert(catalog.nodes.at(210).initial==inherited_levels && catalog.targets.at(900).contains(210));
    UserBank streamed(902);
    streamed.Object(7,23,210); streamed.Zero(4); streamed.Word(103); streamed.Word(211);
    streamed.Zero(1); streamed.bytes.push_back(1); streamed.bytes.push_back(2); streamed.Float(12.f);
    streamed.Object(7,18,211); streamed.Zero(4); streamed.Word(104); streamed.Zero(6);
    streamed.Finish();
    assert(catalog.Read(Hierarchy(streamed.bytes)));
    assert(catalog.nodes.at(210).events.contains(900) && catalog.nodes.at(210).initial[1]==12.f);
    assert(catalog.Parent(210)==103 && catalog.nodes.at(210).parent==211);

    AudioPreset preset;
    preset.loaded.Resolve(catalog,saved);
    assert(preset.loaded.levels.size()==2);
    const auto bytes=preset.active.Build(catalog,preset.loaded,0,{});
    assert(InitBank::Word(bytes,56)==26 && InitBank::Word(bytes,52)==bytes.size()-56);
    Catalog cloned;
    assert(cloned.Read(Hierarchy(bytes)));
    const auto& gain=cloned.effects.at(control_bank::EffectId(0,0));
    assert(gain.params.gain==1.f && Reader{Bytes(gain.payload).subspan(12)}.Get<float>()==3.f);
    static int availability=15;
    static std::vector<Id> posted, assigned;
    Engine api;
    api.positioning=[](Id,void*) { return availability; };
    api.post=[](Id id,uint64_t,Id,void*,void*,Id,void*,Id) { posted.push_back(id); return 1u; };
    api.set_effect=[](Id,Id slot,Id value) { assert(slot==5); assigned.push_back(value); return 1; };
    assert(preset.Apply(catalog,api,true) && posted.size()==1 && assigned.size()==2);
    assert(preset.Apply(catalog,api,true) && posted.size()==1 && assigned.size()==2);
    availability=1;
    assert(preset.Apply(catalog,api,true,true) && posted.size()==2);
    availability=15;
    assert(preset.Apply(catalog,api,true,true) && posted.size()==2 && assigned.size()==2);
    availability=1;
    assert(preset.Apply(catalog,api,true,true) && posted.size()==3 && assigned.size()==2);
    assert(preset.Apply(catalog,api,false) && posted.size()==5 && assigned.size()==4);
    assert(assigned[2]==777 && assigned[3]==777 && preset.applied.empty() && preset.assigned.empty());

    // Removed settings still need a valid reset action on the next bank.
    control_bank::PageData next;
    const auto reset=next.Build(catalog,{},1,preset.loaded.levels);
    assert(InitBank::Word(reset,56)==24 && next.indices.size()==2);
    assert(control_bank::Event(0,true,0)!=control_bank::Event(0,true,1));
    api.load=[](const void*,Id,Id* id){*id=55;return 1;};
    api.unload=[](Id,const void*,Id){return 1;};
    Id bank=0;
    assert(api.LoadBank(bytes,55,&bank) && bank==55);
    assert(!api.LoadBank(bytes,56,&bank) && bank==55);
    bank=0;
    assert(!api.LoadBank(bytes,56,&bank) && bank==0);
}

// Optional offline check. Map as data only, never load or run client code.
void CheckFile(const wchar_t* path) {
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    assert(file != INVALID_HANDLE_VALUE);
    HANDLE section = CreateFileMappingW(file, nullptr, PAGE_READONLY | SEC_IMAGE_NO_EXECUTE, 0, 0, nullptr);
    assert(section);
    const auto bytes = static_cast<const unsigned char*>(MapViewOfFile(section, FILE_MAP_READ, 0, 0, 0));
    assert(bytes);
    const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(bytes);
    const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(bytes + dos->e_lfanew);
    CheckSoundExports(bytes, *nt);
    const auto base = nt->OptionalHeader.ImageBase;
    const Range range{base, base + nt->OptionalHeader.SizeOfImage};
    const auto read = [&](uintptr_t address, void* dest, size_t count) {
        if (!range.Contains(address, count)) return false;
        SIZE_T copied = 0;
        return ReadProcessMemory(GetCurrentProcess(), bytes + (address-base), dest, count, &copied) && copied == count;
    };
    const auto result = Discover(base, read, [](uintptr_t) { return false; });
    assert(result.resolutions.Complete());
    assert(result.dialogue.Complete());
    std::puts("Dialogue Lua library registrations verified");
    std::puts("Windowed resolution selector and Lua library registrations verified");
    unsigned tables = 0;
    for (auto i = result.data.begin + 80; i + 112 < result.data.end; i += 8) {
        const auto candidate = reinterpret_cast<const uintptr_t*>(bytes + (i-base));
        if (*candidate == result.sinks && candidate[5] == candidate[7] && candidate[7] == candidate[9]) {
            ++tables;
        }
    }
    std::printf("TLS=%llx sinks=%llx tables=%u thread=%llx free=%llx opacity=%llx/%llx visibility=%llx hover=%llx focus=%llx/%llx navigation_candidates=%zu lua=%llx/%llx\n",
        result.tls_index, result.sinks, tables, result.predicate, result.release_string, result.get_opacity,
        result.set_opacity, result.visibility, result.hover, result.focus, result.descendants, result.navigation.size(), result.lua_hover, result.lua_keyboard);
    std::printf("Camera dither registrations=%zu reason=%u\n", result.ignore_dither.size(), result.dither_reason);
    std::fflush(stdout);
    assert(result.ignore_dither.size() >= 1 && result.dither_reason);
    assert(!result.mesh_dither.empty() && result.mesh_dither_options);
    assert(!result.material_dither.empty() && result.material_reason == 8);
    assert(!result.indoor_camera.empty());
    std::printf("First person add=%zu remove=%zu tag=%u states=%u,%u,%u,%u\n",
        result.add_view.size(), result.remove_view.size(), result.view_tag, result.view_states[0],
        result.view_states[1], result.view_states[2], result.view_states[3]);
    std::fflush(stdout);
    assert(!result.zoom_info.empty());
    assert(!result.add_view.empty() && !result.remove_view.empty() && result.view_tag);
    assert(!result.mesh_part.empty() && !result.socket_exists.empty());
    assert(result.high_priority_view_tag && result.high_priority_view_tag != result.view_tag);
    assert(!result.bone_index.empty());
    assert(!result.component_by_class.empty() && !result.socket_location.empty());
    assert(!result.actor_rotation.empty() && !result.set_relative_rotation.empty());
    assert(!result.locomotion.empty() && !result.character_states.empty());
    assert(!result.get_strafe.empty() && result.tps_state == 1);
    assert(!result.special_move.empty() && result.hook_state);
    assert(result.ascent_state && result.descent_state && result.ascent_state != result.descent_state);
    assert(result.jump_state && result.fall_state && result.jump_state != result.fall_state && result.falling_mode);
    assert(!result.riding.empty() && !result.riding_detail.empty() && !result.current_character.empty() && !result.horse.empty());
    assert(std::find(result.view_states.begin(), result.view_states.end(), 0) == result.view_states.end());
    assert(std::set<uint8_t>(result.view_states.begin(), result.view_states.end()).size() == result.view_states.size());
    assert(result.tls_index && result.sinks && tables == 1 && result.predicate && result.release_string);
    assert(!result.in_fight.empty() && result.paint_geometry && result.get_opacity && result.set_opacity && result.visibility && result.hover && result.focus && result.descendants
        && !result.navigation.empty() && result.lua_hover && result.lua_keyboard);
    UnmapViewOfFile(bytes);
    CloseHandle(section);
    CloseHandle(file);
}
int wmain(int argc, wchar_t** argv) {
    CheckResolutions();
    CheckAudioInit();
    CheckAudioRoutes();
    CheckAudioBrowser();
    CheckBundledRouting();
    CheckFilterSources();
    CheckVolumeMixer();
    CheckGroupDiscovery();
    for (int i = 1; i < argc; ++i) CheckFile(argv[i]);
    // Two common encodings for Unreal's UFunction checks. Changing the
    // observed flags offset, missing parameters or a single flag is insufficient.
    using silverpalace::camera::EventContract;
    std::array<unsigned char, 64> event{
        0x4d,0x8b,0xf8, 0x48,0x8b,0xf2, 0x4c,0x8b,0xe1,
        0xf7,0x86,0xc0,0,0,0,0,4,0,0,
        0xf7,0x86,0xc0,0,0,0,0,0x80,0,0,
        0xf7,0x86,0xc0,0,0,0,0,0,0x40,0,0xc3};
    assert(EventContract(event.data(),40,0xc0).Matches());
    assert(!EventContract(event.data(),40,0xc8).Matches());
    assert(!EventContract(event.data(),37,0xc0).Matches());
    for (size_t index : {2,5,8,11,21,31}) {
        event[index] ^= 1;
        assert(!EventContract(event.data(),40,0xc0).Matches());
        event[index] ^= 1;
    }
    const std::array<unsigned char,64> bytes{
        0x49,0x8b,0xf0, 0x48,0x8b,0xfa, 0x48,0x8b,0xd9,
        0xf6,0x87,0xb9,0,0,0,4, 0xf6,0x87,0xba,0,0,0,0x40,
        0x0f,0xb7,0x87,0xbe,0,0,0, 0x0f,0xb7,0x87,0xc0,0,0,0,0xc3};
    assert(EventContract(bytes.data(),38,0xb8).Matches());
    assert(!EventContract(bytes.data(),30,0xb8).Matches());
    // Observed Global signature: only 0x408000 was tested directly,
    // with both ParmsSize and ReturnValueOffset reads on the same UFunction.
    auto shipping = bytes;
    shipping[15] = 0x80;
    const auto observed = EventContract(shipping.data(),38,0xb8);
    assert(observed.tests == 0x408000 && observed.Matches());
    for (size_t index : {2,5,8,11,18,26,33}) {
        shipping[index] ^= 1;
        assert(!EventContract(shipping.data(),38,0xb8).Matches());
        shipping[index] ^= 1;
    }
    // Exercise the same two-byte reflected parameter block on enable and release.
    static std::vector<uint8_t> states;
    silverpalace::camera::DitherMethod setter;
    setter.reason = 4;
    setter.dispatch = reinterpret_cast<uintptr_t>(+[](uintptr_t camera, uintptr_t function, void* parameters) {
        const auto* values = static_cast<const unsigned char*>(parameters);
        assert(camera == 12 && function == 34 && values[1] == 4);
        states.push_back(values[0]);
    });
    setter(12, 34, true);
    setter(12, 34, false);
    assert(states == std::vector<uint8_t>({1,0}));
    for (uintptr_t base : {0x140000000ull, 0x7ff100000000ull}) {
        std::array<uintptr_t, 40> methods;
        methods.fill(base+80);
        methods[9] = base+20;
        methods[19] = base+40;
        const auto lookup = [&](uintptr_t p) { return p == base+40 ? 20u*8 : p == base+48 ? 23u*8 : 0u; };
        assert(ConsoleLookupSlot(methods, base+20, lookup) == 19*8);
        assert(!ConsoleLookupSlot(methods, base+16, lookup));
        methods[22] = base+48;
        assert(!ConsoleLookupSlot(methods, base+20, lookup));
        methods[19] = base+80;
        assert(ConsoleLookupSlot(methods, base+20, lookup) == 22*8);
        // Layout shifts must not change the result. A second valid
        // dispatch is ambiguous, and a truncated instruction is invalid.
        silverpalace::ui_hide::WidgetMethod wrapper;
        wrapper.address = base;
        bindings.code = {base, base+4096};
        const unsigned char visibility[]{0x48,0x8b,0xcf,0x48,0x8b,0x07,0xff,0x90,0x30,0x02,0,0};
        for (size_t lead : {0, 7, 56, 121}) {
            wrapper.bytes.fill(0x90);
            std::memcpy(wrapper.bytes.data()+lead, visibility, sizeof(visibility));
            wrapper.size = lead+sizeof(visibility);
            assert(wrapper.VisibilitySlot() == 0x230);
            --wrapper.size; assert(!wrapper.VisibilitySlot());
            ++wrapper.size;
            std::memcpy(wrapper.bytes.data()+wrapper.size, visibility, sizeof(visibility));
            wrapper.size += sizeof(visibility);
            assert(!wrapper.VisibilitySlot());
            const unsigned char getter[]{0x48,0x8b,0x42,0x20,0x45,0x33,0xc9,0x48,0x85,0xc0,0x49,0x8b,0xd8,
                0x41,0x0f,0x95,0xc1,0x4c,0x03,0xc8,0x4c,0x89,0x4a,0x20,0xe8,4,0,0,0,0x88,0x03};
            std::memcpy(wrapper.bytes.data()+lead, getter, sizeof(getter));
            wrapper.size = lead+sizeof(getter);
            assert(wrapper.Getter(true) == base+lead+33 && !wrapper.Getter(false));
        }
        // A setter may have no independent unwind entry and unrelated
        // instructions after the reflected store. Only its prefix is needed.
        silverpalace::ui_hide::WidgetMethod setter;
        setter.address = base+512;
        const unsigned char prefix[]{0x48,0x83,0xec,0x48,0x0f,0x29,0x74,0x24,0x30,0x48,0x8d,0x54,0x24,0x20,
            0x0f,0x28,0xf1,0xf3,0x0f,0x11,0xb1,0xf0,0,0,0,0xe8,4,0,0,0,0x0f};
        std::memcpy(setter.bytes.data(), prefix, sizeof(prefix));
        setter.size = sizeof(prefix);
        assert(setter.StoresOpacity(0xf0) && !setter.StoresOpacity(0xf4));
        setter.size -= 2;
        assert(!setter.StoresOpacity(0xf0));
        setter.size = sizeof(prefix);
        const auto verify = [&](uintptr_t address) { return address == setter.address && setter.StoresOpacity(0xf0); };
        wrapper.bytes.fill(0x90);
        for (size_t start : {24, 108}) {
            const unsigned char forward[]{0x48,0x8b,0xcf,0xe8};
            std::memcpy(wrapper.bytes.data()+start, forward, sizeof(forward));
            const auto displacement = static_cast<int32_t>(setter.address-(wrapper.address+start+8));
            std::memcpy(wrapper.bytes.data()+start+4, &displacement, sizeof(displacement));
            wrapper.size = start+8;
            assert(wrapper.OpacitySetter(verify) == (start == 24 ? setter.address : 0));
        }
        wrapper.bytes[24] = 0x90;
        assert(wrapper.OpacitySetter(verify) == setter.address);
        Dispatch dispatch;
        unsigned checks = 0;
        const auto valid = [&] { ++checks; return true; };
        assert(dispatch.Accept(1, base+10, base+80, valid)); // Startup.
        assert(!dispatch.Accept(2, base+20, base+80, valid));
        assert(!dispatch.Accept(1, base+20, base+80, [] { return false; }));
        assert(dispatch.Accept(1, base+30, base+80, valid)); // Recurring tick.
        assert(dispatch.Accept(1, base+30, base+80, valid));
        assert(checks == 2);
        dispatch.updating = true;
        assert(!dispatch.Accept(1, base+30, base+80, valid));
        dispatch.updating = false;
        assert(!dispatch.Accept(1, base+30, base+90, [] { return false; }));
        assert(dispatch.Accept(1, base+30, base+90, valid));
        assert(checks == 3);

        Bindings result{};
        result.code = {base, base+4096};
        std::array<uintptr_t, 128> words{};
        result.data = {base+8192, base+8192+sizeof(words)};
        auto name = [&](size_t i, const char* text) {
            words[i] = result.data.begin + 512 + 32*i;
            std::memcpy(reinterpret_cast<char*>(words.data()) + 512 + 32*i, text, std::strlen(text)+1);
            words[i+1] = base + 16*i;
        };
        // Match only the paired UTextLayoutWidget generated setters.
        name(0,"WrapTextAt"); name(8,"Margin"); name(1,"LineHeightPercentage"); name(3,"ApplyLineHeightToBottomLine");
        words[16]=words[1]; words[26]=words[3];
        words[14]=0x1940001; words[22]=0x1a40001;
        words[19]=0x450000000aULL; words[29]=0x450000004cULL;
        words[20]=base+128; words[30]=base+256;
        result.Registrations(words, [](uintptr_t) { return false; });
        assert(result.text_layout.height==base+128 && result.text_layout.bottom==base+256 && result.text_layout.offset==0x1a4);
        assert(!result.text_layout.wrap && !result.text_layout.wrap_offset);
        words[3]=0x450000000aULL; words[4]=base+384; words[6]=0x1900001;
        result.Registrations(words, [](uintptr_t) { return false; });
        assert(result.text_layout.wrap==base+384 && result.text_layout.wrap_offset==0x190);
        for (const auto& [i,invalid] : std::array<std::pair<size_t,uintptr_t>,7>{{
                {3,0x450000004cULL}, {4,0}, {4,base+128}, {4,base+256}, {5,base+448},
                {6,0x18c0001}, {6,0x1900002}}}) {
            const auto saved = words[i];
            words[i] = invalid;
            result.Registrations(words, [](uintptr_t) { return false; });
            assert(!result.text_layout.wrap && !result.text_layout.wrap_offset);
            assert(result.text_layout.height==base+128 && result.text_layout.bottom==base+256);
            words[i] = saved;
        }
        {
            std::array<uintptr_t,192> twice{};
            std::copy(words.begin(),words.end(),twice.begin());
            std::copy_n(words.begin(),34,twice.begin()+128);
            result.Registrations(twice, [](uintptr_t) { return false; });
            assert(!result.text_layout.height && !result.text_layout.bottom && !result.text_layout.wrap);
        }
        {
            // A live label can have the correct UMG properties and a
            // newly rebuilt Slate layout with different line settings.
            struct Label {
                float height = .875f, rendered = 1.f;
                bool bottom = false, rendered_bottom = true;
                uint8_t snap = 0, rendered_snap = 0;
                float wrap = 0.f, rendered_wrap = 150.f;
                int writes = 0;
            } label;
            Bindings::TextLayout layout{
                reinterpret_cast<uintptr_t>(+[](void* widget, const void* src) {
                    auto* w = static_cast<Label*>(widget);
                    ++w->writes;
                    const float value = *static_cast<const float*>(src);
                    assert(value > 0.f && value <= 16.f);
                    if (value != w->height) w->rendered = w->height = value;
                }),
                reinterpret_cast<uintptr_t>(+[](void* widget, const void* src) {
                    auto* w = static_cast<Label*>(widget);
                    ++w->writes;
                    const bool value = *static_cast<const bool*>(src);
                    if (value != w->bottom) w->rendered_bottom = w->bottom = value;
                })};
            const auto bits = std::bit_cast<uint32_t>(label.height);
            assert(layout.Apply(&label, 0, bits) && layout.Apply(&label, 1, 0));
            assert(label.rendered == 1.f && label.rendered_bottom && label.writes == 2);
            assert(layout.Apply(&label, 2, bits) && layout.Apply(&label, 3, 0));
            assert(label.rendered == .875f && label.height == .875f && !label.rendered_bottom && !label.bottom);
            assert(!layout.Apply(nullptr, 2, bits) && !layout.Apply(&label, 4, bits));
            assert(!layout.Apply(&label, 2, 0) && !layout.Apply(&label, 2, UINT32_MAX));
            assert(!layout.Apply(&label, 2, std::bit_cast<uint32_t>(17.f)) && !layout.Apply(&label, 3, 2));
            assert(label.writes == 6);
            assert(!layout.Apply(&label,4,2));
            layout.snap_offset = 0xf4;
            layout.snap = reinterpret_cast<uintptr_t>(+[](void* widget, const void* src) {
                auto* w = static_cast<Label*>(widget);
                const auto value = *static_cast<const uint8_t*>(src);
                assert(value <= 2);
                ++w->writes;
                if (value != w->snap) w->rendered_snap = w->snap = value;
            });
            for (const uint32_t policy : {2u,1u,0u}) {
                assert(layout.Apply(&label,4,policy) && label.snap == policy && label.rendered_snap == policy);
                label.rendered_snap = policy == 2 ? 0 : 2;
                assert(layout.Apply(&label,5,policy) && label.snap == policy && label.rendered_snap == policy);
            }
            assert(!layout.Apply(&label,4,3) && !layout.Apply(&label,5,UINT32_MAX) && !layout.Apply(&label,6,0));
            assert(label.writes == 15 && !label.snap && !label.rendered_snap);
            layout.wrap = reinterpret_cast<uintptr_t>(+[](void* widget, const void* src) {
                auto* w = static_cast<Label*>(widget);
                const float value = *static_cast<const float*>(src);
                assert(value >= 0.f && value <= 32768.f);
                ++w->writes;
                if (value != w->wrap) w->rendered_wrap = w->wrap = value;
            });
            assert(!layout.Apply(&label,7,0));
            layout.wrap_offset = 0x190;
            assert(layout.Apply(&label,6,0) && label.rendered_wrap==150.f);
            assert(layout.Apply(&label,7,0) && label.rendered_wrap==0.f);
            for (float width : {105.25f,32768.f,0.f}) {
                const auto raw = std::bit_cast<uint32_t>(width);
                assert(layout.Apply(&label,6,raw) && label.wrap==width && label.rendered_wrap==width);
                label.rendered_wrap = -1.f;
                assert(layout.Apply(&label,7,raw) && label.wrap==width && label.rendered_wrap==width);
            }
            for (auto raw : {std::bit_cast<uint32_t>(-1.f),std::bit_cast<uint32_t>(32769.f),0x7f800000u,0xffffffffu})
                assert(!layout.Apply(&label,6,raw) && !layout.Apply(&label,7,raw));
            assert(!layout.Apply(&label,8,0) && !layout.Apply(&label,-1,0) && label.writes==27);
        }
        words[29]=0x450000000aULL;
        result.Registrations(words, [](uintptr_t) { return false; });
        assert(!result.text_layout.height && !result.text_layout.bottom && !result.text_layout.wrap);
        {
            // Validate UWidget's enum and its own setter independently of
            // the line height pair. Reject stale or ambiguous registrations.
            words = {};
            name(0,"RenderOpacity"); name(2,"PixelSnapping"); name(4,"AccessibleWidgetData");
            name(8,"EWidgetPixelSnapping::Inherit"); name(10,"EWidgetPixelSnapping::Disabled");
            name(12,"EWidgetPixelSnapping::SnapToPixel");
            words[9]=0; words[11]=1; words[13]=2;
            words[3]=0x450000000aULL; words[6]=0xf00001;
            words[26]=words[2]; words[29]=0x450000001eULL;
            words[30]=base+128; words[31]=base+192; words[32]=0xf40001;
            words[42]=words[4];
            result.Registrations(words, [](uintptr_t) { return false; });
            assert(result.text_layout.snap == base+128 && result.text_layout.snap_offset == 0xf4);
            for (size_t i : {6,13,29,30,31,42}) {
                const auto saved = words[i];
                words[i] = 0;
                result.Registrations(words, [](uintptr_t) { return false; });
                assert(!result.text_layout.snap && !result.text_layout.snap_offset);
                words[i] = saved;
            }
            std::array<uintptr_t,192> twice{};
            std::copy(words.begin(),words.end(),twice.begin());
            std::copy_n(words.begin(),44,twice.begin()+128);
            result.Registrations(twice, [](uintptr_t) { return false; });
            assert(!result.text_layout.snap && !result.text_layout.snap_offset);
        }
        words={};
        name(0, "IsInViewport"); name(2, "IsRendered"); name(4, "IsVisible");
        name(6, "K2_AddFieldValueChangedDelegate"); name(8, "SetVisibility");
        name(10, "GetRenderOpacity"); name(12, "RemoveFromParent"); name(14, "SetRenderOpacity");
        result.Registrations(words, [](uintptr_t) { return false; });
        assert(!result.hover && !result.sinks && result.visibility == words[9] && result.set_opacity == words[15]);
        std::swap(words[2], words[12]);
        std::swap(words[3], words[13]);
        result.Registrations(words, [](uintptr_t) { return false; });
        assert(result.visibility == words[9] && result.set_opacity == words[15]);
        auto reflection = words;
        reflection[16] = result.data.begin + 480;
        reflection[17] = base + 300;
        constexpr char delegate[] = "OnReply__DelegateSignature";
        std::memcpy(reinterpret_cast<char*>(reflection.data())+480, delegate, sizeof(delegate));
        Bindings metadata{};
        metadata.code = result.code; metadata.data = result.data;
        metadata.Registrations(reflection, [](uintptr_t) { return false; });
        assert(!metadata.visibility && !metadata.set_opacity);
        words[9] = 0; // Visibility unavailable. Opacity must still resolve.
        result.Registrations(words, [](uintptr_t) { return false; });
        assert(!result.visibility && result.get_opacity && result.set_opacity);
        words[9] = base+128;
        words[10] = result.data.end - 1;
        result.Registrations(words, [](uintptr_t) { return false; });
        assert(!result.get_opacity && result.visibility && result.set_opacity);
        words[32+10] = base+256;
        words[32+15] = words[32+17] = words[32+19] = base+512;
        words[32+14] = base+16; words[32+16] = base+32; words[32+18] = base+48;
        result.Registrations(words, [](uintptr_t) { return true; });
        assert(result.sinks == base+256 && !words[32+23]); // No lookup slot.
    }
}
