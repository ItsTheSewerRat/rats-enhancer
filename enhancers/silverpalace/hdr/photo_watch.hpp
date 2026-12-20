// SPDX-License-Identifier: MIT
#pragma once
#include <windows.h>
#include <array>
#include <filesystem>
#include <string_view>

namespace silverpalace::photos {
inline bool LocalCloudFile(DWORD attributes, DWORD tag) {
    constexpr DWORD unavailable = FILE_ATTRIBUTE_OFFLINE | FILE_ATTRIBUTE_RECALL_ON_OPEN |
                                  FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS | FILE_ATTRIBUTE_DIRECTORY;
    return !(attributes & unavailable) && (tag & ~0xF000u) == IO_REPARSE_TAG_CLOUD;
}

// Changes only. Never enumerate or convert a player's existing album.
class Watch {
    HANDLE directory = INVALID_HANDLE_VALUE;
    OVERLAPPED io{};
    alignas(DWORD) std::array<unsigned char, 8192> records{};
    std::filesystem::path folder;
    bool album = false;
    bool recursive = false;
    bool pending = false;

    bool Listen() {
        // On a first launch the screenshot folder may not exist yet.
        const DWORD flags = FILE_NOTIFY_CHANGE_FILE_NAME;
        pending = ReadDirectoryChangesW(directory, records.data(), DWORD(records.size()), recursive, flags,
                                       nullptr, &io, nullptr) != FALSE;
        return pending;
    }

public:
    Watch() = default;
    Watch(const Watch&) = delete;
    Watch& operator=(const Watch&) = delete;
    ~Watch() { Close(); }
    bool Active() const { return pending; }
    void Close() {
        if (directory == INVALID_HANDLE_VALUE) return;
        if (pending) {
            CancelIoEx(directory, &io);
            DWORD ignored{};
            GetOverlappedResult(directory, &io, &ignored, TRUE);
        }
        CloseHandle(directory);
        CloseHandle(io.hEvent);
        io = {};
        directory = INVALID_HANDLE_VALUE;
        pending = false;
    }

    bool Start(const std::filesystem::path& saved) {
        Close();
        album = false;
        folder = saved / L"Screenshots" / L"WindowsClient";
        std::error_code ec;
        recursive = !std::filesystem::is_directory(folder, ec);
        return Open(recursive ? saved : folder);
    }

    bool StartAlbum(const std::filesystem::path& path) {
        Close();
        album = true;
        recursive = false;
        folder = path;
        std::error_code ec;
        std::filesystem::create_directories(folder, ec);
        return !ec && Open(folder);
    }

    // The game uses UTC Photo_YYYYMMDD_HHMMSS.png names. Ignore the
    // companion files, temporary files and our own replacement notification.
    static bool AlbumName(std::wstring_view name) {
        if (name.size() != 25 || !name.starts_with(L"Photo_") || name[14] != L'_' || !name.ends_with(L".png")) return false;
        return name.find_first_not_of(L"0123456789", 6) == 14 && name.find_first_not_of(L"0123456789", 15) == 21;
    }

private:
    bool Open(const std::filesystem::path& path) {
        directory = CreateFileW(path.c_str(), FILE_LIST_DIRECTORY,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
            FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED, nullptr);
        if (directory == INVALID_HANDLE_VALUE) return false;
        io.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (io.hEvent && Listen()) return true;
        Close();
        return false;
    }

public:
    template<class Receive>
    void Poll(Receive receive) {
        if (!pending || WaitForSingleObject(io.hEvent, 0) != WAIT_OBJECT_0) return;
        DWORD bytes{};
        pending = false;
        if (!GetOverlappedResult(directory, &io, &bytes, FALSE)) { Close(); return; }
        for (DWORD pos = 0; pos < bytes;) {
            const auto& change = *reinterpret_cast<const FILE_NOTIFY_INFORMATION*>(records.data() + pos);
            if (change.Action == FILE_ACTION_ADDED || change.Action == FILE_ACTION_RENAMED_NEW_NAME) {
                std::wstring_view file(change.FileName, change.FileNameLength / sizeof(wchar_t));
                constexpr std::wstring_view prefix = L"Screenshots\\WindowsClient\\";
                if (album) {
                    if (AlbumName(file)) receive(folder / file);
                } else if (!recursive || file.starts_with(prefix)) {
                    if (recursive) file.remove_prefix(prefix.size());
                    constexpr std::wstring_view base = L"HighresScreenshot";
                    if (file.starts_with(base) && file.ends_with(L".exr") && file.size() > base.size()+4 &&
                        file.find_first_not_of(L"0123456789", base.size()) == file.size()-4)
                        receive(folder / file);
                }
            }
            if (!change.NextEntryOffset) break;
            pos += change.NextEntryOffset;
        }
        if (!Listen()) Close();
    }
};
}
