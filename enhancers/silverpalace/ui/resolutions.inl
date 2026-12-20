// SPDX-License-Identifier: MIT
namespace windowed {
resolutions::Lua lua;
std::atomic<HWND> window{};
std::atomic<uint64_t> last_screen{};

// The fast tick gets an identity only while the final local camera pass
// is live. A numeric request collects movement state without a view body.
int Gameplay(void* state) {
    namespace view = camera_controls::view;
    if (!runtime_active.load()) return 0;
    const int args = dialogue::player.top(state);
    if (args && framegen::enabled) {
        int valid = 0;
        const auto mode = dialogue::player.to_integer(state, 3, &valid);
        framegen::menu_mode = valid ? static_cast<int>(mode) : 0;
        framegen::sampled = GetTickCount64();
    }
    if (!view::look_active && !view::leaving) {
        if (args || !framegen::enabled) return 0;
        // Menu only. Force a fresh sample every 250 ms even without an input event.
        const auto last = framegen::sampled.load();
        dialogue::player.push_integer(state, last && GetTickCount64() - last < 250 ? -1 : 0);
        return 1;
    }
    if (!args) {
        if (!view::player.view_actor.empty() && (view::leaving ||
            (view::last_player_view && GetTickCount64() - view::last_player_view < 250))) {
            dialogue::player.push_string(state, view::player.view_actor.c_str());
            dialogue::player.push_string(state, view::player.view_controller.c_str());
            // Possession can precede the input system's switch to Riding.
            dialogue::player.push_integer(state, view::head_shadows ? 1 : 0);
            dialogue::player.push_integer(state, view::mounted ? 1 : 0);
            return 4;
        }
        view::body_status = 0;
        view::player.body_ready = false;
        if ((view::mounted || view::leaving) && !framegen::enabled) return 0;
        dialogue::player.push_integer(state, 1);
        return 1;
    }
    int valid = 0;
    const auto result = dialogue::player.to_integer(state, 2, &valid);
    view::body_status = valid ? static_cast<int>(result) : 0;
    view::player.body_ready = valid && result > 0;
    if (view::mounted || view::leaving) return 0;
    const auto active = dialogue::player.to_integer(state, 1, &valid);
    if (valid) {
        view::player.gameplay_until = active ? GetTickCount64() + 100 : 0;
        if (!active) view::player.movement.landing = 0;
    }
    return 0;
}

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
        if (const auto error = dialogue::player.Bind(engine::bindings, lua, Gameplay)) dialogue::status = error;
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
