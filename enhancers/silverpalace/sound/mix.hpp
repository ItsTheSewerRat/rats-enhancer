// SPDX-License-Identifier: MIT
#pragma once
#include "channels.hpp"
#include <algorithm>
#include <cmath>
#include <locale>
#include <sstream>
#include <string>
#include <cstdint>

namespace silverpalace::sound {
// Public Wwise API exported by the client itself. Never load a second sound engine.
struct Engine {
    static constexpr int success = 1;
    ChannelApi channels;
    bool (*initialized)() = nullptr;
    int (*state)(uint32_t, uint32_t*) = nullptr;
    int (*set_actor_effect)(uint32_t, uint32_t, uint32_t) = nullptr;
    int (*set_effect)(uint32_t, uint32_t, uint32_t) = nullptr;
    int (*set_rtpc)(Id,float,uint64_t,int,int,bool) = nullptr;
    int (*reset_rtpc)(Id,uint64_t,int,int,bool) = nullptr;

    int (*positioning)(uint32_t, void*) = nullptr;
    uint32_t (*post)(uint32_t, uint64_t, uint32_t, void*, void*, uint32_t, void*, uint32_t) = nullptr;
    int (*load)(const void*, uint32_t, uint32_t*) = nullptr;
    int (*unload)(uint32_t, const void*, uint32_t) = nullptr;
    template<class Resolve> void Bind(Resolve resolve) {
        channels.Bind(resolve);
        set_rtpc=std::bit_cast<decltype(set_rtpc)>(resolve("?SetRTPCValue@SoundEngine@AK@@YA?AW4AKRESULT@@IM_KHW4AkCurveInterpolation@@_N@Z"));
        reset_rtpc=std::bit_cast<decltype(reset_rtpc)>(resolve("?ResetRTPCValue@SoundEngine@AK@@YA?AW4AKRESULT@@I_KHW4AkCurveInterpolation@@_N@Z"));
        positioning = std::bit_cast<decltype(positioning)>(resolve("?GetPositioningInfo@Query@SoundEngine@AK@@YA?AW4AKRESULT@@IAEAUAkPositioningInfo@@@Z"));
        post = std::bit_cast<decltype(post)>(resolve("?PostEvent@SoundEngine@AK@@YAII_KIP6AXW4AkCallbackType@@PEAUAkCallbackInfo@@@ZPEAXIPEAUAkExternalSourceInfo@@I@Z"));
        load = std::bit_cast<decltype(load)>(resolve("?LoadBankMemoryCopy@SoundEngine@AK@@YA?AW4AKRESULT@@PEBXIAEAI@Z"));
        unload = std::bit_cast<decltype(unload)>(resolve("?UnloadBank@SoundEngine@AK@@YA?AW4AKRESULT@@IPEBXI@Z"));
        initialized = std::bit_cast<decltype(initialized)>(resolve("?IsInitialized@SoundEngine@AK@@YA_NXZ"));
        state = std::bit_cast<decltype(state)>(resolve("?GetState@Query@SoundEngine@AK@@YA?AW4AKRESULT@@IAEAI@Z"));
        set_actor_effect = std::bit_cast<decltype(set_actor_effect)>(resolve("?SetActorMixerEffect@SoundEngine@AK@@YA?AW4AKRESULT@@III@Z"));
        set_effect = std::bit_cast<decltype(set_effect)>(resolve("?SetBusEffect@SoundEngine@AK@@YA?AW4AKRESULT@@III@Z"));
    }
    bool Ready() const { return initialized && initialized(); }

    // The ActiveCharacter group belongs to the project Init bank. A successful
    // query establishes readiness, not which effect is currently in each slot.
    bool BankReady() const {
        uint32_t character = 0;
        return Ready() && state && state(1934190550u, &character) == success;
    }

