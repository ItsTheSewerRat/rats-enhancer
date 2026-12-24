// SPDX-License-Identifier: MIT
bool auto_presets = false;
constexpr char auto_key[] = "AlteriaX.AutoUpdate";

#include "../cvars/alteria_sync.inl"

void DrawAlteriaConflict() {
    namespace skin = rats::ui::skin;
    const std::unique_lock lock(probe::callback_mutex, std::try_to_lock);
    if (!lock.owns_lock()) return;
    auto& update = preset_update;
    constexpr auto id = "AlteriaX conflict";
    const bool waiting = update.answered < update.conflicts.size() && update.Valid();
    if (!ImGui::IsPopupOpen(id)) {
        if (!waiting) return;
        ImGui::OpenPopup(id);
    }
    const auto screen = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowSize({std::min(screen.x*.9f, ImGui::GetFontSize()*32.f), 0});
    ImGui::SetNextWindowSizeConstraints({0,0},{screen.x*.9f,screen.y*.85f});
    if (!skin::BeginPopupModal(id, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    if (!waiting) {
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }
    const auto& item = update.conflicts[update.answered];
    ImGui::TextDisabled("Control %zu of %zu", update.answered+1, update.conflicts.size());
    ImGui::TextWrapped("%s already exists in %s.", item.name.c_str(),
                       item.category.empty() ? "Custom" : item.category.c_str());
    ImGui::TextWrapped("Current value  %s", item.current.c_str());
    ImGui::TextWrapped("AlteriaX value  %s", item.incoming.c_str());
    ImGui::TextWrapped("%s", item.linked ? "Replace unlinks this control and moves it to AlteriaX." :
                                           "Replace moves this control to AlteriaX.");
    const float w = (ImGui::GetContentRegionAvail().x-ImGui::GetStyle().ItemSpacing.x)*.5f;
    const bool skip = skin::Button("Skip", {w,0});
    ImGui::SameLine();
    const bool replace = skin::Button("Replace", {w,0});
    if (skip || replace) {
        if (replace) update.replace.insert(item.name);
        if (++update.answered == update.conflicts.size()) ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void DrawAlteria(const alteria::Snapshot& snapshot) {
    namespace skin = rats::ui::skin;
    const auto& data = snapshot.library;
    AlteriaSource applied;
    const bool selected = applied.Load(current_preset_key);
    const auto& update = preset_update;
    const bool busy = snapshot.busy || update.Pending();
    if (!snapshot.busy && snapshot.Outdated(applied.revision)) {
        if (skin::current) theme_ui::Notice("AlteriaX update available", "Check and update to sync the active tier.");
        else ImGui::TextWrapped("AlteriaX update available.");
    }
    if (skin::current && theme_ui::visible == theme_ui::Panel::Presets)
        theme_ui::FeatureBand(theme_ui::illustrations::Alteria,"AlteriaX presets","Choose a graphics tier and texture streaming profile.");
    else if (!skin::CollapsingHeader("AlteriaX presets")) return;
    if (skin::SettingCheckbox("Auto-update at startup", &auto_presets))
        rats::config::Set(kConfigSection, auto_key, auto_presets);
    ImGui::SetItemTooltip("Check SP-Configs at startup and update the active AlteriaX tier. Personal edits are kept.");
    ImGui::BeginDisabled(busy);
    if (skin::Button("Check and update")) QueuePresetUpdate(AlteriaAction::Check);
    ImGui::EndDisabled();
    if (update.answered < update.conflicts.size()) rats::ui::StatusText("Waiting for your conflict choices.");
    else if (snapshot.busy || update.Pending()) rats::ui::StatusText("Checking presets...");
    else rats::ui::StatusText(update.source == current_preset_key && !update.status.empty() ?
                              update.status.c_str() : snapshot.status);
    if (!busy && snapshot.pending_cache) rats::ui::StatusText("Cache write failed. The next check will retry.");
    if (!data) return;
    const bool ready = !update.Pending() && snapshot.CanApply(applied.revision);
    if (!busy && !ready) rats::ui::StatusText("Check for updates to verify the preset library.");
    constexpr const char* tiers[]{"1 - RTX 4090 / 5080 or higher", "2 - RTX 4070 / RX 7800 XT",
        "3 - RTX 3060 / RX 6600 / Arc B580", "4 - GTX 1650 / RX 580 / Arc A380", "5 - GTX 1050 / integrated graphics"};
    constexpr const char* pools[]{"Keep current streaming settings", "3 GB VRAM", "6 GB VRAM", "8 GB VRAM",
        "10 GB VRAM", "12 GB VRAM", "16 GB VRAM or more"};
    static int initial_memory = 0;
    int memory = selected ? applied.memory : initial_memory;
    ImGui::BeginDisabled(!ready);
    skin::SettingLabel("Graphics tier", 20.f);
    if (skin::BeginCombo("##alteria_config", selected ? tiers[applied.tier] : "Choose a tier")) {
        for (int i = 0; i < IM_ARRAYSIZE(tiers); ++i) {
            const bool current = selected && applied.tier == i;
            if (skin::ComboOption(tiers[i], current) && !current)
                QueuePresetUpdate(AlteriaAction::Select, {i, memory, data->revision});
            if (current) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    ImGui::SetItemTooltip("Selecting a tier applies it immediately. Some settings may be read-only.");
    skin::SettingLabel("Texture streaming", 20.f);
    if (skin::Combo("##alteria_vram", &memory, pools, IM_ARRAYSIZE(pools))) {
        if (selected) QueuePresetUpdate(AlteriaAction::Select, {applied.tier, memory, data->revision});
        else initial_memory = memory;
    }
    ImGui::SetItemTooltip("Keep current streaming settings leaves your existing streaming controls unchanged.");
    if (selected) {
        if (skin::Button("Reset preset"))
            QueuePresetUpdate(AlteriaAction::Reset, {applied.tier, applied.memory, data->revision});
        ImGui::SetItemTooltip("Restore the selected tier's default values and deleted controls. Keep hotkeys and linked groups.");
    }
    ImGui::EndDisabled();
}
