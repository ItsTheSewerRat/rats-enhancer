// SPDX-License-Identifier: MIT
std::vector<SharedCVar> AlteriaRows(const alteria::Library& data, int tier, int memory) {
    std::vector<SharedCVar> rows;
    rows.reserve(data.configs[tier].size() + data.streaming[memory].size());
    std::map<std::string, size_t, alteria::NameLess> pending;
    auto add = [&](const alteria::Rows& source) {
        for (const auto& entry : source) {
            if (!memory && data.Streaming(entry.name)) continue;
            SharedCVar row;
            row.name = row.label = entry.name;
            row.category = "AlteriaX / ";
            row.category += alteria::Category(entry.name);
            row.value = entry.number;
            row.literal = entry.literal;
            row.value_valid = row.enabled = true;
            if (const auto* control = alteria_controls::Find(row.name)) {
                alteria_controls::Configure(&row, *control);
                pending.emplace(row.name, rows.size());
            }
            rows.push_back(std::move(row));
        }
    };
    add(data.configs[tier]);
    add(data.streaming[memory]);
    // Scan native bindings once. As before, the first live binding wins.
    for (const auto& saved : console_graphics_settings) {
        if (pending.empty()) break;
        if (!saved.variable) continue;
        if (auto match = pending.find(saved.name); match != pending.end()) {
            alteria_controls::ApplyNativeType(&rows[match->second], saved.kind);
            pending.erase(match);
        }
    }
    return rows;
}

constexpr char alteria_prefix[] = "alteria.";
struct AlteriaSource {
    int tier = 0, memory = 0;
    std::string revision;
    bool Load(std::string_view key) {
        if (!key.starts_with(alteria_prefix)) return false;
        key.remove_prefix(sizeof(alteria_prefix)-1);
        if (key.size() != 44 || key[0] < '0' || key[0] > '4' || key[1] != '.' ||
            key[2] < '0' || key[2] > '6' || key[3] != '.' || !alteria::Revision(key.substr(4))) return false;
        tier = key[0]-'0';
        memory = key[2]-'0';
        revision = key.substr(4);
        return true;
    }
    std::string Key() const {
        return alteria_prefix + std::to_string(tier) + "." + std::to_string(memory) + "." + revision;
    }
    std::string Name() const {
        auto label = "AlteriaX " + std::to_string(tier+1);
        if (memory) label += " / " + std::to_string(alteria::memory[memory]/1024) + " GB";
        return label;
    }
};

#include "preset_stack.inl"

enum class AlteriaAction { Idle, Cache, Check, Select, Streaming, Reset };
struct PresetUpdate {
    AlteriaAction action = AlteriaAction::Idle;
    bool replace_stack = false;
    int profile = 0;
    uint64_t setup = 0;
    std::string source;
    AlteriaSource target;
    std::vector<cvar_presets::Conflict> conflicts;
    size_t answered = 0;
    cvar_presets::Names replace;
    std::string status;

    bool Pending() const { return action != AlteriaAction::Idle; }
    bool Valid() const {
        return profile == enhancer_profile && setup == cvar_setup_revision && source == current_preset_key;
    }
    void Answer(bool move, bool all) {
        if (!Pending() || !Valid() || answered >= conflicts.size()) return;
        const size_t end = all ? conflicts.size() : answered+1;
        if (move) for (size_t i = answered; i < end; ++i) replace.insert(conflicts[i].name);
        answered = end;
    }
    void Finish(std::string result) {
        action = AlteriaAction::Idle;
        conflicts.clear();
        answered = 0;
        replace.clear();
        status = std::move(result);
    }
};
PresetUpdate preset_update;

void QueuePresetUpdate(AlteriaAction action, AlteriaSource target = {}, bool replace = false) {
    auto& update = preset_update;
    if (update.Pending()) return;
    update = {};
    update.action = action;
    update.replace_stack = action == AlteriaAction::Select && replace;
    update.profile = enhancer_profile;
    update.setup = cvar_setup_revision;
    update.source = current_preset_key;
    update.target = std::move(target);
    if (action == AlteriaAction::Check || action == AlteriaAction::Cache) {
        update.target.Load(update.source);
        if (!alteria::Refresh(action == AlteriaAction::Check, update.target.revision))
            update.Finish("Could not start preset check.");
    }
}

