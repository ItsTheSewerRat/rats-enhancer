// SPDX-License-Identifier: MIT
#include "../cvars/ownership.hpp"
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
template<class T> void Tick(Control* control, Values<T>* values, Engine<T>* engine, bool enabled) {
    silverpalace::UpdateOverride(control,values,enabled,
        [&](auto* value,auto* flags){return engine->Read(value,flags);},
        [&](const auto& value,auto priority){engine->Set(value,priority);},
        [&](auto priority){engine->Unset(priority);});
}
int main() {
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
