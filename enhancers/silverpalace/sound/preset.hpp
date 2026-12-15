// SPDX-License-Identifier: MIT
#pragma once
#include "filters.hpp"

namespace silverpalace::sound {
struct AudioPreset {
    static constexpr char key[] = "Sound.ImprovedAudioMix";
    bool enabled = false;
    bool pending = false;
    Requests<slots.size()> buses;
    uint32_t bank_id = 0;
    std::bitset<combat_bank::mixers.size()> filtered;

    // These mixers arrive with streamed banks. Post once per loaded lifetime.
    bool UpdateFilters(const Engine& api, bool enable) {
        if (!api.post || !api.positioning) return !enable && filtered.none();
        bool accepted = true;
        for (size_t i = 0; i < filtered.size(); ++i) {
            if (!enable && !filtered[i]) continue;
            // Only the result is needed. AK_NotCompatible also means the object exists.
            alignas(16) unsigned char positioning[256]{};
            const int result = api.positioning(combat_bank::mixers[i], positioning);
            if (result == 15) { filtered.reset(i); continue; } // AK_IDNotFound
            if (filtered[i] == enable) continue;
            if (enable && result != Engine::success && result != 4) { accepted = false; continue; }
            if (api.post(combat_bank::FilterEvent(i, !enable), UINT64_MAX, 0, nullptr, nullptr, 0, nullptr, 0))
                filtered.set(i, enable);
            else accepted = false;
        }
        return accepted;
    }

    bool Apply(bool on, auto submit) {
        return buses.Assign(on, [&](size_t i, bool enable) {
            return submit(slots[i], enable ? slots[i].replacement : slots[i].original);
        });
    }
};
}
