// SPDX-License-Identifier: MIT
#pragma once
#include "theme.hpp"
#include <rats/system_page.hpp>
#include <initializer_list>

namespace silverpalace::theme_ui {
struct Fact {
    const char* label;
    const char* value;
    const char* help = nullptr;
};

// Keep short values together. Long device names and localized values get a
// full-width line when a pair of columns would force them to wrap.
inline void Facts(std::initializer_list<Fact> rows, bool paired = true) {
    const float em = ImGui::GetFontSize(), w = std::max(1.f,ImGui::GetContentRegionAvail().x);
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    const int columns = paired && rows.size() > 1 && w >= 43*em ? 2 : 1;
    const float span = std::max(1.f,std::floor((w-gap*(columns-1))/columns));
    int column = 0;
    for (auto [label,value,help] : rows) {
        if (!value) continue;
        if (column) ImGui::SameLine(0,gap);
        const auto p = ImGui::GetCursorScreenPos();
        const float pad = std::min(em*.65f,span*.05f);
        const Paragraph name(label,span-2*pad,.94f*em);
        const Paragraph body(value,span-2*pad,em);
        const float a = name.count ? skin::Label(label,false,.94f*em).width : ImGui::CalcTextSize(label).x;
        const float b = body.count ? skin::Label(value,false,em).width : ImGui::CalcTextSize(value).x;
        const bool stacked = name.count > 1 || body.count > 1 || a+b+3*pad > span || std::strchr(value,'\n');
        const float h = (stacked ? name.height+body.height : std::max(name.height,body.height))+em*.39f;
        ImGui::Dummy({span,h});
        column = (column+1)%columns;
        if (!ImGui::IsItemVisible()) continue;
        auto* list = ImGui::GetWindowDrawList();
        const ImVec2 q{p.x+span,p.y+h};
        const bool hover = ImGui::IsItemHovered();
        list->AddRectFilled(p,q,Color(hover ? lapis : ink,hover ? .9f : .63f));
        list->AddLine({p.x,q.y-1},{q.x,q.y-1},Color(hover ? brass : silver,hover ? .8f : .16f));
        name.Draw({p.x+pad,p.y+(h-name.height-(stacked ? body.height : 0))*.5f},Color(silver,.91f));
        body.Draw({stacked ? p.x+pad : q.x-pad-b,p.y+(h-body.height+(stacked ? name.height : 0))*.5f},
                  Color(hover ? ivory : ImVec4{1,1,1,1}));
        rats::ui::CopyOnClick(label,value,help);
    }
}

inline void Overview(const rats::ui::RuntimeOverview& data, const char* editor) {
    const float em = ImGui::GetFontSize(), w = ImGui::GetContentRegionAvail().x;
    const Fact top[]{{"Backbuffer size",data.dimensions},{"Output color space",data.color_space},{"Graphics API",data.api}};
    const float h = em*4.1f, size = em*(w < em*34 ? 1.1f : 1.22f);
    // Size each column for its own text. A long HDR mode needs more room
    // than a resolution, especially at intermediate dock widths.
    float spans[3]{}, used = 0;
    int columns = 0;
    for (const auto& entry : top) {
        const float title = skin::Label(entry.label,false,em*.93f).width;
        const float reading = skin::Label(entry.value,true,size).width;
        const float span = std::max(title,reading)+em*1.6f;
        if (!title || !reading || used+span > w) break;
        spans[columns++] = span;
        used += span;
    }
    if (columns) {
        const float spare = (w-used)/columns;
        const bool icons = spare >= em*3.9f;
        const float inset = icons ? em*4.45f : em*.8f;
        const auto start = ImGui::GetCursorScreenPos();
        const ImVec2 end{start.x+w,start.y+h};
        auto* list = ImGui::GetWindowDrawList();
        if (ImGui::IsRectVisible(start,end)) FeatureBackdrop(start,end);
        constexpr skin::Glyph glyphs[]{skin::Glyph::Display,skin::Glyph::Eye,skin::Glyph::Sliders};
        for (int i = 0; i < columns; ++i) {
            if (i) ImGui::SameLine(0,0);
            const auto p = ImGui::GetCursorScreenPos();
            const float cell = std::floor(spans[i]+spare);
            ImGui::Dummy({cell,h});
            if (!ImGui::IsItemVisible()) continue;
            const float y = p.y+h*.5f;
            if (ImGui::IsItemHovered()) list->AddRectFilled(p,{p.x+cell,p.y+h},Color(lapis,.55f));
            if (i) {
                list->AddLine({p.x,p.y+em*.66f},{p.x,p.y+h-em*.66f},Color(brass,.44f));
                Star(p.x,y,em*.22f,Color(ivory));
            }
            if (icons) {
                list->PushClipRect(p,{p.x+cell,p.y+h},true);
                FeatureIcon(glyphs[i],p.x+inset*.48f,y);
                list->PopClipRect();
            }
            skin::Label(top[i].label,false,em*.93f).Draw(p.x+inset,y-em*.72f,Color(silver));
            skin::Label(top[i].value,true,size).Draw(p.x+inset,y+em*.61f,Color(ivory));
            rats::ui::CopyOnClick(top[i].label,top[i].value);
        }
    }
    for (int i = columns; i < 3; ++i) Facts({top[i]});
    Facts({{"GPU",data.gpu}});
    Facts({{"GPU driver",data.driver},{"Windows GPU driver",data.windows_driver}},data.driver != nullptr);
    Facts({{"Backbuffer format",data.format},{"Backbuffer count",data.count},
           {rats::addon::name,rats::addon::version},{"ReShade",data.reshade_version}});
    Facts({{"Live CVar editor",editor}});
}

inline void Credits(const char* byline) {
    const float em = ImGui::GetFontSize(), w = ImGui::GetContentRegionAvail().x;
    constexpr auto thanks = "Thanks to ShortFuse for RenoDX";
    const skin::Label credit(thanks,false,em*.94f);
    const bool pair = credit.Fits(w) && skin::Label(byline,false,em*.94f).Fits(w-credit.width-em*4.5f);
    if (pair) {
        const auto p = ImGui::GetCursorScreenPos();
        ImGui::Dummy({w-credit.width-em*2.7f,em*1.5f});
        if (ImGui::IsItemVisible()) skin::Label(byline,false,em*.94f).Draw(p.x+em*.65f,p.y+em*.72f,Color(silver));
        ImGui::SameLine(0,0);
    } else Status(byline);
    Status(thanks);
    rats::ui::CopyOnClick("ShortFuse","RenoDX");
}

inline void Notice(const char* heading, const char* message) {
    const auto p = ImGui::GetCursorScreenPos();
    const float em = ImGui::GetFontSize(), w = std::max(1.f,ImGui::GetContentRegionAvail().x);
    const float inset = w > 19*em ? 3.4f*em : .8f*em;
    const Paragraph body(message,w-inset-em*.65f,em*.92f);
    const float h = 2.48f*em+body.height;
    ImGui::Dummy({w,h});
    if (!ImGui::IsItemVisible()) return;
    auto* list = ImGui::GetWindowDrawList();
    const ImVec2 q{p.x+w,p.y+h};
    list->PushClipRect(p,q,true);
    list->AddRectFilledMultiColor(p,q,Color({.24f,.16f,.12f,1},.92f),Color(ink,.8f),Color(ink,.8f),Color({.13f,.095f,.10f,1}));
    list->AddRectFilled(p,{p.x+2,q.y},Color(brass));
    if (inset > em) {
        const float x = p.x+em*1.78f, y = p.y+em*1.62f;
        list->AddQuad({x-em,y},{x,y-em},{x+em,y},{x,y+em},Color(brass),1.4f);
        Caption("!",{x-em,y},em*2,em*1.34f,Color(ivory));
    }
    Caption(heading,{p.x+inset,p.y+1.01f*em},w-inset,em*1.16f,Color(ivory),false);
    body.Draw({p.x+inset,p.y+em*1.86f},Color({.97f,.92f,.86f,1}));
    list->PopClipRect();
}
} // namespace silverpalace::theme_ui
