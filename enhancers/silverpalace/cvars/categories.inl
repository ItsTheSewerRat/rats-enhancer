// SPDX-License-Identifier: MIT
// Category switches gate the runtime only. The saved per-control switches,
// hotkeys, preset ownership and values stay intact while a group is paused.
namespace cvar_categories {
std::set<std::string,std::less<>> paused;
constexpr char count_key[] = "CVar.Paused.Count";

void Load() {
    paused.clear();
    unsigned count = 0;
    rats::config::Get(kConfigSection,count_key,count);
    for (unsigned i = 0; i < std::min(count,unsigned(kMaxCustomCVars*2)); ++i) {
        char label[kMaxCVarCategory+1]{};
        size_t bytes = sizeof(label);
        if (rats::config::Get(kConfigSection,("CVar.Paused."+std::to_string(i)).c_str(),label,&bytes))
            paused.insert(label);
    }
}

const std::string& Group(const ConsoleGraphicsSetting& row) {
    return row.linked_to < console_graphics_settings.size() ? console_graphics_settings[row.linked_to].category : row.category;
}

bool AncestorPaused(std::string_view path) {
    for (auto split = path.find(kCVarCategorySeparator); split != path.npos;
         split = path.find(kCVarCategorySeparator,split+kCVarCategorySeparator.size()))
        if (paused.contains(path.substr(0,split))) return true;
    return false;
}

bool Paused(const ConsoleGraphicsSetting& row) {
    if (paused.empty()) return false;
    const auto& group = Group(row);
    return paused.contains(group) || AncestorPaused(group);
}

void Save() {
    unsigned previous = 0;
    rats::config::Get(kConfigSection,count_key,previous);
    unsigned i = 0;
    for (const auto& name : paused)
        rats::config::Set(kConfigSection,("CVar.Paused."+std::to_string(i++)).c_str(),name.c_str());
    rats::config::Set(kConfigSection,count_key,i);
    for (; i < std::min(previous,unsigned(kMaxCustomCVars*2)); ++i)
        rats::config::Set(kConfigSection,("CVar.Paused."+std::to_string(i)).c_str(),static_cast<const char*>(nullptr));
}

// Only move paths belonging to controls that actually changed categories.
// When a branch splits, the remaining controls still need the old settings.
struct Moves {
    std::map<std::string,std::string,std::less<>> paths;

    void Track(std::string_view from, std::string_view to) {
        if (from == to) return;
        paths.emplace(from,to);
        if (paused.empty()) return;
        for (;;) {
            const auto a = from.rfind(kCVarCategorySeparator), b = to.rfind(kCVarCategorySeparator);
            if (a == from.npos || b == to.npos) break;
            from = from.substr(0,a);
            to = to.substr(0,b);
            if (paused.contains(from)) paths.emplace(from,to);
        }
    }

    void Apply(std::vector<std::string>* order) const {
        if (paths.empty()) return;
        std::set<std::string_view> remaining;
        for (const auto& entry : console_graphics_settings) {
            if (!entry.saved || entry.removed || entry.linked_to != SIZE_MAX || entry.widget == GraphicsWidget::Unlock) continue;
            std::string_view path = entry.category;
            while (remaining.insert(path).second) {
                const auto split = path.rfind(kCVarCategorySeparator);
                if (split == path.npos) break;
                path = path.substr(0,split);
            }
        }
        std::vector<std::string> updated;
        std::set<std::string_view> seen;
        for (const auto& path : *order) {
            const auto it = paths.find(path);
            if ((it == paths.end() || remaining.contains(path)) && seen.insert(path).second) updated.push_back(path);
            if (it != paths.end() && seen.insert(it->second).second) updated.push_back(it->second);
        }
        order->swap(updated);
        auto next = paused;
        for (const auto& [from,to] : paths) {
            if (!paused.contains(from)) continue;
            if (!remaining.contains(from)) next.erase(from);
            next.insert(to);
        }
        if (paused != next) {
            paused.swap(next);
            Save();
        }
    }
};

void Set(const std::string& group, bool enabled) {
    const std::lock_guard lock(probe::callback_mutex);
    if (enabled) paused.erase(group);
    else paused.insert(group);
    Save();
    for (auto& row : console_graphics_settings) {
        if (!row.saved || row.removed || row.widget == GraphicsWidget::Unlock) continue;
        const auto& category = Group(row);
        if (!CVarCategoryContains(group,category)) continue;
        row.refresh = true;
        row.failed = false;
    }
    cvar_pending = true;
}
} // namespace cvar_categories
