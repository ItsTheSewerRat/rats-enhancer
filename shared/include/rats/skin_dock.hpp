// SPDX-License-Identifier: MIT
#pragma once
#include <rats/skin.hpp>
#include <rats/overlay_assets.hpp>
#include <string_view>

namespace rats::ui::skin {
inline overlay::SpriteV1 ExportSprite(const Sprite& s) {
    if (!s) return {};
    return {s.texture,s.begin.x,s.begin.y,s.end.x,s.end.y,s.aspect};
}

inline overlay::AssetsV1 ThemeAssets(const Skin& theme) {
    const auto slot = [&](Slot i) { return ExportSprite(theme.sprites[i]); };
    return {
        slot(Emblem),ExportSprite(theme.wordmark),ExportSprite(theme.panorama),ExportSprite(theme.trim),
        theme.sprites[Wallpaper] ? slot(Wallpaper) : ExportSprite(theme.backdrop),
        slot(Tab),slot(SelectedTab),slot(HoverTab),slot(Action),slot(HoverAction),
        slot(Section),slot(Row),slot(HoverRow),slot(Check),slot(Checked),slot(Track),
        slot(Rail),slot(Halo),slot(Arrow),slot(Banner),
        ImGui::GetColorU32(theme.accent),ImGui::GetColorU32(theme.rim),ImGui::GetColorU32(theme.panel)};
}

// ReShade can save its current style from inside a settings widget. Work on
// the submitted colors only. Don't change the host style or its widget stack.
class HostPanels {
    struct Mapping { ImU32 from{}, to{}; };
    std::array<Mapping,128> colors{};
    ImGuiStorage* root = nullptr;
    ImGuiStorage* tooltip = nullptr;
    int start = 0;
    int frame = -1;
    bool dock = false;
    overlay::detail::PageV1 consumer{};
    Skin page_theme{};
    inline static thread_local HostPanels* active = nullptr;
    reshade::api::effect_runtime* published = nullptr;
    int panel_start = 0, header_start = 0;

    void Unpublish() {
        if (active == this) active = nullptr;
        if (published) {
            published->set_private_data(reinterpret_cast<const uint8_t*>(&__uuidof(overlay::detail::PageV1)),0);
            published = nullptr;
        }
    }

