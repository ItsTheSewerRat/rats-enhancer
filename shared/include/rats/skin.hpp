// SPDX-License-Identifier: MIT
#pragma once
#include <imgui.h>
#include <algorithm>
#include <array>
#include <cstring>
#include <string>
#include <string_view>

namespace reshade::api { struct effect_runtime; }

namespace rats::ui::skin {
// Borrowed ReShade SRVs. The provider owns their lifetime through overlay submission.
enum Slot { Emblem, Banner, Tab, SelectedTab, Section, Action, Check, Track, HoverTab, HoverAction, Checked,
            Row, HoverRow, Rail, Halo, Arrow, Wallpaper, Count };
struct Sprite {
    ImTextureID texture{};
    ImVec2 begin{0, 0}, end{1, 1};
    float aspect = 0;
    explicit operator bool() const {
        return texture && begin.x >= 0 && begin.y >= 0 && end.x <= 1 && end.y <= 1 &&
            begin.x < end.x && begin.y < end.y;
    }
};
struct Lettering {
    static constexpr int cell = 48, columns = 32, rows = 3;
    std::array<unsigned char, 95> advance{};
};
enum class Glyph { None, Compass, Eye, Camera, Dialogue, Sound, Sliders, Reset, Configure, Delete, Display, Input, Count };
// Optional per-game drawing. The shared controls still own IDs, focus and input.
struct Decoration {
    bool (*header)(const char*,const char*);
    bool (*surface)(Slot,ImVec2,ImVec2);
    bool (*section)(const char*,float,bool);
    bool (*filter)(const char*,const char*,char*,size_t);
    bool (*choice)(const char*,bool,const char*);
    void (*toggle)(ImVec2,float,float,float,bool);
    bool (*slider)(const char*,ImGuiDataType,void*,const void*,const void*,const char*,ImGuiSliderFlags);
    void (*combo)(ImVec2,float,float,bool);
    ImVec4 shade{.35f,.34f,.31f,1.f};
    bool full_row_switches = false;
    bool framed_buttons = false;
    bool (*modal)(const char*,bool*,ImGuiWindowFlags) = nullptr;
    void (*status)(const char*) = nullptr;
    bool (*paint)(std::string_view,ImVec2,ImVec2) = nullptr;
};
// Borrow the runtime's sprites without copying them. The shared UI also builds as C++17.
class SpriteLayers {
    const Sprite* sprites = nullptr;
    size_t count = 0;
public:
    SpriteLayers() = default;
    template<class Container>
    SpriteLayers(const Container& source) : sprites(source.data()), count(source.size()) {}
    template<class Container>
    SpriteLayers(const Container&&) = delete;
    size_t size() const { return count; }
    bool empty() const { return count == 0; }
    const Sprite& operator[](size_t i) const { return sprites[i]; }
};
struct Skin {
    std::array<Sprite, Count> sprites{};
    ImVec4 rim, accent, panel;
    Sprite panorama{}, wordmark{}, trim{}, backdrop{};
    const char* caption = nullptr;
    ImTextureID letters{};
    std::array<Lettering,2> faces{};
    float panel_opacity = 1.f;
    bool framed = false;
    // Optional normalized safe area for a caption in the bottom-left of a banner.
    // x is the caption width, y is the highest safe bottom UV fraction.
    ImVec2 caption_crop{};
    Sprite (*atlas_region)(ImTextureID, std::string_view) = nullptr;
    // Optional game artwork. Keep the drawn glyph when an icon is absent.
    std::array<Sprite, static_cast<size_t>(Glyph::Count)> tab_icons{};
    const Decoration* decoration = nullptr;
    Sprite signature{};
    Lettering signature_face{};
    // Optional composited artwork, borrowed from the active runtime like the other sprites.
    SpriteLayers layers{};
    Sprite (*named_sprite)(const Skin&, std::string_view) = nullptr;
    // The provider can upload an individual layer on first use in this runtime.
    reshade::api::effect_runtime* runtime = nullptr;
    Sprite (*load_layer)(reshade::api::effect_runtime*,size_t) = nullptr;

    Sprite Layer(size_t i) const {
        if (i >= layers.size()) return {};
        return layers[i] || !load_layer ? layers[i] : load_layer(runtime,i);
    }
};
inline thread_local const Skin* current = nullptr;

class Scope {
    const Skin* previous = current;
public:
    explicit Scope(const Skin* skin) { current = skin; }
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
    ~Scope() { current = previous; }
};

// Only static labels use the optional display type. Text input, shaping and
// unsupported characters stay with the user's ReShade font.
class Label {
    const char* text;
    const Lettering* face;
    float scale;
    bool heading;
public:
    float width = 0;
    Label(const char* label, bool title, float size)
        : text(label), face(current && current->letters ? &current->faces[title] : nullptr),
          scale(size/36.f), heading(title) {
        if (!face) return;
        for (auto s = text; *s && !(s[0]=='#' && s[1]=='#'); ++s) {
            if (*s < 32 || *s > 126 || !face->advance[*s-32]) { width = 0; return; }
            width += face->advance[*s-32]*scale;
        }
    }

