// SPDX-License-Identifier: MIT
#pragma once
#include "launcher.hpp"
#include <rats/overlay.hpp>
#include <rats/widget_menu.hpp>
#include <cstdio>

namespace silverpalace::theme_ui {
namespace skin = rats::ui::skin;
inline constexpr ImVec4 ink{.034f,.046f,.10f,1}, lapis{.145f,.19f,.34f,1};
inline constexpr ImVec4 brass{.85f,.74f,.51f,1}, ivory{1.f,.91f,.69f,1}, silver{.81f,.84f,.93f,1};

inline ImU32 Color(ImVec4 tint, float opacity = 1.f) {
    tint.w *= opacity;
    return ImGui::GetColorU32(tint);
}

inline void Star(float x, float y, float radius, ImU32 color) {
    auto* list = ImGui::GetWindowDrawList();
    const float d = radius*.22f;
    for (float sign : {-1.f,1.f}) {
        list->AddTriangleFilled({x-radius*sign,y},{x,y-d},{x,y+d},color);
        list->AddTriangleFilled({x,y-radius*sign},{x-d,y},{x+d,y},color);
    }
}

inline skin::Sprite Layer(scenery::Layer layer) {
    return skin::current->Layer(layer);
}

inline skin::Sprite Backdrop(const skin::Skin& theme, int choice) {
    const int chosen = scenery::LandscapeIndex(choice);
    if (chosen >= 0)
        if (const auto art = theme.Layer(scenery::City + chosen)) return art;
    return theme.Layer(scenery::Sky);
}

inline void Seal(float x, float y, float r, float opacity, bool dial) {
    if (dial && r >= 65.f) {
        if (const auto rim = Layer(scenery::Rim)) {
            skin::Cover(rim,{x-r,y-r},{x+r,y+r},Color(ivory,opacity*.9f));
            return;
        }
    }
    const auto texture = skin::current->panorama.texture;
    if (!texture) {
        ImGui::GetWindowDrawList()->AddCircle({x,y},r,Color(brass,opacity));
        if (dial) {
            auto* list = ImGui::GetWindowDrawList();
            list->AddCircle({x,y},r*.90f,Color(brass,opacity*.72f));
            for (int i = 0; i < 12; ++i) {
                const float a = i*.523599f;
                list->AddCircleFilled({x+r*.95f*std::cos(a),y+r*.95f*std::sin(a)},1.5f,Color(ivory,opacity));
            }
        } else Star(x,y,r*.9f,Color(ivory,opacity));
        return;
    }
    const auto art = artwork::Region(texture,dial ? artwork::dial.crop : artwork::star.crop);
    skin::Cover(art,{x-r,y-r},{x+r,y+r},Color(dial ? brass : ivory,opacity));
}

// Keep the original ImGui text for arbitrary user content and non-Latin labels.
inline void Caption(const char* label, ImVec2 origin, float width, float size, ImU32 color, bool centered = true) {
    if (width <= 0) return;
    const skin::Label title(label,true,size);
    if (title.Fits(width)) {
        title.Draw(origin.x+(centered ? (width-title.width)*.5f : 0),origin.y,color);
        return;
    }
    const auto text = ImGui::CalcTextSize(label,nullptr,true);
    auto* list = ImGui::GetWindowDrawList();
    const float x = origin.x+(centered ? std::max(0.f,(width-text.x)*.5f) : 0.f);
    list->PushClipRect({origin.x,origin.y-text.y},{origin.x+width,origin.y+text.y},true);
    list->AddText({x,origin.y-text.y*.5f},color,label,std::strstr(label,"##"));
    list->PopClipRect();
}

// Meet the illustration at the same solid color as the title plate, then
// gradually reveal it with a smooth fade at both ends.
inline void FadeToArt(ImVec2 p, ImVec2 q, ImVec4 plate) {
    auto* list = ImGui::GetWindowDrawList();
    auto left = Color(plate);
    for (int i = 1; i <= 8; ++i) {
        const float t = i/8.f;
        const auto right = Color(plate,1.f-t*t*(3.f-2.f*t));
        list->AddRectFilledMultiColor({std::lerp(p.x,q.x,t-.125f),p.y},{std::lerp(p.x,q.x,t),q.y},
                                      left,right,right,left);
        left = right;
    }
}

inline void DrawHeader(skin::Sprite panorama, ImVec2 p, ImVec2 bounds, float em, const char* version, const char* page) {
    const auto& theme = *skin::current;
    const float w = bounds.x, h = bounds.y;
    const bool compact = w < em*29;
    const ImVec2 q{p.x+w,p.y+h};
    auto* list = ImGui::GetWindowDrawList();
    list->PushClipRect(p,q,true);
    const float width = panorama ? std::min(w*(compact ? .55f : .385f),em*23.f) : w;
    const float cx = p.x+width*.5f;
    const auto dark = Color(ink);
    // One plate and one mask for all artwork. The crop can change only UVs.
    if (panorama) {
        const float start = p.x+width*.72f;
        const float span = q.x-start;
        const float bottom = q.y-4.f;
        const auto glow = Color(skin::Blend(ink,lapis,.47f));
        list->AddRectFilledMultiColor(p,{start,q.y},glow,dark,dark,glow);
        const auto art = artwork::FrameHeader(panorama,span/(bottom-p.y),artwork::Composite(theme));
        list->AddImage(art.texture,{start,p.y},{q.x,bottom},art.begin,art.end);
        FadeToArt({start,p.y},{start+std::min(width*.54f,span*.52f),q.y},ink);
    } else list->AddRectFilledMultiColor(p,q,dark,Color(lapis),dark,Color(lapis));
    list->AddRectFilledMultiColor(p,{q.x,p.y+h*.19f},Color(ink,.38f),Color(ink,.38f),0,0);
    Seal(panorama ? cx : p.x-h*.13f,p.y+h*.55f,h*.99f,panorama ? .21f : .54f,true);
    Seal(q.x+h*.13f,p.y+h*.26f,h*.98f,.25f,true);
    const float logo_width = std::min(width*.79f,h*1.78f);
    const float cy = p.y+h*.38f;
    if (theme.wordmark && theme.wordmark.aspect > 0.f) {
        const float dx = logo_width*.5f, dy = dx/theme.wordmark.aspect;
        skin::Cover(theme.wordmark,{cx-dx+1,cy-dy+2},{cx+dx+1,cy+dy+2},dark);
        skin::Cover(theme.wordmark,{cx-dx,cy-dy},{cx+dx,cy+dy},Color({1,.985f,.9f,1}));
    } else Caption("Silver Palace",{p.x,cy},width,em*1.54f,Color(ivory));
    const float sub_y = p.y+h*.63f;
    const auto* caption = page ? page : compact ? "Enhancer" : "E N H A N C E R";
    const float available = width*.86f, size = std::min(em*1.07f,h*.14f);
    // Keep host page names in the same display face as the Enhancer.
    // Fit long captions before falling back to ReShade for unsupported glyphs.
    const skin::Label title(caption,true,size);
    const float fitted = title.width > available ? std::max(size*.8f,size*(available-1.f)/title.width) : size;
    Caption(caption,{p.x+width*.07f,sub_y},available,fitted,Color(ivory));
    if (compact && !page && version) {
        Caption(version,{p.x,p.y+h*.84f},width,em*.74f,Color(silver));
    }
    if (!page && !compact && version) {
        const float y = p.y+h*.813f;
        Caption(version,{p.x,y},width,em*.86f,Color(silver));
        for (float s : {-1.f,1.f}) {
            list->AddLine({cx+s*em*2.f,y},{cx+s*logo_width*.39f,y},Color(brass,.67f));
            Star(cx+s*logo_width*.4f,y,em*.22f,Color(ivory));
        }
    }
    const float edge = q.y-3.f;
    list->AddRectFilled({p.x,edge-1.f},q,dark);
    list->AddLine({p.x,edge},{q.x,edge},Color(brass,.84f));
    list->AddLine({p.x,edge+2},{q.x,edge+2},Color(brass,.37f));
    for (float s : {-1.f,1.f}) {
        const float x = s>0 ? p.x : q.x;
        const float d = h*.093f;
        const auto gold = Color(ivory,.76f);
        list->AddLine({x+s*4,p.y+h*.53f},{x+s*4,p.y+d+4},gold);
        list->AddLine({x+s*4,p.y+d+4},{x+s*(4+d),p.y+4},gold);
        list->AddLine({x+s*(4+d),p.y+4},{x+s*(4+3*d),p.y+4},gold);
        Star(x+s*(4+3*d),p.y+4,h*.036f,gold);
    }
    list->PopClipRect();
}

inline ImVec2 HeaderSize(float width, float em) {
    return {width,std::clamp(width*.172f,em*4.8f,em*9.5f)};
}

inline bool Header(const char* version, const char* page) {
    const float em = ImGui::GetFontSize(), w = ImGui::GetContentRegionAvail().x;
    if (w < em*12) return false;
    const auto p = ImGui::GetCursorScreenPos();
    const auto size = HeaderSize(w,em);
    ImGui::Dummy(size);
    if (ImGui::IsItemVisible()) DrawHeader(skin::current->panorama,p,size,em,version,page);
    return true;
}

// Keep the fine engraving at the native aspect ratio even on short tabs.
inline void Gilding(ImVec2 p, ImVec2 q, float opacity) {
    if (const auto art = Layer(scenery::Mural))
        skin::Cover(art,p,q,Color({1.f,.92f,.8f,1},opacity));
}

inline void NightSky(ImVec2 p, ImVec2 q, bool preview) {
    auto* list = ImGui::GetWindowDrawList();
    const float w = q.x-p.x, h = q.y-p.y;
    const auto sky = Layer(scenery::Sky);
    const auto blue = Color({.045f,.13f,.32f,1},preview ? 1.f : .64f);
    list->AddRectFilledMultiColor(p,q,Color(ink,.3f),Color(lapis,.44f),blue,Color(ink,.38f));
    if (sky) skin::Cover(sky,p,q,Color({1,1,1,1},preview ? .92f : .52f));
    const auto cloud = [&](scenery::Layer layer, float width, bool right) {
        const auto art = Layer(layer);
        if (!art) return;
        const float span = std::min(w*width,h*.85f*art.aspect);
        const float x = right ? q.x-span : p.x;
        const float bottom = q.y+span*.045f;
        skin::Cover(art,{x,bottom-span/art.aspect},{x+span,bottom},Color({1,1,1,1},preview ? 1.f : .86f));
    };
    const float radius = std::min({w*.272f,h*.287f,318.f});
    const float cx = q.x-radius*(preview ? 1.08f : .67f);
    const float cy = q.y-h*(preview ? .57f : .363f);
    const auto circle = [&](scenery::Layer layer, float scale, float strength) {
        const auto art = Layer(layer);
        if (!art) return;
        const float r = radius*scale;
        skin::Cover(art,{cx-r,cy-r},{cx+r,cy+r},Color({1,1,1,1},strength));
    };
    circle(scenery::Moon,1.f,.9f);
    circle(scenery::Dial,.98f,preview ? .50f : .29f);
    circle(scenery::Rim,1.05f,preview ? .74f : .32f);
    if (!Layer(scenery::Dial) && !Layer(scenery::Rim)) Seal(cx,cy,radius,.16f,true);
    if (const auto pendant = Layer(scenery::Pendant)) {
        const float dx = radius*.46f, dy = dx/pendant.aspect;
        skin::Cover(pendant,{cx-dx,cy-dy*.81f},{cx+dx,cy+dy*1.19f},Color(ivory,preview ? .93f : .57f));
    }
    cloud(scenery::LeftCloud,.74f,false);
    cloud(scenery::RightCloud,.45f,true);
    if (const auto flock = Layer(scenery::Birds)) {
        const float span = std::min({w*.49f,h*.89f,585.f});
        const float x = p.x+w*.22f, y = q.y-h*.245f;
        skin::Cover(flock,{x,y},{x+span,y+span/flock.aspect},Color(silver,.91f));
    }
    cloud(scenery::LeftMist,.59f,false);
    cloud(scenery::RightMist,.54f,true);
    // Keep the content column quiet. The thumbnail has no controls over it.
    if (!preview) {
        const auto dark = Color(ink,.68f);
        list->AddRectFilledMultiColor(p,q,dark,Color(ink,.26f),Color(ink,.16f),Color(ink,.31f));
    }
    const float unit = std::min(w,h);
    for (const auto point : {ImVec2{.13f,.84f},ImVec2{.33f,.92f},ImVec2{.78f,.42f},ImVec2{.93f,.73f},
                             ImVec2{.65f,.81f},ImVec2{.55f,.52f},ImVec2{.09f,.48f}}) {
        Star(p.x+w*point.x,p.y+h*point.y,std::clamp(unit*.005f,1.7f,5.f),Color(ivory,preview ? .93f : .48f));
    }
}

inline bool Surface(skin::Slot slot, ImVec2 p, ImVec2 q) {
    const auto& theme = *skin::current;
    const float w = q.x-p.x, h = q.y-p.y;
    if (w <= 0 || h <= 0) return true;
    const auto& sprite = theme.sprites[slot];
    auto* list = ImGui::GetWindowDrawList();
    if (slot == skin::Wallpaper) {
        list->PushClipRect(p,q,true);
        const bool full = theme.backdrop && theme.backdrop.texture != theme.panorama.texture &&
                          (theme.layers.empty() || theme.backdrop.texture != theme.layers[scenery::Sky].texture);
        // The sky already has three full-panel layers. Balance the lighter
        // compositions against it so the game only shows faintly through.
        if (full) {
            list->AddRectFilled(p,q,Color(ink,.24f));
            skin::Cover(theme.backdrop,p,q,Color({1.f,1.f,1.f,1.f},.53f));
            list->AddRectFilledMultiColor(p,q,Color(ink,.87f),Color(ink,.78f),Color(ink,.26f),Color(ink,.52f));
        } else {
            if (!Layer(scenery::Sky)) list->AddRectFilled(p,q,Color(ink,.52f));
            NightSky(p,q,false);
        }
        list->PopClipRect();
        return true;
    }
    if (slot == skin::Row || slot == skin::HoverRow) {
        const bool hover = slot == skin::HoverRow;
        const auto left = Color(lapis,hover ? .96f : .57f);
        const auto right = Color(ink,hover ? .72f : .55f);
        list->AddRectFilledMultiColor(p,q,left,right,right,left);
        if (sprite) skin::FrameSprite(sprite,p,q,Color(silver,.36f));
        list->AddLine({p.x,q.y-1},{q.x,q.y-1},Color(silver,hover ? .42f : .14f));
        if (hover) list->AddRectFilled(p,{p.x+2,q.y},Color(brass));
        return true;
    }
    if (slot == skin::Action || slot == skin::Tab || slot == skin::SelectedTab ||
        slot == skin::HoverTab || slot == skin::HoverAction) {
        const bool selected = slot == skin::SelectedTab;
        const bool action = slot == skin::Action || slot == skin::HoverAction;
        const float round = action ? h*.46f : 1.f;
        list->AddRectFilled(p,q,Color(selected ? ImVec4{.39f,.32f,.22f,1.f} : ink,.94f),round);
        if (sprite) skin::FrameSprite(sprite,p,q,Color(silver,.47f));
        list->AddRect(p,q,Color(selected ? ivory : brass, selected ? 1.f : .66f),round);
        if (selected) {
            list->AddLine({p.x,q.y-2},{q.x,q.y-2},Color(ivory),2.f);
            if (w > h*4) {
                for (float x : {p.x+h*.35f,q.x-h*.35f}) Star(x,p.y+h*.5f,h*.12f,Color(ivory));
            }
        }
        return true;
    }
    return false;
}

// Lay out the small amount of explanatory copy in the same face as settings.
// Leave arbitrary game strings and long unbreakable tokens to ReShade.
struct Paragraph {
    const char* text;
    float width, size, height;
    char lines[512];
    int count = 0;

