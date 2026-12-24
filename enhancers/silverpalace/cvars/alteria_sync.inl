// SPDX-License-Identifier: MIT
std::set<std::string> AlteriaKeep(const alteria::Library& data, int memory) {
    std::set<std::string> names;
    for (const auto& entry : console_graphics_settings) {
        if (!entry.saved || entry.removed || entry.widget == GraphicsWidget::Unlock) continue;
        if (alteria::StartupSwitch(entry.name) || (!memory && data.Streaming(entry.name)))
            names.insert(entry.name);
    }
    return names;
}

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

enum class AlteriaAction { Idle, Cache, Check, Select, Reset };
struct AlteriaConflict {
    std::string name, category, current, incoming;
    bool linked;
};
struct PresetUpdate {
    AlteriaAction action = AlteriaAction::Idle;
    int profile = 0;
    uint64_t setup = 0;
    std::string source;
    AlteriaSource target;
    std::vector<AlteriaConflict> conflicts;
    size_t answered = 0;
    std::set<std::string> replace;
    std::string status;

    bool Pending() const { return action != AlteriaAction::Idle; }
    bool Valid() const {
        return profile == enhancer_profile && setup == cvar_setup_revision && source == current_preset_key;
    }
    void Finish(std::string result) {
        action = AlteriaAction::Idle;
        conflicts.clear();
        replace.clear();
        status = std::move(result);
    }
};
PresetUpdate preset_update;

void QueuePresetUpdate(AlteriaAction action, AlteriaSource target = {}) {
    auto& update = preset_update;
    if (update.Pending()) return;
    update = {};
    update.action = action;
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
bool MatchesAlteriaControl(size_t index, SharedCVar baseline) {
    const auto& saved = console_graphics_settings[index];
    baseline.enabled = saved.enabled;
    baseline.hotkey = graphics_controls[kConsoleGraphicsControlBase+index].hotkey;
    if (!baseline.whole_numbers && saved.value == static_cast<float>(baseline.value)) baseline.value = saved.value;
    if (saved.literal.empty()) baseline.literal.clear();
    if (saved.category == "AlteriaX" || saved.category == "AlteriaX streaming") {
        baseline.category = saved.category;
        // The first importer saved plain number fields before typed widgets.
        if (alteria_controls::LegacyInput(saved)) {
            baseline.label = saved.name;
            baseline.widget = GraphicsWidget::Input;
            baseline.whole_numbers = false;
        }
    }
    return !ControlDifference(index, baseline);
}

// A row belongs to this preset only if both its previous source and its
// category agree. Treat moved controls as personal, even on a reset.
void PlanAlteriaUpdate(const std::vector<SharedCVar>& before, std::vector<SharedCVar>* rows,
                       std::set<std::string>* keep, PresetUpdate* update, bool migration) {
    std::map<std::string, const SharedCVar*, alteria::NameLess> previous;
    std::map<std::string, SharedCVar*, alteria::NameLess> incoming;
    std::set<std::string, alteria::NameLess> skip;
    for (const auto& row : before) previous.emplace(row.name, &row);
    for (auto& row : *rows) incoming.emplace(row.name, &row);
    const bool prompt = !migration && update->conflicts.empty();
    const bool reset = update->action == AlteriaAction::Reset;
    for (size_t i = 0; i < console_graphics_settings.size(); ++i) {
        const auto& saved = console_graphics_settings[i];
        if (!saved.saved || saved.removed || saved.widget == GraphicsWidget::Unlock) continue;
        const auto old = previous.find(saved.name);
        const auto found = incoming.find(saved.name);
        auto* next = found == incoming.end() ? nullptr : found->second;
        const bool linked = saved.combined || saved.linked_to != SIZE_MAX;
        const auto hotkey = graphics_controls[kConsoleGraphicsControlBase+i].hotkey;
        const bool owned = old != previous.end() &&
            (saved.category == old->second->category || saved.category == "AlteriaX" ||
             (saved.category == "AlteriaX streaming" && old->second->category == "AlteriaX / Texture streaming"));
        const bool replace = next && update->replace.contains(saved.name);
        if (!owned && next && prompt && !replace) {
            // Decisions are collected before any row or group is modified.
            char value[48]{};
            std::snprintf(value, sizeof(value), "%.9g", saved.value);
            const auto& parent = console_graphics_settings[saved.linked_to == SIZE_MAX ? i : saved.linked_to];
            update->conflicts.push_back({saved.name, parent.category,
                saved.text ? saved.text->value : (saved.value_valid ? value : "No override"), next->literal, linked});
        }
        const bool modified = owned && !linked && !reset && !MatchesAlteriaControl(i, *old->second);
        const bool retired_edit = !next && (!saved.enabled || hotkey);
        if (!replace && (!owned || linked || keep->contains(saved.name) || retired_edit ||
                         modified || (migration && (!next || saved.category == next->category)))) {
            keep->insert(saved.name);
            skip.insert(saved.name);
        } else if (next) {
            if (!saved.combined) next->hotkey = hotkey;
            // Replace grants permission to move this control. Only a reset of
            // an existing preset control should turn a disabled override on.
            if (!reset || replace) next->enabled = saved.enabled;
        }
        if (old != previous.end()) previous.erase(old);
    }
    // Missing old entries are intentional deletions. Reset is the only
    // operation that restores them.
    std::erase_if(*rows, [&](const auto& row) {
        return skip.contains(row.name) || (!reset && previous.contains(row.name));
    });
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
    const bool selected = applied.Load(update.source);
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
    auto keep = AlteriaKeep(library, update.target.memory);
    PlanAlteriaUpdate(before, &rows, &keep, &update, migration);
    if (update.answered < update.conflicts.size()) return;
    const auto review = ReviewCVarImport(&rows, false, false, keep, &update.replace);
    if (!review.CanApply(false)) {
        update.Finish(review.error.empty() ? "Hotkey conflict. No preset changes made." : review.error);
        return;
    }
    if (review.added || review.updated || !review.remove.empty()) {
        // Detach approved children first, then promote an untouched member
        // if the user explicitly replaced the leader of a linked group.
        for (const auto& row : rows) if (row.destination < console_graphics_settings.size()) {
            auto& saved = console_graphics_settings[row.destination];
            if (update.replace.contains(saved.name)) saved.linked_to = SIZE_MAX;
        }
        for (const auto& row : rows) if (row.destination < console_graphics_settings.size()) {
            const auto& saved = console_graphics_settings[row.destination];
            if (saved.combined && update.replace.contains(saved.name)) DetachCVarGroupLeader(row.destination);
        }
        for (auto i : review.remove) std::erase(cvar_control_order, console_graphics_settings[i].name);
        ImportCVarSetup(&rows, review);
        SaveCVars();
        cvar_pending = true;
    }
    if (!migration) {
        SelectCurrentPreset(update.target.Key());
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