    bool Fits(float available) const { return width > 0 && width <= available; }
    void Draw(float left, float center_y, ImU32 color) const {
        if (width <= 0) return;
        using L = Lettering;
        const float side = L::cell*scale, top = center_y - side*.5f;
        auto* list = ImGui::GetWindowDrawList();
        const ImTextureRef atlas(current->letters);
        list->PushTexture(atlas);
        for (auto s = text; *s && !(s[0]=='#' && s[1]=='#'); ++s) {
            const int index = *s-32;
            const float u = float(index%L::columns)/L::columns;
            const float v = float(index/L::columns + heading*L::rows)/(L::rows*2);
            const float advance = face->advance[index]*scale;
            const float x = left + (advance-side)*.5f;
            if (*s != ' ') list->AddImage(atlas, {x,top}, {x+side,top+side}, {u,v},
                                           {u+1.f/L::columns,v+.5f/L::rows},color);
            left += advance;
        }
        list->PopTexture();
    }
};

inline void RowLabel(const char* label, const Label& text, bool stacked) {
    if (!text.Fits(ImGui::GetContentRegionAvail().x)) {
        if (stacked) ImGui::TextWrapped("%s",label);
        else ImGui::TextUnformatted(label);
        return;
    }
    const auto p = ImGui::GetCursorScreenPos();
    const float h = stacked ? ImGui::GetTextLineHeight() : ImGui::GetFrameHeight();
    ImGui::Dummy({text.width,h});
    if (ImGui::IsItemVisible())
        text.Draw(p.x,p.y + h*.5f,ImGui::GetColorU32(ImGuiCol_Text));
}

// Measure with the same lettering as RowLabel. Only shorten the display copy.
inline void FittedRowLabel(const char* label, float width) {
    const float em = ImGui::GetFontSize();
    const auto fits = [width](const char* value, const Label& text) {
        return (text.width > 0 ? text.width : ImGui::CalcTextSize(value).x) <= width;
    };
    const Label full(label, false, em);
    if (fits(label, full)) return RowLabel(label, full, false);
    std::string display;
    size_t lo = 0, hi = std::strlen(label);
    while (lo < hi) {
        size_t end = lo + (hi - lo + 1) / 2;
        while ((static_cast<unsigned char>(label[end]) & 0xc0) == 0x80) ++end;
        display.assign(label, end).append("...");
        if (fits(display.c_str(), Label(display.c_str(), false, em))) lo = end;
        else {
            hi = end - 1;
            while (hi > lo && (static_cast<unsigned char>(label[hi]) & 0xc0) == 0x80) --hi;
        }
    }
    display.assign(label, lo).append("...");
    RowLabel(display.c_str(), Label(display.c_str(), false, em), false);
}

inline void Diamond(ImDrawList* list, float x, float y, float r, ImU32 color) {
    list->AddQuad({x-r, y}, {x, y-r}, {x+r, y}, {x, y+r}, color);
    list->AddQuadFilled({x-r*.45f, y}, {x, y-r*.45f}, {x+r*.45f, y}, {x, y+r*.45f}, color);
}

// Crop a picture around its center instead of stretching it with the panel.
inline void Cover(const Sprite& image, ImVec2 p, ImVec2 q, ImU32 color = IM_COL32_WHITE) {
    auto a = image.begin, b = image.end;
    const float ratio = (q.x - p.x) / (q.y - p.y);
    if (image.aspect > ratio) {
        const float delta = (b.x - a.x) * (1 - ratio / image.aspect) * .5f;
        a.x += delta; b.x -= delta;
    } else if (image.aspect > 0) {
        const float delta = (b.y - a.y) * (1 - image.aspect / ratio) * .5f;
        a.y += delta; b.y -= delta;
    }
    ImGui::GetWindowDrawList()->AddImage(ImTextureRef(image.texture), p, q, a, b, color);
}

inline ImVec4 Blend(ImVec4 a, ImVec4 b, float t, float alpha = 1.f) {
    return {a.x + (b.x-a.x)*t, a.y + (b.y-a.y)*t, a.z + (b.z-a.z)*t, alpha};
}

// Some ReShade ImGui adapters expose the window's vertices only between
// PrimReserve and PrimUnreserve. A zero-size reservation adds no geometry.
class WindowGeometry {
    ImDrawList* list = ImGui::GetWindowDrawList();
    const bool wrapped = list->CmdBuffer.empty();
public:
    WindowGeometry() { if (wrapped) list->PrimReserve(0, 0); }
    WindowGeometry(const WindowGeometry&) = delete;
    WindowGeometry& operator=(const WindowGeometry&) = delete;
    ~WindowGeometry() { if (wrapped) list->PrimUnreserve(0, 0); }
    ImDrawList* operator->() const { return list; }
};

// Anchor the artwork to the visible pane so scrolling only moves its controls.
inline void DrawPanel() {
    const auto ink = current->panel, gold = current->rim;
    constexpr ImVec4 sky{.40f,.40f,.52f,1.f};
    const auto deep = ImGui::GetColorU32(ink);
    const auto grab = Blend(ink, gold, .63f);
    ImVec2 p{}, q{};
    // The parent window has already drawn its scrollbar. Child windows use
    // the same colors through the style stack below.
    {
        WindowGeometry list;
        if (!list->_ClipRectStack.empty()) {
            p = list->GetClipRectMin();
            q = list->GetClipRectMax();
        }
        if (q.x > p.x && ImGui::GetScrollMaxY() > 0) {
            const auto bg = ImGui::GetColorU32(ImGuiCol_ScrollbarBg);
            const auto idle = ImGui::GetColorU32(ImGuiCol_ScrollbarGrab);
            const auto hover = ImGui::GetColorU32(ImGuiCol_ScrollbarGrabHovered);
            const auto active = ImGui::GetColorU32(ImGuiCol_ScrollbarGrabActive);
            for (auto& vertex : list->VtxBuffer) {
                if (vertex.pos.x < q.x - 1 || vertex.pos.y < p.y - 1 || !(vertex.col & IM_COL32_A_MASK)) continue;
                if (vertex.col == bg) vertex.col = deep;
                else if (vertex.col == idle) vertex.col = ImGui::GetColorU32(grab);
                else if (vertex.col == hover) vertex.col = ImGui::GetColorU32(gold);
                else if (vertex.col == active) vertex.col = ImGui::GetColorU32(current->accent);
            }
        }
    }
    if (q.x > p.x && q.y > p.y) {
        // The clip rect shrinks when scrollbars appear. Keep the image crop
        // in window coordinates and let ImGui clip it to the visible area.
        p = ImGui::GetWindowPos();
        const auto size = ImGui::GetWindowSize();
        q = {p.x+size.x,p.y+size.y};
        if (current->decoration && current->decoration->surface(Wallpaper,p,q)) return;
        auto* list = ImGui::GetWindowDrawList();
        const bool translucent = current->panel_opacity < 1.f;
        const auto glow = ImGui::GetColorU32(Blend(ink, sky, .59f, translucent ? .30f : 1.f));
        list->AddRectFilledMultiColor(p, q, translucent ? 0 : deep, translucent ? 0 : deep, glow, glow);
        if (const auto& wallpaper = current->sprites[Wallpaper]) {
            Cover(wallpaper, p, q, ImGui::GetColorU32(ImVec4(1,1,1,.26f)));
            list->AddRectFilledMultiColor(p, q, deep, deep, 0, 0);
        } else if (const auto& art = current->backdrop) {
            // Bottom-align a decorative strip and preserve its top fade.
            if (art.aspect > 0) p.y = q.y - std::max(size.y*.38f, size.x/art.aspect);
            Cover(art, p, q, ImGui::GetColorU32(ImVec4(1,1,1,.34f)));
        }
    }
}

template<class Set>
inline void PanelColors(const Skin& theme, Set set) {
    const auto ink = theme.panel, gold = theme.rim;
    constexpr ImVec4 pearl{.95f,.93f,.87f,1.f};
    const ImVec4 sky=theme.decoration ? theme.decoration->shade : ImVec4(.40f,.40f,.52f,1.f);
    set(ImGuiCol_Text, pearl);
    set(ImGuiCol_TextDisabled, Blend(ink, pearl, .68f));
    set(ImGuiCol_ChildBg, {0,0,0,0});
    set(ImGuiCol_PopupBg, Blend(ink, pearl, theme.decoration ? .045f : .15f));
    set(ImGuiCol_Border, Blend(ink, gold, .85f, .48f));
    set(ImGuiCol_BorderShadow, {0,0,0,0});
    set(ImGuiCol_FrameBg, Blend(ink, sky, .28f, .88f));
    set(ImGuiCol_FrameBgHovered, Blend(ink, sky, .55f));
    set(ImGuiCol_FrameBgActive, Blend(ink, sky, .68f));
    set(ImGuiCol_Button, Blend(ink, pearl, .065f));
    set(ImGuiCol_ButtonHovered, Blend(ink, gold, .33f, .83f));
    set(ImGuiCol_ButtonActive, Blend(ink, gold, .45f));
    set(ImGuiCol_Header, Blend(ink, sky, .64f));
    set(ImGuiCol_HeaderHovered, Blend(ink, sky, .77f));
    set(ImGuiCol_HeaderActive, Blend(ink, sky, .88f));
    set(ImGuiCol_ScrollbarBg, ink);
    set(ImGuiCol_ScrollbarGrab, Blend(ink, gold, .63f));
    set(ImGuiCol_ScrollbarGrabHovered, gold);
    set(ImGuiCol_ScrollbarGrabActive, theme.accent);
    set(ImGuiCol_Separator, Blend(ink, gold, .8f, .6f));
    set(ImGuiCol_TableHeaderBg, Blend(ink, sky, .36f));
    set(ImGuiCol_TableRowBgAlt, Blend(ink, sky, .32f, .44f));
}

inline int PushPanelColors(const Skin& theme) {
    int colors = 0;
    PanelColors(theme, [&](ImGuiCol slot, ImVec4 color) { ImGui::PushStyleColor(slot, color); ++colors; });
    return colors;
}

inline int BeginPanel() {
    if (!current) return 0;
    DrawPanel();
    const int colors = PushPanelColors(*current);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.f);
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, std::max(6.f, ImGui::GetFontSize()*.4f));
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarRounding, 4.f);
    return colors;
}

