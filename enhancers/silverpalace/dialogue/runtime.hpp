// SPDX-License-Identifier: MIT
#pragma once
#include "../ui/resolutions.hpp"
#include "../ui/dpad.hpp"
#include "../camera/outlines.hpp"
#include <array>
#include <atomic>
#include <mutex>
#include <string>

extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace silverpalace::dialogue {
inline constexpr char key[] = "Dialogue.AutoplayDelayMs";
inline std::atomic<int> milliseconds{};
inline constexpr char choice_key[] = "Dialogue.WaitForChoice";
inline std::atomic<bool> manual_choice{};
inline constexpr char extra_key[] = "Dialogue.ExtraChoiceSeconds";
inline std::atomic<int> extra_seconds{};
inline bool Requested() { return milliseconds.load() || manual_choice.load() || extra_seconds.load(); }
namespace fonts {
inline std::atomic<int> selection{}, result{-1}, native_roles{};
inline std::atomic<int> sampled_sizes{}, matching_sizes{};
inline std::atomic<unsigned> lighter{};
inline std::mutex mutex;
inline std::array<std::string, 5> paths;
inline std::array<uint64_t, 5> styles;
inline std::array<uint64_t, 5> file_heights;
inline uint32_t cache_generation{};
inline constexpr int styled = 1 << 20; // Above the five four-bit font choices.
inline std::string error;
inline std::atomic<int> revision{};
}
inline std::atomic<bool> active{};
inline constexpr char connected[] = "Connected to the dialogue player";
inline constexpr char waiting[] = "Autoplay delay active";
inline std::atomic<const char*> status{"Open the game's Graphics settings to connect dialogue."};

// Use only the Lua 5.4 state supplied to the resolution callback. It may
// belong to a coroutine, so never save it or call it from the overlay.
struct Player {
    static constexpr int registry = -1001000; // Lua 5.4 LUA_REGISTRYINDEX on Win64
    using Callback = resolutions::Lua::Callback;
    using Continuation = int (*)(void*, int, intptr_t);
    int (*top)(void*) = nullptr;
    void (*set_top)(void*, int) = nullptr;
    int (*get_field)(void*, int, const char*) = nullptr;
    void (*push_function)(void*, Callback, int) = nullptr;
    void (*push_integer)(void*, int64_t) = nullptr;
    int (*pcall)(void*, int, int, int, intptr_t, Continuation) = nullptr;
    resolutions::Lua::PushString push_string = nullptr;
    resolutions::Lua::ToInteger to_integer = nullptr;
    std::string source, gameplay_source, outline_source, font_source, dpad_source, resolution_source;
    Callback resolutions_list = nullptr;
    Callback gameplay = nullptr;
    int (*text_layout)(void*, bool) = nullptr;

    const char* Bind(const engine::Bindings& bindings, const resolutions::Lua& lua, Callback on_gameplay) {
        using resolutions::Calls;
        const auto& f = bindings.dialogue;
        Calls protect, extended, select, next, rawset, rawget, ipairs, gmatch, integer, close, lines;
        if (!f.Complete() || !lua.push_string || !lua.to_integer) return "Dialogue Lua library unavailable";
        if (!protect.Read(f.pcall) || !extended.Read(f.xpcall) || !select.Read(f.select)
            || !next.Read(f.next) || !rawset.Read(f.rawset) || !rawget.Read(f.rawget)
            || !ipairs.Read(f.ipairs) || !gmatch.Read(f.gmatch) || !integer.Read(bindings.resolutions.to_integer)
            || !close.Read(f.io_close) || !lines.Read(f.io_lines)) return "Dialogue Lua methods unavailable";

        // select and xpcall both begin by counting the arguments. In pcall
        // that count is passed directly to the same protected call as xpcall.
        const auto count = select.targets.front();
        const auto at = std::find(protect.targets.begin(), protect.targets.end(), count);
        if (extended.targets.front() != count || at == protect.targets.end() || at+1 == protect.targets.end()
            || !extended.Contains(at[1]) || at[1] == count || std::find(protect.targets.begin(), at, at[1]) != at)
            return "Dialogue protected call unavailable";
        // xpcall also checks argument types but never truncates the stack.
        const auto reset = next.Shared(rawset, extended);
        if (!reset || !rawget.Contains(reset)) return "Dialogue stack API unavailable";
        // io.close checks the argument type and then gets the default stream
        // from the registry. io.lines performs the same pair of operations.
        if (close.targets.size() < 2 || select.targets.size() < 2 ||
            close.targets.front() != select.targets[1] || !lines.Contains(close.targets[1]))
            return "Dialogue global lookup unavailable";
        const auto field = close.targets[1];
        ui_hide::WidgetMethod stream;
        if (!stream.Load(f.io_close)) return "Dialogue stream API unavailable";
        bool registry_index = false;
        const auto verified = stream.Unique([&](size_t i, const hde64s& op) -> uintptr_t {
            if (op.opcode == 0xba && !op.rex_b) registry_index = static_cast<int32_t>(op.imm.imm32) == registry;
            const auto target = stream.Direct(i, op);
            if (target && registry_index && target == field) return field;
            if (target) registry_index = false;
            return 0;
        });
        if (!verified) return "Unsupported Lua registry layout";
        const auto closure = ipairs.Shared(gmatch, {});
        const auto number = ipairs.Shared(integer, protect); // exclude luaL_checkany
        if (!closure || !number || number == closure || number != ipairs.targets.back())
            return "Dialogue delay callback unavailable";
        const auto module = reinterpret_cast<HMODULE>(&__ImageBase);
        const auto script = [module](int id) {
            const auto info = FindResourceW(module, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10));
            const auto data = info ? LoadResource(module, info) : nullptr;
            const auto text = data ? static_cast<const char*>(LockResource(data)) : nullptr;
            return text ? std::string(text, SizeofResource(module, info)) : std::string{};
        };
        source = script(401);
        gameplay_source = script(402);
        outline_source = script(403);
        font_source = script(404);
        dpad_source = script(405);
        resolution_source = script(406);
        gameplay = on_gameplay;
        if (source.empty()) return "Embedded dialogue script unavailable";
        top = reinterpret_cast<decltype(top)>(count);
        set_top = reinterpret_cast<decltype(set_top)>(reset);
        get_field = reinterpret_cast<decltype(get_field)>(field);
        push_function = reinterpret_cast<decltype(push_function)>(closure);
        push_integer = reinterpret_cast<decltype(push_integer)>(number);
        pcall = reinterpret_cast<decltype(pcall)>(at[1]);
        push_string = lua.push_string;
        to_integer = lua.to_integer;
        return nullptr;
    }

    static int Delay(void* state);
    static int Dpad(void* state);
    static int Fonts(void* state);
    static int Outlines(void* state);
    static int Attach(void* state);
    void Connect(void* state) const {
        if (!pcall || !active.load()) return;
        static thread_local bool connecting = false;
        if (connecting) return;
        connecting = true;
        const int before = top(state);
        push_function(state, Attach, 0);
        if (pcall(state, 0, 0, 0, 0, nullptr) != 0) status = "Dialogue initialization failed";
        if (top(state) != before) set_top(state, before);
        connecting = false;
    }
};
inline Player player;

