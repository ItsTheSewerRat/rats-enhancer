// SPDX-License-Identifier: MIT
#pragma once
#include "mix.hpp"

namespace silverpalace::sound::combat_bank {
inline constexpr uint32_t bank = ShortId("rats_sp_combat");
// Only EQ and dynamics. The game's Actor-Mixers retain their own LPF and HPF.
alignas(16) inline constexpr auto data = UserBank<5 * (5 + limiter_size) + 80>(
    bank, 6, [](auto& bytes, size_t& pos, const auto& word) {
        PeakLimiter(bytes, pos, word, attack, 0.01f, 0.1f, -10.f, 3.f, 3.f);
        PeakLimiter(bytes, pos, word, gunfire, 0.01f, 0.1f, -8.f, 3.f, 3.f);
        PeakLimiter(bytes, pos, word, impact, 0.02f, 0.1f, -16.f, 3.f, 0.f);
        PeakLimiter(bytes, pos, word, secondary, 0.02f, 0.1f, -16.f, 3.f, 0.f);

        PeakLimiter(bytes, pos, word, master, 0.01f, 0.03f, -1.f, 50.f, 0.f);

        // A single three-band Parametric EQ ShareSet ahead of the combat limiters.
        bytes[pos++] = 16; word(75); word(presence);
        word(0x00690003); word(56);
        const auto band = [&](uint32_t type, float db, float hz, float q) {
            word(type);
            word(std::bit_cast<uint32_t>(db));
            word(std::bit_cast<uint32_t>(hz));
            word(std::bit_cast<uint32_t>(q));
            bytes[pos++] = 1;
        };
        band(6, -1.5f, 400.f, 0.82f); // Low-mid bell
        band(6, 2.f, 3500.f, 0.85f); // Presence bell
        band(5, 2.5f, 8000.f, 1.f); // High shelf
        pos += 12; // Unity output, no LFE processing or automation.
    });
}