    Paragraph(const char* body, float available, float em)
        : text(body), width(std::max(available,1.f)), size(em), height(0) {
        const auto fallback = [&] {
            count = 0;
            height = ImGui::CalcTextSize(text,nullptr,false,width).y;
        };
        const auto bytes = std::strlen(text)+1;
        if (!skin::current->letters || bytes > sizeof(lines) || std::strstr(text,"##")) {
            fallback();
            return;
        }
        std::memcpy(lines,text,bytes);
        const auto& face = skin::current->faces[0];
        for (char* start = lines; *start;) {
            char* space = nullptr;
            float length = 0;
            char* end = start;
            for (; *end; ++end) {
                if (*end < 32 || *end > 126 || !face.advance[*end-32]) { fallback(); return; }
                if (*end == ' ') space = end;
                length += face.advance[*end-32]*(size/36.f);
                if (length > width) {
                    if (!space || start == space) { fallback(); return; }
                    *space = 0;
                    end = space+1;
                    break;
                }
            }
            start = end;
            ++count;
        }
        height = count*size*1.22f;
    }

    void Draw(ImVec2 p, ImU32 color) const {
        if (!count) {
            ImGui::GetWindowDrawList()->AddText(nullptr,ImGui::GetFontSize(),p,color,text,nullptr,width);
            return;
        }
        const char* next = lines;
        for (int i = 0; i < count; ++i) {
            skin::Label(next,false,size).Draw(p.x,p.y+(i+.5f)*size*1.22f,color);
            next += std::strlen(next)+1;
        }
    }
};

inline void Status(const char* message) {
    if (!message || !*message) return;
    const auto p = ImGui::GetCursorScreenPos();
    const float em = ImGui::GetFontSize(), w = std::max(1.f,ImGui::GetContentRegionAvail().x);
    const float inset = w > em*7 ? 1.65f*em : 0;
    const Paragraph body(message,w-inset,em*.94f);
    ImGui::Dummy({w,body.height+.28f*em});
    if (!ImGui::IsItemVisible()) return;
    if (inset) {
        const float x = p.x+.86f*em, y = p.y+.72f*em;
        skin::Diamond(ImGui::GetWindowDrawList(),x,y,em*.222f,Color(brass,.9f));
        Star(x,y,em*.115f,Color(ivory));
    }
    body.Draw({p.x+inset,p.y+em*.14f},Color(silver));
}

// Make role descriptions visible without relying on tooltips. The badge
// identifies a game text role, never a sample of the user's chosen font.
inline void FontRole(int index, const char* title, float width) {
    constexpr const char* tags[]{"I","II","III","IV"};
    constexpr const char* uses[]{"HUD, menus and quests", "Headings and dialogue", "Ornamental lettering", "Clocks, clues and prices"};
    const float em = ImGui::GetFontSize(), h = em*3.4f;
    const auto p = ImGui::GetCursorScreenPos();
    const float x = p.x+em*1.52f, y = p.y+h*.5f;
    const float left = p.x+em*3.1f, w = width-3.1f*em;
    skin::SettingRow(h);
    ImGui::Dummy({width,h});
    if (ImGui::IsItemVisible()) {
        auto* list = ImGui::GetWindowDrawList();
        list->AddCircleFilled({x,y},em*1.06f,Color(ink),32);
        list->AddCircle({x,y},em*.97f,Color(brass),32);
        Star(x,y-em*.97f,em*.22f,Color(ivory));
        Caption(tags[index],{x-em,y},em*2,em,Color(ivory));
        Caption(title,{left,y-em*.58f},w,em*1.13f,Color(ivory),false);
        const skin::Label hint(uses[index],false,em*.89f);
        if (hint.Fits(w)) hint.Draw(left,y+em*.63f,Color(silver));
        else Caption(uses[index],{left,y+em*.63f},w,em*.89f,Color(silver),false);
    }
    ImGui::SameLine(0,0);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY()+(h-ImGui::GetFrameHeight())*.5f);
}

