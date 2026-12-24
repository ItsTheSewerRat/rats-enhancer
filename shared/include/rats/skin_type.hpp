// SPDX-License-Identifier: MIT
#pragma once
#include <rats/skin_textures.hpp>
#pragma comment(lib, "gdi32.lib")

namespace rats::ui::skin {
// Build one small alpha atlas on the artwork worker. Do not edit the shared
// ImGui font atlas or depend on a particular version of its internals.
struct DisplayType {
    Image atlas;
    std::array<Lettering,2> faces{};

    void Load(const wchar_t* body, const wchar_t* title) {
        constexpr int cell = Lettering::cell, columns = Lettering::columns;
        constexpr int width = cell*columns, height = cell*Lettering::rows*2;
        atlas.id = UINT64_MAX - 1;
        atlas.width = width;
        atlas.height = height;
        atlas.pitch = width*4;
        atlas.format = api::format::b8g8r8a8_unorm;
        atlas.white_mask = true;
        atlas.pixels.resize(width*height*4);
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        const auto dc = CreateCompatibleDC(nullptr);
        void* bits = nullptr;
        const auto bitmap = dc ? CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0) : nullptr;
        if (bitmap) {
            const auto previous = SelectObject(dc,bitmap);
            std::memset(bits,0,atlas.pixels.size());
            SetBkMode(dc,TRANSPARENT);
            SetTextColor(dc,RGB(255,255,255));
            SetTextAlign(dc,TA_CENTER | TA_TOP);
            for (int i = 0; i < 2; ++i) {
                const auto font = CreateFontW(-36,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
                    OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,i ? title : body);
                if (!font) continue;
                const auto old = SelectObject(dc,font);
                for (int j = 0; j < 95; ++j) {
                    const wchar_t ch = static_cast<wchar_t>(j+32);
                    SIZE size{};
                    if (!GetTextExtentPoint32W(dc,&ch,1,&size) || size.cx > cell-4 || size.cy > cell) continue;
                    if (TextOutW(dc,(j%columns)*cell+cell/2,(j/columns+i*Lettering::rows)*cell+(cell-size.cy)/2,&ch,1))
                        faces[i].advance[j] = static_cast<unsigned char>(size.cx);
                }
                SelectObject(dc,old);
                DeleteObject(font);
            }
            GdiFlush();
            for (size_t i = 0; i < atlas.pixels.size(); i+=4) {
                auto* pixel = atlas.pixels.data()+i;
                pixel[0]=pixel[1]=pixel[2]=255;
                pixel[3]=static_cast<const unsigned char*>(bits)[i];
            }
            SelectObject(dc,previous);
            DeleteObject(bitmap);
        } else atlas.pixels.clear();
        if (dc) DeleteDC(dc);
    }
};
} // namespace rats::ui::skin
