// SPDX-License-Identifier: MIT
namespace cvar_presets {
using Rows = std::vector<SharedCVar>;
using Names = std::set<std::string,CVarNameLess>;
struct Layer {
    std::string id, title;
    Rows rows;
    bool enabled = true;
    std::string source; // Pinned AlteriaX tier, streaming choice and revision.
    // Explicit conflict choices travel with the preset, independent of its slot.
    // Older choices remain available if a third preset is removed or disabled.
    std::map<std::string,uint64_t,CVarNameLess> retained{};
    uint64_t Rank(const std::string& name) const {
        const auto it = retained.find(name);
        return it == retained.end() ? 0 : it->second;
    }

    // Keep personal snapshots relative. Only the active controls get the
    // preset heading, so copying or reloading a snapshot never stacks names.
    bool Personal() const { return id.starts_with("user."); }
    struct Categories {
        const std::string& title;
        bool mixed;
        explicit Categories(const Layer& layer) : title(layer.title),
            mixed(layer.Personal() && ((!cvar_categories::paused.empty() && cvar_categories::paused.contains(title+" / Custom")) ||
                std::any_of(layer.rows.begin(),layer.rows.end(),[](const auto& row) {
                    return row.parent.empty() && !row.category.empty() && row.category != "Custom";
                }))) {}

