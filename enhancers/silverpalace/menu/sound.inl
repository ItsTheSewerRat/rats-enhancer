// SPDX-License-Identifier: MIT
namespace sound_controls {
struct Preset {
    std::string name;
    sound::Mix settings;
};
std::vector<Preset> presets{{"Vanilla",sound::Mix{}},{"Improved",sound::Legacy{}.Convert()}};
int selected = 1;

void LoadPresets() {
    unsigned count = 0;
    rats::config::Get(kConfigSection,"Sound.Preset.Count",count);
    const auto read = [](const std::string& key, sound::Mix* values) {
        size_t length = 0;
        if (!rats::config::Get(kConfigSection,key.c_str(),nullptr,&length) || !length || length > 1024*1024) return false;
        std::string data(length,'\0');
        return rats::config::Get(kConfigSection,key.c_str(),data.data(),&length) && values->Decode(data.c_str());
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
    if (rats::ui::skin::BeginCombo("##sound_preset",display.c_str())) {
        for (int i = 0; i < static_cast<int>(presets.size()); ++i) {
            if (i == 2) ImGui::Separator();
            ImGui::PushID(i);
            if (rats::ui::skin::ComboOption(presets[i].name.c_str(),i == selected)) {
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
    if (rats::ui::skin::Button("Presets")) ImGui::OpenPopup("##sound_actions");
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
        if (!rats::ui::skin::BeginPopupModal(rename ? "Rename audio preset" : "Save audio preset",nullptr,ImGuiWindowFlags_AlwaysAutoResize)) continue;
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        ImGui::InputTextWithHint("##name","Preset name",name,sizeof(name));
        std::string label(name);
        label.erase(0,label.find_first_not_of(" \t"));
        label.erase(label.find_last_not_of(" \t")+1);
        bool duplicate = false;
        for (const auto& preset : presets) if (!_stricmp(label.c_str(),preset.name.c_str())) duplicate = true;
        if (duplicate) rats::ui::StatusText("That name is already in use");
        ImGui::BeginDisabled(label.empty() || duplicate || label.find("##") != std::string::npos);
        if (rats::ui::skin::Button(rename ? "Rename" : "Save")) {
            if (rename) presets[selected].name = label;
            else { selected = static_cast<int>(presets.size()); presets.push_back({label,mix.settings}); }
            StorePreset(selected);
            SaveCurrent();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (rats::ui::skin::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    for (bool erase : {false,true}) {
        if (!rats::ui::skin::BeginPopupModal(erase ? "Delete audio preset" : "Overwrite audio preset",nullptr,ImGuiWindowFlags_AlwaysAutoResize)) continue;
        ImGui::Text("%s %s?",erase ? "Delete" : "Overwrite",presets[selected].name.c_str());
        if (rats::ui::skin::Button(erase ? "Delete" : "Overwrite") && selected >= 2) {
            if (erase) {
                presets.erase(presets.begin()+selected);
                for (size_t i = selected; i <= presets.size(); ++i) StorePreset(i);
                selected = mix.settings == sound::Mix{} ? 0 : 1;
            } else {
                presets[selected].settings = mix.settings;
                StorePreset(selected);
            }
            SaveCurrent();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (rats::ui::skin::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}
}

namespace sound_controls {
void DynamicsRows(auto slider, sound::Dynamics& d, const sound::Dynamics& ref, bool attack = false) {
    slider("Threshold",d.threshold,ref.threshold,-60,0,"%.1f dB");
    slider("Ratio",d.ratio,ref.ratio,1,50,"%.1f:1");
    slider("Output gain",d.output,ref.output,-24,12,"%+.1f dB");
    slider(attack ? "Attack" : "Lookahead",d.lookahead,ref.lookahead,1,100,"%.0f ms");
    slider("Release",d.release,ref.release,10,1000,"%.0f ms");
}
}
#include "buses.inl"

bool DrawSound(reshade::api::effect_runtime*, const char* search) {
    constexpr std::string_view keywords="sound audio mix improved vanilla dynamics eq equalizer gain level volume filter compression limiter compressor reverb flanger meter pitch game settings low health focus hdr presets effects threshold release attack ratio music voice foley ambient audio channel routing speakers surround dialogue center cinematic voice lfe";
    const std::lock_guard lock(probe::callback_mutex);
    using namespace sound_controls;
    static Browser browser;
    const bool refreshed=browser.RefreshGroups();
    static std::string last_search;
    static bool search_match=false;
    if (refreshed) last_search.clear();
    auto query=Browser::Words(search);
    if (!query.empty()) {
        const auto& tree=browser.mixer;
        if (last_search!=query) {
            last_search=query;
            search_match=std::any_of(tree.searchable.begin(),tree.searchable.end(),[&](sound::Id id){return tree.Matches(id,query);});
        }
        if (!search_match && keywords.find(query)==keywords.npos) return false;
        if (!search_match) query.clear();
    }
    ImGui::PushID("Sound");
    using theme_ui::Panel;
    constexpr char routing[] = "Audio channel routing", global[] = "Global mix settings";
    if (rats::ui::skin::current && theme_ui::visible == Panel::Routing)
        theme_ui::FeatureBand(theme_ui::illustrations::Speakers,routing,"Check levels and adjust each speaker.");
    else if (rats::ui::skin::current && theme_ui::visible == Panel::Global)
        theme_ui::FeatureBand(theme_ui::illustrations::Mix,global,"Audio HDR and game state changes take effect after restart.");
    else theme_ui::ChapterHeading(Panel::Mixer,theme_ui::illustrations::Mixer,"Mixer","Adjust the volume and filters for each sound group.");
    DrawFeature(AudioMix,"Toggle live mix changes. Audio HDR and game states require a restart.");
    DrawPresets();
    if (!mix.enabled) rats::ui::StatusText("Live mix disabled.");
    auto& m=mix.settings;
    const auto& base=presets[sound_controls::selected].settings;
    const float em=ImGui::GetFontSize();
    bool changed=false;
    const auto rows = [&](auto draw) {
        const bool wide=ImGui::GetContentRegionAvail().x>em*23.f;
        if (!ImGui::BeginTable("##mix_rows",wide ? 2 : 1,ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoSavedSettings)) return;
        if (wide) ImGui::TableSetupColumn("Setting",ImGuiTableColumnFlags_WidthStretch,.7f);
        ImGui::TableSetupColumn("Value",ImGuiTableColumnFlags_WidthStretch,1.f);
        draw([&](const char* label, auto& value, auto original, float lo, float hi, const char* format,
                 const char* hint=nullptr, bool known=true) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::AlignTextToFramePadding();
            const rats::ui::skin::Label caption(label,false,em);
            if (caption.Fits(ImGui::GetContentRegionAvail().x))
                rats::ui::skin::RowLabel(label,caption,!wide);
            else ImGui::TextWrapped("%s",label);
            if (hint && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled))
                ImGui::SetTooltip("%s%s",hint,known ? "" : "\nWaiting for this group to load.");
            if (wide) ImGui::TableSetColumnIndex(1);
            ImGui::PushID(label);
            ImGui::SetNextItemWidth((std::max)(1.f,ImGui::GetContentRegionAvail().x-ImGui::GetFrameHeight()-ImGui::GetStyle().ItemSpacing.x));
            if constexpr (std::is_same_v<decltype(value),int&>)
                rats::ui::skin::SliderInt("##value",&value,static_cast<int>(lo),static_cast<int>(hi),format,ImGuiSliderFlags_AlwaysClamp);
            else rats::ui::skin::SliderFloat("##value",&value,lo,hi,format,ImGuiSliderFlags_AlwaysClamp);
            changed |= ImGui::IsItemDeactivatedAfterEdit();
            ImGui::SameLine();
            const bool reset=DrawResetCircle("Reset to preset");
            if (reset) { value = original; changed = true; }
            ImGui::PopID();
            return reset;
        });
        ImGui::EndTable();
    };
    const auto section = [](Panel target, const char* title) {
        if (!theme_ui::Showing(target)) return false;
        if (!rats::ui::skin::current) return rats::ui::skin::CollapsingHeader(title);
        if (theme_ui::visible == Panel::All) rats::ui::skin::SeparatorText(title);
        return true;
    };
    if (section(Panel::Routing,routing)) {
        ImGui::PushID("Channels");
        const auto now=GetTickCount64();
        channels.visible_until=now+350;
        const auto mask=channels.mask;
        if (!mask && !channels.error) rats::ui::StatusText("Waiting for the Wwise output.");
        if (mask) {
            const int heights=std::popcount(mask>>11);
            const int bass=(mask&8)!=0;
            const int floor=std::popcount(mask)-heights-bass;
            const bool center=(mask&7)==7;
            const char* peaks = channels.meter==sound::Channels::Meter::none ? "Peak levels unavailable" :
                !channels.received ? "Waiting for peak levels" :
                channels.meter==sound::Channels::Meter::bus ? "Master bus peaks (dBFS)" : "Output peaks (dBFS)";
            char layout[32];
            if (heights) std::snprintf(layout,sizeof(layout),"%d.%d.%d",floor,bass,heights);
            else std::snprintf(layout,sizeof(layout),"%d.%d",floor,bass);
            if (rats::ui::skin::current) theme_ui::Facts({{"Wwise channels",layout},{"Meters",peaks}});
            else {
                ImGui::Text("Wwise %s",layout);
                ImGui::SameLine();
                rats::ui::StatusText(peaks);
            }
            if (!center) rats::ui::StatusText("This output has no separate front center.");
            auto& target=m.channels;
            const auto& original=base.channels;
            static float levels[std::size(sound::speakers)]{};
            static uint64_t previous_time=0;
            static unsigned previous_mask=0;
            const float decay=previous_mask==mask && now-previous_time<350 ? (now-previous_time)*.03f : 100.f;
            previous_time=now;
            previous_mask=mask;
            rows([&](auto slider) {
                ImGui::BeginDisabled(!center || !mix.enabled);
                slider("Dialogue center",target.dialogue,original.dialogue,0,100,"%d%%",
                    "Move front left and right 2D voices to the center. 0% keeps the game's mix. Positional voices stay directional.");
                slider("Cinematic voice center",target.movie,original.movie,0,100,"%d%%",
                    "Move front left and right movie voices to the center. Music and effects stay separate.");
                ImGui::EndDisabled();
                unsigned column=0;
                for (size_t i=0;i<std::size(sound::speakers);++i) {
                    const auto& speaker=sound::speakers[i];
                    if (!(mask&speaker.bit)) continue;
                    ImGui::BeginDisabled(!mix.enabled);
                    slider(speaker.label,target.volume[i],original.volume[i],0,100,"%d%%",
                        "100% keeps the game level. 0% mutes this speaker in the game mix.");
                    ImGui::EndDisabled();
                    const float peak=channels.peaks[column++].exchange(0.f,std::memory_order_relaxed);
                    const float db=peak>0.f ? 20.f*std::log10(peak) : -60.f;
                    levels[i]=(std::max)(std::clamp(db,-60.f,12.f),levels[i]-decay);
                    const float width=ImGui::GetContentRegionAvail().x-ImGui::GetFrameHeight()-ImGui::GetStyle().ItemSpacing.x;
                    ImGui::PushStyleColor(ImGuiCol_PlotHistogram,ImGui::GetStyleColorVec4(
                        levels[i]>=0 ? ImGuiCol_PlotHistogramHovered : ImGuiCol_PlotHistogram));
                    ImGui::ProgressBar((levels[i]+60.f)/60.f,ImVec2((std::max)(1.f,width),em*.22f),"");
                    ImGui::PopStyleColor();
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s  %.1f dBFS",speaker.label,levels[i]);
                }
            });
            if (changed) { SaveCurrent(); changed=false; }
        }
        if (channels.error) rats::ui::StatusText(channels.error);
        ImGui::PopID();
    }
    const auto& tree=browser.mixer;
    if (theme_ui::Showing(Panel::Mixer)) {
        if (!browser.group) {
            rats::ui::StatusText(catalog.buses.empty() ? "Waiting for Wwise audio groups" : "Reading Wwise group names...");
        } else {
            if (tree.flat) rats::ui::StatusText("Only loaded outputs are available. The routing bank has not been captured.");
            const bool split=ImGui::GetContentRegionAvail().x>=em*45.f;
            const auto editor=[&] {
                const auto& group=tree.entries.at(browser.group);
                ImGui::TextWrapped("%s",group.title.c_str());
                ImGui::SetItemTooltip("%s [%u]%s",group.name.c_str(),browser.group,group.NamingNote());
                browser.DrawTarget();
                changed |= DrawRoute(browser,base,rows);
            };
            if (split && ImGui::BeginTable("##mixer",2,ImGuiTableFlags_SizingStretchProp|ImGuiTableFlags_NoSavedSettings)) {
                ImGui::TableSetupColumn("Groups",ImGuiTableColumnFlags_WidthStretch,.95f);
                ImGui::TableSetupColumn("Controls",ImGuiTableColumnFlags_WidthStretch,1.f);
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                const bool found=browser.DrawGroups(query,ImGui::GetTextLineHeightWithSpacing()*17);
                ImGui::TableSetColumnIndex(1);
                if (found) editor();
                ImGui::EndTable();
            } else if (!split) {
                if (browser.DrawGroups(query,ImGui::GetTextLineHeightWithSpacing()*9)) editor();
            }
        }
    }
    if (section(Panel::Global,global)) {
        changed |= rats::ui::skin::SettingCheckbox("Keep game-driven EQ and compression",&m.keep_curves);
        ImGui::SetItemTooltip("Wwise can still adjust EQ gain and compressor thresholds during playback.");
        rats::ui::skin::SeparatorText("Audio HDR");
        ImGui::BeginDisabled(!mix.enabled);
        changed |= rats::ui::skin::SettingCheckbox("Disable HDR mixing",&m.init.bypass);
        ImGui::BeginDisabled(m.init.bypass);
        changed |= rats::ui::skin::SettingCheckbox("Override threshold",&m.init.threshold_override);
        rows([&](auto slider) {
            ImGui::BeginDisabled(!m.init.threshold_override);
            slider("Threshold",m.init.threshold,base.init.threshold,-48,48,"%.1f dB");
            ImGui::EndDisabled();
            slider("Ratio",m.init.ratio,base.init.ratio,1,100,"%.1f:1");
            slider("Release",m.init.release,base.init.release,10,5000,"%.0f ms");
        });
        ImGui::EndDisabled();
        rats::ui::skin::SeparatorText("Low health and focus");
        rows([&](auto slider) {
            slider("Low HP low-pass",m.init.health_low,base.init.health_low,0,100,"%d");
            slider("Low HP high-pass",m.init.health_high,base.init.health_high,0,100,"%d");
            slider("Focus low-pass",m.init.focus_low,base.init.focus_low,0,100,"%d");
            slider("Focus gain",m.init.focus_gain,base.init.focus_gain,-24,0,"%+.1f dB");
        });
        ImGui::EndDisabled();
        if (!rats::ui::skin::current || theme_ui::visible != Panel::Global)
            rats::ui::StatusText("Audio HDR and game state changes take effect after restart.");
    }
    if (changed) QueueMix();
    if (*sound_controls::status) rats::ui::StatusText(sound_controls::status);
    if (const auto* startup=startup_mix::Status(); *startup) rats::ui::StatusText(startup);
    ImGui::PopID();
    return true;
}