// Moonlit Sky is composed directly. An empty texture reserves a loading screen's
// place until the game supplies it, so the order and click targets never shift.
inline bool ArtworkCard(const char* name, const skin::Sprite* art, ImVec2 picture, bool selected, bool portrait = false) {
    const float em = ImGui::GetFontSize();
    const bool compact = !portrait && picture.x < em*4.8f;
    const ImVec2 size{picture.x,picture.y+(compact ? 0.f : em*(portrait ? 1.94f : 1.52f))};
    const auto p = ImGui::GetCursorScreenPos();
    const bool clicked = ImGui::InvisibleButton(name,size,ImGuiButtonFlags_EnableNav);
    if (!ImGui::IsItemVisible()) return clicked;
    auto* list = ImGui::GetWindowDrawList();
    const bool bright = selected || ImGui::IsItemHovered() || ImGui::IsItemFocused();
    const auto edge = Color(bright ? ivory : silver,selected ? 1.f : .53f);
    const auto dark = Color(ink);
    const ImVec2 q{p.x+size.x,p.y+size.y};
    const float y = p.y+picture.y;
    list->AddRectFilled(p,q,dark);
    if (!art) {
        list->PushClipRect(p,{q.x,y},true);
        NightSky(p,{q.x,y},true);
        list->PopClipRect();
    } else if (*art) {
        const auto tint = Color(bright ? ImVec4{1,1,1,1} : silver);
        if (artwork::GroupScene(*art,artwork::Composite(*skin::current))) {
            const auto view = artwork::FrameHeader(*art,picture.x/picture.y,artwork::Composite(*skin::current));
            list->AddImage(view.texture,p,{q.x,y},view.begin,view.end,tint);
        } else skin::Cover(*art,p,{q.x,y},tint);
    } else {
        const auto wash = Color(lapis,.83f);
        list->AddRectFilledMultiColor(p,{q.x,y},wash,wash,dark,dark);
        Seal(p.x+size.x*.5f,(p.y+y)*.5f,std::min(size.x,y-p.y)*.32f,.48f,true);
    }
    const float fade = std::min((y-p.y)*.65f,portrait ? em*2.6f : em*.7f);
    list->AddRectFilledMultiColor({p.x,y-fade},{q.x,y},0,0,dark,dark);
    if (portrait) {
        const float cx = p.x+size.x*.5f;
        const auto gold = Color(brass,bright ? .95f : .6f);
        for (float sign : {-1.f,1.f}) {
            const float x = cx+sign*(size.x*.5f-5.f);
            list->AddLine({x,q.y-5},{x,q.y-em*.88f},gold);
            list->AddLine({x,q.y-5},{x-sign*em*.62f,q.y-5},gold);
            list->AddLine({cx+sign*em*.48f,y},{cx+sign*size.x*.34f,y},gold);
        }
        Star(cx,y,em*.36f,Color(ivory));
        Caption(name,{p.x+5,y+em*.96f},size.x-10,em*1.1f,Color(ivory));
    } else if (!compact) {
        if (selected) list->AddRectFilled({p.x,y},q,Color({.26f,.22f,.17f,1}));
        Caption(name,{p.x+3,y+em*.73f},size.x-6,std::min(em,size.x*.16f),Color(bright ? ivory : silver));
    }
    list->AddRect(p,q,edge,0,0,selected ? 2.f : 1.f);
    if (selected) {
        const float unit = std::min(em,size.x*.32f);
        const float x = q.x-unit*.88f, top = p.y+unit*.91f;
        list->AddCircleFilled({x,top},unit*.66f,dark,20);
        list->AddCircle({x,top},unit*.66f,edge,20);
        Star(x,top,unit*.49f,edge);
    }
    if ((!art || !*art || compact) && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
        if (art && !*art) ImGui::SetTooltip("%s\nWaiting for the game to load this artwork.",name);
        else if (compact) ImGui::SetTooltip("%s",name);
        else if (!art) ImGui::SetTooltip("An original composition using Silver Palace artwork.");
    }
    return clicked;
}