        // A paused Custom branch must not switch off the other branches.
        // Keep that switch accessible if the last sibling is deleted.
        std::string operator()(const std::string& path) const {
            if (CVarCategoryContains(title,path)) return path;
            if (path.empty() || path == "Custom") return mixed ? title+" / Custom" : title;
            return title+" / "+path;
        }
    };
};
using Stack = std::vector<Layer>;
// Slot zero holds personal controls, including those covered by a preset.
// All operations run under the editor lock. Only the winning rows are live.
Stack saved(1);
constexpr char storage[] = "Preset.Layers";
constexpr char alteria_id[] = "builtin.alteria";
constexpr char hdr_id[] = "builtin.hdr";
std::string warning;
bool legacy_setup = false;

size_t Find(const Stack& stack, const std::string& id) {
    for (size_t i = 1; i < stack.size(); ++i)
        if (stack[i].id == id) return i;
    return 0;
}

std::string ReadString(const std::string& key, size_t limit = kMaxCVarSetupBytes) {
    size_t bytes = 0;
    if (!rats::config::Get(kConfigSection,key.c_str(),nullptr,&bytes) || !bytes || bytes > limit+1) return {};
    std::string value(bytes,0);
    if (!rats::config::Get(kConfigSection,key.c_str(),value.data(),&bytes)) return {};
    value.resize(std::strlen(value.c_str()));
    return value;
}

std::string Encode(const Stack& stack) {
    if (stack.size() == 1) return "2 0";
    std::ostringstream out;
    out.imbue(std::locale::classic());
    const bool choices = std::any_of(stack.begin(),stack.end(),[](const auto& layer){return !layer.retained.empty();});
    out << (choices ? "3 " : "2 ") << stack.size();
    for (const auto& layer : stack) {
        std::ostringstream data;
        data.imbue(std::locale::classic());
        if (!layer.rows.empty()) {
            data << kCVarSharePrefix << "/3 " << layer.rows.size() << " 0 0 0 0 0 0 " << std::setprecision(17);
            for (const auto& row : layer.rows) WriteSharedCVar(data,row,true);
        }
        out << ' ' << std::quoted(layer.id) << ' ' << std::quoted(layer.title) << ' ' << layer.enabled
            << ' ' << std::quoted(layer.source) << ' ' << data.view().size() << ' ' << data.view();
        if (choices) {
            out << ' ' << layer.retained.size();
            for (const auto& [name,rank] : layer.retained) out << ' ' << std::quoted(name) << ' ' << rank;
        }
    }
    return std::move(out).str();
}

std::string Source(const Stack& stack) {
    const auto i = Find(stack,alteria_id);
    return i && stack[i].enabled ? stack[i].source : std::string{};
}

void Clear() {
    saved.assign(1, {});
    legacy_setup = false;
    rats::config::Set(kConfigSection,storage,"2 0");
    warning.clear();
}

void Load() {
    saved.assign(1,{});
    warning.clear();
    const auto data = ReadString(storage);
    legacy_setup = data.empty();
    if (data.empty() || data == "2 0") return;
    warning = "Could not read preset priorities. Your saved controls are unchanged.";
    std::istringstream in(data);
    in.imbue(std::locale::classic());
    unsigned version = 0, count = 0;
    if (!(in >> version >> count) || version < 1 || version > 3 || count < 2 || count > 133) return;
    Stack stack(count);
    Names ids;
    for (auto& layer : stack) {
        size_t bytes = 0;
        if (!(in >> std::quoted(layer.id) >> std::quoted(layer.title) >> layer.enabled
              >> std::quoted(layer.source) >> bytes) || in.get() != ' ' || bytes > data.size() ||
              layer.id.size() > 96 || layer.title.size() > 96 || !ids.insert(layer.id).second) return;
        if (&layer == &stack.front()) {
            if (!layer.id.empty() || !layer.enabled) return;
        } else if (layer.id.empty() || layer.title.empty()) return;
        AlteriaSource source;
        if (layer.id == alteria_id ? !source.Load(layer.source) : !layer.source.empty()) return;
        if (bytes) {
            std::string setup(bytes,0), error;
            if (!in.read(setup.data(),bytes) || !ParseCVarSetup(setup.c_str(),&layer.rows,&error)) return;
        }
        if (version == 3) {
            size_t choices = 0;
            if (!(in >> choices) || choices > layer.rows.size() || (choices && layer.id.empty())) return;
            if (!choices) continue;
            Names names;
            for (const auto& row : layer.rows) names.insert(row.name);
            for (size_t i = 0; i < choices; ++i) {
                std::string name;
                uint64_t rank = 0;
                if (!(in >> std::quoted(name) >> rank) || !rank || rank > UINT32_MAX ||
                    !names.contains(name) || !layer.retained.emplace(name,rank).second) return;
            }
        }
    }
    if ((in >> std::ws).peek() != EOF) return;
    legacy_setup = version == 1;
    // The full stack records both the source revision and whether it is on.
    // Losing the redundant single-preset key must not discard the entire stack.
    if (Find(stack,alteria_id) && Source(stack) != current_preset_key) SelectCurrentPreset(Source(stack));
    saved = std::move(stack);
    warning.clear();
}

using Owners = std::map<std::string,size_t,CVarNameLess>;
Owners Priority(const Stack& stack, size_t exclude = SIZE_MAX, bool include_disabled = false) {
    Owners owners;
    for (size_t i = 0; i < stack.size(); ++i) {
        const auto& layer = stack[i];
        if (i == exclude || (!layer.enabled && !include_disabled)) continue;
        for (const auto& row : layer.rows) {
            auto& owner = owners[row.name];
            if (!owner || (layer.enabled != stack[owner].enabled ? layer.enabled :
                layer.Rank(row.name) >= stack[owner].Rank(row.name))) owner = i;
        }
    }
    return owners;
}

struct Conflict {
    std::string name, category, current, incoming;
    bool linked = false;
    size_t owner = 0;
};

std::string ConflictValue(const SharedCVar& row) {
    if (row.is_text) return row.text;
    if (!row.value_valid) return "No override";
    char value[48]{};
    std::snprintf(value,sizeof(value),"%.9g",row.value);
    return value;
}

// Only ask about other presets. A disabled owner can return later. Routine
// library refreshes keep existing decisions without prompting for them again.
void CollectConflicts(const Stack& stack, size_t incoming, std::vector<Conflict>* conflicts,
                      const Names& unchanged = {}) {
    if (stack.size() < 3) return;
    const auto owners = Priority(stack,incoming,true);
    std::map<std::string,const SharedCVar*,CVarNameLess> current;
    for (size_t i = 1; i < stack.size(); ++i) {
        if (i == incoming) continue;
        for (const auto& row : stack[i].rows)
            if (owners.at(row.name) == i) current.emplace(row.name,&row);
    }
    for (const auto& row : stack[incoming].rows) {
        const auto it = current.find(row.name);
        if (it == current.end() || unchanged.contains(row.name)) continue;
        const auto owner = owners.at(row.name);
        const auto& layer = stack[owner];
        conflicts->push_back({row.name,layer.title + (layer.enabled ? "" : " (off)"),
            ConflictValue(*it->second),ConflictValue(row),false,owner});
    }
}

void ResolveConflicts(Stack* stack, size_t incoming, const std::vector<Conflict>& conflicts, const Names& replace) {
    std::map<std::string,uint64_t,CVarNameLess> highest;
    for (const auto& layer : *stack)
        for (const auto& [name,rank] : layer.retained) highest[name] = std::max(highest[name],rank);
    for (const auto& item : conflicts) {
        if (!item.owner) continue; // Manual AlteriaX transfers are handled separately.
        auto& selected = (*stack)[replace.contains(item.name) ? incoming : item.owner];
        selected.retained[item.name] = highest[item.name]+1;
    }
}

// An explicit deletion or an approved AlteriaX conflict can remove a group
// leader. Pass the group widget and shortcut to its first surviving child.
void Erase(Rows* rows, const Names& names) {
    if (names.empty()) return;
    std::map<std::string,SharedCVar*,CVarNameLess> leaders, promoted;
    for (auto& row : *rows)
        if (row.combined && names.contains(row.name)) leaders.emplace(row.name,&row);
    for (auto& row : *rows) {
        if (row.parent.empty() || names.contains(row.name)) continue;
        const auto leader = leaders.find(row.parent);
        if (leader == leaders.end()) continue;
        const auto [it,first] = promoted.emplace(row.parent,&row);
        if (!first) { row.parent = it->second->name; continue; }
        const auto& old = *leader->second;
        row.parent.clear();
        row.linked_to = SIZE_MAX;
        row.combined = true;
        row.group_value = old.group_value;
        row.label = old.label;
        row.category = old.category;
        row.group_description = old.group_description;
        row.widget = old.widget;
        row.minimum = old.minimum;
        row.maximum = old.maximum;
        row.whole_numbers = old.whole_numbers;
        row.options = old.options;
        row.hotkey = old.hotkey;
    }
    std::erase_if(*rows,[&](const auto& row){return names.contains(row.name);});
}

// A personal preset made from existing controls takes over its originals
// when applied. Keep a distinct manual value as a fallback. Only transfer
// linked controls when both sides contain the entire, identical group.
void AdoptPersonalControls(Rows* manual, const Layer& layer, cvar_categories::Moves* moves = nullptr) {
    if (!layer.enabled || !layer.Personal() || manual->empty()) return;
    std::map<std::string,const SharedCVar*,CVarNameLess> by_name;
    for (const auto& row : layer.rows) by_name.emplace(row.name,&row);
    Names matches, keep_groups;
    for (const auto& row : *manual) {
        const auto it = by_name.find(row.name);
        if (it == by_name.end()) continue;
        const auto& copy = *it->second;
        if (row.hotkey != copy.hotkey || row.enabled != copy.enabled || row.value_valid != copy.value_valid ||
            row.is_text != copy.is_text || (row.is_text ? row.text != copy.text : row.value != copy.value) ||
            ConfigurationDifference(row,row.parent.c_str(),copy)) continue;
        matches.insert(row.name);
    }
    if (matches.empty()) return;
    const Layer::Categories category(layer);
    for (const auto* rows : {static_cast<const Rows*>(manual),&layer.rows})
        for (const auto& row : *rows)
            if (!row.parent.empty() && (!matches.contains(row.name) || !matches.contains(row.parent)))
                keep_groups.insert(row.parent);
    std::erase_if(*manual,[&](const auto& row) {
        if (!matches.contains(row.name) || keep_groups.contains(row.parent.empty() ? row.name : row.parent)) return false;
        if (moves && row.parent.empty()) moves->Track(row.category,category(row.category));
        return true;
    });
}

// Reconcile at transaction boundaries, never on a slider drag or a frame tick.
// Editing a visible value only edits its winner. Deleting a control explicitly
// also removes hidden copies so a future priority change cannot bring it back.
Stack Current() {
    auto stack = saved;
    const auto owners = Priority(stack);
    std::map<std::string,size_t,CVarNameLess> live;
    for (size_t i = 0; i < console_graphics_settings.size(); ++i) {
        const auto& e = console_graphics_settings[i];
        if (!e.saved || e.removed || e.widget == GraphicsWidget::Unlock) continue;
        if (owners.contains(e.name)) live.emplace(e.name,i);
        else stack.front().rows.push_back(SnapshotCVar(i));
    }
    Names deleted;
    for (const auto& pair : owners) if (!live.contains(pair.first)) deleted.insert(pair.first);
    for (size_t i = 0; i < stack.size(); ++i) {
        Erase(&stack[i].rows,deleted);
        const auto& layer = stack[i];
        const Layer::Categories category(layer);
        for (auto& row : stack[i].rows) {
            const auto owner = owners.find(row.name);
            if (owner == owners.end() || owner->second != i) continue;
            auto snapshot = SnapshotCVar(live.at(row.name));
            if (layer.Personal() && snapshot.category != row.category) {
                if (snapshot.category == category(row.category)) snapshot.category = row.category;
                else if (snapshot.category == layer.title) snapshot.category = "Custom";
                else if (CVarCategoryContains(layer.title,snapshot.category))
                    snapshot.category.erase(0,layer.title.size()+kCVarCategorySeparator.size());
            }
            row = std::move(snapshot);
        }
    }
    return stack;
}

struct Change {
    Stack stack;
    Rows rows;
    ImportReview review;
    std::string encoded;
    uint64_t revision = cvar_setup_revision;
    SharedCVarLayout layout;
    cvar_categories::Moves moves;
    bool replace = false;
    size_t adopted = 0;
};

Change Plan(Stack stack) {
    Change plan;
    plan.stack = std::move(stack);
    auto& error = plan.review.error;
    // A deleted or retired CVar must not inherit an old decision when re-added.
    for (auto& layer : plan.stack) {
        if (layer.retained.empty()) continue;
        Names names;
        for (const auto& row : layer.rows) names.insert(row.name);
        std::erase_if(layer.retained,[&](const auto& entry){return !names.contains(entry.first);});
    }
    const auto owners = Priority(plan.stack);
    if (owners.size() > kMaxCustomCVars) { error = "Control limit reached."; return plan; }
    plan.rows.reserve(owners.size());
    std::map<std::string,size_t,CVarNameLess> indices;
    for (size_t i = 0; i < plan.stack.size(); ++i) {
        const auto& layer = plan.stack[i];
        const Layer::Categories category(layer);
        Names leaders, names;
        if (layer.rows.size() > kMaxCustomCVars) { error = "Control limit reached."; return plan; }
        for (const auto& row : layer.rows) {
            if (!names.insert(row.name).second) { error = "Duplicate control: "+row.name; return plan; }
            if (row.combined) leaders.insert(row.name);
        }
        for (const auto& row : layer.rows) {
            const bool visible = layer.enabled && owners.at(row.name) == i;
            if (!row.parent.empty() && (!leaders.contains(row.parent) ||
                (layer.enabled && visible != (owners.at(row.parent) == i)))) {
                error = "Unlink this group before changing presets: " + row.parent;
                return plan;
            }
            if (!visible) continue;
            indices.emplace(row.name,plan.rows.size());
            plan.rows.push_back(row);
            if (layer.Personal()) {
                plan.rows.back().category = category(row.category);
                if (plan.rows.back().category.size() > kMaxCVarCategory) {
                    error = "Category path too long for "+row.name+". Shorten the preset or category name.";
                    return plan;
                }
            }
        }
    }
    for (auto& row : plan.rows)
        row.linked_to = row.parent.empty() ? SIZE_MAX : indices.at(row.parent);
    plan.review = ReviewCVarImport(&plan.rows,false,false);
    if (error.empty()) {
        plan.encoded = Encode(plan.stack);
        if (plan.encoded.size() > kMaxCVarSetupBytes) error = "Combined preset data exceeds 128 MiB.";
    }
    return plan;
}

bool Commit(Change* plan, std::string* message, bool share_keys = false) {
    if (plan->revision != cvar_setup_revision || !cvar_dialog.pending.empty()) {
        *message = "Controls changed. Review your selection again.";
        return false;
    }
    if (!plan->review.CanApply(share_keys || hotkey_capture.warn_only)) {
        *message = plan->review.error.empty() ? "Resolve the shared hotkeys first." : plan->review.error;
        return false;
    }
    // Restoration can compact indices between a preview and confirmation.
    auto review = ReviewCVarImport(&plan->rows,false,false);
    if (!review.CanApply(share_keys || hotkey_capture.warn_only) || review.shared_hotkeys != plan->review.shared_hotkeys) {
        *message = review.error.empty() ? "Hotkeys changed. Review the preset again." : review.error;
        return false;
    }
    const bool changed = review.added || review.updated || !review.remove.empty();
    if (changed) {
        ImportCVarSetup(&plan->rows,review);
        cvar_pending = true;
    }
    if (plan->layout.present) {
        if (plan->replace || saved.size() == 1) {
            cvar_control_sort = plan->layout.control_sort;
            cvar_category_sort = plan->layout.category_sort;
            cvar_control_reverse = plan->layout.control_reverse;
            cvar_category_reverse = plan->layout.category_reverse;
        }
        for (auto pair : {std::pair{&cvar_control_order,&plan->layout.controls},std::pair{&cvar_category_order,&plan->layout.categories}}) {
            if (plan->replace || saved.size() == 1) std::swap(*pair.first,*pair.second);
            std::set<std::string> seen(pair.first->begin(),pair.first->end());
            for (const auto& key : *pair.second) if (seen.insert(key).second) pair.first->push_back(key);
        }
    }
    plan->moves.Apply(&cvar_category_order);
    legacy_setup = false;
    saved = std::move(plan->stack);
    rats::config::Set(kConfigSection,storage,plan->encoded.empty()?nullptr:plan->encoded.c_str());
    warning.clear();
    const auto source = Source(saved);
    if (source != current_preset_key) SelectCurrentPreset(source);
    if (changed || plan->layout.present || !plan->moves.paths.empty()) SaveCVars();
    else ++cvar_setup_revision;
    message->clear();
    return true;
}

Change Add(Layer layer, bool replace, SharedCVarLayout layout = {}) {
    auto stack = Current();
    const auto original = stack.front().rows.size();
    cvar_categories::Moves moves;
    AdoptPersonalControls(&stack.front().rows,layer,&moves);
    if (layer.Personal() && !layout.categories.empty()) {
        const Layer::Categories category(layer);
        for (auto& path : layout.categories) path = category(path);
    }
    if (replace) stack.resize(1);
    else if (const auto i = Find(stack,layer.id)) {
        layer.retained = std::move(stack[i].retained);
        stack.erase(stack.begin()+i);
    }
    stack.push_back(std::move(layer));
    auto plan = Plan(std::move(stack));
    plan.moves = std::move(moves);
    plan.adopted = original-plan.stack.front().rows.size();
    plan.layout = std::move(layout);
    plan.replace = replace;
    return plan;
}

Change Delete(const Names& names) {
    auto stack = Current();
    for (auto& layer : stack) Erase(&layer.rows,names);
    std::erase_if(stack,[](const Layer& layer){return !layer.id.empty() && layer.rows.empty();});
    return Plan(std::move(stack));
}
} // namespace cvar_presets
