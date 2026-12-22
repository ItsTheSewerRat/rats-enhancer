// SPDX-License-Identifier: MIT
#pragma once
#include "discovery.hpp"
#include "routing_cache.hpp"
#include <memory>
#include <charconv>
#include <cstring>
#include <stb_image.h>

extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace silverpalace::sound {
struct Bundle {
    static std::vector<uint8_t> Resource(unsigned id) {
        const auto module=reinterpret_cast<HMODULE>(&__ImageBase);
        const auto info=FindResourceW(module,MAKEINTRESOURCEW(id),MAKEINTRESOURCEW(10));
        if (!info) return {};
        const auto data=LoadResource(module,info);
        if (!data) return {};
        const auto* packed=static_cast<const char*>(LockResource(data));
        const auto size=SizeofResource(module,info);
        if (!packed || size<=4 || size>INT_MAX) return {};
        uint32_t bytes;
        std::memcpy(&bytes,packed,sizeof(bytes));
        if (!bytes || bytes>16*1024*1024) return {};
        std::vector<uint8_t> result(bytes);
        if (stbi_zlib_decode_buffer(reinterpret_cast<char*>(result.data()),int(bytes),
                                    packed+4,int(size)-4)!=int(bytes)) return {};
        return result;
    }
    static Bytes Routing() {
        static const auto data=Resource(301);
        return RoutingCache::Valid(data) ? Bytes(data) : Bytes{};
    }
    // Only a preview. Cached IDs never make an object eligible for playback edits.
    static const std::map<Id,Node>& Filters() {
        static const auto filters=[] {
            std::map<Id,Node> result;
            const auto data=Resource(303);
            if (data.empty()) return result;
            std::istringstream input(std::string(reinterpret_cast<const char*>(data.data()),data.size()));
            input.imbue(std::locale::classic());
            Id id,output;
            unsigned type;
            float low,high;
            while (input>>id>>output>>type>>low>>high) {
                if (!id || !output || type>13 || low<0 || high<0 || low>100 || high>100) continue;
                auto& node=result[id];
                node.type=static_cast<uint8_t>(type);
                node.output=output;
                node.initial={inherit,low,high};
            }
            return result;
        }();
        return filters;
    }
    static std::shared_ptr<const Names> Labels() {
        static const auto labels=[] {
            auto result=std::make_shared<Names>();
            const auto data=Resource(302);
            if (data.empty()) return result;
            std::string_view text(reinterpret_cast<const char*>(data.data()),data.size());
            result->reserve(std::count(text.begin(),text.end(),'\n'));
            while (!text.empty()) {
                auto name=text.substr(0,text.find('\n'));
                text.remove_prefix((std::min)(name.size()+1,text.size()));
                if (name.ends_with('\r')) name.remove_suffix(1);
                // #ID records are known play events with no exported spelling.
                // Keep them searchable by ID, and allow later discovery to fill them.
                if (name.starts_with('#')) {
                    Id id=0;
                    const auto end=name.data()+name.size();
                    const auto parsed=std::from_chars(name.data()+1,end,id);
                    if (parsed.ec==std::errc{} && parsed.ptr==end && id) result->try_emplace(id);
                } else if (Resolver::Valid(name)) result->try_emplace(ShortId(name),name);
            }
            return result;
        }();
        return labels;
    }
};
}
