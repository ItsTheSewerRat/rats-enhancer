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
struct UserBank {
    std::vector<uint8_t> bytes;
    uint32_t count = 0;
    void Word(uint32_t value) {
        for (int i = 0; i < 4; ++i) bytes.push_back(static_cast<uint8_t>(value >> (8*i)));
    }
    void Float(float value) { Word(std::bit_cast<uint32_t>(value)); }
    void Zero(size_t n) { bytes.resize(bytes.size()+n); }
    explicit UserBank(uint32_t id) {
        bytes.reserve(3072);
        Word(0x44484b42); Word(40); Word(154); Word(id); Word(ShortId("sfx")); Word(16);
        Word(16261); Word(0); Zero(16);
        Word(0x43524948); Zero(8);
    }
    void Object(uint8_t kind, uint32_t length, uint32_t id) {
        ++count;
        bytes.push_back(kind); Word(length); Word(id);
    }
    void Finish() {
        const auto size = static_cast<uint32_t>(bytes.size()-56);
        for (int i = 0; i < 4; ++i) {
            bytes[52+i] = static_cast<uint8_t>(size >> (8*i));
            bytes[56+i] = static_cast<uint8_t>(count >> (8*i));
        }
    }
};
}
