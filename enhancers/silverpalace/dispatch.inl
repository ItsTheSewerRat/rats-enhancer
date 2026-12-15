// SPDX-License-Identifier: MIT
__declspec(noinline) void EngineCallback(uintptr_t manager) {
    const auto caller = reinterpret_cast<uintptr_t>(_ReturnAddress());
    const auto thread = GetCurrentThreadId();
    if (engine::bindings.code.Contains(caller) && engine::IsGameThread()) {
        const std::unique_lock lock(probe::callback_mutex, std::try_to_lock);
        if (lock.owns_lock() && dispatch.Accept(thread, caller, manager, [&] {
                return engine::ConsoleManager(manager);
            })) {
            dispatch.updating = true;
            static unsigned calls = 0;
            static uintptr_t first_site = caller;
            if (calls < 60 && (++calls == 1 || calls == 60)) {
                widget_capture_log.push_back(std::string("Engine: GameThread dispatch ")
                    + (calls == 1 ? "verified" : "recurring")
                    + (caller == first_site ? "" : " at a different call site"));
            }
            camera_controls::Tick();
            widget_controls::Tick();
            UIHideTick();
            if (runtime_active.load(std::memory_order_relaxed)) CaptureWidgetsTick();
            UpdateCVars(manager);
            dispatch.updating = false;
        }
    }
    original_sinks(manager);
}

void InitializeRuntime() {
    if (hook_attempted || GetTickCount64() < next_validation) return;
    if (!validation_attempts)
        reshade::log::message(reshade::log::level::info, "Engine: resolving game-thread dispatch");
    next_validation = GetTickCount64() + 1000;
    if (!engine::ValidateEngine()) {
        if (runtime_status.load() != engine::error) reshade::log::message(reshade::log::level::warning, engine::error);
        runtime_status.store(engine::error);
        if (++validation_attempts >= 30) hook_attempted = true;
        return;
    }
    hook_attempted = true;
    const auto initialized = rats::inline_hook::startup_slot ? MH_OK : MH_Initialize();
    if (initialized != MH_OK) { runtime_status.store(MH_StatusToString(initialized)); return; }
    void* trampoline = nullptr;
    char message[192]{};
    SetLastError(ERROR_SUCCESS);
    auto status = MH_CreateHook(reinterpret_cast<void*>(engine::bindings.sinks), reinterpret_cast<void*>(&EngineCallback), &trampoline);
    const auto create_error = GetLastError();
    std::snprintf(message, sizeof(message), "Engine: create callback %s; Win32=%lu trampoline=%p", MH_StatusToString(status), create_error, trampoline);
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
            status = MH_EnableHook(reinterpret_cast<void*>(engine::bindings.sinks));
            const auto enable_error = GetLastError();
            std::snprintf(message, sizeof(message), "Engine: activate callback %s; Win32=%lu", MH_StatusToString(status), enable_error);
            reshade::log::message(status == MH_OK ? reshade::log::level::info : reshade::log::level::warning, message);
        }
    }
    hook_installed = status == MH_OK;
    if (!hook_installed) runtime_status.store(MH_StatusToString(status));
    std::snprintf(message, sizeof(message), "Engine: callback installation %s", MH_StatusToString(status));
    reshade::log::message(hook_installed ? reshade::log::level::info : reshade::log::level::warning, message);
    if (!hook_installed) {
        MH_RemoveHook(reinterpret_cast<void*>(engine::bindings.sinks));
        if (!rats::inline_hook::startup_slot) MH_Uninitialize();
    }
}
