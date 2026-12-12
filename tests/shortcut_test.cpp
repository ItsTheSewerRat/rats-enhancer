// SPDX-License-Identifier: MIT
#include <rats/cvars/hotkeys.hpp>
#include <array>
#include <cassert>

struct Runtime {
    std::array<bool, 256> pressed{}, down{};
    std::array<unsigned, 256> queries{};
    bool is_key_down(unsigned key) const { return down[key]; }
    bool is_key_pressed(unsigned key) {
        ++queries[key];
        return pressed[key];
    }
};

int main() {
    using namespace rats::cvars::hotkeys;
    constexpr uint32_t insert = VK_INSERT, ctrl = 256, alt = 512, shift = 1024;
    Runtime runtime;
    Shortcuts bindings;
    bindings.Add(0);
    assert(bindings.Pressed(&runtime).none());
    bindings.Add(insert);
    bindings.Add(insert);
    runtime.pressed[insert] = runtime.down[insert] = true;
    const auto first = bindings.Pressed(&runtime);
    assert(runtime.queries[insert] == 1 && first.count() == 1 && first[insert]);
    // Both actions see the same non-consuming press.
    bool exit_hidden = false, bulletins_hidden = false;
    for (auto* hidden : {&exit_hidden, &bulletins_hidden}) if (first[insert]) *hidden = !*hidden;
    assert(exit_hidden && bulletins_hidden);
    runtime.pressed[insert] = false;
    assert(bindings.Pressed(&runtime).none()); // held
    runtime.down[insert] = false;
    assert(bindings.Pressed(&runtime).none()); // released
    runtime.pressed[insert] = true;
    assert(bindings.Pressed(&runtime)[insert]); // use the edge even without a down sample
    assert(bindings.Pressed(&runtime)[insert]); // no artificial cooldown

    runtime.down[VK_SHIFT] = true;
    assert(Modifiers(&runtime) == shift);
    assert(bindings.Pressed(&runtime)[insert]);
    bindings.Add(insert | shift);
    assert(!bindings.Pressed(&runtime)[insert]);
    assert(bindings.Pressed(&runtime)[insert | shift]);
    runtime.down[VK_CONTROL] = true;
    assert(bindings.Pressed(&runtime).none()); // Shift+Insert reserves the plain binding
    bindings.Add(insert | ctrl | shift);
    assert(bindings.Pressed(&runtime)[insert | ctrl | shift]);
    runtime.down[VK_SHIFT] = false;
    assert(bindings.Pressed(&runtime)[insert]); // unrelated modifier

    assert(!Valid(0x105) && Valid(0x105, true));
    bindings.Add(alt | VK_XBUTTON1);
    runtime.pressed[VK_XBUTTON1] = true;
    bindings.Pressed(&runtime);
    assert(runtime.queries[VK_XBUTTON1] == 0); // Keyboard-only by default.
    bindings.Add(alt | VK_XBUTTON1, true);
    bindings.Add(VK_LBUTTON, true);
    runtime.down[VK_CONTROL] = false;
    runtime.down[VK_MENU] = true;
    runtime.pressed[VK_LBUTTON] = true;
    const auto simultaneous = bindings.Pressed(&runtime);
    assert(simultaneous.count() == 3 && simultaneous[insert] && simultaneous[VK_LBUTTON] && simultaneous[alt | VK_XBUTTON1]);
    runtime.down[VK_LWIN] = true;
    assert(bindings.Pressed(&runtime).none());
    runtime.down[VK_LWIN] = false;
    runtime.down[VK_RWIN] = true;
    assert(bindings.Pressed(&runtime).none());
    runtime.down[VK_RWIN] = false;
    bindings = {};
    assert(bindings.Pressed(&runtime).none());

    // Compare every combination of plain, Ctrl, Alt and Shift bindings
    // with Endfield's rule for single keys and reserved modifier subsets.
    for (unsigned mask = 0; mask < 256; ++mask) {
        Shortcuts shortcuts;
        for (unsigned m = 0; m < 8; ++m)
            if (mask & (1u << m)) shortcuts.Add('B' | (m << 8));
        for (unsigned held = 0; held < 8; ++held) {
            Runtime input;
            input.down[VK_CONTROL] = (held & 1) != 0;
            input.down[VK_MENU] = (held & 2) != 0;
            input.down[VK_SHIFT] = (held & 4) != 0;
            input.pressed['B'] = true;
            Presses expected;
            bool reserved = false;
            for (unsigned m = 1; m < 8; ++m)
                if ((mask & (1u << m)) && (held & m) == m) reserved = true;
            if (mask & (1u << held)) expected.set('B' | (held << 8));
            else if ((mask & 1) && !reserved) expected.set('B');
            assert(shortcuts.Pressed(&input) == expected);
            assert(input.queries['B'] == (mask ? 1u : 0u));
        }
    }
}
