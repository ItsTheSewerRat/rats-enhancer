// SPDX-License-Identifier: MIT
namespace windowed {
resolutions::Lua lua;
std::atomic<HWND> window{};
std::atomic<uint64_t> last_screen{};

int List(void* state) {
    dialogue::player.Connect(state);
    return lua.Query(state, window.load(), resolutions::MonitorSize, [](SIZE screen, unsigned count) {
        const auto key = (static_cast<uint64_t>(screen.cx) << 32) | static_cast<uint32_t>(screen.cy);
        if (last_screen.exchange(key) == key) return;
        char message[128]{};
        std::snprintf(message, sizeof(message), "Windowed resolutions: supplied %u presets for %ldx%ld",
            count, screen.cx, screen.cy);
        reshade::log::message(reshade::log::level::info, message);
    });
}

void Install() {
    static unsigned attempts = 0;
    static ULONGLONG retry = 0;
    if (lua.original || attempts >= 10 || !window.load() || GetTickCount64() < retry) return;
    const auto& functions = engine::bindings.resolutions;
    if (!functions.Complete() && !hook_attempted) return;
    retry = GetTickCount64() + 1000;
    ++attempts;
    const char* failure = "Lua bindings unavailable";
    if (lua.Bind(functions)) {
        // Like the engine callback, keep the trampoline alive through runtime
        // recreation. With no window the callback forwards the original call.
        HMODULE pinned = nullptr;
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                reinterpret_cast<LPCWSTR>(&List), &pinned)) return;
        if (const auto error = dialogue::player.Bind(engine::bindings, lua)) dialogue::status = error;
        MH_STATUS status = MH_UNKNOWN;
        if (rats::inline_hook::Change(functions.list, &lua.original, &List, true, &status)) {
            runtime_log.emplace_back("Windowed resolutions: native selector ready");
            return;
        }
        lua.original = nullptr;
        failure = MH_StatusToString(status);
    }
    if (attempts == 10) {
        runtime_log.emplace_back(std::string("Windowed resolutions: using game defaults. ") + failure);
        dialogue::status = "Game settings callback unavailable";
    }
}
}
