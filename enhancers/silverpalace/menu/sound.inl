// SPDX-License-Identifier: MIT
namespace sound_controls {
struct Preset {
    std::string name;
    sound::Mix settings;
};
std::vector<Preset> presets{{"Vanilla",sound::vanilla},{"Improved",sound::improved}};
int selected = 1;

void LoadPresets() {
    unsigned count = 0;
    rats::config::Get(kConfigSection,"Sound.Preset.Count",count);
    const auto read = [](const std::string& key, sound::Mix* values) {
        char data[4096]{};
        size_t length = sizeof(data);
        return rats::config::Get(kConfigSection,key.c_str(),data,&length) && values->Decode(data);
    };
    for (unsigned i = 0; i < (std::min)(count,128u); ++i) {
        const auto key = "Sound.Preset."+std::to_string(i);
        char name[96]{};
        size_t length = sizeof(name);
        sound::Mix values;
        if (rats::config::Get(kConfigSection,(key+".Name").c_str(),name,&length) && *name && read(key+".Data",&values))
            presets.push_back({name,values});
    }
    rats::config::Get(kConfigSection,"Sound.Preset.Current",selected);
    if (selected < 0 || selected >= static_cast<int>(presets.size())) selected = 1;
    if (!read("Sound.Mix",&mix.settings)) mix.settings = presets[selected].settings;
}

void SaveCurrent() {
    rats::config::Set(kConfigSection,"Sound.Preset.Current",selected);
    rats::config::Set(kConfigSection,"Sound.Mix",mix.settings.Encode().c_str());
}

void StorePreset(size_t index) {
    const auto key = "Sound.Preset."+std::to_string(index-2);
    const bool present = index < presets.size();
    rats::config::Set(kConfigSection,(key+".Name").c_str(),present ? presets[index].name.c_str() : nullptr);
    rats::config::Set(kConfigSection,(key+".Data").c_str(),present ? presets[index].settings.Encode().c_str() : nullptr);
    rats::config::Set(kConfigSection,"Sound.Preset.Count",static_cast<unsigned>(presets.size()-2));
}

void QueueMix() {
    SaveCurrent();
    mix.pending = true;
    retry_at = 0;
    status = "Mix change requested";
}

void DrawPresets() {
    static char name[96]{};
    const bool modified = mix.settings != presets[selected].settings;
    const auto display = presets[selected].name + (modified ? " (modified)" : "");
    const float reserve = ImGui::CalcTextSize("Presets").x + 2*ImGui::GetStyle().FramePadding.x + ImGui::GetStyle().ItemSpacing.x;
    const bool inline_actions = ImGui::GetContentRegionAvail().x > reserve + 10*ImGui::GetFontSize();
    ImGui::SetNextItemWidth(inline_actions ? -reserve : -FLT_MIN);
    if (ImGui::BeginCombo("##sound_preset",display.c_str())) {
        for (int i = 0; i < static_cast<int>(presets.size()); ++i) {
            if (i == 2) ImGui::Separator();
            ImGui::PushID(i);
            if (ImGui::Selectable(presets[i].name.c_str(),i == selected)) {
                selected = i;
                mix.settings = presets[i].settings;
                mix.enabled = true;
                rats::config::Set(kConfigSection,sound::AudioPreset::key,true);
                QueueMix();
            }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    if (inline_actions) ImGui::SameLine();
    if (ImGui::Button("Presets")) ImGui::OpenPopup("##sound_actions");
    const char* dialog = nullptr;
    if (ImGui::BeginPopup("##sound_actions")) {
        if (ImGui::MenuItem("Save as...",nullptr,false,presets.size() < 130)) {
            name[0] = 0;
            dialog = "Save audio preset";
        }
        if (ImGui::MenuItem("Revert changes",nullptr,false,modified)) {
            mix.settings = presets[selected].settings;
            QueueMix();
        }
        if (selected >= 2) {
            ImGui::Separator();
            if (ImGui::MenuItem("Overwrite...",nullptr,false,modified)) dialog = "Overwrite audio preset";
            if (ImGui::MenuItem("Rename...")) {
                std::snprintf(name,sizeof(name),"%s",presets[selected].name.c_str());
                dialog = "Rename audio preset";
            }
            if (ImGui::MenuItem("Delete...")) dialog = "Delete audio preset";
        }
        ImGui::EndPopup();
    }
    if (dialog) ImGui::OpenPopup(dialog);
    for (bool rename : {false,true}) {
        if (!ImGui::BeginPopupModal(rename ? "Rename audio preset" : "Save audio preset",nullptr,ImGuiWindowFlags_AlwaysAutoResize)) continue;
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        ImGui::InputTextWithHint("##name","Preset name",name,sizeof(name));
        std::string label(name);
        label.erase(0,label.find_first_not_of(" \t"));
        label.erase(label.find_last_not_of(" \t")+1);
        bool duplicate = false;
        for (const auto& preset : presets) if (!_stricmp(label.c_str(),preset.name.c_str())) duplicate = true;
        if (duplicate) rats::ui::StatusText("That name is already in use");
        ImGui::BeginDisabled(label.empty() || duplicate || label.find("##") != std::string::npos);
        if (ImGui::Button(rename ? "Rename" : "Save")) {
            if (rename) presets[selected].name = label;
            else { selected = static_cast<int>(presets.size()); presets.push_back({label,mix.settings}); }
            StorePreset(selected);
            SaveCurrent();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    for (bool erase : {false,true}) {
        if (!ImGui::BeginPopupModal(erase ? "Delete audio preset" : "Overwrite audio preset",nullptr,ImGuiWindowFlags_AlwaysAutoResize)) continue;
        ImGui::Text("%s %s?",erase ? "Delete" : "Overwrite",presets[selected].name.c_str());
        if (ImGui::Button(erase ? "Delete" : "Overwrite") && selected >= 2) {
            if (erase) {
                presets.erase(presets.begin()+selected);
                for (size_t i = selected; i <= presets.size(); ++i) StorePreset(i);
                selected = mix.settings == sound::vanilla ? 0 : 1;
            } else {
                presets[selected].settings = mix.settings;
                StorePreset(selected);
            }
            SaveCurrent();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}
}

bool DrawSound(reshade::api::effect_runtime*, const char* search) {
    constexpr std::string_view keywords = "Sound HDR low health focus levels trim volume weapon firearm bass draw charged shot shell ejection special gunfire equalizer vanilla improved audio mix presets master dynamics gain output combat EQ high shelf low mids secondary actions limiting limiter attack gunfire shots impacts low-pass high-pass filters LPF HPF threshold ratio release lookahead frequency";
    if (*search && std::search(keywords.begin(), keywords.end(), search, search + std::strlen(search),
        [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); }) == keywords.end()) return false;
    const std::lock_guard lock(probe::callback_mutex);
    ImGui::PushID("Sound");
    ImGui::SeparatorText("Audio mix");
    DrawFeature(AudioMix,"Toggle live mix changes. Audio HDR and game states require a restart.");
    sound_controls::DrawPresets();
    if (*sound_controls::status) rats::ui::StatusText(sound_controls::status);
    else if (!sound_controls::mix.enabled) rats::ui::StatusText("Live mix disabled.");
    auto& m = sound_controls::mix.settings;
    const auto& base = sound_controls::presets[sound_controls::selected].settings;
    const bool wide = ImGui::GetContentRegionAvail().x > ImGui::GetFontSize()*27.f;
    static int section = 0, channel = 0, layer = 0, group = 0;
    constexpr const char* sections[]{"Dynamics","Levels","Equalizer","Filters","Audio HDR","Low health and focus"};
    constexpr const char* channels[]{"Attacks","Gunfire","Secondary actions","Impacts","Master"};
    constexpr const char* groups[]{"Weapons / Presence","Weapons / Bass","Weapons / Mids",
                                    "Impacts / Presence","Impacts / Bass","Impacts / Mids","Weapon group / Low mids"};
    constexpr const char* layers[]{"Normal attacks","Secondary actions","Gunfire 1","Gunfire 2","Weapon impacts",
        "Firearm impacts","Draw and charged shot 2","Charged shot 3","Shell ejection","Special gunfire"};
    static std::string last_search;
    if (last_search != search) {
        last_search = search;
        const auto find = [&](const auto& items, int* index) {
            for (size_t i = 0; i < std::size(items); ++i) {
                const std::string_view item = items[i];
                if (std::search(item.begin(),item.end(),search,search+last_search.size(),
                    [](unsigned char a,unsigned char b){return std::tolower(a)==std::tolower(b);}) != item.end()) {
                    *index = static_cast<int>(i);
                    return true;
                }
            }
            return false;
        };
        if (*search && !find(sections,&section)) {
            if (find(channels,&channel)) section = 0;
            else if (find(layers,&layer)) section = 3;
            else if (find(groups,&group)) section = 2;
            else {
                constexpr const char* terms[]{"threshold ratio release lookahead limiter output","trim volume","eq frequency shelf","low-pass high-pass lpf hpf"};
                find(terms,&section);
            }
        }
    }
    ImGui::SeparatorText("Mix controls");
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::Combo("##sound_section",&section,sections,static_cast<int>(std::size(sections)));
    ImGui::PushID(section);
    if (section == 0 || section == 2 || section == 3) {
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (section == 0) ImGui::Combo("##channel",&channel,channels,static_cast<int>(std::size(channels)));
        if (section == 2) ImGui::Combo("##group",&group,groups,static_cast<int>(std::size(groups)));
        if (section == 3) ImGui::Combo("##layer",&layer,layers,static_cast<int>(std::size(layers)));
    }
    bool changed = false;
    ImGui::BeginDisabled(!sound_controls::mix.enabled);
    if (section == 2) {
        changed |= ImGui::Checkbox("Override this EQ stage",&m.eq[group]);
        ImGui::SetItemTooltip("Off restores the original dynamic EQ for this stage.");
    }
    if (section == 3) rats::ui::StatusText("0 removes this layer’s filter. Higher values filter more.");
    if (section == 4) {
        changed |= ImGui::Checkbox("Disable HDR mixing",&m.init.bypass);
        ImGui::BeginDisabled(m.init.bypass);
        changed |= ImGui::Checkbox("Override threshold",&m.init.threshold_override);
        ImGui::EndDisabled();
    }
    const auto rows = [&](auto draw) {
        if (!ImGui::BeginTable("##mix_rows",wide ? 2 : 1,ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) return;
        if (wide) ImGui::TableSetupColumn("Setting",ImGuiTableColumnFlags_WidthStretch,.7f);
        ImGui::TableSetupColumn("Value",ImGuiTableColumnFlags_WidthStretch,1.f);
        draw([&](const char* label, auto& value, auto original, float lo, float hi, const char* format) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::AlignTextToFramePadding();
            ImGui::TextWrapped("%s",label);
            if (wide) ImGui::TableSetColumnIndex(1);
            ImGui::PushID(label);
            ImGui::SetNextItemWidth((std::max)(1.f,ImGui::GetContentRegionAvail().x-ImGui::GetFrameHeight()-ImGui::GetStyle().ItemSpacing.x));
            if constexpr (std::is_same_v<decltype(value),int&>)
                ImGui::SliderInt("##value",&value,static_cast<int>(lo),static_cast<int>(hi),format,ImGuiSliderFlags_AlwaysClamp);
            else ImGui::SliderFloat("##value",&value,lo,hi,format,ImGuiSliderFlags_AlwaysClamp);
            changed |= ImGui::IsItemDeactivatedAfterEdit();
            ImGui::SameLine();
            if (DrawResetCircle("Reset to preset")) { value = original; changed = true; }
            ImGui::PopID();
        });
        ImGui::EndTable();
    };
    ImGui::PushID(section == 2 ? group : section == 3 ? layer : channel);
    rows([&](auto slider) {
        if (section == 0) {
            auto& d = m.dynamics[channel];
            const auto& ref = base.dynamics[channel];
            if (channel == 4) slider("Master gain",m.gain,base.gain,0,10,"%.1f dB");
            slider("Threshold",d.threshold,ref.threshold,-60,0,"%.1f dB");
            slider("Ratio",d.ratio,ref.ratio,1,50,"%.1f:1");
            slider("Output gain",d.output,ref.output,-24,12,"%+.1f dB");
            slider("Lookahead",d.lookahead,ref.lookahead,1,100,"%.0f ms");
            slider("Release",d.release,ref.release,10,1000,"%.0f ms");
        } else if (section == 1) {
            for (size_t i = 0; i < m.trim.size(); ++i)
                slider(sound::trim_names[i],m.trim[i],base.trim[i],-24,12,"%+.1f dB");
        } else if (section == 2) {
            ImGui::BeginDisabled(!m.eq[group]);
            for (size_t i = 0; i < 3; ++i) {
                const bool shelf = (group == 0 || group == 3) && i == 2;
                const auto prefix = shelf ? std::string("Shelf ") : std::to_string(i+1) + "  ";
                auto& b = m.bands[group][i];
                const auto& ref = base.bands[group][i];
                slider((prefix+"Gain").c_str(),b.db,ref.db,-12,12,"%+.1f dB");
                slider((prefix+"Frequency").c_str(),b.hz,ref.hz,20,20000,"%.0f Hz");
                if (!shelf) slider((prefix+"Q").c_str(),b.q,ref.q,.1f,10,"%.2f");
            }
            ImGui::EndDisabled();
        } else if (section == 3) {
            slider("Low-pass",m.low[layer],base.low[layer],0,100,"%d");
            slider("High-pass",m.high[layer],base.high[layer],0,100,"%d");
        } else if (section == 4) {
            ImGui::BeginDisabled(m.init.bypass);
            ImGui::BeginDisabled(!m.init.threshold_override);
            slider("Threshold",m.init.threshold,base.init.threshold,-48,48,"%.1f dB");
            ImGui::EndDisabled();
            slider("Ratio",m.init.ratio,base.init.ratio,1,100,"%.1f:1");
            slider("Release",m.init.release,base.init.release,10,5000,"%.0f ms");
            ImGui::EndDisabled();
        } else {
            slider("Low HP low-pass",m.init.health_low,base.init.health_low,0,100,"%d");
            slider("Low HP high-pass",m.init.health_high,base.init.health_high,0,100,"%d");
            slider("Focus low-pass",m.init.focus_low,base.init.focus_low,0,100,"%d");
            slider("Focus gain",m.init.focus_gain,base.init.focus_gain,-24,0,"%+.1f dB");
        }
    });
    ImGui::PopID();
    ImGui::EndDisabled();
    ImGui::PopID();
    if (changed) sound_controls::QueueMix();
    const auto* startup = sound_controls::startup_mix::Status();
    if (*startup && (section >= 4 || sound_controls::startup_mix::Pending())) rats::ui::StatusText(startup);
    else if (section >= 4) rats::ui::StatusText("These settings take effect on game restart.");
    ImGui::PopID();
    return true;
}
