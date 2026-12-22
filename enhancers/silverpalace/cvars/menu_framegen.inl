// SPDX-License-Identifier: MIT
namespace framegen {
constexpr char key[] = "Display.PauseFrameGenerationInMenus";
std::atomic_bool enabled{false};
std::atomic<int> menu_mode{0};
std::atomic<ULONGLONG> sampled{0};

// GraphicsSettingConst and GraphicsSettingSystem._sessionLoadedFGMode.
// The Load switches select a plugin at startup and must never be edited here.
const wchar_t* Switch(int mode) {
    switch (mode) {
    case 2: return L"r.Streamline.DLSSG.Enable";
    case 3: return L"r.XeFG.Enabled";
    case 4: return L"r.FidelityFX.FI.Enabled";
    default: return nullptr;
    }
}

// Game thread under callback_mutex. Never retain a callable binding across ticks.
constexpr wchar_t retain_key[] = L"r.Streamline.DLSSG.RetainResourcesWhenOff";
constexpr wchar_t tag_key[] = L"r.Streamline.ForceTagging";
ConsoleGraphicsSetting pause, retain, tags;
bool warming = false, warm_requested = false;
constexpr unsigned required_frames = 4;
unsigned warm_frames = 0;
int provider = 0;

bool Owns(const wchar_t* name) {
    return (pause.owned && !_wcsicmp(name, Switch(provider))) ||
           (retain.owned && !_wcsicmp(name, retain_key)) ||
           (tags.owned && !_wcsicmp(name, tag_key));
}
int requested = 0;
ULONGLONG retry = 0;

// Ignore transient input groups while opening, closing or replacing a menu.
// Only the game thread consumes samples. Explicit disable and stale data bypass the wait.
int StableMode(int sample, ULONGLONG now, bool live) {
    static int candidate = 0;
    static ULONGLONG since = 0;
    warm_requested = false;
    if (!live) {
        candidate = 0;
        return 0;
    }
    if (sample != candidate) {
        candidate = sample;
        since = now;
    }
    const auto elapsed = now - since;
    // A menu exit can stall rendering. Count actual primary-runtime frames
    // with tagging enabled instead of assuming elapsed time implies progress.
    if (!sample && provider == 2 && pause.owned && elapsed < 500 &&
        (elapsed < 100 || !warming || warm_frames < required_frames)) {
        warm_requested = true;
        return 2;
    }
    return elapsed >= (sample ? 50u : 100u) ? sample : requested;
}

bool Due(int mode, ULONGLONG now, bool live = false) {
    return warming != (live && warm_requested) || requested != mode || (provider && now >= retry) ||
           (!provider && (retain.owned || tags.owned) && (!live || now >= retry));
}

void Override(ConsoleGraphicsSetting& setting, const console::Variable& binding, bool apply) {
    UpdateOverride(&setting, &setting, apply,
        [&](auto* value, auto* flags) { return console::ReadValue(binding, value, flags); },
        [&](double value, auto priority) { console::Set(binding, value, priority); },
        [&](auto priority) { console::Unset(binding, priority); }, binding.unsetter != 0);
}

// These optional switches must never prevent pausing on older builds.
void StreamlineFlag(ConsoleGraphicsSetting& setting, const wchar_t* name, bool apply) {
    if (!apply && !setting.owned) return;
    const auto address = console::Find(name);
    if (address && setting.variable && address != setting.variable) setting = {};
    if (!apply && !setting.owned) return;
    console::Variable binding;
    if (console::Bind(address, &binding, true) ||
        (binding.kind != console::Kind::Boolean && binding.kind != console::Kind::Integer)) return;
    if (apply && !setting.owned) {
        double value{};
        uint32_t flags{};
        if (!console::ReadValue(binding, &value, &flags) || value != 0) return;
        setting.variable = address;
        setting.value_valid = true;
        setting.value = 1;
    }
    Override(setting, binding, apply);
}

void Tick(int mode, ULONGLONG now, bool live = false) {
    if (!Due(mode, now, live)) return;
    const bool start = live && warm_requested && !warming;
    warming = live && warm_requested;
    if (start) {
        StreamlineFlag(tags, tag_key, true);
        warm_frames = 0;
    }
    // Cancel a pending resume if another menu takes over. On a real resume,
    // keep the tags through the first generated frames alongside retention.
    if (!warming && (!live || mode || !pause.owned))
        StreamlineFlag(tags, tag_key, false);
    if (mode && mode == requested && now < retry) return;
    requested = mode;
    if (retain.owned && !pause.owned && (provider || mode != 2)) {
        StreamlineFlag(retain, retain_key, false);
        if (retain.owned) { retry = now + 500; return; }
    }
    if (provider != mode && !pause.owned) {
        pause = {};
        provider = mode;
    }
    if (!provider) { retry = now + 500; return; }
    retry = now + 500;
    const auto* name = Switch(provider);
    if (!name) { pause.status = "Waiting for the frame generation provider"; return; }
    const auto address = console::Find(name);
    if (address && pause.variable && address != pause.variable) pause = {};
    console::Variable binding;
    if (const auto* error = console::Bind(address, &binding, true)) {
        pause.failed = true;
        pause.status = error;
        return;
    }
    if (binding.kind != console::Kind::Boolean && binding.kind != console::Kind::Integer) {
        pause.failed = true;
        pause.status = "Unsupported frame generation switch";
        return;
    }
    pause.variable = address;
    pause.failed = false;
    const bool apply = mode == provider;
    if (apply && !pause.owned) {
        double value{};
        uint32_t flags{};
        if (!console::ReadValue(binding, &value, &flags)) { pause.status = "Cannot read frame generation"; return; }
        if (value <= 0) { pause.status = "Frame generation already off"; return; }
        pause.value_valid = true;
        pause.value = 0;
        // Set the retention flag before the game sees the off transition.
        if (provider == 2) StreamlineFlag(retain, retain_key, true);
    }
    const bool resuming = live && !mode && pause.owned && (retain.owned || tags.owned);
    Override(pause, binding, apply);
    // Let the render thread consume the restored DLSS mode before dropping
    // retention. Reopening a menu within the 500 ms retry window reuses it.
    if (resuming && !pause.owned && pause.current > 0) {
        provider = 0;
        return;
    }
    if (!pause.owned && tags.owned) StreamlineFlag(tags, tag_key, false);
    if (!pause.owned && retain.owned) StreamlineFlag(retain, retain_key, false);
    if (!apply && !pause.owned && !retain.owned) {
        provider = requested = 0;
    }
}
}
