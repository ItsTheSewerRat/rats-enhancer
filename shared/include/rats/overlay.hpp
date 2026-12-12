#pragma once
#include <rats/addon.hpp>
#include <algorithm>
#include <array>
#include <cstddef>

namespace rats::ui {
inline void StatusText(const char* text) {
    ImGui::PushTextWrapPos(0.f);
    ImGui::TextDisabled("%s", text);
    ImGui::PopTextWrapPos();
}

struct Page {
    const char* label;
    unsigned tint;
};

inline constexpr char risk_text[] =
    "ReShade loads this addon into the game process. Depending on the feature, it can read or change "
    "live game state or intercept game functions. Anti-cheat software may detect this, and using "
    "the addon can result in an account warning or ban.";

class Frame {
public:
    Frame() {
        ImGui::PushID("RatsEnhancer");
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 2.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f, 2.0f));
        ImGui::TextUnformatted(addon::name);
        ImGui::SameLine();
        ImGui::TextDisabled("v%s", addon::version);
        ImGui::Separator();
    }
    Frame(const Frame&) = delete;
    Frame& operator=(const Frame&) = delete;
    ~Frame() { ImGui::PopStyleVar(2); ImGui::PopID(); }
};

inline ImVec4 TintColor(ImGuiCol base, unsigned tint) {
    ImVec4 color = ImGui::GetStyleColorVec4(base);
    float hue, saturation, value, accent_hue, unused_s, unused_v;
    ImGui::ColorConvertRGBtoHSV(((tint >> 16) & 255) / 255.f, ((tint >> 8) & 255) / 255.f,
        (tint & 255) / 255.f, accent_hue, unused_s, unused_v);
    ImGui::ColorConvertRGBtoHSV(color.x, color.y, color.z, hue, saturation, value);
    ImGui::ColorConvertHSVtoRGB(accent_hue, saturation, value, color.x, color.y, color.z);
    return color;
}

template<std::size_t N, std::size_t P>
bool Navigation(int& page, char (&search)[N], const Page (&pages)[P],
                const char* search_hint = "Search all settings...", const char* clear_label = "Clear search") {
    ImGui::SetNextItemWidth(-1.f);
    bool changed = ImGui::InputTextWithHint("##search", search_hint, search, N);
    if (search[0]) {
        if (ImGui::SmallButton(clear_label)) { search[0] = '\0'; changed = true; }
        ImGui::Spacing();
        return changed;
    }
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.f, 3.f));
    ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(.5f, .5f));
    const float available = std::max(1.f, ImGui::GetContentRegionAvail().x);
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
            ImGui::PushStyleColor(ImGuiCol_Button, TintColor(page == static_cast<int>(i) ? ImGuiCol_TabSelected : ImGuiCol_Tab, item.tint));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, TintColor(ImGuiCol_TabHovered, item.tint));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, TintColor(ImGuiCol_TabSelected, item.tint));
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
    ImGui::SeparatorText(heading);
    ImGui::TextWrapped("%s", body);
}
}
