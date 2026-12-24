// SPDX-License-Identifier: MIT
namespace cvar_presets {
struct Selection {
    Names names;
    uint64_t revision = 0;
    bool active = false;
    CVarCategoryTree tree;
    std::string search, filter;
    std::vector<size_t> rows;
    size_t entries = SIZE_MAX, total = 0, visible = 0;
};
Selection selection;

// Keep the collapse target separate from the switch / selection checkbox.
bool Heading(const std::string& group, const char* label, float gutter, bool filtering,
             bool* paused, const std::vector<size_t>* checklist) {
    ImGui::PushID(group.c_str());
    const bool inherited = cvar_categories::AncestorPaused(group);
    bool enabled = !cvar_categories::paused.contains(group);
    bool open = true;
    if (ImGui::BeginTable("##category",2,ImGuiTableFlags_NoSavedSettings | ImGuiTableFlags_NoPadOuterX)) {
        ImGui::TableSetupColumn("Heading",ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Action",ImGuiTableColumnFlags_WidthFixed,
                                checklist ? ImGui::GetFrameHeight() : ImGui::GetFontSize()*3.6f);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        if (gutter > 0) open = skin::Subsection(label,gutter,filtering);
        else if (filtering) skin::SeparatorText(label);
        else {
            ImGui::SetNextItemOpen(true,ImGuiCond_Once);
            open = skin::CollapsingHeader(label);
        }
        ImGui::TableNextColumn();
        if (checklist) {
            bool all = std::all_of(checklist->begin(),checklist->end(),[](size_t i) {
                return selection.names.contains(console_graphics_settings[i].name);
            });
            if (skin::Checkbox("##select_group",&all)) {
                for (auto i : *checklist) {
                    const auto& name = console_graphics_settings[i].name;
                    if (all) selection.names.insert(name);
                    else selection.names.erase(name);
                }
            }
            ImGui::SetItemTooltip("%s %zu %s",all ? "Deselect" : "Select",checklist->size(),
                                  filtering ? "matching controls" : "controls");
        } else {
            ImGui::BeginDisabled(inherited);
            if (skin::SettingCheckbox("##enabled",&enabled)) cvar_categories::Set(group,enabled);
            ImGui::EndDisabled();
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                ImGui::SetTooltip("%s",inherited ? "Paused by the parent category." :
                    enabled ? "Pause this category and keep individual settings." : "Resume this category.");
        }
        ImGui::EndTable();
    }
    ImGui::PopID();
    if (paused) *paused = inherited || !enabled;
    return open;
}

bool CategoryHeader(const std::string& group, const char* label, float gutter, bool filtering, bool* paused) {
    return Heading(group,label,gutter,filtering,paused,nullptr);
}

bool DrawDelete(const char* search, const char* filter, std::string* message,
                const std::vector<std::string>& groups, const std::vector<size_t>& rows) {
    auto& state = selection;
    if (!state.active) {
        if (ImGui::GetContentRegionAvail().x > ImGui::GetFontSize()*27) ImGui::SameLine();
        if (!skin::Button("Delete mode")) return false;
        state = {};
        state.revision = cvar_setup_revision;
        state.active = true;
        message->clear();
    }
    const bool stale = state.revision != cvar_setup_revision;
    if (stale) {
        state.names.clear();
        state.revision = cvar_setup_revision;
    }
    const bool filtered = *search || *filter;
    // Linked children can match a filter without their leader. Cache that
    // extra selection tree until the editor changes or a restoration finishes.
    if (stale || state.search != search || state.filter != filter ||
        state.entries != console_graphics_settings.size() || state.rows != rows) {
        state.tree = {};
        state.search = search;
        state.filter = filter;
        state.entries = console_graphics_settings.size();
        state.rows = rows;
        state.total = state.visible = 0;
        std::unordered_map<size_t,std::vector<size_t>> children;
        std::map<std::string_view,std::vector<size_t>> items;
        for (size_t i = 0; i < console_graphics_settings.size(); ++i) {
            const auto parent = console_graphics_settings[i].linked_to;
            if (parent != SIZE_MAX) children[parent].push_back(i);
        }
        const auto include = [&](size_t i, const std::string& group) {
            const auto& row = console_graphics_settings[i];
            if (!row.saved || row.removed || row.widget == GraphicsWidget::Unlock) return;
            ++state.total;
            if (filtered) {
                const auto text = row.name+" "+row.label+" "+group;
                const auto matches = [&](const char* q) {
                    return !*q || std::search(text.begin(),text.end(),q,q+std::strlen(q),
                        [](unsigned char a,unsigned char b){return std::tolower(a)==std::tolower(b);}) != text.end();
                };
                if (!matches(search) || !matches(filter)) return;
            }
            ++state.visible;
            items[group].push_back(i);
        };
        for (auto i : rows) {
            const auto& group = console_graphics_settings[i].category;
            include(i,group);
            if (const auto it = children.find(i); it != children.end())
                for (auto member : it->second) include(member,group);
        }
        for (const auto& group : groups)
            if (auto it = items.find(group); it != items.end()) state.tree.Add(group,std::move(it->second));
        OrderPresetCategories(&state.tree);
    }
    const auto width = ImGui::GetContentRegionAvail().x;
    const auto half = (width-ImGui::GetStyle().ItemSpacing.x)*.5f;
    if (skin::Button(filtered ? "Select filtered" : "Select all",{half,0}))
        for (const auto i : state.tree.nodes.front().children)
            for (auto n : state.tree.nodes[i].visible) state.names.insert(console_graphics_settings[n].name);
    ImGui::SameLine();
    if (skin::Button("Deselect all",{-1,0})) state.names.clear();
    ImGui::BeginDisabled(state.names.empty() || !cvar_dialog.pending.empty());
    const auto remove = "Delete ("+std::to_string(state.names.size())+")";
    constexpr char id[] = "Delete selected CVars";
    if (skin::Button(remove.c_str(),{half,0})) ImGui::OpenPopup(id);
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (skin::Button("Cancel",{-1,0})) { state = {}; return true; }
    ImGui::SetNextWindowSize({std::min(ImGui::GetIO().DisplaySize.x*.9f,ImGui::GetFontSize()*28.f),0});
    if (skin::BeginPopupModal(id,nullptr,ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextWrapped("Delete %zu of %zu saved controls, including copies in other applied presets?",state.names.size(),state.total);
        ImGui::TextWrapped("Your preset library stays intact.");
        ImGui::BeginDisabled(state.names.empty());
        const bool remove_now = skin::Button("Delete");
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (stale || skin::Button("Cancel") || remove_now) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        if (remove_now && !stale) {
            auto plan = Delete(state.names);
            if (Commit(&plan,message)) state = {};
            return true;
        }
    }
    ImGui::TextDisabled("%zu shown    %zu selected",state.visible,state.names.size());
    const bool details = width >= ImGui::GetFontSize()*33;
    const float gutter = std::min(ImGui::GetFontSize()*1.45f,width*.06f);
    state.tree.Visit([&](const CVarCategoryTree::Node& node) {
        const auto& group = node.path;
        const float indent = std::min((node.depth-1)*gutter,width*.24f);
        const float offset = std::max(0.f,indent-gutter);
        if (offset > 0) ImGui::Indent(offset);
        const bool open = Heading(group,node.title.empty() ? "Custom" : node.title.c_str(),
                                  node.depth > 1 ? gutter : 0,filtered,nullptr,&node.visible);
        if (offset > 0) ImGui::Unindent(offset);
        if (!open || node.direct.empty()) return open;
        if (indent > 0) ImGui::Indent(indent);
        ImGui::PushID(group.c_str());
        if (ImGui::BeginTable("##deletion",details ? 2 : 1,ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchSame)) {
            ImGuiListClipper clip;
            clip.Begin(static_cast<int>(node.direct.size()));
            while (clip.Step()) for (int n = clip.DisplayStart; n < clip.DisplayEnd; ++n) {
                const auto& row = console_graphics_settings[node.direct[n]];
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::PushID(row.name.c_str());
                bool selected = state.names.contains(row.name);
                if (skin::Checkbox(row.label.empty() ? row.name.c_str() : row.label.c_str(),&selected)) {
                    if (selected) state.names.insert(row.name);
                    else state.names.erase(row.name);
                }
                ImGui::SetItemTooltip("%s\n%s",row.label.c_str(),row.name.c_str());
                ImGui::PopID();
                if (details) {
                    ImGui::TableNextColumn();
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextDisabled("%s",row.name.c_str());
                }
            }
            ImGui::EndTable();
        }
        ImGui::PopID();
        if (indent > 0) ImGui::Unindent(indent);
        return true;
    });
    return true;
}
} // namespace cvar_presets
