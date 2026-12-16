// SPDX-License-Identifier: MIT
#pragma once
#include "init_bank.hpp"
#include <windows.h>
#include <filesystem>
#include <fstream>

namespace silverpalace::sound {
// The project Init bank can precede ReShade. Cache only the bus and effect
// directory, never media. This is parser input, never submitted to Wwise.
struct RoutingCache {
    std::filesystem::path file;
    static constexpr size_t limit=16*1024*1024;
    explicit RoutingCache(const std::filesystem::path& game) {
        namespace fs=std::filesystem;
        wchar_t local[MAX_PATH]{};
        const auto n=GetEnvironmentVariableW(L"LOCALAPPDATA",local,MAX_PATH);
        if (!n || n>=MAX_PATH) return;
        std::map<fs::path,std::pair<uintmax_t,int64_t>> packages;
        for (auto folder:{game/L"Content/Paks",game/L"Saved/PersistentDownloadDir/Paks"}) {
            if (!fs::exists(folder)) continue;
            for (const auto& entry:fs::recursive_directory_iterator(folder)) {
                if (entry.path().extension()!=L".pak" || !entry.is_regular_file()) continue;
                packages[entry.path()]={entry.file_size(),entry.last_write_time().time_since_epoch().count()};
            }
        }
        if (packages.empty()) return;
        uint64_t stamp=14695981039346656037ull;
        for (const auto& [path,meta]:packages) {
            for (auto c:path.native()) stamp=(stamp^c)*1099511628211ull;
            stamp=(stamp^meta.first)*1099511628211ull;
            stamp=(stamp^meta.second)*1099511628211ull;
        }
        file=fs::path(local)/L"RatsEnhancer"/L"SilverPalace"/(L"routing-"+std::to_wstring(stamp)+L".bin");
    }
    static bool Valid(Bytes data) {
        if (data.size()<4 || data.size()>limit) return false;
        Reader r{data};
        const auto count=r.Word();
        bool root=false,child=false;
        for (Id i=0;i<count && r.ok;++i) {
            const auto type=r.Byte();
            const auto item=r.Take(r.Word());
            if (!r.ok || item.size()<8) return false;
            if (type==8 || type==18) {
                if (InitBank::Word(item,4)) child=true;
                else root=true;
            } else if (type!=16 && type!=17) return false;
        }
        return r.ok && r.data.empty() && root && child;
    }
    void Store(Bytes data) const {
        if (file.empty() || data.size()>limit) return;
        Reader r{data};
        const auto count=r.Word();
        UserBank directory(0);
        for (Id i=0;i<count && r.ok;++i) {
            const auto type=r.Byte();
            const auto item=r.Take(r.Word());
            if (!r.ok || item.size()<4) return;
            if (type!=8 && type!=18 && type!=16 && type!=17) continue;
            directory.Object(static_cast<uint8_t>(type),static_cast<Id>(item.size()),InitBank::Word(item,0));
            directory.bytes.insert(directory.bytes.end(),item.begin()+4,item.end());
        }
        directory.Finish();
        const auto contents=Hierarchy(directory.bytes);
        if (!r.ok || !r.data.empty() || !Valid(contents)) return;
        std::filesystem::create_directories(file.parent_path());
        auto tmp=file;
        tmp+=L"."+std::to_wstring(GetCurrentProcessId())+L".tmp";
        std::ofstream out(tmp,std::ios::binary|std::ios::trunc);
        if (!out) return;
        out.write(reinterpret_cast<const char*>(contents.data()),contents.size());
        out.close();
        if (!out || !MoveFileExW(tmp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING))
            std::filesystem::remove(tmp);
    }
    std::vector<uint8_t> Read() const {
        if (file.empty()) return {};
        std::ifstream in(file,std::ios::binary|std::ios::ate);
        if (!in || in.tellg()<4 || in.tellg()>static_cast<std::streamoff>(limit)) return {};
        std::vector<uint8_t> data(static_cast<size_t>(in.tellg()));
        in.seekg(0);
        if (!in.read(reinterpret_cast<char*>(data.data()),data.size()) || !Valid(data)) return {};
        return data;
    }
};
}