    Mapping& Lookup(ImU32 color) {
        size_t i = (color * 2654435761u) >> 25;
        // At most one entry per style color.
        static_assert(ImGuiCol_COUNT < 128);
        while (colors[i].from && colors[i].from != color) i = (i+1) % colors.size();
        return colors[i];
    }
    void Set(ImGuiCol index, ImVec4 replacement) {
        const auto from = ImGui::GetColorU32(index);
        if (!(from & IM_COL32_A_MASK) || (!dock && (from == IM_COL32_WHITE || replacement.w == 0))) return;
        auto& m = Lookup(from);
        if (!m.from) m = {from,ImGui::GetColorU32(replacement)};
    }

public:
    static const Skin* PublishedTheme(reshade::api::effect_runtime* runtime) {
        return runtime && active && active->published == runtime ? &active->page_theme : nullptr;
    }
    // ReShade invokes its registered pages in the same implicit parent as the
    // overlay event. Mark that parent only, so a popup or nested Begin can't
    // accidentally acquire a second banner. No runtime or SRV is retained.
    void Finish(bool enabled) {
        Unpublish();
        root = nullptr;
        tooltip = nullptr;
        ImGui::GetStateStorage()->SetBool(ImGui::GetID("##rats.overlay.pages"),enabled);
    }
    bool IsPage(const char* name, bool* open, ImGuiWindowFlags flags) const {
        return !open && flags == ImGuiWindowFlags_NoFocusOnAppearing && name && *name &&
            std::strcmp(name,"OSD") != 0 &&
            ImGui::GetStateStorage()->GetBool(ImGui::GetID("##rats.overlay.pages"));
    }
    static bool IsDock(std::string_view name) {
        return name.find("##DockNode_") == 0 || name.find("Viewport/DockSpace_") == 0;
    }
    bool IsTooltip(const char* name) const {
        return (current || (root && !(consumer.overrides & overlay::Tooltips))) &&
               !tooltip && std::strncmp(name,"##Tooltip_",10) == 0 &&
               name[10] >= '0' && name[10] <= '9';
    }
    // Let ImGui handle hover delays, placement, content and auto-resizing.
    bool BeginTooltip(const Skin& theme, decltype(&ImGui::Begin) begin, const char* name,
                      bool* open, ImGuiWindowFlags flags) {
        const float em = ImGui::GetFontSize();
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {em*1.35f,em*.65f});
        ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize,0.f);
        ImGui::PushStyleColor(ImGuiCol_PopupBg,theme.panel);
        const bool visible = begin(name,open,flags);
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(2);
        tooltip = ImGui::GetStateStorage();
        const auto p = ImGui::GetWindowPos(), size = ImGui::GetWindowSize();
        if (size.x > 2*em && size.y > em) {
            const ImVec2 q{p.x+size.x,p.y+size.y};
            const auto ink = ImGui::GetColorU32(theme.panel);
            const auto glow = ImGui::GetColorU32(Blend(theme.panel,{.31f,.31f,.45f,1},.43f));
            const auto gold = ImGui::GetColorU32(theme.rim);
            auto* list = ImGui::GetWindowDrawList();
            list->PushClipRect(p,q,false);
            list->AddRectFilledMultiColor(p,q,glow,glow,ink,ink);
            if (theme.trim) {
                const ImVec2 a{std::max(p.x,q.x-size.y*3),p.y};
                Cover(theme.trim,a,q,ImGui::GetColorU32(ImVec4(1,1,1,.21f)));
                list->AddRectFilledMultiColor(a,q,glow,0,0,ink);
            }
            list->AddRect(p,q,gold,2.f);
            list->AddRect({p.x+3,p.y+3},{q.x-3,q.y-3},ImGui::GetColorU32(gold,.28f),1.f);
            for (float x : {p.x+em*.66f,q.x-em*.66f})
                Diamond(list,x,p.y+size.y*.5f,em*.20f,ImGui::GetColorU32(theme.accent));
            list->PopClipRect();
        }
        ImGui::PushTextWrapPos(std::min(em*28.f, ImGui::GetIO().DisplaySize.x*.84f));
        ImGui::PushStyleColor(ImGuiCol_Text,ImVec4(.96f,.93f,.86f,1.f));
        return visible;
    }
    overlay::detail::PageV1* Start(const Skin& theme, const char* name, reshade::api::effect_runtime* runtime = nullptr) {
        Unpublish();
        consumer = {};
        root = ImGui::GetStateStorage();
        frame = ImGui::GetFrameCount();
        colors = {};
        dock = IsDock(name);
        if (dock) {
            // Dock hosts contain the tabs and their background. The actual
            // panels have separate draw lists. This also covers floating,
            // rounded and split docks without guessing a dock ID or height.
            start = 0;
            Set(ImGuiCol_TitleBg, theme.panel);
            Set(ImGuiCol_TitleBgActive, theme.panel);
            Set(ImGuiCol_TitleBgCollapsed, theme.panel);
            Set(ImGuiCol_Text, theme.accent);
            Set(ImGuiCol_Tab, Blend(theme.panel, theme.rim, .07f));
            Set(ImGuiCol_TabDimmed, Blend(theme.panel, theme.rim, .05f));
            Set(ImGuiCol_TabHovered, Blend(theme.panel, theme.rim, .23f));
            Set(ImGuiCol_TabSelected, Blend(theme.panel, theme.rim, .34f));
            Set(ImGuiCol_TabDimmedSelected, Blend(theme.panel, theme.rim, .29f));
            Set(ImGuiCol_TabSelectedOverline, theme.accent);
            Set(ImGuiCol_TabDimmedSelectedOverline, theme.rim);
            // A dockspace can paint an extra opaque fill below its pages.
            if (theme.panel_opacity < 1.f) Set(ImGuiCol_WindowBg,{0,0,0,0});
            return nullptr;
        }
        panel_start = header_start = WindowGeometry()->VtxBuffer.Size;
        const auto key = ImGui::GetID("##rats.overlay.banner");
        if (root->GetInt(key,-1) != frame) {
            root->SetInt(key,frame);
            const Scope scope(&theme);
            DrawPanel();
            header_start = WindowGeometry()->VtxBuffer.Size;
            const auto cursor = ImGui::GetCursorScreenPos();
            consumer.x = cursor.x;
            consumer.y = cursor.y;
            consumer.reserved_header = IllustratedHeader(nullptr,name);
        }
        start = WindowGeometry()->VtxBuffer.Size;
        PanelColors(theme,[this](ImGuiCol index, ImVec4 color) { Set(index,color); });
        // Menu bars, nested popup windows and keyboard focus use their own
        // host colors, separate from the page's frames and checkboxes.
        Set(ImGuiCol_MenuBarBg,theme.panel);
        Set(ImGuiCol_TitleBg,theme.panel);
        Set(ImGuiCol_TitleBgActive,Blend(theme.panel,theme.rim,.18f));
        Set(ImGuiCol_TitleBgCollapsed,theme.panel);
        Set(ImGuiCol_NavCursor,theme.accent);
        Set(ImGuiCol_TextSelectedBg,Blend(theme.panel,theme.rim,.42f,.64f));
        Set(ImGuiCol_SeparatorHovered,theme.rim);
        Set(ImGuiCol_SeparatorActive,theme.accent);
        Set(ImGuiCol_CheckMark,theme.accent);
        Set(ImGuiCol_SliderGrab,theme.rim);
        Set(ImGuiCol_SliderGrabActive,theme.accent);
        Set(ImGuiCol_ResizeGrip,theme.rim);
        Set(ImGuiCol_ResizeGripHovered,theme.accent);
        Set(ImGuiCol_ResizeGripActive,theme.accent);
        Set(ImGuiCol_Tab,theme.panel);
        Set(ImGuiCol_TabHovered,Blend(theme.panel,theme.rim,.23f));
        Set(ImGuiCol_TabSelected,Blend(theme.panel,theme.rim,.34f));
        consumer.assets = ThemeAssets(theme);
        if (runtime) {
            page_theme = theme;
            active = this;
            published = runtime;
            runtime->set_private_data(reinterpret_cast<const uint8_t*>(&__uuidof(overlay::detail::PageV1)),
                                      reinterpret_cast<uintptr_t>(&consumer));
        }
        return &consumer;
    }
    void BeforeEnd() {
        if (tooltip && ImGui::GetStateStorage() == tooltip) {
            ImGui::PopStyleColor();
            ImGui::PopTextWrapPos();
            tooltip = nullptr;
            return;
        }
        if (!root || frame != ImGui::GetFrameCount()) return;
        const bool page = ImGui::GetStateStorage() == root;
        if (dock && !page) return;
        if (page) Unpublish();
        if (!page && (consumer.overrides & overlay::Controls)) return;
        WindowGeometry list;
        // Color exact host palette matches, leaving artwork, explicit addon
        // colors and alpha gradients intact. Only inspect the open panel.
        auto& vertices = list->VtxBuffer;
        if (page && consumer.overrides) {
            // Only hide our own decoration. Leave host geometry and the
            // consumer's draw commands, including custom images, untouched.
            if (consumer.overrides & overlay::Background)
                for (int i = panel_start; i < std::min(header_start,vertices.Size); ++i) vertices[i].col = 0;
            if (consumer.overrides & overlay::Header)
                for (int i = header_start; i < std::min(start,vertices.Size); ++i) vertices[i].col = 0;
            if (consumer.overrides & overlay::Controls) {
                root = nullptr;
                return;
            }
        }
        for (int i = page ? start : 0; i < vertices.Size; ++i) {
            auto& color = vertices[i].col;
            if ((!dock && color == IM_COL32_WHITE) || !(color & IM_COL32_A_MASK)) continue;
            const auto& m = Lookup(color);
            if (m.from) color = m.to;
        }
        if (page) root = nullptr;
    }
};

} // namespace rats::ui::skin
