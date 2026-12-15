// SPDX-License-Identifier: MIT
namespace sound_controls {
sound::AudioPreset mix;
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

bool SubmitEffect(const sound::EffectSlot& slot, uint32_t effect) {
    return Audio().set_effect(slot.bus, slot.index, effect) == sound::Engine::success;
}

bool Unload(unsigned page) {
    auto& bank = mix.banks[page];
    if (!bank) return true;
    if (Audio().unload(bank,nullptr,0) != sound::Engine::success) return false;
    bank = 0;
    return true;
}

bool recover = false;
bool Release() {
    if (!Audio().Ready()) {
        mix.banks = {};
        mix.assigned = {};
        mix.applied_filters.fill(-1);
    } else {
        const bool filters = mix.UpdateFilters(Audio(),false);
        if (!mix.Apply(false,SubmitEffect) || !filters || !Unload(0) || !Unload(1)) return false;
    }
    mix.loaded = sound::vanilla;
    recover = false;
    return true;
}

void ApplyPreset() {
    const auto& api = Audio();
    auto live = mix.settings;
    live.init = {};
    const bool wanted = mix.enabled && live != sound::vanilla;
    status = "";
    mix.pending = false;
    if (!wanted && !mix.HasBank()) return;
    if (!api.initialized || !api.state || !api.set_effect || !api.load || !api.unload) {
        status = "Wwise audio mix controls unavailable";
        return;
    }
    mix.pending = true;
    retry_at = GetTickCount64() + 1000;
    if (!api.Ready() && mix.HasBank()) Release();
    if (!api.BankReady()) { status = "Waiting for game audio"; return; }
    if (recover || !wanted) {
        if (!Release()) { recover = true; status = "Restoration incomplete. Retrying..."; return; }
        if (!wanted) {
            mix.pending = false;
            return;
        }
    }
    if (!mix.HasBank() || mix.loaded != live) {
        const unsigned next = mix.HasBank() ? 1-mix.page : 0;
        if (!Unload(next)) { status = "Waiting for previous sound bank"; return; }
        alignas(16) const auto data = sound::combat_bank::Build(live,next);
        if (!api.LoadBank(data,sound::combat_bank::Id(sound::combat_bank::bank,next),&mix.banks[next])) {
            status = "Wwise rejected the audio mix bank";
            return;
        }
        mix.page = next;
        mix.loaded = live;
        if (!mix.Apply(true,SubmitEffect)) {
            recover = true;
            status = "Audio mix request failed. Restoring and retrying...";
            return;
        }
    }
    next_check = GetTickCount64() + 1000;
    if (!mix.UpdateFilters(api,true)) { status = "Waiting for combat filters"; return; }
    if (!Unload(1-mix.page)) { status = "Waiting for previous sound bank"; return; }
    mix.pending = false;
}

void Restore() {
    if (mix.HasBank() && !Release()) {
        recover = true;
        runtime_log.emplace_back("Sound: audio mix cleanup incomplete");
    }
    mix.pending = mix.enabled || mix.HasBank();
    status = "";
    retry_at = 0;
}

void Refresh() {
    if (!mix.pending && !mix.HasBank()) return;
    const auto now = GetTickCount64();
    if (mix.pending && now >= retry_at) ApplyPreset();
    if (!mix.HasBank() || now < next_check) return;
    next_check = now + 1000;
    if (!Audio().Ready()) Restore();
    else if (mix.enabled && !mix.pending)
        status = mix.UpdateFilters(Audio(),true) ? "" : "Waiting for combat filters";
}
}
