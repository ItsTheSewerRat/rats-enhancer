// SPDX-License-Identifier: MIT
#pragma once
#include <rats/skin_textures.hpp>
#include <rats/skin_type.hpp>
#include <shlobj.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <filesystem>

namespace silverpalace::artwork {
namespace skin = rats::ui::skin;
struct Header { const char* name; const char* id; std::array<int,4> crop; ImVec2 caption_crop{}; };
inline constexpr Header headers[] = {
    {"Munin & Hugin", "munin_hugin", {671,714,1910,1026}},
    {"Munin", "munin", {895,794,1650,984}},
    {"Hugin", "hugin", {1130,770,1885,960}},
    {"Cinderella", "cinderella", {840,268,1634,468}},
    {"Red Rose", "red_rose", {1050,90,2150,367}},
    {"Original panorama", "original_panorama", {414,16,2560,489}, {(974.f-414)/2146, (444.f-16)/473}},
};
inline constexpr int default_header = 5; // Original panorama. Keep saved indices stable.
inline constexpr int banner_height = 1026, city_top = 970, city_height = 358, city_width = 830;
inline constexpr int trim_x = city_width, trim_y = 1050 - city_top, trim_height = 160;

// The Global launcher's localized templates share the same illustration.
// Only this layout has known bounds for the logo, portraits and skyline.
inline skin::Image ReadPoster(const std::filesystem::path& path) {
    using Microsoft::WRL::ComPtr;
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICFormatConverter> convert;
    UINT width = 0, height = 0;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) ||
        FAILED(factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder)) ||
        FAILED(decoder->GetFrame(0, &frame)) || FAILED(frame->GetSize(&width, &height)) ||
        width != 2560 || height != 1440 ||
        FAILED(factory->CreateFormatConverter(&convert)) ||
        FAILED(convert->Initialize(frame.Get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone,
                                   nullptr, 0, WICBitmapPaletteTypeCustom))) return {};

    skin::Image art;
    art.id = UINT64_MAX;
    art.format = reshade::api::format::b8g8r8a8_unorm;
    art.width = width;
    art.pitch = width * 4;
    art.height = banner_height + city_height;
    art.pixels.resize(art.pitch * art.height);
    WICRect top{0, 0, 2560, banner_height}, skyline{0, city_top, city_width, city_height};
    if (FAILED(convert->CopyPixels(&top, art.pitch, art.pitch * banner_height, art.pixels.data())) ||
        FAILED(convert->CopyPixels(&skyline, art.pitch, art.pitch * city_height, art.pixels.data() + art.pitch * banner_height))) return {};

    // Use the white lettering as a mask. A changed campaign without that
    // wordmark should fall back to the normal enhancer title.
    unsigned ink = 0;
    for (unsigned y = 52; y < 120; ++y) {
        for (unsigned x = 38; x < 370; ++x) {
            auto* p = art.pixels.data() + art.pitch * y + x * 4;
            int value = std::min({p[0], p[1], p[2]});
            p[3] = static_cast<uint8_t>(std::clamp((value - 100) * 2, 0, 255));
            p[0] = p[1] = p[2] = 255;
            ink += p[3] > 170;
        }
    }
    if (ink < 1200 || ink > 7500) return {};

    // Keep an unmodified strip for controls. Fade the rooftops into the
    // panel once at decode time, so the scene still shows through above it.
    for (int y = 0; y < city_height; ++y) {
        auto* row = art.pixels.data() + art.pitch * (banner_height + y);
        if (y >= trim_y && y < trim_y + trim_height)
            std::memcpy(row + trim_x * 4, row, city_width * 4);
        const float t = std::min(1.f, y / (city_height * .71f));
        const auto alpha = static_cast<uint8_t>(255.f * t * t * (3.f - 2.f * t));
        for (int x = 0; x < city_width; ++x) row[x * 4 + 3] = alpha;
    }
    return art;
}

struct Poster {
    skin::Image image;
    skin::DisplayType type;
    std::atomic<bool> ready = false;
    HMODULE module = nullptr;

    static void CALLBACK Decode(PTP_CALLBACK_INSTANCE instance, void* data) {
        const std::unique_ptr<std::shared_ptr<Poster>> job(static_cast<std::shared_ptr<Poster>*>(data));
        auto& self = **job;
        FreeLibraryWhenCallbackReturns(instance, self.module);
        try { self.type.Load(L"Segoe UI", L"Georgia"); }
        catch (...) { self.type.atlas.pixels.clear(); }
        if (SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) {
            PWSTR roaming = nullptr;
            if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &roaming))) {
                try {
                    self.image = ReadPoster(std::filesystem::path(roaming) /
                        L"SilverPalaceLauncherGlobal/template/localization/en_US/assets/OB启动器底图-2560X1440_EN.jpg");
                } catch (...) { /* The overlay remains usable without the launcher. */ }
            }
            CoTaskMemFree(roaming);
            CoUninitialize();
        }
        self.ready.store(true, std::memory_order_release);
    }

    static std::shared_ptr<Poster> Start() {
        auto poster = std::make_shared<Poster>();
        auto job = std::make_unique<std::shared_ptr<Poster>>(poster);
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&Decode),
                                &poster->module)) return {};
        if (!TrySubmitThreadpoolCallback(Decode, job.get(), nullptr)) {
            FreeLibrary(poster->module);
            return {};
        }
        job.release();
        return poster;
    }
};

inline skin::Sprite Region(ImTextureID texture, std::array<int, 4> box) {
    return skin::Binding{UINT64_MAX, 2560, banner_height + city_height, box}.Region(texture);
}

inline void Illustrate(skin::Skin& theme, ImTextureID texture, int index = default_header) {
    theme.atlas_region = [](ImTextureID atlas, std::string_view id) -> skin::Sprite {
        for (const auto& item : headers)
            if (id == item.id) return Region(atlas,item.crop);
        return {};
    };
    if (index < 0 || index >= int(std::size(headers))) index = default_header;
    theme.panorama = Region(texture,headers[index].crop);
    theme.caption_crop = headers[index].caption_crop;
    theme.framed = true;
    theme.wordmark = Region(texture,{38, 52, 370, 120});
    theme.trim = Region(texture,{trim_x + 4, banner_height + trim_y + 1,
                         trim_x + city_width - 4, banner_height + trim_y + trim_height - 1});
    theme.backdrop = Region(texture,{1, banner_height + 1, city_width - 1, banner_height + city_height - 1});
    theme.caption = "E N H A N C E R";
}
} // namespace silverpalace::artwork
