// SPDX-License-Identifier: MIT
#pragma once
#include "filters.hpp"
#include "init_bank.hpp"

namespace silverpalace::sound {
struct AudioPreset {
    static constexpr char key[] = "Sound.ImprovedAudioMix";
    bool enabled = false;
    bool pending = false;
    Mix settings = improved;
    Mix loaded = vanilla;
    unsigned page = 0;
    std::array<uint32_t,2> banks{};
    std::array<uint32_t,slots.size()> assigned{};
    std::array<int,2*combat_bank::mixers.size()> applied_filters = [] {
        std::array<int,2*combat_bank::mixers.size()> values{};
        values.fill(-1);
        return values;
    }();
    bool HasBank() const { return banks[0] || banks[1]; }

    // Only override properties whose values differ from their authored defaults.
    // These actor-mixers may arrive later with streamed gameplay banks.
    bool UpdateFilters(const Engine& api, bool enable) {
        using namespace combat_bank;
        bool accepted = true;
        for (size_t i = 0; i < mixers.size(); ++i) {
            const int low = enable && loaded.low[i] != vanilla.low[i] ? loaded.low[i] : -1;
            const int high = enable && loaded.high[i] != vanilla.high[i] ? loaded.high[i] : -1;
            if (low < 0 && high < 0 && applied_filters[i] < 0 && applied_filters[i+mixers.size()] < 0) continue;
            if (!api.post || !api.positioning) return false;
            alignas(16) unsigned char positioning[256]{};
            const int result = api.positioning(mixers[i], positioning);
            if (result == 15) {
                applied_filters[i] = applied_filters[i+mixers.size()] = -1;
                continue;
            }
            if (result != Engine::success && result != 4) { accepted = false; continue; }
            for (const auto j : {i, i+mixers.size()}) {
                const int target = i == j ? low : high;
                if (applied_filters[j] == target) continue;
                if (api.post(FilterEvent(j,target < 0,page), UINT64_MAX, 0, nullptr, nullptr, 0, nullptr, 0))
                    applied_filters[j] = target;
                else accepted = false;
            }
        }
        return accepted;
    }

    bool Apply(bool on, auto submit) {
        const auto previous = assigned;
        bool ok = true;
        for (size_t i = 0; i < slots.size(); ++i) {
            const auto& slot = slots[i];
            bool custom = false;
            if (slot.replacement == combat_bank::presence) custom = loaded.eq[0];
            else if (slot.replacement - combat_bank::eq_base < loaded.eq.size())
                custom = loaded.eq[slot.replacement - combat_bank::eq_base];
            else if (slot.replacement - combat_bank::trim < loaded.trim.size()) {
                const size_t index = slot.replacement - combat_bank::trim;
                custom = loaded.trim[index] != trim_defaults[index];
            }
            else if (slot.replacement == combat_bank::gain) custom = loaded.gain != vanilla.gain;
            else {
                // Both impact buses use the same dynamics settings.
                const size_t channel = slot.replacement == combat_bank::master ? 4 : (std::min)(i,size_t{3});
                custom = loaded.dynamics[channel] != vanilla.dynamics[channel];
            }
            const uint32_t target = on && custom ? combat_bank::Id(slot.replacement,page) : 0;
            if (assigned[i] == target) continue;
            if (submit(slot, target ? target : slot.original)) assigned[i] = target;
            else if (on) {
                for (size_t j = 0; j < i; ++j)
                    if (assigned[j] != previous[j] && submit(slots[j], previous[j] ? previous[j] : slots[j].original))
                        assigned[j] = previous[j];
                return false;
            } else ok = false;
        }
        return ok;
    }
};
}