inline int BackgroundGallery(int choice) {
    constexpr int count = 1+int(std::size(scenery::landscapes));
    const float em = ImGui::GetFontSize(), w = ImGui::GetContentRegionAvail().x;
    const float gap = std::clamp(std::floor(w*.009f),1.f,std::ceil(em*.47f));
    const float width = std::max(1.f,std::floor((w-gap*(count-1))/count));
    const ImVec2 size{width,std::clamp(width*.56f,em*2.f,em*7.f)};
    ImGui::PushID("##background");
    if (ArtworkCard("Moonlit Sky",nullptr,size,choice == 0)) choice = 0;
    for (int i = 0; i < count-1; ++i) {
        ImGui::SameLine(0,gap);
        const auto art = Layer(static_cast<scenery::Layer>(scenery::City+i));
        const int id = scenery::first_landscape+i;
        if (ArtworkCard(scenery::landscapes[i],&art,size,choice == id)) choice = id;
    }
    ImGui::PopID();
    return choice;
}

inline int HeaderGallery(int choice) {
    const auto texture = skin::current->panorama.texture;
    const float em = ImGui::GetFontSize(), w = ImGui::GetContentRegionAvail().x;
    const float gap = em*.47f;
    // Keep panoramic compositions wide and give each solo header a face card.
    // Preview the actual banner crop without changing the saved selection.
    for (bool portraits : {false,true}) {
        const int columns = portraits ? (w >= em*32 ? 4 : w >= em*15 ? 2 : 1) : (w >= em*32 ? 3 : 1);
        const float width = std::max(1.f,std::floor((w-gap*(columns-1))/columns));
        const float height = portraits ? std::min(width*.68f,em*9.f) : std::clamp(width*.29f,em*2.8f,em*5.3f);
        int shown = 0;
        for (int i = 0; i < int(std::size(artwork::headers)); ++i) {
            const auto& item = artwork::Catalog(*skin::current)[i];
            if (bool(item.portrait.x) != portraits) continue;
            if (shown++ % columns) ImGui::SameLine(0,gap);
            const auto art = artwork::Region(texture,portraits ? item.portrait.Crop(width/height) : item.crop);
            if (ArtworkCard(item.name,&art,{width,height},choice == i,portraits)) choice = i;
            if (!ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) continue;
            const float scale = std::min(1.f,em*27.f/w);
            const auto size = HeaderSize(w*scale,em*scale);
            const auto top = ImGui::GetItemRectMin(), bottom = ImGui::GetItemRectMax();
            const auto padding = ImGui::GetStyle().WindowPadding;
            const auto screen = ImGui::GetIO().DisplaySize;
            const float span = size.x+2*padding.x, space = size.y+2*padding.y+gap;
            // Leave both the hovered portrait and its name visible.
            if (top.y >= space || bottom.y+space <= screen.y) {
                const float x = std::clamp((top.x+bottom.x-span)*.5f,0.f,std::max(0.f,screen.x-span));
                ImGui::SetNextWindowPos({x,top.y >= space ? top.y-space : bottom.y+gap});
            }
            if (ImGui::BeginTooltip()) {
                const auto p = ImGui::GetCursorScreenPos();
                ImGui::Dummy(size);
                DrawHeader(artwork::Region(texture,item.crop),p,size,em*scale,nullptr,item.name);
                ImGui::EndTooltip();
            }
        }
    }
    return choice;
}

inline bool Search(const char* id, const char* hint, char* buffer, size_t capacity) {
    const auto p = ImGui::GetCursorScreenPos();
    const float h = ImGui::GetFrameHeight(), w = ImGui::CalcItemWidth();
    if (w < h*4) {
        ImGui::PushStyleColor(ImGuiCol_NavCursor,ivory);
        const bool changed = ImGui::InputTextWithHint(id,hint,buffer,capacity);
        ImGui::PopStyleColor();
        return changed;
    }
    const float y = p.y+h*.5f;
    const ImVec2 q{p.x+w,p.y+h};
    const bool visible = ImGui::IsRectVisible(p,q);
    auto* list = ImGui::GetWindowDrawList();
    if (visible) {
        list->AddRectFilled(p,q,Color(ink,.84f),h*.46f);
        const float x = p.x+h*.61f;
        list->AddCircle({x,y-h*.045f},h*.18f,Color(ivory),20,1.35f);
        list->AddLine({x+h*.11f,y+h*.09f},{x+h*.27f,y+h*.25f},Color(ivory),1.6f);
    }
    const float start = ImGui::GetCursorPosX();
    ImGui::BeginGroup();
    ImGui::SetCursorPosX(start+h);
    ImGui::SetNextItemWidth(w-h*2);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize,0.f);
    ImGui::PushStyleColor(ImGuiCol_FrameBg,0u);
    // The full search field owns the focus ring, including on popup autofocus.
    ImGui::PushStyleColor(ImGuiCol_NavCursor,0u);
    bool changed = ImGui::InputTextWithHint(id,hint,buffer,capacity);
    const bool active = ImGui::IsItemActive() || ImGui::IsItemFocused();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar();
    ImGui::SameLine(0,0);
    if (*buffer) {
        ImGui::PushID(id);
        if (ImGui::InvisibleButton("##clear",{h,h},ImGuiButtonFlags_EnableNav)) { *buffer = 0; changed = true; }
        if (visible) {
            const auto color = Color(ImGui::IsItemHovered() ? ivory : silver);
            const float x = q.x-h*.57f;
            for (float d : {-h*.15f,h*.15f}) list->AddLine({x-d,y-h*.15f},{x+d,y+h*.15f},color,1.5f);
        }
        ImGui::PopID();
    } else ImGui::Dummy({h,h});
    ImGui::EndGroup();
    if (visible) list->AddRect(p,q,active ? Color(ivory) : Color(brass,.45f),h*.46f,0,active ? 1.5f : 1.f);
    return changed;
}

