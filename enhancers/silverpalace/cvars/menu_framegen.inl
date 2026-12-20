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
ConsoleGraphicsSetting pause, retain;
int provider = 0;

bool Owns(const wchar_t* name) {
    return (pause.owned && !_wcsicmp(name, Switch(provider))) ||
           (retain.owned && !_wcsicmp(name, retain_key));
}
int requested = 0;
ULONGLONG retry = 0;

bool Due(int mode, ULONGLONG now) {
    return requested != mode || (provider && now >= retry);
}

void Override(ConsoleGraphicsSetting& setting, const console::Variable& binding, bool apply) {
    UpdateOverride(&setting, &setting, apply,
        [&](auto* value, auto* flags) { return console::ReadValue(binding, value, flags); },
        [&](double value, auto priority) { console::Set(binding, value, priority); },
        [&](auto priority) { console::Unset(binding, priority); }, binding.unsetter != 0);
}

// Older Streamline builds may lack this switch. Never make pausing depend on it.
void RetainResources(bool apply) {
    const auto address = console::Find(retain_key);
    if (address && retain.variable && address != retain.variable) retain = {};
    if (!apply && !retain.owned) return;
    console::Variable binding;
    if (console::Bind(address, &binding, true) ||
        (binding.kind != console::Kind::Boolean && binding.kind != console::Kind::Integer)) return;
    if (apply && !retain.owned) {
        double value{};
        uint32_t flags{};
        if (!console::ReadValue(binding, &value, &flags) || value != 0) return;
        retain.variable = address;
        retain.value_valid = true;
        retain.value = 1;
    }
    Override(retain, binding, apply);
}

void Tick(int mode, ULONGLONG now) {
    if (!Due(mode, now)) return;
    requested = mode;
    if (retain.owned && !pause.owned) {
        RetainResources(false);
        if (retain.owned) { retry = now + 500; return; }
    }
    if (provider != mode && !pause.owned) {
        pause = {};
        provider = mode;
    }
    if (!provider) return;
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
        if (provider == 2) RetainResources(true);
    }
    Override(pause, binding, apply);
    if (!pause.owned && retain.owned) RetainResources(false);
    if (!apply && !pause.owned && !retain.owned) {
        provider = requested = 0;
    }
}
}