inline int Player::Dpad(void* state) {
    const bool enabled = active.load() && dpad::enabled.load();
    if (player.top(state)) {
        int valid = 0;
        const auto result = player.to_integer(state, 1, &valid);
        const int current = valid && result >= -2 && result <= 3 ? static_cast<int>(result) : -1;
        // Expire closed if the game's FastTick pauses or its Lua state is replaced.
        const auto flags = player.to_integer(state, 2, &valid);
        dpad::menu.Publish(enabled && current == 3 ? GetTickCount64() + 200 : 0,
            valid && flags >= 0 && flags <= dpad::MenuInput::menu_flags ? static_cast<unsigned>(flags) : 0);
        dpad::status = current;
        return 0;
    }
    if (!enabled) return 0;
    player.push_integer(state, GetTickCount64() < dpad::menu.controller_until.load() ? 2 : 1);
    return 1;
}

inline int Player::Fonts(void* state) {
    const int selection = active.load() ? fonts::selection.load() : 0;
    if (player.top(state)) {
        int valid = 0;
        const auto count = player.to_integer(state, 1, &valid);
        if (valid && (count == -6 || count == -7))
            return player.text_layout ? player.text_layout(state,count == -7) : 0;
        if (valid && count == -5) {
            // The Lua bridge only reads integers. Limit diagnostics to one short line.
            std::string message;
            const int end = std::min(player.top(state), 161);
            for (int i = 2; i <= end; ++i) {
                const auto c = player.to_integer(state, i, &valid);
                if (valid && c >= 32 && c < 127) message += static_cast<char>(c);
            }
            {
                const std::lock_guard lock(fonts::mutex);
                if (fonts::error == message) return 0;
                fonts::error = message;
            }
            reshade::log::message(reshade::log::level::warning, ("Game fonts: " + message).c_str());
            return 0;
        }
        if (valid && count == -4) {
            // Fast tick checks for live edits without copying font paths.
            player.push_integer(state, selection);
            player.push_integer(state, selection ? fonts::revision.load() : 0);
            return 2;
        }
        if (valid) {
            const auto native = player.to_integer(state, 2, &valid);
            fonts::native_roles = valid ? static_cast<int>(native) : 0;
            const auto sampled = player.to_integer(state, 3, &valid);
            fonts::sampled_sizes = valid ? static_cast<int>(sampled) : 0;
            const auto matched = player.to_integer(state, 4, &valid);
            fonts::matching_sizes = valid ? static_cast<int>(matched) : 0;
            const auto lighter = player.to_integer(state, 5, &valid);
            fonts::lighter = valid ? static_cast<unsigned>(lighter) : 0;
            fonts::result = static_cast<int>(count);
        }
        return 0;
    }
    decltype(fonts::paths) paths;
    decltype(fonts::styles) styles, heights;
    int revision, mode;
    {
        const std::lock_guard lock(fonts::mutex);
        mode = active.load() ? fonts::selection.load() : 0;
        if (mode) {
            paths = fonts::paths;
            styles = fonts::styles;
            heights = fonts::file_heights;
            revision = fonts::revision;
        }
    }
    player.push_integer(state, mode);
    if (!mode) return 1;
    for (const auto& path : paths) player.push_string(state, path.c_str());
    player.push_integer(state, revision);
    for (uint64_t style : styles) player.push_integer(state, static_cast<int64_t>(style));
    for (uint64_t height : heights) player.push_integer(state, static_cast<int64_t>(height));
    static_assert(2 + paths.size() + styles.size() + heights.size() <= 20);
    return 2 + static_cast<int>(paths.size() + styles.size() + heights.size());
}

