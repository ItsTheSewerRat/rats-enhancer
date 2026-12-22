// SPDX-License-Identifier: MIT
#pragma once
#include "routes.hpp"
#include <atomic>
#include <chrono>
#include <cstddef>
#include <thread>

namespace silverpalace::sound {
// Wwise uses ascending speaker bits with the LFE channel moved to the end.
// Persist by speaker identity so changing devices never reassigns a trim.
struct Speaker { unsigned bit; const char* label; };
inline constexpr Speaker speakers[]{
    {1,"Front left"}, {2,"Front right"}, {4,"Center"},
    {16,"Back left"}, {32,"Back right"}, {256,"Back center"},
    {512,"Side left"}, {1024,"Side right"}, {2048,"Top center"},
    {4096,"Top front left"}, {8192,"Top front center"}, {16384,"Top front right"},
    {32768,"Top back left"}, {65536,"Top back center"}, {131072,"Top back right"},
    {262144,"Top side left"}, {524288,"Top side right"}, {8,"LFE"}
};
struct ChannelSettings {
    int dialogue=0, movie=0;
    std::array<int,std::size(speakers)> volume;
    constexpr ChannelSettings() { volume.fill(100); }
    bool operator==(const ChannelSettings&) const = default;
};

// Prefixes of the Wwise 2024.1 x64 callback structures shared with the client.
struct ChannelApi {
    struct Matrix {
        void* cookie;
        uint64_t object;
        uint32_t playing,event;
        float* values;
        uint32_t input,output;
    };
    struct Meter { const float* peak; };
    // Both output-device (main mix) and bus metering begin with these fields.
    struct LevelsInfo {
        void* cookie;
        uint64_t object;
        const Meter* meter;
        uint32_t config;
    };
    static_assert(offsetof(Matrix,values)==24 && offsetof(Matrix,output)==36);
    static_assert(offsetof(LevelsInfo,meter)==16 && offsetof(LevelsInfo,config)==24);
    using MatrixCallback=void(*)(Matrix*);
    using PeakCallback=void(*)(LevelsInfo*);
    // AkChannelConfig is returned through a hidden result pointer on Win64.
    uint32_t* (*configuration)(uint32_t*,uint64_t)=nullptr;
    int (*volume)(Id,MatrixCallback,void*)=nullptr;
    int (*output_meter)(uint64_t,PeakCallback,uint8_t,void*)=nullptr;
    int (*bus_meter)(Id,PeakCallback,uint8_t,void*)=nullptr;
    template<class Resolve> void Bind(Resolve resolve) {
        configuration=std::bit_cast<decltype(configuration)>(resolve("?GetSpeakerConfiguration@SoundEngine@AK@@YA?AUAkChannelConfig@@_K@Z"));
        volume=std::bit_cast<decltype(volume)>(resolve("?RegisterBusVolumeCallback@SoundEngine@AK@@YA?AW4AKRESULT@@IP6AXPEAUAkSpeakerVolumeMatrixCallbackInfo@@@ZPEAX@Z"));
        output_meter=std::bit_cast<decltype(output_meter)>(resolve("?RegisterOutputDeviceMeteringCallback@SoundEngine@AK@@YA?AW4AKRESULT@@_KP6AXPEAUAkOutputDeviceMeteringCallbackInfo@@@ZW4AkMeteringFlags@@PEAX@Z"));
        bus_meter=std::bit_cast<decltype(bus_meter)>(resolve("?RegisterBusMeteringCallback@SoundEngine@AK@@YA?AW4AKRESULT@@IP6AXPEAUAkBusMeteringCallbackInfo@@@ZW4AkMeteringFlags@@PEAX@Z"));
    }
};

struct Channels {
    static constexpr Id master=ShortId("Master Audio Bus");
    // Master has no volume callback. Its three immediate children cover the
    // game mix once, including effects returns. Never center their shared VO bus.
    static constexpr Id buses[]{ShortId("VO_External_2D"),ShortId("VO_Movie"),
        ShortId("SFX_HDR"),ShortId("Passthrough Mix"),ShortId("Auxiliary")};
    static constexpr unsigned dialogue=1, movie=2, trims=4|8|16;
    static constexpr Id unity_gain=5638385;
    static constexpr unsigned Mask(uint32_t config) {
        const auto mask=config>>12;
        // Wwise uses sides for 5.1. Rear-only surround masks have no
        // direct speaker map in this build, even if the device accepts one.
        if ((mask&0x30) && (mask&0x600)!=0x600) return 0;
        return (config&0xf00)==0x100 && !(mask&0xc0) &&
            std::popcount(mask)==static_cast<int>(config&255) ? mask : 0;
    }

