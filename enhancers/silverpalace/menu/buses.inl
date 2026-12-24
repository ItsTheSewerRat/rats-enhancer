// SPDX-License-Identifier: MIT
namespace sound_controls {
#include "../sound/labels.inl"

struct Browser : sound::RouteIndex {
    using Id=sound::Id;
    Browser() { names=sound::Bundle::Labels(); }
    std::vector<Id> matches;
    std::map<Id,std::string> match_context;
    Id selected=0,group=0,active=0,filtered_group=0;
    sound::Key focus{};
    size_t filtered_revision=0,fx_revision=0;
    std::map<Id,std::vector<sound::Key>> stages;
    struct Stage { sound::Key key; std::string title; };
    std::map<int,std::vector<Stage>> stage_titles;
    std::string filtered_query;
    char sound_filter[128]{}, group_filter[112]{};

    sound::MixerIndex mixer;
    sound::Category category=sound::Category::all, last_category=sound::Category::all;
    std::string last_query;
    std::vector<Id> results;
    bool refresh_list=true;
    std::shared_ptr<NameJob> job;
    ULONGLONG next_scan=0, retry_metadata=0;
    size_t requested=0, events_seen=0, audio_signature=0;
    unsigned retries=0;
    size_t checked_revision=0, generation=0;
    bool missing=false;
    void RefreshRoutes() {
        if (revision==catalog.revision) return;
        Index(catalog);
        filtered_group=0;
        stage_titles.clear();
    }
    bool RefreshGroups() {
        const auto now=GetTickCount64();
        bool updated=false;
        if (generation!=catalog.routing_generation) {
            generation=catalog.routing_generation;
            rows.clear(); members.clear(); grouped.clear(); waiting.clear();
            revision=0;
            job.reset();
            requested=0;
            next_scan=0;
            Select(group);
        }
        if (job && job->done.load(std::memory_order_acquire)) {
            if (job->result && ((job->scanned && job->events) || job->result->size()>names->size())) {
                names=job->result;
                audio_signature=job->audio_signature;
                revision=0;
                updated=true;
            }
            if (!job->events || !job->scanned) {
                ++retries;
                requested=0;
                next_scan=now+(retries<4 ? 4000 : 30000);
            } else {
                if (!job->same_tree) retries=0;
                // Coalesce bursts of new outputs. Recheck a partial name pool
                // less often when no additional outputs have arrived.
                next_scan=now+4000;
                retry_metadata=now+30000;
            }
            job.reset();
        }
        if (updated || mixer.revision!=catalog.bus_revision) {
            mixer.Rebuild(catalog,*names);
            stage_titles.clear();
            refresh_list=true;
            if (!mixer.entries.contains(group)) {
                Select(0);
                for (const auto& section:mixer.roots) if (!section.empty()) { Select(section.front()); break; }
            } else if (group!=selected && !mixer.entries.contains(selected) && !catalog.nodes.contains(selected)) {
                Select(group);
            }
            if (mixer.roots[static_cast<size_t>(category)].empty() &&
                !(category==sound::Category::combat && !mixer.combatExtras.empty())) category=sound::Category::all;
            filtered_group=0;
            updated=true;
        }
        if (job || !startup_mix::observers || catalog.buses.empty()) return updated;
        if (updated || checked_revision!=catalog.revision) {
            checked_revision=catalog.revision;
            missing=mixer.named!=catalog.buses.size() ||
                std::any_of(catalog.targets.begin(),catalog.targets.end(),[&](const auto& target) {
                    return !target.second.empty() && !names->contains(target.first);
                });
        }
        if (!missing) return updated;
        const bool same_tree=requested==catalog.bus_revision;
        if (now<next_scan || (same_tree && now<retry_metadata)) return updated;
        if (same_tree && catalog.targets.size()==events_seen && retries>=3) return updated;
        if (same_tree) ++retries;
        auto work=std::make_shared<NameJob>();
        work->buses=catalog.buses;
        work->previous=names;
        work->same_tree=same_tree;
        work->previous_signature=audio_signature;
        work->session=CreateWidgetSession(true,reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)));
        // A registered bank observer already retains the module for callbacks.
        auto context=std::make_unique<std::shared_ptr<NameJob>>(work);
        if (TrySubmitThreadpoolCallback(NameJob::Work,context.get(),nullptr)) {
            context.release();
            job=std::move(work);
            requested=catalog.bus_revision;
            events_seen=catalog.targets.size();
        } else requested=0;
        next_scan=now+3000;
        return updated;
    }
    std::string Title(Id id) const {
        if (auto it=mixer.entries.find(id);it!=mixer.entries.end()) return it->second.title;
        const auto it=rows.find(id);
        if (it==rows.end()) return catalog.nodes.at(id).Type();
        const auto& item=it->second;
        if (!item.variant) return item.label;
        return item.label+" "+std::to_string(item.variant);
    }

    // Only build the per-event index when the user asks for individual sounds.
    void Select(Id id) {
        group=selected=id;
        focus={};
        sound_filter[0]=0;
        filtered_group=0;
        matches.clear();
    }
    void Stages() {
        if (active==selected && fx_revision==catalog.revision) return;
        active=selected;
        fx_revision=catalog.revision;
        stages.clear();
        stage_titles.clear();
        for (auto owner:catalog.processors) {
            bool member=false;
            catalog.Ancestors(owner,[&](Id id){member=id==selected; return !member;});
            if (!member) continue;
            for (auto [slot,effect]:catalog.nodes.at(owner).slots)
                if (catalog.effects.contains(effect)) stages[effect].push_back({owner,slot,effect});
        }
    }

