// SPDX-License-Identifier: MIT
#pragma once
#include "ui_target.hpp"

namespace silverpalace::ui_widgets {
// Match the selected UWidget to its own visual ancestors, never to siblings.
// The full ownership path is checked before using the cached hierarchy. Opacity
// is intentionally ignored so an auto-hidden button can reveal itself.
inline std::vector<uintptr_t> FocusPath(ui_capture::ReadMemory read,
    const std::unordered_map<uintptr_t, ui_capture::WidgetNode>& snapshot, uintptr_t selected) {
    const auto found = snapshot.find(selected);
    if (found == snapshot.end()) return {};
    std::vector<uintptr_t> path;
    for (unsigned depth = 0; selected && depth < 128; ++depth) {
        const auto node = snapshot.find(selected);
        if (node == snapshot.end() || std::find(path.begin(), path.end(), selected) != path.end()) return {};
        ui_hide::Target target(read, node->second.binding); ui_hide::State state{};
        if (!target.OwnsRoot() || target.Read(&state) != ui_hide::Access::Live || state.visibility == 1 || state.visibility == 2) return {};
        if (node->second.active_index_field) {
            int32_t active = -1;
            if (!read(node->second.active_index_field, &active, sizeof(active)) || active != node->second.active_index) return {};
        }
        path.push_back(selected);
        if (selected == found->second.binding.root.widget.address) return path;
        selected = node->second.parent;
    }
    return {};
}
}