inline float BannerWidth() {
    return ImGui::GetWindowWidth() - 2.f*ImGui::GetStyle().WindowPadding.x;
}

inline bool IllustratedHeader(const char* version, const char* page = nullptr) {
    if (current && current->decoration) return current->decoration->header(version,page);
    if (!current || !current->panorama || !current->wordmark || current->wordmark.aspect <= 0) return false;
    const float w = BannerWidth(), em = ImGui::GetFontSize();
    const float visible = std::min(w,ImGui::GetContentRegionAvail().x);
    if (w < em * 15 || visible <= 0) return false;
    const bool framed = current->framed;
    const auto p = ImGui::GetCursorScreenPos();
    const auto& art = current->panorama;
    const bool wide = framed && art.aspect > 4.5f;
    const float plate = std::min(w * .55f, std::clamp(w * .27f, em * 10.f, em * 19.f));
    const float x = p.x + (framed ? std::max(w*.176f,plate*.54f) : plate*.5f);
    const float split = std::max(p.x+w*.29f,x+std::min(plate,w*.36f)*.41f);
    const float frame_right = p.x + visible - 10.f;
    const float right = p.x+w;
    const float ratio = wide ? art.aspect : 4.54f;
    const float h = framed ? std::clamp((right-split)/ratio, em*5.f, em*11.f)
                           : std::clamp(w*.125f, em*4.1f, em*7.f);
    // Reserve only the usable width. Clipping the right edge keeps the
    // wordmark, artwork, caption and banner height steady as pages change.
    ImGui::Dummy({visible,h});
    if (!ImGui::IsItemVisible()) return true;
    const ImVec2 q{p.x + w, p.y + h};
    auto* list = ImGui::GetWindowDrawList();
    list->PushClipRect(p,{p.x+visible,q.y},true);
    const auto gold = ImGui::GetColorU32(current->accent), edge = ImGui::GetColorU32(current->rim);
    const auto dark = ImGui::GetColorU32(current->panel);
    if (framed) {
        const auto night = IM_COL32(10,13,35,255);
        list->AddRectFilled(p,q,night);
        const float left = std::max(split, right-h*ratio);
        const float span = right-left;
        // Fit all characters on narrow pages. Keep the fades inside the image.
        const float inset = wide ? std::max(0.f,(h-span/art.aspect)*.5f) : 0.f;
        const float top = p.y+inset, bottom = q.y-inset;
        if (wide && current->caption_crop.x > 0) {
            // Keep the launcher's caption outside the visible artwork.
            const auto crop = current->caption_crop;
            const float dx = art.end.x-art.begin.x, dy = art.end.y-art.begin.y;
            const float y = top+(bottom-top)*.72f, v = art.begin.y+dy*.72f;
            const float a = left+span*crop.x, b = a+span*.07f;
            const float u = art.begin.x+dx*crop.x, end = u+dx*.07f;
            const float safe = art.begin.y+dy*crop.y;
            const ImTextureRef tex(art.texture);
            list->AddImage(tex,{left,top},{right,y},art.begin,{art.end.x,v});
            list->AddImage(tex,{left,y},{a,bottom},{art.begin.x,v},{u,safe});
            list->AddImageQuad(tex,{a,y},{b,y},{b,bottom},{a,bottom},{u,v},{end,v},{end,art.end.y},{u,safe});
            list->AddImage(tex,{b,y},{right,bottom},{end,v},art.end);
        } else if (wide) list->AddImage(ImTextureRef(art.texture),{left,top},{right,bottom},art.begin,art.end);
        else Cover(art,{left,top},{right,bottom});
        // Keep RGB identical to the panel throughout the fade. Interpolating
        // toward transparent black creates a dark band where the images meet.
        const auto fade = [&](ImVec2 a, ImVec2 b, bool reverse, float opacity = 1.f) {
            constexpr int steps = 16;
            const auto rgb = night & ~IM_COL32_A_MASK;
            ImU32 previous = reverse ? rgb : night;
            ImVec2 start = a;
            for (int i = 1; i <= steps; ++i) {
                const float t = float(i) / steps;
                const float u = reverse ? t : 1.f-t;
                const auto color = rgb | (ImU32(255.f*opacity*u*u*(3.f-2.f*u)+.5f) << IM_COL32_A_SHIFT);
                const float x = a.x + (b.x-a.x)*t;
                list->AddRectFilledMultiColor(start,{x,b.y},previous,color,color,previous);
                start.x = x;
                previous = color;
            }
        };
        fade({left,top},{left+span*(wide ? .11f : .23f),bottom},false);
        const float edge_x = std::min(right,p.x+visible);
        fade({edge_x-span*.055f,top},{edge_x,bottom},true,.38f);
        if (current->trim) {
            Cover(current->trim,p,{left,q.y},IM_COL32(255,255,255,56));
            fade({p.x+w*.20f,p.y},{left,q.y},true);
        }
        for (float side : {1.f,-1.f}) {
            const float xx = side > 0 ? p.x+9 : frame_right, yy = p.y+h*.5f;
            Diamond(list,xx,yy,4,gold);
            for (float sign : {-1.f,1.f}) {
                const float end = yy+sign*(h*.5f-9);
                list->AddLine({xx,yy+sign*10},{xx,end-sign*9},edge);
                list->AddLine({xx,end-sign*9},{xx+side*9,end},edge);
                list->AddLine({xx+side*9,end},{xx+side*53,end},edge);
                Diamond(list,xx+side*58,end,2.4f,edge);
            }
        }
    } else {
        list->AddRectFilled(p, q, dark);
        const ImVec2 start{p.x + plate * .75f, p.y};
        Cover(current->panorama, start, q);
        list->AddRectFilledMultiColor(start, {p.x + plate * 1.47f,q.y}, dark,0,0,dark);
        list->AddRectFilledMultiColor({p.x,q.y - h * .34f}, q, 0,0,dark,dark);
    }
    const auto& logo = current->wordmark;
    const float width = (framed ? std::min(plate,w*.36f) : plate) * .90f, height = width / logo.aspect;
    // A tall wordmark must fit above the page caption, even on a wide dock.
    const float mark_h = logo.aspect < 3.f ? std::min(height,h*.52f) : height;
    const float mark_w = mark_h < height ? mark_h*logo.aspect : width;
    const float y = p.y + h * (height > mark_h ? .31f : .40f);
    list->AddImage(ImTextureRef(logo.texture), {x-mark_w*.5f, y-mark_h*.5f}, {x+mark_w*.5f, y+mark_h*.5f},
                   logo.begin, logo.end);
    if (page || current->caption) {
        const char* label = page ? page : current->caption;
        const auto* end = std::strstr(label, "##");
        const auto text = ImGui::CalcTextSize(label, end);
        const float mid = p.y + h * (framed ? .645f : .70f);
        if (text.x <= width) {
            list->AddText({x - text.x*.5f, mid - text.y*.5f}, gold, label, end);
            if (width > text.x + em * 2.5f)
                for (float side : {-1.f,1.f}) {
                    const float end = x + side * width * .44f;
                    list->AddLine({x + side * (text.x*.5f + em*.35f), mid}, {end,mid}, edge);
                    Diamond(list, end, mid, em*.17f, gold);
                }
        } else {
            // Preserve the registered title even if it is longer than the logo.
            const float size = std::max(em*.75f, em*width/text.x);
            const float span = text.x*size/em;
            if (span > width) {
                const float end_x = std::min(p.x+span+em*1.5f,q.x);
                list->AddRectFilledMultiColor({p.x,mid-size*.65f},{end_x,mid+size*.65f},dark,0,0,dark);
            }
            list->AddText(nullptr,size,{std::max(p.x+em*.45f,x-span*.5f),mid-size*.5f},gold,label,end);
        }
    }
    if (framed && version && *version) {
        const Label label(version,false,em*.82f);
        const float mid = p.y+h*.82f;
        if (label.Fits(width)) label.Draw(x-label.width*.5f,mid,IM_COL32(223,210,177,223));
        else list->AddText({x-ImGui::CalcTextSize(version).x*.5f,mid-em*.5f},gold,version);
    } else if (version && *version) {
        const auto size = ImGui::CalcTextSize(version);
        const ImVec2 v{q.x - size.x - std::max(21.f,em*1.35f), q.y - size.y - em*.40f};
        list->AddText({v.x+1,v.y+1}, dark, version);
        list->AddText(v, gold, version);
    }
    list->AddLine(p, {q.x,p.y}, edge);
    list->AddLine({p.x,q.y-1}, {q.x,q.y-1}, edge);
    list->PopClipRect();
    return true;
}

