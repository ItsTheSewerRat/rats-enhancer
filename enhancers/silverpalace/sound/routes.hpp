// SPDX-License-Identifier: MIT
#pragma once
#include "banks.hpp"
#include <algorithm>
#include <map>
#include <sstream>
#include <span>
#include <unordered_map>

#include <string>
#include <set>
#include <cmath>
#include <cstring>
#include <compare>
#include <limits>

namespace silverpalace::sound {
using Id = uint32_t;
using Bytes = std::span<const uint8_t>;
using Levels = std::array<float,3>;
// Wwise 2024.1 SDK object reference: BusVolume, Voice Volume and Action Volume.
inline constexpr float volume_range_db = 200.f;
inline constexpr float inherit = -201.f;
inline constexpr Levels inherited_levels{inherit,inherit,inherit};
struct Dynamics {
    float threshold, ratio, output, lookahead, release;
    bool operator==(const Dynamics&) const = default;
};
struct Band {
    float db, hz, q;
    int type = 6;
    bool enabled = true;
    bool operator==(const Band&) const = default;
};
using Bands = std::array<Band,3>;
enum class Kind { eq, limiter, gain, compressor, expander, room, matrix, flanger, pitch, meter, stretch };
constexpr bool CanBypass(Kind kind) { return kind >= Kind::room; }
constexpr const char* EffectName(Kind kind) {
    constexpr const char* labels[]{"Parametric EQ","Peak limiter","Gain","Compressor","Expander",
        "RoomVerb","Matrix Reverb","Flanger","Pitch Shifter","Meter","Bypass Time Stretch"};
    return labels[static_cast<size_t>(kind)];
}
struct Parameters {
    Bands bands{};
    Dynamics limiter{};
    float gain{};
    std::array<float,8> controls{};
    bool bypass = false;
    bool operator==(const Parameters&) const = default;
};
struct PluginField {
    const char* label;
    size_t offset;
    float minimum, maximum;
    const char* format;
};
inline constexpr PluginField room_fields[]{
    {"Decay", 0, 0.2f, 8, "%.2f s"},
    {"High-frequency damping", 4, 0.5f, 10, "%.1f"},
    {"Diffusion", 8, 0, 100, "%.0f%%"},
    {"Stereo width", 12, 0, 180, "%.0f deg"},
    {"Dry level", 68, -96, 0, "%.1f dB"},
    {"Early reflections", 72, -96, 0, "%.1f dB"},
    {"Reverb level", 76, -96, 0, "%.1f dB"},
};
inline constexpr PluginField matrix_fields[]{
    {"Reverb time", 0, 0.2f, 8, "%.2f s"},
    {"High-frequency ratio", 4, 0.5f, 5, "%.2f"},
    {"Dry level", 12, -96, 0, "%.1f dB"},
    {"Wet level", 16, -96, 0, "%.1f dB"},
    {"Pre-delay", 20, 0, 100, "%.1f ms"},
};
inline constexpr PluginField flanger_fields[]{
    {"Delay", 0, 1, 20, "%.1f ms"},
    {"Dry level", 4, 0, 1, "%.2f"},
    {"Feedforward", 8, -1, 1, "%.2f"},
    {"Feedback", 12, -0.9f, 0.9f, "%.2f"},
    {"Modulation depth", 16, 0, 100, "%.0f%%"},
    {"Modulation frequency", 20, 0.05f, 10, "%.2f Hz"},
    {"Output gain", 48, -24, 6, "%+.1f dB"},
    {"Wet mix", 52, 0, 100, "%.0f%%"},
};
inline constexpr PluginField meter_fields[]{
    {"Attack", 0, 0, 1, "%.3f s"},
    {"Release", 4, 0.01f, 5, "%.3f s"},
    {"Minimum", 8, -96, -1, "%.1f dB"},
    {"Maximum", 12, 0, 12, "%.1f dB"},
    {"Hold", 16, 0, 5, "%.2f s"},
};
inline constexpr PluginField pitch_fields[]{
    {"Pitch shift", 18, -2400, 2400, "%.0f cents"},
};

// Slot 255 is a subtree rule for one shared Wwise effect. A physical slot always wins.
inline constexpr Id group_slot = 255;
struct Key {
    Id owner, slot, effect;
    auto operator<=>(const Key&) const = default;
};
struct Edit {
    Kind kind;
    Parameters params;
    bool operator==(const Edit&) const = default;
};
using Routes = std::map<Id,Levels>;
struct Overrides {
    Routes levels;
    std::map<Key,Edit> effects;
    bool operator==(const Overrides&) const = default;
};

inline std::span<const PluginField> Fields(Kind kind) {
    switch (kind) {
    case Kind::room: return room_fields;
    case Kind::matrix: return matrix_fields;
    case Kind::pitch: return pitch_fields;
    case Kind::flanger: return flanger_fields;
    case Kind::meter: return meter_fields;
    default: return {};
    }
}

struct Effect {
    Id id = 0;
    Kind kind{};
    Parameters params;
    std::vector<uint8_t> payload;
    std::map<unsigned,std::vector<Id>> inputs;
    Id output = 0;
    unsigned bases = 0;
};
struct Node {
    uint8_t type = 0;
    uint8_t positioning = 0;
    float center = 0;
    Id parent = 0, output = 0;
    Levels initial{};
    std::map<unsigned,Id> slots;
    std::set<Id> sources, events;
    std::map<unsigned,std::vector<Id>> inputs;
    bool Bus() const { return type == 8 || type == 18; }
    bool OwnsPosition() const { return !Bus() && (!parent || (positioning&1)); }
    const char* Type() const {
        switch (type) {
        case 2: return "Sound";
        case 5: return "Sequence";
        case 6: return "Switch";
        case 7: return "Actor-mixer";
        case 8: return "Bus";
        case 9: return "Blend";
        case 10: return "Music segment";
        case 11: return "Music track";
        case 12: return "Music switch";
        case 13: return "Playlist";
        case 18: return "Auxiliary bus";
        default: return "Playback target";
        }
    }
};

// Bounded readers for the v154 Wwise project. Only consume fields we understand.
struct Reader {
    Bytes data;
    bool ok = true;
    Bytes Take(size_t n) {
        if (n > data.size()) { ok = false; return {}; }
        const auto result = data.first(n);
        data = data.subspan(n);
        return result;
    }
    template<class T> T Get() {
        T value{};
        auto part = Take(sizeof(T));
        if (ok) std::memcpy(&value,part.data(),sizeof(T));
        return value;
    }
    Id Word() { return Get<Id>(); }
    unsigned Byte() { return Get<uint8_t>(); }
    unsigned Var() {
        unsigned n = 0;
        for (int i = 0; i < 4; ++i) {
            const auto v = Byte();
            n = n*128+(v & 127);
            if (!(v & 128)) return n;
        }
        ok = false;
        return 0;
    }
    void Properties(Node* node) {
        const auto keys = Take(Byte());
        for (const auto key : keys) {
            const float v = Get<float>();
            if (key == (node->Bus() ? 4 : 0)) node->initial[0] = v;
            if (key == 2 || key == 3) node->initial[key-1] = v;
            if (key == 0x29) node->center = v; // v154 Positioning_CenterPercent
        }
    }
    void Slots(Node* node) {
        const auto count = Byte();
        if (count) Byte();
        for (unsigned j=0; j<count && ok; ++j) {
            const auto slot = Byte(), id = Word();
            Byte();
            if (id && slot < 16) node->slots[slot] = id;
        }
    }
    void Inputs(std::map<unsigned,std::vector<Id>>* inputs) {
        for (auto n=Get<uint16_t>(); n && ok; --n) {
            const auto input=Word();
            Take(2);
            const auto field=Var();
            Take(5);
            Take(size_t{12}*Get<uint16_t>());
            (*inputs)[field].push_back(input);
        }
    }
    bool Route(Node* node) {
        const auto type = node->type;
        if (node->Bus()) {
            node->parent = Word();
            if (!node->parent) Word(); // device
            Properties(node);
            if (Byte()!=1) return false;
            const auto aux = Byte();
            if (aux!=21 && aux!=29) return false;
            Take(aux==29 ? 36 : 20);
            Take(size_t{18}*Word()); // ducking
            Slots(node);
            if (!data.empty() && Byte()==0) Inputs(&node->inputs);
        } else {
            if (type==2) {
                const auto plugin=Word();
                const auto stream = Byte();
                if (stream>2) return false;
                node->sources.insert(Word());
                Take(9);
                if ((plugin & 15)==2) Take(Word());
            } else if (type==11) {
                const auto count = Word();
                Byte();
                if (count > data.size()/18) return false;
                for (Id j=0; j<count; ++j) {
                    Take(5);
                    node->sources.insert(Word());
                    Take(9);
                }
                const auto clips = Word();
                Take(size_t{48}*clips + (clips ? 4 : 0));
                for (auto curves = Word(); curves && ok; --curves) {
                    Take(8);
                    Take(size_t{12}*Word());
                }
            } else if (type>=10) Byte();
            Byte();
            Slots(node);
            Byte();
            if (Byte()!=0) return false;
            node->output = Word();
            node->parent = Word();
            Byte();
            Properties(node);
            auto position=*this;
            position.Take(size_t{9}*position.Byte()); // property ranges
            node->positioning=static_cast<uint8_t>(position.Byte());
        }
        return ok && std::all_of(node->initial.begin(),node->initial.end(),[](float v){return std::isfinite(v);});
    }
    bool Plugin(Effect* fx) {
        const auto raw = data;
        const auto plugin = Word(), length = Word();
        const auto block = Take(length);
        if (!ok) return false;
        auto& p = fx->params;
        Reader r{block};
        switch (plugin) {
        case 0x00690003:
            if (length!=56) return false;
            fx->kind = Kind::eq;
            for (auto& b : p.bands) {
                b.type = static_cast<int>(r.Word());
                if (b.type<0 || b.type>6 || b.type==3) return false;
                b.db=r.Get<float>(); b.hz=r.Get<float>(); b.q=r.Get<float>(); b.enabled=r.Byte()!=0;
            }
            break;
        case 0x006c0003: case 0x006d0003: case 0x006e0003:
            if (length!=22) return false;
            fx->kind = plugin==0x006c0003 ? Kind::compressor : plugin==0x006d0003 ? Kind::expander : Kind::limiter;
            p.limiter.threshold=r.Get<float>(); p.limiter.ratio=r.Get<float>();
            p.limiter.lookahead=r.Get<float>()*1000; p.limiter.release=r.Get<float>()*1000; p.limiter.output=r.Get<float>();
            break;
        case 0x008b0003: fx->kind=Kind::gain; p.gain=r.Get<float>(); if (length!=8) return false; break;
        case 0x00760003: fx->kind=Kind::room; if (length!=186) return false; break;
        case 0x00730003: fx->kind=Kind::matrix; if (length!=29) return false; break;
        case 0x007d0003: fx->kind=Kind::flanger; if (length!=59) return false; break;
        case 0x00880003: fx->kind=Kind::pitch; if (length!=38) return false; break;
        case 0x00810003:
            if (length!=28) return false;
            fx->kind=Kind::meter; r.Take(24); fx->output=r.Word(); break;
        case 0x00820003: fx->kind=Kind::stretch; p.bypass=true; break;
        default: return false;
        }
        size_t k = 0;
        for (auto field : Fields(fx->kind))
            p.controls[k++] = Reader{block.subspan(field.offset)}.Get<float>();
        if (Byte()!=0) return false; // no media references
        Inputs(&fx->inputs);
        if (Get<uint16_t>()!=0) return false;
        fx->bases=Get<uint16_t>();
        if (!ok || data.size()!=6*fx->bases) return false;
        fx->payload.assign(raw.begin(),raw.end());
        return true;
    }
};

inline Bytes Hierarchy(Bytes bank) {
    if (bank.size()<48 || bank.size()>512u*1024u*1024u) return {};
    Reader r{bank};
    if (r.Word()!=0x44484b42 || r.Word()<32 || r.Word()!=154) return {};
    r.Take(12);
    if (r.Word()!=16261) return {};
    r.data=bank;
    while (r.data.size()>=8 && r.ok) {
        const auto tag=r.Word();
        const auto bytes=r.Take(r.Word());
        if (tag==0x43524948 && bytes.size()<=16*1024*1024) return bytes;
    }
    return {};
}

struct Catalog {
    std::map<Id,Node> nodes;
    std::map<Id,Effect> effects;
    std::map<Id,std::set<Id>> targets, links;
    // A streamed sound may identify its output bus even when Init was loaded earlier.
    std::set<Id> outputs;
    // Keep an independent revision for the mixer. New playback objects on
    // existing outputs do not change the bus tree or require label discovery.
    std::map<Id,Id> buses;
    size_t bus_revision=0;
    bool IsBus(Id id) const {
        const auto it=nodes.find(id);
        return it!=nodes.end() ? it->second.Bus() : outputs.contains(id);
    }
    // Group by audible output. Keep an actor under its authoring parent only
    // while both feed the same bus. An explicit reroute starts another branch.
    Id Output(Id id) const {
        for (int depth=0; id && depth<128; ++depth) {
            const auto it=nodes.find(id);
            if (it==nodes.end()) return 0;
            if (it->second.Bus()) return id;
            if (it->second.output) return it->second.output;
            id=it->second.parent;
        }
        return 0;
    }
    Id Parent(Id id) const {
        const auto it=nodes.find(id);
        if (it==nodes.end()) return 0;
        const auto& n=it->second;
        if (n.Bus() || !n.output || Output(n.parent)==n.output) return n.parent;
        return n.output;
    }
    Id PositionOwner(Id id) const {
        for (int depth=0; id && depth<128; ++depth) {
            const auto it=nodes.find(id);
            if (it==nodes.end()) return IsBus(id) ? id : 0;
            if (it->second.Bus() || it->second.OwnsPosition()) return id;
            id=it->second.parent;
        }
        return 0;
    }
    template<class Visit> void Ancestors(Id id, Visit visit) const {
        for (int depth=0; id && depth<128; ++depth) {
            if (!visit(id)) break;
            id=Parent(id);
        }
    }
    const Edit* Resolve(const Overrides& edits, Key key, bool individual=true) const {
        const auto match=[&](Key k)->const Edit* {
            const auto it=edits.effects.find(k);
            return it==edits.effects.end() ? nullptr : &it->second;
        };
        if (individual) if (const auto* e=match(key)) return e;
        const Edit* found=nullptr;
        Ancestors(key.owner,[&](Id id) {
            found=match({id,group_slot,key.effect});
            return !found;
        });
        return found ? found : match({0,group_slot,key.effect});
    }
    std::set<Id> changed, processors;
    size_t revision = 0, routing_generation = 0;
    std::set<Id> cached_buses, cached_effects;
    // The fallback may arrive after streamed banks. Remember only what it
    // contributed so a real Init can retire removed routes without flushing sounds.
    bool Seed(Bytes hierarchy) {
        Catalog seed;
        if (!seed.Read(hierarchy) || seed.buses.empty()) return false;
        for (auto [id,parent]:seed.buses) {
            if (nodes.contains(id) && nodes.at(id).type) continue;
            cached_buses.insert(id);
            buses[id]=parent;
            nodes[id]=std::move(seed.nodes.at(id));
            if (!nodes.at(id).slots.empty()) processors.insert(id);
            changed.insert(id);
        }
        for (auto& [id,fx]:seed.effects)
            if (effects.try_emplace(id,std::move(fx)).second) cached_effects.insert(id);
        ++bus_revision;
        ++revision;
        return true;
    }
    bool Read(Bytes hierarchy,bool live_init=false) {
        Reader r{hierarchy};
        const auto count=r.Word();
        if (!count || count>r.data.size()/9) return false;
        // Check the whole directory before publishing any entries.
        auto check=r;
        for (Id i=0; i<count; ++i) {
            check.Byte();
            const auto n=check.Word();
            if (n<4 || check.Take(n).empty()) return false;
        }
        if (!check.data.empty()) return false;
        if (live_init && !cached_buses.empty()) {
            for (auto id:cached_buses) {
                nodes.erase(id);
                processors.erase(id);
                changed.erase(id);
                if (outputs.contains(id)) buses[id]=0;
                else buses.erase(id);
            }
            for (auto id:cached_effects) effects.erase(id);
            cached_buses.clear();
            cached_effects.clear();
            ++routing_generation;
            ++bus_revision;
        }
        std::map<Id,std::pair<unsigned,Id>> actions;
        std::map<Id,std::vector<Id>> events;
        for (Id i=0; i<count; ++i) {
            const auto type=r.Get<uint8_t>();
            Reader item{r.Take(r.Word())};
            const auto id=item.Word();
            if (!id) continue;
            if (type==16 || type==17) {
                if (!live_init && effects.contains(id)) continue;
                Effect fx;
                fx.id=id;
                if (item.Plugin(&fx)) effects.insert_or_assign(id,std::move(fx));
            } else if (type==3) {
                const auto code=item.Get<uint16_t>();
                const auto target=item.Word();
                if (item.ok) actions[id]={code,target};
            } else if (type==4) {
                const auto n=item.Var();
                if (n<=item.data.size()/4) for (unsigned j=0; j<n; ++j) events[id].push_back(item.Word());
            } else if (type==2 || (type>=5 && type<=13) || type==18) {
                Node node;
                node.type=type;
                if (!item.Route(&node) || node.parent==id || node.output==id) continue;
                auto& dest=nodes[id];
                if (!node.slots.empty()) processors.insert(id);
                if (!dest.type || (!node.sources.empty() && !dest.sources.contains(*node.sources.begin()))) changed.insert(id);
                if (!dest.type || (live_init && node.Bus())) {
                    if (live_init) changed.insert(id);
                    if (node.output) {
                        outputs.insert(node.output);
                        if (buses.try_emplace(node.output,0).second) ++bus_revision;
                    }
                    if (node.Bus()) {
                        buses.insert_or_assign(id,node.parent);
                        ++bus_revision;
                    }
                    node.events=std::move(dest.events);
                    dest=std::move(node);
                } else dest.sources.insert(node.sources.begin(),node.sources.end());
            }
        }
        for (const auto& [event,list] : events) {
            auto& direct=targets[event];
            for (auto action : list) {
                const auto [code,id]=actions[action];
                if (!id) continue;
                if (code==0x2103) links[event].insert(id);
                if (code!=0x403) continue;
                direct.insert(id);
                auto& node=nodes[id];
                if (!node.type) node.initial=inherited_levels;
                if (node.events.insert(event).second) changed.insert(id);
            }
        }
        ++revision;
        return true;
    }
};
}
