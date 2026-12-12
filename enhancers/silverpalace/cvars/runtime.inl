// SPDX-License-Identifier: MIT
namespace probe { std::recursive_mutex callback_mutex; }
constexpr char kCVarWaitingStatus[] = "Waiting for engine callback";
#include <rats/cvars/settings.inl>

std::atomic<bool> editor_enabled{true}, runtime_active{false};
std::atomic<const char*> runtime_status{"Waiting for ReShade"};
std::atomic<DWORD> game_thread{0};
std::future<bool> preparation;
bool preparation_started = false, hook_installed = false, hook_attempted = false;
bool file_verified = false;
ULONGLONG next_validation = 0;
unsigned validation_attempts = 0;
using EngineSinks = void (*)(uintptr_t);
EngineSinks original_sinks = nullptr;
#include "../ui/visibility.inl"
#include "../ui/widgets/controls.inl"

void ConsoleTick() {
    for (auto& entry : console_graphics_settings) {
        const bool enabled = editor_enabled.load(std::memory_order_relaxed) && runtime_active.load(std::memory_order_relaxed) && entry.enabled && !entry.removed;
        if (entry.removed && !entry.owned) continue;
        if (entry.failed && !(entry.owned && !enabled) && !entry.refresh) continue;
        if (!entry.refresh && !entry.poll && (!entry.owned || enabled)) continue;
        // A name lookup also detects unregistration/replacement before a cached pointer is used.
        const auto address = console::Find(entry.native_name.c_str());
        if (entry.variable && entry.variable != address) {
            entry.variable = 0; entry.owned = false; entry.original_valid = false;
            if (entry.text) entry.text->original.clear();
        }
        if (!address) { entry.failed = true; entry.refresh = false; entry.status = "Not registered"; continue; }
        console::Variable binding;
        if (!console::Bind(address, &binding)) { entry.failed = true; entry.refresh = false; entry.status = "Unsupported native interface or value type"; continue; }
        if (!entry.variable) { entry.variable = address; entry.kind = binding.kind; entry.description = console::Help(binding); }
        const auto previous = entry.status;
        if (binding.kind == console::Kind::String) {
            if (entry.combined || entry.linked_to != SIZE_MAX || entry.widget != GraphicsWidget::Input) {
                entry.failed = true; entry.refresh = false; entry.status = "Strings require a text input"; continue;
            }
            if (!entry.text) {
                entry.text = std::make_unique<CVarText>();
                entry.text->value = std::move(entry.literal);
                if (entry.value_valid && entry.text->value.empty()) entry.value_valid = false;
            }
            UpdateOverride(&entry, entry.text.get(), enabled,
                [&](auto* value, auto* flags) { return console::ReadValue(binding, value, flags); },
                [&](const auto& value, auto priority) { console::Set(binding, value, priority); },
                [&](auto priority) { console::Unset(binding, priority); });
        } else {
            if (entry.text) { entry.failed = true; entry.refresh = false; entry.status = "This CVar requires a numeric value"; continue; }
            if (enabled && entry.value_valid) {
                if (!std::isfinite(entry.value) || (entry.kind == console::Kind::Float ? std::abs(entry.value) > FLT_MAX : entry.value < INT_MIN || entry.value > INT_MAX)
                    || (entry.kind == console::Kind::Boolean && entry.value != 0 && entry.value != 1)) {
                    entry.failed = true; entry.refresh = false; entry.status = "Value outside native type range"; continue;
                }
                entry.value = entry.kind == console::Kind::Float ? static_cast<double>(static_cast<float>(entry.value)) : std::trunc(entry.value);
            }
            UpdateOverride(&entry, &entry, enabled,
                [&](auto* value, auto* flags) { return console::ReadValue(binding, value, flags); },
                [&](const auto& value, auto priority) { console::Set(binding, value, priority); },
                [&](auto priority) { console::Unset(binding, priority); });
        }
        if (entry.failed) entry.refresh = false;
        if (entry.status != previous && (entry.owned || !enabled || entry.failed)) {
            char message[384]{};
            uint32_t flags = 0;
            console::Validate(binding, &flags);
            if (entry.text) std::snprintf(message, sizeof(message), "CVar %s: %s; flags=%08x SetBy=%08x",
                entry.name.c_str(), entry.status.c_str(), flags, flags & console::priority_mask);
            else std::snprintf(message, sizeof(message), "CVar %s: %s; current=%.9g original=%.9g flags=%08x SetBy=%08x",
                entry.name.c_str(), entry.status.c_str(), entry.current, entry.original, flags, flags & console::priority_mask);
            reshade::log::message(entry.failed ? reshade::log::level::warning : reshade::log::level::info, message);
        }
    }
}

