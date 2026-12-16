// SPDX-License-Identifier: MIT
#pragma once
#include "routes.hpp"
#include <cctype>
#include <unordered_set>
#include <sstream>

namespace silverpalace::sound {
using BusTree = std::map<Id,Id>;
using Names = std::unordered_map<Id,std::string>;

// Presentation vocabulary only. A word cannot create a route or select a sound.
inline std::string Readable(std::string_view name) {
    static const std::unordered_map<std::string,std::string> words{
        {"amb","Ambience"},{"aux","Auxiliary"},{"mus","Music"},{"vo","Voices"},{"sfx","Sound effects"},
        {"char","Character"},{"mon","Monster"},{"imp","Impact"},{"sys","System"},{"cg","Cinematics"},
        {"btl","Battle"},{"mov","Movement"},{"gen","General"},{"atk","Attack"},{"hvy","Heavy"},{"lit","Light"},
        {"cri","Critical"},{"ult","Ultimate"},{"explo","Explosion"},{"excute","Execute"},{"prefect","Perfect"},
        {"sp","Special"},{"step","Footsteps"},{"tdown","Landings"},{"fdown","Fall"},{"dia","Dialogue"},
        {"rvb","Reverb"},{"rv","Reverb"},{"sc","Sidechain"},{"fx","Effects"},{"env","Environment"},
        {"seq","Sequence"},{"btn","Button"},{"bg","Background"},{"func","Function"},{"lp","Loop"},
        {"foleycombat","Combat foley"},{"guns","Gunfire"},{"akt","Actions"},{"idel","Idle"},
        {"eskill","Skill"},{"dot","Damage over time"},{"1p","First person"},
        {"3p","Third person"},{"outdoor","Outdoor"},{"exp","Exploration"},{"ui","UI"},{"hdr","HDR"},{"npc","NPC"},{"fix","Fixed"}
    };
    std::string text;
    while (!name.empty()) {
        const auto token=name.substr(0,name.find('_'));
        name.remove_prefix((std::min)(name.size(),token.size()+1));
        if (token.empty()) continue;
        std::string key(token);
        for (auto& ch:key) ch=static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        // Wwise often appends the intensity to a noun, e.g. Atk_Hvy.
        const auto it=words.find(key);
        if (!text.empty() && (key=="lit" || key=="hvy" || key=="cri")) {
            auto pos=text.rfind(' ')+1;
            text.insert(pos,it->second+" ");
            continue;
        }
        if (key.size()>=3 && key.front()=='c' && key.find_first_not_of("0123456789",1)==key.npos) {
            if (text=="Character" || text.starts_with("Character ")) text.insert(std::string_view("Character").size()," "+key.substr(1));
            else {
                if (!text.empty()) text+=' ';
                text+="Character "+key.substr(1);
            }
            continue;
        }
        if (!text.empty()) text+=' ';
        if (it!=words.end()) text+=it->second;
        else if (key.starts_with("atk") && key.find_first_not_of("0123456789",3)==key.npos) text+="Attack "+key.substr(3);
        else for (char c:token) {
            if (c>='A' && c<='Z' && !text.empty() && text.back()>='a' && text.back()<='z') text+=' ';
            text+=c;
        }
    }
    return text;
}

// The bank supplies the IDs and edges. Only offer a spelling whose Wwise hash
// is present. Equally plausible, different spellings leave the ID unresolved.
struct Resolver {
    const BusTree& buses;
    Names exact, matches;
    std::set<std::string> words, stems, phrases;
    std::unordered_map<std::string,unsigned> frequency, prefixes_seen;
    std::unordered_set<Id> conflicts;
    Id scope=0;
    std::unordered_set<Id> local;

    explicit Resolver(const BusTree& input):buses(input) {}

