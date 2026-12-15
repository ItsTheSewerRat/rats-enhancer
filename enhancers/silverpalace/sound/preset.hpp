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

    bool Apply(bool on, auto submit) {
        return buses.Assign(on, [&](size_t i, bool enable) {
            return submit(slots[i], enable ? slots[i].replacement : slots[i].original);
        });
    }
};
}
