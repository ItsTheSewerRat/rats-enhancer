// SPDX-License-Identifier: MIT
#include "../cvars/nub.hpp"
#include "../cvars/natsu.hpp"
#include "alteria.inl"
#include "hdr_preset.inl"

namespace cvar_presets {
struct Personal {
    std::string id, name, setup;
};
void StorePersonal(size_t index, const Personal* preset) {
    const auto key = "Preset."+std::to_string(index);
    rats::config::Set(kConfigSection,(key+".Id").c_str(),preset?preset->id.c_str():nullptr);
    rats::config::Set(kConfigSection,(key+".Name").c_str(),preset?preset->name.c_str():nullptr);
    rats::config::Set(kConfigSection,(key+".Data").c_str(),preset?preset->setup.c_str():nullptr);
}

std::vector<Personal> Library() {
    std::vector<Personal> personal;
    unsigned count = 0;
    rats::config::Get(kConfigSection,"Preset.Count",count);
    for (unsigned i = 0; i < std::min(count,128u); ++i) {
        const auto key = "Preset."+std::to_string(i);
        auto id = ReadString(key+".Id",96);
        auto name = ReadString(key+".Name",95);
        auto setup = ReadString(key+".Data");
        if (name.empty() || setup.empty()) continue;
        if (!id.starts_with("user.")) id = "user."+std::to_string(i);
        personal.push_back({std::move(id),std::move(name),std::move(setup)});
    }
    return personal;
}

bool Parse(Layer* layer, const char* data, SharedCVarLayout* layout, std::string* message) {
    if (!ParseCVarSetup(data,&layer->rows,message,layout)) return false;
    if (layer->id.starts_with("builtin.")) {
        const auto prefix = layer->title + " / ";
        for (auto& row : layer->rows) row.category = prefix+row.category;
        for (auto& category : layout->categories) category = prefix+category;
    }
    message->clear();
    return true;
}

} // namespace cvar_presets

#include "personal_preset.inl"

