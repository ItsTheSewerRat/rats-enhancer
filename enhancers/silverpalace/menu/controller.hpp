// SPDX-License-Identifier: MIT
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <Xinput.h>
#include <array>
#include <cstdint>

namespace silverpalace {
struct ControllerInput {
    std::array<uint16_t, 4> down{}, pressed{};
    std::array<bool, 4> connected{};
    std::array<uint64_t, 4> retry{};

    // A reconnect starts with a baseline, so a held button never fires a shortcut.
    void Sample(uint64_t now, bool allowed, auto query) {
        for (DWORD i = 0; i < down.size(); ++i) {
            pressed[i] = 0;
            if (now < retry[i]) continue;
            XINPUT_STATE state{};
            const auto result = query(i, &state);
            if (result != ERROR_SUCCESS) {
                connected[i] = false;
                retry[i] = result == ERROR_DEVICE_NOT_CONNECTED ? now + 1000 : 0;
                continue;
            }
            const auto buttons = state.Gamepad.wButtons;
            if (connected[i] && allowed) pressed[i] = static_cast<uint16_t>(buttons & ~down[i]);
            down[i] = buttons;
            connected[i] = true;
        }
    }

    bool Matches(uint16_t chord) const {
        for (size_t i = 0; i < down.size(); ++i)
            if ((down[i] & chord) == chord && (pressed[i] & chord)) return true;
        return false;
    }
};
}
