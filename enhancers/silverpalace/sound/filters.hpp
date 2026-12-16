// SPDX-License-Identifier: MIT
#pragma once
#include "mix.hpp"

namespace silverpalace::sound {
struct Plan {
    Routes levels;
    std::map<Key,Edit> effects;
    bool keep_curves=false;
    bool operator==(const Plan&) const = default;
    void Resolve(const Catalog& catalog, const Mix& mix) {
        keep_curves=mix.keep_curves;
        for (const auto& [id,v] : mix.routes.levels) {
            const auto it=catalog.nodes.find(id);
            if (it==catalog.nodes.end()) {
                // Explicit filter overrides use Wwise's reset actions even when
                // the bus definition (and therefore the defaults) arrived early.
                if (catalog.IsBus(id) && v!=inherited_levels) levels[id]=v;
                continue;
            }
            auto values=v;
            for (size_t j=0;j<v.size();++j)
                if (values[j]==it->second.initial[j]) values[j]=inherit;
            if (values!=inherited_levels) levels[id]=values;
        }
        if (mix.routes.effects.empty()) return;
        for (auto id : catalog.processors) {
            const auto& node=catalog.nodes.at(id);
            for (auto [slot,original] : node.slots) {
                const auto def=catalog.effects.find(original);
                if (def==catalog.effects.end()) continue;
                Key key{id,slot,original};
                const auto* edit=catalog.Resolve(mix.routes,key);
                if (edit && edit->kind==def->second.kind) effects.emplace(key,*edit);
            }
        }
    }
};

namespace control_bank {
inline constexpr uint32_t bank = ShortId("rats_sp_combat");
constexpr Id Page(Id id, unsigned page) { return id ^ (page ? 0x40000000u : 0u); }
constexpr Id Event(size_t i, bool reset, unsigned page) {
    return Page(1349113723u + 2 * static_cast<Id>(i) + reset,page);
}
constexpr Id EffectId(size_t i, unsigned page) {
    return Page(ShortId("rats_sp_bus_fx") + static_cast<Id>(i),page);
}

// Clone the actual plug-in settings, including channel flags, output gain and
// meter destinations. Only change the fields provided by the editor.
inline void Clone(UserBank& out, Id id, const Effect& def, const Parameters& p, bool dynamic) {
    const auto length=Reader{Bytes(def.payload).subspan(4)}.Word();
    const auto end=8+length;
    const bool curves=dynamic && !def.inputs.empty();
    out.Object(16,static_cast<Id>(4+(curves ? def.payload.size() : end+7)),id);
    const auto start=out.bytes.size()+8;
    out.bytes.insert(out.bytes.end(),def.payload.begin(),curves ? def.payload.end() : def.payload.begin()+end);
    if (!curves) out.Zero(7);
    const auto put=[&](size_t offset,auto value) {
        std::memcpy(out.bytes.data()+start+offset,&value,sizeof(value));
    };
    if (def.kind==Kind::gain) put(0,p.gain);
    else if (def.kind==Kind::eq) {
        for (size_t i=0;i<3;++i) {
            const auto& b=p.bands[i];
            put(i*17,b.type); put(i*17+4,b.db); put(i*17+8,b.hz);
            put(i*17+12,b.q); put(i*17+16,static_cast<uint8_t>(b.enabled));
        }
    } else if (CanBypass(def.kind)) {
        size_t i=0;
        for (const auto& field:Fields(def.kind)) put(field.offset,p.controls[i++]);
    } else {
        const auto& d=p.limiter;
        put(0,d.threshold); put(4,d.ratio); put(8,d.lookahead/1000.f);
        put(12,d.release/1000.f); put(16,d.output);
    }
    if (!curves) return;
    // v154 stores another base value for each RTPC-driven field.
    for (size_t i=out.bytes.size()-6*def.bases;i<out.bytes.size();i+=6) {
        const unsigned field=out.bytes[i];
        if (def.kind==Kind::eq && (field==1 || field==6 || field==11))
            std::memcpy(out.bytes.data()+i+2,&p.bands[field/5].db,4);
        if (def.kind==Kind::compressor && field==0)
            std::memcpy(out.bytes.data()+i+2,&p.limiter.threshold,4);
    }
}

struct PageData {
    std::map<Id,size_t> indices;
    std::map<Key,Id> assignments;
    std::vector<uint8_t> Build(const Catalog& catalog, const Plan& plan, unsigned page, const Routes& applied) {
        UserBank out(Page(bank,page));
        for (const auto& [key,edit]:plan.effects) {
            const auto id=EffectId(assignments.size(),page);
            assignments[key]=edit.params.bypass ? UINT32_MAX : id;
            if (!edit.params.bypass) Clone(out,id,catalog.effects.at(key.effect),edit.params,plan.keep_curves);
        }
        for (const auto& [id,v]:plan.levels) indices.emplace(id,indices.size());
        for (const auto& [id,v]:applied) indices.emplace(id,indices.size());
        for (auto [id,index]:indices) {
            const bool bus=catalog.IsBus(id);
            const auto it=plan.levels.find(id);
            const auto& values=it==plan.levels.end() ? inherited_levels : it->second;
            for (size_t prop=0;prop<3;++prop) {
                const auto i=index*3+prop;
                constexpr uint8_t codes[][2]{{0x0c,0x0d},{0x0e,0x0f},{0x20,0x30}};
                for (bool reset : {false,true}) {
                    const auto action=Page(368288699u+2*static_cast<Id>(i)+reset,page);
                    out.Object(3,28,action);
                    out.bytes.push_back(2);
                    out.bytes.push_back(!bus && !prop ? 10+reset : codes[prop][reset]);
                    out.Word(id); out.bytes.push_back(bus); out.Zero(2);
                    out.bytes.push_back(4); out.bytes.push_back(reset ? 0 : 1);
                    out.Float(reset || values[prop]==inherit ? 0.f : values[prop]); out.Zero(9);
                    out.Object(4,9,Event(i,reset,page));
                    out.bytes.push_back(1); out.Word(action);
                }
            }
        }
        out.Finish();
        return std::move(out.bytes);
    }
};
}
}
