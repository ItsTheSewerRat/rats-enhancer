// SPDX-License-Identifier: MIT
#include <rats/ini.hpp>
#include <cassert>
#include <set>

namespace fs = std::filesystem;
using rats::config::Ini;

static std::string ReadText(Ini& ini, const char* section, const char* key) {
    size_t size = 0;
    assert(ini.Get(section, key, nullptr, &size) && size);
    std::string text(size, '\0');
    assert(ini.Get(section, key, text.data(), &size) && size + 1 == text.size());
    text.resize(size);
    return text;
}

int main() {
    const auto dir = fs::temp_directory_path() / (L"rats-配置-" + std::to_wstring(GetCurrentProcessId())
        + L"-" + std::to_wstring(GetTickCount64()));
    assert(fs::create_directory(dir));
    const auto path = dir / L"enhancer.ini";
    const auto source = dir / L"ReShade.ini";
    constexpr const char* sections[]{"game", "game-preset2"};
    std::ofstream(path) << "[game]\nHotkey=45\n[other]\nKeep=1\n";
    std::ofstream(source, std::ios::binary)
        << "\xEF\xBB\xBF[game]\r\nHotkey=4\r\nCVar.Text=0,,2,,4,,0\r\nEmpty=\r\n"
           "[game-preset2]\r\nEnabled=1\r\n[Legacy.UI.Map]\r\nMode=2\r\n"
           "[game-other]\r\nKey=11\r\n[renodx]\r\nFrameGenSupport=1\r\n[ADDON]\r\nLoadFromDllMain=a,b\r\n";

    Ini store;
    assert(store.Open(dir, sections, "Legacy.UI."));
    int number = 0;
    assert(store.Get("game", "Hotkey", number) && number == 45);
    assert(store.Get("Legacy.UI.Map", "Mode", number) && number == 2);
    assert(!store.Get("game-other", "Key", number) && !store.Get("renodx", "FrameGenSupport", number));
    assert(ReadText(store, "game", "CVar.Text") == "0,2,4,0");
    assert(ReadText(store, "game", "Empty").empty());
    std::set<std::string> retired;
    const auto remove = [&](const char* section, const char* key) {
        assert(fs::exists(path));
        assert(retired.insert(std::string(section) + "/" + key).second);
    };
    // A sharing violation must leave the original file and all host keys intact.
    HANDLE locked = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    assert(locked != INVALID_HANDLE_VALUE);
    assert(!store.Flush(false, remove) && retired.empty());
    CloseHandle(locked);
    assert(fs::file_size(path) < 64);
    assert(store.Flush(true, remove));
    const std::set<std::string> expected{"game/Hotkey", "game/CVar.Text", "game/Empty",
                                         "game-preset2/Enabled", "Legacy.UI.Map/Mode"};
    assert(retired == expected);
    std::ofstream(source) << "[renodx]\nFrameGenSupport=1\n";
    const std::string preset = "  测试=🌈\r\n\\n," + std::string(100000, 'x') + "  ";
    store.Set("game", "Preset", preset.c_str());
    store.Set("game", "Label", "@escaped:abc\\n");
    store.Set("game", "Factor", 0.125);
    store.Set("game", "Chord", 0xf0000010u);
    store.Set("game", "Enabled", false);
    store.Set("game", "Empty", nullptr);
    assert(store.Flush(true, remove));
    Ini reloaded;
    assert(reloaded.Open(dir, sections, "Legacy.UI."));
    bool flag = false;
    double factor = 0;
    unsigned chord = 0;
    assert(reloaded.Get("game-preset2", "Enabled", flag) && flag);
    assert(reloaded.Get("game", "Enabled", flag) && !flag);
    assert(reloaded.Get("game", "Factor", factor) && factor == 0.125);
    assert(reloaded.Get("game", "Chord", chord) && chord == 0xf0000010u);
    assert(reloaded.Get("other", "Keep", number) && number == 1);
    assert(reloaded.Get("game", "Hotkey", number) && number == 45);
    assert(ReadText(reloaded, "game", "Preset") == preset);
    assert(ReadText(reloaded, "game", "Label") == "@escaped:abc\\n");
    assert(ReadText(reloaded, "game", "CVar.Text") == "0,2,4,0");
    size_t size = 0;
    assert(!reloaded.Get("game", "Empty", nullptr, &size));
    assert(!reloaded.Get("ADDON", "LoadFromDllMain", nullptr, &size));

    // Unchanged values must not trigger a rewrite, even on shutdown.
    reloaded.Set("game", "Hotkey", 45);
    std::ofstream(path) << "[broken";
    assert(reloaded.Flush(true, remove));
    Ini damaged;
    assert(!damaged.Open(dir, sections));
    damaged.Set("game", "Hotkey", 5);
    damaged.Flush(true, remove);
    assert(fs::file_size(path) == 7);
    assert(fs::remove(path) && fs::remove(source) && fs::remove(dir));
}
