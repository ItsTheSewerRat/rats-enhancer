// SPDX-License-Identifier: MIT
#pragma once
#include <rats/skin_type.hpp>
#include <cmath>
#include <cstring>

namespace wuwa::artwork {
namespace skin = rats::ui::skin;
using skin::Glyph;

struct Header { const char* name; const char* id; };
inline constexpr Header headers[]{
    {"Automatic", "automatic"}, {"Resonance", "resonance"}, {"Wuthering Waves", "library_panorama"},
    {"Rovers", "rovers"}, {"Montelli", "montelli"}, {"Black Shores", "black_shores"},
    {"Tides", "tides"}, {"Light", "light"},
    {"4.0 events", "events_40"}, {"4.0 landscapes", "landscapes_40"}, {"4.0 journey", "journey_40"},
    {"Loading screen", "loading_screen"}
};
inline constexpr int default_header = 0, first_live = 8;
inline constexpr int width = 1024, height = 224, footer = (first_live-1)*height;
inline constexpr int backdrop_top = footer+128, atlas_height = backdrop_top+height;

struct Icon { const char* name; skin::Slot slot; Glyph glyph; };
inline constexpr Icon icons[]{
    {"FightIconGuide", skin::Emblem, Glyph::Compass},
    {"FightIconPhoneSystem", skin::Tab, Glyph::Eye},
    {"FightIconPaizhao", skin::Action, Glyph::Camera},
    {"FightIconTime", skin::Track, Glyph::Sound}
};
// Slots here index the upload cache only. Never paint a square HUD icon as a button background.
inline constexpr skin::Slot scenes[]{skin::Banner, skin::Wallpaper, skin::Rail, skin::Section};
inline skin::Match Identify(std::string_view label, const skin::Image& image) {
    if (label.empty()) return {};
    auto leaf = label.substr(label.find_last_of("/\\") + 1);
    leaf = leaf.substr(0, leaf.find_first_of(".' ("));
    if (image.width == image.height && image.width >= 32 && image.width <= 512) {
        if (leaf.starts_with("SP_")) leaf.remove_prefix(3);
        else if (leaf.starts_with("T_")) leaf.remove_prefix(2);
        else return {};
        if (leaf.ends_with("_UI")) leaf.remove_suffix(3);
        for (const auto& icon : icons) if (leaf == icon.name) return {icon.slot,100};
    }
    if (image.width < 768 || image.width > 2560 || image.height < 320 ||
        image.width*2 < image.height*3 || image.width > image.height*3) return {};
    // Short leaf names are reused across patches. Require the complete preview directory.
    const bool phase_b = label.find("/Preview40B/") != label.npos;
    if (phase_b || label.find("/Preview40A/") != label.npos) {
        constexpr std::string_view prefixes[]{"T_ActivityBg_", "T_MapBg_", "T_JourneyBg"};
        for (size_t i = 0; i < std::size(prefixes); ++i) {
            const auto prefix = prefixes[i];
            if (leaf.starts_with(prefix) && leaf.size() == prefix.size()+2 &&
                leaf[prefix.size()] == '0' && leaf.back() >= '1' && leaf.back() <= '9')
                return {scenes[i],phase_b ? 100u : 90u};
        }
    }
    if (leaf == "T_Log_in_01_UI") return {scenes[3], 90};
    if (leaf.starts_with("T_Bgloading") && label.find("/BgCg/Loading/") != label.npos)
        return {scenes[3], 50};
    return {};
}

inline skin::Sprite Region(ImTextureID texture, std::array<int,4> box) {
    return skin::Binding{UINT64_MAX, width, atlas_height, box}.Region(texture);
}

struct Atlas {
    skin::Image image;
    skin::DisplayType type;
    std::array<bool,first_live> present{};
    bool cursor = false;
    bool logo = false;
    bool anna = false;
    uint8_t* Pixel(int x, int y) { return image.pixels.data() + image.pitch*y + x*4; }