// Use the original game icon when supplied, with line art for the remaining tabs.
inline void Crest(skin::Glyph glyph, float x, float y, float r, ImVec4 tint) {
    auto* list = ImGui::GetWindowDrawList();
    const auto c = Color(tint);
    const float stroke = std::max(1.2f,r*.123f);
    const auto pt = [=](float u,float v) { return ImVec2{x+u*r,y+v*r}; };
    if (size_t(glyph) < skin::current->tab_icons.size() && skin::current->tab_icons[size_t(glyph)]) {
        skin::TabIcon(glyph,x,y,r,1.f,&tint);
    } else if (glyph == skin::Glyph::Compass) {
        list->AddCircle({x,y},r*.77f,c,32,stroke);
        Star(x,y,r*1.17f,c);
        list->AddCircleFilled({x,y},r*.23f,Color(ink),16);
        skin::Diamond(list,x,y,r*.2f,c);
    } else if (glyph == skin::Glyph::Eye) {
        for (float s : {-1.f,1.f}) {
            list->AddBezierQuadratic(pt(-1,0),pt(0,1.26f*s),pt(1,0),c,stroke);
            list->AddLine(pt(s*.63f,-.41f),pt(s*.8f,-.7f),c,stroke);
        }
        list->AddCircleFilled({x,y},r*.44f,c,24);
        Star(x,y,r*.38f,Color(ink));
        Star(x,y-r*.79f,r*.23f,c);
    } else if (glyph == skin::Glyph::Camera) {
        list->AddRect(pt(-1,-.58f),pt(1,.76f),c,r*.14f,0,stroke);
        list->AddLine(pt(-.69f,-.81f),pt(.05f,-.81f),c,stroke);
        list->AddCircle(pt(-.06f,.09f),r*.44f,c,24,stroke);
        Star(x+r*.75f,y-r*.6f,r*.46f,c);
    } else if (glyph == skin::Glyph::Dialogue) {
        const ImVec2 bubble[]{pt(-.92f,-.74f),pt(.92f,-.74f),pt(.92f,.50f),pt(-.05f,.50f),
                              pt(-.53f,.91f),pt(-.53f,.50f),pt(-.92f,.50f)};
        list->AddPolyline(bubble,IM_ARRAYSIZE(bubble),c,ImDrawFlags_Closed,stroke);
        for (int i = -1; i <= 1; ++i) skin::Diamond(list,x+i*r*.46f,y-r*.12f,r*.15f,c);
    } else if (glyph == skin::Glyph::Sound) {
        const ImVec2 speaker[]{pt(-.96f,-.31f),pt(-.55f,-.31f),pt(.02f,-.82f),
                               pt(.02f,.82f),pt(-.55f,.31f),pt(-.96f,.31f)};
        list->AddPolyline(speaker,IM_ARRAYSIZE(speaker),c,ImDrawFlags_Closed,stroke);
        for (float d : {.45f,.86f})
            list->AddBezierQuadratic(pt(d*.76f,-d*.78f),pt(d*1.48f,0),pt(d*.76f,d*.78f),c,stroke);
    } else if (glyph == skin::Glyph::Sliders) {
        for (int i = -1; i <= 1; ++i) {
            const float dx = i*.64f;
            list->AddLine(pt(dx,-.86f),pt(dx,.86f),c,stroke);
            const auto v = pt(dx,i ? .29f : -.34f);
            list->AddCircleFilled(v,r*.23f,Color(ink),12);
            skin::Diamond(list,v.x,v.y,r*.25f,c);
        }
    } else skin::TabIcon(glyph,x,y,r,1.f,&tint);
}

// Crop a landmark from the cached scenery for each category. Coordinates
// are the focal point and width as fractions of the original painting.
struct Illustration {
    skin::Glyph icon;
    scenery::Layer scene;
    float x = .5f, y = .5f, width = 1.f;
    const char* symbol = nullptr;
};
namespace illustrations {
inline constexpr Illustration Hud{skin::Glyph::Eye,scenery::City,.65f,.31f,.70f};
inline constexpr Illustration Menus{skin::Glyph::Compass,scenery::City,.56f,.53f,.86f};
inline constexpr Illustration Fonts{skin::Glyph::None,scenery::Rooftops,.58f,.39f,.39f,"Aa"};
inline constexpr Illustration Appearance{skin::Glyph::Compass,scenery::Sky};
inline constexpr Illustration WorldLabels{skin::Glyph::Dialogue,scenery::Alley,.46f,.57f,.44f};
inline constexpr Illustration View{skin::Glyph::Camera,scenery::Rooftops,.50f,.26f,.96f};
inline constexpr Illustration Dynamic{skin::Glyph::Compass,scenery::City,.47f,.87f,.82f};
inline constexpr Illustration Effects{skin::Glyph::Eye,scenery::Tower};
inline constexpr Illustration Photo{skin::Glyph::Camera,scenery::Rooftops};
inline constexpr Illustration Lines{skin::Glyph::Sound,scenery::City,.21f,.865f,.41f};
inline constexpr Illustration Replies{skin::Glyph::Dialogue,scenery::Tower,.60f,.861f,.47f};
inline constexpr Illustration Mixer{skin::Glyph::Sound,scenery::Tower,.34f,.84f,.55f};
inline constexpr Illustration Speakers{skin::Glyph::Sliders,scenery::Tower,.31f,.57f,.61f};
inline constexpr Illustration Mix{skin::Glyph::Sound,scenery::Tower,.42f,.34f,.78f};
inline constexpr Illustration Saved{skin::Glyph::Sliders,scenery::City,.38f,.34f,.54f};
inline constexpr Illustration Commands{skin::Glyph::None,scenery::Rooftops,.56f,.72f,.55f,">_"};
inline constexpr Illustration Presets{skin::Glyph::Sliders,scenery::Rooftops,.48f,.38f,.86f};
inline constexpr Illustration Hdr{skin::Glyph::Display,scenery::Tower,.44f,.14f,.72f};
inline constexpr Illustration Alteria{skin::Glyph::Sliders,scenery::City,.48f,.20f,.75f};
inline constexpr Illustration Browser{skin::Glyph::Eye,scenery::Alley,.54f,.34f,.63f};
struct Category { const char* id; Illustration art; };
inline constexpr Category categories[]{
    {"category_hud",Hud},{"category_menus",Menus},{"category_fonts",Fonts},{"category_appearance",Appearance},
    {"category_world_labels",WorldLabels},{"category_camera",View},{"category_dynamic",Dynamic},
    {"category_effects",Effects},{"category_photo",Photo},{"category_lines",Lines},{"category_replies",Replies},
    {"category_mixer",Mixer},{"category_speakers",Speakers},{"category_global_mix",Mix},{"category_saved",Saved},
    {"category_commands",Commands},{"category_presets",Presets},{"category_hdr",Hdr},{"category_alteria",Alteria},
    {"category_browser",Browser}
};
}

inline skin::Sprite CategoryCrop(const Illustration& picture, const skin::Sprite& scene, float aspect) {
    if (!scene || scene.aspect <= 0 || aspect <= 0) return {};
    const float dx = std::min(picture.width,aspect/scene.aspect);
    const float dy = std::min(1.f,dx*scene.aspect/aspect);
    const float u = std::clamp(picture.x-dx*.5f,0.f,1.f-dx);
    const float v = std::clamp(picture.y-dy*.5f,0.f,1.f-dy);
    const auto uv = [&](float x, float y) {
        return ImVec2{std::lerp(scene.begin.x,scene.end.x,x),std::lerp(scene.begin.y,scene.end.y,y)};
    };
    return {scene.texture,uv(u,v),uv(u+dx,v+dy),aspect};
}

inline skin::Sprite NamedSprite(const skin::Skin& theme, std::string_view id) {
    for (const auto& item : {artwork::dial,artwork::star,artwork::glow})
        if (item.id == id) return artwork::Region(theme.panorama.texture,item.crop);
    if (id == "font_atlas")
        return {theme.letters,{0,0},{1,1},float(skin::Lettering::columns)/(2*skin::Lettering::rows)};
    if (id=="portrait_tinsley") id="portrait_tinsley_focus";
    if (id.starts_with("portrait_")) {
        for (const auto& item : artwork::Catalog(theme))
            if (item.portrait.x && id.substr(9) == item.id)
                return artwork::Region(theme.panorama.texture,item.portrait.Crop(1.f));
    }
    for (size_t i = 0; i < std::min(theme.layers.size(),std::size(scenery::sources)); ++i)
        if (scenery::sources[i].name == id) return theme.Layer(i);
    for (const auto& item : illustrations::categories)
        if (id == item.id && item.art.scene < theme.layers.size())
            return CategoryCrop(item.art,theme.Layer(item.art.scene),5.f);
    return {};
}

