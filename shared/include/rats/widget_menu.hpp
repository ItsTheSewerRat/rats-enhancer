// SPDX-License-Identifier: MIT
#pragma once
#include <imgui.h>
#include <rats/overlay.hpp>
#include <rats/widget_visibility.hpp>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <string>
#include <vector>

namespace rats::ui::widgets {
struct MenuRow {
    const char* id;
    const char* label;
    int group;
    Rule rule;
    unsigned capabilities = Hover | GroupHover | AutoHide | Transparency;
    bool defaults = false, independent = true, available = false, hidden = false;
    const char* status = nullptr;
    bool inheritable = true;
};
struct MenuState { int group = 0; std::string selection; char filter[128]{}; };

inline bool Checkbox(const char* id, const char* text, bool* value) {
    if (skin::current && skin::current->decoration) return skin::SettingCheckbox(id,value);
    ImGui::PushID(id); ImGui::BeginGroup();
    bool changed = rats::ui::skin::Checkbox("##value", value);
    ImGui::SameLine(0, ImGui::GetStyle().ItemInnerSpacing.x);
    ImGui::TextWrapped("%s", text);
    if (ImGui::IsItemClicked()) { *value = !*value; changed = true; }
    ImGui::EndGroup(); ImGui::PopID();
    return changed;
}

inline bool DrawRule(Rule* rule, unsigned capabilities, const char* (*translate)(const char*) = nullptr,
    const char* (*label)(const char*) = nullptr) {
    const auto tr = [&](const char* text) { return translate ? translate(text) : text; };
    const auto id = [&](const char* text) { return label ? label(text) : tr(text); };
    const auto check = [&](const char* text, bool* value) {
        return Checkbox(id(text), tr(text), value);
    };
    bool changed = false, hidden = rule->mode == 1, automatic = rule->mode == 2;
    if (capabilities & Transparency) {
        skin::SettingLabel(tr("Transparency"));
        changed |= rats::ui::skin::SliderInt("##transparency", &rule->transparency, 0, 100, tr("%d%%"));
        ImGui::SetItemTooltip("%s", tr("Transparency when shown, including automatic reveals."));
    }
    changed |= check("Hide", &hidden);
    ImGui::BeginDisabled(hidden);
    if (capabilities & AutoHide) {
        changed |= check("Auto-hide", &automatic);
        if (automatic) {
            skin::SettingLabel(tr("Hide delay (seconds)"));
            changed |= rats::ui::skin::SliderInt("##delay", &rule->delay_seconds, 3, 300);
            if (capabilities & Hover) {
                changed |= check("Reveal on hover", &rule->reveal_hover);
                ImGui::SetItemTooltip("%s", tr("Reveal only this element while the pointer is over it."));
            }
            if (capabilities & GroupHover) {
                changed |= check("Reveal group on hover", &rule->reveal_group_hover);
                ImGui::SetItemTooltip("%s", tr("Reveal this element when any element in its group is hovered. Enable on Group defaults to reveal the group together."));
            }
            if (capabilities & Focus) {
                changed |= check("Reveal on keyboard / controller focus", &rule->reveal_focus);
                ImGui::SetItemTooltip("%s", tr("Reveal this element when selected through keyboard or controller menu navigation. Moving the character or pressing unrelated keys does not reveal it."));
            }
            if (capabilities & Notification) changed |= check("Reveal on notification", &rule->reveal_notification);
            if (capabilities & Quest) changed |= check("Reveal on quest update", &rule->reveal_quest);
            if (capabilities & Chat) changed |= check("Reveal on chat update", &rule->reveal_chat);
            if (capabilities & Combat) changed |= check("Reveal in combat", &rule->reveal_combat);
            if (capabilities & Concerto) changed |= check("Reveal when Intro is ready", &rule->reveal_concerto);
        }
    }
    ImGui::EndDisabled();
    if (changed) rule->mode = hidden ? 1 : automatic ? 2 : 0;
    return changed;
}

// The frontend edits snapshots only. The caller publishes changed rows and
// resolves instances on its engine thread. Stable IDs survive list rebuilding.
template<class Changed, class Hotkey>
void DrawMenu(MenuState* state, const std::vector<const char*>& groups, std::vector<MenuRow>* rows,
    Changed changed, Hotkey hotkey, const char* (*translate)(const char*) = nullptr, const char* (*label)(const char*) = nullptr,
    bool (*element)(const MenuRow&, bool, const char*) = nullptr) {
    if (groups.empty()) return;
    const auto tr = [&](const char* text) { return translate ? translate(text) : text; };
    state->group = std::clamp(state->group, 0, static_cast<int>(groups.size()) - 1);
    skin::SettingLabel(tr("HUD group"));
    if (skin::BeginCombo("##widget_group", tr(groups[state->group]))) {
        for (size_t i = 0; i < groups.size(); ++i)
            if (skin::ComboOption(tr(groups[i]), state->group == static_cast<int>(i))) {
                state->group = static_cast<int>(i); state->selection.clear();
                if (skin::current && skin::current->decoration) state->filter[0]=0;
            }
        ImGui::EndCombo();
    }
    const auto* decoration=skin::current ? skin::current->decoration : nullptr;
    const bool wide = ImGui::GetContentRegionAvail().x > ImGui::GetFontSize() * 30.f;
    int selected = -1;
    std::vector<size_t> order;
    for (bool defaults : {true, false}) for (size_t i = 0; i < rows->size(); ++i)
        if ((*rows)[i].group == state->group && (*rows)[i].defaults == defaults) order.push_back(i);
    const bool list=decoration && order.size()>1;
    if (!decoration || list) {
        ImGui::SetNextItemWidth(-1.f);
        skin::SearchField("##widget_filter",tr("Filter elements"),state->filter,sizeof(state->filter));
        if (*state->filter) {
            std::erase_if(order, [&](size_t i) {
                const auto* text=tr((*rows)[i].label);
                const auto* end=text+std::strlen(text);
                return std::search(text,end,state->filter,state->filter+std::strlen(state->filter),
                    [](unsigned char a,unsigned char b) { return std::tolower(a)==std::tolower(b); })==end;
            });
        }
    }
    if (!order.empty() && (state->selection.empty() || (decoration && std::none_of(order.begin(),order.end(),
            [&](size_t i) { return state->selection==(*rows)[i].id; }))))
        state->selection=(*rows)[order.front()].id;
    const bool scroll=list && order.size()>6;
    if (scroll) {
        ImGui::PushID(state->group);
        ImGui::BeginChild("##widget_elements",{0,ImGui::GetFrameHeightWithSpacing()*6});
    }
    if (decoration || ImGui::BeginTable("##widget_elements", wide ? 2 : 1, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY,
        ImVec2(0, ImGui::GetTextLineHeightWithSpacing() * 8))) {
        if (!decoration) {
            ImGui::TableSetupColumn(tr("Element"), ImGuiTableColumnFlags_WidthStretch);
            if (wide) ImGui::TableSetupColumn(tr("Rule"), ImGuiTableColumnFlags_WidthStretch, .6f);
            ImGui::TableHeadersRow();
        }
        for (const auto i : order) {
            auto& row = (*rows)[i];
            const auto* text = tr(row.label);
            if (state->selection == row.id) selected = static_cast<int>(i);
            const auto* mode=tr(row.rule.mode == 1 ? "Hidden" : row.rule.mode == 2 ? "Auto-hide" : "Game default");
            const auto* inherited=row.defaults || row.independent ? "" : tr("(inherited)");
            if (decoration) {
                if (!list) continue;
                ImGui::PushID(row.id);
                const bool current = state->selection == row.id;
                bool clicked;
                if (element) clicked = element(row,current,mode);
                else {
                    std::string detail=mode;
                    if (*inherited) detail.append(" ").append(inherited);
                    clicked = decoration->choice(text,current,detail.c_str());
                }
                if (clicked) {
                    state->selection=row.id;
                    selected=static_cast<int>(i);
                }
                ImGui::PopID();
                continue;
            }
            ImGui::PushID(row.id); ImGui::TableNextRow(); ImGui::TableNextColumn();
            if (ImGui::Selectable(text, state->selection == row.id, ImGuiSelectableFlags_SpanAllColumns)) {
                state->selection = row.id; selected = static_cast<int>(i);
            }
            if (wide) ImGui::TableNextColumn();
            ImGui::TextDisabled("%s%s%s",mode,*inherited?" ":"",inherited);
            ImGui::PopID();
        }
        if (!decoration) ImGui::EndTable();
    }
    if (scroll) { ImGui::EndChild(); ImGui::PopID(); }
    if (selected < 0) return;
    auto& row = (*rows)[selected];
    ImGui::PushID(row.id);
    if (!list || scroll) skin::SeparatorText(tr(row.label));
    else ImGui::Spacing();
    if (row.inheritable && !row.defaults && Checkbox(label ? label("Override group settings") : tr("Override group settings"),
        tr("Override group settings"), &row.independent)) changed(selected, true);
    ImGui::BeginDisabled(!row.defaults && !row.independent);
    if (DrawRule(&row.rule, row.capabilities, translate, label)) changed(selected, false);
    ImGui::EndDisabled();
    hotkey(selected);
    StatusText(tr(row.status ? row.status : !row.available ? "Unavailable" : row.hidden ? "Hidden" : "Shown"));
    ImGui::PopID();
}
}
