// SPDX-License-Identifier: MIT
// Filter data and selection stay local to the on-demand editor.
sound::FilterIndex filters;
std::set<Id> checked;
Id checked_group=0;
float bulk_low=0,bulk_high=0;

bool DrawFilters() {
    using namespace sound;
    constexpr auto popup="Audio filters";
    if (rats::ui::skin::Button("Edit filters...")) {
        checked.clear();
        bulk_low=bulk_high=0;
        ImGui::OpenPopup(popup);
    }
    if (!ImGui::IsPopupOpen(popup)) return false;
    const auto display=ImGui::GetIO().DisplaySize;
    const float em=ImGui::GetFontSize();
    const ImVec2 limit{display.x*.96f,display.y*.94f};
    ImGui::SetNextWindowSizeConstraints({(std::min)(limit.x,36*em),(std::min)(limit.y,17*em)},limit);
    ImGui::SetNextWindowSize({(std::min)(limit.x,61*em),(std::min)(limit.y,29*em)},ImGuiCond_FirstUseEver);
    bool open=true;
    if (!rats::ui::skin::BeginPopupModal(popup,&open,ImGuiWindowFlags_NoSavedSettings)) return false;

    auto& edits=mix.settings.routes.levels;
    const bool rebuilt=filters.Refresh(catalog,edits,mix.enabled);
    RefreshRoutes();
    bool changed=false;
    const bool bus=catalog.IsBus(selected);
    const auto group_it=filters.groups.find(selected);
    const FilterIndex::Group empty;
    const auto& group_filters=group_it==filters.groups.end() ? empty : group_it->second;
    const auto& sources=group_filters.sources;
    const auto count=sources.size()-(bus ? filters.sources.count(selected) : 0);
    if (checked_group!=selected) {
        checked_group=selected;
        checked.clear();
    } else if (rebuilt && !checked.empty()) {
        std::set<Id> retained;
        for (auto id:sources) if (checked.contains(id)) retained.insert(id);
        checked.swap(retained);
    }
    ImGui::TextWrapped("%s",Title(selected).c_str());
    if (bus) {
        ImGui::TextDisabled("Nonzero filters    Low-pass %u    High-pass %u",group_filters.low,group_filters.high);
        ImGui::SetItemTooltip("Counts the bus and its elements, including cached settings. Shared parents are separate.");
    }

    if (count>1) {
        if (ImGui::SmallButton("Select all elements")) {
            checked.insert(sources.begin(),sources.end());
            checked.erase(selected);
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Clear")) checked.clear();
        ImGui::SameLine();
        ImGui::TextDisabled("%zu selected",checked.size());
    }

    const float footer=ImGui::GetFrameHeightWithSpacing()+ImGui::GetStyle().ItemSpacing.y;
    constexpr auto flags=ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_ScrollX |
        ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoSavedSettings;
    if (ImGui::BeginTable("##filter_targets",3,flags,{0,-footer},(std::max)(em*39,ImGui::GetContentRegionAvail().x-ImGui::GetStyle().ScrollbarSize))) {
        ImGui::TableSetupColumn("Element",ImGuiTableColumnFlags_WidthStretch,1.8f);
        ImGui::TableSetupColumn("Low-pass",ImGuiTableColumnFlags_WidthStretch,1);
        ImGui::TableSetupColumn("High-pass",ImGuiTableColumnFlags_WidthStretch,1);
        ImGui::TableSetupScrollFreeze(0,checked.empty() ? 1 : 2);
        ImGui::TableHeadersRow();

        if (!checked.empty()) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextUnformatted("Selected elements");
            for (int p=1;p<=2;++p) {
                ImGui::TableSetColumnIndex(p);
                ImGui::PushID(p);
                auto& value=p==1 ? bulk_low : bulk_high;
                ImGui::SetNextItemWidth(-FLT_MIN);
                rats::ui::skin::SliderFloat("##bulk",&value,0,100,"%.0f",ImGuiSliderFlags_AlwaysClamp);
                const bool apply=ImGui::SmallButton("Apply");
                ImGui::SameLine();
                const bool reset=ImGui::SmallButton("Reset");
                if (apply || reset) for (auto id:checked)
                    changed |= FilterIndex::Set(&edits,id,filters.sources.at(id).game,p,reset ? inherit : value);
                ImGui::PopID();
            }
        }

        const auto row=[&](Id id,const Levels& game,const std::string& label,bool element,bool cached) {
            ImGui::PushID(static_cast<int>(id));
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            if (element && count>1) {
                bool pick=checked.contains(id);
                if (rats::ui::skin::Checkbox("##select",&pick)) {
                    if (pick) checked.insert(id);
                    else checked.erase(id);
                }
                ImGui::SameLine();
            }
            ImGui::TextWrapped("%s",label.c_str());
            ImGui::SetItemTooltip("Wwise object %u",id);
            if (cached) ImGui::TextDisabled("Cached. Applies when loaded.");
            else if (edits.contains(id) && (!mix.applied.contains(id) || mix.applied.at(id)!=edits.at(id)))
                ImGui::TextDisabled("Pending");
            for (int p=1;p<=2;++p) {
                ImGui::TableSetColumnIndex(p);
                ImGui::PushID(p);
                float value=FilterIndex::Value(edits,id,game,p);
                ImGui::SetNextItemWidth((std::max)(1.f,ImGui::GetContentRegionAvail().x-ImGui::GetFrameHeight()-ImGui::GetStyle().ItemSpacing.x));
                if (rats::ui::skin::SliderFloat("##value",&value,0,100,"%.0f",ImGuiSliderFlags_AlwaysClamp))
                    FilterIndex::Set(&edits,id,game,p,value);
                changed |= ImGui::IsItemDeactivatedAfterEdit();
                ImGui::SetItemTooltip("Game %.0f. Zero removes filtering on this object.",game[p]);
                ImGui::SameLine();
                if (DrawResetCircle("Restore game filter")) changed |= FilterIndex::Set(&edits,id,game,p,inherit);
                if (value!=game[p]) ImGui::TextDisabled("Game %.0f",game[p]);
                ImGui::PopID();
            }
            ImGui::PopID();
        };
        if (auto item=catalog.nodes.find(selected);item!=catalog.nodes.end() && item->second.type)
            row(selected,item->second.initial,bus ? "Group bus" : "Selected object",false,false);
        for (auto id:filters.Parents(catalog,selected)) {
            const auto& parent=filters.sources.at(id);
            row(id,parent.game,"Shared / "+BusTitle(Name(parent.output))+" / "+parent.type,false,parent.cached);
        }
        for (auto id:sources) {
            if (id==selected) continue;
            const auto& source=filters.sources.at(id);
            row(id,source.game,source.cached ? BusTitle(Name(source.output))+" / "+source.type : Title(id),true,source.cached);
        }
        ImGui::EndTable();
    }
    if (rats::ui::skin::Button("Close") || (ImGui::IsKeyPressed(ImGuiKey_Escape) && !ImGui::IsAnyItemActive()))
        ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
    return changed;
}