inline void FrameSprite(const Sprite& sprite, ImVec2 p, ImVec2 q, ImU32 tint, bool preserve_ends = true) {
    auto* list = ImGui::GetWindowDrawList();
    const ImVec2 size{q.x-p.x,q.y-p.y};
    // Keep the decorative ends of a horizontal frame at their original
    // aspect ratio as the overlay widens. Only stretch the middle.
    if (sprite.aspect >= .8f && size.x > sprite.aspect * size.y && preserve_ends) {
        const float edge = sprite.aspect * size.y * .25f, du = (sprite.end.x - sprite.begin.x) * .25f;
        const float x[]{p.x, p.x + edge, q.x - edge, q.x};
        const float u[]{sprite.begin.x, sprite.begin.x + du, sprite.end.x - du, sprite.end.x};
        for (int i = 0; i < 3; ++i)
            list->AddImage(ImTextureRef(sprite.texture), {x[i], p.y}, {x[i+1], q.y},
                           {u[i], sprite.begin.y}, {u[i+1], sprite.end.y}, tint);
    } else list->AddImage(ImTextureRef(sprite.texture), p, q, sprite.begin, sprite.end, tint);
}

inline void BackgroundAt(Slot slot, ImVec2 p, ImVec2 size) {
    const ImVec2 q{p.x + size.x, p.y + size.y};
    if (size.x <= 0 || size.y <= 0 || !ImGui::IsRectVisible(p,q)) return;
    if (current->decoration && current->decoration->surface(slot,p,q)) return;
    const auto& sprite = current->sprites[slot];
    auto* list = ImGui::GetWindowDrawList();
    const auto base = ImGui::GetColorU32(current->panel);
    if (slot == Section) {
        const auto color = ImGui::GetColorU32(current->rim);
        const float y = q.y - 2;
        if (sprite) {
            const float h = sprite.aspect > 0 ? std::clamp(size.x / sprite.aspect, 2.f, std::max(2.f,size.y*.42f)) : 3.f;
            list->AddImage(ImTextureRef(sprite.texture), {p.x,q.y-h},q,sprite.begin,sprite.end,color);
        } else {
            list->AddLine({p.x+3,y},{q.x-4,y},ImGui::GetColorU32(color,.65f));
            list->AddBezierQuadratic({p.x,y-5},{p.x,y},{p.x+12,y},color,1.4f);
            list->AddTriangleFilled({p.x+4,y-4},{p.x+16,y},{p.x+8,y},color);
        }
        return;
    }
    if (slot == Row || slot == HoverRow) {
        const auto middle = ImGui::GetColorU32(Blend(current->panel, current->accent, slot == HoverRow ? .19f : .103f, .94f));
        const auto edge = ImGui::GetColorU32(ImVec4(.23f,.23f,.28f,.94f));
        const float wing = std::min(size.x*.25f, size.y*4);
        list->AddRectFilledMultiColor(p, {p.x+wing,q.y},edge,middle,middle,edge);
        list->AddRectFilled({p.x+wing,p.y},{q.x-wing,q.y},middle);
        list->AddRectFilledMultiColor({q.x-wing,p.y}, q,middle,edge,edge,middle);
        if (!sprite) {
            if (current->trim) {
                Cover(current->trim, {q.x-wing,p.y}, q, ImGui::GetColorU32(ImVec4(1,1,1,.20f)));
                list->AddRectFilledMultiColor({q.x-wing,p.y},q,middle,0,0,middle);
            }
            const auto line = ImGui::GetColorU32(current->rim);
            list->AddRect(p,q,ImGui::GetColorU32(line,slot==HoverRow?1.f:.70f),3.f);
            list->AddRect({p.x+2,p.y+2},{q.x-2,q.y-2},ImGui::GetColorU32(line,.26f),2.f);
            list->AddBezierQuadratic({q.x-12,q.y-2},{q.x-3,q.y-4},{q.x-2,q.y-12},line,1.f);
            return;
        }
    }
    auto highlight = current->panel;
    highlight.x += .065f; highlight.y += .065f; highlight.z += .08f;
    const auto top = ImGui::GetColorU32(highlight);
    if (slot != Row && slot != HoverRow)
        list->AddRectFilledMultiColor(p, q, top, top, base, base);
    if (!sprite && current->trim && (slot == Tab || slot == SelectedTab || slot == Action)) {
        const float span = std::min(size.x, size.y * 7.f);
        const ImVec2 start{q.x-span,p.y};
        Cover(current->trim, start, q, ImGui::GetColorU32(ImVec4(1,1,1,.40f)));
        list->AddRectFilledMultiColor(start, q, top, 0, 0, base);
    }
    if (sprite) {
        const auto tint = ImGui::GetColorU32(ImVec4(1, 1, 1, slot == Banner ? .5f : slot == Checked ? 1.f : .75f));
        FrameSprite(sprite,p,q,tint,slot != Banner);
    }
    if (slot == Banner) {
        const auto color = ImGui::GetColorU32(current->rim);
        list->AddLine({p.x, q.y - 1}, {q.x, q.y - 1}, color);
        if (size.x > ImGui::GetFontSize() * 23) {
            const auto ink = ImGui::GetColorU32(current->accent);
            const float r = size.y * .15f, x = q.x - r * 3, y = p.y + size.y * .5f;
            list->AddLine({x - 6*r, y}, {x - r, y}, color);
            Diamond(list, x, y, r, ink);
        }
    } else {
        const auto color = ImGui::GetColorU32(slot == SelectedTab ? current->accent : current->rim);
        if (!sprite || slot == SelectedTab) list->AddRect(p, q, color, 2.f);
        if (slot == SelectedTab && current->trim) {
            list->AddLine({p.x+3, q.y-3}, {q.x-3, q.y-3}, color);
        } else if (slot == SelectedTab && size.x > 2 * size.y) {
            const float r = std::min(3.f, ImGui::GetStyle().FramePadding.x * .4f);
            const float y = (p.y + q.y) * .5f;
            for (float x : {p.x + r + 1, q.x - r - 1})
                list->AddQuadFilled({x-r, y}, {x, y-r}, {x+r, y}, {x, y+r}, color);
        }
    }
}

