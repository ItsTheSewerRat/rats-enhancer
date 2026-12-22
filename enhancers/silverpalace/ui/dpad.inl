// SPDX-License-Identifier: MIT
namespace menu_input {
decltype(&XInputGetState) original = nullptr;
std::atomic<bool> failed{};

__declspec(noinline) DWORD WINAPI GetState(DWORD index, XINPUT_STATE* state) noexcept {
    const auto caller = reinterpret_cast<uintptr_t>(_ReturnAddress());
    const auto result = original(index, state);
    // ReShade, controller shortcuts and other DLLs must see the raw buttons.
    if (!dpad::enabled.load() || !runtime_active.load() || index >= XUSER_MAX_COUNT
        || !engine::bindings.code.Contains(caller)) return result;
    if (result != ERROR_SUCCESS || !state) {
        if (result == ERROR_DEVICE_NOT_CONNECTED && dpad::menu.press[index].load()) dpad::menu.press[index] = 0;
        return result;
    }
    const auto now = GetTickCount64();
    dpad::menu.controller_until.store(now + 1000, std::memory_order_relaxed);
    if (!(state->Gamepad.wButtons & dpad::MenuInput::directions) && !dpad::menu.press[index].load()) return result;
    const auto window = windowed::window.load();
    dpad::menu.Apply(index, now, window && !overlay_open.load() && GetForegroundWindow() == window, state);
    return result;
}

void Install() {
    // The pinned settings bridge supplies the menu state and keeps this
    // forwarding callback alive across ReShade runtime recreation.
    if (original || failed || !dpad::enabled.load() || !windowed::lua.original || !hook_attempted) return;
    const auto module = GetModuleHandleW(L"XInput1_4.dll");
    const auto query = module ? GetProcAddress(module, "XInputGetState") : nullptr;
    MH_STATUS status = MH_UNKNOWN;
    if (query && rats::inline_hook::Change(reinterpret_cast<uintptr_t>(query), &original, &GetState, true, &status)) {
        runtime_log.emplace_back("D-pad: XInput menu support ready");
        return;
    }
    failed = true;
    runtime_log.emplace_back(std::string("D-pad: XInput unavailable. ") + (query ? MH_StatusToString(status) : "No XInput 1.4"));
}
}
