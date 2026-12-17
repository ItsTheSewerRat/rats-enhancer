// SPDX-License-Identifier: MIT
#pragma once
#include "../ui/resolutions.hpp"
#include <atomic>
#include <string>

extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace silverpalace::dialogue {
inline constexpr char key[] = "Dialogue.AutoplayDelayMs";
inline std::atomic<int> milliseconds{};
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
    std::string source;

    const char* Bind(const engine::Bindings& bindings, const resolutions::Lua& lua) {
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
        const auto info = FindResourceW(module, MAKEINTRESOURCEW(401), MAKEINTRESOURCEW(10));
        const auto data = info ? LoadResource(module, info) : nullptr;
        const auto text = data ? static_cast<const char*>(LockResource(data)) : nullptr;
        if (!text || !SizeofResource(module, info)) return "Embedded dialogue script unavailable";
        source.assign(text, SizeofResource(module, info));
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
    static int Attach(void* state);
    void Connect(void* state) const {
        if (!pcall || !active.load() || !milliseconds.load()) return;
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

inline int Player::Delay(void* state) {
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
        player.get_field(state, -1, "_G") != table ||
        player.get_field(state, -1, "load") != function) {
        status = "Game Lua text loading unavailable";
        return 0;
    }
    player.push_string(state, player.source.c_str());
    player.push_string(state, "=Silver Palace dialogue");
    player.push_string(state, "t");
    if (player.pcall(state, 3, 1, 0, 0, nullptr) != 0) {
        status = "Game could not load dialogue code";
        return 0;
    }
    player.push_function(state, Delay, 0);
    if (player.pcall(state, 1, 1, 0, 0, nullptr) != 0) {
        status = "Dialogue module initialization failed";
        return 0;
    }
    int valid = 0;
    const auto result = player.to_integer(state, -1, &valid);
    if (valid && result == 1) {
        if (status.load() != waiting) status = connected;
    } else if (valid && result == 0) status = "Open Graphics again after entering the world.";
    else status = "Unsupported dialogue player";
    return 0;
}
}
