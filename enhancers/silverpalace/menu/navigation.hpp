// SPDX-License-Identifier: MIT
#pragma once
#include "theme.hpp"

namespace silverpalace::theme_ui {
// Remember the last open section on each page. Searching and the plain
// ReShade layout always expose the complete page.
enum class Panel { All, Hud, Menus, Fonts, Appearance, View, Dynamic, Effects, Mixer, Routing, Global,
                   Saved, Commands, Presets, Browse };
inline thread_local Panel visible = Panel::All;
inline bool Showing(Panel panel) {
    return !skin::current || visible == Panel::All || visible == panel;
}

// Keep search results and the plain ReShade layout compact.
inline void ChapterHeading(Panel panel, const Illustration& art, const char* title, const char* detail) {
    if (visible == panel && skin::current) FeatureBand(art,title,detail);
    else skin::SeparatorText(title);
}

struct Chapter {
    Panel panel;
    const char* title;
};

inline void Chapters(const Chapter* entries, int count, Panel& current) {
    const float em = ImGui::GetFontSize(), w = ImGui::GetContentRegionAvail().x;
    const float h = em*1.94f;
    const int columns = w >= em*count*(count == 3 ? 8.5f : 6.8f) ? count : count == 4 && w >= em*13.f ? 2 : 1;
    if (columns == 1) {
        const char* label = entries[0].title;
        for (int i = 0; i < count; ++i) if (current == entries[i].panel) label = entries[i].title;
        ImGui::SetNextItemWidth(-1);
        if (skin::BeginCombo("##sections",label)) {
            for (int i = 0; i < count; ++i)
                if (skin::ComboOption(entries[i].title,entries[i].panel == current)) current = entries[i].panel;
            ImGui::EndCombo();
        }
        return;
    }
    const float step = std::floor(w/columns);
    auto* list = ImGui::GetWindowDrawList();
    for (int i = 0; i < count; ++i) {
        if (i%columns) ImGui::SameLine(0,0);
        const auto p = ImGui::GetCursorScreenPos();
        const auto& item = entries[i];
        if (ImGui::InvisibleButton(item.title,{step,h},ImGuiButtonFlags_EnableNav)) current = item.panel;
        if (!ImGui::IsItemVisible()) continue;
        const bool selected = current == item.panel, hover = ImGui::IsItemHovered();
        const auto bg = Color(selected ? brass : lapis, selected ? .29f : hover ? .94f : .45f);
        const ImVec2 q{p.x+step,p.y+h};
        list->AddRectFilledMultiColor(p,q,Color(ink,.52f),Color(ink,.52f),bg,bg);
        list->AddLine({p.x,q.y-1},{q.x,q.y-1},Color(selected ? ivory : brass, selected ? 1.f : .43f),selected ? 2.f : 1.f);
        if (selected) {
            list->AddRectFilled(p,q,Color({.94f,.84f,.63f,1.f}));
            Gilding(p,q,.32f);
            list->AddLine(p,{q.x,p.y},Color(ivory));
            list->AddLine({p.x,q.y-1},{q.x,q.y-1},Color(brass),2.f);
            if (ImGui::CalcTextSize(item.title).x+em*2.7f < step) {
                for (float x : {p.x+em*.66f,q.x-em*.66f})
                    skin::Diamond(list,x,p.y+h*.49f,em*.19f,Color(ink,.78f));
            }
        }
        if (i%columns) list->AddLine({p.x,p.y+h*.24f},{p.x,q.y-h*.24f},Color(silver,.38f));
        Caption(item.title,{p.x,p.y+h*.49f},step,em*1.04f,Color(selected ? ink : hover ? ivory : silver));
    }
}

inline ImGuiID Navigate(int& page, char* search, size_t capacity, const rats::ui::Page* pages, size_t count) {
    const float w = ImGui::GetContentRegionAvail().x, em = ImGui::GetFontSize();
    const bool compact = w < em*34;
    const float h = em*(compact ? 2.26f : 4.36f);
    const size_t columns = !compact ? count : w >= em*20 ? 3 : 2;
    auto* list = ImGui::GetWindowDrawList();
    for (size_t row = 0; row < count; row += columns) {
        const size_t n = std::min(count-row,columns);
        const float step = std::max(1.f,w/n);
        const auto start = ImGui::GetCursorScreenPos();
        const float y = start.y+em*1.65f;
        if (!compact && ImGui::IsRectVisible({w,h})) NavigationRail(start,{w,h},n);
        for (size_t j = 0; j < n; ++j) {
            const auto i = row+j;
            const auto& tab = pages[i];
            if (j) ImGui::SameLine(0,0);
            const float x = start.x+step*j;
            ImGui::PushID(static_cast<int>(i));
            if (ImGui::InvisibleButton("##page",{step,h},ImGuiButtonFlags_EnableNav)) {
                page = static_cast<int>(i);
                *search = 0;
                ImGui::SetScrollY(0);
            }
            ImGui::PopID();
            if (!ImGui::IsItemVisible()) continue;
            const bool active = int(i)==page && !*search;
            const bool hover = ImGui::IsItemHovered();
            const auto tint = active || hover ? ivory : silver;
            const float cx = x+step*.5f;
            const float baseline = start.y+h;
            if (active || hover) {
                const float span = step*.47f;
                if (active) {
                    const ImVec2 p{cx-span,start.y}, q{cx+span,baseline};
                    Gilding(p,q,.39f);
                    list->AddRectFilledMultiColor(p,q,0,0,Color(ink,.97f),Color(ink,.97f));
                }
                const auto glow = Color(brass,active ? .30f : .14f);
                const auto clear = glow & ~IM_COL32_A_MASK;
                for (float s : {-1.f,1.f}) {
                    const float a = cx+std::min(s,0.f)*span, b = a+span;
                    list->AddRectFilledMultiColor({a,start.y},{b,baseline},clear,clear,
                        s < 0 ? glow : clear,s < 0 ? clear : glow);
                    list->AddLine({a,baseline-2},{b,baseline-2},Color(brass,active ? .86f : .34f));
                }
                Star(cx,baseline-3,em*.22f,Color(ivory));
            }
            if (!compact) {
                const float r = em*(active ? 1.17f : 1.f);
                if (active && skin::current->panorama) {
                    const auto light = artwork::Region(skin::current->panorama.texture,artwork::glow.crop);
                    const float v = r*2.35f;
                    list->AddImage(ImTextureRef(light.texture),{cx-v,y-v*.72f},{cx+v,y+v*.72f},
                        light.begin,light.end,Color(brass,.9f));
                }
                list->AddCircleFilled({cx,y},r,Color(ink),36);
                list->AddCircle({cx,y},r,Color(tint,active ? 1.f : .53f),36,active ? 1.5f : 1.f);
                if (active || hover) {
                    const auto& halo = skin::current->sprites[skin::Halo];
                    if (halo) skin::Cover(halo,{cx-r*1.3f,y-r*1.3f},{cx+r*1.3f,y+r*1.3f},Color(ivory,.55f));
                    list->AddCircleFilled({cx,y},r*.9f,Color(lapis,.83f),36);
                    list->AddCircle({cx,y},r*.88f,Color(brass,.83f),36);
                    for (float s : {-1.f,1.f}) Star(cx+r*s,y,.27f*em,Color(ivory));
                    Star(cx,y-r,em*.31f,Color(ivory));
                }
                Crest(tab.icon,cx,y,r*.61f,tint);
            }
            if (step < em*4.55f) Crest(tab.icon,cx,start.y+h*.48f,em*.63f,tint);
            else Caption(i ? tab.label : "Home",{x+1,baseline-em*(compact ? 1.13f : .88f)},step-2,em*1.02f,Color(tint));
            if (!i || step < em*4.55f) ImGui::SetItemTooltip("%s",tab.label);
        }
    }
    ImGui::SetNextItemWidth(-1);
    Search("##search","Search all settings...",search,capacity);
    visible = Panel::All;
    if (!page || *search) return 0;
    static constexpr Chapter ui[]{{Panel::Hud,"HUD"}, {Panel::Menus,"Game menus"},
                                  {Panel::Fonts,"Game fonts"}, {Panel::Appearance,"Appearance"}};
    static constexpr Chapter camera[]{{Panel::View,"Camera view"}, {Panel::Dynamic,"Dynamic camera"},
                                      {Panel::Effects,"Effects & photo"}};
    static constexpr Chapter sound[]{{Panel::Mixer,"Mixer"}, {Panel::Routing,"Speakers"}, {Panel::Global,"Global mix"}};
    static constexpr Chapter cvars[]{{Panel::Saved,"Controls"}, {Panel::Commands,"Read / Set"},
                                     {Panel::Presets,"Presets"}, {Panel::Browse,"Browse"}};
    // Consecutive presents can run on different threads. Keep each page's
    // selection in its ImGui window and only use visible for the current draw.
    const auto select = [](const auto& items) {
        auto* storage = ImGui::GetStateStorage();
        const auto key = ImGui::GetID("##selected_section");
        const auto previous = static_cast<Panel>(storage->GetInt(key,int(items[0].panel)));
        visible = previous;
        Chapters(items,int(std::size(items)),visible);
        if (previous != visible) storage->SetInt(key,int(visible));
    };
    ImGui::PushID(page);
    switch (pages[page].icon) {
        case skin::Glyph::Eye: select(ui); break;
        case skin::Glyph::Camera: select(camera); break;
        case skin::Glyph::Sound: select(sound); break;
        case skin::Glyph::Sliders: select(cvars); break;
        default: break;
    }
    const auto id = ImGui::GetID(int(visible));
    ImGui::PopID();
    // In a short dock the whole page must remain scrollable.
    return ImGui::GetContentRegionAvail().y >= em*10 && ImGui::GetScrollY() == 0 ? id : 0;
}
} // namespace silverpalace::theme_ui