    // Only the audio thread touches Wwise buffers. The cookie points at the
    // pinned addon's process-lifetime instance. No UI lock or allocation here.
    static_assert(std::atomic<float>::is_always_lock_free && std::atomic<unsigned>::is_always_lock_free &&
                  std::atomic<bool>::is_always_lock_free);
    std::atomic<unsigned> layout=0, active=0, modified=0, retiring=0;
    std::atomic<float> center[2]{}, gains[std::size(speakers)]{}, peaks[std::size(speakers)]{};
    std::atomic<bool> received=false;
    template<unsigned route> static void Route(ChannelApi::Matrix* m) {
        if (!m || !m->cookie || !m->values) return;
        auto& self=*static_cast<Channels*>(m->cookie);
        const auto mask=Mask(m->output);
        if (!mask || m->input!=m->output || mask!=self.layout.load(std::memory_order_acquire)) return;
        const bool enabled=(self.active.load(std::memory_order_acquire)&route)!=0;
        if (enabled) {
            if (!(self.modified.load(std::memory_order_relaxed)&route)) self.modified.fetch_or(route);
        } else if (!(self.retiring.load(std::memory_order_relaxed)&route)) return;
        const unsigned columns=m->output&255;
        // These five same-layout Direct Speaker Assignment buses start at
        // unity. Wwise reuses our matrix across audio blocks. Write absolute
        // coefficients or even a small trim would compound down to silence.
        const unsigned stride=(columns+7u)&~7u;
        if constexpr (route&trims) {
            for (unsigned j=0;j<columns;++j)
                m->values[j*stride+j]=enabled ? self.gains[j].load(std::memory_order_relaxed) : 1.f;
        } else {
            if ((mask&7)!=7) return;
            const float amount=enabled ? self.center[route==movie].load(std::memory_order_relaxed) : 0.f;
            m->values[0]=m->values[stride+1]=1.f-amount;
            m->values[2]=m->values[stride+2]=.5f*amount;
        }
        if (!enabled && (self.modified.load(std::memory_order_relaxed)&route)) self.modified.fetch_and(~route);
    }
    static void Measure(ChannelApi::LevelsInfo* info) {
        if (!info || !info->cookie || !info->meter || !info->meter->peak) return;
        auto& self=*static_cast<Channels*>(info->cookie);
        const auto mask=Mask(info->config);
        if (!mask || mask!=self.layout.load(std::memory_order_relaxed)) return;
        for (unsigned i=0;i<(info->config&255);++i) {
            const float value=info->meter->peak[i];
            auto& peak=self.peaks[i];
            float old=peak.load(std::memory_order_relaxed);
            while (value>old && std::isfinite(value) &&
                !peak.compare_exchange_weak(old,value,std::memory_order_relaxed)) {}
        }
        self.received.store(true,std::memory_order_release);
    }

    unsigned mask=0, registered=0;
    bool gain_inserted=false;
    enum class Meter { none, output, bus } meter=Meter::none;
    uint64_t visible_until=0, next_check=0, fallback_at=0, release_at=0;
    bool was_visible=false;
    ChannelSettings current;
    const char* error=nullptr;

    bool StopMeter(const ChannelApi& api) {
        if (meter==Meter::output && api.output_meter(0,nullptr,0,nullptr)!=1) return false;
        if (meter==Meter::bus && api.bus_meter(master,nullptr,0,nullptr)!=1) return false;
        meter=Meter::none;
        received=false;
        for (auto& peak:peaks) peak=0.f;
        return true;
    }
    void SetRoutes(const auto& api, const Catalog& catalog, unsigned wanted, uint64_t now) {
        // Removing a callback does not reset a still-playing bus. Give it an
        // audio block to restore unity first. Idle buses may never call again.
        // A bus can feed multiple connections per block (notably VO_Movie).
        // Keep restoring all connections until deregistration.
        const unsigned removed=active.load()&~wanted;
        if (removed) {
            release_at=now+120;
            retiring.fetch_or(removed);
            active.fetch_and(wanted);
        }
        const unsigned restoring=now<release_at ? retiring.load()&~wanted : 0;
        if (restoring) next_check=release_at;
        const unsigned keep=wanted|restoring;
        if (wanted && !api.channels.volume) { error="Wwise bus routing unavailable"; return; }
        static constexpr ChannelApi::MatrixCallback callbacks[]{Route<dialogue>,Route<movie>,Route<4>,Route<8>,Route<16>};
        for (unsigned i=0;i<std::size(buses);++i) {
            const unsigned bit=1u<<i;
            if (!((registered^keep)&bit)) continue;
            const bool add=(wanted&bit)!=0;
            if (add) {
                const auto bus=catalog.buses.find(buses[i]);
                const Id parent=i==0 ? ShortId("VO_External") : i==1 ? ShortId("VO") : master;
                if (bus==catalog.buses.end() || bus->second!=parent) continue;
            }
            if (api.channels.volume(buses[i],add ? callbacks[i] : nullptr,add ? this : nullptr)==1) {
                registered^=bit;
                if (!add) modified.fetch_and(~bit);
            }
        }
        // VO_External_2D is normally a pass-through. A neutral project Gain
        // makes it a mixing bus. Only use its verified empty first slot.
        if ((wanted&registered&dialogue) && !gain_inserted) {
            const auto node=catalog.nodes.find(buses[0]);
            const auto fx=catalog.effects.find(unity_gain);
            if (api.set_effect && node!=catalog.nodes.end() && node->second.Bus() &&
                node->second.slots.empty() && fx!=catalog.effects.end() && fx->second.kind==Kind::gain &&
                fx->second.inputs.empty() && fx->second.params.gain==0 && fx->second.payload.size()>=16 &&
                Reader{Bytes(fx->second.payload).subspan(12)}.Word()==0)
                gain_inserted=api.set_effect(buses[0],0,unity_gain)==1;
        } else if (!(keep&dialogue) && gain_inserted && api.set_effect(buses[0],0,0)==1) {
            gain_inserted=false;
        }
        unsigned enabled=registered&wanted;
        if (!gain_inserted) enabled&=~dialogue;
        if ((enabled&trims)!=trims) enabled&=~trims;
        active.store(enabled,std::memory_order_release);
        retiring=restoring;
        if (registered!=keep || enabled!=wanted || gain_inserted!=bool(keep&dialogue))
            error="Some Wwise routes unavailable. Retrying...";
    }

