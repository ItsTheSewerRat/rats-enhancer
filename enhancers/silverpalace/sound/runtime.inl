// SPDX-License-Identifier: MIT
namespace sound_controls {
sound::AudioPreset mix;
const char* status = "";
ULONGLONG retry_at = 0;

const sound::Engine& Audio() {
    static const sound::Engine audio = [] {
        sound::Engine api;
        const auto client = GetModuleHandleW(nullptr);
        api.Bind([client](const char* name) { return GetProcAddress(client, name); });
        return api;
    }();
    return audio;
}

bool SubmitEffect(const sound::EffectSlot& slot, uint32_t effect) {
    const int result = Audio().set_effect(slot.bus, slot.index, effect);
    char line[160]{};
    std::snprintf(line, sizeof(line), "Sound: bus=%u slot=%u ShareSet=%u result=%d",
        slot.bus, slot.index, effect, result);
    widget_capture_log.emplace_back(line);
    return result == sound::Engine::success;
}

void ApplyPreset() {
    const auto& api = Audio();
    mix.pending = false;
    status = "";
    if (!mix.enabled && mix.buses.requested.none() && !mix.bank_id) return;
    if (!api.initialized || !api.state || !api.set_effect || !api.load || !api.unload) {
        status = "Wwise audio mix controls unavailable";
        return;
    }
    if (!api.BankReady()) {
        mix.pending = true;
        retry_at = GetTickCount64() + 1000;
        status = "Waiting for game audio";
        return;
    }
    if (mix.enabled && !api.LoadBank(sound::combat_bank::data, sound::combat_bank::bank, &mix.bank_id)) {
        status = "Wwise rejected the audio mix bank";
        return;
    }
    const bool restored = mix.enabled || mix.UpdateFilters(api, false);
    if (!mix.Apply(mix.enabled, SubmitEffect) || !restored) {
        mix.pending = !mix.enabled;
        retry_at = GetTickCount64() + 2000;
        status = mix.enabled ? "Audio mix request failed. Toggle to retry." : "Restoration incomplete. Retrying...";
        return;
    }
    if (mix.enabled && !mix.UpdateFilters(api, true)) status = "Combat low-pass removal unavailable";
    if (!mix.enabled && mix.bank_id && api.unload(mix.bank_id, nullptr, 0) == sound::Engine::success) mix.bank_id = 0;
    widget_capture_log.emplace_back(mix.enabled ? "Sound: improved audio mix requested" : "Sound: original mix requested");
}

void Restore() {
    const auto& api = Audio();
    if (api.Ready()) {
        const bool restored = mix.UpdateFilters(api, false);
        if (!mix.Apply(false, SubmitEffect) || !restored ||
            (mix.bank_id && api.unload(mix.bank_id, nullptr, 0) != sound::Engine::success))
            widget_capture_log.emplace_back("Sound: audio mix cleanup incomplete");
        else mix.bank_id = 0;
    } else {
        mix.filtered.reset();
        mix.buses = {};
        mix.bank_id = 0;
    }
    mix.pending = mix.enabled || mix.buses.requested.any() || mix.filtered.any();
    status = "";
    retry_at = 0;
}

void Refresh() {
    if (mix.pending && GetTickCount64() >= retry_at) ApplyPreset();
    static ULONGLONG next_check = 0;
    if (!mix.bank_id || GetTickCount64() < next_check) return;
    next_check = GetTickCount64() + 1000;
    if (!Audio().Ready()) Restore();
    else if (mix.enabled && mix.buses.requested.all() && !mix.pending)
        status = mix.UpdateFilters(Audio(), true) ? "" : "Combat low-pass removal unavailable";
}
}
