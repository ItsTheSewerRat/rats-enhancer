// SPDX-License-Identifier: MIT
#pragma once
#include "bundle.hpp"

namespace silverpalace::sound {
struct FilterIndex {
    struct Source {
        Id output;
        Levels game;
        bool cached;
        std::string type;
    };
    struct Group {
        std::vector<Id> sources;
        unsigned low=0, high=0;
    };
    std::map<Id,Source> sources;
    std::map<Id,Group> groups;
    std::set<Id> authored;
    Routes last;
    size_t revision=0;
    bool enabled=false;

    static float Value(const Routes& edits,Id id,const Levels& game,size_t prop) {
        const auto it=edits.find(id);
        return it==edits.end() || it->second[prop]==inherit ? game[prop] : it->second[prop];
    }

    // Only touch one property. Preserve volume, the opposite filter and other targets.
    static bool Set(Routes* edits,Id id,const Levels& game,size_t prop,float value) {
        if (prop!=1 && prop!=2) return false;
        if (value!=inherit && !(value>=0 && value<=100)) return false;
        const auto it=edits->find(id);
        auto levels=it==edits->end() ? inherited_levels : it->second;
        if (value==game[prop]) value=inherit;
        if (levels[prop]==value) return false;
        levels[prop]=value;
        if (levels==inherited_levels) edits->erase(id);
        else (*edits)[id]=levels;
        return true;
    }

    std::set<Id> Parents(const Catalog& catalog,Id selected) const {
        std::set<Id> result;
        auto visit=[&](Id id) {
            for (int depth=0;id && depth<128;++depth) {
                const auto it=catalog.nodes.find(id);
                if (it==catalog.nodes.end()) break;
                if (id!=selected && sources.contains(id)) result.insert(id);
                id=it->second.parent;
            }
        };
        if (!catalog.IsBus(selected)) visit(selected);
        visit(catalog.Output(selected));
        return result;
    }

    bool Refresh(const Catalog& catalog,const Routes& edits,bool on) {
        if (revision==catalog.revision && last==edits && enabled==on) return false;
        if (revision!=catalog.revision) {
            authored.clear();
            for (const auto& [id,node]:catalog.nodes)
                if (node.type && (node.initial[1]>0 || node.initial[2]>0)) authored.insert(id);
        }
        revision=catalog.revision;
        last=edits;
        enabled=on;
        sources.clear();
        groups.clear();
        const auto add=[&](Id id,const Node& node,bool cached) {
            if (!node.type) return;
            const auto& game=node.initial;
            if (game[1]<=0 && game[2]<=0) {
                const auto it=edits.find(id);
                if (it==edits.end() || (it->second[1]==inherit && it->second[2]==inherit)) return;
            }
            const auto output=cached ? node.output : catalog.Output(id);
            if (!output || !catalog.IsBus(output)) return;
            sources.emplace(id,Source{output,game,cached,node.Type()});
            const bool low=(on ? Value(edits,id,game,1) : game[1])>0;
            const bool high=(on ? Value(edits,id,game,2) : game[2])>0;
            // Each object belongs to its actual output and the output's parent
            // buses. Authoring parents can route to completely separate mixes.
            catalog.Ancestors(output,[&](Id group) {
                auto& row=groups[group];
                if (!row.sources.empty() && row.sources.back()==id) return false;
                row.sources.push_back(id);
                row.low+=low;
                row.high+=high;
                return true;
            });
        };
        for (auto id:authored) add(id,catalog.nodes.at(id),false);
        for (const auto& [id,level]:edits)
            if (!authored.contains(id) && catalog.nodes.contains(id)) add(id,catalog.nodes.at(id),false);
        // Number indistinguishable previews in stable object ID order, even
        // as some of them acquire live names and leave the preview list.
        std::map<std::pair<Id,unsigned>,unsigned> variants;
        for (const auto& [id,node]:Bundle::Filters()) {
            const auto number=++variants[{node.output,node.type}];
            if (catalog.nodes.contains(id) && catalog.nodes.at(id).type) continue;
            add(id,node,true);
            if (auto it=sources.find(id);it!=sources.end()) it->second.type+=" "+std::to_string(number);
        }
        return true;
    }
};
}