__declspec(noinline) void EngineCallback(uintptr_t manager) {
    const auto caller = reinterpret_cast<uintptr_t>(_ReturnAddress());
    const auto known_thread = game_thread.load(std::memory_order_relaxed);
    if (manager == console::manager && caller == console::image + 0x45f574c
        && (known_thread ? known_thread == GetCurrentThreadId() && reinterpret_cast<bool (*)()>(console::image + 0x12f8510)() : console::IsGameThread())) {
        const auto thread = GetCurrentThreadId();
        DWORD known = game_thread.load(std::memory_order_relaxed);
        if (!known) {
            game_thread.store(thread, std::memory_order_relaxed);
            const auto saturation = console::Find(L"r.Color.OutputSaturation");
            const auto contrast = console::Find(L"r.Color.OutputContrast");
            uintptr_t registered_saturation = 0, registered_contrast = 0;
            if (console::Read(console::image + 0xc6f2858, &registered_saturation, sizeof(registered_saturation))
                && console::Read(console::image + 0xc6f2870, &registered_contrast, sizeof(registered_contrast))
                && saturation && contrast && saturation == registered_saturation && contrast == registered_contrast
                && !console::Find(L"rats.silverpalace.unregistered")) {
                runtime_status.store("Ready on GameThread", std::memory_order_release);
                reshade::log::message(reshade::log::level::info, "Live CVars: named lookup and native GameThread callback verified");
            } else runtime_status.store("Native lookup verification failed", std::memory_order_release);
        }
        if ((!known || known == thread) && std::strcmp(runtime_status.load(std::memory_order_acquire), "Ready on GameThread") == 0) {
            const std::unique_lock lock(probe::callback_mutex, std::try_to_lock);
            if (lock.owns_lock()) {
                ConsoleTick();
                widget_controls::Tick();
                UIHideTick();
                if (runtime_active.load(std::memory_order_relaxed)) CaptureWidgetsTick();
            }
        }
    }
    original_sinks(manager);
}

void InitializeRuntime() {
    if (!preparation_started) {
        preparation_started = true;
        runtime_status.store("Checking the game interface");
        reshade::log::message(reshade::log::level::info, "Live CVars: checking the registered console interface");
        preparation = std::async(std::launch::async, console::Prepare);
    }
    if (hook_attempted) return;
    if (!file_verified) {
        if (!preparation.valid() || preparation.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        file_verified = preparation.get();
        if (!file_verified) {
            hook_attempted = true;
            runtime_status.store(console::error);
            reshade::log::message(reshade::log::level::warning, console::error);
            return;
        }
    }
    if (GetTickCount64() < next_validation) return;
    next_validation = GetTickCount64() + 1000;
    if (!console::ValidateEngine()) {
        if (runtime_status.load() != console::error) reshade::log::message(reshade::log::level::warning, console::error);
        runtime_status.store(console::error);
        if (++validation_attempts >= 30) hook_attempted = true;
        return;
    }
    hook_attempted = true;
    const auto initialized = rats::inline_hook::startup_slot ? MH_OK : MH_Initialize();
    if (initialized != MH_OK) { runtime_status.store(MH_StatusToString(initialized)); return; }
    void* trampoline = nullptr;
    char message[192]{};
    SetLastError(ERROR_SUCCESS);
    auto status = MH_CreateHook(reinterpret_cast<void*>(console::image + 0x12b36c0), reinterpret_cast<void*>(&EngineCallback), &trampoline);
    const auto create_error = GetLastError();
    std::snprintf(message, sizeof(message), "Live CVars: create callback %s; Win32=%lu trampoline=%p", MH_StatusToString(status), create_error, trampoline);
    reshade::log::message(status == MH_OK ? reshade::log::level::info : reshade::log::level::warning, message);
    if (status == MH_OK) {
        // Like WuWa, native callbacks retain their code/storage until process exit.
        HMODULE pinned = nullptr;
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                reinterpret_cast<LPCWSTR>(&EngineCallback), &pinned)) status = MH_ERROR_NOT_EXECUTABLE;
        else {
            original_sinks = reinterpret_cast<EngineSinks>(trampoline);
            runtime_status.store("Waiting for GameThread");
            SetLastError(ERROR_SUCCESS);
            status = MH_EnableHook(reinterpret_cast<void*>(console::image + 0x12b36c0));
            const auto enable_error = GetLastError();
            std::snprintf(message, sizeof(message), "Live CVars: activate callback %s; Win32=%lu", MH_StatusToString(status), enable_error);
            reshade::log::message(status == MH_OK ? reshade::log::level::info : reshade::log::level::warning, message);
        }
    }
    hook_installed = status == MH_OK;
    if (!hook_installed) runtime_status.store(MH_StatusToString(status));
    std::snprintf(message, sizeof(message), "Live CVars: callback installation %s", MH_StatusToString(status));
    reshade::log::message(hook_installed ? reshade::log::level::info : reshade::log::level::warning, message);
    if (!hook_installed) {
        MH_RemoveHook(reinterpret_cast<void*>(console::image + 0x12b36c0));
        if (!rats::inline_hook::startup_slot) MH_Uninitialize();
    }
}