    static bool Valid(std::string_view s) {
        return !s.empty() && s.size()<=192 && std::all_of(s.begin(),s.end(),[](unsigned char c) {
            return std::isalnum(c) || c=='_' || c==' ' || c=='-' || c=='.';
        });
    }
    void Offer(std::string_view candidate) {
        const auto id=ShortId(candidate);
        const auto found=buses.find(id);
        if (found==buses.end() || (scope && found->second!=scope)) return;
        if (scope && local.insert(id).second) {
            matches.erase(id);
            conflicts.erase(id);
        }
        if ((!scope && local.contains(id)) || conflicts.contains(id)) return;
        auto [it,added]=matches.try_emplace(id,candidate);
        if (!added && (candidate.size()!=it->second.size() ||
            !std::equal(candidate.begin(),candidate.end(),it->second.begin(),[](unsigned char a,unsigned char b) {
                return std::tolower(a)==std::tolower(b);
            }))) {
            matches.erase(it);
            conflicts.insert(id);
        }
    }
    void Observe(std::string_view value) {
        const auto leaf=value.substr(value.find_last_of('/')+1);
        if (!Valid(leaf)) return;
        const auto id=ShortId(leaf);
        if (buses.contains(id) || leaf.starts_with("AKE_") || leaf.starts_with("Parameter_") || leaf.starts_with("RTPC_"))
            exact.try_emplace(id,leaf);
        if (buses.contains(id)) Offer(leaf);
        if (!leaf.starts_with("AKE_") && !leaf.starts_with("Parameter_") && !leaf.starts_with("RTPC_")) return;
        auto tail=leaf;
        for (int i=0;i<2 && !tail.empty();++i) {
            const auto first=tail.find('_');
            if (first==tail.npos) return;
            tail.remove_prefix(first+1);
            if (!leaf.starts_with("AKE_")) break;
        }
        // Event stems, including internal subsequences and the last token.
        for (auto rest=tail;!rest.empty();) {
            auto word=rest.substr(0,rest.find('_'));
            if (!word.empty() && word.size()<=32 && words.size()<4096 && word.find_first_not_of("0123456789")!=word.npos)
                ++frequency[*words.emplace(word).first];
            for (size_t len=word.size();;){
                if (len) {
                    const auto part=rest.substr(0,len);
                    Offer(part);
                    if (leaf.starts_with("AKE_Play_") && tail.data()==part.data() && prefixes_seen.size()<8192) {
                        auto parts=std::count(part.begin(),part.end(),'_');
                        if (parts<=2) ++prefixes_seen[std::string(part)];
                        if (parts==3) ++prefixes_seen[std::string(part.substr(0,part.find('_',part.find('_')+1)))+
                            std::string(part.substr(part.rfind('_')))];
                    }
                    if (len<=48 && std::count(part.begin(),part.end(),'_')<=2 && phrases.size()<32768)
                        phrases.emplace(part);
                }
                if (len==rest.size()) break;
                len=rest.find('_',len+1);
                if (len==rest.npos) len=rest.size();
            }
            if (rest.data()==tail.data() && !word.empty() && stems.size()<256) stems.emplace(word);
            rest.remove_prefix((std::min)(rest.size(),word.size()+1));
        }
    }
    static constexpr Id inverse=899433627u;
    static_assert(inverse*16777619u==1);
    static Id Unwind(Id id,std::string_view word) {
        for (auto i=word.rbegin();i!=word.rend();++i)
            id=(id^static_cast<Id>(std::tolower(static_cast<unsigned char>(*i))))*inverse;
        return id;
    }
    Names Resolve() {
        // Stock Wwise terminology, common production words and grammatical
        // variations. No game IDs, full bus spellings or branch definitions.

        std::istringstream terms("Menu Exp ES Master Audio Bus Passthrough Mix Auxiliary Aux External HDR Reverb RV RVB FX Duck Ducking SFX "
            "SC Sum Balance Bed Level Short Long Mid Low High Hard Soft Btl Design Execute Fix Launcher "
            "Movie Sheltered Trigger Attack Release Gain Volume Pitch Output Input Music Com Dia All Battle Boss Shout Filter Delay Limiter "
            "System Pet Global Show UI GP Compression Compressor Dynamics Parameter Fade EQ Peak Room Source Effect Loop Session");
        for (std::string word;terms>>word;) {
            stems.insert(word);
            words.emplace(word);
        }
        std::set<std::string> common=stems;
        for (auto& [word,hits]:frequency) if (hits>=10 && word.size()<=12) common.insert(word);
        std::vector<std::string> suffixes(words.begin(),words.end());
        for (const auto& w:words) {
            if (w.size()>2 && w.size()<=8 && std::isalpha(static_cast<unsigned char>(w.back()))) {
                // Some authoring names retained a transposition or dropped letter.
                for (size_t i=1;i<w.size();++i) {
                    auto t=w;
                    std::swap(t[i],t[i-1]);
                    suffixes.push_back(t);
                    suffixes.push_back(w.substr(0,i)+w.substr(i+1));
                }
            }
            if (w.size()>2 && w.size()<15 && std::isalpha(static_cast<unsigned char>(w.back())))
                suffixes.push_back(w+"s");
            if (w.size()==3 && std::isalpha(static_cast<unsigned char>(w[0])) && std::isdigit(static_cast<unsigned char>(w[1]))
                && std::isdigit(static_cast<unsigned char>(w[2]))) {
                const int number=(w[1]-'0')*10+w[2]-'0';
                for (int i=number+1;i<=number+4 && i<100;++i)
                    suffixes.push_back({w[0],static_cast<char>('0'+i/10),static_cast<char>('0'+i%10)});
            }
        }
        for (int i=1;i<=16;++i) suffixes.push_back("Level"+std::string(i<10 ? "0" : "")+std::to_string(i));
        for (char c='A';c<='Z';++c) {
            suffixes.emplace_back(1,c);
            for (char d='A';d<='Z';++d) suffixes.push_back({c,d});
        }
        std::string candidate;
        auto join=[&](std::string_view prefix, std::string_view suffix, std::string_view sep="_") {
            candidate.assign(prefix).append(sep).append(suffix);
            Offer(candidate);
        };
        for (const auto& w:suffixes) Offer(w);
        for (const auto& stem:stems) for (const auto& w:words) {
            join(stem,w);
            join(stem,w," ");
        }
        // Mix returns and sidechains often share the end of a dry route.
        for (const auto& channel:{"RV","RVB","SC","Reverb","Aux"}) {
            for (const auto& t:phrases) if (t.find_first_of("0123456789")==t.npos) join(channel,t);
            for (const auto& stem:stems) {
                const auto prefix=std::string(channel)+"_"+stem;
                for (const auto& t:common) join(prefix,t);
                for (char c='A';c<='Z';++c) {
                    join(prefix,std::string(1,c));
                    for (char d='A';d<='Z';++d) join(prefix,std::string{c,d});
                }
            }
        }
        for (const auto& w:common) for (const auto& t:common) {
            if (w.size()+t.size()<=14) {
                join(w,t);
                if (w.size()<=6 && t.size()<=5) join(w,t,"");
            }
        }
        // Standard space-delimited Wwise output names.
        for (const auto& a:stems) for (const auto& b:stems) join(a+" "+b,"Bus"," ");
        // Match two-token endings by undoing just the final token of the
        // requested ShortID. This avoids trying the entire cross product.

        const auto pairs=[&](std::string prefix, const std::vector<Id>& missing) {
            std::unordered_map<Id,std::string> first;
            for (const auto& w:words) first.emplace(ShortId(prefix+w),w);
            for (const auto& w:phrases) if (w.size()<=12 && w.find('_')!=w.npos) first.emplace(ShortId(prefix+w),w);
            for (auto id:missing) {
                for (const auto& w:words) {
                    const auto before=Unwind(id,w);
                    for (auto sep:{'_', ' ', '\0'}) {
                        auto it=first.find(sep ? (before^sep)*inverse : before);
                        if (it!=first.end() && it->second.size()<=12 && w.size()<=12 &&
                            !std::isdigit(static_cast<unsigned char>(it->second.front())) && !std::isdigit(static_cast<unsigned char>(w.front())))
                            Offer(prefix+it->second+(sep ? std::string(1,sep) : "")+w);
                    }
                }
            }
        };
        for (const auto& w:common) {
            if (w.size()>6) continue;
            for (size_t i=1;i<w.size();++i) {
                auto v=w;
                std::swap(v[i],v[i-1]);
                words.insert(v);
            }
        }
        // Return paths also reference short event families without the dry path.
        for (const auto& a:common) if (a.size()<=7)
            for (const auto& b:stems) if (b.size()<=6) {
                for (auto channel:{"RV","RVB","SC","Reverb","Aux"}) join(std::string(channel)+"_"+a,b);
                if (a.size()<=3) for (const auto& c:stems) if (c.size()<=6) {
                    join("SC_"+a+"_"+b,c);
                    join("Reverb_"+b+"_"+a,c);
                    join("Aux_"+b+"_"+a,c);
                }
            }
        // When Init is missing, never create a route for an inferred
        // ancestor. Derive spellings from repeated event and output prefixes.
        if (std::none_of(buses.begin(),buses.end(),[](auto& p){return p.second!=0;})) {
            std::set<std::string> paths, used, ends;
            for (auto& [part,num]:prefixes_seen) if ((num>=4 || part.find('_')==part.rfind('_')) && part.find_first_of("0123456789")==part.npos) paths.insert(part);
            for (auto& word:words) {
                if (word.size()==4 && std::isdigit(static_cast<unsigned char>(word.back()))) common.insert(word.substr(0,2));
                if (frequency[word]>=40 && word.size()<=12) ends.insert(word);
            }
            ends.insert(stems.begin(),stems.end());
            for (auto& w:suffixes) if (w.starts_with("Level")) ends.insert(w);
            // Preserve short alternate spellings seen in authored group names.
            for (const auto& w:common) if (w.size()>=2 && w.size()<=5 && frequency[w]>=50) {
                auto v=w;
                std::swap(v[v.size()-1],v[v.size()-2]);
                ends.insert(v);
            }
            for (const auto& w:common) if (frequency[w]>=10 && w.size()<=12) ends.insert(w);
            for (unsigned pass=0;pass<6;++pass) {
                for (auto& [id,p]:matches) {
                    paths.insert(p);
                    paths.insert(p.substr(0,p.rfind('_')));
                }
                std::vector<std::string> expand;
                for (const auto& p:paths) if (p.size()<=48 && used.size()<1024 && used.insert(p).second) {
                    for (auto& word:suffixes) join(p,word);
                    if (p.find('_')==p.npos) {
                        for (const auto& a:stems) for (const auto& b:common) join(p,a+"_"+b);
                    }
                    if (p.find('_')==p.rfind('_')) {
                        for (const auto& a:common) if (frequency[a]>=100 && a.size()<=7)
                            for (const auto& w:common) if (frequency[w]>=30 && w.size()<=7) join(p,a+w);
                    }
                    if (p.find('_')!=p.npos) expand.push_back(p);
                }
                if (expand.empty()) break;
                // Reverse only the last token of still unnamed outputs.
                std::unordered_multimap<Id,std::string_view> tails;
                for (auto [id,parent]:buses) if (!matches.contains(id)) {
                    if (tails.size()>300000) break;
                    for (auto& w:ends) tails.emplace((Unwind(id,w)^'_')*inverse,w);
                }
                for (const auto& p:expand) {
                    for (const auto& w:common) {
                        if (w.size()>12 || std::isdigit(static_cast<unsigned char>(p.back()))) continue;
                        auto family=p+"_"+w;
                        auto [it,end]=tails.equal_range(ShortId(family));
                        for (;it!=end;++it) {
                            const auto t=it->second;
                            if (t.size()>3 && !t.starts_with("Level") && t.find_first_of("0123456789")!=t.npos) continue;
                            if (frequency[w]>=50 || stems.contains(w) || w.size()<=2) join(family,t);
                        }
                        const auto cut=p.rfind('_');
                        join(p.substr(0,cut)+"_"+w,p.substr(cut+1));
                    }
                }
            }
        }
        std::set<std::string> paired;
        std::unordered_set<std::string> expanded;
        for (unsigned pass=0;pass<16;++pass) {
            std::set<std::string> prefixes;
            for (auto [id,parent]:buses) if (!local.contains(id)) {
                if (auto it=matches.find(parent);it!=matches.end()) prefixes.insert(it->second);
            }
            bool any=false;
            for (const auto& prefix:prefixes) {
                if (!expanded.insert(prefix).second) continue;
                any=true;
                scope=ShortId(prefix);
                const auto split=prefix.rfind('_');
                // A mix can add a token between existing ones, or omit one.
                for (auto off=prefix.find('_');off!=prefix.npos;off=prefix.find('_',off+1)) {
                    const auto end=prefix.find('_',off+1);
                    if (end==prefix.npos) break;
                    auto shorter=prefix.substr(0,off)+prefix.substr(end);
                    for (const auto& w:suffixes) if (w.size()==3 && std::isdigit(static_cast<unsigned char>(w.back()))) {
                        join(shorter,w);
                        if (auto pos=shorter.rfind('_');pos!=shorter.npos) {
                            for (size_t j=pos+2;j<shorter.size();++j) {
                                std::swap(shorter[j],shorter[j-1]); join(shorter,w); std::swap(shorter[j],shorter[j-1]);
                            }
                        }
                    }
                }
                if (split!=prefix.npos) Offer(prefix.substr(0,split));
                for (const auto& w:stems) if (w.size()<=6) {
                    for (const auto& end:stems) if (end.size()<=6) join(prefix,w+"_"+end);
                }
                for (const auto& w:suffixes) {
                    join(prefix,w);
                    if (split==prefix.npos) continue;
                    candidate.assign(prefix,0,split+1).append(w).append(prefix,split);
                    Offer(candidate);
                    candidate.assign(prefix,0,split+1).append(w);
                    Offer(candidate);
                }
            }
            scope=0;
            if (any) continue;
            const auto prior=matches.size();
            std::set<std::string> anchors;
            for (const auto& [id,a]:matches) {
                if (std::isdigit(static_cast<unsigned char>(a.back()))) continue;
                anchors.insert(a);
                if (auto pos=a.rfind('_');pos!=a.npos) anchors.insert(a.substr(0,pos));
            }
            for (const auto& a:anchors) if (expanded.insert(":"+a).second) {
                for (auto channel:{"RV","RVB","SC","Reverb","Aux"}) {
                    join(channel,a);
                    if (a.size()<20) for (const auto& end:stems) join(std::string(channel)+"_"+a,end);
                }
                for (const auto& w:common) if (w.find_first_of("0123456789")==w.npos) join(a,w);
            }
            if (prior!=matches.size()) continue;
            std::map<std::string,std::vector<Id>> todo;
            for (auto [id,parent]:buses) if (!matches.contains(id)) {
                if (auto it=matches.find(parent);it!=matches.end()) {
                    auto p=it->second;
                    for (unsigned j=0;j<3;++j) {
                        todo[p+"_"].push_back(id);
                        const auto end=p.rfind('_');
                        if (end==p.npos) break;
                        p.resize(end);
                    }
                }
                if (parent && !matches.contains(parent)) todo[""].push_back(id);
            }
            for (const auto& [p,ids]:todo) if (paired.insert(p).second) {
                pairs(p,ids);
                any=true;
            }
            if (!any) {
                const auto count=matches.size();
                for (auto [id,parent]:buses) if (!matches.contains(id) && matches.contains(parent)) {
                    const auto prefix=matches.at(parent);
                    scope=parent;
                    for (const auto& word:stems) {
                        for (const auto& end:stems) join(prefix,word+"_"+end+"_Mix");
                        for (auto offset=prefix.find('_');offset!=prefix.npos;offset=prefix.find('_',offset+1)) {
                            const auto token=prefix.substr(offset+1,prefix.find('_',offset+1)-offset-1);
                            join(prefix,word+token+"_"+word);
                        }
                    }
                }
                scope=0;
                if (matches.size()==count) break;
            }
        }
        for (auto id:conflicts) exact.erase(id);
        // ShortIDs are case-insensitive. Prefer the usual acronym spelling
        // when event paths and generated candidates differ only in case.
        for (auto& [id,name]:matches) {
            for (size_t pos=0;pos<name.size();) {
                const auto end=name.find('_',pos);
                const auto part=std::string_view(name).substr(pos,end-pos);
                if (part=="ENV" || part=="ECO" || part=="AMB") {
                    for (size_t i=1;i<part.size();++i) name[pos+i]=static_cast<char>(std::tolower(static_cast<unsigned char>(name[pos+i])));
                } else if (part=="Mn" || part=="Me") name[pos+1]=static_cast<char>(std::toupper(static_cast<unsigned char>(name[pos+1])));
                if (end==name.npos) break;
                pos=end+1;
            }
        }
        matches.merge(exact);
        return std::move(matches);
    }
};
}
