// SPDX-License-Identifier: MIT
namespace cvar_presets {
// Snapshot the stack once when the dialog opens. Covered or disabled presets
// still have their own values, independent of the current live winners.
struct PersonalDraft {
    struct Source {
        Layer layer;
        std::vector<unsigned char> picked;
        std::vector<std::string> category_order;
        std::vector<CVarCategoryTree::Node> groups;

        void CountVisible() {
            for (auto& group : groups)
                group.count = std::count_if(group.visible.begin(),group.visible.end(),
                    [&](size_t n){return picked[n] != 0;});
        }
    };
    uint64_t revision = cvar_setup_revision;
    std::vector<Source> sources;
    std::vector<std::string> category_order;
    Owners winners;
    size_t selected = 0;
    char filter[128]{};
    std::string error, library_error, activation_error;
    std::optional<Preview> activation;
    decltype(ImportReview::shared_hotkeys) shared_hotkeys;
    bool share_keys = false;

    PersonalDraft() {
        auto stack = Current();
        Names assigned;
        for (size_t i = 1; i < stack.size(); ++i)
            for (const auto& row : stack[i].rows) assigned.insert(row.name);
        stack.front().title = "My controls";
        sources.reserve(stack.size());
        std::map<std::string,std::string_view,std::less<>> relative;
        for (auto& layer : stack) {
            auto& source = sources.emplace_back();
            source.layer = std::move(layer);
            source.picked.resize(source.layer.rows.size());
            if (source.layer.Personal() && source.layer.enabled) {
                const Layer::Categories category(source.layer);
                for (const auto& row : source.layer.rows)
                    if (row.parent.empty()) relative[category(row.category)] = row.category;
            }
        }
        // The live layout includes each personal preset's heading. The picker
        // and the saved snapshot use paths relative to that heading.
        for (const auto& path : cvar_category_order) {
            if (const auto it = relative.find(path); it != relative.end()) category_order.emplace_back(it->second);
            category_order.push_back(path);
        }
        // A linked group is a single choice. Never include a partial group
        // just because one of its members also occurs in another preset.
        auto& manual = sources.front();
        Names covered;
        for (const auto& row : manual.layer.rows)
            if (assigned.contains(row.name)) covered.insert(row.parent.empty() ? row.name : row.parent);
        for (size_t n = 0; n < manual.layer.rows.size(); ++n) {
            const auto& row = manual.layer.rows[n];
            manual.picked[n] = !covered.contains(row.parent.empty() ? row.name : row.parent);
        }
        Filter();
        Update();
    }

    // Reading another library entry is local to the picker. It never
    // activates the preset or changes the live priority order.
    void Include(const std::string& id, const std::string& name, const char* setup) {
        Layer layer{id,name,{},true,{}};
        SharedCVarLayout layout;
        if (!Parse(&layer,setup,&layout,&library_error)) return;
        auto& source = sources.emplace_back();
        source.layer = std::move(layer);
        source.category_order = std::move(layout.categories);
        source.picked.assign(source.layer.rows.size(),true);
        filter[0] = 0;
        Filter();
        Update();
    }

    void Filter() {
        auto* end = filter+std::strlen(filter);
        const auto matches = [&](std::string_view value) {
            return std::search(value.begin(),value.end(),filter,end,
                [](unsigned char a,unsigned char b){return std::tolower(a)==std::tolower(b);}) != value.end();
        };
        for (auto& source : sources) {
            const auto& layer = source.layer;
            const bool all = !*filter || matches(layer.title);
            CVarCategoryTree tree;
            auto& groups = tree.nodes;
            groups.front().title = layer.title+(layer.enabled ? "" : " (off)");

            // Keep the original indices for selection and export. The tree
            // only changes when the source list or search query changes.
            std::map<std::string_view,std::vector<size_t>> by_category;
            std::vector<std::string_view> order;
            std::map<std::string,std::string_view,CVarNameLess> leaders;
            for (const auto& row : layer.rows)
                if (row.combined) leaders.emplace(row.name,row.category);
            for (size_t n = 0; n < layer.rows.size(); ++n) {
                const auto& row = layer.rows[n];
                const auto leader = row.parent.empty() ? leaders.end() : leaders.find(row.parent);
                std::string_view category = leader == leaders.end() ? std::string_view(row.category) : leader->second;
                if (category.empty()) category = "Custom";
                if (!all && !matches(row.name) && !matches(row.label) && !matches(category)) continue;
                auto& members = by_category[category];
                if (members.empty()) order.push_back(category);
                members.push_back(n);
                groups.front().visible.push_back(n);
            }
            const auto append = [&](std::string_view category) {
                const auto it = by_category.find(category);
                if (it == by_category.end()) return;
                const auto root = CVarCategoryRoot(category);
                const bool preset_root = (layer.id == alteria_id && root == "AlteriaX") ||
                    (!layer.id.empty() && root == layer.title);
                if (preset_root && root == category) groups.front().direct = std::move(it->second);
                else {
                    if (preset_root) category.remove_prefix(root.size()+kCVarCategorySeparator.size());
                    tree.Add(category,std::move(it->second));
                }
                by_category.erase(it);
            };
            for (const auto& category : source.category_order.empty() ? category_order : source.category_order)
                append(category);
            for (const auto category : order) append(category);
            source.groups = std::move(tree.nodes);
            source.CountVisible();
        }
    }

