// SPDX-License-Identifier: MIT
#include "alteria.hpp"
#include <windows.h>
#include <shlobj.h>
#include "../http.hpp"
#include <filesystem>
#include <fstream>
#include <mutex>

namespace wuwa::alteria {
namespace {
namespace fs = std::filesystem;
std::mutex guard;
Snapshot state;
bool check = false;
Source requested;

fs::path Cache() {
    PWSTR folder = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &folder))) return {};
    fs::path root(folder);
    CoTaskMemFree(folder);
    return root / L"RatsEnhancer" / L"WuWa" / L"WuWa-Configs.cache";
}

std::shared_ptr<Library> Load(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    std::string sha(40, '\0');
    if (!input.read(sha.data(), 40) || !Revision(sha)) return {};
    Files files;
    for (auto& file : files) {
        uint32_t size = 0;
        if (!input.read(reinterpret_cast<char*>(&size), sizeof(size)) || !size || size > limit) return {};
        file.resize(size);
        if (!input.read(file.data(), size)) return {};
    }
    auto data = std::make_shared<Library>();
    if (input.peek() != EOF || !Parse(files, *data)) return {};
    data->revision = sha;
    return data;
}

bool Save(const fs::path& path, const std::string& sha, const Files& files) {
    if (path.empty()) return false;
    std::error_code error;
    fs::create_directories(path.parent_path(), error);
    if (error) return false;
    auto temp = path;
    temp += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(sha.data(), 40);
    for (const auto& file : files) {
        auto size = static_cast<uint32_t>(file.size());
        out.write(reinterpret_cast<const char*>(&size), sizeof(size));
        out.write(file.data(), size);
    }
    out.close();
    if (out && MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    fs::remove(temp, error);
    return false;
}

}

const char* detail::Publish(Snapshot& next, const Files& files, const fs::path& path) {
    auto data = std::make_shared<Library>();
    Files filtered;
    if (!Revision(next.latest) || !Parse(files, *data, &filtered)) return "Unsupported preset format. Update skipped.";
    data->revision = next.latest;
    auto pending = Save(path, next.latest, filtered) ? nullptr : std::make_shared<Files>(std::move(filtered));
    const bool replacing=bool(next.library);
    next.library = std::move(data);
    next.pending_cache = std::move(pending);
    return replacing ? "Preset library updated." : "Preset library downloaded.";
}

const char* detail::Update(Snapshot& next, bool online, const fs::path& path, const Source& applied) {
    next.latest.clear();
    // Retry a failed write even if the next check is offline or returns the same commit.
    if (next.pending_cache && next.library && Save(path, next.library->revision, *next.pending_cache))
        next.pending_cache.reset();
    if (!next.library && !path.empty()) next.library = Load(path);
    if (!online) return next.library ? nullptr : "Bundled presets";
    http::Handle session(WinHttpOpen(L"RatsEnhancer", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0), WinHttpCloseHandle);
    const auto deadline = GetTickCount64() + 30000;
    std::string sha;
    if (!session || !WinHttpSetTimeouts(session.get(), 3000, 3000, 3000, 5000)
        || !http::Get(session.get(), L"api.github.com", L"/repos/AlteriaX/WuWa-Configs/commits/main", sha, limit, deadline,
                L"Accept: application/vnd.github.sha\r\n") || !Revision(Trim(sha)))
        return "GitHub check failed. Latest version unknown.";
    next.latest = Trim(sha);
    const auto download=[&](const std::string& revision, size_t tier, std::string* text) {
        auto file=L"/AlteriaX/WuWa-Configs/"+std::wstring(revision.begin(),revision.end())+
            L"/Config%20"+std::to_wstring(tier+1)+L"/Engine.ini";
        return http::Get(session.get(),L"raw.githubusercontent.com",file,*text,limit,deadline);
    };
    next.previous.reset();
    if (next.library && next.library->revision==applied.revision) next.previous=next.library;
    const char* status="Preset library already up to date.";
    if (!next.library || next.library->revision!=next.latest) {
        Files files;
        for (size_t i=0; i<files.size(); ++i)
            if (!download(next.latest,i,&files[i])) return "Download incomplete. Retry to update.";
        status=Publish(next,files,path);
    }
    // A previous launch may already have cached the new library. Retrieve only
    // the applied tier at its exact revision, never infer deletions from names.
    if (next.library && next.library->revision==next.latest && !next.previous &&
        Revision(applied.revision) && applied.revision!=next.latest && applied.tier>=0 && applied.tier<5) {
        auto old=std::make_shared<Library>();
        old->revision=applied.revision;
        std::string text;
        if (!download(old->revision,applied.tier,&text) || !ParseTier(text,&old->configs[applied.tier]))
            return "Could not verify the previous preset. CVars unchanged.";
        next.previous=std::move(old);
    }
    return status;
}

namespace {
DWORD WINAPI Worker(void* module) {
    {
        Snapshot next;
        bool online;
        Source applied;
        {
            std::lock_guard lock(guard);
            next.library = state.library;
            next.pending_cache = state.pending_cache;
            online = check;
            applied=requested;
        }
        try { next.status = detail::Update(next, online, Cache(), applied); }
        catch (...) { next.latest.clear(); next.status = "Could not refresh presets."; }
        std::lock_guard lock(guard);
        state = std::move(next);
    }
    FreeLibraryAndExitThread(static_cast<HMODULE>(module), 0);
}
}

Snapshot Read() {
    std::lock_guard lock(guard);
    return state;
}
void Refresh(bool online, const Source& applied) {
    std::lock_guard lock(guard);
    if (state.busy) return;
    HMODULE module = nullptr;
    check = online;
    requested=applied;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&Worker), &module)) {
        if (auto thread = CreateThread(nullptr, 0, Worker, module, 0, nullptr)) {
            CloseHandle(thread);
            state.busy = true;
            return;
        }
        FreeLibrary(module);
    }
    state.latest.clear();
    state.status = "Could not start preset check.";
}
}
