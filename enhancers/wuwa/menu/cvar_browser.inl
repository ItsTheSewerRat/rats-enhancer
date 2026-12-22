// SPDX-License-Identifier: MIT

const char* SaveBrowserControl(const browser::Row& row, const char* category) {
    const std::lock_guard lock(probe::callback_mutex);
    if (row.read_only) return "Read-only";
    for (const auto& entry : console_graphics_settings) {
        if (_stricmp(entry.name.c_str(), row.name.c_str()) != 0) continue;
        if (!entry.removed || entry.owned) return "Already saved or still restoring.";
    }
    const auto i = AddCVar(row.name);
    if (i == SIZE_MAX) return "Control limit reached. Remove a saved control first.";
    auto& entry = console_graphics_settings[i];
    // Removed controls keep their index for hotkeys. A new read must not
    // inherit an old override, linked group, or key binding.
    const auto order = entry.added_order;
    entry = {};
    entry.added_order = order;
    entry.name = entry.label = row.name;
    entry.native_name.assign(row.name.begin(), row.name.end());
    entry.saved = true;
    entry.category = *category ? category : "Custom";
    entry.kind = row.kind;
    entry.whole_numbers = row.kind == console::Kind::Integer || row.kind == console::Kind::Boolean;
    if (row.kind == console::Kind::Boolean) entry.widget = GraphicsWidget::Toggle;
    if (row.kind == console::Kind::String) entry.text = std::make_unique<CVarText>();
    graphics_controls[kConsoleGraphicsControlBase+i] = {};
    hotkey_capture.Cancel();
    SaveCVars();
    return nullptr;
}

