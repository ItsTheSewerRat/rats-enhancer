// SPDX-License-Identifier: MIT
#pragma once
#include "mix.hpp"
#include <cstring>
#include <span>
#include <vector>

namespace silverpalace::sound {
// Settings authored directly in the project Init bank. Change only a private
// copy of a matching bank. Never unload the game's bus hierarchy during play.
struct InitBank {
    using Bytes = std::span<const uint8_t>;
    static uint32_t Word(Bytes b, size_t pos) {
        uint32_t value;
        std::memcpy(&value,b.data()+pos,4);
        return value;
    }
    static bool Matches(Bytes b) {
        return b.size() >= 32 && b.size() <= 16*1024*1024 && Word(b,0)==0x44484b42
            && Word(b,8)==154 && Word(b,12)==ShortId("init") && Word(b,24)==16261;
    }
    static bool Prepare(Bytes input, const BankSettings& cfg, std::vector<uint8_t>* output) {
        if (!Matches(input) || cfg == BankSettings{}) return false;
        size_t hirc = 0;
        for (size_t pos = 0; pos < input.size();) {
            if (input.size()-pos < 8) return false;
            const size_t n = Word(input,pos+4);
            if (n > input.size()-pos-8 || Word(input,pos)==0x41544144) return false;
            if (Word(input,pos)==0x43524948) {
                if (hirc || n < 4) return false;
                hirc = pos;
            }
            pos += n + 8;
        }
        if (!hirc) return false;
        const size_t end = hirc+8+Word(input,hirc+4);
        size_t pos = hirc+12, hdr = 0;
        const auto count = Word(input,hirc+8);
        std::vector<uint8_t> data(input.begin(),input.end());
        const auto put = [&](size_t p, auto value) {
            static_assert(sizeof(value)==4);
            std::memcpy(data.data()+p,&value,4);
        };
        const bool health = cfg.health_low != 50 || cfg.health_high != 20;
        const bool focus = cfg.focus_low != 25 || cfg.focus_gain != -3;
        const bool dynamics = cfg.threshold_override || cfg.bypass || cfg.ratio != 2 || cfg.release != 80;
        unsigned health_buses = 0, focus_buses = 0;
        for (uint32_t i = 0; i < count; ++i) {
            if (end-pos < 9) return false;
            const auto obj = pos;
            const size_t size = Word(input,pos+1);
            if (size < 4 || size > end-pos-5) return false;
            pos += size+5;
            if (input[obj] != 8) continue;
            const auto id = Word(input,obj+5);
            if (id == 430599249u && dynamics) {
                // v154 bus with authored ratio, release and center percentage.
                if (hdr || size != 56 || Word(input,obj+9)!=3803692087u || Word(input,obj+13)!=0x291d1c03
                    || Word(input,obj+17)!=std::bit_cast<uint32_t>(2.f)
                    || Word(input,obj+21)!=std::bit_cast<uint32_t>(.08f)
                    || input[obj+29]!=1 || input[obj+30]!=0x15 || input[obj+42]!=1) return false;
                hdr = obj;
                if (cfg.bypass) data[obj+42] &= 0xfe;
                else {
                    put(obj+17,cfg.ratio);
                    put(obj+21,cfg.release/1000.f);
                }
            }
            if (id != 4140304029u && id != 579367693u) continue;
            // Group, sync type, single state, two typed properties and exact
            // original values. Preserve all state IDs, transitions and routing.
            for (size_t j = obj+9; j+24 <= pos; ++j) {
                if (input[j+4] || input[j+5]!=1 || Word(input,j+10)!=0x00020002) continue;
                if (health && Word(input,j)==406566313 && Word(input,j+6)==1222994697
                    && input[j+14]==3 && !input[j+15] && Word(input,j+16)==std::bit_cast<uint32_t>(50.f)
                    && Word(input,j+20)==std::bit_cast<uint32_t>(20.f)) {
                    const unsigned bit = id==4140304029u ? 1 : 2;
                    if (health_buses & bit) return false;
                    health_buses |= bit;
                    put(j+16,static_cast<float>(cfg.health_low));
                    put(j+20,static_cast<float>(cfg.health_high));
                }
                if (focus && id==4140304029u && Word(input,j)==3199964486u && Word(input,j+6)==1186963829
                    && input[j+14]==5 && !input[j+15] && Word(input,j+16)==std::bit_cast<uint32_t>(25.f)
                    && Word(input,j+20)==std::bit_cast<uint32_t>(-3.f)) {
                    if (++focus_buses != 1) return false;
                    put(j+16,static_cast<float>(cfg.focus_low));
                    put(j+20,cfg.focus_gain);
                }
            }
        }
        if (pos != end || (dynamics && !hdr) || (health && health_buses!=3) || (focus && !focus_buses)) return false;
        if (cfg.threshold_override && !cfg.bypass) {
            // The stock threshold is implicit. Insert its ID and float in
            // matching order and account for both enlarged containers.
            data.insert(data.begin()+hdr+14,0x1b);
            data.insert(data.begin()+hdr+18,4,0);
            data[hdr+13] = 4;
            put(hdr+18,cfg.threshold);
            put(hdr+1,Word(input,hdr+1)+5u);
            put(hirc+4,Word(input,hirc+4)+5u);
        }
        *output = std::move(data);
        return true;
    }
};
}