inline void FeatureBackdrop(ImVec2 p, ImVec2 q, const Illustration* picture = nullptr) {
    auto* list = ImGui::GetWindowDrawList();
    const float w = q.x-p.x, h = q.y-p.y, em = ImGui::GetFontSize();
    constexpr ImVec4 wash{.058f,.086f,.18f,1};
    list->AddRectFilled(p,q,Color(wash));
    const auto scene = picture ? Layer(picture->scene) : skin::Sprite{};
    const float span = std::min(w,h*5.f);
    const ImVec2 start{q.x-span,p.y};
    if (picture && (picture->scene == scenery::Sky || (scene && scene.aspect > 0))) {
        if (picture->scene == scenery::Sky) {
            list->PushClipRect(start,q,true);
            NightSky(start,q,true);
            list->PopClipRect();
        } else {
            const auto crop = CategoryCrop(*picture,scene,span/h);
            list->AddImage(crop.texture,start,q,crop.begin,crop.end,Color({1,1,1,1},.8f));
        }
        // Keep bright highlights out of wrapped subtitles on narrow docks.
        const float veil = std::clamp((40.f-w/em)*.04f,0.f,.67f);
        if (veil > 0) list->AddRectFilled(start,q,Color(ink,veil));
        FadeToArt(start,{q.x-std::min(span*.34f,em*6.f),q.y},wash);
    }
    const auto dim = Color(ink,.55f);
    list->AddRectFilledMultiColor(p,q,0,0,dim,dim);
    list->AddLine(p,{q.x,p.y},Color(brass,.41f));
    list->AddLine({p.x,q.y-1},{q.x,q.y-1},Color(brass,.71f));
}

inline void FeatureIcon(skin::Glyph icon, float x, float y, const char* symbol = nullptr, float em = ImGui::GetFontSize()) {
    auto* list = ImGui::GetWindowDrawList();
    Seal(x,y,em*2.18f,.24f,true);
    list->AddCircleFilled({x,y},em*1.25f,Color(ink,.84f),40);
    list->AddCircle({x,y},em*1.25f,Color(brass,.77f),40);
    if (symbol) Caption(symbol,{x-em,y},em*2,em*1.25f,Color(ivory));
    else Crest(icon,x,y,.7f*em,ivory);
    Star(x,y-em*1.25f,.2f*em,Color(ivory));
}

// These are compositions. Use the same drawing path in the browser and
// RatsPaintV1 so callers get the complete artwork at their requested size.
inline constexpr char sky_id[] = "moonlit_sky";
inline constexpr char rail_id[] = "rail";
inline constexpr struct Icon {
    const char* id;
    skin::Glyph glyph;
    const char* symbol = nullptr;
} icons[]{
    {"icon_compass",skin::Glyph::Compass}, {"icon_eye",skin::Glyph::Eye}, {"icon_camera",skin::Glyph::Camera},
    {"icon_dialogue",skin::Glyph::Dialogue}, {"icon_sound",skin::Glyph::Sound}, {"icon_sliders",skin::Glyph::Sliders},
    {"icon_display",skin::Glyph::Display}, {"icon_fonts",skin::Glyph::None,"Aa"}, {"icon_commands",skin::Glyph::None,">_"}
};

inline void NavigationRail(ImVec2 p, ImVec2 size, size_t count) {
    auto* list = ImGui::GetWindowDrawList();
    const ImVec2 q{p.x+size.x,p.y+size.y};
    const float step = size.x/count, em = size.y/4.36f, y = p.y+em*1.65f;
    list->AddRectFilled(p,q,Color(ink,.76f));
    Gilding(p,q,.14f);
    if (const auto& rail = skin::current->sprites[skin::Rail]) skin::Cover(rail,p,q,Color(silver,.3f));
    list->AddLine({p.x+step*.5f,y},{q.x-step*.5f,y},Color(brass,.5f));
    for (size_t i = 1; i < count; ++i)
        skin::Diamond(list,p.x+step*i,y,em*.19f,Color(brass,.9f));
}

inline bool Paint(std::string_view id, ImVec2 p, ImVec2 size) {
    const Icon* icon = nullptr;
    if (id != sky_id && id != rail_id) {
        for (const auto& entry : icons)
            if (entry.id == id) { icon = &entry; break; }
        if (!icon) return false;
    }
    const ImVec2 q{p.x+size.x,p.y+size.y};
    if (!ImGui::IsRectVisible(p,q)) return true;
    auto* list = ImGui::GetWindowDrawList();
    list->PushClipRect(p,q,true);
    if (icon) FeatureIcon(icon->glyph,p.x+size.x*.5f,p.y+size.y*.5f,icon->symbol,std::min(size.x,size.y)/4.4f);
    else if (id == rail_id) NavigationRail(p,size,6);
    else NightSky(p,q,true);
    list->PopClipRect();
    return true;
}

inline void FeatureBand(const Illustration& picture, const char* title, const char* detail) {
    if (!skin::current) {
        skin::SeparatorText(title);
        return;
    }
    const auto p = ImGui::GetCursorScreenPos();
    const float em = ImGui::GetFontSize(), w = std::max(1.f,ImGui::GetContentRegionAvail().x);
    const float inset = w >= em*21 ? em*4.45f : em*.7f;
    const float room = w-inset-em*.8f;
    if (room < em*10 || (!skin::Label(title,true,em*1.36f).Fits(room) && ImGui::CalcTextSize(title).x > room)) {
        skin::SeparatorText(title);
        Status(detail);
        return;
    }
    const Paragraph body(detail,room,.96f*em);
    const float h = std::max(4.1f*em,body.height+em*2.9f);
    const ImVec2 q{p.x+w,p.y+h};
    ImGui::Dummy({w,h});
    if (!ImGui::IsItemVisible()) return;
    auto* list = ImGui::GetWindowDrawList();
    list->PushClipRect(p,q,true);
    const float y = p.y+.5f*h;
    FeatureBackdrop(p,q,&picture);
    if (inset > em) FeatureIcon(picture.icon,p.x+inset*.48f,y,picture.symbol);
    const float top = y-.5f*(1.71f*em+body.height);
    Caption(title,{p.x+inset,top+.66f*em},room,em*1.36f,Color(ivory),false);
    body.Draw({p.x+inset,top+em*1.71f},Color({.91f,.93f,1,1}));
    list->PopClipRect();
}

// An activity is selected for editing independently of the live camera.
inline bool Activity(const char* label, const char* mode, float width, bool selected) {
    const auto p = ImGui::GetCursorScreenPos();
    const float em = ImGui::GetFontSize(), h = em*3.86f;
    const bool clicked = ImGui::InvisibleButton(label,{std::max(1.f,width),h},ImGuiButtonFlags_EnableNav);
    if (!ImGui::IsItemVisible()) return clicked;
    const bool hover = ImGui::IsItemHovered();
    const ImVec2 q{p.x+width,p.y+h};
    auto* list = ImGui::GetWindowDrawList();
    list->PushClipRect(p,q,true);
    const auto tint = selected ? ivory : silver;
    const auto wash = Color(selected ? brass : lapis,selected ? .38f : hover ? .96f : .52f);
    list->AddRectFilledMultiColor(p,q,wash,wash,Color(ink),Color(ink));
    const auto& sprite = skin::current->sprites[selected ? skin::SelectedTab : hover ? skin::HoverTab : skin::Tab];
    if (selected) Gilding(p,q,.38f);
    if (sprite) skin::FrameSprite(sprite,p,q,Color(silver,.32f));
    Seal(p.x,p.y+h*.48f,h*.77f,selected ? .34f : .13f,true);
    list->AddRect(p,q,Color(tint,selected ? 1.f : .35f));
    Caption(label,{p.x,p.y+h*.34f},width,em*1.14f,Color(selected || hover ? ivory : silver));
    Caption(mode,{p.x,p.y+h*.69f},width,em*.91f,Color(silver));
    if (selected) {
        list->AddLine({p.x,q.y-2},{q.x,q.y-2},Color(brass),2);
        Star(p.x+width*.5f,q.y-4,.24f*em,Color(ivory));
    }
    list->PopClipRect();
    return clicked;
}