inline void Background(Slot slot, ImVec2 size) {
    BackgroundAt(slot,ImGui::GetCursorScreenPos(),size);
}

inline void SettingRow(float height = 0.f, float width = 0.f) {
    if (!current) return;
    const auto p = ImGui::GetCursorScreenPos();
    const ImVec2 size{width > 0 ? width : ImGui::GetContentRegionAvail().x, height > 0 ? height : ImGui::GetFrameHeight()};
    const bool hover = ImGui::IsMouseHoveringRect(p, {p.x+size.x,p.y+size.y});
    Background(hover && (!current->sprites[Row] || current->sprites[HoverRow]) ? HoverRow : Row, size);
}

// Match the inset of the full-row switches, including when a label uses
// the normal ReShade font instead of the theme's display lettering.
inline float RowInset() {
    return current ? ImGui::GetFontSize() * .60f : 0.f;
}

// Keep short setting names aligned. Give the input its own line in a narrow dock.
inline void SettingLabel(const char* label, float min_input_em = 12.f) {
    const float em = ImGui::GetFontSize(), width = ImGui::GetContentRegionAvail().x;
    const Label text(label, false, em);
    const float name = text.width > 0 ? text.width : ImGui::CalcTextSize(label).x;
    const float inset = RowInset();
    const float offset = std::max(width * (current && current->decoration ? .52f : .32f), inset + name + ImGui::GetStyle().ItemSpacing.x);
    const float x = ImGui::GetCursorPosX();
    const bool stacked = width < offset + min_input_em * em;
    if (!stacked) {
        SettingRow();
        ImGui::SetCursorPosX(x + inset);
        ImGui::AlignTextToFramePadding();
    }
    RowLabel(label, text, stacked);
    if (!stacked) {
        ImGui::SameLine();
        ImGui::SetCursorPosX(x + offset);
    }
    ImGui::SetNextItemWidth(-1.f);
}

inline void Header() {
    if (!current) return;
    const float h = ImGui::GetFrameHeight() * 1.65f;
    Background(Banner, {ImGui::GetContentRegionAvail().x, h});
    const auto& icon = current->sprites[Emblem];
    const float pad = ImGui::GetStyle().FramePadding.x;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + pad);
    if (icon) {
        ImGui::Image(ImTextureRef(icon.texture), {h - 2, h - 2}, icon.begin, icon.end);
        ImGui::SameLine();
    } else {
        ImGui::Dummy({0, h - 2});
        ImGui::SameLine(0, 0);
    }
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (h - ImGui::GetTextLineHeight()) * .5f);
}

// Draw behind normal ImGui items. Let ImGui own the hit boxes, navigation,
// active states, check marks, grab positions and keyboard entry.
inline void Underlay(Slot slot, ImVec2 size, ImGuiCol fill) {
    Background(slot, size);
    auto color = ImGui::GetStyleColorVec4(fill);
    color.w = current->sprites[slot] ? (slot == SelectedTab ? .28f : .10f) :
                                      (slot == SelectedTab ? .58f : .24f);
    ImGui::PushStyleColor(fill, color);
}

inline void ActionIcon(Glyph glyph, ImVec2 origin, float size, ImU32 color) {
    auto* draw = ImGui::GetWindowDrawList();
    const auto at = [&](float x, float y) { return ImVec2(origin.x+size*x,origin.y+size*y); };
    if (glyph == Glyph::Reset) {
        draw->PathArcTo(at(.5f,.5f),size*.23f,.6f,5.5f,16);
        draw->PathStroke(color,0,1.5f);
        draw->AddTriangleFilled(at(.663f,.337f),at(.493f,.337f),at(.663f,.167f),color);
    } else if (glyph == Glyph::Delete) {
        draw->AddRect(at(.32f,.36f),at(.68f,.76f),color,1.f,0,1.5f);
        draw->AddLine(at(.24f,.29f),at(.76f,.29f),color,1.5f);
        draw->AddLine(at(.42f,.21f),at(.58f,.21f),color,1.5f);
    } else if (glyph == Glyph::Configure) {
        for (int line = 0; line < 3; ++line) {
            const float y = .28f+.22f*line;
            draw->AddLine(at(.22f,y),at(.78f,y),color,1.5f);
            draw->AddCircleFilled(at(line==1 ? .62f : .38f,y),size*.075f,color);
        }
    }
}

inline bool ActionButton(Glyph glyph, const char* id) {
    const float size = ImGui::GetFrameHeight();
    const auto origin = ImGui::GetCursorScreenPos();
    const bool clicked = ImGui::InvisibleButton(id,{size,size});
    if (ImGui::IsItemVisible())
        ActionIcon(glyph,origin,size,ImGui::GetColorU32(ImGui::IsItemHovered() ? ImGuiCol_Text : ImGuiCol_TextDisabled));
    return clicked;
}

