// SPDX-License-Identifier: MIT
#pragma once
#include <array>
#include <vector>
#include <bit>
#include <cstdint>
#include <string_view>

namespace silverpalace::sound {
constexpr uint32_t ShortId(std::string_view name) {
    uint32_t result = 2166136261u;
    for (unsigned char c : name) {
        if (c>='A' && c<='Z') c+='a'-'A';
        result = (result * 16777619u) ^ c;
    }
    return result;
}
static_assert(ShortId("sfx") == 393239870u);

// Wwise v154, project 16261. Generate user banks without embedding any game media.
template<size_t ObjectBytes>
constexpr auto UserBank(uint32_t id, uint32_t count, auto write_objects) {
    std::array<uint8_t, 60 + ObjectBytes> bytes{};
    size_t pos = 0;
    const auto word = [&](uint32_t value) {
        for (int i = 0; i < 4; ++i) bytes[pos++] = static_cast<uint8_t>(value >> (8 * i));
    };
    word(0x44484b42); word(40); // BKHD
    word(154); word(id); word(ShortId("sfx")); word(16);
    word(16261); word(0); pos += 16;
    word(0x43524948); word(4 + ObjectBytes); word(count); // HIRC
    write_objects(bytes, pos, word);
    if (pos != bytes.size()) throw "Unexpected Wwise bank size";
    return bytes;
}

inline constexpr uint32_t limiter_size = 41;
constexpr void PeakLimiter(auto& bytes, size_t& pos, const auto& word, uint32_t id, float lookahead, float release,
                           float threshold, float ratio, float output_db) {
    bytes[pos++] = 16; word(limiter_size); word(id); // FX ShareSet
    word(0x006e0003); word(22); // Wwise Peak Limiter
    word(std::bit_cast<uint32_t>(threshold));
    word(std::bit_cast<uint32_t>(ratio));
    word(std::bit_cast<uint32_t>(lookahead));
    word(std::bit_cast<uint32_t>(release));
    word(std::bit_cast<uint32_t>(output_db));
    bytes[pos++] = 1; // Process LFE
    bytes[pos++] = 1; // Link channels
    pos += 7; // No media, RTPCs, states or property overrides.
}
}