inline bool Section(const char* label, float width, bool expandable) {
    const auto p = ImGui::GetCursorScreenPos();
    const float em = ImGui::GetFontSize();
    const float w = width > 0 ? width : ImGui::GetContentRegionAvail().x;
    const float h = em*2.08f;
    const float y = p.y+h*.52f;
    bool open = false;
    if (expandable) {
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{0,(h-em)*.5f});
        for (auto col : {ImGuiCol_Header,ImGuiCol_HeaderHovered,ImGuiCol_HeaderActive,ImGuiCol_Text,ImGuiCol_Border})
            ImGui::PushStyleColor(col,0u);
        open = ImGui::CollapsingHeader(label);
        ImGui::PopStyleColor(5);
        ImGui::PopStyleVar();
    } else ImGui::Dummy({std::max(w,1.f),h});
    if (w <= 1 || !ImGui::IsItemVisible()) return open;
    auto* list = ImGui::GetWindowDrawList();
    const float x = p.x+em*1.75f, right = p.x+w;
    const bool hover = expandable && ImGui::IsItemHovered();
    const float left = p.x+em*.85f;
    if (expandable) {
        list->AddRectFilledMultiColor({p.x,p.y+2},{right,p.y+h-1},Color(lapis,.83f),0,0,Color(lapis,.83f));
        if (const auto& banner = skin::current->sprites[skin::Banner])
            skin::Cover(banner,p,{right,p.y+h},Color(silver,.29f));
        const float d = em*.26f;
        for (float s : {-1.f,1.f})
            list->AddLine({left+s*d,y+(open ? d : -d)*.5f},{left,y+(open ? -d : d)*.5f},Color(ivory),1.6f);
    } else Seal(left,y,.57f*em,1.f,false);
    const skin::Label title(label,true,em*1.23f);
    Caption(label,{x,y},right-x,em*1.23f,Color(hover ? ImVec4{1,1,1,1} : ivory),false);
    const float line = x+(title.width ? title.width : ImGui::CalcTextSize(label,nullptr,true).x)+em*.84f;
    if (line+em < right) {
        const auto& strip = skin::current->sprites[skin::Section];
        if (strip) skin::FrameSprite(strip,{line,y-em*.22f},{right,y+em*.22f},Color(brass,.6f));
        const auto gold = Color(brass,.73f);
        list->AddRectFilledMultiColor({line,y},{right,y+1},gold,0,0,gold);
        Star(line,y,em*.24f,Color(brass));
    }
    return open;
}

inline void Toggle(ImVec2 p, float w, float h, float, bool on) {
    auto* list = ImGui::GetWindowDrawList();
    const float em = ImGui::GetFontSize();
    const float x = p.x+w-1.74f*em, y = p.y+h*.5f;
    const auto rim = Color(on || ImGui::IsItemHovered() ? ivory : silver,on ? 1.f : .68f);
    const ImVec2 a{x-1.19f*em,y-.56f*em}, b{x+1.19f*em,y+.56f*em};
    list->AddRectFilled(a,b,on ? Color(brass,.8f) : Color(ink),em);
    list->AddRect(a,b,rim,em);
    const float shift = em*(on ? .63f : -.63f);
    list->AddCircleFilled({x+shift,y},em*.43f,on ? Color(ink) : rim,24);
    if (on) Star(x+shift,y,em*.32f,Color(ivory));
    else list->AddCircle({x-shift,y},em*.18f,rim,16);
}

inline void Combo(ImVec2 p, float w, float h, bool hover) {
    const ImVec2 q{p.x+w,p.y+h};
    auto* list = ImGui::GetWindowDrawList();
    list->AddRectFilled(p,q,Color(hover ? lapis : ink,.84f),3.f);
    list->AddRect(p,q,Color(hover ? ivory : silver,hover ? .85f : .38f),3.f);
    skin::DropdownArrow(q.x-h*.55f,p.y+h*.5f,h*.19f);
}

// ImGui paints floating window frames during Begin. Restore the host style
// before any controls can read or persist ReShade's settings.
inline bool BeginFramed(decltype(&ImGui::Begin) begin, const char* title, bool* open, ImGuiWindowFlags flags, float opacity) {
    ImGui::PushStyleColor(ImGuiCol_WindowBg,ImVec4{ink.x,ink.y,ink.z,opacity});
    ImGui::PushStyleColor(ImGuiCol_TitleBg,ink);
    ImGui::PushStyleColor(ImGuiCol_TitleBgCollapsed,ink);
    ImGui::PushStyleColor(ImGuiCol_TitleBgActive,lapis);
    ImGui::PushStyleColor(ImGuiCol_Text,ivory);
    ImGui::PushStyleColor(ImGuiCol_Border,brass);
    ImGui::PushStyleColor(ImGuiCol_ResizeGrip,brass);
    ImGui::PushStyleColor(ImGuiCol_ResizeGripHovered,ivory);
    ImGui::PushStyleColor(ImGuiCol_ResizeGripActive,ivory);
    const bool visible = begin(title,open,flags);
    ImGui::PopStyleColor(9);
    return visible;
}

inline bool Modal(const char* title, bool* open, ImGuiWindowFlags flags) {
    // Let ImGui own the title hit targets, window sizing and drag behaviour.
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,1.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,2.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowTitleAlign,{.5f,.5f});
    const bool visible = BeginFramed(ImGui::BeginPopupModal,title,open,flags,1.f);
    ImGui::PopStyleVar(3);
    if (!visible || (flags & ImGuiWindowFlags_NoTitleBar)) return visible;

    const auto p = ImGui::GetWindowPos();
    const float em = ImGui::GetFontSize(), w = ImGui::GetWindowWidth(), h = ImGui::GetFrameHeight();
    const float cx = p.x+w*.5f, cy = p.y+h*.5f;
    const auto edge = Color(brass,.85f);
    const skin::Label heading(title,true,em*1.12f);
    auto* list = ImGui::GetWindowDrawList();
    list->PushClipRect(p,{p.x+w,p.y+h},false);
    // Keep the native title for long translations and missing lettering.
    if (heading.Fits(w-3*h) && ImGui::CalcTextSize(title,nullptr,true).x < w-3*h) {
        const auto dark = Color(ink), blue = Color(lapis);
        for (float sign : {-1.f,1.f}) {
            const float end = cx+sign*(w*.5f-h);
            const float left = std::min(cx,end), right = std::max(cx,end);
            const auto a = sign < 0 ? blue : dark, b = sign < 0 ? dark : blue;
            list->AddRectFilledMultiColor({left,p.y+1},{right,p.y+h-1},a,b,b,a);
            const float tip = cx+sign*(heading.width*.5f+em*.82f);
            Star(tip,cy,em*.32f,Color(ivory));
            list->AddLine({tip+sign*em*.41f,cy},{end,cy},edge);
        }
        heading.Draw(cx-heading.width*.5f,cy,Color(ivory));
    }
    list->AddLine({p.x+1,p.y+h-1},{p.x+w-1,p.y+h-1},edge);
    list->PopClipRect();
    return true;
}

