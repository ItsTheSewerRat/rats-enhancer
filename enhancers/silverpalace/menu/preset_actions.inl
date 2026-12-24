// SPDX-License-Identifier: MIT
namespace cvar_presets {
namespace skin = rats::ui::skin;
constexpr char modal[] = "Review preset";
struct Preview {
    std::optional<Change> change;
    std::optional<AlteriaSource> tier;
    std::optional<size_t> retained;
    std::string action;
    std::vector<std::pair<std::string,std::string>> changes;
    std::vector<Conflict> conflicts;
    Names incoming;
    size_t answered = 0;
    bool share_keys = false, layout = true;
    bool choose_mode = false, replace = false;
    void (*after_apply)() = nullptr;
    uint64_t revision = cvar_setup_revision;

    void SetChange(Change plan) {
        changes.clear();
        share_keys = false;
        change = std::move(plan);
        const auto& review = change->review;
        if (!review.error.empty()) return;
        for (size_t i = 0; i < change->rows.size(); ++i) {
            if (review.actions[i] == ImportAction::Keep) continue;
            const auto& row = change->rows[i];
            changes.emplace_back(row.name,CVarChangeDetails(review.actions[i],row));
        }
        for (auto index : review.remove)
            changes.emplace_back(console_graphics_settings[index].name,"Remove");
    }

    void SetReplace(bool value) {
        if (!choose_mode || revision != cvar_setup_revision || replace == value) return;
        replace = value;
        conflicts.clear();
        incoming.clear();
        answered = 0;
        if (change) {
            SetChange(Add(std::move(change->stack.back()),replace,std::move(change->layout)));
            if (!replace) CollectConflicts(change->stack,change->stack.size()-1,&conflicts);
        }
    }

    void Answer(bool use_new, bool all) {
        if (!change || revision != cvar_setup_revision || answered >= conflicts.size()) return;
        const auto end = all ? conflicts.size() : answered+1;
        if (use_new) for (size_t i = answered; i < end; ++i) incoming.insert(conflicts[i].name);
        answered = end;
        if (answered < conflicts.size()) return;
        // Recompute the review from the exact selection before committing.
        ResolveConflicts(&change->stack,change->stack.size()-1,conflicts,incoming);
        auto reviewed = Plan(std::move(change->stack));
        reviewed.moves = std::move(change->moves);
        reviewed.adopted = change->adopted;
        reviewed.layout = std::move(change->layout);
        SetChange(std::move(reviewed));
    }