#include "filters.inl"

    void Pick(Id id) {
        Select(mixer.Leaf(id) ? mixer.entries.at(id).parent : id);
        selected=id;
    }

    bool DrawGroups(const std::string& search,float height) {
        using sound::Category;
        using sound::categories;
        const auto& entries=mixer.entries;
        const bool wide=ImGui::GetContentRegionAvail().x>ImGui::GetFontSize()*28;
        ImGui::SetNextItemWidth(wide ? ImGui::GetFontSize()*14 : -FLT_MIN);
        if (rats::ui::skin::BeginCombo("##category",categories[static_cast<size_t>(category)],ImGuiComboFlags_HeightLarge)) {
            for (size_t i=0;i<categories.size();++i) {
                const auto option=static_cast<Category>(i);
                if (i && mixer.roots[i].empty() && !(option==Category::combat && !mixer.combatExtras.empty())) continue;
                if (ImGui::Selectable(categories[i],category==option)) category=option;
            }
            ImGui::EndCombo();
        }
        if (wide) ImGui::SameLine();
        ImGui::SetNextItemWidth(-FLT_MIN);
        rats::ui::skin::SearchField("##find_group","Find audio...",group_filter,sizeof(group_filter));
        auto query=Words(group_filter);
        if (!search.empty()) query=query.empty() ? search : search+" "+query;
        const auto& roots=mixer.roots[static_cast<size_t>(category)];
        if (refresh_list || last_query!=query || last_category!=category) {
            results.clear();
            if (!query.empty()) {
                results=mixer.Find(category,query);
                if (!results.empty() && std::find(results.begin(),results.end(),group)==results.end() &&
                    std::find(results.begin(),results.end(),selected)==results.end()) Pick(results.front());
            } else if (!entries.at(entries.contains(selected) ? selected : group).Includes(category)) {
                if (!roots.empty()) Pick(roots.front());
                else if (category==Category::combat && !mixer.combatExtras.empty()) Pick(mixer.combatExtras.front());
            }
            refresh_list=false;
            last_category=category;
            last_query=query;
        }
        ImGui::PushStyleColor(ImGuiCol_FrameBg,ImGui::GetStyleColorVec4(ImGuiCol_ChildBg));
        const bool visible=ImGui::BeginListBox("##group_tree",{-FLT_MIN,height});
        ImGui::PopStyleColor();
        const bool found=query.empty() || !results.empty();
        if (!visible) return found;
        ImGui::PushStyleVar(ImGuiStyleVar_IndentSpacing,ImGui::GetFontSize());
        const auto draw=[&](auto&& self,Id id,bool recurse)->void {
            const auto& entry=entries.at(id);
            const auto same=[&](Id child){return entries.at(child).category==entry.category;};
            const bool expandable=recurse && std::any_of(entry.groups.begin(),entry.groups.end(),same);
            ImGui::PushID(static_cast<int>(id));
            const auto flags=ImGuiTreeNodeFlags_SpanAvailWidth|ImGuiTreeNodeFlags_OpenOnArrow|
                (expandable ? 0 : ImGuiTreeNodeFlags_Leaf|ImGuiTreeNodeFlags_NoTreePushOnOpen)|
                ((group==id || selected==id) ? ImGuiTreeNodeFlags_Selected : 0);
            if (expandable && category!=Category::all && entry.groups.size()==1 && entry.leaves.empty())
                ImGui::SetNextItemOpen(true,ImGuiCond_Once);
            const bool open=ImGui::TreeNodeEx("##group",flags,"%s",entry.title.c_str());
            if ((ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) ||
                (ImGui::IsItemFocused() && ImGui::IsKeyPressed(ImGuiKey_Enter))) Pick(id);
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
                ImGui::SetTooltip("%s\n%s [%u]%s",entry.title.c_str(),entry.name.c_str(),id,entry.NamingNote());
            if (expandable && open) {
                for (auto child:entry.groups) if (same(child)) self(self,child,true);
                ImGui::TreePop();
            }
            ImGui::PopID();
        };
        if (!query.empty()) {
            ImGuiListClipper clip;
            clip.Begin(static_cast<int>(results.size()));
            while (clip.Step()) for (int i=clip.DisplayStart;i<clip.DisplayEnd;++i) draw(draw,results[i],false);
            if (results.empty()) rats::ui::StatusText("No matching groups or elements");
        } else if (category==Category::all) {
            for (size_t i=1;i<categories.size();++i) {
                if (mixer.roots[i].empty()) continue;
                ImGui::SetNextItemOpen(entries.at(group).category==static_cast<Category>(i),ImGuiCond_Once);
                if (!rats::ui::skin::CollapsingHeader(categories[i])) continue;
                for (auto id:mixer.roots[i]) draw(draw,id,true);
                if (i==static_cast<size_t>(Category::combat) && !mixer.combatExtras.empty() &&
                    ImGui::TreeNode("Related combat audio")) {
                    for (auto id:mixer.combatExtras) draw(draw,id,true);
                    ImGui::TreePop();
                }
            }
        } else {
            for (auto id:roots) draw(draw,id,true);
            if (category==Category::combat && !mixer.combatExtras.empty()) {
                rats::ui::skin::SeparatorText("Related combat audio");
                for (auto id:mixer.combatExtras) draw(draw,id,true);
            }
        }
        ImGui::PopStyleVar();
        ImGui::EndListBox();
        return found;
    }
    void DrawTarget() {
        const auto& current=mixer.entries.at(group);
        const auto choice=[&](Id id) {
            auto result=Title(id);
            if (mixer.entries.contains(id) && result.starts_with(current.title+" / "))
                result.erase(0,current.title.size()+3);
            return result;
        };
        const auto title=selected==group ? std::string(mixer.flat ? "Output" : "Whole group") : choice(selected);
        ImGui::SetNextItemWidth(-FLT_MIN);
        const float width=(std::min)(ImGui::GetIO().DisplaySize.x*.9f,ImGui::GetFontSize()*36);
        ImGui::SetNextWindowSizeConstraints({width,0},{FLT_MAX,ImGui::GetTextLineHeightWithSpacing()*18});
        if (!rats::ui::skin::BeginCombo("##sound_target",title.c_str(),ImGuiComboFlags_HeightLarge)) {
            ImGui::SetItemTooltip("%s\nChoose a group element or an individual sound.",title.c_str());
            return;
        }
        if (ImGui::Selectable(mixer.flat ? "Output" : "Whole group",selected==group)) Select(group);
        ImGui::SetNextItemWidth(-FLT_MIN);
        bool filter=rats::ui::skin::SearchField("##find_sound","Filter elements and sounds...",sound_filter,sizeof(sound_filter));
        const auto query=Words(sound_filter);
        auto choose=[&](Id id) {
            ImGui::PushID(static_cast<int>(id));
            auto label=choice(id);
            if (auto match=match_context.find(id);match!=match_context.end())
                label=match->second+" / "+label;
            if (ImGui::Selectable(label.c_str(),id==selected)) { selected=id; focus={}; }
            if (ImGui::BeginItemTooltip()) {
                ImGui::Text("%s [%u]",label.c_str(),id);
                if (auto it=mixer.entries.find(id);it!=mixer.entries.end())
                    ImGui::TextDisabled("%s%s",Name(id),it->second.NamingNote());
                else if (const auto row=rows.find(id); row!=rows.end() && row->second.output) {
                    ImGui::TextDisabled("Output  %s",Label(row->second.output).c_str());
                    if (row->second.owner)
                        for (auto event:catalog.nodes.at(row->second.owner).events)
                            ImGui::TextDisabled("Event  %s",Label(event).c_str());
                }
                ImGui::EndTooltip();
            }
            ImGui::PopID();
        };
        bool first=true;
        for (auto id:current.leaves) {
            if (!mixer.Matches(id,query)) continue;
            if (first) rats::ui::skin::SeparatorText("Elements");
            first=false;
            choose(id);
        }
        RefreshRoutes();
        if (filter || filtered_group!=group || filtered_revision!=revision || filtered_query!=query) {
            filtered_group=group;
            filtered_revision=revision;
            filtered_query=query;
            matches=Elements(group,query,catalog,mix.settings.routes);
            match_context.clear();
            // Shared containers match many triggers. Identify the matching one
            // in search results without renaming the entire container.
            if (!query.empty()) for (auto id:matches) {
                const auto& row=rows.at(id);
                const auto owner=row.owner ? row.owner : id;
                const auto& events=row.owner ? catalog.nodes.at(owner).events :
                    grouped.contains(id) ? grouped.at(id) : catalog.nodes.at(id).events;
                if (events.size()<2) continue;
                for (auto event:events) {
                    const auto context=Context(Name(event));
                    if (context.empty() || Words(context).find(query)==std::string::npos) continue;
                    if (row.label.find(context)==std::string::npos)
                        match_context.emplace(id,"Includes "+context);
                    break;
                }
            }
        }
        if (!matches.empty()) {
            rats::ui::skin::SeparatorText("Sounds");
            ImGuiListClipper clip;
            clip.Begin(static_cast<int>(matches.size()));
            while (clip.Step()) for (int i=clip.DisplayStart;i<clip.DisplayEnd;++i) choose(matches[i]);
        } else if (first) rats::ui::StatusText("No matching elements loaded");
        ImGui::EndCombo();
    }
};

