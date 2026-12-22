// SPDX-License-Identifier: MIT
namespace sound_controls {
sound::AudioPreset mix;
sound::Catalog catalog;
sound::Channels channels;
sound::CenterControls centers;
const char* status = "";
ULONGLONG retry_at = 0, next_check = 0;

const sound::Engine& Audio() {
    static const sound::Engine audio = [] {
        sound::Engine api;
        const auto client = GetModuleHandleW(nullptr);
        api.Bind([client](const char* name) { return GetProcAddress(client, name); });
        return api;
    }();
    return audio;
}

#include "startup.inl"

bool Unload(unsigned page) {
    auto& bank = mix.banks[page];
    if (!bank) return true;
    if (Audio().unload(bank,nullptr,0) != sound::Engine::success) return false;
    bank = 0;
    return true;
}

bool recover = false;
bool Release() {
    if (Audio().Ready()) {
        if (!mix.Apply(catalog,Audio(),false) || !Unload(0) || !Unload(1)) return false;
    }
    mix.loaded={};
    mix.banks={};
    mix.active={};
    mix.applied.clear();
    mix.assigned.clear();
    recover=false;
    return true;
}

void ApplyPreset() {
    const auto& api=Audio();
    startup_mix::enable_center=mix.enabled && api.set_rtpc && api.reset_rtpc;
    static const std::map<sound::Id,int> original;
    centers.Apply(api,catalog,mix.enabled ? mix.settings.centers : original);
    status="";
    retry_at=GetTickCount64()+1000;
    mix.pending=true;
    if (!api.Ready() && mix.HasBank()) Release();
    if (recover || !mix.enabled) {
        if (!Release()) { recover=true; status="Restoration incomplete. Retrying..."; return; }
        if (!mix.enabled) { mix.pending=false; return; }
    }
    if (!api.initialized || !api.state || !api.load || !api.unload) {
        status="Wwise audio mix controls unavailable";
        return;
    }
    if (!api.BankReady()) { status="Waiting for game audio"; return; }
    sound::Plan plan;
    plan.Resolve(catalog,mix.settings);
    if (plan.levels.empty() && plan.effects.empty()) {
        if (mix.HasBank() && !Release()) { recover=true; status="Retrying restoration"; return; }
        mix.pending=false;
        if (!mix.settings.routes.effects.empty() || !mix.settings.routes.levels.empty())
            status="Waiting for the selected sounds to load";
        return;
    }
    if (plan!=mix.loaded) {
        const unsigned next=1-mix.page;
        if (!Unload(next)) { status="Waiting for previous sound bank"; return; }
        sound::control_bank::PageData active;
        const auto data=active.Build(catalog,plan,next,mix.applied);
        if (sound::InitBank::Word(data,56) &&
            !api.LoadBank(data,sound::control_bank::Page(sound::control_bank::bank,next),&mix.banks[next])) {
            status="Wwise rejected the audio mix bank";
            return;
        }
        mix.loaded=std::move(plan);
        mix.active=std::move(active);
        mix.page=next;
    }
    next_check=GetTickCount64()+1000;
    if (!mix.Apply(catalog,api,true)) {
        // Keep both banks alive until their last assigned slot has been released.
        recover=true;
        status="Retrying sound controls";
        return;
    }
    if (!Unload(1-mix.page)) { status="Waiting for previous sound bank"; return; }
    mix.pending=false;
}

void Restore() {
    centers.Apply(Audio(),catalog,{});
    channels.Stop(Audio(),catalog);
    if (channels.error) runtime_log.emplace_back(channels.error);
    if (mix.HasBank() && !Release()) {
        recover=true;
        runtime_log.emplace_back("Sound: audio mix cleanup incomplete");
    }
    mix.pending=mix.enabled || mix.HasBank();
    status="";
    retry_at=0;
}

void Refresh() {
    static size_t processed=0;
    static ULONGLONG discovery_check=0;
    startup_mix::Listen();
    startup_mix::inbox.Drain();
    const auto now=GetTickCount64();
    if (processed!=catalog.revision && now>=discovery_check) {
        if (!processed || processed/500!=catalog.revision/500)
            runtime_log.emplace_back("Sound: discovered "+std::to_string(catalog.nodes.size())+
                " Wwise routes in "+std::to_string(catalog.revision)+" banks");
        processed=catalog.revision;
        discovery_check=now+500;
        if (mix.enabled && !mix.pending) { mix.pending=true; retry_at=0; }
    }
    if (mix.pending && now>=retry_at) ApplyPreset();
    else if (centers.retry && now>=retry_at) {
        if (mix.enabled) centers.Apply(Audio(),catalog,mix.settings.centers);
        else centers.Apply(Audio(),catalog,{});
        retry_at=now+500;
    }
    if (startup_mix::callbacks_safe.load(std::memory_order_acquire)) {
        static constexpr sound::ChannelSettings neutral;
        channels.Refresh(Audio(),catalog,mix.enabled ? mix.settings.channels : neutral,now);
    }
    if (!mix.HasBank() || now<next_check) return;
    next_check=now+1000;
    if (!Audio().Ready()) Restore();
    else if (mix.enabled && !mix.pending && !mix.Apply(catalog,Audio(),true,true))
        status="Retrying streamed sound controls";
}
}