    void Stop(const auto& api,const Catalog& catalog) {
        retiring.fetch_or(active.load());
        active=0;
        visible_until=next_check=release_at=0;
        was_visible=false;
        current={};
        error=nullptr;
        if (api.Ready()) {
            // Only on last runtime destruction. Normal changes never wait.
            const auto deadline=std::chrono::steady_clock::now()+std::chrono::milliseconds(35);
            while (modified.load() && std::chrono::steady_clock::now()<deadline)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            SetRoutes(api,catalog,0,0);
            if (!StopMeter(api.channels)) error="Wwise meter cleanup pending";
        } else {
            registered=0;
            gain_inserted=false;
            meter=Meter::none;
            received=false;
        }
        modified=0;
        retiring=0;
        layout=mask=0;
    }
    void Refresh(const auto& api,const Catalog& catalog,const ChannelSettings& settings,uint64_t now) {
        const bool show=now<visible_until;
        if (!show && !was_visible && settings==ChannelSettings{} && !registered && !gain_inserted && meter==Meter::none) return;
        if (now<next_check && settings==current && show==was_visible) return;
        if (!api.Ready()) {
            if (mask || registered || gain_inserted || meter!=Meter::none) Stop(api,catalog);
            current=settings;
            was_visible=show;
            next_check=now+500;
            return;
        }
        was_visible=show;
        next_check=now+500;
        current=settings;
        error=nullptr;
        uint32_t config=0;
        const auto& callbacks=api.channels;
        if (callbacks.configuration) callbacks.configuration(&config,0);
        const auto next=Mask(config);
        if (config && !next) error="Unsupported Wwise layout. Speaker routing bypassed.";
        if (!callbacks.configuration) error="Wwise speaker detection unavailable";
        if (mask!=next) {
            active=0;
            modified=0;
            retiring=0;
            mask=next;
            layout=mask;
            if (!StopMeter(callbacks)) error="Wwise meter cleanup pending";
        }
        unsigned wanted=0;
        if ((mask&7)==7) {
            if (settings.dialogue) wanted|=dialogue;
            if (settings.movie) wanted|=movie;
            center[0]=settings.dialogue*.01f;
            center[1]=settings.movie*.01f;
        }
        unsigned column=0;
        for (size_t i=0;i<std::size(speakers);++i) if (mask&speakers[i].bit) {
            if (settings.volume[i]!=100) wanted|=trims;
            gains[column++]=settings.volume[i]*.01f;
        }
        SetRoutes(api,catalog,wanted,now);
        if (!show || !mask) {
            if (meter!=Meter::none && !StopMeter(callbacks)) error="Wwise meter cleanup pending";
            return;
        }
        // Some sinks accept output metering but never supply a main mix.
        // Fall back to the master bus, never sum the same signal twice.
        const bool fallback=meter==Meter::output && now>=fallback_at && !received && callbacks.bus_meter;
        if (fallback && !StopMeter(callbacks)) return;
        if (meter==Meter::none) {
            if (!fallback && callbacks.output_meter && callbacks.output_meter(0,Measure,1,this)==1) {
                meter=Meter::output;
                fallback_at=now+500;
            } else if (callbacks.bus_meter && callbacks.bus_meter(master,Measure,1,this)==1)
                meter=Meter::bus;
        }
    }
};
}
