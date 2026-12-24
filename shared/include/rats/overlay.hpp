#pragma once
#include <rats/addon.hpp>
#include <rats/skin.hpp>
#include <rats/updates.hpp>
#include <windows.h>
#include <shellapi.h>
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdio>
#include <iterator>

namespace rats::ui {
inline void StatusText(const char* text) {
    if (skin::current && skin::current->decoration && skin::current->decoration->status)
        return skin::current->decoration->status(text);
    ImGui::PushTextWrapPos(0.f);
    ImGui::TextDisabled("%s", text);
    ImGui::PopTextWrapPos();
}

inline void CopyOnClick(const char* label, const char* value, const char* help = nullptr) {
    if (!ImGui::IsItemHovered()) return;
    static ImGuiID copied = 0;
    static double copied_until = 0;
    const auto row = ImGui::GetID(label);
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    if (ImGui::IsItemClicked()) {
        ImGui::SetClipboardText(value);
        copied = row;
        copied_until = ImGui::GetTime() + 1.5;
    }
    const char* hint = copied == row && ImGui::GetTime() < copied_until ? "Copied" : "Click to copy";
    if (help) ImGui::SetTooltip("%s\n\n%s", help, hint);
    else ImGui::SetTooltip("%s", hint);
}

struct Page {
    const char* label;
    unsigned tint;
    bool balance_fills = false;
    skin::Glyph icon = skin::Glyph::None;
};

inline constexpr char risk_text[] =
    "ReShade loads this addon into the game process. Depending on the feature, it can read or change "
    "live game state or intercept game functions. Anti-cheat software may detect this, and using "
    "the addon can result in an account warning or ban.";

class Frame {
    const int panel_colors = skin::BeginPanel();
public:
    explicit Frame(const char* update = updates::Available(addon::slug, addon::version), bool startup = false) {
        ImGui::PushID("RatsEnhancer");
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 2.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f, skin::current ? ImGui::GetFontSize()*(skin::current->decoration ? .41f : .27f) : 2.0f));
        char version[48];
        std::snprintf(version, sizeof(version), "v%s", addon::version);
        if (!skin::IllustratedHeader(version)) {
            skin::Header();
            if (skin::current) ImGui::PushStyleColor(ImGuiCol_Text, skin::current->accent);
            ImGui::TextUnformatted(addon::name);
            if (skin::current) ImGui::PopStyleColor();
            ImGui::SameLine();
            ImGui::TextDisabled("%s", version);
        }
        if (update) {
            // The startup window already has its own full border.
            const bool framed = !startup && skin::current && skin::current->decoration;
            const auto corner = ImGui::GetCursorScreenPos();
            const auto inset = framed ? ImGui::GetFontSize()*.53f : 0.f;
            const auto right = corner.x + ImGui::GetContentRegionAvail().x;
            if (framed) {
                ImGui::Indent(inset);
                ImGui::SetCursorPosY(ImGui::GetCursorPosY()+inset*.55f);
            }
            const float width = std::max(1.f, ImGui::GetContentRegionAvail().x-inset);
            if (const auto* theme = skin::current) {
                char notice[96];
                std::snprintf(notice, sizeof(notice), "Update available (v%s)", update);
                const float em = ImGui::GetFontSize();
                const skin::Label title(notice, true, em*1.08f);
                if (title.Fits(width-4*em)) {
                    const auto p = ImGui::GetCursorScreenPos();
                    ImGui::Dummy({width,em*1.64f});
                    if (ImGui::IsItemVisible()) {
                        const float x = p.x+width*.5f, y = p.y+em*.82f;
                        const auto gold = ImGui::GetColorU32(theme->accent);
                        auto* list = ImGui::GetWindowDrawList();
                        for (float side : {-1.f,1.f}) {
                            const float tip = x+side*(title.width*.5f+em*.82f);
                            skin::Diamond(list,tip,y,em*.26f,gold);
                            list->AddLine({tip+side*em*.55f,y},{x+side*(width*.5f-em*.35f),y},
                                          ImGui::GetColorU32(theme->rim));
                        }
                        title.Draw(x-title.width*.5f,y,gold);
                    }
                } else {
                    ImGui::PushStyleColor(ImGuiCol_Text,theme->accent);
                    ImGui::TextWrapped("%s",notice);
                    ImGui::PopStyleColor();
                }
            } else ImGui::TextWrapped("Update available (v%s)", update);
            const float gap = ImGui::GetStyle().ItemSpacing.x;
            const bool stack = width < 2 * (ImGui::CalcTextSize("Release notes").x + 2 * ImGui::GetStyle().FramePadding.x) + gap;
            const ImVec2 size{stack ? width : (width - gap) * .5f, 0};
            for (bool download : {true, false}) {
                if (!download && !stack) ImGui::SameLine();
                if (skin::Button(download ? "Download" : "Release notes", size)) {
                    const auto url = updates::ReleaseUrl(addon::slug, update, download);
                    ShellExecuteA(nullptr, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                }
            }
            if (framed) {
                ImGui::Unindent(inset);
                const auto bottom = ImGui::GetItemRectMax().y + inset;
                ImGui::GetWindowDrawList()->AddRect(corner, {right,bottom},
                    ImGui::GetColorU32(skin::current->accent), 3.f, 0, std::max(1.f,inset*.16f));
                ImGui::Dummy({0,inset});
            }
        }
        ImGui::Separator();
    }
    Frame(const Frame&) = delete;
    Frame& operator=(const Frame&) = delete;
    ~Frame() {
        ImGui::PopStyleVar(panel_colors ? 5 : 2);
        if (panel_colors) ImGui::PopStyleColor(panel_colors);
        ImGui::PopID();
    }
};

