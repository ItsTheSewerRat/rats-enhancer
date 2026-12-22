// SPDX-License-Identifier: MIT
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "../cvars/console.hpp"
#include "../cvars/browser.hpp"
#include <cassert>
#include <map>
#include <string>
#include <cstdio>
#include <atomic>

namespace silverpalace {
constexpr char kCVarWaitingStatus[] = "Waiting";
#include "../../../shared/include/rats/cvars/settings.inl"
#include "../cvars/menu_framegen.inl"
}

struct Control {
    bool failed=false, original_valid=false, value_valid=true, poll=false, refresh=true, owned=false;
    uint32_t original_priority=0, priority=0, original_flags=0, applied_flags=0;
    std::string status;
};
template<class T> struct Values { T value{}, current{}, original{}, baseline{}, applied{}; };
template<class T> struct Engine {
    std::map<uint32_t,T> history;
    uint32_t low_flags=0x20;
    bool reject=false, reject_restore=false;
    unsigned writes=0, unsets=0;
    bool Read(T* value,uint32_t* flags) {
        if (history.empty()) return false;
        *flags=history.rbegin()->first|low_flags;
        if (silverpalace::CVarRestriction(*flags)) return false;
        *value=history.rbegin()->second;
        return true;
    }
    void Set(const T& value,uint32_t priority) { ++writes;if(!reject)history[priority]=value; }
    void Unset(uint32_t priority) { ++unsets;if(!reject_restore)history.erase(priority); }
};
template<class T> void Tick(Control* control, Values<T>* values, Engine<T>* engine, bool enabled, bool can_unset = true) {
    silverpalace::UpdateOverride(control,values,enabled,
        [&](auto* value,auto* flags){return engine->Read(value,flags);},
        [&](const auto& value,auto priority){engine->Set(value,priority);},
        [&](auto priority){assert(can_unset);engine->Unset(priority);},can_unset);
}

