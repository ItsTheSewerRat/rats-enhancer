// SPDX-License-Identifier: MIT
// Menu requests, snapshots and instances are protected by callback_mutex. All
// native UWidget calls, including input observations, run on the GameThread.
namespace widget_controls {
namespace model = ui_widgets;
namespace policy = rats::ui::widgets;
struct Config {
    policy::Rule rule;
    bool independent = false;
    uint32_t hotkey = 0;
    uint16_t controller = 0;
    int previous_mode = 0;
};
std::array<Config, model::groups.size()> group_config;
std::array<Config, std::size(model::definitions)> config;
bool interested = false;
bool hierarchy_resolved = false;
std::string status = "Waiting for UI widgets";
std::array<std::string, std::size(model::definitions)> item_status;
std::array<size_t, std::size(model::definitions)> counts{};
std::array<bool, std::size(model::definitions)> hidden{};
model::Input input;
model::NavigationInput navigation;
uintptr_t fight_getter = 0;
std::optional<bool> combat_state;
bool combat_requested = false;
std::string navigation_status = "Not resolved";
uintptr_t last_navigation_selection = 0;
std::atomic<bool> input_allowed{false};
std::atomic<ULONGLONG> input_sample_time{0};
struct Watch {
    ui_capture::WidgetNode node;
    std::optional<ui_capture::Property> text;
    model::ContentEvent event;
    bool notification = false;
};
struct Instance {
    size_t control = 0;
    ui_capture::WidgetNode node;
    std::unique_ptr<ui_hide::NativeTarget> target;
    ui_hide::WidgetOverride override;
    policy::Timer timer;
    std::vector<Watch> watches;
    std::vector<ui_capture::WidgetBinding> hover_children;
    uintptr_t focus_root = 0;
    bool quest_pending = false;
    bool failed = false;
    const char* reported = nullptr;
};
std::unordered_map<uintptr_t, Instance> instances;
std::deque<ui_capture::WidgetNode> queue;
std::unordered_map<uintptr_t, ui_capture::WidgetNode> snapshot, building;
std::set<uintptr_t> visited;
std::optional<ui_capture::RootBinding> scanning_root;
ULONGLONG next_scan = 0, next_input = 0;

policy::Rule Effective(size_t index) {
    const auto parent = model::MapParent(model::definitions[index]);
    auto rule = config[index].independent ? config[index].rule
        : parent != model::no_control && config[parent].independent ? config[parent].rule : group_config[model::definitions[index].group].rule;
    const auto capabilities = model::definitions[index].capabilities;
    rule.reveal_hover &= (capabilities & policy::Hover) != 0;
    rule.reveal_group_hover &= (capabilities & policy::GroupHover) != 0;
    rule.reveal_focus &= (capabilities & policy::Focus) != 0;
    rule.reveal_notification &= (capabilities & policy::Notification) != 0;
    rule.reveal_combat &= (capabilities & policy::Combat) != 0;
    rule.reveal_quest &= (capabilities & policy::Quest) != 0;
    if (!(capabilities & policy::AutoHide) && rule.mode == 2) rule.mode = 0;
    return rule;
}
void Changed(size_t index) {
    for (auto& [address, instance] : instances) if (instance.control == index) {
        instance.failed = false; instance.reported = nullptr;
    }
    interested = true;
    if (!counts[index]) next_scan = 0;
}
void Report(Instance* instance) {
    item_status[instance->control] = instance->override.status;
    if (instance->reported == instance->override.status) return;
    instance->reported = instance->override.status;
    char values[320]{};
    std::snprintf(values, sizeof(values), "; widget=%p serial=%d original_visibility=%u original_opacity=%.9g current_visibility=%u current_opacity=%.9g restored=%s GameThread=%lu",
        reinterpret_cast<void*>(instance->target->Address()), instance->node.binding.widget.serial,
        static_cast<unsigned>(instance->override.original.visibility), instance->override.original.opacity,
        static_cast<unsigned>(instance->override.current.visibility), instance->override.current.opacity,
        instance->override.restored ? "yes" : "no", GetCurrentThreadId());
    widget_capture_log.push_back(std::string("UI widget ") + model::definitions[instance->control].id + ": " + instance->override.status + values);
}
bool ChildPath(const ui_capture::WidgetNode& node, const char* path) {
    if (!path) return false;
    std::string_view remaining(path);
    const auto* part = &node;
    while (!remaining.empty()) {
        const auto slash = remaining.rfind('/');
        if (part->name != remaining.substr(slash == remaining.npos ? 0 : slash + 1)) return false;
        if (slash == remaining.npos) return true;
        remaining = remaining.substr(0, slash);
        const auto parent = snapshot.find(part->parent);
        if (parent == snapshot.end()) return false;
        part = &parent->second;
    }
    return false;
}
bool Matches(const ui_capture::WidgetNode& node, const model::Definition& definition) {
    if (!*definition.child) return node.type_path == definition.owner;
    if (!ChildPath(node, definition.child) && !ChildPath(node, definition.additional_child)) return false;
    auto address = node.parent;
    for (unsigned depth = 0; address && depth < 128; ++depth) {
        const auto parent = snapshot.find(address);
        if (parent == snapshot.end()) return false;
        if (parent->second.type_path == definition.owner) return true;
        address = parent->second.parent;
    }
    return false;
}
uintptr_t Owner(const ui_capture::WidgetNode& node, const char* type) {
    auto address = node.binding.widget.address;
    for (unsigned depth = 0; address && depth < 128; ++depth) {
        const auto found = snapshot.find(address);
        if (found == snapshot.end()) break;
        if (found->second.type_path == type) return address;
        address = found->second.parent;
    }
    return 0;
}
void PublishSnapshot() {
    counts.fill(0);
    const auto map_targets = model::MapTargets(snapshot);
    std::unordered_set<uintptr_t> matched;
    for (const auto& [address, node] : snapshot) {
        std::optional<ui_capture::ImageResource> icon;
        bool icon_read = false;
        for (size_t i = 0; i < config.size(); ++i) {
            const auto& definition = model::definitions[i];
            if (definition.group == 1) {
                const auto target = map_targets.find(address);
                if (target == map_targets.end() || target->second != i) continue;
            } else if (!Matches(node, definition)) continue;
            if (const auto* expected = model::definitions[i].icon_resource) {
                if (!icon_read) { icon = ui_binding_capture->WidgetImageResource(node, "Image"); icon_read = true; }
                if (!icon || icon->path != expected) continue;
            }
            matched.insert(address);
            ++counts[i];
            if (const auto parent = model::MapParent(definition); parent != model::no_control) ++counts[parent];
            auto old = instances.find(address);
            if (old != instances.end() && (old->second.node.binding.widget.serial != node.binding.widget.serial
                || old->second.node.binding.widget.index != node.binding.widget.index || old->second.control != i || !old->second.target->OwnsRoot())) {
                if (old->second.override.started || old->second.override.PendingRestore()) {
                    if (!old->second.override.Restore(old->second.target.get())) continue;
                    Report(&old->second);
                }
                instances.erase(old); old = instances.end();
            }
            if (old == instances.end()) {
                Instance instance; instance.control = i; instance.node = node;
                auto binding = node.binding;
                // A pooled entry can change function without changing UObject
                // identity. Its icon assignment is part of override ownership.
                if (icon) binding.edges.insert(binding.edges.end(), icon->edges.begin(), icon->edges.end());
                instance.target = std::make_unique<ui_hide::NativeTarget>(binding);
                if (!instance.target->Prepare()) { item_status[i] = instance.target->error; continue; }
                old = instances.emplace(address, std::move(instance)).first;
                widget_capture_log.push_back(std::string("UI binding ") + model::definitions[i].id + ": class=" + node.type_path
                    + " child=" + node.name + " address=" + ui_capture::Hex(address) + " " + old->second.target->BindingStatus());
            } else if (old->second.target->RefreshMissing()) {
                widget_capture_log.push_back(std::string("UI widget bindings recovered: ") + model::definitions[i].id);
            }
            break;
        }
    }
    for (auto it = instances.begin(); it != instances.end();) {
        if (matched.contains(it->first) && it->second.target->OwnsRoot()) { ++it; continue; }
        if (it->second.override.started || it->second.override.PendingRestore()) {
            if (!it->second.override.Restore(it->second.target.get())) { Report(&it->second); ++it; continue; }
            Report(&it->second);
        }
        it = instances.erase(it);
    }
    std::unordered_map<uintptr_t, std::vector<Watch>> previous;
    for (auto& [address, instance] : instances) {
        previous.emplace(address, std::move(instance.watches));
        instance.watches.clear(); instance.hover_children.clear();
        instance.focus_root = address;
        // The controller frame is a sibling of the selected buttons. Its
        // explicit focus owner is the toolbar, without broadening button rules.
        if (const auto* parent_name = model::definitions[instance.control].focus_parent) {
            instance.focus_root = 0;
            auto parent_address = instance.node.parent;
            for (unsigned depth = 0; parent_address && depth < 128; ++depth) {
                const auto parent = snapshot.find(parent_address);
                if (parent == snapshot.end()) break;
                if (parent->second.name == parent_name) { instance.focus_root = parent_address; break; }
                parent_address = parent->second.parent;
            }
        }
        const auto& definition = model::definitions[instance.control];
        if (definition.input_peer) {
            const auto owner = Owner(instance.node, definition.owner);
            for (const auto& [peer_address, peer] : snapshot)
                if (owner && peer.name == definition.input_peer && Owner(peer, definition.owner) == owner)
                    instance.hover_children.push_back(peer.binding);
        }
    }
    for (const auto& [child_address, child] : snapshot) {
        auto address = child_address;
        bool input_owner_found = false;
        for (unsigned depth = 0; address && depth < 128; ++depth) {
            const auto owner = instances.find(address);
            if (owner == instances.end()) {
                const auto parent = snapshot.find(address);
                if (parent == snapshot.end()) break;
                address = parent->second.parent; continue;
            }
            auto& instance = owner->second;
            const auto& definition = model::definitions[instance.control];
            // UMG_Common_RedDot is an empty container. Only the registered
            // visual styles prove that a badge is actually being displayed.
            const bool notification = (definition.capabilities & policy::Notification)
                && (child.type_path.starts_with("/Game/UI/Common/UIBP_P/CommonUI/RedDot/UMG_RedDot_")
                    || (definition.notification_self && child_address == address));
            const bool quest_text = model::QuestText(definition.quest_watch, child.name);
            const bool quest_state = model::QuestState(definition.quest_watch, child.type_path);
            if (notification || quest_text || quest_state) {
                Watch watch; watch.node = child; watch.notification = notification;
                if (quest_text) {
                    watch.text = ui_binding_capture->WidgetProperty(child, "Text");
                    if (watch.text && (watch.text->type != "TextProperty" || watch.text->size < 16 || watch.text->size > 32)) watch.text.reset();
                }
                const auto& prior = previous.at(address);
                const auto found = std::find_if(prior.begin(), prior.end(), [&](const auto& before) {
                    return before.node.binding.widget.address == child_address && before.node.binding.widget.serial == child.binding.widget.serial;
                });
                if (found != prior.end()) watch.event = found->event;
                if (notification || watch.text || quest_state) instance.watches.push_back(std::move(watch));
            }
            if (!input_owner_found && child_address != address && (child.name.starts_with("Btn_") || child.name.starts_with("Button") || child.name == "Task_Button"
                || child.type_path == "/Script/UMG.EditableText" || child.type_path == "/Script/UMG.EditableTextBox"
                || child.type_path == "/Script/UMG.CheckBox" || child.type_path.ends_with("_C"))
                && instance.hover_children.size() < 64) instance.hover_children.push_back(child.binding);
            input_owner_found = true;
            // A nested visual control (for example TraceInfo) must not prevent
            // its owning quest panel from observing the game's text updates.
            address = snapshot.at(address).parent;
        }
    }
    for (auto& [address, instance] : instances) {
        for (const auto& before : previous.at(address)) {
            if (before.notification || !before.event.visible) continue;
            if (std::none_of(instance.watches.begin(), instance.watches.end(), [&](const auto& after) {
                return after.node.binding.widget.address == before.node.binding.widget.address
                    && after.node.binding.widget.serial == before.node.binding.widget.serial;
            })) instance.quest_pending = true;
        }
    }
    status = "Live widget hierarchy resolved";
    hierarchy_resolved = true;
}
void Discover() {
    if (GetTickCount64() < next_scan && !scanning_root) return;
    if (!ui_binding_capture) ui_binding_capture = CreateWidgetSession(true);
    if (!ui_binding_capture) { hierarchy_resolved = false; status = "UI reflection unavailable"; next_scan = GetTickCount64() + 5000; return; }
    if (!ui_binding_capture->Done()) {
        ui_binding_capture->Step();
        if (!hierarchy_resolved) status = ui_binding_capture->Status();
        return;
    }
    if (!ui_binding_capture->MainWidget()) {
        hierarchy_resolved = false; status = ui_binding_capture->Status();
        ui_binding_capture.reset(); next_scan = GetTickCount64() + 5000; return;
    }
    if (!scanning_root) {
        scanning_root = ui_binding_capture->RefreshMainWidget();
        if (!scanning_root) {
            hierarchy_resolved = false; status = "Waiting for the live UI manager and main widget";
            ui_binding_capture.reset(); next_scan = GetTickCount64() + 1000; return;
        }
        const auto previous = snapshot.find(scanning_root->widget.address);
        if (previous == snapshot.end() || !ui_hide::Target(engine::Read, previous->second.binding).OwnsRoot()) hierarchy_resolved = false;
        queue.clear(); building.clear(); visited.clear();
        if (auto root = ui_binding_capture->DescribeWidget(*scanning_root, scanning_root->widget.address, 0, {})) queue.push_back(std::move(*root));
        else {
            hierarchy_resolved = false; status = "Main widget unavailable; retrying discovery";
            scanning_root.reset(); next_scan = GetTickCount64() + 1000; return;
        }
    }
    ui_binding_capture->BeginWidgetRead();
    const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(2);
    size_t count = 0;
    while (!queue.empty() && count++ < 64 && std::chrono::steady_clock::now() < until) {
        auto node = std::move(queue.front()); queue.pop_front();
        if (!visited.insert(node.binding.widget.address).second) continue;
        if (visited.size() > 32768 || node.binding.edges.size() > 512) {
            status = "Widget discovery budget reached; previous bindings retained";
            queue.clear(); scanning_root.reset(); next_scan = GetTickCount64() + 5000; return;
        }
        for (auto& child : ui_binding_capture->Children(node)) queue.push_back(std::move(child));
        building.emplace(node.binding.widget.address, std::move(node));
    }
    if (!queue.empty()) {
        if (!hierarchy_resolved) status = "Resolving individual UI widgets";
        return;
    }
    ui_hide::Target root(engine::Read, *scanning_root);
    if (root.OwnsRoot()) {
        snapshot = std::move(building); PublishSnapshot(); next_scan = GetTickCount64() + 2000;
    } else {
        hierarchy_resolved = false; status = "UI hierarchy changed; refreshing bindings"; next_scan = 0;
    }
    scanning_root.reset();
}
void Tick() {
    const bool running = runtime_active.load(std::memory_order_relaxed);
    const bool enabled = running && ui_enabled && !whole_ui_hidden && !ui_restoring;
    // Apply menu changes and input reveals on this engine callback. Discovery
    // runs afterward and never imposes its refresh interval on bound widgets.
    const auto now = GetTickCount64();
    // The UI's methods may not be readable at the first manager capture.
    // Resolve only after a live native widget has prepared, then retry missing
    // observations at a bounded interval without changing memory protection.
    if (enabled && !instances.empty() && (!input.attempted || (now >= next_input && (!input.bounds.cached || !input.hovered.Ready() || !input.FocusReady() || !navigation.Ready() || !fight_getter)))) {
        const bool report = !input.attempted;
        const bool bounds_before = input.bounds.cached != 0, fight_before = fight_getter != 0;
        const bool hover_before = input.HoverReady(), focus_before = input.FocusReady(), navigation_before = navigation.Ready();
        next_input = now + 2000;
        input.Resolve();
        if (!fight_getter) fight_getter = model::NativeGetter(engine::bindings.in_fight, true);
        if (!navigation.Ready()) navigation.Resolve();
        if (report || bounds_before != (input.bounds.cached != 0) || fight_before != (fight_getter != 0)
            || hover_before != input.HoverReady() || focus_before != input.FocusReady() || navigation_before != navigation.Ready()) {
            widget_capture_log.push_back(std::string("UI input bindings: hover=") + (input.HoverReady() ? "resolved" : "unavailable")
                + " painted bounds=" + (input.bounds.cached ? "resolved" : "unavailable")
                + " fight getter=" + (fight_getter ? "resolved" : "unavailable")
                + " keyboard focus=" + (input.FocusReady() ? "resolved" : "unavailable")
                + " controller navigation=" + (navigation.Ready() ? "resolved" : "unavailable"));
            navigation_status = navigation.Ready() ? "Getter resolved; waiting for menu selection" : "Getter unavailable";
        }
    }
    std::array<policy::Rule, std::size(model::definitions)> rules;
    std::array<bool, model::groups.size()> observe_group_hover{};
    unsigned observe_quests = 0;
    bool observe_focus = false, observe_combat = false, want_cursor = false;
    for (size_t i = 0; i < rules.size(); ++i) {
        rules[i] = Effective(i);
        if (rules[i].mode != 2) continue;
        observe_group_hover[model::definitions[i].group] |= rules[i].reveal_group_hover;
        observe_combat |= rules[i].reveal_combat;
        want_cursor |= rules[i].reveal_hover || rules[i].reveal_group_hover;
        observe_focus |= rules[i].reveal_focus;
        if (rules[i].reveal_quest) observe_quests |= model::definitions[i].quest_sources;
    }
    const bool observe_input = enabled && input_allowed.load() && now - input_sample_time.load() < 250;
    CURSORINFO cursor{};
    cursor.cbSize = sizeof(cursor);
    const bool pointer = observe_input && want_cursor && input.bounds.cached
        && GetCursorInfo(&cursor) && (cursor.flags & CURSOR_SHOWING);
    std::optional<bool> fighting;
    if (enabled && observe_combat && fight_getter && ui_binding_capture) {
        if (const auto role = ui_binding_capture->RoleManager())
            fighting = reinterpret_cast<bool (*)(uintptr_t)>(fight_getter)(role->address);
    }
    if (enabled && observe_combat && (fighting != combat_state || !combat_requested)) {
        widget_capture_log.push_back(std::string("UI combat reveal: ") + (!fighting ? "waiting for role manager or getter"
            : *fighting ? "in combat" : "out of combat"));
    }
    combat_requested = enabled && observe_combat;
    combat_state = fighting;
    std::vector<uintptr_t> navigation_path;
    if (observe_input && observe_focus && navigation.Ready() && ui_binding_capture) {
        if (const auto manager = ui_binding_capture->NavigationManager()) {
            const auto selected = navigation.Read(manager->address);
            navigation_path = model::FocusPath(engine::Read, snapshot, selected);
            navigation_status = !selected ? "Resolved; no menu selection"
                : navigation_path.empty() ? "Resolved; selected widget outside current hierarchy"
                : "Selected: " + snapshot.at(selected).name;
            if (!navigation_path.empty() && selected != last_navigation_selection) {
                widget_capture_log.push_back("UI controller selection: " + snapshot.at(selected).name + "; widget=" + ui_capture::Hex(selected)
                    + " manager=" + ui_capture::Hex(manager->address) + " GameThread=" + std::to_string(GetCurrentThreadId()));
            }
            last_navigation_selection = selected;
        } else {
            navigation_status = "Getter resolved; waiting for live navigation manager";
            last_navigation_selection = 0;
        }
    }
    std::unordered_map<uintptr_t, policy::Signals> signals;
    std::array<bool, model::groups.size()> group_hover{};
    std::array<bool, std::size(model::definitions)> element_hover{}, element_focus{};
    const auto hovered = [&](uintptr_t widget) {
        return input.hovered.Read(widget) || (pointer && input.bounds.Contains(widget, cursor.ptScreenPos));
    };
    unsigned quest_changes = 0;
    std::unordered_map<uintptr_t, bool> game_visible;
    for (auto& [address, instance] : instances) {
        const auto& rule = rules[instance.control];
        const auto& definition = model::definitions[instance.control];
        const bool observe_hover = observe_input && ((rule.mode == 2 && rule.reveal_hover) || observe_group_hover[definition.group]);
        const bool observe_selection = observe_input && rule.mode == 2 && rule.reveal_focus;
        const bool observe_notification = rule.mode == 2 && rule.reveal_notification;
        const bool observe_quest = (observe_quests & definition.quest_watch) != 0;
        if (!observe_hover && !observe_selection && !observe_notification && !observe_quest) continue;
        if (!enabled || !instance.target->OwnsRoot()) continue;
        ui_hide::State state{};
        if (instance.target->Read(&state) != ui_hide::Access::Live) continue;
        auto& signal = signals[address];
        if (std::exchange(instance.quest_pending, false)) quest_changes |= definition.quest_watch;

        if (observe_input && state.visibility != 1 && state.visibility != 2) {
            if (observe_hover && input.HoverReady()) {
                signal.hover = hovered(address);
                for (const auto& child : instance.hover_children) {
                    if (signal.hover) break;
                    ui_hide::Target target(engine::Read, child);
                    if (target.OwnsRoot() && target.Read(&state) == ui_hide::Access::Live
                        && state.visibility != 1 && state.visibility != 2)
                        signal.hover = hovered(child.widget.address);
                }
                // A label and its value can be separate widgets of one control.
                // Keep that control distinct from all other rows in its group.
                if (definition.additional_child || instance.control == model::minimap_index || instance.control == model::radar_index) element_hover[instance.control] |= signal.hover;
            }
            if (observe_selection) {
                signal.focus = std::find(navigation_path.begin(), navigation_path.end(), instance.focus_root) != navigation_path.end();
                if (!signal.focus && input.FocusReady()) signal.focus = input.Focus(address);
                for (const auto& child : instance.hover_children) {
                    ui_hide::Target target(engine::Read, child);
                    if (!signal.focus && input.FocusReady() && target.OwnsRoot() && target.Read(&state) == ui_hide::Access::Live
                        && state.visibility != 1 && state.visibility != 2) signal.focus = input.Focus(child.widget.address);
                }
                if (definition.additional_child) element_focus[instance.control] |= signal.focus;
            }
        }
        group_hover[model::definitions[instance.control].group] |= signal.hover;
        for (auto& watch : instance.watches) {
            if (watch.notification ? !observe_notification : !observe_quest) continue;
            const bool shown = model::GameVisible(engine::Read, snapshot, watch.node.binding.widget.address, &game_visible,
                [](uintptr_t widget, ui_hide::State live) {
                    const auto control = instances.find(widget);
                    return control == instances.end() ? live : control->second.override.GameState(live);
                });
            if (watch.notification) { if (rule.reveal_notification) signal.notification |= shown; continue; }
            ui_hide::Target target(engine::Read, watch.node.binding); std::array<uintptr_t, 2> text{};
            if (!target.OwnsRoot() || target.Read(&state) != ui_hide::Access::Live) { watch.event.visible = false; continue; }
            if (watch.text) {
                if (!engine::Read(watch.node.binding.widget.address + watch.text->offset, text.data(), sizeof(text))) { watch.event.visible = false; continue; }
            } else {
                // Dungeon star conditions signal failure through opacity, even
                // when the requirement text is unchanged.
                if (const auto controlled = instances.find(watch.node.binding.widget.address); controlled != instances.end())
                    state = controlled->second.override.GameState(state);
                text[0] = state.visibility;
                std::memcpy(&text[1], &state.opacity, sizeof(state.opacity));
            }
            // FText shared data identity changes on these Lua SetText bindings.
            // No text content (including account IDs) is read or logged.
            if (watch.event.Observe(text, shown)) quest_changes |= definition.quest_watch;
        }
    }
    hidden.fill(false);
    for (auto& [address, instance] : instances) {
        const auto& rule = rules[instance.control];
        const bool requested = rule.mode != 0 || rule.transparency != 0;
        if (!enabled || !requested || instance.failed || !instance.target->OwnsRoot()) {
            if (instance.override.started || instance.override.PendingRestore()) {
                instance.override.Restore(instance.target.get()); Report(&instance);
            }
            instance.timer = {};
            continue;
        }
        const bool needs_hover = rule.mode == 2 && (rule.reveal_hover || rule.reveal_group_hover);
        const bool needs_focus = rule.mode == 2 && rule.reveal_focus;
        auto signal = signals[address];
        signal.hover |= element_hover[instance.control];
        signal.focus |= element_focus[instance.control];
        signal.group_hover = group_hover[model::definitions[instance.control].group];
        // Keep vital HUD elements visible when the requested state cannot
        // be read. A missing combat binding must not affect other rules.
        signal.combat = fighting.value_or(true);
        signal.quest = (quest_changes & model::definitions[instance.control].quest_sources) != 0;
        const bool hide = instance.timer.Hidden(rule, now, signal);
        const float opacity = hide ? 0.f : 1.f - static_cast<float>(std::clamp(rule.transparency, 0, 100)) / 100.f;
        const bool hard_hide = rule.mode == 1;
        const bool opacity_available = instance.target->HasOpacity();
        if ((hard_hide && !instance.target->VisibilitySetter()) || (!opacity_available && !hard_hide && opacity != 1.f)) {
            if (instance.override.PendingRestore()) instance.override.Restore(instance.target.get());
            item_status[instance.control] = hard_hide ? "Visibility control unavailable" : "Opacity control unavailable";
            continue;
        }
        if (!instance.override.Apply(instance.target.get(), hard_hide, opacity_available ? opacity : 1.f)) {
            instance.failed = true; Report(&instance); instance.override.Restore(instance.target.get());
        }
        hidden[instance.control] |= hide;
        Report(&instance);
        if (!instance.failed && ((needs_hover && !input.HoverReady()) || (needs_focus && (!input.FocusReady() || !navigation.Ready()))))
            item_status[instance.control] = "Auto-hide active; some input reveal bindings unavailable";
        if (!instance.failed && rule.mode == 2 && rule.reveal_combat && !fighting)
            item_status[instance.control] = "Shown while combat state is unavailable";
    }
    if (enabled && interested) Discover();
}
}