// Compare the control as it was shipped, allowing for native float precision,
// legacy category names and the user's independent switch and shortcut.
bool MatchesAlteriaControl(const SharedCVar& saved, SharedCVar baseline) {
    if (saved.is_text || !saved.value_valid ||
        (saved.value != baseline.value && (baseline.whole_numbers || saved.value != static_cast<float>(baseline.value)))) return false;
    if (saved.category == "AlteriaX" || saved.category == "AlteriaX streaming") {
        baseline.category = saved.category;
        if (alteria_controls::LegacyInput(saved)) {
            baseline.label = saved.name;
            baseline.widget = GraphicsWidget::Input;
            baseline.whole_numbers = false;
        }
    }
    return !ConfigurationDifference(saved,saved.parent.c_str(),baseline);
}

// Synchronize only the pinned layer. Other presets may cover any subset of
// it, including every row, and must never be treated as manual conflicts.
cvar_presets::Stack PlanAlteriaUpdate(const cvar_presets::Rows& before, cvar_presets::Rows incoming,
                                 PresetUpdate* update, bool migration, const alteria::Library& library) {
    auto stack = cvar_presets::Current();
    auto& manual = stack.front().rows;
    const auto index = cvar_presets::Find(stack,cvar_presets::alteria_id);
    const bool reset = update->action == AlteriaAction::Reset;
    std::map<std::string,const SharedCVar*,CVarNameLess> previous;
    std::map<std::string,SharedCVar*,CVarNameLess> next;
    for (const auto& row : before) previous.emplace(row.name,&row);
    for (auto& row : incoming) next.emplace(row.name,&row);
    const auto owned = [&](const SharedCVar& row) {
        const auto old = previous.find(row.name);
        return old != previous.end() && (row.category == old->second->category || row.category == "AlteriaX" ||
            (row.category == "AlteriaX streaming" && old->second->category == "AlteriaX / Texture streaming"));
    };
    cvar_presets::Rows old_rows;
    if (index && stack[index].enabled && !stack[index].rows.empty()) old_rows = std::move(stack[index].rows);
    else if (!before.empty()) {
        // Upgrade a single-source install only after verifying its exact revision.
        std::erase_if(manual,[&](const SharedCVar& row) {
            if (!owned(row) || row.combined || !row.parent.empty()) return false;
            old_rows.push_back(row);
            return true;
        });
    }
    cvar_presets::Names skip, present, moved;
    std::map<std::string,size_t,CVarNameLess> manual_indices;
    for (size_t i = 0; i < manual.size(); ++i) manual_indices.emplace(manual[i].name,i);
    for (auto& row : old_rows) {
        const auto it = next.find(row.name);
        const bool linked = row.combined || !row.parent.empty();
        const bool modified = !owned(row) || linked || !MatchesAlteriaControl(row,*previous.at(row.name));
        if (!owned(row) || it == next.end()) {
            if (modified || !row.enabled || row.hotkey || alteria::StartupSwitch(row.name) ||
                (!update->target.memory && library.Streaming(row.name))) {
                moved.insert(row.name);
                const auto existing = manual_indices.find(row.name);
                if (existing == manual_indices.end()) manual.push_back(std::move(row));
                else manual[existing->second] = std::move(row);
            }
            continue;
        }
        present.insert(row.name);
        auto& target = *it->second;
        if (linked || (!reset && (modified || (migration && row.category == target.category)))) target = row;
        else {
            target.hotkey = row.hotkey;
            target.enabled = reset || row.enabled;
        }
    }
    const bool prompt = !migration && update->conflicts.empty();
    cvar_presets::Names detach;
    for (const auto& row : manual) {
        const auto it = next.find(row.name);
        if (it == next.end() || present.contains(row.name)) continue;
        auto& target = *it->second;
        const bool linked = row.combined || !row.parent.empty();
        if (update->replace.contains(row.name)) {
            target.hotkey = row.combined ? 0 : row.hotkey;
            target.enabled = row.enabled;
            detach.insert(row.name);
            present.insert(row.name);
        } else {
            // A previously skipped or deleted row stays personal on later
            // checks. Only ask again on reset or if it was just moved.
            if (prompt && (reset || !index || !previous.contains(row.name) || moved.contains(row.name))) {
                update->conflicts.push_back({row.name,row.category,cvar_presets::ConflictValue(row),target.literal,linked});
            }
            skip.insert(row.name);
        }
    }
    cvar_presets::Erase(&manual,detach);
    std::erase_if(incoming,[&](const auto& row) {
        return skip.contains(row.name) || (!reset && previous.contains(row.name) && !present.contains(row.name));
    });
    cvar_presets::Layer layer{cvar_presets::alteria_id,update->target.Name(),std::move(incoming),true,update->target.Key()};
    if (index && !update->replace_stack) layer.retained = std::move(stack[index].retained);
    const bool stay = index && update->action != AlteriaAction::Select;
    if (stay) stack[index] = std::move(layer);
    else {
        if (update->replace_stack) stack.resize(1);
        else if (index) stack.erase(stack.begin()+index);
        stack.push_back(std::move(layer));
    }
    const auto added = stay ? index : stack.size()-1;
    if (prompt) {
        if (reset || update->action == AlteriaAction::Select) present.clear();
        cvar_presets::CollectConflicts(stack,added,&update->conflicts,present);
    } else if (!migration) {
        cvar_presets::ResolveConflicts(&stack,added,update->conflicts,update->replace);
    }
    return stack;
}