inline void TabIcon(Glyph glyph, float x, float y, float r, float opacity = 1.f, const ImVec4* tint = nullptr) {
    auto* list = ImGui::GetWindowDrawList();
    auto color = tint ? *tint : current->accent;
    color.w *= opacity;
    const auto ink = ImGui::GetColorU32(color);
    const float stroke = std::max(1.f, r * .16f);
    const auto point = [=](float u, float v) { return ImVec2(x + u*r, y + v*r); };
    const auto index = static_cast<size_t>(glyph);
    if (index < current->tab_icons.size() && current->tab_icons[index]) {
        Cover(current->tab_icons[index], point(-1.3f,-1.3f), point(1.3f,1.3f),
              tint ? ink : ImGui::GetColorU32(ImVec4(1,1,1,opacity)));
        return;
    }
    switch (glyph) {
    case Glyph::Display:
        list->AddRect(point(-1,-.8f),point(1,.5f),ink,2.f,0,stroke);
        list->AddLine(point(0,.5f),point(0,.95f),ink,stroke);
        list->AddLine(point(-.55f,.95f),point(.55f,.95f),ink,stroke);
        break;
    case Glyph::Input:
        list->AddRect(point(-.76f,-1.04f),point(.76f,1.04f),ink,.72f*r,0,stroke);
        list->AddBezierQuadratic(point(-.70f,-.05f),point(0,.18f),point(.70f,-.05f),ink,stroke);
        list->AddRectFilled(point(-.13f,-.66f),point(.13f,-.19f),ink,.13f*r);
        break;
    case Glyph::Compass:
        list->AddCircle({x,y}, r*.83f, ink, 24, stroke);
        Diamond(list,x,y,r*1.12f,ink);
        break;
    case Glyph::Eye:
        for (float side : {-1.f,1.f})
            list->AddBezierQuadratic(point(-1.15f,0),point(0,side*1.5f),point(1.15f,0),ink,stroke);
        list->AddCircleFilled({x,y}, r*.42f, ink);
        break;
    case Glyph::Camera:
        list->AddRect(point(-1,-.62f),point(1,.75f),ink,2.f,0,stroke);
        list->AddLine(point(-.45f,-.89f),point(.45f,-.89f),ink,stroke);
        list->AddCircle(point(0,.06f),r*.41f,ink,16,stroke);
        break;
    case Glyph::Dialogue:
        list->AddRect(point(-1,-.84f),point(1,.5f),ink,2.f,0,stroke);
        list->AddTriangleFilled(point(-.6f,.46f),point(-.6f,1),point(.1f,.46f),ink);
        for (int i = -1; i <= 1; ++i) list->AddCircleFilled(point(i*.5f,-.16f),stroke,ink);
        break;
    case Glyph::Sound:
        for (int i = -2; i <= 2; ++i) {
            const float length = 1.f - std::abs(i)*.34f;
            list->AddLine(point(i*.45f,-length),point(i*.45f,length),ink,stroke);
        }
        break;
    case Glyph::Sliders:
        for (int i = -1; i <= 1; ++i) {
            list->AddLine(point(-1,i*.7f),point(1,i*.7f),ink,stroke);
            list->AddCircleFilled(point(i ? -.42f : .42f,i*.7f),r*.25f,ink);
        }
        break;
    default: break;
    }
}

inline void SelectionHalo(float x, float y, float r) {
    if (const auto& halo = current->sprites[Halo]) Cover(halo,{x-r,y-r},{x+r,y+r});
    else ImGui::GetWindowDrawList()->AddCircle({x,y}, r*.8f, ImGui::GetColorU32(current->accent), 32);
}

inline bool Button(const char* label, ImVec2 size = {}, Slot slot = Action, Glyph icon = Glyph::None) {
    if (!current) return ImGui::Button(label, size);
    const auto padding = ImGui::GetStyle().FramePadding;
    const auto text = ImGui::CalcTextSize(label, nullptr, true);
    const auto avail = ImGui::GetContentRegionAvail();
    const auto extent = [](float requested, float available, float natural) {
        return requested < 0 ? std::max(4.f, available + requested) : (requested ? requested : natural);
    };
    const ImVec2 bounds{extent(size.x, avail.x, text.x + 2 * padding.x),
                        extent(size.y, avail.y, text.y + 2 * padding.y)};
    const auto pos = ImGui::GetCursorScreenPos();
    const bool force_hover = slot == HoverTab || slot == HoverAction;
    if (force_hover) slot = slot == HoverTab ? Tab : Action;
    const auto hover = slot == Tab ? HoverTab : HoverAction;
    const bool native_hover = (slot == Tab || slot == Action) && current->sprites[hover] &&
        (force_hover || ImGui::IsMouseHoveringRect(pos, {pos.x + bounds.x, pos.y + bounds.y}));
    Underlay(native_hover ? hover : slot, bounds, ImGuiCol_Button);
    if (native_hover) ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(.1f,.08f,.04f,.36f));
    if (force_hover) ImGui::PushStyleColor(ImGuiCol_Button,ImGui::GetStyleColorVec4(ImGuiCol_ButtonHovered));
    const float em = ImGui::GetFontSize();
    const bool tab = slot == Tab || slot == SelectedTab;
    const Label title(label, true, tab ? em : em*.96f);
    const bool lettering = (slot == Action || tab) && title.Fits(bounds.x-6);
    ImGui::PushStyleColor(ImGuiCol_Text, lettering ? 0u : IM_COL32(250,245,230,255));
    const float spare = bounds.x - (lettering ? title.width : text.x) - (lettering ? 6.f : 2*padding.x);
    const float gap = em*1.72f;
    const bool show_icon = icon != Glyph::None && spare >= gap;
    if (show_icon && !lettering) ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(.5f + .5f*gap/spare, .5f));
    const bool framed = current->decoration && current->decoration->framed_buttons;
    if (framed) {
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize,0.f);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,slot == Action ? bounds.y*.46f : 1.f);
    }
    const bool clicked = ImGui::Button(label, size);
    if (framed) ImGui::PopStyleVar(2);
    if (show_icon && !lettering) ImGui::PopStyleVar();
    if (lettering && ImGui::IsItemVisible()) {
        const float y = pos.y + bounds.y*.5f;
        const auto gold = ImGui::GetColorU32(current->accent);
        title.Draw(pos.x+(bounds.x-title.width+(show_icon ? gap : 0.f))*.5f, y,
                   slot == Tab ? IM_COL32(235,232,224,255) : gold);
        if (!current->decoration && slot == Action && !native_hover && !current->sprites[Action] && bounds.x - title.width > bounds.y*1.35f) {
            auto* list = ImGui::GetWindowDrawList();
            for (float x : {pos.x+bounds.y*.32f,pos.x+bounds.x-bounds.y*.32f})
                Diamond(list,x,y,bounds.y*.095f,ImGui::GetColorU32(current->rim));
        }
    }
    if (show_icon && ImGui::IsItemVisible()) {
        const float x = pos.x + (bounds.x - (lettering ? title.width : text.x) - gap) * .5f + gap*.38f;
        const float y = pos.y + bounds.y*.5f;
        if (slot == SelectedTab) SelectionHalo(x,y,em*.88f);
        TabIcon(icon, x, y, em*.43f, slot == SelectedTab || ImGui::IsItemHovered() ? 1.f : .8f);
    }
    ImGui::PopStyleColor(2 + int(native_hover) + int(force_hover));
    return clicked;
}
inline void SeparatorText(const char* label, float width = 0.f) {
    if (current && current->decoration) {
        current->decoration->section(label,width,false);
        return;
    }
    if (current) {
        const float em = ImGui::GetFontSize();
        const float inset = RowInset();
        ImGui::PushStyleVar(ImGuiStyleVar_SeparatorTextPadding, ImVec2(inset,em*.40f));
        const float h = ImGui::GetTextLineHeight() + 2 * ImGui::GetStyle().SeparatorTextPadding.y;
        const float w = width > 0 ? width : ImGui::GetContentRegionAvail().x;
        Background(Section, {w,h});
        const Label title(label, true, em*1.08f);
        if (title.Fits(w-2*inset)) {
            const auto p = ImGui::GetCursorScreenPos();
            ImGui::Dummy({w,h});
            if (ImGui::IsItemVisible()) title.Draw(p.x+inset,p.y+h*.48f,ImGui::GetColorU32(current->accent));
            ImGui::PopStyleVar();
            return;
        }
        ImGui::PushStyleColor(ImGuiCol_Separator, ImVec4(0,0,0,0));
        ImGui::PushStyleColor(ImGuiCol_Text, current->accent);
    }
    ImGui::SeparatorText(label);
    if (current) { ImGui::PopStyleColor(2); ImGui::PopStyleVar(); }
}
inline bool Checkbox(const char* label, bool* value) {
    if (!current) return ImGui::Checkbox(label, value);
    const bool checked = *value && current->sprites[Checked];
    Underlay(checked ? Checked : Check, {ImGui::GetFrameHeight(), ImGui::GetFrameHeight()}, ImGuiCol_FrameBg);
    ImGui::PushStyleColor(ImGuiCol_CheckMark, checked ? ImVec4(0,0,0,0) : current->accent);
    if (checked) ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(1,.85f,.55f,.15f));
    const bool changed = ImGui::Checkbox(label, value);
    ImGui::PopStyleColor(checked ? 3 : 2);
    return changed;
}
// A setting spanning its row, with room for an optional shortcut beside it.
inline bool SettingCheckbox(const char* label, bool* value, float reserve = 0.f) {
    if (!current) return ImGui::Checkbox(label, value);
    const float width = ImGui::GetContentRegionAvail().x - reserve;
    const float em = ImGui::GetFontSize();
    float h = ImGui::GetFrameHeight();
    auto text = ImGui::CalcTextSize(label, nullptr, true);
    const bool use_switch = current->decoration && current->decoration->full_row_switches;
    const float room = use_switch ? width-RowInset()-em*3.15f : width-em*3.4f;
    const Label name(label, false, em);
    float wrap = 0.f;
    if (use_switch && room > em*2) {
        if (!name.Fits(room) && text.x > room) {
            wrap = room;
            text = ImGui::CalcTextSize(label, nullptr, true, wrap);
            h += std::max(0.f,text.y-em);
        }
    } else if (width < text.x + em*3.4f || current->sprites[Check] || current->sprites[Checked]) {
        SettingRow(h, width);
        const float space = width - h - ImGui::GetStyle().ItemInnerSpacing.x - text.x;
        if (space > 0) ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::min(space, RowInset()));
        return Checkbox(label, value);
    }
    const auto p = ImGui::GetCursorScreenPos();
    SettingRow(h, width);
    for (auto color : {ImGuiCol_Button,ImGuiCol_ButtonActive,ImGuiCol_ButtonHovered,ImGuiCol_Border,ImGuiCol_Text})
        ImGui::PushStyleColor(color, 0u);
    const bool clicked = ImGui::Button(label, {width, h});
    ImGui::PopStyleColor(5);
    if (clicked) *value = !*value;
    if (ImGui::IsItemVisible()) {
        auto* list = ImGui::GetWindowDrawList();
        const auto color = ImGui::GetColorU32(*value ? current->accent : current->rim);
        const float x = p.x + width - em*1.25f, y = p.y + h*.5f;
        if (name.Fits(room)) name.Draw(p.x+RowInset(),y,ImGui::GetColorU32(ImGuiCol_Text));
        else list->AddText(nullptr,em,{p.x+RowInset(),y-text.y*.5f},ImGui::GetColorU32(ImGuiCol_Text),label,std::strstr(label,"##"),wrap);
        if (current->decoration) {
            current->decoration->toggle(p,width,h,name.Fits(room) ? name.width : text.x,*value);
            return clicked;
        }
        list->AddLine({x-em,y-em*.35f},{x-em,y+em*.35f},ImGui::GetColorU32(current->rim));
        list->AddCircle({x,y},em*.34f,color,24,*value ? 2.f : 1.f);
        if (*value) list->AddCircleFilled({x,y},em*.15f,color);
    }
    return clicked;
}