// Opt in from reshade_overlay so an update is visible even with the menu
// closed. Keep this state across swapchain and effect runtime recreation.
class StartupUpdate {
    static constexpr float duration = 20.f;
    float remaining = duration;
public:
    bool Finished() const { return remaining <= 0.f; }

    // Returns whether the pointer is over the notice, for ReShade input routing.
    bool Draw(const char* update) {
        if (!update || Finished()) return false;
        const auto& io = ImGui::GetIO();
        const float em = ImGui::GetFontSize();
        if (io.DisplaySize.x < 16*em || io.DisplaySize.y < 12*em) return false;
        const float width = std::min(32*em, io.DisplaySize.x - 2*em);
        ImGui::SetNextWindowPos({io.DisplaySize.x-em, em}, ImGuiCond_Always, {1,0});
        ImGui::SetNextWindowSize({width,0});
        ImGui::SetNextWindowSizeConstraints({width,0}, {width,io.DisplaySize.y-2*em});
        if (skin::current) ImGui::PushStyleColor(ImGuiCol_WindowBg, skin::current->panel);
        const bool visible = ImGui::Begin("##RatsUpdate", nullptr,
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
            ImGuiWindowFlags_AlwaysAutoResize);
        if (skin::current) ImGui::PopStyleColor();
        bool hovered = false;
        if (visible) {
            Frame frame(update, true);
            hovered = ImGui::IsWindowHovered();
            if (skin::Button("Dismiss", {-FLT_MIN,0})) remaining = 0;
            if (!hovered) remaining -= std::clamp(io.DeltaTime, 0.f, .25f);
            const auto p = ImGui::GetCursorScreenPos();
            const auto color = skin::current ? ImGui::GetColorU32(skin::current->accent) : ImGui::GetColorU32(ImGuiCol_ButtonHovered);
            const float length = ImGui::GetContentRegionAvail().x * std::max(remaining, 0.f) / duration;
            auto* draw = ImGui::GetWindowDrawList();
            draw->AddLine(p, {p.x+length,p.y}, color, 2.f);
            ImGui::Dummy({0,2});

            // Draw outside the content clip so the border surrounds the entire notice.
            const auto corner = ImGui::GetWindowPos();
            const auto size = ImGui::GetWindowSize();
            const ImVec2 end{corner.x+size.x, corner.y+size.y};
            const float stroke = std::clamp(em*.08f, 1.25f, 2.5f);
            const auto rim = ImGui::GetColorU32(color, .86f);
            draw->PushClipRect({0,0}, io.DisplaySize, false);
            draw->AddRect(corner, end, IM_COL32(3,4,12,235), 3.f, 0, stroke+3.f);
            draw->AddRect(corner, end, rim, 3.f, 0, stroke);
            draw->PopClipRect();
        }
        ImGui::End();
        return hovered;
    }
};

