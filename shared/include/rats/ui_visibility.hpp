// SPDX-License-Identifier: MIT
#pragma once
#include <rats/overlay.hpp>

namespace rats::ui {
// Render-only integration: each enhancer owns settings, input polling, widget
// definitions and restoration on its engine thread. Call with a state snapshot.
struct VisibilityMenu {
    bool enabled = true, hidden = false;
    const char* status = nullptr;
    void (*set_enabled)(bool) = nullptr;
    void (*set_hidden)(bool) = nullptr;
    void (*draw_hotkey)() = nullptr;
    void (*draw_widgets)() = nullptr;
    void (*reset)() = nullptr;
    const char* (*translate)(const char*) = nullptr;
    const char* (*label)(const char*) = nullptr;
};

inline void DrawVisibilityMenu(const VisibilityMenu& menu) {
    const auto tr = [&](const char* text) { return menu.translate ? menu.translate(text) : text; };
    const auto label = [&](const char* text) { return menu.label ? menu.label(text) : tr(text); };
    bool enabled = menu.enabled, hidden = menu.hidden;
    if (ImGui::Checkbox(label("Enable UI controls"), &enabled) && menu.set_enabled) menu.set_enabled(enabled);
    for (const auto color : {ImGuiCol_FrameBg, ImGuiCol_FrameBgHovered, ImGuiCol_FrameBgActive, ImGuiCol_CheckMark,
             ImGuiCol_SliderGrab, ImGuiCol_SliderGrabActive, ImGuiCol_Header, ImGuiCol_HeaderHovered, ImGuiCol_HeaderActive})
        ImGui::PushStyleColor(color, TintColor(color, 0x4EA8DE));
    const bool wide = ImGui::GetContentRegionAvail().x >= ImGui::GetFontSize() * 22.f;
    if (ImGui::BeginTable("##ui_visibility_controls", wide && menu.draw_hotkey ? 2 : 1, ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Setting", ImGuiTableColumnFlags_WidthStretch);
        if (wide && menu.draw_hotkey) ImGui::TableSetupColumn("Hotkey", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 7.f);
        ImGui::TableNextRow(); ImGui::TableNextColumn();
        if (ImGui::Checkbox(label("Hide UI"), &hidden) && menu.set_hidden) menu.set_hidden(hidden);
        ImGui::SetItemTooltip("%s", tr("Hide the game UI."));
        if (menu.draw_hotkey) {
            if (!wide) ImGui::TableNextRow();
            ImGui::TableNextColumn();
            menu.draw_hotkey();
        }
        ImGui::EndTable();
    }
    if (menu.status && *menu.status) StatusText(tr(menu.status));
    if (menu.draw_widgets) { ImGui::Spacing(); menu.draw_widgets(); }
    ImGui::PopStyleColor(9);
    if (menu.reset) {
        ImGui::Spacing();
        if (ImGui::Button(label("Reset UI settings"))) menu.reset();
    }
}
}