void CheckBoolBinding() {
    using namespace silverpalace;
    // The binder requires an executable page but only reads these type signatures.
    constexpr unsigned char predicates[]{0xb0,0x01,0xc3, 0x32,0xc0,0xc3};
    auto* page = VirtualAlloc(nullptr,4096,MEM_RESERVE | MEM_COMMIT,PAGE_READWRITE);
    assert(page);
    std::memcpy(page,predicates,sizeof(predicates));
    DWORD old = 0;
    assert(VirtualProtect(page,4096,PAGE_EXECUTE_READ,&old));
    uintptr_t slots[23]{};
    struct Object { uintptr_t table, reserved[2]; uint32_t flags; int current; };
    Object object{reinterpret_cast<uintptr_t>(slots), {}, 0x20, 1};
    const auto address = reinterpret_cast<uintptr_t>(&object);
    const auto get_int = +[](uintptr_t p) { return reinterpret_cast<Object*>(p)->current; };
    const auto get_bool = +[](uintptr_t p) { return reinterpret_cast<Object*>(p)->current != 0; };
    const auto yes = reinterpret_cast<uintptr_t>(page);
    slots[3] = slots[7] = yes;
    slots[8] = slots[9] = slots[10] = yes + 3;
    slots[20] = reinterpret_cast<uintptr_t>(get_int);
    engine::bindings.data = {object.table,object.table + sizeof(slots)};
    const auto boolean = reinterpret_cast<uintptr_t>(get_bool);
    engine::bindings.code = {std::min({yes,slots[20],boolean}),std::max({yes+sizeof(predicates),slots[20]+1,boolean+1})};
    console::Variable var;
    double value = -1;
    uint32_t flags = 0;
    assert(!console::Bind(address,&var,false) && var.kind == console::Kind::Boolean);
    assert(console::ReadValue(var,&value,&flags) && value == 1 && flags == object.flags);
    object.current = 0;
    assert(console::ReadValue(var,&value,&flags) && value == 0);
    object.current = 2;
    assert(!console::ReadValue(var,&value,&flags));
    assert(std::string_view(console::Bind(address,&var,true)) == "CVar setter unavailable");
    slots[20] = 0;
    assert(!console::ReadValue(var,&value,&flags));
    assert(std::string_view(console::Bind(address,&var,false)) == "CVar value getter unavailable");
    slots[19] = boolean;
    object.current = 1;
    assert(!console::Bind(address,&var,false) && console::ReadValue(var,&value,&flags) && value == 1);
    {
        using namespace console::browser;
        // Simulate the manager's typed lookup without reading game memory.
        Object variables[5]{object,object,object,object,object};
        variables[1].flags |= 4;
        variables[2].flags |= 8;
        variables[3].flags |= 16;
        Registry::Pair pairs[256]{};
        std::wstring names[]{L"r.A", L"r.B", L"r.C", L"r.D", L"r.E"};
        for (size_t i = 0; i < std::size(names); ++i) {
            pairs[i].key = {reinterpret_cast<uintptr_t>(names[i].data()),4,4};
            pairs[i].value = reinterpret_cast<uintptr_t>(&variables[i]);
        }
        struct Manager { uintptr_t table; Registry::Array entries; };
        Manager fake{object.table, {reinterpret_cast<uintptr_t>(pairs),256,256}};
        const auto find = +[](uintptr_t instance, const wchar_t* name) -> uintptr_t {
            const auto* entries = reinterpret_cast<const Manager*>(instance);
            if (!wcscmp(name,framegen::tag_key)) return reinterpret_cast<Registry::Pair*>(entries->entries.data)[6].value;
            if (!wcscmp(name,framegen::retain_key)) return reinterpret_cast<Registry::Pair*>(entries->entries.data)[5].value;
            if (!wcscmp(name,L"r.Streamline.DLSSG.Enable") || !wcscmp(name,L"r.XeFG.Enabled") ||
                !wcscmp(name,L"r.FidelityFX.FI.Enabled")) return reinterpret_cast<Registry::Pair*>(entries->entries.data)[0].value;
            return reinterpret_cast<Registry::Pair*>(entries->entries.data)[name[2] - L'A'].value;
        };
        console::manager = reinterpret_cast<uintptr_t>(&fake);
        console::lookup_slot = 8;
        console::lookup = slots[1] = reinterpret_cast<uintptr_t>(find);
        auto& code = engine::bindings.code;
        code = {std::min(code.begin,slots[1]),std::max(code.end,slots[1]+1)};
        Catalog browser;
        browser.Tick(true, 1);
        assert(!browser.building);
        browser.visible_until = 10000;
        browser.Tick(true, 1);
        assert(browser.building && !browser.published);
        for (int i = 0; !browser.published && i < 256; ++i) browser.Tick(true, 2);
        assert(browser.published && browser.published->size()==3 && !browser.limited);
        assert((*browser.published)[1].read_only && (*browser.published)[2].name=="r.E");
        browser.SetVisible({0,2});
        browser.Tick(true, 3);
        assert(browser.values.at(0).value=="1" && browser.values.at(1).id==2);
        variables[0].current = 0;
        browser.Tick(true, 504);
        assert(browser.values.at(0).value=="0");
        browser.SetVisible({2,0});
        assert(browser.values.empty());
        browser.Tick(true, 505);
        assert(browser.values.at(0).id==2 && browser.values.at(1).value=="0");
        browser.Tick(false, 505);
        assert(!browser.published && browser.visible.empty() && browser.values.empty());
        static unsigned writes = 0;
        slots[17] = reinterpret_cast<uintptr_t>(+[](uintptr_t p, const wchar_t* text, uint32_t priority, uint64_t) {
            auto& target = *reinterpret_cast<Object*>(p);
            assert(priority == (target.flags & console::priority_mask));
            target.current = _wtoi(text);
            ++writes;
        });
        code = {std::min(code.begin,slots[17]),std::max(code.end,slots[17]+1)};
        auto& fg = variables[0];
        framegen::Tick(2, 1); // Already off.
        framegen::Tick(0, 2);
        assert(!writes && !framegen::pause.owned);
        for (int mode : {2,3,4}) {
            fg.current = 1;
            const auto before = writes;
            framegen::Tick(mode, 100);
            framegen::Tick(mode, 101);
            framegen::Tick(mode, 610);
            assert(!fg.current && framegen::pause.owned && writes == before+1);
            framegen::Tick(0, 611);
            assert(fg.current == 1 && !framegen::pause.owned && writes == before+2);
        }
        framegen::Tick(2, 700);
        fg.current = 1; // Game changed the switch during a menu.
        framegen::Tick(0, 701);
        assert(writes == 7 && fg.current == 1 && !framegen::pause.owned);
        framegen::Tick(-1, 702);
        framegen::Tick(0, 703);
        assert(writes == 7);
        const auto setter = slots[17];
        framegen::Tick(2, 710);
        slots[17] = 0; // Temporarily unavailable during restoration.
        framegen::Tick(0, 711);
        assert(framegen::pause.owned && !framegen::Due(0, 712));
        slots[17] = setter;
        framegen::Tick(0, 1211);
        assert(!framegen::pause.owned && fg.current == 1 && writes == 9);
        std::swap(slots[7],slots[8]); // Preserve non-boolean integer modes too.
        slots[20] = reinterpret_cast<uintptr_t>(get_int);
        fg.current = 3;
        framegen::Tick(2, 1300);
        assert(framegen::pause.owned && fg.current == 0);
        framegen::Tick(0, 1301);
        assert(!framegen::pause.owned && fg.current == 3);
        std::swap(slots[7],slots[8]);
        slots[20] = 0;
        Object resources{object.table, {}, 0x20, 0};
        pairs[5].value = reinterpret_cast<uintptr_t>(&resources);
        fg.current = 1;
        const auto before = writes;
        framegen::Tick(2, 1400);
        assert(resources.current == 1 && fg.current == 0 && framegen::Owns(framegen::retain_key));
        framegen::Tick(2, 2000);
        assert(writes == before+2);
        framegen::Tick(0, 2001);
        assert(resources.current == 0 && fg.current == 1 && !framegen::retain.owned && writes == before+4);
        resources.current = 1;
        framegen::Tick(2, 2100);
        assert(!framegen::retain.owned);
        framegen::Tick(0, 2101);
        assert(resources.current == 1 && writes == before+6);
        resources.current = 0;
        framegen::Tick(3, 2200);
        assert(resources.current == 0 && !framegen::retain.owned);
        framegen::Tick(0, 2201);
        framegen::Tick(2, 2300);
        resources.current = 0;
        framegen::Tick(0, 2301);
        assert(resources.current == 0 && !framegen::retain.owned && writes == before+11);
        const auto sample = [](int mode, ULONGLONG now, bool live = true) {
            framegen::Tick(framegen::StableMode(mode, now, live), now, live);
        };
        const auto initial = writes;
        sample(2, 3000);
        sample(0, 3030);
        assert(writes == initial);
        sample(2, 3100);
        sample(2, 3150);
        sample(0, 3200);
        sample(2, 3280);
        assert(writes == initial+2 && !fg.current && resources.current == 1);
        sample(0, 3300);
        framegen::warm_frames = 4;
        sample(0, 3400);
        assert(writes == initial+3 && fg.current == 1 && resources.current == 1);
        sample(2, 3500);
        sample(2, 3550);
        assert(writes == initial+4 && !fg.current && resources.current == 1);
        sample(0, 3600);
        framegen::warm_frames = 4;
        sample(0, 3700);
        sample(0, 4199);
        assert(writes == initial+5 && fg.current == 1 && resources.current == 1);
        sample(0, 4200);
        assert(writes == initial+6 && resources.current == 0);
        sample(2, 4300);
        sample(2, 4350);
        sample(0, 4351, false);
        assert(writes == initial+10 && fg.current == 1 && resources.current == 0);
        Object tags{object.table, {}, 0x20, 0};
        pairs[6].value = reinterpret_cast<uintptr_t>(&tags);
        sample(2, 5000);
        sample(2, 5050);
        sample(0, 5100);
        assert(tags.current && !fg.current && framegen::Owns(framegen::tag_key));
        framegen::warm_frames = 3;
        sample(0, 5250);
        assert(!fg.current);
        sample(2, 5260);
        assert(!tags.current && !fg.current);
        sample(0, 5300);
        assert(!framegen::warm_frames && tags.current);
        framegen::warm_frames = 4;
        sample(0, 5400);
        assert(fg.current && tags.current);
        sample(0, 5900);
        assert(!tags.current && !resources.current && !framegen::tags.owned);
        sample(2, 6000);
        sample(2, 6050);
        sample(0, 6100);
        sample(0, 6600); // No present callbacks. Do not stay paused forever.
        assert(fg.current && tags.current);
        sample(0, 6601, false);
        assert(!tags.current && !resources.current);
        slots[17] = 0;
        console::manager = console::lookup_slot = console::lookup = slots[1] = 0;
    }
    object.flags |= 4;
    assert(!console::ReadValue(var,&value,&flags) && flags == object.flags);
    slots[8] = yes;
    assert(std::string_view(console::Bind(address,&var,false)) == "Ambiguous CVar type");
    slots[8] = slots[7] = yes + 3;
    assert(std::string_view(console::Bind(address,&var,false)) == "No native CVar type reported");
    engine::bindings = {};
    assert(VirtualFree(page,0,MEM_RELEASE));
}
void CheckBrowser() {
    using namespace silverpalace::console;
    using namespace silverpalace::console::browser;
    Registry::Pair pairs[64]{};
    struct Manager { uintptr_t table[5]{}; Registry::Array entries; uintptr_t reserved[64]{}; };
    Manager instance{{}, {reinterpret_cast<uintptr_t>(pairs), 64, 64}};
    std::wstring names[]{L"r.Test", L"r.Other", L"r.New", L"r.Unknown", L"Not valid"};
    for (size_t i = 0; i < std::size(names); ++i) {
        const auto count = static_cast<int>(names[i].size() + 1);
        pairs[2*i].key = {reinterpret_cast<uintptr_t>(names[i].c_str()), count, count};
        pairs[2*i].value = 100 + i;
    }
    const auto lookup = [&](const wchar_t* name) -> uintptr_t {
        for (size_t i = 0; i < 3; ++i) if (name == names[i]) return 100+i;
        return 0;
    };
    const auto owner = reinterpret_cast<uintptr_t>(&instance);
    auto map = Registry::Locate(owner, lookup);
    assert(map.address == reinterpret_cast<uintptr_t>(&instance.entries) && map.Current());
    wchar_t text[192]{};
    assert(map.Name(4, text, lookup) == 102 && names[2] == text);
    assert(!map.Name(1, text, lookup) && !map.Name(6, text, lookup));
    assert(!map.Name(8, text, [](const wchar_t*) { assert(false); return uintptr_t{}; }));
    ++pairs[4].value;
    assert(!map.Name(4, text, lookup) && !Registry::Locate(owner, lookup).address);
    ++instance.entries.count;
    assert(!map.Current());

    Literals literals;
    std::vector<std::wstring> found;
    const auto accept = [&](const wchar_t* name) { found.emplace_back(name); };
    literals.Feed(std::wstring_view(L"r.First"), accept);
    constexpr wchar_t second[] = L"Part\0not a.variable\0r.Second";
    literals.Feed(second, accept);
    assert((found == std::vector<std::wstring>{L"r.FirstPart", L"r.Second"}));

    auto rows = std::make_shared<Rows>(Rows{
        {"r.Test", Kind::Float}, {"r.Linked", Kind::Boolean}, {"r.Third", Kind::String, true},
        {"r.First", Kind::Float}, {"R.FIRST", Kind::Float}, {"r.Second", Kind::Integer}});
    Index list;
    list.Rebuild(rows, {"R.TEST", "r.linked"});
    assert((list.available == std::vector<size_t>{3, 5, 2}));
    list.Filter("IR", 0, true);
    assert((list.filtered == std::vector<size_t>{3}));
    list.Filter("", 1, false);
    assert((list.filtered == std::vector<size_t>{5}));
    list.Rebuild(rows, {});
    assert(list.available.size() == 5 && list.filtered.empty());
    list.Rebuild(std::make_shared<Rows>(Rows{{"r.New", Kind::Float}}), {});
    list.Filter("NEW", 0, false);
    assert((list.filtered == std::vector<size_t>{0}));
    list.Rebuild(nullptr, {});
    assert(list.available.empty() && list.filtered.empty() && list.keys.empty());
}