// Called with the editor lock held, even when the overlay is closed.
void ApplyPresetUpdate(const alteria::Snapshot& snapshot) {
    auto& update = preset_update;
    if (!update.Pending() || snapshot.busy) return;
    if (!update.Valid() || !cvar_dialog.pending.empty()) {
        update.Finish("CVar setup changed or a review is open. No preset changes made.");
        return;
    }
    if (update.answered < update.conflicts.size()) return;
    const bool checking = update.action == AlteriaAction::Check;
    const bool cache = update.action == AlteriaAction::Cache;
    AlteriaSource applied;
    const auto index = cvar_presets::Find(cvar_presets::saved,cvar_presets::alteria_id);
    bool selected = applied.Load(update.source);
    // Some early builds saved the controls but lost the source when another
    // preset was added. Require one complete, unambiguous library match.
    if ((cache || checking) && snapshot.library && !selected && update.source.empty() &&
        cvar_presets::legacy_setup && !index) {
        const auto& library = *snapshot.library;
        std::map<std::string,const SharedCVar*,CVarNameLess> candidates;
        for (const auto& row : cvar_presets::saved.front().rows)
            if (CVarCategoryRoot(row.category) == "AlteriaX" || row.category == "AlteriaX streaming")
                candidates.emplace(row.name,&row);
        int matches = 0;
        for (int i = 0; i < int(library.configs.size()); ++i) {
            for (int m = 0; m < int(library.streaming.size()); ++m) {
                if (candidates.empty() || candidates.size() != library.configs[i].size()+library.streaming[m].size()) continue;
                const auto rows = AlteriaRows(library,i,m);
                if (rows.size() == candidates.size() && std::all_of(rows.begin(),rows.end(),[&](const auto& row) {
                    const auto it = candidates.find(row.name);
                    return it != candidates.end() && MatchesAlteriaControl(*it->second,row);
                })) {
                    applied = {i,m,library.revision};
                    ++matches;
                }
            }
        }
        if (matches == 1) {
            selected = true;
            update.target = applied;
        }
    }
    if (!snapshot.library || (checking && !snapshot.checked) || ((checking || cache) && !selected)) {
        update.Finish(snapshot.status);
        return;
    }
    const auto& library = *snapshot.library;
    const auto* baseline = snapshot.Baseline(applied.revision);
    if ((selected && !baseline) || (!cache && !snapshot.CanApply(applied.revision)) ||
        (!cache && !checking && update.target.revision != library.revision)) {
        update.Finish("Check for updates to verify the applied preset. No controls changed.");
        return;
    }
    const bool migration = cache || (checking && applied.revision == library.revision);
    if (!update.conflicts.empty() && update.target.revision != library.revision) {
        update.Finish("Preset library changed. Check again.");
        return;
    }
    if (!cache) update.target.revision = library.revision;
    std::vector<SharedCVar> before;
    if (baseline) before = AlteriaRows(*baseline, applied.tier, applied.memory);
    auto rows = migration ? before : AlteriaRows(library, update.target.tier, update.target.memory);
    auto stack = PlanAlteriaUpdate(before,std::move(rows),&update,migration,library);
    if (update.answered < update.conflicts.size()) return;
    auto plan = cvar_presets::Plan(std::move(stack));
    const auto& review = plan.review;
    std::string error;
    if (!migration || !review.error.empty() || review.added || review.updated || !review.remove.empty() ||
        cvar_presets::legacy_setup || !index ||
        (cvar_presets::saved[index].rows.empty() && !plan.stack[index].rows.empty())) {
        if (!cvar_presets::Commit(&plan,&error)) { update.Finish(std::move(error)); return; }
        update.source = current_preset_key;
    }
    std::string result = cache ? snapshot.status : checking ?
        (migration ? "Preset already current." : "Preset updated.") :
        update.action == AlteriaAction::Reset ? "Preset defaults restored." : "Preset applied.";
    if (!cache || review.updated)
        result += "  " + std::to_string(review.added) + " added, " + std::to_string(review.updated) +
                  " updated, " + std::to_string(review.remove.size()) + " removed.";
    update.Finish(std::move(result));
}