    bool LoadBank(const auto& data, uint32_t expected, uint32_t* owned) const {
        if (*owned) return *owned == expected;
        if (!load || !unload) return false;
        uint32_t id = 0;
        // Never unload a bank already owned by another caller.
        if (load(data.data(), static_cast<uint32_t>(data.size()), &id) != success) return false;
        if (id != expected) {
            unload(id, nullptr, 0);
            return false;
        }
        *owned = id;
        return true;
    }
};

struct BankSettings {
    bool bypass = false, threshold_override = false;
    float threshold = 0, ratio = 2, release = 80;
    int health_low = 50, health_high = 20, focus_low = 25;
    float focus_gain = -3;
    bool operator==(const BankSettings&) const = default;
};
struct Mix {
    BankSettings init;
    Overrides routes;
    bool keep_curves = false;
    ChannelSettings channels;
    std::map<Id,int> centers;
    bool operator==(const Mix&) const = default;

    std::string Encode() const {
        std::ostringstream stream;
        stream.imbue(std::locale::classic());
        stream.precision(9);
        const bool routing=channels!=ChannelSettings{} || !centers.empty();
        stream << (!centers.empty() ? "v9 " : routing ? "v8 " : "v7 ") << init.bypass << ' ' << init.threshold_override << ' ' << init.threshold
               << ' ' << init.ratio << ' ' << init.release << ' ' << init.health_low << ' ' << init.health_high
               << ' ' << init.focus_low << ' ' << init.focus_gain;
        stream << ' ' << routes.levels.size();
        for (const auto& [id,v] : routes.levels)
            stream << ' ' << id << ' ' << v[0] << ' ' << v[1] << ' ' << v[2];
        stream << ' ' << routes.effects.size();
        for (const auto& [key,edit] : routes.effects) {
            stream << ' ' << key.owner << ' ' << key.slot << ' ' << key.effect << ' ' << static_cast<int>(edit.kind);
            const auto& p = edit.params;
            if (CanBypass(edit.kind)) {
                stream << ' ' << p.bypass;
                for (size_t j=0; j<Fields(edit.kind).size(); ++j) stream << ' ' << p.controls[j];
            } else if (edit.kind == Kind::gain) stream << ' ' << p.gain;
            else if (edit.kind == Kind::eq) {
                for (auto band : p.bands)
                    stream << ' ' << band.enabled << ' ' << band.type << ' ' << band.db << ' ' << band.hz << ' ' << band.q;
            } else {
                const auto& d = p.limiter;
                stream << ' ' << d.threshold << ' ' << d.ratio << ' ' << d.output << ' ' << d.lookahead << ' ' << d.release;
            }
        }
        stream << ' ' << keep_curves;
        if (routing) {
            stream << ' ' << channels.dialogue << ' ' << channels.movie;
            for (int level:channels.volume) stream << ' ' << level;
        }
        if (!centers.empty()) {
            stream << ' ' << centers.size();
            for (const auto& [id,percent]:centers) stream << ' ' << id << ' ' << percent;
        }
        return stream.str();
    }
    bool Decode(const std::string& text);
};

// The Improved preset and v1-v5 imports are the only consumers of the original
// combat layout. These are preferences, never a source of runtime routing.
struct Legacy {
    static constexpr std::array layers{952822212u,662633870u,323343167u,675021192u,134559137u,666244544u,37611359u,896906614u,137887355u,445314378u};
    static constexpr std::array trim_defaults{0.f,0.f,0.f,-2.f,-2.f,-2.f,-1.f};
    static constexpr Bands presence_bands{{{-1.5f,400,.82f}, {2,3500,.85f}, {2.5f,8000,1}}};
    static constexpr Bands bass_bands{{{0,63,1},{0,125,1},{0,250,1}}};
    static constexpr Bands mid_bands{{{0,500,1},{0,1000,1},{0,2000,1}}};
    // Times are in milliseconds. Use native ShareSets for unmodified channels.
    std::array<Dynamics,5> dynamics{{
        {-10,3,3,10,100}, {-8,3,3,10,100}, {-16,3,0,20,100}, {-16,3,0,20,100}, {-1,50,0,10,30}
    }};
    float gain = 10;
    std::array<bool,7> eq{true,false,false,true,false,false,false};
    std::array<Bands,7> bands{presence_bands,bass_bands,mid_bands,presence_bands,bass_bands,mid_bands,
                             Bands{{{0,300,1},{0,600,1},{0,900,1}}}};
    std::array<float,7> trim = trim_defaults;
    std::array<int,10> low{0,0,0,0,0,0,15,15,15,15}, high{15,15,10,15,10,10,10,5,15,10};