int main() {
    CheckBrowser();
    CheckBoolBinding();
    // Never create a priority layer without a matching Unset method.
    for (uint32_t priority : {0u, 0x05000000u}) {
        Control control; Values<double> values; Engine<double> engine;
        engine.history[priority] = 0;
        values.value = 1;
        Tick(&control,&values,&engine,true,false);
        assert(control.owned && !control.failed && values.current == 1 && control.priority == priority);
        Tick(&control,&values,&engine,false,true);
        assert(!control.owned && values.current == 0 && !engine.unsets && engine.history.size() == 1);
        Tick(&control,&values,&engine,true,true);
        Tick(&control,&values,&engine,false,false);
        assert(control.owned && control.failed && engine.history.size() == 2 && !engine.unsets);
        Tick(&control,&values,&engine,false,true);
        assert(!control.owned && !control.failed && engine.history.size() == 1 && engine.unsets == 1);
    }
    for (const auto& [flags, reason] : std::map<uint32_t,const char*>{
            {0, "Could not read CVar value or flags"}, {4, "Read-only"}, {8, "Unregistered"},
            {16, "INI placeholder (not yet registered)"}, {12, "Unregistered"}}) {
        Control control; Values<double> values; Engine<double> engine;
        if (flags) engine.history[0x0d000000]=1;
        engine.low_flags |= flags;
        Tick(&control,&values,&engine,true);
        assert(control.failed && control.status==reason && !control.original_valid);
        assert(!engine.writes && !engine.unsets);
    }
    // Reusing an existing Console entry must preserve that entry on disable.
    for (uint32_t priority : {0u, 0x05000000u, 0x0d000000u, 0x0e000000u}) {
        Control control; Values<double> values; values.value=.25;
        Engine<double> engine;engine.history[priority]=1;
        Tick(&control,&values,&engine,true);
        assert(control.owned && !control.failed && values.current==.25);
        values.value=.5;control.refresh=true;Tick(&control,&values,&engine,true);
        assert(values.original==1 && values.current==.5);
        Tick(&control,&values,&engine,false);
        assert(!control.owned && !control.failed && values.current==1);
        assert(engine.history.size()==1 && engine.history.begin()->first==priority);
        assert(engine.unsets==(priority<0x0d000000u?1u:0u));
        const auto writes=engine.writes;Tick(&control,&values,&engine,false);assert(engine.writes==writes);
    }
    // Equal values at a new priority still belong to the game, not this override.
    for (bool same_value : {false,true}) {
        Control control;Values<double> values;values.value=.25;Engine<double> engine;engine.history[0]=1;
        Tick(&control,&values,&engine,true);
        engine.history[0x0e000000]=same_value?.25:.75;
        Tick(&control,&values,&engine,false);
        assert(!control.owned && engine.history.rbegin()->second==(same_value?.25:.75));
        assert(engine.unsets==0);
    }
    // Same priority, changed value or non-priority flags: preserve external state.
    for (bool flags_only : {false,true}) {
        Control control;Values<double> values;values.value=.25;Engine<double> engine;engine.history[0]=1;
        Tick(&control,&values,&engine,true);
        if(flags_only)engine.low_flags=0x60;else engine.history[0x0d000000]=.75;
        Tick(&control,&values,&engine,false);
        assert(!control.owned && engine.unsets==0);
    }
    // Rejected writes restore their baseline; failed native rollback stays visible.
    {
        Control control;Values<double> values;values.value=.25;Engine<double> engine;engine.history[0]=1;engine.reject=true;
        Tick(&control,&values,&engine,true);
        assert(control.failed && !control.owned && values.current==1 && engine.history.size()==1);
    }
    {
        Control control;Values<double> values;values.value=.25;Engine<double> engine;engine.history[0]=1;
        Tick(&control,&values,&engine,true);engine.reject_restore=true;
        Tick(&control,&values,&engine,false);
        assert(control.failed && control.owned && control.status=="Native restoration failed");
        engine.reject_restore=false;Tick(&control,&values,&engine,false);
        assert(!control.failed && !control.owned && values.current==1);
    }
    // Text, whitespace and comma-separated values follow the same restoration contract.
    {
        Control control;Values<std::string> values;values.value=" 1,2,3 ";Engine<std::string> engine;engine.history[0x0e000000]="original, value";
        Tick(&control,&values,&engine,true);assert(values.current==" 1,2,3 ");
        Tick(&control,&values,&engine,false);assert(values.current=="original, value" && !control.owned);
    }
    // A read-only observation must never write or create a priority layer.
    {
        Control control;control.value_valid=false;Values<double> values;Engine<double> engine;engine.history[0]=1;
        Tick(&control,&values,&engine,false);
        assert(engine.writes==0 && engine.unsets==0 && values.baseline==1 && values.value==1);
    }
    std::puts("Silver Palace CVar ownership: PASS");
}