    void Confirm(std::string* message) {
        if (answered < conflicts.size()) { *message = "Choose which preset keeps each shared CVar."; return; }
        if (revision != cvar_setup_revision || preset_update.Pending() || !cvar_dialog.pending.empty()) {
            *message = "Controls changed. Review the preset again.";
            return;
        }
        if (tier) QueuePresetUpdate(AlteriaAction::Select,*tier,replace);
        else if (change) {
            if (!layout) change->layout.present = false;
            if (after_apply && !replace && conflicts.empty() && changes.empty() && change->review.CanApply(false) &&
                saved.back().id == change->stack.back().id && saved.back().enabled) {
                after_apply();
                message->clear();
            } else if (Commit(&*change,message,share_keys) && after_apply) after_apply();
        }
    }
};
Preview preview;

bool HasOtherPresets(const std::string& id) {
    return saved.size() > (Find(saved,id) ? 2u : 1u);
}

void ReviewAddition(Layer layer, SharedCVarLayout layout, void (*after_apply)() = nullptr) {
    preview = {};
    preview.choose_mode = HasOtherPresets(layer.id);
    preview.action = (Find(saved,layer.id) ? "Reload " : "Apply ")+layer.title;
    preview.after_apply = after_apply;
    preview.SetChange(Add(std::move(layer),false,std::move(layout)));
    CollectConflicts(preview.change->stack,preview.change->stack.size()-1,&preview.conflicts);
}

void Request(Change plan, std::string action, std::string* message, const Layer* removing) {
    if (!plan.review.error.empty()) { *message = plan.review.error; return; }
    if (!removing && plan.review.CanApply(hotkey_capture.warn_only)) {
        Commit(&plan,message);
        return;
    }
    preview = {};
    if (removing) {
        Names remaining;
        for (const auto& row : plan.rows) remaining.insert(row.name);
        preview.retained = std::count_if(removing->rows.begin(),removing->rows.end(),
            [&](const auto& row){return remaining.contains(row.name);});
    }
    preview.SetChange(std::move(plan));
    preview.action = std::move(action);
    message->clear();
}

void SelectTier(AlteriaSource tier) {
    if (!HasOtherPresets(alteria_id)) {
        QueuePresetUpdate(AlteriaAction::Select,std::move(tier));
        return;
    }
    preview = {};
    preview.choose_mode = true;
    preview.action = "Apply " + tier.Name();
    preview.tier = std::move(tier);
}

void DrawSharedHotkeys(const decltype(ImportReview::shared_hotkeys)& conflicts, bool* allow) {
    for (const auto& [chord,bindings] : conflicts)
        for (const auto& binding : bindings) ImGui::TextWrapped("%s  /  %s",HotkeyLabel(chord).c_str(),binding.c_str());
    if (!conflicts.empty() && !hotkey_capture.warn_only) skin::SettingCheckbox("Allow shared hotkeys",allow);
}

template<class T>
void DrawConflict(T* review, const char* title) {
    const auto& item = review->conflicts[review->answered];
    ImGui::TextDisabled("Control %zu of %zu",review->answered+1,review->conflicts.size());
    ImGui::TextWrapped("%s",item.name.c_str());
    ImGui::TextWrapped("Keep    %s    %s",item.category.empty() ? "Custom" : item.category.c_str(),item.current.c_str());
    ImGui::TextWrapped("Use     %s    %s",title,item.incoming.c_str());
    if (item.owner) ImGui::TextWrapped("Your choice takes precedence over preset order.");
    else ImGui::TextWrapped("%s",item.linked ? "Replace unlinks this control and moves it to AlteriaX." :
                                               "Replace moves this control to AlteriaX.");
    const float w = (ImGui::GetContentRegionAvail().x-ImGui::GetStyle().ItemSpacing.x)*.5f;
    const bool skip = skin::Button("Skip",{w,0});
    ImGui::SameLine();
    const bool replace = skin::Button("Replace",{w,0});
    bool skip_all = false, replace_all = false;
    const auto remaining = review->conflicts.size()-review->answered;
    if (remaining > 1) {
        const auto linked = std::count_if(review->conflicts.begin()+review->answered,review->conflicts.end(),
                                         [](const auto& conflict){return conflict.linked;});
        if (linked) ImGui::TextWrapped("Replace all will unlink %zu of the %zu remaining controls.",size_t(linked),remaining);
        else ImGui::TextDisabled("%zu remaining",remaining);
        skip_all = skin::Button("Skip all",{w,0});
        ImGui::SameLine();
        replace_all = skin::Button("Replace all",{w,0});
    }
    if (skip || replace || skip_all || replace_all) review->Answer(replace || replace_all,skip_all || replace_all);
}

void DrawReview(std::string* message) {
    if (!preview.change && !preview.tier) return;
    if (!ImGui::IsPopupOpen(modal)) ImGui::OpenPopup(modal);
    const auto screen = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowSize({std::min(screen.x*.9f, ImGui::GetFontSize()*40.f), 0});
    ImGui::SetNextWindowSizeConstraints({0,0},{screen.x*.9f,screen.y*.85f});
    if (!skin::BeginPopupModal(modal,nullptr,ImGuiWindowFlags_AlwaysAutoResize)) return;
    ImGui::TextWrapped("%s",preview.action.c_str());
    bool allow = preview.revision == cvar_setup_revision && !preset_update.Pending() && cvar_dialog.pending.empty();
    if (preview.choose_mode) {
        bool replace = preview.replace;
        ImGui::BeginDisabled(!allow);
        if (skin::SettingCheckbox("Replace other presets",&replace)) preview.SetReplace(replace);
        ImGui::EndDisabled();
        ImGui::TextWrapped("%s",preview.replace ?
            "Remove all other presets, including disabled ones. Keep personal controls and the preset library." :
            "Keep other presets and add this one at the top.");
    }
    if (!allow) ImGui::TextWrapped("The setup changed. Cancel and review again.");
    if (preview.answered < preview.conflicts.size()) {
        ImGui::BeginDisabled(!allow);
        DrawConflict(&preview,preview.change->stack.back().title.c_str());
        ImGui::EndDisabled();
        allow = false;
    } else if (preview.change) {
        const auto& plan = *preview.change;
        const auto& review = plan.review;
        if (!review.error.empty()) ImGui::TextWrapped("%s",review.error.c_str());
        else if (preview.retained) {
            ImGui::TextWrapped("%zu removed    %zu kept by other presets or personal settings",
                               review.remove.size(),*preview.retained);
            ImGui::TextWrapped("The preset stays in your library.");
        } else ImGui::TextWrapped("%zu added    %zu changed    %zu removed",review.added,review.updated,review.remove.size());
        if (plan.adopted) ImGui::TextWrapped("Move %zu matching %s into this preset.",plan.adopted,
                                              plan.adopted == 1 ? "control" : "controls");
        if (plan.layout.present) skin::SettingCheckbox("Use preset sorting and order",&preview.layout);
        if (!preview.changes.empty() && ImGui::BeginTable("##changes",2,
                ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable,
                {0,std::min(screen.y*.32f,ImGui::GetFontSize()*14.f)})) {
            ImGui::TableSetupColumn("Control",ImGuiTableColumnFlags_WidthStretch,1.6f);
            ImGui::TableSetupColumn("Change",ImGuiTableColumnFlags_WidthStretch,1.f);
            ImGui::TableSetupScrollFreeze(0,1);
            ImGui::TableHeadersRow();
            ImGuiListClipper clip;
            clip.Begin(static_cast<int>(preview.changes.size()));
            while (clip.Step()) for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
                const auto& [name,details] = preview.changes[i];
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(name.c_str());
                ImGui::SetItemTooltip("%s",name.c_str());
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(details.c_str());
                ImGui::SetItemTooltip("%s",details.c_str());
            }
            ImGui::EndTable();
        }
        DrawSharedHotkeys(review.shared_hotkeys,&preview.share_keys);
        allow &= review.CanApply(preview.share_keys || hotkey_capture.warn_only);
    }
    const float w = (ImGui::GetContentRegionAvail().x-ImGui::GetStyle().ItemSpacing.x)*.5f;
    ImGui::BeginDisabled(!allow);
    const bool apply = skin::Button(preview.retained ? "Remove" : preview.choose_mode ? (preview.replace ? "Replace" : "Append") : "Confirm",{w,0});
    ImGui::EndDisabled();
    ImGui::SameLine();
    const bool cancel = skin::Button("Cancel",{w,0});
    if (apply || cancel) {
        if (apply) preview.Confirm(message);
        preview = {};
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}
} // namespace cvar_presets
