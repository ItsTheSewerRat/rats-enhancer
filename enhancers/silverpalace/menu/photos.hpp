// SPDX-License-Identifier: MIT
#pragma once
#include "summary.hpp"
#include "../hdr/photos.hpp"

namespace silverpalace::theme_ui {
// The last enabled output is locked by the caller, including keyboard input.
inline bool OutputFormat(const char* label, const char* detail, float width, bool checked) {
    const float em = ImGui::GetFontSize(), h = 3.84f*em;
    const auto p = ImGui::GetCursorScreenPos();
    const bool clicked = ImGui::InvisibleButton(label,{width,h},ImGuiButtonFlags_EnableNav);
    if (!ImGui::IsItemVisible()) return clicked;
    checked ^= clicked;
    const ImVec2 q{p.x+width,p.y+h};
    auto* list = ImGui::GetWindowDrawList();
    list->PushClipRect(p,q,true);
    const bool hover = ImGui::IsItemHovered() || ImGui::IsItemFocused();
    const auto tint = checked || hover ? ivory : silver;
    const auto edge = Color(tint,checked || hover ? 1.f : .41f);
    const auto wash = Color(checked ? brass : lapis,checked ? .4f : hover ? .95f : .45f);
    list->AddRectFilled(p,q,Color(ink,.86f));
    list->AddRectFilledMultiColor(p,q,wash,wash,0,0);
    if (checked) Gilding(p,q,.24f);
    list->AddRect(p,q,edge);
    const float x = p.x+em*1.35f, y = p.y+h*.5f, r = em*.63f;
    list->AddCircleFilled({x,y},r,Color(checked ? ivory : ink),24);
    list->AddCircle({x,y},r,edge,24,1.4f);
    if (checked) {
        const ImVec2 tick[]{{x-r*.55f,y-r*.05f},{x-r*.1f,y+r*.38f},{x+r*.54f,y-r*.4f}};
        list->AddPolyline(tick,3,Color(ink),0,std::max(em*.11f,1.5f));
    }
    const float room = width-em*2.9f;
    Caption(label,{x+em,y-.61f*em},room,1.13f*em,Color(tint),false);
    const skin::Label hint(detail,false,.91f*em);
    if (hint.Fits(room)) hint.Draw(x+em,y+.72f*em,Color(silver));
    else Caption(detail,{x+em,y+.72f*em},room,em,Color(silver),false);
    list->PopClipRect();
    return clicked;
}

inline int PhotoFormats(int formats) {
    struct Choice { int bit; const char *label, *detail, *help; };
    static constexpr Choice options[]{
        {photos::SDR,"Save SDR PNG","Standard range","Save a color-corrected PNG using RenoDX brightness settings."},
        {photos::HDR,"Save HDR PNG","16-bit HDR","Save a 16-bit HDR PNG."},
        {photos::EXR,"Keep original EXR","Source image","When off, remove the temporary EXR after the selected PNGs save successfully."}
    };
    const float em = ImGui::GetFontSize();
    const float width = std::floor((ImGui::GetContentRegionAvail().x-2*ImGui::GetStyle().ItemSpacing.x)/3);
    const bool tiles = skin::current && std::all_of(std::begin(options),std::end(options),[&](const Choice& item) {
        return skin::Label(item.label,true,em*1.13f).Fits(width-2.9f*em) &&
               skin::Label(item.detail,false,em*.91f).Fits(width-2.9f*em);
    });
    for (const auto& option : options) {
        bool checked = (formats & option.bit) != 0;
        if (tiles && option.bit != photos::SDR) ImGui::SameLine();
        ImGui::BeginDisabled(formats == option.bit);
        if (tiles ? OutputFormat(option.label,option.detail,width,checked) : skin::SettingCheckbox(option.label,&checked))
            formats ^= option.bit;
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("%s",formats == option.bit ? "Select another format before disabling the last one." : option.help);
    }
    return formats;
}

inline void PhotoExposure(const photos::Brightness& settings) {
    const auto& [nits,profile,fallback] = settings;
    if (!skin::current) {
        ImGui::TextDisabled("RenoDX preset %d   Game white %.0f nits   Peak %.0f nits%s",
            profile,nits.white,nits.peak,fallback ? " (fallback)" : "");
        return;
    }
    char preset[48], paper[32], display[32];
    std::snprintf(preset,sizeof(preset),"%d%s",profile,fallback ? " (fallback)" : "");
    std::snprintf(paper,sizeof(paper),"%.0f nits",nits.white);
    std::snprintf(display,sizeof(display),"%.0f nits",nits.peak);
    Facts({{"RenoDX preset",preset}});
    Facts({{"Game white",paper},{"Peak brightness",display}});
}
} // namespace silverpalace::theme_ui