inline void DropdownArrow(float x, float y, float r) {
    if (const auto& arrow = current->sprites[Arrow]) {
        Cover(arrow,{x-r,y-r},{x+r,y+r});
    } else {
        auto* list = ImGui::GetWindowDrawList();
        const auto gold = ImGui::GetColorU32(current->accent);
        for (const float d : {-.4f,.12f}) {
            list->AddLine({x-r,y-r*.35f+d*r},{x,y+r*.48f+d*r},gold);
            list->AddLine({x+r,y-r*.35f+d*r},{x,y+r*.48f+d*r},gold);
        }
    }
}

inline bool BeginPopupModal(const char* title, bool* open, ImGuiWindowFlags flags) {
    if (current && current->decoration && current->decoration->modal && ImGui::IsPopupOpen(title))
        return current->decoration->modal(title,open,flags);
    return ImGui::BeginPopupModal(title,open,flags);
}

inline bool SearchField(const char* id, const char* hint, char* buffer, size_t capacity) {
    if (current && current->decoration) return current->decoration->filter(id,hint,buffer,capacity);
    return ImGui::InputTextWithHint(id,hint,buffer,capacity);
}

inline bool BeginCombo(const char* id, const char* label, ImGuiComboFlags flags = 0) {
    if (!current) return ImGui::BeginCombo(id,label,flags);
    const float h = ImGui::GetFrameHeight(), w = ImGui::CalcItemWidth();
    if (!ImGui::IsRectVisible({w,h})) return ImGui::BeginCombo(id,label,flags);
    const Label value(label,false,ImGui::GetFontSize());
    const bool lettering = value.Fits(w-h*1.5f);
    if (!lettering && ImGui::CalcTextSize(label).x + h*1.5f > w) return ImGui::BeginCombo(id,label,flags);
    const auto p = ImGui::GetCursorScreenPos();
    const bool hover = ImGui::IsMouseHoveringRect(p,{p.x+w,p.y+h});
    auto* list = ImGui::GetWindowDrawList();
    const float y = p.y+h*.50f;
    if (current->decoration) current->decoration->combo(p,w,h,hover);
    else {
        list->AddRectFilled(p,{p.x+w,p.y+h},ImGui::GetColorU32(hover ? ImGuiCol_FrameBgHovered : ImGuiCol_FrameBg),2.f);
        DropdownArrow(p.x+w-h*.58f,y,h*.22f);
    }
    if (lettering)
        value.Draw(p.x+std::min((w-value.width)*.5f,w-value.width-h),y,ImGui::GetColorU32(ImGuiCol_Text));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, 0u);
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, 0u);
    if (current->decoration) ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize,0.f);
    const bool open = ImGui::BeginCombo(id,lettering ? nullptr : label,flags | ImGuiComboFlags_NoArrowButton);
    if (current->decoration) ImGui::PopStyleVar();
    ImGui::PopStyleColor(2);
    return open;
}