    void Base() {
        image.id = UINT64_MAX;
        image.width = width;
        image.height = atlas_height;
        image.pitch = width*4;
        image.format = reshade::api::format::b8g8r8a8_unorm;
        image.pixels.resize(image.height*image.pitch);
        // A resonance trace and frequency ticks remain available without any launcher.
        for (int x=0; x<width; ++x) {
            const double t = (x - width*.54) / width;
            const double focus = std::exp(-t*t*10);
            const double a = 34*focus*(std::sin(t*16)+.45*std::sin(t*38));
            const double b = 23*focus*std::sin(t*23+1);
            const double tick = (x%56==0 ? 9 : 3);
            for (int y=0; y<height; ++y) {
                const double v = y-height*.5;
                const double light = std::max(0.,1.-std::abs(v-a)/72.)*focus;
                const double ribbon = std::clamp(1.3-std::abs(v-a),0.,1.)+
                                      .46*std::clamp(1.3-std::abs(v-b),0.,1.);
                const bool grid = x%14==0 && std::abs(v)<tick;
                const double stroke = std::min(1.,ribbon+(grid?.6:0.));
                auto* p = Pixel(x,y);
                p[0]=uint8_t(36+99*light+75*stroke);
                p[1]=uint8_t(22+77*light+135*stroke);
                p[2]=uint8_t(12+28*light+177*stroke);
                p[3]=255;
            }
        }
        // Keep the header opaque. Fade the panel copy to transparent at both
        // edges before upload so the window tint continues through the strip.
        for (int y=0; y<height; ++y) {
            const float t=std::min(1.f,std::min(y,height-1-y)/(height*.36f));
            const auto alpha=static_cast<uint8_t>(255.f*t*t*(3.f-2.f*t)+.5f);
            auto* row=Pixel(0,backdrop_top+y);
            std::memcpy(row,Pixel(0,y),image.pitch);
            for (int x=0; x<width; ++x) row[x*4+3]=alpha;
        }
        present[1]=true;
        // Typeset the game title from the private display atlas. Leave ReShade's fonts alone.
        type.Load(L"Segoe UI", L"Bahnschrift");
        if (type.atlas.pixels.empty()) return;
        constexpr std::string_view title = "WUTHERING WAVES";
        int pen = 256;
        for (char c : title) pen -= (type.faces[1].advance[c-32]+2)/2;
        for (char c : title) {
            const int index = c-32, advance = type.faces[1].advance[index];
            const int u = (index%32)*48, v = (index/32+3)*48;
            for (int y=0; y<48; ++y) for (int x=0; x<48; ++x) {
                const int dest = pen + x + advance/2 - 24;
                if (dest < 0 || dest >= 512) continue;
                auto* pixel = Pixel(dest,footer+40+y);
                pixel[0]=193; pixel[1]=228; pixel[2]=248;
                pixel[3]=std::max(pixel[3],type.atlas.pixels[(v+y)*type.atlas.pitch+(u+x)*4+3]);
            }
            pen+=advance+2;
        }
    }
    skin::Sprite Artwork(ImTextureID texture, int index) const {
        if (index<=0 || index>=first_live || !present[index]) return {};
        return Region(texture,{0,(index-1)*height,width,index*height});
    }
    void Illustrate(skin::Skin& theme, ImTextureID texture, int index,
                    const std::array<skin::Sprite,std::size(scenes)>& live) const {
        auto banner = Artwork(texture,index);
        if (index >= first_live && index < int(std::size(headers))) banner=live[index-first_live];
        if (!banner) {
            for (size_t i=0; i<3 && !banner; ++i) banner=live[i];
            if (!banner) banner=Artwork(texture,2);
            if (!banner) banner=live[3];
            for (int i=3; i<first_live && !banner; ++i) banner=Artwork(texture,i);
            if (!banner) banner=Artwork(texture,1);
        }
        theme.panorama=banner;
        theme.trim=Artwork(texture,1);
        theme.backdrop=Region(texture,{0,backdrop_top,width,atlas_height});
        theme.wordmark=logo ? Region(texture,{536,footer,766,footer+128}) :
                              Region(texture,{42,footer+38,470,footer+90});
        if (cursor) theme.tab_icons[size_t(Glyph::Input)]=Region(texture,{800,footer,896,footer+96});
        theme.framed=true;
        theme.caption="E N H A N C E R";
    }
};
} // namespace wuwa::artwork
