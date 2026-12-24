// SPDX-License-Identifier: MIT
#include "alteria.hpp"
#include <windows.h>
#include <shlobj.h>
#include <winhttp.h>
#include <filesystem>
#include <fstream>
#include <mutex>

namespace silverpalace::alteria {
namespace {
namespace fs = std::filesystem;
using Handle = std::unique_ptr<void, decltype(&WinHttpCloseHandle)>;
std::mutex guard;
Snapshot state;
bool check = false;
std::string requested_revision;

fs::path Cache() {
    PWSTR folder = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &folder))) return {};
    fs::path root(folder);
    CoTaskMemFree(folder);
    return root / L"RatsEnhancer" / L"SilverPalace" / L"SP-Configs.cache";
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

bool Get(HINTERNET session, const wchar_t* host, const std::wstring& path, std::string& body,
         ULONGLONG deadline, const wchar_t* headers = nullptr) {
    Handle server(WinHttpConnect(session, host, INTERNET_DEFAULT_HTTPS_PORT, 0), WinHttpCloseHandle);
    if (!server || GetTickCount64() >= deadline) return false;
    Handle req(WinHttpOpenRequest(server.get(), L"GET", path.c_str(), nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE), WinHttpCloseHandle);
    DWORD disabled = WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_AUTHENTICATION;
    if (!req || !WinHttpSetOption(req.get(), WINHTTP_OPTION_DISABLE_FEATURE, &disabled, sizeof(disabled))
        || !WinHttpSendRequest(req.get(), headers, headers ? DWORD(-1) : 0, nullptr, 0, 0, 0)
        || !WinHttpReceiveResponse(req.get(), nullptr)) return false;
    DWORD status = 0, bytes = sizeof(status);
    if (!WinHttpQueryHeaders(req.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &bytes, nullptr)
        || status != 200) return false;
    DWORD length = 0;
    bytes = sizeof(length);
    const bool known = WinHttpQueryHeaders(req.get(), WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER,
                                           nullptr, &length, &bytes, nullptr) != 0;
    if (known && length > limit) return false;
    char buffer[8192];
    for (;;) {
        DWORD n = 0;
        if (GetTickCount64() >= deadline || !WinHttpReadData(req.get(), buffer, sizeof(buffer), &n) || body.size()+n > limit) return false;
        if (!n) return !body.empty() && (!known || body.size() == length);
        body.append(buffer, n);
    }
}

}

const char* detail::Publish(Snapshot& next, Files files, const fs::path& path) {
    next.checked = next.changed = false;
    auto data = std::make_shared<Library>();
    if (!Revision(next.latest) || !Parse(files, *data)) return "Preset validation failed. Kept the previous library.";
    data->revision = next.latest;
    auto pending = Save(path, next.latest, files) ? nullptr : std::make_shared<Files>(std::move(files));
    next.changed = !next.library || next.library->revision != next.latest;
    next.checked = true;
    next.library = std::move(data);
    next.pending_cache = std::move(pending);
    return next.changed ? "Library updated." : "Library already current.";
}

const char* detail::Update(Snapshot& next, bool online, const fs::path& path, std::string_view applied) {
    next.checked = next.changed = false;
    next.latest.clear();
    // Retry a failed write even if the next check is offline or returns the same commit.
    if (next.pending_cache && next.library && Save(path, next.library->revision, *next.pending_cache))
        next.pending_cache.reset();
    if (!next.library && !path.empty()) next.library = Load(path);
    if (!online) return next.library ? "Offline library" : "Download the presets to get started.";
    Handle session(WinHttpOpen(L"RatsEnhancer", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0), WinHttpCloseHandle);
    const auto deadline = GetTickCount64() + 50000;
    std::string sha;
    if (!session || !WinHttpSetTimeouts(session.get(), 3000, 3000, 3000, 5000)
        || !Get(session.get(), L"api.github.com", L"/repos/AlteriaX/SP-Configs/commits/main", sha, deadline,
                L"Accept: application/vnd.github.sha\r\n") || !Revision(Trim(sha)))
        return "GitHub check failed. Latest version unknown.";
    next.latest = Trim(sha);
    const auto download = [&](std::string_view revision, Files* files) {
        const auto root = L"/AlteriaX/SP-Configs/" + std::wstring(revision.begin(), revision.end()) + L"/";
        for (size_t i = 0; i < files->size(); ++i) {
            auto file = i ? L"Config%20" + std::to_wstring(i) + L"/Engine.ini" : L"Common/DeviceProfiles.ini";
            if (!Get(session.get(), L"raw.githubusercontent.com", root + file, (*files)[i], deadline)) return false;
        }
        return true;
    };
    // A previous check may have cached a newer library before the user answered
    // a conflict. Resolve the saved revision before replacing the only cache.
    if (!applied.empty() && applied != next.latest) {
        if (next.library && next.library->revision == applied) next.previous = next.library;
        if (!next.Baseline(applied)) {
            Files old;
            auto data = std::make_shared<Library>();
            if (!Revision(applied) || !download(applied, &old) || !Parse(old, *data))
                return "Could not verify the applied revision. No controls changed.";
            data->revision = applied;
            next.previous = std::move(data);
        }
    }
    if (next.library && next.library->revision == next.latest) {
        next.checked = true;
        return "Library already current.";
    }
    Files files;
    if (!download(next.latest, &files)) return "Download incomplete. Kept the previous library.";
    return Publish(next, std::move(files), path);
}

namespace {
DWORD WINAPI Worker(void* module) {
    {
        Snapshot next;
        bool online;
        std::string applied;
        {
            std::lock_guard lock(guard);
            applied = std::move(requested_revision);
            next.previous = state.previous;
            next.library = state.library;
            next.pending_cache = state.pending_cache;
            online = check;
        }
        try { next.status = detail::Update(next, online, Cache(), applied); }
        catch (...) { next.status = "Could not refresh presets."; }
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
bool Refresh(bool online, const std::string& applied) {
    std::lock_guard lock(guard);
    if (state.busy) return false;
    requested_revision = applied;
    HMODULE module = nullptr;
    check = online;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&Worker), &module)) {
        if (auto thread = CreateThread(nullptr, 0, Worker, module, 0, nullptr)) {
            CloseHandle(thread);
            state.busy = true;
            return true;
        }
        FreeLibrary(module);
    }
    state.status = "Could not start preset check.";
    state.checked = false;
    return false;
}
}
