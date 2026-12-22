// SPDX-License-Identifier: MIT
#pragma once
#include <Windows.h>
#include <algorithm>
#include <utility>
#include <string>
#include <vector>

namespace rats::windowed {
struct Size {
    int width = 0, height = 0;
    bool operator==(const Size&) const = default;
    bool Valid() const { return width >= 320 && height >= 200 && width <= 16384 && height <= 16384; }
    bool Fits(Size limit) const { return Valid() && width <= limit.width && height <= limit.height; }
    std::string Text() const { return std::to_string(width) + "x" + std::to_string(height); }
};

inline std::vector<Size> Options(Size desktop, std::vector<Size> result) {
    constexpr Size common[]{
        {800,600}, {1024,768}, {1280,960}, {1400,1050}, {1440,1080}, {1600,1200}, {1920,1440}, {2048,1536},
        {1280,800}, {1440,900}, {1680,1050}, {1920,1200}, {2304,1440}, {2560,1600}, {2880,1800}, {3200,2000}, {3840,2400},
        {1280,720}, {1366,768}, {1600,900}, {1920,1080}, {2048,1152}, {2304,1296}, {2560,1440}, {2880,1620},
        {3200,1800}, {3840,2160}, {5120,2880}, {7680,4320},
        {1680,720}, {1920,810}, {1920,820}, {2100,900}, {2560,1080}, {3440,1440}, {3840,1600}, {5120,2160},
        {2560,720}, {3200,900}, {3840,1080}, {5120,1440}, {7680,2160}
    };
    if (!desktop.Valid()) return {};
    result.push_back(desktop);
    std::erase_if(result, [desktop](Size size) { return !size.Fits(desktop); });
    for (Size mode : common) if (mode.Fits(desktop)) result.push_back(mode);
    std::sort(result.begin(), result.end(), [](Size a, Size b) {
        return a.width != b.width ? a.width > b.width : a.height > b.height;
    });
    result.erase(std::unique(result.begin(), result.end()), result.end());
    return result;
}

// Called on the game thread when a native resolution list is built.
// The first pair is the current desktop limit for all sources, including typed sizes.
struct Display {
    HMONITOR monitor{};
    ULONGLONG refresh = 0;
    Size desktop{};
    std::wstring device;
    std::string text;

    const char* List(HWND window) {
        const auto current = window ? MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST) : nullptr;
        MONITORINFOEXW info{};
        info.cbSize = sizeof(info);
        if (!current || !GetMonitorInfoW(current, &info)) return "";
        DEVMODEW mode{};
        mode.dmSize = sizeof(mode);
        if (!EnumDisplaySettingsW(info.szDevice, ENUM_CURRENT_SETTINGS, &mode)) return "";
        const Size size{int(mode.dmPelsWidth), int(mode.dmPelsHeight)};
        if (!size.Valid()) return "";
        const auto now = GetTickCount64();
        if (now < refresh && monitor == current && desktop == size && device == info.szDevice) return text.c_str();
        std::vector<Size> modes;
        for (DWORD i = 0; EnumDisplaySettingsW(info.szDevice, i, &mode); ++i)
            modes.push_back({int(mode.dmPelsWidth), int(mode.dmPelsHeight)});
        auto result = size.Text();
        for (Size option : Options(size, std::move(modes))) result += "#" + option.Text();
        device = info.szDevice;
        monitor = current;
        refresh = now + 5000;
        desktop = size;
        text = std::move(result);
        return text.c_str();
    }
};
}