inline bool ComboOption(const char* label, bool selected) {
    if (!current) return ImGui::Selectable(label, selected);
    if (current->decoration) return current->decoration->choice(label,selected,nullptr);
    const float w = ImGui::GetContentRegionAvail().x, h = ImGui::GetFrameHeight();
    const Label name(label, false, ImGui::GetFontSize());
    if (!name.Fits(w-h*1.5f)) return ImGui::Selectable(label, selected);
    const auto p = ImGui::GetCursorScreenPos();
    ImGui::PushStyleColor(ImGuiCol_Text, 0u);
    const bool clicked = ImGui::Selectable(label,selected,0,{0,h});
    ImGui::PopStyleColor();
    if (ImGui::IsItemVisible()) {
        const auto color = ImGui::GetColorU32(selected ? current->accent : current->rim);
        const ImVec2 dot{p.x+w-h*.45f,p.y+h*.5f};
        name.Draw(p.x+std::min((w-name.width)*.5f,w-name.width-h),dot.y,ImGui::GetColorU32(ImGuiCol_Text));
        auto* list = ImGui::GetWindowDrawList();
        list->AddCircle(dot,h*.18f,color,24,selected ? 2.f : 1.f);
        if (selected) list->AddCircleFilled(dot,h*.075f,color);
    }
    return clicked;
}

inline bool Combo(const char* id, int* selected, const char* const* items, int count) {
    bool changed = false;
    if (BeginCombo(id, *selected < 0 || *selected >= count ? "" : items[*selected])) {
        for (int i = 0; i < count; ++i) {
            ImGui::PushID(i);
            if (ComboOption(items[i], i == *selected) && i != *selected) {
                *selected = i;
                changed = true;
            }
            if (i == *selected) ImGui::SetItemDefaultFocus();
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    return changed;
}

inline bool CollapsingHeader(const char* label) {
    if (!current) return ImGui::CollapsingHeader(label);
    if (current->decoration) return current->decoration->section(label,0,true);
    Underlay(Action, {ImGui::GetContentRegionAvail().x,ImGui::GetFrameHeight()}, ImGuiCol_Header);
    ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(250,245,230,255));
    const bool open = ImGui::CollapsingHeader(label);
    ImGui::PopStyleColor(2);
    return open;
}
// Secondary headings keep the parent artwork unique. The leading marker
// and the guide beside the controls share the same gutter.
inline bool Subsection(const char* label, float gutter, bool filtering) {
    const auto p=ImGui::GetCursorScreenPos();
    const float w=ImGui::GetContentRegionAvail().x, h=ImGui::GetFrameHeight();
    bool open=true;
    if (filtering) ImGui::Dummy({w,h});
    else {
        for (auto color : {ImGuiCol_Text,ImGuiCol_Header,ImGuiCol_HeaderHovered,ImGuiCol_HeaderActive})
            ImGui::PushStyleColor(color,0u);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize,0.f);
        open=ImGui::CollapsingHeader("##subsection",ImGuiTreeNodeFlags_DefaultOpen);
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(4);
    }
    if (!ImGui::IsItemVisible() || w<gutter+h) return open;

    const bool hot=!filtering && ImGui::IsItemHovered();
    const float em=ImGui::GetFontSize(), mid=p.y+h*.5f, right=p.x+w;
    const auto accent=current ? ImGui::GetColorU32(current->accent) : ImGui::GetColorU32(ImGuiCol_Text);
    const auto ink=ImGui::GetColorU32(accent,hot ? 1.f : .89f);
    auto* list=ImGui::GetWindowDrawList();
    if (hot) list->AddRectFilled(p,{right,p.y+h},ImGui::GetColorU32(accent,.07f),2.f);
    const float x=p.x+gutter*.5f, r=em*.24f;
    const ImVec2 diamond[]={{x-r,mid},{x,mid-r},{x+r,mid},{x,mid+r}};
    list->AddPolyline(diamond,4,ink,ImDrawFlags_Closed,1.f);
    if (open) list->AddCircleFilled({x,mid},r*.44f,ink,8);
    const float left=p.x+gutter, end=right-h;
    const Label title(label,false,em);
    const float width=title.width>0 ? title.width : ImGui::CalcTextSize(label).x;
    list->PushClipRect({left,p.y},{end,p.y+h},true);
    if (title.width>0) title.Draw(left,mid,ink);
    else list->AddText({left,mid-em*.5f},ink,label);
    list->PopClipRect();
    if (width>end-left && hot) ImGui::SetItemTooltip("%s",label);
    const float line=left+width+em*.8f;
    if (line<end) {
        const auto start=ImGui::GetColorU32(accent,.30f), fade=ImGui::GetColorU32(accent,.05f);
        const float y=static_cast<float>(static_cast<int>(mid));
        list->AddRectFilledMultiColor({line,y},{end,y+1},start,fade,fade,start);
    }
    if (!filtering) {
        const float cx=right-h*.55f, dy=open ? -r*.5f : r*.5f;
        const ImVec2 arrow[]={{cx-r,mid-dy},{cx,mid+dy},{cx+r,mid-dy}};
        list->AddPolyline(arrow,3,ink,0,1.5f);
    }
    return open;
}

inline bool SliderScalar(const char* label, ImGuiDataType type, void* value, const void* low, const void* high,
                         const char* format, ImGuiSliderFlags flags) {
    if (current && current->decoration)
        return current->decoration->slider(label,type,value,low,high,format,flags);
    if (current) {
        const ImVec2 size{ImGui::CalcItemWidth(), ImGui::GetFrameHeight()};
        Underlay(Track, size, ImGuiCol_FrameBg);
        // The tint indicates the fraction of the range. ImGui still draws and positions the grab.
        if (!current->sprites[Track] && !(flags & ImGuiSliderFlags_Logarithmic) &&
            size.x > 8 && size.y > 8 && ImGui::IsRectVisible(size)) {
            const auto number = [type](const void* input) -> double {
                if (type == ImGuiDataType_S32) return *static_cast<const int*>(input);
                if (type == ImGuiDataType_Float) return *static_cast<const float*>(input);
                if (type == ImGuiDataType_Double) return *static_cast<const double*>(input);
                return 0;
            };
            const double a = number(low), b = number(high);
            const float t = a == b ? 0.f : static_cast<float>(std::clamp((number(value)-a)/(b-a),0.,1.));
            if (t > 0) {
                const auto p = ImGui::GetCursorScreenPos();
                const ImVec2 q{p.x + 3 + t*(size.x-6), p.y + size.y-3};
                auto ink = current->rim;
                ink.w = .36f;
                const auto end = ImGui::GetColorU32(ink);
                ink.w = .14f;
                const auto start = ImGui::GetColorU32(ink);
                ImGui::GetWindowDrawList()->AddRectFilledMultiColor({p.x+3,p.y+3}, q, start,end,end,start);
            }
        }
        auto grab = current->rim;
        grab.x *= .70f; grab.y *= .66f; grab.z *= .58f; grab.w = 1;
        ImGui::PushStyleColor(ImGuiCol_SliderGrab, grab);
        ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, ImVec4(grab.x+.1f,grab.y+.08f,grab.z,1.f));
        ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32_WHITE);
    }
    const bool changed = ImGui::SliderScalar(label, type, value, low, high, format, flags);
    if (current) ImGui::PopStyleColor(4);
    return changed;
}
inline bool SliderInt(const char* label, int* value, int lo, int hi, const char* format = "%d", ImGuiSliderFlags flags = 0) {
    return SliderScalar(label, ImGuiDataType_S32, value, &lo, &hi, format, flags);
}
inline bool SliderFloat(const char* label, float* value, float lo, float hi, const char* format = "%.3f", ImGuiSliderFlags flags = 0) {
    return SliderScalar(label, ImGuiDataType_Float, value, &lo, &hi, format, flags);
}
} // namespace rats::ui::skin
