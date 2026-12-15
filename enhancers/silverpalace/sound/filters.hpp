// SPDX-License-Identifier: MIT
#pragma once
#include "mix.hpp"

namespace silverpalace::sound::combat_bank {
inline constexpr uint32_t bank = ShortId("rats_sp_combat");
// Attack, secondary action, two gunfire layers and two impact mixers, draw, charge, ejection and special shot.
inline constexpr std::array mixers{952822212u, 662633870u, 323343167u, 675021192u, 134559137u, 666244544u,
                                   37611359u,896906614u,137887355u,445314378u};
// Two disjoint sets of IDs let a replacement load before the old bank is retired.
constexpr uint32_t Id(uint32_t id, unsigned page) { return id ^ (page ? 0x40000000u : 0u); }
constexpr uint32_t FilterEvent(size_t i, bool reset, unsigned page = 0) {
    return Id(1349113723u + 2 * static_cast<uint32_t>(i) + reset, page);
}
constexpr auto Build(const Mix& m, unsigned page) {
    return UserBank<5 * (5 + limiter_size) + 7*80 + 8*32 + mixers.size() * 4 * 47>(
        Id(bank,page), 20 + mixers.size() * 8, [&](auto& bytes, size_t& pos, const auto& word) {
        constexpr std::array effects{attack, gunfire, secondary, impact, master};
        for (size_t i : {0,1,3,2,4}) {
            const auto& v = m.dynamics[i];
            PeakLimiter(bytes, pos, word, Id(effects[i],page), v.lookahead/1000.f, v.release/1000.f,
                        v.threshold, v.ratio, v.output);
        }
        for (size_t group = 0; group < m.bands.size(); ++group) {
            bytes[pos++] = 16; word(75);
            word(Id(group ? eq_base+static_cast<uint32_t>(group) : presence,page));
            word(0x00690003); word(56);
            for (size_t i = 0; i < 3; ++i) {
                const auto& band = m.bands[group][i];
                word((group == 0 || group == 3) && i == 2 ? 5 : 6);
                word(std::bit_cast<uint32_t>(band.db));
                word(std::bit_cast<uint32_t>(band.hz));
                word(std::bit_cast<uint32_t>(band.q));
                bytes[pos++] = 1;
            }
            pos += 12;
        }
        for (size_t i = 0; i <= m.trim.size(); ++i) {
            bytes[pos++] = 16; word(27); word(Id(i ? trim+static_cast<uint32_t>(i-1) : gain,page));
            word(0x008b0003); word(8);
            word(std::bit_cast<uint32_t>(i ? m.trim[i-1] : m.gain)); pos += 11;
        }

        // Wwise v154 global Set/Reset LPF and HPF. A reset returns control to the game.
        for (size_t i = 0; i < 2 * mixers.size(); ++i) {
            const bool high = i >= mixers.size();
            const auto channel = i % mixers.size();
            for (bool reset : {false,true}) {
                const auto action = Id(368288699u + 2 * static_cast<uint32_t>(i) + reset,page);
                bytes[pos++] = 3; word(28); word(action);
                bytes[pos++] = 2; bytes[pos++] = high ? (reset ? 0x30 : 0x20) : (reset ? 0x0f : 0x0e);
                word(mixers[channel]);
                pos += 3;
                bytes[pos++] = 4;
                bytes[pos++] = reset ? 0 : 1;
                word(std::bit_cast<uint32_t>(reset ? 0.f : static_cast<float>((high ? m.high : m.low)[channel])));
                pos += 9;
                bytes[pos++] = 4; word(9); word(FilterEvent(i,reset,page));
                bytes[pos++] = 1; word(action);
            }
        }
    });
}
}