inline ImVec4 TintColor(ImGuiCol base, unsigned tint, bool balance_fill = false) {
    ImVec4 color = ImGui::GetStyleColorVec4(base);
    if (skin::current) return color;
    const auto luma = [](const ImVec4& c) { return .2126f * c.x + .7152f * c.y + .0722f * c.z; };
    const float original = luma(color);
    float hue, saturation, value, accent_hue, unused_s, unused_v;
    ImGui::ColorConvertRGBtoHSV(((tint >> 16) & 255) / 255.f, ((tint >> 8) & 255) / 255.f,
        (tint & 255) / 255.f, accent_hue, unused_s, unused_v);
    ImGui::ColorConvertRGBtoHSV(color.x, color.y, color.z, hue, saturation, value);
    ImGui::ColorConvertHSVtoRGB(accent_hue, saturation, value, color.x, color.y, color.z);
    // At equal HSV value teal and amber are much brighter than the theme blue.
    // Keep light labels readable without changing neutral backgrounds or text.
    if (balance_fill && saturation > 0.f && luma(color) > original) {
        const float text = luma(ImGui::GetStyleColorVec4(ImGuiCol_Text));
        if (text > original) {
            const float scale = std::min(original, .54f * text) / luma(color);
            color.x *= scale; color.y *= scale; color.z *= scale;
        }
    }
    return color;
}

inline int PushControlTint(unsigned tint, bool balance_fills = false) {
    if (!tint) return 0;
    constexpr ImGuiCol controls[] = {
        ImGuiCol_FrameBg, ImGuiCol_FrameBgHovered, ImGuiCol_FrameBgActive, ImGuiCol_CheckMark,
        ImGuiCol_SliderGrab, ImGuiCol_SliderGrabActive
    };
    constexpr ImGuiCol headers[] = {ImGuiCol_Header, ImGuiCol_HeaderHovered, ImGuiCol_HeaderActive};
    for (auto color : controls) ImGui::PushStyleColor(color, TintColor(color, tint));
    for (auto color : headers) ImGui::PushStyleColor(color, TintColor(color, tint, balance_fills));
    return static_cast<int>(std::size(controls) + std::size(headers));
}

inline int PushPageTint(const Page& page) {
    const int controls = PushControlTint(page.tint, page.balance_fills);
    constexpr ImGuiCol buttons[] = {ImGuiCol_Button, ImGuiCol_ButtonHovered, ImGuiCol_ButtonActive};
    for (auto color : buttons) ImGui::PushStyleColor(color, TintColor(color, page.tint, page.balance_fills));
    return controls + static_cast<int>(std::size(buttons));
}