namespace cvar_presets {
// A legacy preset key alone is insufficient proof of ownership. Only
// adopt a matching saved setup, leaving extra personal controls alone.
void LoadLibraryState() {
    Load();
    if (!warning.empty()) return;
    // Version 1 duplicated manual controls. Newer saves already transfer
    // ownership on Apply. Equal values after later edits are independent.
    if (legacy_setup)
        for (size_t i = 1; i < saved.size(); ++i) AdoptPersonalControls(&saved.front().rows,saved[i]);
    // Older profiles have active personal layers but no heading in Controls.
    // Match by ownership, never by the text of a saved category.
    if (std::any_of(saved.begin(),saved.end(),[](const auto& layer){return layer.Personal() && layer.enabled;})) {
        const auto owners = Priority(saved);
        std::vector<Layer::Categories> categories;
        categories.reserve(saved.size());
        for (const auto& layer : saved) categories.emplace_back(layer);
        for (auto& row : console_graphics_settings) {
            if (!row.saved || row.removed || row.widget == GraphicsWidget::Unlock) continue;
            const auto it = owners.find(row.name);
            if (it == owners.end() || !saved[it->second].Personal()) continue;
            auto path = categories[it->second](row.category);
            if (path.size() <= kMaxCVarCategory && path != row.category) {
                row.category = std::move(path);
                row.refresh = true;
            }
        }
    }
    AlteriaSource applied;
    if (applied.Load(current_preset_key) && !Find(saved,alteria_id)) {
        // Keep the selection even with an empty/offline cache. The verified
        // baseline will identify its controls when the library is ready.
        saved.insert(saved.begin()+1,Layer{alteria_id,applied.Name(),{},true,current_preset_key});
    }
    if (legacy_setup) {
        auto stack = Current();
        auto& manual = stack.front().rows;
        // Early versions duplicated whole built-in categories into the
        // personal slot. Only retire complete copies with matching metadata.
        for (size_t i = 1; i < stack.size(); ++i) {
            const auto& layer = stack[i];
            if (layer.id != alteria_id && layer.id != hdr_id) continue;
            const auto root = layer.id == hdr_id ? "HDR" : "AlteriaX";
            Names copies;
            for (const auto& row : manual) {
                if (CVarCategoryRoot(row.category) != root || row.combined || !row.parent.empty()) continue;
                if (std::any_of(layer.rows.begin(),layer.rows.end(),[&](const auto& other) {
                    return !_stricmp(row.name.c_str(),other.name.c_str()) && !ConfigurationDifference(row,"",other);
                })) copies.insert(row.name);
            }
            if (copies.size() == layer.rows.size()) Erase(&manual,copies);
        }
        // The previous HDR button created these four controls without a key.
        if (!Find(stack,hdr_id)) {
            Layer hdr{hdr_id,"HDR10",{},true,{}};
            Names names;
            for (const auto& row : manual) {
                if (row.category != "HDR" || row.combined || !row.parent.empty() || row.is_text || !row.value_valid) continue;
                for (const auto& item : hdr_preset::controls) {
                    if (row.name != item.name || row.label != item.label || row.value != item.value ||
                        row.widget != (item.choices.empty() ? GraphicsWidget::Toggle : GraphicsWidget::Dropdown)) continue;
                    hdr.rows.push_back(row);
                    names.insert(row.name);
                }
            }
            if (names.size() == std::size(hdr_preset::controls)) {
                Erase(&manual,names);
                stack.insert(stack.begin()+1,std::move(hdr));
            }
        }
        saved = std::move(stack);
    }
    if (current_preset_key.empty() || current_preset_key.starts_with(alteria_prefix) ||
        (saved.size() > 1 && (!legacy_setup || saved.size() != 2 || saved[1].id != hdr_id))) return;
    Layer layer{current_preset_key,"Nub's Preset",{},true,{}};
    std::string setup, error;
    if (current_preset_key == "builtin.nub") setup = kNubPreset;
    else {
        for (auto& item : Library()) if (item.id == current_preset_key) {
            layer.title = item.name;
            setup = std::move(item.setup);
            break;
        }
    }
    if (!ParseCVarSetup(setup.c_str(),&layer.rows,&error)) return;
    const auto review = ReviewCVarImport(&layer.rows,false,false);
    if (!review.CanApply(false) || review.updated || review.added) return;
    if (layer.id == "builtin.nub")
        for (auto& row : layer.rows) row.category = layer.title+" / "+row.category;
    auto stack = Current();
    Names names;
    for (const auto& row : layer.rows) names.insert(row.name);
    Erase(&stack.front().rows,names);
    stack.push_back(std::move(layer));
    auto plan = Plan(std::move(stack));
    Commit(&plan,&warning);
}

void Choose(const std::string& id, const std::string& name, const char* data, std::string* message) {
    Layer layer{id,name,{},true,{}};
    SharedCVarLayout layout;
    if (!Parse(&layer,data,&layout,message)) return;
    ReviewAddition(std::move(layer),std::move(layout));
}

// Use the same winning entries for the dashboard counts and the Controls
// headings. A shared category stays together at its highest owner's priority.
struct PrioritySummary {
    uint64_t revision = UINT64_MAX;
    std::vector<size_t> wins;
    std::map<std::string,size_t,std::less<>> categories;
};

const PrioritySummary& Summary() {
    static PrioritySummary summary;
    if (summary.revision != cvar_setup_revision || summary.wins.size() != saved.size()) {
        summary.wins.assign(saved.size(),0);
        summary.categories.clear();
        const auto owners = Priority(saved);
        for (const auto& row : console_graphics_settings) {
            if (!row.saved || row.removed || row.widget == GraphicsWidget::Unlock) continue;
            const auto owner = owners.find(row.name);
            if (owner == owners.end() || !owner->second) continue;
            ++summary.wins[owner->second];
            if (row.linked_to != SIZE_MAX) continue;
            auto& priority = summary.categories[std::string(CVarCategoryRoot(row.category))];
            priority = std::max(priority,owner->second);
        }
        summary.revision = cvar_setup_revision;
    }
    return summary;
}

void OrderPresetCategories(CVarCategoryTree* tree) {
    if (saved.size() < 3) return;
    const auto& priorities = Summary().categories;
    // Leave unassigned categories in their own slots.
    auto& roots = tree->nodes.front().children;
    std::vector<size_t> slots;
    std::vector<std::pair<size_t,size_t>> ranked;
    for (size_t i = 0; i < roots.size(); ++i) {
        const auto& root = tree->nodes[roots[i]].path;
        if (const auto it = priorities.find(root); it != priorities.end()) {
            slots.push_back(i);
            ranked.emplace_back(it->second,roots[i]);
        }
    }
    std::stable_sort(ranked.begin(),ranked.end(),[](const auto& a, const auto& b){return a.first > b.first;});
    for (size_t i = 0; i < slots.size(); ++i) roots[slots[i]] = ranked[i].second;
}

void DrawPriority(std::string* message) {
    const float em = ImGui::GetFontSize(), gap = ImGui::GetStyle().ItemSpacing.x;
    const auto width = ImGui::GetContentRegionAvail().x;
    skin::SeparatorText("Active presets");
    if (!warning.empty()) ImGui::TextWrapped("%s",warning.c_str());
    if (saved.size() == 1) {
        ImGui::TextDisabled("No active presets");
    } else {
        const auto& wins = Summary().wins;
        const auto active = std::count_if(saved.begin()+1,saved.end(),[](const Layer& layer){return layer.enabled;});
        const auto count = std::to_string(active)+" of "+std::to_string(saved.size()-1);
        if (skin::current) theme_ui::Facts({{"Enabled",count.c_str()},{"Priority","Highest first"}});
        else ImGui::Text("Enabled  %s    Highest priority first",count.c_str());
        if (!editor_enabled.load()) ImGui::TextWrapped("Live editing is off. Presets are saved but inactive.");
        // Defer changes until every row is drawn. A successful commit replaces
        // the stack and invalidates references held by this loop.
        size_t selected = 0;
        enum { Toggle, Remove, Raise, Lower } action = Toggle;
        for (size_t i = saved.size()-1; i > 0; --i) {
            const auto& layer = saved[i];
            ImGui::PushID(layer.id.c_str());
            const float reserve = 2*ImGui::GetFrameHeight()+3*gap+6*em;
            const bool wide = width >= reserve+13*em;
            bool enabled = layer.enabled;
            const auto label = std::to_string(saved.size()-i)+"   "+layer.title+"    "+
                (enabled ? std::to_string(wins[i])+" / "+std::to_string(layer.rows.size()) : "Off");
            if (skin::SettingCheckbox(label.c_str(),&enabled,wide ? reserve : 0)) { selected = i; action = Toggle; }
            if (layer.enabled) ImGui::SetItemTooltip("Supplies %zu of %zu controls. Shared CVars follow your conflict choices first, then preset order.",wins[i],layer.rows.size());
            else ImGui::SetItemTooltip("Enable at this priority.");
            if (wide) ImGui::SameLine(ImGui::GetCursorPosX()+width-reserve+gap);
            ImGui::BeginDisabled(i+1 == saved.size());
            if (ImGui::ArrowButton("##up",ImGuiDir_Up)) { selected = i; action = Raise; }
            ImGui::SetItemTooltip("Increase priority");
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::BeginDisabled(i == 1);
            if (ImGui::ArrowButton("##down",ImGuiDir_Down)) { selected = i; action = Lower; }
            ImGui::SetItemTooltip("Decrease priority");
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (skin::Button("Remove",{-1,0})) { selected = i; action = Remove; }
            ImGui::SetItemTooltip("Remove from the list. The saved preset stays in your library.");
            ImGui::PopID();
        }
        if (selected) {
            auto stack = Current();
            const auto name = stack[selected].title;
            switch (action) {
                case Remove: stack.erase(stack.begin()+selected); break;
                case Toggle: stack[selected].enabled = !stack[selected].enabled; break;
                case Raise: std::swap(stack[selected],stack[selected+1]); break;
                case Lower: std::swap(stack[selected],stack[selected-1]); break;
            }
            Request(Plan(std::move(stack)),(action == Remove ? "Remove " : "Update ")+name,
                    message,action == Remove ? &saved[selected] : nullptr);
        }
    }
}

bool RenamePersonal(Personal* item, const std::string& label, std::string* message) {
    if (const auto i = Find(saved,item->id)) {
        auto stack = Current();
        stack[i].title = label;
        auto change = Plan(std::move(stack));
        const auto& renamed = change.stack[i];
        const Layer::Categories before(saved[i]),after(renamed);
        for (const auto& row : renamed.rows)
            if (row.parent.empty()) change.moves.Track(before(row.category),after(row.category));
        if (!Commit(&change,message)) return false;
    }
    item->name = label;
    message->clear();
    return true;
}

void DrawPersonal(std::string* message) {
    static auto personal = Library();
    static int selected = 0;
    static char name[96]{};
    static std::optional<PersonalDraft> draft;
    constexpr char rename_id[] = "Rename preset", save_id[] = "Save personal preset";
    skin::SeparatorText("My presets");
    const float width = ImGui::GetContentRegionAvail().x, gap = ImGui::GetStyle().ItemSpacing.x;
    if (!personal.empty()) {
        auto& current = personal[selected];
        ImGui::SetNextItemWidth(-1);
        if (skin::BeginCombo("##personal",current.name.c_str())) {
            for (int i = 0; i < int(personal.size()); ++i) {
                ImGui::PushID(i);
                if (skin::ComboOption(personal[i].name.c_str(),selected == i)) selected = i;
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        const auto& item = personal[selected];
        const float third = (width-2*gap)/3;
        const bool wide = width > ImGui::GetFontSize()*19;
        if (skin::Button(Find(saved,item.id) ? "Reload" : "Apply",{wide ? third : -1.f,0}))
            Choose(item.id,item.name,item.setup.c_str(),message);
        if (wide) ImGui::SameLine();
        if (skin::Button("Rename",{wide ? third : -1.f,0})) {
            strcpy_s(name,item.name.c_str());
            draft.reset();
            ImGui::OpenPopup(rename_id);
        }
        if (wide) ImGui::SameLine();
        const bool assigned = Find(saved,item.id) != 0;
        ImGui::BeginDisabled(assigned);
        if (skin::Button("Delete",{-1,0})) ImGui::OpenPopup("Delete saved preset");
        ImGui::EndDisabled();
        if (assigned && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("Remove this preset from Active presets first.");
        if (skin::BeginPopupModal("Delete saved preset",nullptr,ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::Text("Delete %s from your library?",item.name.c_str());
            if (skin::Button("Delete") && !assigned) {
                personal.erase(personal.begin()+selected);
                for (size_t i = selected; i < personal.size(); ++i) StorePersonal(i,&personal[i]);
                StorePersonal(personal.size(),nullptr);
                rats::config::Set(kConfigSection,"Preset.Count",unsigned(personal.size()));
                selected = std::max(0,std::min(selected,int(personal.size())-1));
                *message = "Preset deleted.";
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (skin::Button("Cancel")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
    }
    if (skin::Button("Save personal preset",{-1,0})) {
        name[0] = 0;
        draft.emplace();
        ImGui::OpenPopup(save_id);
    }
    if (draft && !ImGui::IsPopupOpen(save_id)) draft.reset();
    const bool rename = !draft;
    if (draft) {
        const auto screen = ImGui::GetIO().DisplaySize;
        ImGui::SetNextWindowSize({std::min(screen.x*.92f,ImGui::GetFontSize()*44.f),0});
        ImGui::SetNextWindowSizeConstraints({0,0},{screen.x*.92f,screen.y*.9f});
    }
    if (skin::BeginPopupModal(rename ? rename_id : save_id,nullptr,ImGuiWindowFlags_AlwaysAutoResize)) {
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        if (draft) ImGui::SetNextItemWidth(-1);
        if (ImGui::InputTextWithHint("##name","Preset name",name,sizeof(name)) && draft) {
            draft->activation.reset();
            draft->activation_error.clear();
            draft->shared_hotkeys.clear();
            draft->share_keys = false;
        }
        const bool stale = draft && draft->revision != cvar_setup_revision;
        const bool deciding = draft && !stale && draft->activation &&
            draft->activation->answered < draft->activation->conflicts.size();
        if (stale) ImGui::TextWrapped("Controls changed. Reopen this window to select them again.");
        else if (deciding) DrawConflict(&*draft->activation,name);
        else if (draft) DrawPersonalControls(&*draft,personal);
        std::string label = name;
        const auto start = label.find_first_not_of(" \t");
        if (start == label.npos) label.clear();
        else label = label.substr(start,label.find_last_not_of(" \t")-start+1);
        const auto it = std::find_if(personal.begin(),personal.end(),[&](const auto& p){return !_stricmp(p.name.c_str(),label.c_str());});
        const bool existing = it != personal.end();
        const bool full = !existing && personal.size() >= 128;
        if (draft && full) ImGui::TextWrapped("Preset library full. Enter an existing name to overwrite it.");
        if (draft && !stale) {
            if (existing && Find(saved,it->id)) ImGui::TextWrapped("This replaces the preset's active controls.");
            if (!draft->activation_error.empty()) ImGui::TextWrapped("%s",draft->activation_error.c_str());
            DrawSharedHotkeys(draft->shared_hotkeys,&draft->share_keys);
        }
        const float button = (ImGui::GetContentRegionAvail().x-gap)*.5f;
        ImGui::BeginDisabled(deciding || label.empty() || label.find("##") != label.npos || (rename ? (existing && it != personal.begin()+selected) :
            (full || stale || draft->winners.empty() || !draft->error.empty())));
        bool close = false;
        const bool save = skin::Button(rename ? "Rename" : existing ? "Overwrite & activate" : "Save & activate",{rename ? 0.f : button,0});
        if (save || (deciding && draft->activation->answered == draft->activation->conflicts.size())) {
            if (rename) {
                auto& item = personal[selected];
                close = RenamePersonal(&item,label,message);
                if (close) StorePersonal(selected,&item);
            } else {
                const size_t index = it-personal.begin();
                if (draft->SaveAndActivate(label,index,&personal)) {
                    selected = int(index);
                    *message = "Personal preset saved and active.";
                    close = true;
                }
            }
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (skin::Button("Cancel",{rename ? 0.f : button,0}) || close) {
            draft.reset();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}
} // namespace cvar_presets

void DrawCVarPresets(std::string* message) {
    namespace skin = rats::ui::skin;
    ImGui::BeginDisabled(preset_update.Pending() || !cvar_dialog.pending.empty());
    cvar_presets::DrawPriority(message);
    skin::SeparatorText("Community presets");
    const auto width = ImGui::GetContentRegionAvail().x;
    const bool wide = width > 21*ImGui::GetFontSize();
    const float w = wide ? (width-ImGui::GetStyle().ItemSpacing.x)*.5f : -1.f;
    if (skin::Button("Nub's Preset",{w,0})) cvar_presets::Choose("builtin.nub","Nub's Preset",kNubPreset,message);
    ImGui::SetItemTooltip("23 controls for lighting, reflections, shadows and depth of field.");
    if (wide) ImGui::SameLine();
    if (skin::Button("Natsu's Preset",{-1,0})) cvar_presets::Choose("builtin.natsu","Natsu's Preset",kNatsuPreset,message);
    ImGui::SetItemTooltip("52 controls for textures, streaming, lighting and more.");
    cvar_presets::DrawPersonal(message);
    ImGui::EndDisabled();
    hdr_preset::Draw();
    DrawAlteria(alteria::Read());
    cvar_presets::DrawReview(message);
    DrawCVarReview(message,true,cvar_presets::Clear);
}
