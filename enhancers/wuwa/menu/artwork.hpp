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
    {"Cantarella", "tides"}, {"Cartethyia", "light"},
    {"Homebound, Into Twilight, Scars and All (Anna & Lucielle)", "cast_40"},
    {"Homebound, Into Twilight, Scars and All (Split)", "cast_40_split"},
    {"Homebound, Into Twilight, Scars and All (Rovers)", "cast_40_rovers"},
    {"Homebound, Into Twilight, Scars and All", "homebound_40"}
};
inline constexpr int default_header=0, cast_header=8, split_header=9, rovers_header=10, news_header=11, header_count=int(std::size(headers));
inline constexpr bool CastHeader(int i) { return i==cast_header || i==split_header || i==rovers_header; }
inline constexpr bool ValidHeader(int i) { return i>=0 && i<header_count; }
inline constexpr int width = 1024, height = 320, cast_top = (cast_header-1)*height, news_top = cast_top+608;
inline constexpr int news_height=(width*622+960)/1920, footer=news_top+news_height;
inline constexpr int title_top=footer+128, cell=skin::Lettering::cell, columns=width/cell;
inline constexpr int title_rows=(95+columns-1)/columns;
inline constexpr int backdrop_top=title_top+title_rows*cell, atlas_height=backdrop_top+height;
inline constexpr int tracking=7;
inline int TitleGlyph(unsigned char c) {
    if (c<32 || c>126) return -1;
    return (c>='a' && c<='z' ? c-'a'+'A' : c)-32;
}
inline int TitleWidth(const skin::Lettering& face, std::string_view text) {
    int length=-tracking;
    for (unsigned char c : text) {
        const int index=TitleGlyph(c);
        if (index<0 || !face.advance[index]) return 0;
        length+=face.advance[index]+tracking;
    }
    return std::max(0,length);
}

struct Icon { const char* name; skin::Slot slot; Glyph glyph; std::string_view alternate{}; };
inline constexpr Icon icons[]{
    {"FuncIconSetup", skin::Emblem, Glyph::Compass, "FightIconGuide"},
    {"ComIconEye", skin::Tab, Glyph::Eye, "FightIconPhoneSystem"},
    {"ItemTabMenuIcon_Palette", skin::SelectedTab, Glyph::Display},
    {"FuncIconTime", skin::Track, Glyph::Sound, "FightIconTime"},
    {"ItemTabMenuIcon_Parameter", skin::Check, Glyph::Sliders},
    {"FuncIconPaizhao", skin::Action, Glyph::Camera, "FightIconPaizhao"},
    {"SETanjian", skin::HoverTab, Glyph::Input}
};
// Slots here index the upload cache only. Never paint a square HUD icon as a button background.
inline skin::Match Identify(std::string_view label, const skin::Image& image) {
    if (label.empty()) return {};
    if (label.starts_with("Texture2D ")) label.remove_prefix(10);
    auto leaf = label.substr(label.find_last_of("/\\") + 1);
    leaf = leaf.substr(0, leaf.find_first_of(".' ("));
    if (image.width == image.height && image.width >= 32 && image.width <= 512) {
        if (leaf.starts_with("SP_")) leaf.remove_prefix(3);
        else if (leaf.starts_with("T_")) leaf.remove_prefix(2);
        else return {};
        if (leaf.ends_with("_UI")) leaf.remove_suffix(3);
        for (const auto& icon : icons) {
            if (leaf == icon.name) return {icon.slot,100};
            if (!leaf.empty() && leaf == icon.alternate) return {icon.slot,80};
        }
    }
    return {};
}

inline skin::Sprite Region(ImTextureID texture, std::array<int,4> box) {
    return skin::Binding{UINT64_MAX, width, atlas_height, box}.Region(texture);
}

