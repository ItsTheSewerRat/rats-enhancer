// SPDX-License-Identifier: MIT
#pragma once
#include <array>
#include <charconv>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace wuwa::alteria {
constexpr size_t limit = 32768;
using Files = std::array<std::string, 5>;
struct Value {
    std::string name;
    double number;
    bool decimal;
};
struct NameLess {
    bool operator()(const std::string& a, const std::string& b) const { return _stricmp(a.c_str(), b.c_str()) < 0; }
};
struct Library {
    std::string revision;
    std::array<std::vector<Value>,5> configs;
};

inline bool Revision(std::string_view sha) {
    return sha.size()==40 && sha.find_first_not_of("0123456789abcdef")==sha.npos;
}
inline std::string_view Trim(std::string_view text) {
    const auto start=text.find_first_not_of(" \t\r\n");
    return start==text.npos ? std::string_view{} : text.substr(start,text.find_last_not_of(" \t\r\n")-start+1);
}
inline bool Excluded(const std::string& name) {
    return !_stricmp(name.c_str(),"r.VRS.Enable") || !_stricmp(name.c_str(),"r.RayTracing.LoadConfig")
        || !_stricmp(name.c_str(),"r.RayTracing") || !_stricmp(name.c_str(),"r.Streamline.DLSSG.Load")
        || !_stricmp(name.c_str(),"r.XeFG.Load") || !_stricmp(name.c_str(),"r.FidelityFX.FI.Load");
}
// Import only the live numeric settings. Engine.ini also contains paths,
// launch-time renderer switches and logging directives.
inline bool Parse(const Files& files, Library& dest) {
    Library next;
    for (size_t i=0; i<files.size(); ++i) {
        std::string_view text=files[i];
        if (text.empty() || text.size()>limit || text.find('\0')!=text.npos) return false;
        if (text.starts_with("\xef\xbb\xbf")) text.remove_prefix(3);
        auto& rows=next.configs[i];
        std::set<std::string,NameLess> seen;
        bool system=false,renderer=false,found=false;
        while (!text.empty()) {
            auto line=text.substr(0,text.find('\n'));
            text.remove_prefix(line.size()+(line.size()<text.size()));
            line=Trim(line.substr(0,line.find_first_of(";#")));
            if (line.empty()) continue;
            if (line.front()=='[') {
                if (line.back()!=']') return false;
                system=line=="[SystemSettings]";
                renderer=line=="[/Script/Engine.RendererSettings]";
                if (system && found) return false;
                found|=system;
                continue;
            }
            if (!system && !renderer) continue;
            const size_t split=line.find('=');
            if (split==line.npos) return false;
            const auto key=Trim(line.substr(0,split));
            if (renderer && key!="r.MaxAnisotropy") continue;
            if (key.size()<3 || key.size()>96 || key.back()=='.' ||
                !(key.starts_with("r.") || key.starts_with("wp.Runtime.") || key.starts_with("foliage.") ||
                  key.starts_with("a.URO.")) ||
                key.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._")!=key.npos) return false;
            std::string name(key);
            if (Excluded(name)) continue;
            if (!seen.insert(name).second || rows.size()>=256) return false;
            auto literal=Trim(line.substr(split+1));
            if (literal=="true" || literal=="True") literal="1";
            if (literal=="false" || literal=="False") literal="0";
            if (literal.empty() || literal.size()>32) return false;
            double number=0;
            const char* end=literal.data()+literal.size();
            const auto result=std::from_chars(literal.data(),end,number);
            if (result.ec!=std::errc{} || result.ptr!=end || !std::isfinite(number) || std::abs(number)>1000000) return false;
            rows.push_back({std::move(name),number,literal.find_first_of(".eE")!=literal.npos});
        }
        // An empty or truncated download must never replace a complete library.
        if (!found || rows.size()<10 || !seen.contains("r.MaxAnisotropy")) return false;
    }
    dest=std::move(next);
    return true;
}

struct Source {
    int tier=0;
    std::string revision;
    std::string Key() const {
        auto key="alteria."+std::to_string(tier);
        return revision.empty()?key:key+"."+revision;
    }
    bool Load(std::string_view key) {
        if (!key.starts_with("alteria.")) return false;
        key.remove_prefix(8);
        if (key.empty() || key[0]<'0' || key[0]>'4') return false;
        const int index=key[0]-'0';
        if (key.size()==1) { *this={index,{}}; return true; }
        if (key[1]!='.') return false;
        key.remove_prefix(2);
        // Earlier development builds stored a streaming flag before the revision.
        if (key.starts_with("0.") || key.starts_with("1.")) key.remove_prefix(2);
        if (key!="bundled" && !Revision(key)) return false;
        *this={index,key=="bundled"?std::string{}:std::string(key)};
        return true;
    }
};
struct Snapshot {
    std::shared_ptr<const Library> library;
    std::shared_ptr<const Files> pending_cache;
    std::string latest;
    const char* status="Bundled presets";
    bool busy=false;
};
namespace detail {
const char* Publish(Snapshot& next, Files files, const std::filesystem::path& path);
const char* Update(Snapshot& next, bool online, const std::filesystem::path& path);
}
Snapshot Read();
void Refresh(bool online);
} // namespace wuwa::alteria