inline int Player::Outlines(void* state) {
    const auto request = active.load() ? outlines::Requested() : 100;
    if (player.top(state)) {
        int valid = 0;
        const auto applied = player.to_integer(state, 1, &valid);
        if (valid && applied == request) {
            const auto result = player.to_integer(state, 2, &valid);
            if (valid) outlines::result = static_cast<int>(result);
        }
        return 0;
    }
    player.push_integer(state, request);
    return 1;
}

inline int Player::Delay(void* state) {
    int valid = 0;
    const auto request = player.top(state) ? player.to_integer(state, 1, &valid) : 0;
    if (valid && (request == 2 || request == 3)) {
        const int seconds = request == 2 ? int(manual_choice.load()) : extra_seconds.load();
        player.push_integer(state, active.load() ? seconds : 0);
        return 1;
    }
    const int ms = active.load() ? milliseconds.load() : 0;
    if (ms && player.top(state) && status.load() == connected) status = waiting;
    player.push_integer(state, ms);
    return 1;
}

inline int Player::Attach(void* state) {
    // Use the host's public load function, text only and exclusively the
    // embedded resource. Never read a script from disk or change globals.
    constexpr int table = 5, function = 6;
    if (player.get_field(state, registry, "_LOADED") != table ||
        player.get_field(state, -1, "_G") != table) {
        status = "Game Lua text loading unavailable";
        return 0;
    }
    const auto run = [state](const std::string& source, const char* name, Callback callback) -> int64_t {
        const int before = player.top(state);
        if (player.get_field(state, -1, "load") != function) {
            player.set_top(state, before);
            return -1;
        }
        player.push_string(state, source.c_str());
        player.push_string(state, name);
        player.push_string(state, "t");
        int valid = 0;
        int64_t result = -1;
        if (player.pcall(state, 3, 1, 0, 0, nullptr) == 0) {
            player.push_function(state, callback, 0);
            if (player.pcall(state, 1, 1, 0, 0, nullptr) == 0)
                result = player.to_integer(state, -1, &valid);
        }
        player.set_top(state, before);
        return valid ? result : -1;
    };
    if (player.resolutions_list && !player.resolution_source.empty())
        run(player.resolution_source, "=Silver Palace resolutions", player.resolutions_list);
    if (player.gameplay && !player.gameplay_source.empty())
        run(player.gameplay_source, "=Silver Palace gameplay", player.gameplay);
    if (!player.outline_source.empty())
        run(player.outline_source, "=Silver Palace outlines", Outlines);
    if (!player.font_source.empty())
        run(player.font_source, "=Silver Palace fonts", Fonts);
    if (!player.dpad_source.empty() && run(player.dpad_source, "=Silver Palace D-pad", Dpad) != 1)
        dpad::status = -1;
    if (!Requested()) return 0;
    const auto result = run(player.source, "=Silver Palace dialogue", Delay);
    if (result == 2) status = "Automatic choice control unavailable";
    else if (result == 3 && extra_seconds && !manual_choice) status = "Extra choice delay unavailable";
    else if (result == 1 || result == 3) {
        if (status.load() != waiting) status = connected;
    } else if (result == 0) status = "Open Graphics again after entering the world.";
    else status = "Unsupported dialogue player";
    return 0;
}
}
