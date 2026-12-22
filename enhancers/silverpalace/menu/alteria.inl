// SPDX-License-Identifier: MIT
bool auto_presets = false;
constexpr char auto_key[] = "AlteriaX.AutoUpdate";
constexpr char alteria_prefix[] = "alteria.";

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
    auto add = [&](const alteria::Rows& source, const char* category) {
        for (const auto& entry : source) {
            if (!memory && data.Streaming(entry.name)) continue;
            SharedCVar row;
            row.name = row.label = entry.name;
            row.category = category;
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
    add(data.configs[tier], "AlteriaX");
    add(data.streaming[memory], "AlteriaX streaming");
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

void DrawAlteria(const alteria::Snapshot& snapshot) {
    namespace skin = rats::ui::skin;
    const auto& data = snapshot.library;
    AlteriaSource applied;
    const bool selected = applied.Load(current_preset_key);
    if (!snapshot.busy && snapshot.Outdated(applied.revision))
        ImGui::TextWrapped("AlteriaX preset outdated. Applied %.8s, GitHub %.8s.",
            applied.revision.c_str(), snapshot.latest.c_str());
    if (!skin::CollapsingHeader("AlteriaX presets")) return;
    bool refreshing = snapshot.busy;
    ImGui::BeginDisabled(refreshing);
    if (skin::SettingCheckbox("Update presets automatically at startup", &auto_presets)) {
        rats::config::Set(kConfigSection, auto_key, auto_presets);
        refreshing = auto_presets;
    }
    ImGui::SetItemTooltip("Check AlteriaX / SP-Configs on GitHub. Controls stay unchanged until you apply a preset.");
    if (skin::Button(data ? "Check and update" : "Download presets")) refreshing = true;
    ImGui::EndDisabled();
    if (refreshing && !snapshot.busy) alteria::Refresh(true);
    if (ImGui::GetContentRegionAvail().x > 27.f * ImGui::GetFontSize()) ImGui::SameLine();
    rats::ui::StatusText(refreshing ? "Checking preset library..." : snapshot.status);
    if (!refreshing && snapshot.pending_cache) rats::ui::StatusText("Cache write failed. The next check will retry.");
    if (selected) {
        ImGui::TextDisabled("Applied  %s  %.8s", applied.Name().c_str(), applied.revision.c_str());
        if (data && ImGui::GetContentRegionAvail().x > 32.f * ImGui::GetFontSize()) ImGui::SameLine();
    }
    if (!data) return;
    ImGui::TextDisabled("Library  %.8s", data->revision.c_str());
    const bool ready = !refreshing && snapshot.CanReview(applied.revision);
    if (!refreshing && !ready) {
        rats::ui::StatusText(snapshot.latest.empty()
            ? "Cached and applied revisions differ. Check for updates before applying another tier."
            : "The library differs from GitHub. Retry the download before applying a preset.");
    }
    static AlteriaSource choice;
    static std::string last_source;
    if (last_source != current_preset_key) {
        last_source = current_preset_key;
        if (selected) choice = applied;
    }
    constexpr const char* tiers[]{"1 - RTX 4090 / 5080 or higher", "2 - RTX 4070 / RX 7800 XT",
        "3 - RTX 3060 / RX 6600 / Arc B580", "4 - GTX 1650 / RX 580 / Arc A380", "5 - GTX 1050 / integrated graphics"};
    constexpr const char* pools[]{"Keep current streaming settings", "3 GB VRAM", "6 GB VRAM", "8 GB VRAM",
        "10 GB VRAM", "12 GB VRAM", "16 GB VRAM or more"};
    skin::SettingLabel("Graphics tier", 20.f);
    skin::Combo("##alteria_config", &choice.tier, tiers, IM_ARRAYSIZE(tiers));
    ImGui::SetItemTooltip("Only live controls are imported. Some settings may be read-only.");
    skin::SettingLabel("Texture streaming", 20.f);
    skin::Combo("##alteria_vram", &choice.memory, pools, IM_ARRAYSIZE(pools));
    ImGui::SetItemTooltip("Choose Keep current streaming settings to preserve streaming controls during Replace.");
    ImGui::BeginDisabled(!ready);
    if (skin::Button("Review AlteriaX preset")) {
        choice.revision = data->revision;
        cvar_dialog.pending = AlteriaRows(*data, choice.tier, choice.memory);
        cvar_dialog.layout = {};
        cvar_dialog.Open(choice.Name() + " â€¢ " + choice.revision.substr(0,8), true, -1, choice.Key(),
                         AlteriaKeep(*data, choice.memory));
        cvar_dialog.overwrite = true;
        cvar_dialog.Refresh();
    }
    ImGui::EndDisabled();
}
