// SPDX-License-Identifier: MIT
#pragma once
#include "filters.hpp"
#include "init_bank.hpp"
#include "center.hpp"

namespace silverpalace::sound {
struct AudioPreset {
    static constexpr char key[] = "Sound.ImprovedAudioMix";
    bool enabled=false, pending=false;
    Mix settings;
    Plan loaded;
    control_bank::PageData active;
    unsigned page=0;
    std::array<Id,2> banks{};
    Routes applied;
    std::map<Key,Id> assigned;
    bool HasBank() const { return banks[0] || banks[1] || !assigned.empty() || !active.assignments.empty(); }

    // Only touch edited nodes. Streamed sounds may disappear and return with
    // authored defaults. Treat those independently of always-resident buses.
    bool Apply(const Catalog& catalog, const Engine& api, bool enable, bool streaming=false) {
        bool ok=true;
        const auto available=[&](Id id) {
            alignas(16) unsigned char position[256]{};
            const int result=api.positioning ? api.positioning(id,position) : 0;
            if (result==15) return 0;
            if (result==Engine::success || result==4) return 1;
            ok=false;
            return -1;
        };
        // A successful full apply already seeded both maps. The periodic
        // streaming check only revisits objects that can unload.
        if (enable && !streaming) {
            for (const auto& [id,v]:loaded.levels) applied.try_emplace(id,inherited_levels);
            for (const auto& [key,id]:active.assignments) assigned.try_emplace(key,0);
        }
        for (auto it=applied.begin();it!=applied.end();) {
            const auto id=it->first;
            const bool bus=catalog.IsBus(id);
            if (streaming && bus) { ++it; continue; }
            auto& current=it->second;
            const auto edit=loaded.levels.find(id);
            const auto& target=enable && edit!=loaded.levels.end() ? edit->second : inherited_levels;
            if (const auto state=bus ? 1 : available(id); state!=1) {
                if (state==0) current=inherited_levels;
            } else {
                for (size_t p=0;p<3;++p) {
                    if (current[p]==target[p]) continue;
                    const auto event=control_bank::Event(active.indices.at(id)*3+p,target[p]==inherit,page);
                    if (api.post && api.post(event,UINT64_MAX,0,nullptr,nullptr,0,nullptr,0)) current[p]=target[p];
                    else ok=false;
                }
            }
            if (target==inherited_levels && current==target) it=applied.erase(it);
            else ++it;
        }
        for (auto it=assigned.begin();it!=assigned.end();) {
            const auto& key=it->first;
            const bool bus=catalog.nodes.at(key.owner).Bus();
            if (streaming && bus) { ++it; continue; }
            const auto edit=active.assignments.find(key);
            const auto target=enable && edit!=active.assignments.end() ? edit->second : 0;
            if (const auto state=bus ? 1 : available(key.owner); state!=1) {
                if (state==0) it->second=0;
            } else if (it->second!=target) {
                const auto submit=bus ? api.set_effect : api.set_actor_effect;
                const auto value=target==UINT32_MAX ? 0u : target ? target : key.effect;
                if (submit && submit(key.owner,key.slot,value)==Engine::success) it->second=target;
                else ok=false;
            }
            if (!target && !it->second) it=assigned.erase(it);
            else ++it;
        }
        return ok;
    }
};
}
