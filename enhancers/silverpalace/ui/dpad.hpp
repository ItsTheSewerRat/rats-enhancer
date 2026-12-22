// SPDX-License-Identifier: MIT
#pragma once
#include <Windows.h>
#include <Xinput.h>
#include <array>
#include <atomic>
#include <cstdint>

namespace silverpalace::dpad {
inline constexpr char key[] = "UI.DPadNavigation";
inline std::atomic<bool> enabled{};
inline std::atomic<int> status{-3};

// A menu can own the stick even when the game exposes no focus widget.
struct MenuInput {
    static constexpr WORD directions = XINPUT_GAMEPAD_DPAD_UP | XINPUT_GAMEPAD_DPAD_DOWN |
        XINPUT_GAMEPAD_DPAD_LEFT | XINPUT_GAMEPAD_DPAD_RIGHT;
    static_assert(directions == 15);
    static constexpr unsigned city_property = 1 << 4;
    static constexpr unsigned menu_flags = directions | city_property;
    static constexpr unsigned deadline_shift = 5;
    static constexpr WORD as_stick = 1 << 4;
    std::atomic<uint64_t> sample{}, controller_until{};
    std::array<std::atomic<WORD>, XUSER_MAX_COUNT> press{};

    // Publish the deadline, native shortcuts and property modifier together.
    void Publish(uint64_t until, unsigned flags) {
        if (flags & city_property) flags &= ~XINPUT_GAMEPAD_DPAD_LEFT;
        sample.store((until << deadline_shift) | (flags & menu_flags));
    }

    void Reset() {
        sample = 0;
        controller_until = 0;
        for (auto& held : press) held = 0;
    }

    bool Apply(DWORD index, uint64_t now, bool allowed, XINPUT_STATE* state) {
        if (index >= press.size()) return false;
        auto& pad = state->Gamepad;
        const WORD button = pad.wButtons & directions;
        const auto snapshot = sample.load();
        const WORD held = press[index].load();
        // A press may open another panel with different shortcuts. Neither
        // a native button nor a stick move may turn into a second press.
        const bool milestone = (snapshot & city_property) && button == XINPUT_GAMEPAD_DPAD_LEFT &&
            pad.bLeftTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD;
        const bool shortcut = (held & button) ? !(held & as_stick) : (milestone || (snapshot & button) != 0);
        const int64_t x = pad.sThumbLX, y = pad.sThumbLY;
        if (!button || shortcut || !allowed || now >= (snapshot >> deadline_shift) ||
            (pad.wButtons & XINPUT_GAMEPAD_BACK) || (button & (button - 1)) ||
            x*x + y*y > XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE * XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE) {
            if (held != button) press[index] = button;
            return false;
        }
        if (held != (button | as_stick)) press[index] = button | as_stick;

        // Only the stick reaches the game. Repeat timing belongs to its
        // normal stick handler, regardless of which widget next gets focus.
        pad.wButtons &= static_cast<WORD>(~button);
        pad.sThumbLX = button == XINPUT_GAMEPAD_DPAD_LEFT ? -32767 : button == XINPUT_GAMEPAD_DPAD_RIGHT ? 32767 : 0;
        pad.sThumbLY = button == XINPUT_GAMEPAD_DPAD_DOWN ? -32767 : button == XINPUT_GAMEPAD_DPAD_UP ? 32767 : 0;
        state->dwPacketNumber ^= 0x80000000u;
        return true;
    }
};
inline MenuInput menu;
}