inline bool Choice(const char* label, bool selected, const char*) {
    const float h = ImGui::GetFrameHeight(), w = ImGui::GetContentRegionAvail().x;
    const skin::Label name(label,false,ImGui::GetFontSize());
    if (!name.Fits(w-h*1.35f)) return ImGui::Selectable(label,selected);
    const auto p = ImGui::GetCursorScreenPos();
    ImGui::PushStyleColor(ImGuiCol_Text,0u);
    const bool clicked = ImGui::Selectable(label,selected,0,{0,h});
    ImGui::PopStyleColor();
    if (ImGui::IsItemVisible()) {
        name.Draw(p.x+h*.26f,p.y+h*.5f,selected ? Color(ivory) : ImGui::GetColorU32(ImGuiCol_Text));
        if (selected) Star(p.x+w-h*.53f,p.y+h*.5f,h*.24f,Color(ivory));
    }
    return clicked;
}

// Show the configured rule even while a widget is absent or temporarily revealed.
// The selected widget's live status stays below its controls.
inline bool HudElement(const rats::ui::widgets::MenuRow& row, bool selected, const char* mode) {
    char transparency[32];
    if (!row.rule.mode && row.rule.transparency > 0) {
        std::snprintf(transparency,sizeof(transparency),"%d%% transparent",row.rule.transparency);
        mode = transparency;
    }
    const char* source = row.defaults || !row.inheritable ? "" : row.independent ? "Overridden" : "Inherited";
    const auto p = ImGui::GetCursorScreenPos();
    const float em = ImGui::GetFontSize(), pad = em*.49f;
    const float w = ImGui::GetContentRegionAvail().x, inner = std::max(1.f,w-2*pad);
    const skin::Label name(row.label,false,em), rule(mode,false,em*.94f), origin(source,false,em*.91f);
    const float ruleWidth = rule.width ? rule.width : ImGui::CalcTextSize(mode).x;
    const float originWidth = origin.width ? origin.width : ImGui::CalcTextSize(source).x;
    const float ruleColumn = std::max(em*8.6f,ruleWidth+em*1.52f);
    const float sourceColumn = std::max(em*5.4f,originWidth);
    const float statusWidth = ruleColumn+sourceColumn+2*pad;
    const float nameWidth = name.width ? name.width : ImGui::CalcTextSize(row.label).x;
    const float nameHeight = nameWidth > inner ? ImGui::CalcTextSize(row.label,nullptr,false,inner).y : em;
    const bool stacked = inner < statusWidth+std::max(em*14.f,nameWidth);
    const bool split = *source && inner < ruleWidth+em*1.52f+pad+originWidth;
    // Keep four complete two-line rows in the six-row scroll area.
    const float line = em*1.19f;
    const float extra = std::max(ImGui::GetFrameHeightWithSpacing()*.5f,em+line-ImGui::GetFrameHeight());
    const float h = ImGui::GetFrameHeight()+nameHeight-em+(stacked ? extra : 0)+(split ? line : 0);
    const bool clicked = ImGui::Selectable("##element",selected,0,{0,h});
    if (!ImGui::IsItemVisible()) return clicked;
    auto* list = ImGui::GetWindowDrawList();
    const float x = p.x+pad, y = p.y+(h-(stacked ? line : 0)-(split ? line : 0))*.5f;
    const float right = x+inner;
    const auto text = selected ? Color(ivory) : ImGui::GetColorU32(ImGuiCol_Text);
    if (selected) list->AddRectFilled(p,{p.x+2,p.y+h},Color(ivory));
    if (name.Fits(inner)) name.Draw(x,y,text);
    else list->AddText(nullptr,em,{x,y-nameHeight*.5f},text,row.label,nullptr,inner);
    const float sx = stacked ? x : right-statusWidth+pad;
    const float sy = stacked ? y+(nameHeight-em)*.5f+line : y;
    const auto tint = row.rule.mode == 1 ? Color({1.f,.72f,.66f,1}) : row.rule.mode == 2 ? Color(ivory) : Color(silver);
    const float cx = sx+em*.31f, r = em*.23f;
    if (row.rule.mode == 2) {
        list->AddCircle({cx,sy},r,tint,16,1.3f);
        list->AddLine({cx,sy-r*.7f},{cx,sy},tint,1.3f);
        list->AddLine({cx,sy},{cx+r*.62f,sy},tint,1.3f);
    } else if (row.rule.mode == 1) list->AddLine({cx-r,sy},{cx+r,sy},tint,2.f);
    else list->AddCircle({cx,sy},r,tint,16,1.3f);
    if (rule.width) rule.Draw(sx+em,sy,tint);
    else list->AddText({sx+em,sy-em*.5f},tint,mode);
    if (*source) {
        const float ox = split ? sx+em : right-originWidth;
        const float oy = sy+(split ? line : 0);
        const auto color = row.independent ? Color(ivory) : Color(silver,.87f);
        if (!stacked) list->AddLine({right-sourceColumn-pad,oy-em*.35f},{right-sourceColumn-pad,oy+em*.35f},Color(brass,.56f));
        if (origin.width) origin.Draw(ox,oy,color);
        else list->AddText({ox,oy-em*.5f},color,source);
    }
    return clicked;
}

inline bool Slider(const char* label, ImGuiDataType type, void* value, const void* low, const void* high,
                   const char* format, ImGuiSliderFlags flags) {
    // Let ImGui own the input, formatting, drag and numeric edit mode. The
    // scale below the value is only valid for our three linear value types.
    const auto p = ImGui::GetCursorScreenPos();
    const float w = ImGui::CalcItemWidth(), h = ImGui::GetFrameHeight();
    if (w < h*2 || (flags & ImGuiSliderFlags_Logarithmic) ||
        (type != ImGuiDataType_S32 && type != ImGuiDataType_Float && type != ImGuiDataType_Double))
        return ImGui::SliderScalar(label,type,value,low,high,format,flags);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize,0);
    ImGui::PushStyleColor(ImGuiCol_SliderGrab,0u);
    ImGui::PushStyleColor(ImGuiCol_SliderGrabActive,0u);
    ImGui::PushStyleColor(ImGuiCol_FrameBg,Color(ink,.52f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered,Color(lapis,.63f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive,Color(lapis));
    const bool changed = ImGui::SliderScalar(label,type,value,low,high,format,flags);
    ImGui::PopStyleColor(5);
    ImGui::PopStyleVar();
    if (!ImGui::IsItemVisible()) return changed;
    const auto number = [type](const void* input) -> double {
        if (type == ImGuiDataType_S32) return *static_cast<const int*>(input);
        if (type == ImGuiDataType_Float) return *static_cast<const float*>(input);
        return *static_cast<const double*>(input);
    };
    const double a = number(low), b = number(high);
    const double fraction = a == b ? 0. : (number(value)-a)/(b-a);
    if (!std::isfinite(fraction)) return changed;
    const float left = p.x+h*.26f, right = p.x+w-h*.26f, y = p.y+h*.855f;
    const float x = std::lerp(left,right,float(std::clamp(fraction,0.,1.)));
    const float r = h*.125f;
    auto* list = ImGui::GetWindowDrawList();
    if (const auto& track = skin::current->sprites[skin::Track])
        skin::FrameSprite(track,{left,y-1.5f},{right,y+1.5f},Color(silver,.6f));
    list->AddLine({left,y},{right,y},Color(silver,.42f),1.5f);
    list->AddLine({left,y},{x,y},Color(brass),2.f);
    list->AddQuadFilled({x-r,y},{x,y-r},{x+r,y},{x,y+r},Color(ink));
    skin::Diamond(list,x,y,r,Color(ImGui::IsItemActive() ? ImVec4{1,1,1,1} : ivory));
    return changed;
}

inline constexpr skin::Decoration decoration{
    Header, Surface, Section, Search, Choice, Toggle, Slider, Combo, {.32f,.39f,.55f,1}, true, true, Modal, Status, Paint
};
inline constexpr skin::Skin palette{
    .rim = {brass.x,brass.y,brass.z,.82f}, .accent = ivory, .panel = ink, .panel_opacity = .76f, .decoration = &decoration
};
} // namespace silverpalace::theme_ui
