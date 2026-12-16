// SPDX-License-Identifier: MIT
#pragma once
#include "discovery.hpp"
#include <memory>
#include <cctype>

namespace silverpalace::sound {
struct RouteIndex {
    struct Row {
        std::string label, terms;
        Id parent=0, owner=0, output=0;
        size_t variant=0;
    };
    std::unordered_map<Id,Row> rows;
    std::unordered_map<Id,std::set<Id>> members, grouped;
    std::unordered_map<Id,std::set<Id>> waiting;
    size_t revision=0;

    std::shared_ptr<const Names> names=std::make_shared<Names>();
    const char* Name(Id id) const {
        const auto it=names->find(id);
        return it==names->end() ? "" : it->second.c_str();
    }
    std::string Label(Id id) const {
        const auto* name=Name(id);
        return *name ? std::string(name)+" ["+std::to_string(id)+"]" : std::to_string(id);
    }
    static std::string Words(std::string_view text) {
        std::string value;
        for (unsigned char ch:text) {
            if (std::isalnum(ch)) value+=static_cast<char>(std::tolower(ch));
            else if (!value.empty() && value.back()!=' ') value+=' ';
        }
        if (!value.empty() && value.back()==' ') value.pop_back();
        return value;
    }
    std::string Context(std::string_view event) const {
        constexpr std::string_view play="AKE_Play_";
        if (event.starts_with(play)) event.remove_prefix(play.size());
        // Strip a category only when it names a known routing bus.
        const auto sep=event.find('_');
        if (sep!=event.npos && sep+1<event.size() && names->contains(ShortId(event.substr(0,sep))))
            event.remove_prefix(sep+1);
        return Readable(event);
    }
    std::string_view EventName(const std::set<Id>& events) const {
        // Only use entire tokens shared by all known Play targets of a group.
        std::string_view prefix;
        for (auto event:events) {
            std::string_view name=Name(event);
            if (name.empty()) return {};
            if (prefix.empty()) { prefix=name; continue; }
            while (!name.starts_with(prefix) || (name.size()>prefix.size() && name[prefix.size()]!='_')) {
                const auto end=prefix.rfind('_');
                if (end==std::string_view::npos) return {};
                prefix=prefix.substr(0,end);
            }
        }
        return prefix;
    }
    void Index(Catalog& catalog) {
        rows[0].label="All sounds";
        auto dirty=std::move(catalog.changed);
        catalog.changed.clear();
        if (!revision) {
            rows.reserve(catalog.nodes.size()+1);
            for (const auto& [id,n]:catalog.nodes) dirty.insert(id);
        }
        // A bank can supply the playback target before the parent or its Play action.
        for (auto id:dirty) {
            const auto parent=catalog.nodes.at(id).parent;
            if (parent) members[parent].insert(id);
        }
        std::vector<Id> refresh(dirty.begin(),dirty.end());
        for (size_t i=0;i<refresh.size();++i) {
            const auto id=refresh[i];
            if (auto it=members.find(id);it!=members.end())
                for (auto child:it->second) if (dirty.insert(child).second) refresh.push_back(child);
            const auto& n=catalog.nodes.at(id);
            if (n.events.empty()) continue;
            Id parent=n.parent;
            for (int depth=0;parent && depth<128;++depth) {
                const auto it=catalog.nodes.find(parent);
                if (it==catalog.nodes.end() || it->second.Bus()) break;
                if (it->second.type==7) {
                    auto& events=grouped[parent];
                    const auto old=events.size();
                    events.insert(n.events.begin(),n.events.end());
                    if (events.size()!=old) dirty.insert(parent);
                }
                parent=it->second.parent;
            }
        }
        for (auto it=waiting.begin();it!=waiting.end();) {
            if (catalog.nodes.contains(it->first) || catalog.effects.contains(it->first)) {
                dirty.insert(it->second.begin(),it->second.end());
                it=waiting.erase(it);
            } else ++it;
        }
        for (auto id:dirty) {
            const auto& n=catalog.nodes.at(id);
            auto& row=rows[id];
            const auto parent=catalog.Parent(id);
            if (parent && !catalog.nodes.contains(parent)) waiting[parent].insert(id);
            row.parent=catalog.nodes.contains(parent) ? parent : 0;
            // Follow the authoring parent for triggers and the output bus for routing.
            row.owner=0;
            Id at=id;
            for (int depth=0;at && depth<128;++depth) {
                const auto it=catalog.nodes.find(at);
                if (it==catalog.nodes.end() || it->second.Bus()) break;
                if (!it->second.events.empty()) { row.owner=at; break; }
                at=it->second.parent;
            }
            const auto& events=row.owner ? catalog.nodes.at(row.owner).events :
                grouped.contains(id) ? grouped.at(id) : n.events;
            row.output=catalog.Output(id);
            const std::string_view output=Name(row.output);
            auto event=EventName(events);
            if (event.starts_with("AKE_Play_")) event.remove_prefix(9);
            // Preserve the trigger context even when a play event spans different buses.
            const bool detail=!n.Bus() && !output.empty() && event.size()>output.size()
                && event[output.size()]=='_' && ShortId(event.substr(0,output.size()))==row.output;
            row.label=Readable(detail ? event : output);
            if (!n.Bus() && !detail && !event.empty() && event!="AKE_Play" && ShortId(event)!=row.output) {
                const auto context=Context(event);
                if (!context.empty() && row.label.find(context)==std::string::npos)
                    row.label=row.label.empty() ? context : context+" / "+row.label;
            }
            if (row.label.empty()) row.label=n.Type();
            else if (!n.Bus()) row.label+=" / "+std::string(n.Type());
            row.terms=row.label+" "+std::to_string(id)+" "+n.Type()+" "+std::string(output);
            if (detail) row.terms+=" "+Readable(output);
            for (auto e:events) row.terms+=" "+Label(e)+" "+Readable(Name(e));
            for (auto media:n.sources) row.terms+=" "+std::to_string(media);
            for (const auto& [field,inputs]:n.inputs) for (auto input:inputs) row.terms+=" "+Label(input);
            for (auto [slot,fx]:n.slots) {
                if (!catalog.effects.contains(fx)) { waiting[fx].insert(id); continue; }
                const auto& def=catalog.effects.at(fx);
                row.terms+=" "+std::string(EffectName(def.kind))+" "+std::to_string(fx);
                if (def.kind==Kind::eq) row.terms+=" equalizer";
                for (auto& [field,inputs]:def.inputs) for (auto input:inputs) row.terms+=" "+Label(input);
                if (def.output) row.terms+=" "+Label(def.output);
            }
            row.terms=Words(row.terms);
        }
        for (const auto& [event,children]:catalog.links) {
            std::vector<Id> todo(children.begin(),children.end());
            std::set<Id> visited;
            const auto term=" "+Words(Label(event));
            while (!todo.empty()) {
                const auto id=todo.back();
                todo.pop_back();
                if (!visited.insert(id).second) continue;
                if (auto t=catalog.targets.find(id);t!=catalog.targets.end())
                    for (auto target:t->second) {
                        auto& terms=rows.at(target).terms;
                        if (terms.find(term)==std::string::npos) terms+=term;
                    }
                if (auto l=catalog.links.find(id);l!=catalog.links.end())
                    todo.insert(todo.end(),l->second.begin(),l->second.end());
            }
        }
        // A flat sound picker can show objects from different authoring parents.
        // Catalog order is by object ID, independent of bank arrival order.
        std::unordered_map<std::string_view,Id> first;
        for (const auto& [id,n]:catalog.nodes) {
            auto& row=rows.at(id);
            row.variant=0;
            if (n.Bus() || !n.type) continue;
            const auto [it,unique]=first.emplace(row.label,id);
            if (!unique) {
                auto& previous=rows.at(it->second);
                if (!previous.variant) previous.variant=1;
                row.variant=previous.variant+1;
                it->second=id;
            }
        }
        revision=catalog.revision;
    }
    bool Within(Id id, Id branch) const {
        if (!branch) return true;
        for (int depth=0;id && depth<128;++depth) {
            if (id==branch) return true;
            id=rows.at(id).parent;
        }
        return false;
    }
    std::vector<Id> Elements(Id branch,std::string_view text,const Catalog& catalog,const Overrides& edits) const {
        std::vector<Id> result;
        for (const auto& [id,row]:rows) {
            if (!id || !row.output || (row.output!=branch && (!rows.contains(row.output) || !Within(row.output,branch)))) continue;
            const auto& node=catalog.nodes.at(id);
            if (!node.type || node.Bus()) continue;
            if (!row.owner && !grouped.contains(id) && node.slots.empty() && node.initial==Levels{} &&
                !edits.levels.contains(id) && node.sources.empty()) continue;
            auto remaining=text;
            while (!remaining.empty()) {
                const auto word=remaining.substr(0,remaining.find(' '));
                if (row.terms.find(word)==row.terms.npos) break;
                remaining.remove_prefix((std::min)(remaining.size(),word.size()+1));
            }
            if (remaining.empty()) result.push_back(id);
        }
        std::sort(result.begin(),result.end(),[&](Id a,Id b) {
            const auto& x=rows.at(a);
            const auto& y=rows.at(b);
            return x.label==y.label ? a<b : x.label<y.label;
        });
        return result;
    }
};

// The list shows parent buses. Direct leaf buses are selectable on their
// parent. No UI grouping ever changes the bank's actual parent graph.
struct MixerIndex {
    struct Entry {
        std::string name, terms;
        std::vector<Id> groups, leaves;
        Id parent=0;
    };
    std::map<Id,Entry> entries;
    std::vector<Id> sections, outputs, order;
    size_t revision=0, named=0;
    bool flat=false;

