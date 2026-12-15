// SPDX-License-Identifier: MIT
#include <rats/updates.hpp>
#include <windows.h>
#include <winhttp.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Json.h>
#include <array>
#include <atomic>
#include <charconv>
#include <memory>

namespace rats::updates {
namespace {
using Version = std::array<unsigned, 3>;
bool Parse(std::string_view text, Version& version) {
    for (unsigned i = 0; i < 3; ++i) {
        const auto end = text.data() + text.size();
        const auto result = std::from_chars(text.data(), end, version[i]);
        if (result.ec != std::errc{} || version[i] > 65535 ||
            (text.front() == '0' && result.ptr != text.data() + 1)) return false;
        if (i == 2) return result.ptr == end;
        if (result.ptr == end || *result.ptr != '.') return false;
        text.remove_prefix(result.ptr + 1 - text.data());
    }
    return false;
}
}

std::string ReleaseUrl(const char* game, const char* version, bool download) {
    std::string url = "https://github.com/ItsTheSewerRat/rats-enhancer/releases/";
    url += download ? "download/" : "tag/";
    url += std::string(game) + "-v" + version;
    if (download) url += std::string("/") + game + "-enhancer.addon64";
    return url;
}

// The repository's "latest" release can belong to any game. Compare numeric
// versions across pages and require the same asset name as scripts/publish.py.
unsigned detail::Select(std::string_view json, const char* game, std::string& latest) {
    using namespace winrt::Windows::Data::Json;
    Version best{};
    if (!Parse(latest, best)) return 0;
    JsonArray releases{nullptr};
    // Keep the factory local. A cached WinRT factory can outlive its apartment.
    const auto parser = winrt::get_activation_factory<IJsonArrayStatics>(winrt::name_of<JsonArray>());
    if (!parser.TryParse(winrt::to_hstring(json), releases)) return 0;
    const auto prefix = std::string(game) + "-v";
    const auto filename = winrt::to_hstring(std::string(game) + "-enhancer.addon64");
    for (auto item : releases) {
        if (item.ValueType() != JsonValueType::Object) continue;
        auto release = item.GetObject();
        if (release.GetNamedBoolean(L"draft", true) || release.GetNamedBoolean(L"prerelease", true)) continue;
        const auto tag = winrt::to_string(release.GetNamedString(L"tag_name", L""));
        if (tag.compare(0, prefix.size(), prefix)) continue;
        Version candidate{};
        const auto number = tag.substr(prefix.size());
        if (!Parse(number, candidate) || candidate <= best) continue;
        const auto assets = release.GetNamedArray(L"assets", nullptr);
        if (!assets) continue;
        for (auto asset : assets) {
            if (asset.ValueType() != JsonValueType::Object) continue;
            const auto file = asset.GetObject();
            if (file.GetNamedString(L"name", L"") != filename || file.GetNamedString(L"state", L"") != L"uploaded") continue;
            best = candidate;
            latest = number;
            break;
        }
    }
    return releases.Size();
}

namespace {
using Handle = std::unique_ptr<void, decltype(&WinHttpCloseHandle)>;
const char* slug;
const char* current;
char available[sizeof("65535.65535.65535")]{};
std::atomic<bool> ready{false};

void Check() {
    Handle session(WinHttpOpen(L"RatsEnhancer", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0), WinHttpCloseHandle);
    if (!session || !WinHttpSetTimeouts(session.get(), 3000, 3000, 3000, 5000)) return;
    Handle host(WinHttpConnect(session.get(), L"api.github.com", INTERNET_DEFAULT_HTTPS_PORT, 0), WinHttpCloseHandle);
    if (!host) return;
    std::string latest = current;
    const auto start = GetTickCount64();
    for (unsigned page = 1; page <= 5 && GetTickCount64() - start < 15000; ++page) {
        const auto path = L"/repos/ItsTheSewerRat/rats-enhancer/releases?per_page=100&page=" + std::to_wstring(page);
        Handle request(WinHttpOpenRequest(host.get(), L"GET", path.c_str(), nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE),
                       WinHttpCloseHandle);
        DWORD disabled = WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_AUTHENTICATION;
        if (!request || !WinHttpSetOption(request.get(), WINHTTP_OPTION_DISABLE_FEATURE, &disabled, sizeof(disabled)) ||
            !WinHttpSendRequest(request.get(), nullptr, 0, nullptr, 0, 0, 0) || !WinHttpReceiveResponse(request.get(), nullptr)) break;
        DWORD status = 0, size = sizeof(status);
        if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                 nullptr, &status, &size, nullptr) || status != 200) break;
        std::string body;
        char buffer[16384];
        for (;;) {
            DWORD read = 0;
            if (!WinHttpReadData(request.get(), buffer, sizeof(buffer), &read) ||
                body.size() + read > 4 * 1024 * 1024 || GetTickCount64() - start > 15000) return;
            if (!read) break;
            body.append(buffer, read);
        }
        if (detail::Select(body, slug, latest) < 100) break;
    }
    if (latest != current) {
        latest.copy(available, sizeof(available) - 1);
        ready.store(true, std::memory_order_release);
    }
}

DWORD WINAPI Worker(void* module) {
    try {
        winrt::init_apartment();
        try { Check(); } catch (...) {} // An unavailable API must never interrupt the game.
        winrt::uninit_apartment();
    } catch (...) {}
    FreeLibraryAndExitThread(static_cast<HMODULE>(module), 0);
}
}

const char* Available(const char* game, const char* installed) {
    // One background check per addon load. Keep the module alive until the
    // worker exits without blocking the render thread or waiting in DllMain.
    static std::atomic_flag started = ATOMIC_FLAG_INIT;
    if (!started.test(std::memory_order_relaxed) && !started.test_and_set(std::memory_order_relaxed)) {
        HMODULE module = nullptr;
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&Worker), &module)) {
            slug = game;
            current = installed;
            if (HANDLE thread = CreateThread(nullptr, 0, Worker, module, 0, nullptr)) CloseHandle(thread);
            else FreeLibrary(module);
        }
    }
    return ready.load(std::memory_order_acquire) ? available : nullptr;
}
}
