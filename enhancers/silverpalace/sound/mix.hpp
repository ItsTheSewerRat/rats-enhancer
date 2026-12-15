// SPDX-License-Identifier: MIT
#pragma once
#include "banks.hpp"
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
    bool (*initialized)() = nullptr;
    int (*state)(uint32_t, uint32_t*) = nullptr;
    int (*set_effect)(uint32_t, uint32_t, uint32_t) = nullptr;

    int (*positioning)(uint32_t, void*) = nullptr;
    uint32_t (*post)(uint32_t, uint64_t, uint32_t, void*, void*, uint32_t, void*, uint32_t) = nullptr;
    int (*load)(const void*, uint32_t, uint32_t*) = nullptr;
    int (*unload)(uint32_t, const void*, uint32_t) = nullptr;
    template<class Resolve> void Bind(Resolve resolve) {
        positioning = std::bit_cast<decltype(positioning)>(resolve("?GetPositioningInfo@Query@SoundEngine@AK@@YA?AW4AKRESULT@@IAEAUAkPositioningInfo@@@Z"));
        post = std::bit_cast<decltype(post)>(resolve("?PostEvent@SoundEngine@AK@@YAII_KIP6AXW4AkCallbackType@@PEAUAkCallbackInfo@@@ZPEAXIPEAUAkExternalSourceInfo@@I@Z"));
        load = std::bit_cast<decltype(load)>(resolve("?LoadBankMemoryCopy@SoundEngine@AK@@YA?AW4AKRESULT@@PEBXIAEAI@Z"));
        unload = std::bit_cast<decltype(unload)>(resolve("?UnloadBank@SoundEngine@AK@@YA?AW4AKRESULT@@IPEBXI@Z"));
        initialized = std::bit_cast<decltype(initialized)>(resolve("?IsInitialized@SoundEngine@AK@@YA_NXZ"));
        state = std::bit_cast<decltype(state)>(resolve("?GetState@Query@SoundEngine@AK@@YA?AW4AKRESULT@@IAEAI@Z"));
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

namespace combat_bank {
inline constexpr uint32_t gain = ShortId("rats_sp_master_gain");
inline constexpr uint32_t trim = ShortId("rats_sp_trim");
inline constexpr uint32_t eq_base = ShortId("rats_sp_eq");
inline constexpr uint32_t master = ShortId("rats_sp_master_limiter");
inline constexpr uint32_t presence = ShortId("rats_sp_presence_eq");
inline constexpr uint32_t attack = ShortId("rats_sp_attack_limiter");
inline constexpr uint32_t gunfire = ShortId("rats_sp_gunfire_limiter");
inline constexpr uint32_t impact = ShortId("rats_sp_impact_limiter");
inline constexpr uint32_t secondary = ShortId("rats_sp_secondary_limiter");
}

// Wwise Init.bnk, project 16261. Slot 2 is the upper EQ, slot 3 the peak limiter.
// The normal attack and shot buses use 10 ms lookahead, the others use 20 ms.
inline constexpr std::array trim_defaults{0.f,0.f,0.f,-2.f,-2.f,-2.f,-1.f};
inline constexpr std::array trim_names{"Attacks","Gunfire","Secondary actions","Weapon impacts","Firearm impacts","Weapon group","Impact group"};
struct EffectSlot {
    uint32_t bus, original, replacement, index = 3;
};
inline constexpr std::array slots{
    EffectSlot{2455545599u, 2225911217u, combat_bank::attack}, // Attacks
    EffectSlot{2421250439u, 4021887151u, combat_bank::gunfire}, // Gunfire
    EffectSlot{3334167055u,  579875357u, combat_bank::secondary}, // Secondary actions
    EffectSlot{2522635885u, 2475684978u, combat_bank::impact}, // Weapon impacts
    EffectSlot{2569385675u, 2475684978u, combat_bank::impact}, // Firearm impacts
    EffectSlot{2455545599u, 1815187648u, combat_bank::presence, 2},
    EffectSlot{2421250439u, 1815187648u, combat_bank::presence, 2},
    EffectSlot{3334167055u, 1815187648u, combat_bank::presence, 2},
    EffectSlot{2522635885u, 3055875169u, combat_bank::eq_base+3, 2},
    EffectSlot{2569385675u, 3055875169u, combat_bank::eq_base+3, 2},
    EffectSlot{3803692087u, 1459522457u, combat_bank::master, 1},
    EffectSlot{3803692087u, 3692357985u, combat_bank::gain, 0},
    EffectSlot{2455545599u,4220240561u,combat_bank::trim+0,4},
    EffectSlot{2421250439u,225791941u,combat_bank::trim+1,4},
    EffectSlot{3334167055u,101849373u,combat_bank::trim+2,4},
    EffectSlot{2522635885u,2039680057u,combat_bank::trim+3,4},
    EffectSlot{2569385675u,2039680057u,combat_bank::trim+4,4},
    EffectSlot{4267944070u,2101380804u,combat_bank::trim+5,0},
    EffectSlot{579367693u,3448559099u,combat_bank::trim+6,0},
    EffectSlot{2455545599u,2563127338u,combat_bank::eq_base+1,0},
    EffectSlot{2421250439u,2563127338u,combat_bank::eq_base+1,0},
    EffectSlot{3334167055u,2563127338u,combat_bank::eq_base+1,0},
    EffectSlot{2455545599u,3066603082u,combat_bank::eq_base+2,1},
    EffectSlot{2421250439u,3066603082u,combat_bank::eq_base+2,1},
    EffectSlot{3334167055u,3066603082u,combat_bank::eq_base+2,1},
    EffectSlot{2522635885u,2309289285u,combat_bank::eq_base+4,0},
    EffectSlot{2569385675u,2309289285u,combat_bank::eq_base+4,0},
    EffectSlot{2522635885u,2946691593u,combat_bank::eq_base+5,1},
    EffectSlot{2569385675u,2946691593u,combat_bank::eq_base+5,1},
    EffectSlot{4267944070u,2708081926u,combat_bank::eq_base+6,1},
};

struct Dynamics {
    float threshold, ratio, output, lookahead, release;
    bool operator==(const Dynamics&) const = default;
};
struct Band {
    float db, hz, q;
    bool operator==(const Band&) const = default;
};
using Bands = std::array<Band,3>;
inline constexpr Bands presence_bands{{{-1.5f,400,.82f}, {2,3500,.85f}, {2.5f,8000,1}}};
inline constexpr Bands bass_bands{{{0,63,1},{0,125,1},{0,250,1}}};
inline constexpr Bands mid_bands{{{0,500,1},{0,1000,1},{0,2000,1}}};
struct BankSettings {
    bool bypass = false, threshold_override = false;
    float threshold = 0, ratio = 2, release = 80;
    int health_low = 50, health_high = 20, focus_low = 25;
    float focus_gain = -3;
    bool operator==(const BankSettings&) const = default;
};
struct Mix {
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
    BankSettings init;
    bool operator==(const Mix&) const = default;

    std::string Encode() const {
        std::ostringstream stream;
        stream.imbue(std::locale::classic());
        stream.precision(9);
        stream << "v2 " << gain;
        for (bool on : eq) stream << ' ' << on;
        for (auto v : dynamics) stream << ' ' << v.threshold << ' ' << v.ratio << ' ' << v.output
                                       << ' ' << v.lookahead << ' ' << v.release;
        for (const auto& group : bands) for (auto b : group) stream << ' ' << b.db << ' ' << b.hz << ' ' << b.q;
        for (int x : low) stream << ' ' << x;
        for (int x : high) stream << ' ' << x;
        for (float db : trim) stream << ' ' << db;
        stream << ' ' << init.bypass << ' ' << init.threshold_override << ' ' << init.threshold
               << ' ' << init.ratio << ' ' << init.release << ' ' << init.health_low << ' ' << init.health_high
               << ' ' << init.focus_low << ' ' << init.focus_gain;
        return stream.str();
    }
    bool Decode(const std::string& text) {
        Mix m;
        std::istringstream stream(text);
        stream.imbue(std::locale::classic());
        std::string version;
        const auto read = [&](auto& value, float lo, float hi) {
            return (stream >> value) && value >= lo && value <= hi;
        };
        if (!(stream >> version) || (version != "v1" && version != "v2") || !read(m.gain,0,10)) return false;
        const bool legacy = version == "v1";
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
        } else {
            for (auto& db : m.trim) if (!read(db,-24,12)) return false;
            auto& h = m.init;
            if (!(stream >> h.bypass >> h.threshold_override) || !read(h.threshold,-48,48)
                || !read(h.ratio,1,100) || !read(h.release,10,5000) || !read(h.health_low,0,100)
                || !read(h.health_high,0,100) || !read(h.focus_low,0,100) || !read(h.focus_gain,-24,0)) return false;
        }
        if (!(stream >> std::ws).eof()) return false;
        *this = m;
        return true;
    }
};
inline constexpr Mix improved{};
inline constexpr Mix vanilla = [] {
    Mix m;
    m.dynamics = {{{-22,10,0,10,100}, {-24,10,0,10,100}, {-34,10,0,20,100},
                   {-22,10,0,20,100}, {-3,50,2,10,30}}};
    m.low.fill(15);
    m.eq.fill(false);
    return m;
}();
}