void DrawCVarBrowser() {
    static browser::Index index;
    static uint64_t revision = UINT64_MAX;
    static size_t restoring = 0;
    static char filter[192]{}, category[256] = "Custom";
    static int type = 0;
    static bool editable = false;
    static std::string message;
    static bool added=false;
    static const char* profile=nullptr;
    if(profile!=kConfigSection){message.clear();profile=kConfigSection;}
    const auto em = ImGui::GetFontSize();
    const float width = ImGui::GetContentRegionAvail().x;
    const bool wide = width >= 34 * em;
    const bool show_values = width >= 42 * em;
    ImGui::SetNextItemWidth(wide ? width - 18 * em : -1.f);
    bool changed = rats::ui::skin::SearchField("##find_cvar", i18n::Tr("Search unused CVars..."), filter, sizeof(filter));
    if (wide) ImGui::SameLine();
    ImGui::SetNextItemWidth(std::min(10 * em, width * .58f));
    const char* types[]{i18n::Tr("All types"),i18n::Tr("Integer"),i18n::Tr("Float"),i18n::Tr("String"),i18n::Tr("Boolean")};
    changed |= skin::Combo("##cvar_type", &type, types, static_cast<int>(std::size(types)));
    ImGui::SameLine();
    const bool refresh = skin::Button(i18n::Label("Refresh"),{-1,0});
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(i18n::Tr("Category"));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(wide ? std::max(5.f*em,ImGui::GetContentRegionAvail().x-12*em) : -1.f);
    ImGui::InputTextWithHint("##new_category", i18n::Tr("Custom"), category, sizeof(category));
    ImGui::SetItemTooltip("%s",i18n::Tr("Category for new controls. Adding a control leaves its override off."));
    if (wide) ImGui::SameLine();
    changed |= skin::Checkbox(i18n::Label("Editable only"), &editable);

    std::shared_ptr<const browser::Rows> rows;
    static std::vector<browser::Catalog::Sample> values;
    std::vector<std::string> saved;
    bool limited, scanning, rebuild, unavailable;
    {
        const std::lock_guard lock(probe::callback_mutex);
        cvar_browser.visible_until = GetTickCount64() + 500;
        if (refresh) {
            cvar_browser.refresh_at = 0;
            message.clear();
        }
        unavailable = graphics_console_checked && !graphics_console.manager;
        rows = cvar_browser.published;
        if (show_values) values = cvar_browser.values;
        scanning = cvar_browser.building != nullptr;
        limited = cvar_browser.limited;
        const auto pending = static_cast<size_t>(std::count_if(console_graphics_settings.begin(), console_graphics_settings.end(),
            [](const auto& entry) { return entry.removed && entry.owned; }));
        rebuild = rows != index.rows || revision != cvar_setup_revision || restoring != pending;
        if (rebuild) {
            restoring = pending;
            revision = cvar_setup_revision;
            for (const auto& entry : console_graphics_settings)
                if (!entry.removed || entry.owned) saved.push_back(entry.name);
        }
    }
    if (rebuild) index.Rebuild(rows, saved);
    if (rebuild || changed) index.Filter(filter, type, editable);
    if (!rows || index.filtered.empty()) {
        const std::lock_guard lock(probe::callback_mutex);
        cvar_browser.SetVisible({});
        cvar_browser.hover.clear();
    }
    if (!rows) {
        ImGui::TextDisabled("%s",i18n::Tr(unavailable ? "Console interface unavailable" :
            scanning ? "Reading registered CVars..." : "Waiting for gameplay"));
        return;
    }
    ImGui::TextDisabled(i18n::Tr("%zu / %zu unused CVars%s"), index.filtered.size(), index.available.size(),
                        scanning ? i18n::Tr("   Refreshing...") : "");
    if (limited) ImGui::TextWrapped("%s",i18n::Tr("Registry unavailable. Showing recognized preset CVars only."));
    if (!message.empty()) {
        if (added) ImGui::TextWrapped(i18n::Tr("Added %s with its override off."),message.c_str());
        else ImGui::TextWrapped("%s",i18n::Tr(message.c_str()));
    }
    if (index.filtered.empty()) {
        ImGui::TextDisabled("%s",i18n::Tr("No unused CVars match these filters."));
        return;
    }
    constexpr auto flags = ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_NoSavedSettings
        | ImGuiTableFlags_SizingStretchProp;
    std::string hover;
    static std::vector<size_t> visible;
    visible.clear();
    if (ImGui::BeginTable("##registered_cvars", show_values ? 4 : wide ? 3 : 2, flags)) {
        ImGui::TableSetupColumn(i18n::Label("Name"), ImGuiTableColumnFlags_WidthStretch);
        if (wide) ImGui::TableSetupColumn(i18n::Label("Type"), ImGuiTableColumnFlags_WidthFixed, 6 * em);
        if (show_values) ImGui::TableSetupColumn(i18n::Label("Current"), ImGuiTableColumnFlags_WidthFixed, 8 * em);
        ImGui::TableSetupColumn(" ", ImGuiTableColumnFlags_WidthFixed, 7 * em);
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableHeadersRow();
        ImGuiListClipper clip;
        clip.Begin(static_cast<int>(index.filtered.size()));
        while (clip.Step()) {
            for (int n = clip.DisplayStart; n < clip.DisplayEnd; ++n) {
                const auto id = index.filtered[n];
                const auto& row = (*rows)[id];
                const auto* label = types[1+static_cast<int>(row.kind)];
                ImGui::PushID(row.name.c_str());
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::AlignTextToFramePadding();
                if (ImGui::Selectable(row.name.c_str())) ImGui::SetClipboardText(row.name.c_str());
                if (ImGui::IsItemHovered()) hover = row.name;
                if (ImGui::BeginItemTooltip()) {
                    browser::Details info;
                    {
                        const std::lock_guard lock(probe::callback_mutex);
                        if (cvar_browser.detail.name == row.name) info = cvar_browser.detail;
                    }
                    ImGui::PushTextWrapPos(30 * em);
                    ImGui::Text("%s  (%s)", row.name.c_str(), label);
                    if (!info.name.empty()) {
                        ImGui::TextUnformatted(info.status ? i18n::Tr(info.status) : info.value.c_str());
                        if (!info.help.empty()) ImGui::TextUnformatted(info.help.c_str());
                    }
                    ImGui::TextDisabled("%s",i18n::Tr("Click to copy the name"));
                    ImGui::PopTextWrapPos();
                    ImGui::EndTooltip();
                }
                if (wide) { ImGui::TableNextColumn(); ImGui::TextDisabled("%s", label); }
                if (show_values) {
                    ImGui::TableNextColumn();
                    if (row.read_only) ImGui::TextDisabled("-");
                    else if (row.kind == console::Kind::String) ImGui::TextDisabled("%s",i18n::Tr("Hover"));
                    else {
                        const auto pos = visible.size();
                        visible.push_back(id);
                        ImGui::TextUnformatted(pos < values.size() && values[pos].id == id
                            ? values[pos].value.c_str() : "...");
                    }
                }
                ImGui::TableNextColumn();
                ImGui::BeginDisabled(row.read_only);
                if (skin::Button(i18n::Label(row.read_only ? "Read-only" : "Add"), {-1, 0})) {
                    const auto* error=SaveBrowserControl(row,category);
                    added=error==nullptr;
                    message=error?error:row.name;
                }
                ImGui::EndDisabled();
                ImGui::PopID();
            }
        }
        ImGui::EndTable();
    }
    const std::lock_guard lock(probe::callback_mutex);
    cvar_browser.hover = std::move(hover);
    if (rows == cvar_browser.published && visible != cvar_browser.visible)
        cvar_browser.SetVisible(visible);
}
