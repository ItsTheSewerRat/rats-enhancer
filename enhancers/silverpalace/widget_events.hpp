// SPDX-License-Identifier: MIT
#pragma once
#include "widget_catalog.hpp"
#include "ui_target.hpp"
#include <array>
#include <cstdint>
#include <string_view>

namespace silverpalace::ui_widgets {
inline bool QuestText(unsigned source, std::string_view name) {
    return ((source & (MainQuest | PointOfInterest))
        && (name == "TextBlock_TaskTitle" || name == "Text_ActionName" || name == "Text_ActionName_1" || name == "RichText_Operation"))
        || ((source & Dungeon) && (name == "SPRichTextBlock_Tip" || name == "Txt_Requirement" || name == "Txt_Title"));
}
inline bool QuestState(unsigned source, std::string_view type) {
    return (source & Dungeon) && type == "/Game/UI/Common/UIBP_P/CommonSubModule/SubModule_AbyssEntranceUI/UMG_AbyssEntranceUI_StarRequirement.UMG_AbyssEntranceUI_StarRequirement_C";
}
// Text data identity changes on the game's SetText updates. Appearance is an
// event too, but repeated discovery and hidden/pooled data changes are not.
struct ContentEvent {
    std::array<uintptr_t, 2> previous{};
    bool sampled = false, visible = false;
    bool Observe(const std::array<uintptr_t, 2>& value, bool shown) {
        const bool changed = shown && (!sampled || !visible || previous != value);
        previous = value; visible = shown; sampled = true;
        return changed;
    }
};
// Reuse ancestor results only within one observation tick. GameState removes
// addon-owned opacity/visibility while preserving newer writes from the game.
template<class GameState>
bool GameVisible(ui_capture::ReadMemory read, const std::unordered_map<uintptr_t, ui_capture::WidgetNode>& snapshot,
    uintptr_t address, std::unordered_map<uintptr_t, bool>* cache, GameState game_state) {
    std::vector<uintptr_t> path;
    bool visible = false;
    for (unsigned depth = 0; address && depth < 128; ++depth) {
        if (const auto saved = cache->find(address); saved != cache->end()) { visible = saved->second; break; }
        if (std::find(path.begin(), path.end(), address) != path.end()) break;
        path.push_back(address);
        const auto node = snapshot.find(address);
        if (node == snapshot.end()) break;
        ui_hide::Target target(read, node->second.binding); ui_hide::State state{};
        if (!target.OwnsRoot() || target.Read(&state) != ui_hide::Access::Live) break;
        if (node->second.active_index_field) {
            int32_t active = -1;
            if (!read(node->second.active_index_field, &active, sizeof(active)) || active != node->second.active_index) break;
        }
        state = game_state(address, state);
        if (state.visibility == 1 || state.visibility == 2 || state.opacity <= 0.f) break;
        if (address == node->second.binding.root.widget.address) { visible = true; break; }
        address = node->second.parent;
    }
    for (const auto item : path) cache->emplace(item, visible);
    return visible;
}
}
