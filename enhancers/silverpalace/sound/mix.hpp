// SPDX-License-Identifier: MIT
#pragma once
#include "banks.hpp"
#include <bitset>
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
inline constexpr uint32_t master = ShortId("rats_sp_master_limiter");
inline constexpr uint32_t presence = ShortId("rats_sp_presence_eq");
inline constexpr uint32_t attack = ShortId("rats_sp_attack_limiter");
inline constexpr uint32_t gunfire = ShortId("rats_sp_gunfire_limiter");
inline constexpr uint32_t impact = ShortId("rats_sp_impact_limiter");
inline constexpr uint32_t secondary = ShortId("rats_sp_secondary_limiter");
}

// Wwise Init.bnk, project 16261. Slot 2 is the upper EQ, slot 3 the peak limiter.
// The normal attack and shot buses use 10 ms lookahead, the others use 20 ms.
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
    EffectSlot{2522635885u, 3055875169u, combat_bank::presence, 2},
    EffectSlot{2569385675u, 3055875169u, combat_bank::presence, 2},
    EffectSlot{3803692087u, 1459522457u, combat_bank::master, 1}, // Leave slot 0 (+10 dB) untouched.
};

// Wwise acknowledges queued requests. Keep track of which ones to restore.
template<size_t Count> struct Requests {
    std::bitset<Count> requested;
    bool Assign(bool enable, auto submit) {
        const auto previous = requested;
        for (size_t i = 0; i < Count; ++i) {
            if (requested[i] == enable) continue;
            if (submit(i, enable)) requested.set(i, enable);
            else if (enable) {
                for (size_t j = 0; j < i; ++j)
                    if (!previous[j] && requested[j] && submit(j, false)) requested.reset(j);
                return false;
            }
        }
        // On disable try every entry, retaining failed restores for retry.
        return enable ? requested.all() : requested.none();
    }
};
}