    void Update() {
        activation.reset();
        winners.clear();
        selected = 0;
        error.clear();
        activation_error.clear();
        shared_hotkeys.clear();
        share_keys = false;
        for (size_t i = 0; i < sources.size(); ++i) {
            auto& source = sources[i];
            for (size_t n = 0; n < source.picked.size(); ++n) {
                if (!source.picked[n]) continue;
                const auto& name = source.layer.rows[n].name;
                auto& winner = winners[name];
                if (!winner || source.layer.Rank(name) >= sources[winner].layer.Rank(name)) winner = i;
                ++selected;
            }
        }
        if (winners.size() > kMaxCustomCVars) error = "Too many controls. Select up to 4,096 CVars.";
        for (size_t i = 0; i < sources.size(); ++i) {
            const auto& source = sources[i];
            for (size_t n = 0; n < source.picked.size(); ++n) {
                const auto& row = source.layer.rows[n];
                if (!source.picked[n] || row.parent.empty()) continue;
                const auto parent = winners.find(row.parent);
                if (parent == winners.end() || (parent->second == i) != (winners.at(row.name) == i)) {
                    error = "Choose one source for the linked group "+row.parent+".";
                    return;
                }
            }
        }
    }

    void Pick(size_t i, size_t index, bool include, size_t group = 0) {
        auto& source = sources[i];
        if (index == SIZE_MAX && !group && !*filter) std::fill(source.picked.begin(),source.picked.end(),include);
        else {
            Names groups;
            const auto select = [&](size_t n) {
                const auto& row = source.layer.rows[n];
                if (row.parent.empty() && !row.combined) source.picked[n] = include;
                else groups.insert(row.parent.empty() ? row.name : row.parent);
            };
            if (index == SIZE_MAX) for (auto n : source.groups[group].visible) select(n);
            else select(index);
            if (!groups.empty()) for (size_t n = 0; n < source.picked.size(); ++n) {
                const auto& row = source.layer.rows[n];
                if (groups.contains(row.parent.empty() ? row.name : row.parent)) source.picked[n] = include;
            }
        }
        source.CountVisible();
        Update();
    }

    std::string Export() const {
        if (revision != cvar_setup_revision || !error.empty() || winners.empty()) return {};
        Rows rows;
        rows.reserve(winners.size());
        for (size_t i = 0; i < sources.size(); ++i) {
            const auto& source = sources[i];
            for (size_t n = 0; n < source.picked.size(); ++n) {
                const auto& row = source.layer.rows[n];
                if (source.picked[n] && winners.at(row.name) == i) rows.push_back(row);
            }
        }
        return ExportCVarSetup(rows,category_order);
    }

