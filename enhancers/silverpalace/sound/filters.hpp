// SPDX-License-Identifier: MIT
#pragma once
#include "mix.hpp"

namespace silverpalace::sound::combat_bank {
inline constexpr uint32_t bank = ShortId("rats_sp_combat");
// Attack, secondary action, two gunfire layers and two impact mixers.
inline constexpr std::array mixers{952822212u, 662633870u, 323343167u, 675021192u, 134559137u, 666244544u};
constexpr uint32_t FilterEvent(size_t i, bool reset) {
    return 1349113723u + 2 * static_cast<uint32_t>(i) + reset;
}

alignas(16) inline constexpr auto data = UserBank<5 * (5 + limiter_size) + 80 + mixers.size() * 2 * 47>(
    bank, 6 + mixers.size() * 4, [](auto& bytes, size_t& pos, const auto& word) {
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

        // Wwise v154 global SetLPF(0) / ResetLPF action and event pairs.
        // Reset releases our override so state and distance filters still apply.
        for (size_t i = 0; i < mixers.size(); ++i) {
            for (bool reset : {false, true}) {
                const auto action = 368288699u + 2 * static_cast<uint32_t>(i) + reset;
                bytes[pos++] = 3; word(28); word(action);
                bytes[pos++] = 2; bytes[pos++] = reset ? 0x0f : 0x0e;
                word(mixers[i]);
                pos += 3; // Actor-Mixer, no optional properties.
                bytes[pos++] = 4; // Linear
                bytes[pos++] = reset ? 0 : 1; // Reset or absolute value
                pos += 13; // Value and random range zero, no exceptions.
                bytes[pos++] = 4; word(9); word(FilterEvent(i, reset));
                bytes[pos++] = 1; word(action);
            }
        }
    });
}