template<std::size_t N, std::size_t P>
bool Navigation(int& page, char (&search)[N], const Page (&pages)[P],
                const char* search_hint = "Search all settings...", const char* clear_label = "Clear search") {
    if (skin::current) {
        ImGui::PushStyleColor(ImGuiCol_FrameBg, skin::current->panel);
        ImGui::PushStyleColor(ImGuiCol_Border, skin::current->rim);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.f,4.f));
    }
    ImGui::SetNextItemWidth(-1.f);
    bool changed = ImGui::InputTextWithHint("##search", search_hint, search, N);
    if (skin::current) { ImGui::PopStyleVar(2); ImGui::PopStyleColor(2); }
    if (search[0]) {
        if (ImGui::SmallButton(clear_label)) { search[0] = '\0'; changed = true; }
        ImGui::Spacing();
        return changed;
    }
    const float available = std::max(1.f, ImGui::GetContentRegionAvail().x);
    const float em = ImGui::GetFontSize();
    if (skin::current) {
        // Keep category labels visible. Wrap whole buttons when the overlay narrows.
        const float spacing = ImGui::GetStyle().ItemInnerSpacing.x;
        const float height = em * 2.2f;
        std::array<float, P> widths{};
        for (size_t i = 0; i < P; ++i) {
            const skin::Label title(pages[i].label, true, em);
            const float text = title.width > 0 ? title.width : ImGui::CalcTextSize(pages[i].label, nullptr, true).x;
            widths[i] = text + em * (pages[i].icon == skin::Glyph::None ? 1.f : 2.75f);
        }
        size_t columns = P;
        for (size_t i = 0; i < P; ) {
            float used = 0;
            size_t end = i;
            while (end < P && end - i < columns) {
                const float next = used + (end == i ? 0 : spacing) + widths[end];
                if (next > available && end > i) break;
                used = next;
                ++end;
            }
            if (end < P && end-i > (P-i+1)/2) {
                // Balance a second row instead of leaving a single wide tab.
                columns = (P-i+1)/2;
                continue;
            }
            const float extra = (available - used) / float(end-i);
            for (size_t j = i; j < end; ++j) {
                if (j != i) ImGui::SameLine(0, spacing);
                const auto& item = pages[j];
                const bool selected = int(j) == page;
                if (skin::Button(item.label, {widths[j]+extra, height},
                                 selected ? skin::SelectedTab : skin::Tab, item.icon) && !selected) {
                    page = static_cast<int>(j);
                    changed = true;
                }
            }
            i = end;
        }
        const auto& strip = skin::current->sprites[skin::Rail];
        if (strip) {
            const auto p = ImGui::GetCursorScreenPos();
            const ImVec2 a{p.x,p.y-em*.36f}, b{p.x+available,p.y+em*.36f};
            if (ImGui::IsRectVisible(a,b)) skin::Cover(strip,a,b);
        }
        ImGui::Spacing();
        return changed;
    }
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.f, 3.f));
    ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(.5f, .5f));
    const float spacing = ImGui::GetStyle().ItemInnerSpacing.x;
    std::array<float, P> widths{};
    float total = spacing * static_cast<float>(P - 1);
    for (std::size_t i = 0; i < P; ++i) {
        widths[i] = ImGui::CalcTextSize(pages[i].label, nullptr, true).x + 2 * ImGui::GetStyle().FramePadding.x;
        total += widths[i];
    }
    const float extra = std::max(0.f, available - total) / static_cast<float>(P);
    const float height = ImGui::GetFrameHeight();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::SetNextWindowContentSize(ImVec2(std::max(total, available), height));
    const bool overflow = total > available;
    if (ImGui::BeginChild("##pages", ImVec2(available, height + (overflow ? ImGui::GetStyle().ScrollbarSize : 0.f)),
                          ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground |
                              (overflow ? ImGuiWindowFlags_HorizontalScrollbar : ImGuiWindowFlags_NoScrollbar))) {
        if (!overflow) ImGui::SetScrollX(0.f);
        for (std::size_t i = 0; i < P; ++i) {
            if (i) ImGui::SameLine(0.f, spacing);
            const auto& item = pages[i];
            const auto fill = [&](ImGuiCol color) { return TintColor(color, item.tint, item.balance_fills); };
            ImGui::PushStyleColor(ImGuiCol_Button, fill(page == static_cast<int>(i) ? ImGuiCol_TabSelected : ImGuiCol_Tab));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, fill(ImGuiCol_TabHovered));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, fill(ImGuiCol_TabSelected));
            if (ImGui::Button(item.label, ImVec2(widths[i] + extra, height)) && page != static_cast<int>(i)) {
                page = static_cast<int>(i);
                changed = true;
            }
            ImGui::PopStyleColor(3);
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(4);
    ImGui::Spacing();
    return changed;
}
inline void About(const char* heading = "Account risk", const char* body = risk_text) {
    skin::SeparatorText(heading);
    ImGui::TextWrapped("%s", body);
}
}