    void Rebuild(const Catalog& c,const Names& names) {
        *this={};
        revision=c.bus_revision;
        flat=std::none_of(c.buses.begin(),c.buses.end(),[](auto p){return p.second!=0;});
        std::map<Id,std::vector<Id>> children;
        for (auto [id,parent]:c.buses) {
            if (!id || !c.IsBus(id)) continue;
            const auto it=names.find(id);
            if (it==names.end() || ShortId(it->second)!=id) continue;
            auto& e=entries[id];
            e.name=it->second;
            e.terms=RouteIndex::Words(e.name+" "+Readable(e.name)+" "+std::to_string(id));
            ++named;
        }
        // While Init is absent, browse confirmed outputs without pretending
        // their spelling proves a routing relationship.
        for (auto& [id,e]:entries) {
            Id p=c.buses.at(id);
            for (int depth=0;p && p!=id && depth<128;++depth) {
                if (entries.contains(p)) { e.parent=p; break; }
                auto ancestor=c.buses.find(p);
                p=ancestor==c.buses.end() ? 0 : ancestor->second;
            }
            children[e.parent].push_back(id);
        }
        for (auto& [parent,list]:children) {
            std::sort(list.begin(),list.end(),[&](Id a,Id b){return entries.at(a).name<entries.at(b).name;});
            if (!parent) continue;
            auto& e=entries.at(parent);
            for (auto child:list)
                (children.contains(child) ? e.groups : e.leaves).push_back(child);
        }
        const auto append=[&](auto&& self,Id id,unsigned depth)->void {
            if (depth>=128) return;
            order.push_back(id);
            for (auto child:entries.at(id).groups) self(self,child,depth+1);
        };
        // Preserve the project's root mix order and put technical outputs
        // outside the content list. No game-specific group IDs are required.
        for (auto root:children[0]) {
            const auto& master=entries.at(root);
            if (flat) { order.push_back(root); continue; }
            if (master.name!="Master Audio Bus") {
                if (c.buses.at(root)) append(append,root,0);
                else outputs.push_back(root);
                continue;
            }
            outputs.push_back(root);
            for (auto id:master.groups) {
                const auto& mix=entries.at(id);
                if (mix.name=="Auxiliary" || mix.groups.empty()) outputs.push_back(id);
                else sections.push_back(id);
            }
        }
        std::sort(sections.begin(),sections.end());
        for (auto id:sections)
            for (auto child:entries.at(id).groups) append(append,child,0);
        if (sections.empty() && order.empty()) order=outputs;
    }
    bool Matches(Id id,std::string_view text) const {
        const auto& terms=entries.at(id).terms;
        while (!text.empty()) {
            const auto part=text.substr(0,text.find(' '));
            if (terms.find(part)==terms.npos) return false;
            text.remove_prefix((std::min)(text.size(),part.size()+1));
        }
        return true;
    }
};
}
