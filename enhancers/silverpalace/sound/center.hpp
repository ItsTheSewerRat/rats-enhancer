// SPDX-License-Identifier: MIT
#pragma once
#include "filters.hpp"
#include "init_bank.hpp"

namespace silverpalace::sound {
// The v154 action set has no Set Center action. Give each positioning owner
// a Wwise game parameter on its native Positioning_CenterPercent property.
// 0 restores the authored value. 1..101 map to the full 0..100% range.
struct CenterBank {
    static constexpr Id Parameter(Id owner) { return ShortId("rats_sp_center")^owner; }
    static constexpr uint8_t property=0x29;
    static constexpr unsigned curve_bytes=14+3*12;
    std::vector<uint8_t> bytes;
    std::vector<Id> owners;

    // Locate the curve list after the positioning, aux, voice and state data.
    // Never compete with a range, state or RTPC already driving Center %.
    static const uint8_t* Curves(Reader r) {
        const auto ranges=r.Byte();
        for (auto key:r.Take(ranges)) if (key==property) return nullptr;
        r.Take(size_t{8}*ranges);
        const auto flags=r.Byte();
        if ((flags&3)==3) {
            r.Byte();
            if (flags&0x60) {
                r.Take(5);
                r.Take(size_t{16}*r.Word());
                r.Take(size_t{20}*r.Word());
            }
        }
        if (r.Byte()&8) r.Take(16);
        r.Take(10);
        for (auto n=r.Var(); n && r.ok; --n) {
            if (r.Var()==property) return nullptr;
            r.Take(2);
        }
        for (auto n=r.Var(); n && r.ok; --n) {
            r.Take(5);
            for (auto states=r.Var(); states && r.ok; --states) {
                r.Word();
                r.Take(size_t{6}*r.Get<uint16_t>());
            }
        }
        const auto* count=r.data.data();
        const auto curves=r.Get<uint16_t>();
        if (curves==UINT16_MAX) return nullptr;
        for (unsigned i=0;i<curves && r.ok;++i) {
            r.Take(6);
            if (r.Var()==property) return nullptr;
            r.Take(5);
            r.Take(size_t{12}*r.Get<uint16_t>());
        }
        return r.ok ? count : nullptr;
    }

    bool Prepare(Bytes bank) {
        bytes.clear();
        owners.clear();
        const auto hierarchy=Hierarchy(bank);
        if (hierarchy.empty() || InitBank::Matches(bank) || bank.size()>16*1024*1024) return false;
        const auto id=InitBank::Word(bank,12);
        if (id==control_bank::bank || id==control_bank::Page(control_bank::bank,1)) return false;
        // Expanding HIRC cannot shift any following embedded media.
        Reader tail{bank.subspan(static_cast<size_t>(hierarchy.data()-bank.data())+hierarchy.size())};
        while (tail.ok && !tail.data.empty()) {
            const auto tag=tail.Word();
            if (tag==0x41544144 || tag==0x43524948) return false;
            tail.Take(tail.Word());
        }
        if (!tail.ok) return false;
        Reader objects{hierarchy};
        const auto count=objects.Word();
        if (!count || count>objects.data.size()/9) return false;
        // Locate edits first. Async loads retain the output buffer, so growing
        // it midway through a bank would also retain its unused capacity.
        struct Edit { uint32_t length, curves; float center; };
        std::vector<Edit> edits;
        for (Id i=0;i<count;++i) {
            Node node;
            node.type=static_cast<uint8_t>(objects.Byte());
            const auto* length=objects.data.data();
            const auto size=objects.Word();
            Reader item{objects.Take(size)};
            if (!objects.ok || size<4) return false;
            if (node.type!=2 && !(node.type>=5 && node.type<=7) && node.type!=9 &&
                !(node.type>=10 && node.type<=13)) continue;
            const auto owner=item.Word();
            if (!owner || !Parameter(owner) || !item.Route(&node) || !node.OwnsPosition() ||
                !(node.center>=0 && node.center<=100)) continue;
            const auto* curves=Curves(item);
            if (!curves) continue;
            if (owners.size()>=65536 || hierarchy.size()+(owners.size()+1)*curve_bytes>16*1024*1024) return false;
            edits.push_back({static_cast<uint32_t>(length-bank.data()),
                             static_cast<uint32_t>(curves-bank.data()),node.center});
            owners.push_back(owner);
        }
        if (!objects.data.empty() || owners.empty()) return false;
        bytes.reserve(bank.size()+curve_bytes*edits.size());
        const auto* cursor=bank.data();
        const auto append=[&](auto value) {
            const auto data=std::bit_cast<std::array<uint8_t,sizeof(value)>>(value);
            bytes.insert(bytes.end(),data.begin(),data.end());
        };
        for (size_t i=0;i<edits.size();++i) {
            const auto& edit=edits[i];
            const auto* length=bank.data()+edit.length;
            const auto* curves=bank.data()+edit.curves;
            const auto owner=owners[i];
            bytes.insert(bytes.end(),cursor,length);
            append(InitBank::Word(bank,edit.length)+curve_bytes);
            bytes.insert(bytes.end(),length+4,curves);
            append(static_cast<uint16_t>(Reader{Bytes(curves,2)}.Get<uint16_t>()+1));
            append(Parameter(owner));
            bytes.insert(bytes.end(),{0,1,property}); // game parameter, exclusive
            append(ShortId("rats_sp_center_curve")^owner);
            bytes.insert(bytes.end(),{0,3,0});
            append(0.f); append(edit.center); append(4u);
            append(1.f); append(0.f); append(4u);
            append(101.f); append(100.f); append(4u);
            cursor=curves+2;
        }
        bytes.insert(bytes.end(),cursor,bank.data()+bank.size());
        const auto length=static_cast<uint32_t>(hierarchy.size()+owners.size()*curve_bytes);
        std::memcpy(bytes.data()+(hierarchy.data()-bank.data())-4,&length,4);
        return true;
    }
};

struct CenterControls {
    std::set<Id> owners;
    std::map<Id,int> applied;
    bool retry=false;
    // A sound's nearest explicit override wins, then its output group.
    static Id Source(const Catalog& catalog,const std::map<Id,int>& settings,Id owner) {
        Id found=0;
        catalog.Ancestors(owner,[&](Id id) {
            if (settings.contains(id)) found=id;
            return !found;
        });
        return found;
    }
    void Apply(const Engine& api,const Catalog& catalog,const std::map<Id,int>& settings) {
        retry=false;
        if (settings.empty() && applied.empty()) return;
        if (!api.Ready()) { applied.clear(); retry=true; return; }
        if (!api.set_rtpc || !api.reset_rtpc) return;
        for (Id owner:owners) {
            const auto old=applied.find(owner);
            const Id source=settings.empty() ? 0 : Source(catalog,settings,owner);
            const Id parameter=CenterBank::Parameter(owner);
            if (!source) {
                if (old==applied.end()) continue;
                if (api.reset_rtpc(parameter,UINT64_MAX,0,4,true)==Engine::success) applied.erase(old);
                else retry=true;
            } else {
                const int value=settings.at(source);
                if (old!=applied.end() && old->second==value) continue;
                if (api.set_rtpc(parameter,static_cast<float>(value+1),UINT64_MAX,0,4,true)==Engine::success)
                    applied[owner]=value;
                else retry=true;
            }
        }
    }
};
}