    Mix Convert() const {
        Mix m;
        constexpr float stock_high[]{15,15,10,15,10,10,10,5,15,10};
        for (size_t i=0;i<layers.size();++i) {
            if (low[i]!=15 || high[i]!=stock_high[i])
                m.routes.levels[layers[i]]={inherit,low[i]==15?inherit:float(low[i]),high[i]==stock_high[i]?inherit:float(high[i])};
        }
        constexpr Dynamics stock[]{{-22,10,0,10,100},{-24,10,0,10,100},{-34,10,0,20,100},
                                   {-22,10,0,20,100},{-3,50,2,10,30}};
        const auto stage=[&](Key key,size_t i) {
            if (!eq[i]) return;
            auto data=bands[i];
            if (i==0 || i==3) data[2].type=5;
            m.routes.effects[key]={Kind::eq,{.bands=data}};
        };
        // A shared plug-in may be used outside the original combat preset.
        // Keep its individual bindings narrow, including across saved upgrades.
        constexpr Id attacks[]{2455545599u,2421250439u,3334167055u};
        for (auto id:attacks) {
            stage({id,2,1815187648u},0);
            stage({id,0,2563127338u},1);
            stage({id,1,3066603082u},2);
        }
        stage({ShortId("imp"),group_slot,3055875169u},3);
        stage({ShortId("imp"),group_slot,2309289285u},4);
        stage({ShortId("imp"),group_slot,2946691593u},5);
        stage({4267944070u,1,2708081926u},6);
        constexpr Key limiters[]{{attacks[0],3,2225911217u},{attacks[1],3,4021887151u},
            {attacks[2],3,579875357u},{2522635885u,3,2475684978u},{3803692087u,1,1459522457u}};
        for (size_t i=0;i<dynamics.size();++i) if (dynamics[i]!=stock[i])
            m.routes.effects[limiters[i]]={Kind::limiter,{.limiter=dynamics[i]}};
        if (dynamics[3]!=stock[3]) m.routes.effects[{2569385675u,3,2475684978u}]={Kind::limiter,{.limiter=dynamics[3]}};
        if (gain!=10) m.routes.effects[{3803692087u,0,3692357985u}]={Kind::gain,{.gain=gain}};
        constexpr Key trims[]{{2455545599u,4,4220240561u},{2421250439u,4,225791941u},
            {3334167055u,4,101849373u},{2522635885u,4,2039680057u},{2569385675u,4,2039680057u},
            {4267944070u,0,2101380804u},{579367693u,0,3448559099u}};
        for (size_t i=0;i<trim.size();++i) if (trim[i]!=trim_defaults[i])
            m.routes.effects[trims[i]]={Kind::gain,{.gain=trim[i]}};
        return m;
    }
};
inline bool Mix::Decode(const std::string& text) {
    std::istringstream stream(text);
    stream.imbue(std::locale::classic());
    std::string version;
    const auto read = [&](auto& value, float lo, float hi) {
        return (stream >> value) && value >= lo && value <= hi;
    };
    if (!(stream >> version) || version.size()!=2 || version[0]!='v' || version[1]<'1' || version[1]>'9') return false;
    const int format=version[1]-'0';
    Mix result;
    Legacy m;
    if (format<6) {
        if (!read(m.gain,0,10)) return false;
        const bool legacy=format==1;
        for (size_t i = 0; i < (legacy ? 1 : m.eq.size()); ++i) if (!(stream >> m.eq[i])) return false;
        for (auto& v : m.dynamics)
            if (!read(v.threshold,-60,0) || !read(v.ratio,1,50) || !read(v.output,-24,12)
                || !read(v.lookahead,1,100) || !read(v.release,10,1000)) return false;
        for (size_t i = 0; i < (legacy ? 1 : m.bands.size()); ++i) for (auto& b : m.bands[i])
            if (!read(b.db,-12,12) || !read(b.hz,20,20000) || !read(b.q,.1f,10)) return false;
        for (auto* filters : {&m.low,&m.high})
            for (size_t i = 0; i < (legacy ? 6 : filters->size()); ++i) if (!read((*filters)[i],0,100)) return false;
        if (legacy) {
            m.eq[3] = m.eq[0];
            m.bands[3] = m.bands[0];
        } else for (auto& db : m.trim) if (!read(db,-24,12)) return false;
        result=m.Convert();
    }
    if (format>=2) {
        auto& h = result.init;
        if (!(stream >> h.bypass >> h.threshold_override) || !read(h.threshold,-48,48)
            || !read(h.ratio,1,100) || !read(h.release,10,5000) || !read(h.health_low,0,100)
            || !read(h.health_high,0,100) || !read(h.focus_low,0,100) || !read(h.focus_gain,-24,0)) return false;
    }
    if (format>=3) {
        size_t count;
        if (!(stream>>count) || count>100000) return false;
        for (size_t i=0;i<count;++i) {
            Id id;
            if (!(stream>>id) || !id) return false;
            Levels v;
            // v3-v6 used -97 for inheritance. It is a real volume in v7.
            const float unset=format<7 ? -97.f : inherit;
            for (size_t j=0;j<v.size();++j) {
                if (!read(v[j],unset,j?100.f:(format<7 ? 24.f : volume_range_db))) return false;
                if (v[j]==unset) v[j]=inherit;
                else if (v[j]<(j?0.f:(format<7 ? -96.f : -volume_range_db))) return false;
            }
            if (format<6 && std::find(Legacy::layers.begin(),Legacy::layers.end(),id)!=Legacy::layers.end()) {
                const auto old=result.routes.levels.find(id);
                v[1]=old==result.routes.levels.end()?inherit:old->second[1];
                v[2]=old==result.routes.levels.end()?inherit:old->second[2];
            }
            result.routes.levels[id]=v;
        }
        if (!(stream>>count) || count>50000) return false;
        for (size_t i=0;i<count;++i) {
            Key key;
            if (!(stream>>key.owner>>key.slot>>key.effect) || !key.effect ||
                (key.slot!=group_slot && (!key.owner || key.slot>=16))) return false;
            unsigned type=0;
            if (format>=6) {
                if (!(stream>>type) || type>static_cast<unsigned>(Kind::stretch)) return false;
            } else {
                // Older test presets omitted the plug-in type, so decoding them
                // before bank arrival requires this ID-to-layout migration table.
                static constexpr struct { Id id; Kind kind; } old[]{
#include "legacy_types.inc"
                };
                const auto it=std::find_if(std::begin(old),std::end(old),[&](auto x){return x.id==key.effect;});
                if (it==std::end(old)) return false;
                type=static_cast<unsigned>(it->kind);
            }
            auto& e=result.routes.effects[key];
            e.kind=static_cast<Kind>(type);
            auto& p=e.params;
            if (CanBypass(e.kind)) {
                if (format==3) { p.bypass=true; continue; }
                if (!(stream>>p.bypass) || (!p.bypass && Fields(e.kind).empty())) return false;
                size_t j=0;
                for (const auto& field : Fields(e.kind))
                    if (!read(p.controls[j++],field.minimum,field.maximum)) return false;
            } else if (e.kind==Kind::gain) {
                if (!read(p.gain,-24,12)) return false;
            } else if (e.kind==Kind::eq) {
                for (auto& b:p.bands)
                    if (!(stream>>b.enabled) || !read(b.type,0,6) || b.type==3 || !read(b.db,-12,12) ||
                        !read(b.hz,20,20000) || !read(b.q,.1f,10)) return false;
            } else {
                auto& d=p.limiter;
                if (!read(d.threshold,-60,0) || !read(d.ratio,1,50) || !read(d.output,-24,12)
                    || !read(d.lookahead,1,100) || !read(d.release,10,1000)) return false;
            }
        }
    }
    if (format>=5 && !(stream>>result.keep_curves)) return false;
    if (format>=8) {
        if (!read(result.channels.dialogue,0,100) || !read(result.channels.movie,0,100)) return false;
        for (auto& level:result.channels.volume) if (!read(level,0,100)) return false;
    }
    if (format>=9) {
        size_t count;
        if (!(stream>>count) || count>100000) return false;
        for (size_t i=0;i<count;++i) {
            Id id;
            int percent;
            if (!(stream>>id) || !id || !read(percent,0,100) || !result.centers.emplace(id,percent).second)
                return false;
        }
    }
    if (!(stream>>std::ws).eof()) return false;
    *this=std::move(result);
    return true;
}
}