bool DrawRoute(Browser& browser,const sound::Mix& base,auto rows) {
    using namespace sound;
    const auto selected=browser.selected;
    const auto entry=catalog.nodes.find(selected);
    const bool defined=entry!=catalog.nodes.end() && entry->second.type;
    const auto initial=defined ? entry->second.initial : inherited_levels;
    auto& edits=mix.settings.routes;
    const auto& preset=base.routes;
    bool changed=false;
    ImGui::PushID(static_cast<int>(selected));
    ImGui::BeginDisabled(!mix.enabled);
    auto values=edits.levels.contains(selected) ? edits.levels.at(selected) : inherited_levels;
    const auto reset=preset.levels.contains(selected) ? preset.levels.at(selected) : inherited_levels;
    const float volume=initial[0];
    if (volume==inherit && values[0]==inherit) ImGui::TextDisabled("Volume unavailable until the output loads.");
    else rows([&](auto slider) {
        float value=values[0]==inherit ? volume : values[0];
        if (slider("Volume",value,reset[0]==inherit ? volume : reset[0],-volume_range_db,volume_range_db,"%+.1f dB",
                   "Absolute Wwise volume. Ctrl-click for precise input. Large boosts can cause severe clipping."))
            values[0]=reset[0];
        else if (value!=(values[0]==inherit ? volume : values[0])) values[0]=value==volume ? inherit : value;
    });
    if (values==inherited_levels) edits.levels.erase(selected);
    else edits.levels[selected]=values;
    const Id owner=catalog.PositionOwner(selected);
    if (owner && Audio().set_rtpc && Audio().reset_rtpc) {
        auto& settings=mix.settings.centers;
        const auto current=settings.find(owner);
        const int before=current==settings.end() ? -1 : current->second;
        const auto original=base.centers.find(owner);
        const int preset_value=original==base.centers.end() ? -1 : original->second;
        const bool shared=owner!=selected;
        const auto inherited=CenterControls::Source(catalog,settings,owner);
        const auto display=before<0 && inherited ? std::to_string(settings.at(inherited))+"%% (group)" : std::string("Game");
        int percent=before;
        rows([&](auto slider) {
            slider(shared ? "Center % (shared)" : "Center %",percent,preset_value,-1,100,
                before<0 ? display.c_str() : "%d%%",
                "Wwise Center % for compatible sounds. Move fully left to inherit. You can save this on stereo, but hearing the change requires a center speaker.");
        });
        if (before!=percent) {
            if (percent<0) settings.erase(owner);
            else settings[owner]=percent;
        }
        if (shared && catalog.nodes.contains(owner)) ImGui::TextDisabled("Shares positioning with %s",browser.Title(owner).c_str());
        if (percent>=0 && !catalog.IsBus(owner) && !centers.owners.contains(owner))
            ImGui::TextDisabled("Waiting for a compatible sound bank. Already loaded sounds may need a restart.");
    }
    changed |= browser.DrawFilters();
    ImGui::EndDisabled();
    if (defined && mix.enabled && !entry->second.Bus() && values!=inherited_levels && !mix.pending &&
        (!mix.applied.contains(selected) || mix.applied.at(selected)!=values))
        rats::ui::StatusText("Waiting for Wwise to load this sound.");
    browser.Stages();
    enum Panel { dynamics, equalizer, gain, reverb, modulation, meters, count };
    constexpr const char* panels[]{"Dynamics","Equalizer","Gain","Reverb","Modulation","Meters"};
    const auto panel_for=[](Kind kind) {
        switch (kind) {
        case Kind::gain: return gain;
        case Kind::eq: return equalizer;
        case Kind::compressor: case Kind::expander: case Kind::limiter: return dynamics;
        case Kind::room: case Kind::matrix: return reverb;
        case Kind::meter: return meters;
        default: return modulation;
        }
    };
    bool available[count]{};
    for (const auto& [id,slots]:browser.stages) available[panel_for(catalog.effects.at(id).kind)]=true;
    const auto focus=browser.focus;
    const bool jump_to_slot=focus.owner==selected && browser.stages.contains(focus.effect);
    const int requested=jump_to_slot ? static_cast<int>(panel_for(catalog.effects.at(focus.effect).kind)) : -1;
    browser.focus={};
    for (int panel=0;panel<count;++panel) {
        if (!available[panel]) continue;
        if (requested==panel) ImGui::SetNextItemOpen(true);
        if (!rats::ui::skin::CollapsingHeader(panels[panel])) continue;
        ImGui::PushID(panel);
        // One entry per shared processor in this branch, plus its local physical slots.
        auto& stages=browser.stage_titles[panel];
        if (stages.empty()) for (const auto& [id,slots]:browser.stages) {
            const auto& fx=catalog.effects.at(id);
            if (panel_for(fx.kind)!=panel) continue;
            auto name=std::string(EffectName(fx.kind));
            if (fx.kind==Kind::eq) {
                bool first=true;
                for (const auto& band:fx.params.bands) if (band.enabled) {
                    name+=(first ? " / " : ", ")+std::to_string(std::lround(band.hz));
                    first=false;
                }
                if (!first) name+=" Hz";
            }
            for (auto k:slots) if (k.owner==selected)
                stages.push_back({k,name+" / Slot "+std::to_string(k.slot)});
            if (slots.size()>1 || slots.front().owner!=selected) {
                auto context=browser.Title(slots.front().owner);
                if (slots.size()>1) {
                    const auto first=catalog.Output(slots.front().owner);
                    auto common=std::string(browser.Name(first));
                    for (auto k:slots) {
                        const std::string_view next=browser.Name(catalog.Output(k.owner));
                        while (!common.empty() && (!next.starts_with(common) ||
                            (next.size()>common.size() && next[common.size()]!='_'))) {
                            const auto pos=common.rfind('_');
                            common.resize(pos==common.npos ? 0 : pos);
                        }
                    }
                    if (slots.size()==2 && slots.front().owner!=slots.back().owner)
                        context+=" + "+browser.Title(slots.back().owner);
                    else
                        context=(!common.empty() && common!=browser.Name(selected) ? BusTitle(common)+" / " : "")+
                            std::to_string(slots.size())+" linked";
                }
                stages.push_back({{selected,group_slot,id},name+" / "+context});
            }
        }
        if (!stages.empty()) {
            static std::map<std::pair<Id,int>,Key> selection;
            auto& key=selection[{selected,panel}];
            if (requested==panel) key=focus;
            auto it=std::find_if(stages.begin(),stages.end(),[&](const auto& x){return x.key==key;});
            if (it==stages.end()) { it=stages.begin(); key=it->key; }
            if (stages.size()==1) {
                ImGui::TextWrapped("%s",it->title.c_str());
                ImGui::SetItemTooltip("Wwise effect %u",it->key.effect);
            }
            else {
                ImGui::SetNextItemWidth(-FLT_MIN);
                if (rats::ui::skin::BeginCombo("##stage",it->title.c_str())) {
                    for (const auto& item:stages) {
                        const auto title=(edits.effects.contains(item.key) ? "* " : "")+item.title;
                        ImGui::PushID(static_cast<int>(item.key.effect));
                        ImGui::PushID(static_cast<int>(item.key.slot));
                        if (ImGui::Selectable(title.c_str(),item.key==key)) key=item.key;
                        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
                            ImGui::BeginTooltip();
                            ImGui::TextUnformatted(title.c_str());
                            if (item.key.slot==group_slot) {
                                const auto& linked=browser.stages.at(item.key.effect);
                                for (size_t j=0;j<linked.size() && j<8;++j)
                                    ImGui::TextDisabled("%s",browser.Title(linked[j].owner).c_str());
                                if (linked.size()>8) ImGui::TextDisabled("+ %zu more",linked.size()-8);
                            }
                            ImGui::EndTooltip();
                        }
                        ImGui::PopID();
                        ImGui::PopID();
                    }
                    ImGui::EndCombo();
                }
            }
            const auto& def=catalog.effects.at(key.effect);
            const auto fields=Fields(def.kind);
            Id jump=0;
            ImGui::PushID(static_cast<int>(key.effect));
            ImGui::PushID(static_cast<int>(key.slot));
            if (key.slot==group_slot && ImGui::TreeNode("Linked sounds")) {
                for (auto k:browser.stages.at(key.effect)) {
                    const auto title=browser.Title(k.owner)+" / Slot "+std::to_string(k.slot);
                    ImGui::PushID(static_cast<int>(k.owner));
                    if (ImGui::Selectable(title.c_str())) { jump=k.owner; browser.focus=k; }
                    ImGui::SetItemTooltip("%s",title.c_str());
                    ImGui::PopID();
                }
                ImGui::TreePop();
            }
            if (def.output && *browser.Name(def.output)) ImGui::TextWrapped("Meter output / %s",browser.Name(def.output));
            const bool named_input=std::any_of(def.inputs.begin(),def.inputs.end(),[&](const auto& item) {
                return std::any_of(item.second.begin(),item.second.end(),[&](Id input){return *browser.Name(input);});
            });
            if (named_input && ImGui::TreeNode("Game parameters")) {
                for (const auto& [field,inputs]:def.inputs) for (auto input:inputs) {
                    if (!*browser.Name(input)) continue;
                    const auto name=std::string(browser.Name(input));
                    if (!field) ImGui::TextWrapped("Threshold / %s",name.c_str());
                    else if (field==15) ImGui::TextWrapped("Output gain / %s",name.c_str());
                    else ImGui::TextWrapped("Band %u gain / %s",1+field/5,name.c_str());
                }
                ImGui::TreePop();
            }
            const auto* baseline=catalog.Resolve(preset,key);
            const auto& ref=baseline && baseline->kind==def.kind ? baseline->params : def.params;
            bool active=edits.effects.contains(key);
            const auto* inherited=catalog.Resolve(edits,key,false);
            const auto inherited_params=inherited && inherited->kind==def.kind ? inherited->params : def.params;
            if (key.slot==group_slot) {
                unsigned overridden=0;
                for (auto k:browser.stages.at(key.effect)) if (edits.effects.contains(k)) ++overridden;
                if (overridden) ImGui::TextWrapped("%u individual overrides take priority.",overridden);
            }
            if (inherited && !active) rats::ui::StatusText("Using the group setting.");
            ImGui::BeginDisabled(!mix.enabled);
            const bool bypass=def.kind==Kind::stretch;
            if (rats::ui::skin::Checkbox(bypass ? "Bypass time stretch" : key.slot==group_slot ? "Override linked sounds" : "Override this slot",&active)) {
                if (active) edits.effects[key]={def.kind,inherited ? inherited_params : ref};
                else edits.effects.erase(key);
                changed=true;
            }
            if (def.kind != Kind::stretch) {
                ImGui::BeginDisabled(!active);
                auto display=inherited_params;
                auto& p=active ? edits.effects.at(key).params : display;
                if (!fields.empty()) {
                    changed |= rats::ui::skin::Checkbox("Bypass effect",&p.bypass);
                    ImGui::BeginDisabled(p.bypass);
                    rows([&](auto slider) {
                        for (size_t j=0; j<fields.size(); ++j) {
                            const auto& field = fields[j];
                            // Only the authored RoomVerb profiles with early reflections enabled use this level.
                            if (def.kind == Kind::room && field.offset == 72 && !def.payload[8+80]) continue;
                            slider(field.label,p.controls[j],ref.controls[j],field.minimum,field.maximum,field.format);
                        }
                    });
                    ImGui::EndDisabled();
                } else if (def.kind == Kind::eq) {
                    constexpr const char* types[]{"Low-pass","High-pass","Band-pass","Reserved","Low shelf","High shelf","Peaking"};
                    for (int j=0;j<3;++j) {
                        ImGui::PushID(j);
                        auto& b = p.bands[j];
                        const auto& r = ref.bands[j];
                        changed |= rats::ui::skin::Checkbox(("Band "+std::to_string(j+1)).c_str(),&b.enabled);
                        ImGui::BeginDisabled(!b.enabled);
                        ImGui::SetNextItemWidth(-FLT_MIN);
                        if (rats::ui::skin::BeginCombo("##filter_type",types[b.type])) {
                            for (int t : {0,1,2,4,5,6}) if (ImGui::Selectable(types[t],t==b.type)) {
                                b.type=t; changed=true;
                            }
                            ImGui::EndCombo();
                        }
                        rows([&](auto slider) {
                            if (b.type>=4) slider("Gain",b.db,r.db,-12,12,"%+.1f dB");
                            slider("Frequency",b.hz,r.hz,20,20000,"%.0f Hz");
                            if (b.type==6 || b.type==2) slider("Q",b.q,r.q,.1f,10,"%.2f");
                        });
                        ImGui::EndDisabled();
                        ImGui::PopID();
                    }
                } else rows([&](auto slider) {
                    if (def.kind == Kind::gain) slider("Gain",p.gain,ref.gain,-24,12,"%+.1f dB");
                    else DynamicsRows(slider,p.limiter,ref.limiter,def.kind != Kind::limiter);
                });
                ImGui::EndDisabled();
            }
            ImGui::EndDisabled();
            ImGui::PopID();
            ImGui::PopID();
            if (jump && browser.focus.owner==jump) browser.selected=jump;
        }
        ImGui::PopID();
    }
    ImGui::PopID();
    return changed;
}
}
