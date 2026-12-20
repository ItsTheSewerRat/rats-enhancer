// SPDX-License-Identifier: MIT
#pragma once
#include <windows.h>
#include <array>
#include <cstdint>

namespace rats::ui::skin {
// Read the host's own application icon from its already mapped resource table.
// The pixels are only needed while creating the overlay texture.
struct GameIcon {
    static constexpr int size = 64;
    std::array<uint8_t, size * size * 4> bgra{};

    bool Read(HMODULE host) {
        HICON icon = nullptr;
        EnumResourceNamesW(host, MAKEINTRESOURCEW(14),
            [](HMODULE module, LPCWSTR, LPWSTR name, LONG_PTR context) -> BOOL {
                auto& result = *reinterpret_cast<HICON*>(context);
                result = static_cast<HICON>(LoadImageW(module, name, IMAGE_ICON, size, size, LR_DEFAULTCOLOR));
                return result == nullptr;
            }, reinterpret_cast<LONG_PTR>(&icon));
        if (!icon) return false;
        ICONINFO parts{};
        const bool loaded = GetIconInfo(icon, &parts) != FALSE;
        DestroyIcon(icon);
        if (!loaded) return false;
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), size, -size, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        BITMAP source{};
        const HDC dc = GetDC(nullptr);
        const bool ok = dc && parts.hbmColor &&
            GetObjectW(parts.hbmColor, sizeof(source), &source) && source.bmWidth == size && source.bmHeight == size &&
            GetDIBits(dc, parts.hbmColor, 0, size, bgra.data(), &info, DIB_RGB_COLORS) == size;
        if (dc) ReleaseDC(nullptr, dc);
        if (parts.hbmMask) DeleteObject(parts.hbmMask);
        if (parts.hbmColor) DeleteObject(parts.hbmColor);
        if (!ok) return false;
        // Win32 supplies premultiplied BGRA, ImGui expects straight alpha.
        bool visible = false;
        for (size_t i = 0; i < bgra.size(); i += 4) {
            const auto alpha = bgra[i + 3];
            if (!alpha) continue;
            visible = true;
            if (alpha != 255)
                for (size_t j = i; j < i + 3; ++j)
                    bgra[j] = static_cast<uint8_t>(bgra[j] >= alpha ? 255 : bgra[j] * 255 / alpha);
        }
        return visible;
    }
};
} // namespace rats::ui::skin
