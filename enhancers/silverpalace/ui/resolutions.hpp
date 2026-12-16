// SPDX-License-Identifier: MIT
#pragma once
#include "method.hpp"
#include <cstdio>

namespace silverpalace::resolutions {
// C_SettingTypeDiscreteDisplay row 103. The game still owns the localized
// labels, option IDs and order. The Lua callback only supplies dimensions.
inline constexpr SIZE presets[]{
    {3840,2160}, {3200,2000}, {3200,1800}, {2880,1800}, {2880,1620}, {2560,1600},
    {2560,1440}, {2048,1280}, {2048,1152}, {2048,1080}, {1920,1200}, {1920,1080},
    {1680,1050}, {1600,1024}, {1600,1000}, {1600,900}, {1440,900}, {1440,810},
    {1366,768}, {1360,768}, {1280,800}, {1280,768}, {1280,720}
};

struct Options {
    char text[std::size(presets) * sizeof("3840x2160#")]{};
    unsigned count = 0;
    explicit Options(SIZE screen) {
        size_t used = 0;
        for (const auto& size : presets) {
            if (size.cx > screen.cx || size.cy > screen.cy) continue;
            const auto added = std::snprintf(text + used, sizeof(text) - used, "%s%ldx%ld",
                used ? "#" : "", size.cx, size.cy);
            if (added <= 0 || static_cast<size_t>(added) >= sizeof(text) - used) { count = 0; return; }
            used += added;
            ++count;
        }
    }
};

inline SIZE MonitorSize(HWND window) {
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    if (!window || !GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &info)) return {};
    // Display modes are in physical pixels even on mixed-DPI desktops.
    DEVMODEW mode{};
    mode.dmSize = sizeof(mode);
    if (EnumDisplaySettingsW(info.szDevice, ENUM_CURRENT_SETTINGS, &mode) && mode.dmPelsWidth && mode.dmPelsHeight)
        return {static_cast<LONG>(mode.dmPelsWidth), static_cast<LONG>(mode.dmPelsHeight)};
    return {info.rcMonitor.right - info.rcMonitor.left, info.rcMonitor.bottom - info.rcMonitor.top};
}

// Lua 5.4 is statically linked. Identify its two public API calls by the
// independent standard library functions that use them. Never edit Lua's stack
// storage or hand the game a string allocated by the addon.
struct Calls {
    std::vector<uintptr_t> targets;
    bool Contains(uintptr_t target) const {
        return std::find(targets.begin(), targets.end(), target) != targets.end();
    }
    bool Read(uintptr_t address) {
        ui_hide::WidgetMethod method;
        if (!method.Load(address)) return false;
        for (size_t i = 0; i < method.size;) {
            hde64s op{};
            const auto length = hde64_disasm(method.bytes.data() + i, &op);
            if (!length || (op.flags & F_ERROR) || length > method.size - i) return false;
            if (const auto target = method.Direct(i, op)) targets.push_back(target);
            i += length;
        }
        return !targets.empty();
    }
    uintptr_t Shared(const Calls& peer, const Calls& exclude) const {
        uintptr_t found = 0;
        for (const auto target : targets) {
            if (!peer.Contains(target) || exclude.Contains(target)) continue;
            if (found && found != target) return 0;
            found = target;
        }
        return found;
    }
};

struct Lua {
    using Callback = int (*)(void*);
    using ToInteger = int64_t (*)(void*, int, int*);
    using PushString = const char* (*)(void*, const char*);
    ToInteger to_integer = nullptr;
    PushString push_string = nullptr;
    Callback original = nullptr;

    bool Bind(const engine::ResolutionFunctions& functions) {
        Calls integer, absolute, type, length, substring;
        if (!functions.Complete() || !integer.Read(functions.to_integer) || !absolute.Read(functions.absolute)
            || !type.Read(functions.number_type) || !length.Read(functions.length) || !substring.Read(functions.substring))
            return false;
        // math.tointeger and math.abs share lua_tointegerx and lua_pushinteger.
        // string.len excludes the latter. The empty branch of string.sub and
        // the numeric branch of math.type both call lua_pushstring.
        const auto read = integer.Shared(absolute, length);
        const auto push = type.Shared(substring, length);
        if (!read || read != integer.targets.front() || !push || push == read) return false;
        to_integer = reinterpret_cast<ToInteger>(read);
        push_string = reinterpret_cast<PushString>(push);
        return true;
    }

    int Query(void* state, HWND window, auto monitor_size, auto report) const {
        constexpr int windowed = 2; // GraphicsSettingConst.DISPLAY_WINDOWED
        int valid = 0;
        if (!window || to_integer(state, 1, &valid) != windowed || !valid) return original(state);
        const auto screen = monitor_size(window);
        const Options options(screen);
        if (!options.count) return original(state);
        push_string(state, options.text);
        report(screen, options.count);
        return 1;
    }
};
}
