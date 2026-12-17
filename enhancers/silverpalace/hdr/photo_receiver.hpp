// SPDX-License-Identifier: MIT
#pragma once
#include "../engine.hpp"
#include "../ui/capture.hpp"
#include "photos.hpp"
#include <hde64.h>

namespace silverpalace::photos {
// The two game systems share a viewport subscription. Match the live
// objects and the handle retained by the screenshot service, never a
// client-specific address or an arbitrary listener in a multicast list.
struct ScreenshotReceiver {
    struct Member {
        uintptr_t table{}, payload{};
        uint64_t handle{};
        int32_t index{}, serial{};
        uintptr_t method{};
    };
    struct List {
        ui_capture::Array entries{};
        int32_t threshold{}, locked{};
    };
    static_assert(sizeof(Member) == 40 && sizeof(List) == 24);
    uintptr_t list{}, photo_method{}, service_method{}, photo_table{}, service_table{};
    bool operator==(const ScreenshotReceiver&) const = default;

    template<class Read>
    static ScreenshotReceiver Match(uintptr_t address, const List& header, const ui_capture::PhotoScreen& screen, Read read) {
        if (header.entries.count != 2 || header.entries.capacity < 2 || header.entries.capacity > 32
            || !ui_capture::Pointer(header.entries.data) || header.locked || header.threshold != 2
            || !screen.service.serial || !screen.photo.serial || !screen.listener) return {};
        ui_capture::Array entries[2]{};
        if (!read(header.entries.data, entries, sizeof(entries))) return {};
        ScreenshotReceiver result{address};
        for (const auto& entry : entries) {
            Member member{};
            if (entry.count != 3 || !ui_capture::Pointer(entry.data) || !read(entry.data, &member, sizeof(member))
                || !member.handle || !member.method || !ui_capture::Pointer(member.table)) return {};
            if (member.index == screen.photo.index && member.serial == screen.photo.serial && member.handle != screen.listener) {
                result.photo_method = member.method;
                result.photo_table = member.table;
            } else if (member.index == screen.service.index && member.serial == screen.service.serial && member.handle == screen.listener) {
                result.service_method = member.method;
                result.service_table = member.table;
            } else return {};
        }
        if (!result.service_method || !result.photo_method) return {};
        return result;
    }

    // FOnScreenshotCaptured forwards int32 width, int32 height and a const
    // pixel-array reference. Check how the typed UE delegate preserves the
    // three arguments while resolving its weak UObject, then calls the member.
    struct Forwarder {
        unsigned saved{}, forwarded{};
        bool owner{}, member{};
        bool Valid() const { return saved == 7 && forwarded == 7 && owner && member; }
    };
    static Forwarder Inspect(const uint8_t* body, size_t size) {
        Forwarder result;
        for (size_t i = 0; i < size;) {
            hde64s op{};
            const auto length = hde64_disasm(body+i, &op);
            if (!length || length > size-i || op.flags & F_ERROR || op.opcode == 0xcc) break;
            i += length;
            const auto reg = op.modrm_reg + 8*op.rex_r, rm = op.modrm_rm + 8*op.rex_b;
            if (op.opcode == 0x83 && op.rex_w && op.modrm_mod == 3 && op.modrm_reg == 0
                && rm == 1 && op.imm.imm8 == offsetof(Member,index)) result.owner = true;
            if (op.modrm_mod == 1 && (op.modrm_rm != 4 || op.rex_b)) {
                if (op.disp.disp8 == offsetof(Member,index) && (op.opcode == 0x8d || op.opcode == 0x8b)) result.owner = true;
                if (op.disp.disp8 == offsetof(Member,method) && ((op.rex_w && op.opcode == 0x8b)
                    || (op.opcode == 0xff && (op.modrm_reg == 2 || op.modrm_reg == 4)))) result.member = true;
            }
            if (op.opcode != 0x89 && op.opcode != 0x8b) continue;
            const auto arg = [&](int r) -> unsigned {
                if (op.rex_w) return r == 9 ? 4 : 0;
                return r == 2 ? 1 : r == 8 ? 2 : 0;
            };
            const int src = op.opcode == 0x89 ? reg : op.modrm_mod == 3 ? rm : -1;
            const int dst = op.opcode == 0x8b ? reg : op.modrm_mod == 3 ? rm : -1;
            if (i <= 100) result.saved |= arg(src);
            if (result.owner) result.forwarded |= arg(dst);
        }
        return result;
    }

    static bool HasCaptureSignature(uintptr_t table) {
        if (!engine::bindings.data.Contains(table)) return false;
        for (unsigned i=0; i<17; ++i) {
            uintptr_t f{};
            if (!engine::Read(table + i*8, &f, 8) || !engine::bindings.code.Contains(f)) break;
            DWORD64 base{};
            const auto info = RtlLookupFunctionEntry(f, &base, nullptr);
            if (!info || base != engine::image || base + info->BeginAddress != f) continue;
            std::array<uint8_t,528> bytes{};
            const size_t size = std::min<size_t>(info->EndAddress-info->BeginAddress,bytes.size()-16);
            if (size < 24 || !engine::Read(f,bytes.data(),size)) continue;
            if (Inspect(bytes.data(),size).Valid()) return true;
        }
        return false;
    }

    static ScreenshotReceiver Find(const std::vector<ui_capture::Range>& ranges, const ui_capture::PhotoScreen& screen) {
        ScreenshotReceiver found{};
        std::vector<uint8_t> block(65536+sizeof(List));
        for (const auto& range : ranges) {
            if (range.size > 64*1024*1024) continue;
            for (size_t offset=0;offset+sizeof(List)<=range.size;offset+=65536) {
                const auto n = std::min(block.size(),range.size-offset);
                if (!engine::Read(range.address+offset,block.data(),n)) continue;
                for (size_t i=0;i+sizeof(List)<=n && i<65536;i+=8) {
                    if (ui_capture::At<int32_t>(block.data(),i+offsetof(ui_capture::Array,count)) != 2) continue;
                    const auto match = Match(range.address+offset+i,ui_capture::At<List>(block.data(),i),screen,engine::Read);
                    if (!match.list) continue;
                    if (found.list) return {};
                    found = match;
                }
            }
        }
        return found;
    }

    bool Current(const ui_capture::PhotoScreen& screen) const {
        List header{};
        return list && engine::Read(list,&header,sizeof(header)) && Match(list,header,screen,engine::Read) == *this;
    }
};
}