    // Saving appends one snapshot at highest priority. Only publish the
    // library entry after the stack accepts the same data it will later load.
    bool SaveAndActivate(const std::string& label, size_t index, std::vector<Personal>* library) {
        if (revision != cvar_setup_revision || preset_update.Pending() || !cvar_dialog.pending.empty()) {
            activation_error = "Controls changed. Reopen this window to select them again.";
            return false;
        }
        if (index > library->size() || (index == library->size() && index >= 128) || winners.empty() || !error.empty())
            return false;
        Personal item{{},label,Export()};
        if (item.setup.empty() || item.setup.size() > kMaxCVarSetupBytes) {
            activation_error = "Select fewer controls. The preset exceeds 128 MiB.";
            return false;
        }
        if (index < library->size()) item.id = (*library)[index].id;
        else {
            unsigned number = 0;
            do { item.id = "user."+std::to_string(number++); }
            while (Find(saved,item.id) || std::any_of(library->begin(),library->end(),
                [&](const auto& p){return p.id == item.id;}));
        }
        if (!activation || activation->change->stack.back().id != item.id ||
            activation->change->stack.back().title != label) {
            Layer layer{item.id,item.name,{},true,{}};
            if (!Parse(&layer,item.setup.c_str(),nullptr,&activation_error)) return false;
            // Keep the live layout. A subset's order would move unselected controls.
            auto& review = activation.emplace();
            review.change = Add(std::move(layer),false);
            CollectConflicts(review.change->stack,review.change->stack.size()-1,&review.conflicts);
        }
        if (activation->answered < activation->conflicts.size()) return false;
        auto& plan = *activation->change;
        if (shared_hotkeys != plan.review.shared_hotkeys) {
            shared_hotkeys = plan.review.shared_hotkeys;
            share_keys = false;
        }
        if (!Commit(&plan,&activation_error,share_keys)) return false;
        if (index == library->size()) library->push_back(std::move(item));
        else (*library)[index] = std::move(item);
        StorePersonal(index,&(*library)[index]);
        rats::config::Set(kConfigSection,"Preset.Count",unsigned(library->size()));
        return true;
    }
};

void DrawPersonalGroup(PersonalDraft* draft, size_t i, size_t index) {
    const auto& source = draft->sources[i];
    const auto& group = source.groups[index];
    const float em = ImGui::GetFontSize();
    const bool filtering = *draft->filter != 0;
    bool open = false;
    ImGui::PushID(group.title.c_str());
    if (ImGui::BeginTable("##heading",3,ImGuiTableFlags_NoPadOuterX | ImGuiTableFlags_NoSavedSettings)) {
        ImGui::TableSetupColumn("Heading",ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Included",ImGuiTableColumnFlags_WidthFixed,em*6.f);
        ImGui::TableSetupColumn("All",ImGuiTableColumnFlags_WidthFixed,ImGui::GetFrameHeight());
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        if (index) open = skin::Subsection(group.title.c_str(),em*1.35f,filtering);
        else if (filtering) {
            skin::SeparatorText(group.title.c_str());
            open = true;
        } else {
            ImGui::SetNextItemOpen(!i && group.visible.size() <= 6,ImGuiCond_Once);
            open = skin::CollapsingHeader(group.title.c_str());
        }
        ImGui::SetItemTooltip("%s",group.title.c_str());
        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("%zu / %zu",group.count,group.visible.size());
        ImGui::TableNextColumn();
        bool all = group.count == group.visible.size();
        if (skin::Checkbox("##whole",&all)) draft->Pick(i,SIZE_MAX,all,index);
        ImGui::SetItemTooltip("%s %s",all ? "Deselect" : "Select",filtering ? "matching controls" : "all controls");
        ImGui::EndTable();
    }
    if (open) {
        const auto indent = std::clamp(ImGui::GetContentRegionAvail().x-em*14.f,0.f,em);
        if (indent > 0) ImGui::Indent(indent);
        if (!group.direct.empty() && ImGui::BeginTable("##controls",2,ImGuiTableFlags_NoSavedSettings | ImGuiTableFlags_RowBg)) {
            ImGui::TableSetupColumn("Control",ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("Value",ImGuiTableColumnFlags_WidthFixed,em*6.f);
            ImGuiListClipper clip;
            clip.Begin(static_cast<int>(group.direct.size()));
            while (clip.Step()) for (int j = clip.DisplayStart; j < clip.DisplayEnd; ++j) {
                const auto n = group.direct[j];
                const auto& row = source.layer.rows[n];
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::PushID(static_cast<int>(n));
                bool include = source.picked[n] != 0;
                const auto& label = row.label.empty() ? row.name : row.label;
                const float room = ImGui::GetContentRegionAvail().x-ImGui::GetFrameHeight()-ImGui::GetStyle().ItemInnerSpacing.x;
                const float label_width = ImGui::CalcTextSize(label.c_str()).x;
                const bool fits = label_width <= room;
                if (skin::Checkbox(fits ? label.c_str() : "##pick",&include)) draft->Pick(i,n,include);
                bool hovered = ImGui::IsItemHovered();
                if (!fits) {
                    ImGui::SameLine(0,ImGui::GetStyle().ItemInnerSpacing.x);
                    skin::FittedRowLabel(label.c_str(),room);
                    hovered |= ImGui::IsItemHovered();
                } else if (label != row.name && label_width+em+ImGui::CalcTextSize(row.name.c_str()).x <= room) {
                    ImGui::SameLine(0,em);
                    ImGui::TextDisabled("%s",row.name.c_str());
                    hovered |= ImGui::IsItemHovered();
                }
                const auto owner = draft->winners.find(row.name);
                const bool covered = include && owner != draft->winners.end() && owner->second != i;
                if (hovered) {
                    ImGui::BeginTooltip();
                    if (label != row.name) ImGui::TextUnformatted(label.c_str());
                    ImGui::TextUnformatted(row.name.c_str());
                    if (!row.category.empty()) ImGui::TextUnformatted(row.category.c_str());
                    if (row.combined || !row.parent.empty()) ImGui::TextUnformatted("Linked controls are saved together.");
                    if (covered) ImGui::Text("Value from %s",draft->sources[owner->second].layer.title.c_str());
                    ImGui::EndTooltip();
                }
                ImGui::TableNextColumn();
                ImGui::AlignTextToFramePadding();
                if (covered) ImGui::TextDisabled("Overridden");
                else if (!row.enabled || !row.value_valid) ImGui::TextDisabled("Off");
                else if (row.is_text) ImGui::TextUnformatted(row.text.c_str());
                else ImGui::Text("%.7g",row.combined ? row.group_value : row.value);
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        for (auto child : group.children) DrawPersonalGroup(draft,i,child);
        if (indent > 0) ImGui::Unindent(indent);
    }
    ImGui::PopID();
}

void DrawPersonalControls(PersonalDraft* draft, const std::vector<Personal>& library) {
    const auto em = ImGui::GetFontSize();
    const float width = ImGui::GetContentRegionAvail().x;
    const bool wide = width >= 34*em;
    ImGui::SetNextItemWidth(wide ? width-16*em : -1.f);
    if (skin::SearchField("##find","Filter presets and CVars...",draft->filter,sizeof(draft->filter))) draft->Filter();
    if (wide) ImGui::SameLine();
    ImGui::SetNextItemWidth(-1);
    if (skin::BeginCombo("##library","Add from library")) {
        bool any = false;
        const auto option = [&](const std::string& id, const std::string& title, const char* setup) {
            if (std::any_of(draft->sources.begin(),draft->sources.end(),
                [&](const auto& source){return source.layer.id == id;})) return;
            any = true;
            ImGui::PushID(id.c_str());
            if (skin::ComboOption(title.c_str(),false)) draft->Include(id,title,setup);
            ImGui::PopID();
        };
        for (const auto& item : library) option(item.id,item.name,item.setup.c_str());
        option("builtin.nub","Nub's Preset",kNubPreset);
        option("builtin.natsu","Natsu's Preset",kNatsuPreset);
        if (!any) ImGui::TextDisabled("All presets listed");
        ImGui::EndCombo();
    }
    if (!draft->library_error.empty()) ImGui::TextWrapped("%s",draft->library_error.c_str());
    const float h = std::min(ImGui::GetIO().DisplaySize.y*.4f,em*19.f);
    if (ImGui::BeginChild("##personal_sources",{0,h})) {
        bool any = false;
        // Put unassigned controls first, then presets in priority order.
        for (size_t pos = 0; pos < draft->sources.size(); ++pos) {
            const size_t i = pos ? draft->sources.size()-pos : 0;
            const auto& source = draft->sources[i];
            if (source.groups.front().visible.empty()) continue;
            any = true;
            ImGui::PushID(static_cast<int>(i));
            DrawPersonalGroup(draft,i,0);
            ImGui::PopID();
        }
        if (!any) ImGui::TextDisabled("%s",*draft->filter ? "No matching CVars" : "No saved controls");
    }
    ImGui::EndChild();
    const size_t count = draft->winners.size();
    if (!count) ImGui::TextWrapped("Select a preset or expand it to pick individual CVars.");
    else {
        ImGui::Text("%zu %s selected",count,count == 1 ? "CVar" : "CVars");
        if (count < draft->selected) ImGui::TextWrapped("Shared CVars use your conflict choices first, then preset priority.");
    }
    if (!draft->error.empty()) ImGui::TextWrapped("%s",draft->error.c_str());
}
} // namespace cvar_presets