struct Atlas {
    skin::Image image;
    skin::DisplayType type;
    std::array<bool,header_count> present{};
    skin::Lettering title_face{};
    bool logo = false, signature = false;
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
        // Keep the faded resonance strip available to consumers of the overlay API.
        for (int y=0; y<height; ++y) {
            const float t=std::min(1.f,std::min(y,height-1-y)/(height*.36f));
            const auto alpha=static_cast<uint8_t>(255.f*t*t*(3.f-2.f*t)+.5f);
            auto* row=Pixel(0,backdrop_top+y);
            std::memcpy(row,Pixel(0,y),image.pitch);
            for (int x=0; x<width; ++x) row[x*4+3]=alpha;
        }
        present[1]=true;
        // Typeset the game title from the private display atlas. Leave ReShade's fonts alone.
        type.Load(L"Segoe UI Semibold", L"Trebuchet MS");
        if (type.atlas.pixels.empty()) return;
        const auto stamp=[&](const skin::DisplayType& font,std::string_view text,int center,int room,int tracking) {
            if (font.atlas.pixels.empty()) return false;
            const auto& advances=font.faces[1].advance;
            int length=-tracking;
            for (char c : text) {
                if (!advances[c-32]) return false;
                length+=advances[c-32]+tracking;
            }
            if (length>room) return false;
            int pen=center-length/2;
            for (char c : text) {
                const int index=c-32, advance=advances[index];
                const int u=(index%32)*48, v=(index/32+3)*48;
                for (int y=0;y<48;++y) for (int x=0;x<48;++x) {
                    const int dest=pen+x+advance/2-24;
                    if (dest<center-room/2 || dest>=center+room/2) continue;
                    auto* pixel=Pixel(dest,footer+40+y);
                    pixel[0]=214; pixel[1]=241; pixel[2]=255;
                    pixel[3]=std::max(pixel[3],font.atlas.pixels[(v+y)*font.atlas.pitch+(u+x)*4+3]);
                }
                pen+=advance+tracking;
            }
            return true;
        };
        stamp(type,"WUTHERING WAVES",256,428,2);
        skin::DisplayType lettering;
        lettering.Load(L"Segoe UI", L"Constantia");
        signature=stamp(lettering,"ENHANCER",896,256,tracking);
        if (!signature) return;
        // Reuse the signature font for dynamic tab names. Store the cells in
        // the existing texture so drawing a tab requires no new GPU resources.
        title_face=lettering.faces[1];
        for (int i=0;i<int(title_face.advance.size());++i) {
            const int u=i%skin::Lettering::columns*cell;
            const int v=(i/skin::Lettering::columns+skin::Lettering::rows)*cell;
            for (int y=0;y<cell;++y)
                std::memcpy(Pixel(i%columns*cell,title_top+i/columns*cell+y),
                            lettering.atlas.pixels.data()+(v+y)*lettering.atlas.pitch+u*4,cell*4);
        }
    }
    skin::Sprite Artwork(ImTextureID texture, int index) const {
        if (CastHeader(index)) index=cast_header;
        if (index<=0 || !ValidHeader(index) || !present[index]) return {};
        if (index==cast_header) return Region(texture,{0,cast_top,width,news_top});
        if (index==news_header) return Region(texture,{0,news_top,width,footer});
        return Region(texture,{0,(index-1)*height,width,index*height});
    }
    void Illustrate(skin::Skin& theme, ImTextureID texture, int index) const {
        auto banner=Artwork(texture,index);
        if (!banner) banner=Artwork(texture,news_header);
        if (!banner) banner=Artwork(texture,cast_header);
        theme.panorama=banner ? banner : Artwork(texture,1);
        theme.trim=Artwork(texture,1);
        theme.backdrop=Region(texture,{0,backdrop_top,width,atlas_height});
        theme.signature_face=title_face;
        theme.signature=signature ? Region(texture,{768,footer+40,1024,footer+88}) : skin::Sprite{};
        theme.wordmark=logo ? Region(texture,{536,footer,766,footer+128}) :
                              Region(texture,{42,footer+38,470,footer+90});
        theme.framed=true;
        theme.caption="E N H A N C E R";
    }
};
} // namespace wuwa::artwork
