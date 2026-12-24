// SPDX-License-Identifier: MIT
namespace hdr_preset {
constexpr const char* devices[]{"sRGB", "Rec. 709", "Explicit gamma", "PQ 1000 nits", "PQ 2000 nits",
                                "scRGB 1000 nits", "scRGB 2000 nits"};
constexpr const char* gamuts[]{"Rec. 709", "P3 D65", "BT.2020", "ACES", "ACEScg"};
struct Control {
    const char* name;
    const char* label;
    int value;
    std::span<const char* const> choices{};
};
constexpr Control controls[]{
    {"r.HDR.EnableHDROutput", "HDR output", 1},
    {"r.HDR.Display.OutputDevice", "Output device", 3, devices},
    {"r.HDR.Display.ColorGamut", "Color gamut", 2, gamuts},
    {"r.HDR.UI.CompositeMode", "HDR UI compositing", 1}
};

// DrawCVarEditor holds the edit lock. Cache indices only until the next
// setup change, since imports and completed restores can compact the list.
using Indices = std::array<size_t, std::size(controls)>;
Indices FindControls() {
    static Indices indices;
    static uint64_t revision = UINT64_MAX;
    static size_t count = 0;
    if (revision != cvar_setup_revision || count != console_graphics_settings.size()) {
        revision = cvar_setup_revision;
        count = console_graphics_settings.size();
        indices.fill(SIZE_MAX);
        for (size_t i = 0; i < count; ++i) {
            const auto& entry = console_graphics_settings[i];
            if (entry.removed || !entry.saved) continue;
            for (size_t n = 0; n < indices.size(); ++n)
                if (!_stricmp(controls[n].name,entry.name.c_str())) indices[n] = i;
        }
    }
    return indices;
}

// This preset layers over the current graphics preset. Validate the entire
// edit before touching any row and never claim the surrounding linked group.
std::string Apply(bool enable) {
    if (enable && !editor_enabled.load()) return "Enable live CVar editing first.";
    if (preset_update.Pending()) return "Finish the AlteriaX update first.";
    const auto indices = FindControls();
    std::vector<SharedCVar> rows;
    for (size_t n = 0; n < indices.size(); ++n) {
        const auto i = indices[n];
        if (!enable && i == SIZE_MAX) continue;
        const auto& item = controls[n];
        auto& row = rows.emplace_back();
        if (i != SIZE_MAX) {
            const auto& entry = console_graphics_settings[i];
            if (entry.combined || entry.linked_to != SIZE_MAX) return "Unlink HDR controls before using this preset.";
            if (entry.text || entry.kind == console::Kind::String) return "HDR requires numeric controls.";
            static_cast<CVarConfiguration&>(row) = entry;
            row.hotkey = graphics_controls[kConsoleGraphicsControlBase+i].hotkey;
        } else {
            row.name = item.name;
            row.label = item.label;
            row.category = "HDR";
            row.whole_numbers = true;
            row.widget = item.choices.empty() ? GraphicsWidget::Toggle : GraphicsWidget::Dropdown;
            row.maximum = item.choices.empty() ? 1 : item.choices.size()-1;
            for (size_t j = 0; j < item.choices.size(); ++j)
                row.options.push_back({item.choices[j],static_cast<double>(j)});
        }
        row.enabled = enable;
        if (enable) {
            row.value_valid = true;
            row.value = item.value;
            row.literal.clear();
        }
    }
    if (rows.empty()) return "No HDR overrides to disable.";
    std::set<std::string> keep;
    for (size_t i = 0; i < console_graphics_settings.size(); ++i) {
        const auto& entry = console_graphics_settings[i];
        if (entry.saved && !entry.removed && std::find(indices.begin(),indices.end(),i) == indices.end())
            keep.insert(entry.name);
    }
    const auto review = ReviewCVarImport(&rows,false,false,keep);
    if (!review.error.empty()) return review.error;
    if (!review.remove.empty() || !review.CanApply(false)) return "Resolve conflicting HDR controls first.";
    if (review.added || review.updated) {
        ImportCVarSetup(&rows,review);
        SaveCVars();
        cvar_pending = true;
    }
    // An identical configuration may still need a retry after a rejected write.
    for (const auto i : FindControls()) {
        if (i == SIZE_MAX) continue;
        auto& entry = console_graphics_settings[i];
        if (entry.failed || entry.owned != enable) {
            entry.failed = false;
            entry.refresh = true;
            cvar_pending = true;
        }
    }
    return {};
}

const char* Status() {
    const auto indices = FindControls();
    bool pending = false, enabled = false, matches = true, saved = false;
    for (size_t n = 0; n < indices.size(); ++n) {
        if (indices[n] == SIZE_MAX) { matches = false; continue; }
        const auto& entry = console_graphics_settings[indices[n]];
        saved = true;
        if (entry.failed && (entry.enabled || entry.owned)) {
            static char error[256];
            std::snprintf(error,sizeof(error),"%s - %s",controls[n].label,entry.status.c_str());
            return error;
        }
        pending |= entry.refresh || entry.owned != entry.enabled;
        enabled |= entry.enabled;
        matches &= entry.enabled && entry.value == controls[n].value && entry.current == controls[n].value;
    }
    if (!editor_enabled.load()) return "Enable live CVar editing to apply HDR.";
    if (!saved) return nullptr;
    if (pending) return "Waiting for the game to update HDR controls.";
    if (!enabled) return "HDR overrides disabled.";
    return matches ? "HDR controls applied. Check Output color space on Home." : "Custom HDR controls active.";
}

void Draw() {
    namespace skin = rats::ui::skin;
    constexpr char hint[] = "Enable Windows HDR first. Uses HDR10 and BT.2020.";
    theme_ui::ChapterHeading(theme_ui::Panel::Presets,theme_ui::illustrations::Hdr,"Native HDR",hint);
    if (!skin::current || theme_ui::visible == theme_ui::Panel::All) rats::ui::StatusText(hint);
    static std::string error;
    static uint64_t revision = 0;
    if (revision != cvar_setup_revision) error.clear();
    ImGui::BeginDisabled(preset_update.Pending());
    ImGui::BeginDisabled(!editor_enabled.load());
    if (skin::Button("Apply HDR preset")) error = Apply(true);
    ImGui::SetItemTooltip("Use 1000-nit PQ, BT.2020 and HDR UI compositing. Keeps your graphics preset.");
    ImGui::EndDisabled();
    if (ImGui::GetContentRegionAvail().x > 24*ImGui::GetFontSize()) ImGui::SameLine();
    if (skin::Button("Disable HDR overrides")) error = Apply(false);
    ImGui::SetItemTooltip("Disable the four HDR controls and request their original game values.");
    ImGui::EndDisabled();
    revision = cvar_setup_revision;
    if (const auto* status = error.empty() ? Status() : error.c_str()) rats::ui::StatusText(status);
}
}
