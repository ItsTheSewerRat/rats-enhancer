// SPDX-License-Identifier: MIT
#pragma once
#include "scenery.hpp"
#include "panorama.hpp"
#include <rats/skin_type.hpp>
#include <shlobj.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <filesystem>
#include <cmath>

namespace silverpalace::artwork {
namespace skin = rats::ui::skin;
inline constexpr int poster_width = 2560;
inline constexpr int banner_left = 372; // Leave the wordmark mask at x=38..369 untouched.

struct Portrait {
    int x, y;
    static constexpr int width = 310;
    // Show more of the illustration on wide docks instead of zooming into faces.
    constexpr std::array<int,4> Crop(float aspect) const {
        const int span = std::clamp(int(198*aspect),width,480);
        const int left = std::min(x-(span-width)/2,poster_width-span);
        return {left,y,left+span,y+222};
    }
};
struct Header {
    const char* name;
    const char* id;
    std::array<int,4> crop;
    Portrait portrait{}; // Group scenes use the full banner as their thumbnail.
};
// Append only. The settings file keeps the retired trio's slot between Feys and Alf.
inline constexpr int retired_trio = 8;
inline constexpr Header headers[] = {
    {"Munin & Hugin", "munin_hugin", {banner_left,600,poster_width,1410}},
    {"Munin", "munin", {864,801,1564,1003}, {1109,784}},
    {"Hugin", "hugin", {1147,735,1847,928}, {1392,719}},
    {"Cinderella", "cinderella", {728,246,1648,448}, {994,241}},
    {"Red Rose", "red_rose", {947,51,2207,351}, {1465,73}},
    // Keep the launch lettering to the left of the entire scene.
    {"Original panorama", "original_panorama", {975,0,poster_width,962}},
    {"Gratia", "gratia", {banner_left,48,1332,318}, {505,52}},
    {"Feys", "feys", {1454,386,2084,566}, {1659,359}},
    {"Alf", "alf", {1492,634,2164,826}, {1721,630}},
    {"Red Rose & Tinsley", "tinsley", {1700,116,poster_width,378}},
    {"Tinsley", "tinsley_focus", {1846,148,poster_width,352}, {2250,137}},
};
inline constexpr int default_header = 0; // Munin & Hugin.
inline constexpr int source_rows = 1410, atlas_height = source_rows+352;
inline constexpr int trim_y = source_rows+160, trim_height = 160;
inline constexpr std::array<int,4> logo{400,source_rows,732,source_rows+68};
struct Ornament { const char* id; std::array<int,4> crop; };
inline constexpr Ornament dial{"ornament_dial",{0,source_rows,352,atlas_height}};
inline constexpr Ornament star{"ornament_star",{760,source_rows,800,source_rows+40}};
inline constexpr Ornament glow{"tab_glow",{820,source_rows,948,source_rows+128}};

inline skin::Image ReadPoster(const std::filesystem::path& path, const std::filesystem::path& directory,
                              bool& composite, panorama::Bytes (*fetch)()=panorama::Fetch) {
    composite=false;
    skin::Image art;
    art.id=UINT64_MAX;
    art.format=reshade::api::format::b8g8r8a8_unorm;
    art.width=poster_width;
    art.pitch=panorama::pitch;
    art.height=atlas_height;
    constexpr size_t bytes=atlas_height*panorama::pitch;
    const auto cache=directory/L"panorama-v1.bgra";
    if (!directory.empty()) {
        art.pixels=panorama::Read(cache,bytes+sizeof(uint64_t));
        if (art.pixels.size()==bytes+sizeof(uint64_t)) {
            uint64_t saved;
            std::memcpy(&saved,art.pixels.data()+bytes,sizeof(saved));
            art.pixels.resize(bytes);
            if (saved==art.Fingerprint()) {
                composite=true;
                return art;
            }
        }
    }
    auto file=panorama::Read(path,16*1024*1024);
    art.pixels=panorama::Decode(file,source_rows);
    if (art.pixels.empty()) return {};
    // Pack the logo, trim and ornaments below the artwork. Nothing overlaps
    // the left side of the illustration, even in the full panorama.
    art.pixels.resize(bytes);
    for (int y=0;y<trim_height;++y)
        std::memcpy(art.pixels.data()+(trim_y+y)*art.pitch+4*4,
                    art.pixels.data()+(1050+y)*art.pitch+4*4,822*4);

    // Use the white lettering as a mask. A changed campaign without that
    // wordmark should fall back to the normal enhancer title.
    unsigned ink = 0;
    for (unsigned y = 52; y < 120; ++y) {
        for (unsigned x = 38; x < 370; ++x) {
            const auto* src = art.pixels.data() + art.pitch * y + x * 4;
            auto* p = art.pixels.data() + art.pitch * (logo[1]+y-52) + (logo[0]+x-38)*4;
            int value = std::min({src[0],src[1],src[2]});
            p[3] = static_cast<uint8_t>(std::clamp((value - 100) * 2, 0, 255));
            p[0] = p[1] = p[2] = 255;
            ink += p[3] > 170;
        }
    }
    if (ink < 1200 || ink > 7500) return {};

    // Bake the fine lines once on the artwork worker.
    for (int y = 0; y < 40; ++y) {
        for (int x = 0; x < 40; ++x) {
            const auto* src = art.pixels.data() + art.pitch * (445+y) + (57+x)*4;
            auto* dst = art.pixels.data() + art.pitch * (star.crop[1]+y) + (star.crop[0]+x)*4;
            dst[0] = dst[1] = dst[2] = 255;
            dst[3] = static_cast<uint8_t>(std::clamp((int(src[2])-58)*2,0,255));
        }
    }
    for (int y = 0; y < 352; ++y) {
        for (int x = 0; x < 352; ++x) {
            const float dx = x-175.5f, dy = y-175.5f;
            const float angle = std::atan2(dy,dx);
            const float r = std::hypot(dx,dy);
            const auto stroke = [](float d) { return std::clamp(1.35f-std::abs(d),0.f,1.f); };
            const float petal = 43.f*std::cos(angle*6);
            float ink = std::max(stroke(r-166),stroke(r-149));
            ink = std::max(ink,stroke(r-144)*.6f);
            if (r > 150 && r < 164) ink = std::max(ink,stroke(1.65f*std::sin(angle*72))*.8f);
            for (float side : {-1.f,1.f}) {
                ink = std::max(ink,stroke(r-98+side*petal));
                ink = std::max(ink,stroke(r-92+side*petal)*.55f);
            }
            auto* dst = art.pixels.data() + art.pitch*(dial.crop[1]+y) + (dial.crop[0]+x)*4;
            dst[0] = dst[1] = dst[2] = 255;
            dst[3] = static_cast<uint8_t>(ink*255);
        }
    }
    // Smooth only the dial alpha, clamping taps to its own region.
    constexpr int side = dial.crop[2] - dial.crop[0];
    static_assert(side == dial.crop[3] - dial.crop[1]);
    auto* alpha = art.pixels.data() + art.pitch*dial.crop[1] + 4*dial.crop[0] + 3;
    std::array<uint8_t,side+4> line;
    for (bool vertical : {false,true}) {
        const int step = vertical ? art.pitch : 4, stride = vertical ? 4 : art.pitch;
        for (int i = 0; i < side; ++i) {
            auto* src = alpha+i*stride;
            for (int k = 0; k < side; ++k) line[k+2] = src[k*step];
            line[0] = line[1] = line[2];
            line[side+3] = line[side+2] = line[side+1];
            for (int k = 0; k < side; ++k)
                src[k*step] = static_cast<uint8_t>((line[k]+4*line[k+1]+6*line[k+2]+4*line[k+3]+line[k+4]+8)/16);
        }
    }

    // Soft light for the selected menu medallion. The center is hidden
    // behind the icon and the outer edge reaches zero alpha.
    for (int y = 0; y < 128; ++y) {
        for (int x = 0; x < 128; ++x) {
            const float distance = std::hypot(x-63.5f,y-63.5f)/63.f;
            const float strength = std::max(0.f,1.f-distance);
            auto* dst = art.pixels.data() + art.pitch*(glow.crop[1]+y) + (glow.crop[0]+x)*4;
            dst[0] = dst[1] = dst[2] = 255;
            dst[3] = static_cast<uint8_t>(255.f*strength*strength);
        }
    }
    if (!panorama::Matches(file,panorama::launcher_hash)) return art;
    try {
        auto store=fetch();
        if (!panorama::Matches(store,panorama::store_hash)) return art;
        auto clean=panorama::Decode(store,panorama::height);
        if (!panorama::Blend(clean,art.pixels) ||
            !panorama::Matches(clean,"cc3a682ad603654d218c7aa81e1944b9c86979964d8f251acf058c4997bcf606")) return art;
        std::copy(clean.begin(),clean.end(),art.pixels.begin());
        std::fill(art.pixels.begin()+clean.size(),art.pixels.begin()+source_rows*art.pitch,0);
        composite=true;
        if (!directory.empty()) {
            const auto stamp=art.Fingerprint();
            art.pixels.resize(bytes+sizeof(stamp));
            std::memcpy(art.pixels.data()+bytes,&stamp,sizeof(stamp));
            panorama::Save(cache,art.pixels);
        }
    } catch (...) { /* A missing CDN or read-only cache must not disable the launcher theme. */ }
    art.pixels.resize(bytes);
    return art;
}

struct Poster {
    bool composite=false;
    skin::Image image;
    scenery::Cache scenery;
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
            try {
                self.scenery.directory = scenery::Cache::Path();
                self.scenery.Load();
            } catch (...) { /* Fall back to live uploads. */ }
            PWSTR roaming = nullptr;
            if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &roaming))) {
                try {
                    self.image = ReadPoster(std::filesystem::path(roaming) /
                        L"SilverPalaceLauncherGlobal/template/localization/en_US/assets/OB启动器底图-2560X1440_EN.jpg",self.scenery.directory,self.composite);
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
    return skin::Binding{UINT64_MAX, poster_width, atlas_height, box}.Region(texture);
}

// The store layout differs from the launcher, especially the seated pair.
// Preserve saved indices and API names while using independent focal points.
inline constexpr auto composite_headers = [] {
    auto result = std::to_array(headers);
    constexpr struct Shot { std::array<int,4> crop; Portrait portrait; } shots[] = {
        {{0,670,2560,1297},{}},       // Munin & Hugin
        {{804,789,1504,991},{1049,783}},
        {{1069,722,1769,915},{1314,719}},
        {{257,178,1420,538},{935,243}},
        {{733,0,2055,404},{1427,76}},
        {{0,27,2560,676},{}},           // Original panorama
        {{0,24,1068,336},{465,70}},
        {{1403,376,2012,550},{1596,358}},
        {{1422,622,2073,808},{1639,623}},
        {{1370,98,2560,434},{}},
        {{1846,144,2560,348},{2213,146}},
    };
    static_assert(std::size(shots)==result.size());
    for (size_t i=0;i<result.size();++i) {
        result[i].crop=shots[i].crop;
        result[i].portrait=shots[i].portrait;
    }
    return result;
}();

inline std::span<const Header> Catalog(bool composite) {
    return composite ? std::span<const Header>(composite_headers) : std::span<const Header>(headers);
}

template<bool Composite>
inline skin::Sprite Lookup(ImTextureID atlas,std::string_view id) {
    for (const auto& item : Catalog(Composite))
        if (id==item.id) return Region(atlas,item.crop);
    return {};
}

inline bool Composite(const skin::Skin& theme) {
    return theme.atlas_region==Lookup<true>;
}

inline std::span<const Header> Catalog(const skin::Skin& theme) {
    return Catalog(Composite(theme));
}

inline const Header* GroupScene(const skin::Sprite& art,bool composite=false) {
    const int x = int(art.begin.x*poster_width), y = int(art.begin.y*atlas_height);
    for (const auto& item : Catalog(composite))
        if (item.crop[0] == x && item.crop[1] == y && !item.portrait.x) return &item;
    return nullptr;
}

// The shared skin passes a sprite without its catalog index. Recover its
// source origin so the banner and its preview can follow the same portrait.
inline skin::Sprite FrameHeader(skin::Sprite art, float aspect,bool composite=false) {
    if (aspect<=0) return art;
    const int x=int(art.begin.x*poster_width), y=int(art.begin.y*atlas_height);
    for (const auto& item : Catalog(composite)) {
        if (item.crop[0]!=x || item.crop[1]!=y) continue;
        const int right=item.crop[2], bottom=item.crop[3];
        // The original wide Tinsley selection stays against the poster edge.
        if (std::string_view(item.id)=="tinsley") {
            const int span=std::clamp(int((bottom-y)*aspect+.5f),1,composite ? 1728 : 1395);
            return Region(art.texture,{poster_width-span,y,poster_width,bottom});
        }
        if (!item.portrait.x) {
            // Keep the bottom of the seated pose and Cinderella's bodice.
            // On narrow docks remove only the peripheral scenery.
            const bool pair = std::string_view(item.id)=="munin_hugin";
            const int center = composite ? (pair ? 1325 : 1250) : (x+right)/2;
            const int span = std::min(right-x,std::max(pair ? 1860 : 1390,int((bottom-y)*aspect+.5f)));
            const int left = std::clamp(center-span/2,x,right-span);
            if (!composite) return Region(art.texture,{left,y,left+span,bottom});
            const int rows=std::clamp(int(span/aspect+.5f),pair ? 610 : 620,panorama::height);
            const int top=pair ? bottom-rows : std::clamp(355-rows/2,0,panorama::height-rows);
            return Region(art.texture,{left,top,left+span,top+rows});
        }
        // Center the face in the visible illustration, accounting for the
        // title fade. Reduce the crop on both axes at the poster edges.
        const int focus=item.portrait.x+Portrait::width/2;
        constexpr float fraction=4.f/7.f;
        // Exclude the launch message from every fallback that crosses its rows.
        const int limit=composite ? 0 : (y<575 && bottom>450 ? 975 : banner_left);
        // Tinsley is near the edge. Slide her crop left instead of magnifying
        // a small patch of the poster to keep her exactly centered.
        const int max_span=std::string_view(item.id)=="tinsley_focus" ? poster_width-limit :
            std::min(int((focus-limit)/fraction),int((poster_width-focus)/(1.f-fraction)));
        const int span=std::clamp(int((bottom-y)*aspect+.5f),1,max_span);
        const int left=std::clamp(focus-int(span*fraction+.5f),limit,poster_width-span);
        if (span==max_span) {
            const int rows=std::clamp(int(span/aspect+.5f),1,bottom-y);
            const int top=std::clamp(item.portrait.y+Portrait::width/3-rows/2,y,bottom-rows);
            return Region(art.texture,{left,top,left+span,top+rows});
        }
        return Region(art.texture,{left,y,left+span,bottom});
    }
    return art;
}

inline void Illustrate(skin::Skin& theme, ImTextureID texture, int index = default_header,bool composite=false) {
    theme.sprites[skin::Wallpaper] = {};
    theme.atlas_region = composite ? Lookup<true> : Lookup<false>;
    if (index < 0 || index >= int(std::size(headers))) index = default_header;
    theme.panorama = Region(texture,Catalog(composite)[index].crop);
    theme.framed = true;
    theme.wordmark = Region(texture,logo);
    theme.trim = Region(texture,{4,trim_y+1,826,trim_y+trim_height-1});
    theme.caption = "E N H A N C E R";
}
} // namespace silverpalace::artwork
