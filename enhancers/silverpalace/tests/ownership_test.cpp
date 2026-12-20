// SPDX-License-Identifier: MIT
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "../cvars/console.hpp"
#include <cassert>
#include <map>
#include <string>
#include <cstdio>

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
    object.flags |= 4;
    assert(!console::ReadValue(var,&value,&flags) && flags == object.flags);
    slots[8] = yes;
    assert(std::string_view(console::Bind(address,&var,false)) == "Ambiguous CVar type");
    slots[8] = slots[7] = yes + 3;
    assert(std::string_view(console::Bind(address,&var,false)) == "No native CVar type reported");
    engine::bindings = {};
    assert(VirtualFree(page,0,MEM_RELEASE));
}
int main() {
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
