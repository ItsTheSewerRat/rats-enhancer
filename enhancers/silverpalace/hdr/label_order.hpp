// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>

namespace silverpalace::hdr {
struct Surface {
    uint64_t handle = 0;
    uint32_t serial = 0, w = 0, h = 0, fmt = 0;
    bool LabelSize() const {
        return (w == 600 && h == 300) || (w == 300 && h == 154)
            || (w == 164 && h == 154) || (w == 128 && h == 128)
            || (w == 256 && h == 256) || (w == 1600 && h == 600)
            // C_SceneWidgetStyleTable 28, UMG_BillboardItem (T_Navigation_Hud_Observe).
            || (w == 500 && h == 500);
    }
    // Only the scene, depth, UI and world-label views can participate.
    bool UsedView() const { return fmt == 24 || fmt == 21 || fmt == 87 || (fmt == 91 && LabelSize()); }
    bool SameResource(const Surface& rhs) const { return handle && serial == rhs.serial && handle == rhs.handle; }
    bool SameSize(const Surface& rhs) const { return w && h && w == rhs.w && h == rhs.h; }
};
struct Inputs {
    Surface out, t0, t1;
    bool Composite() const {
        return out.fmt == 24 && t0.fmt == 87 && t1.fmt == 24 && out.SameSize(t0) && out.SameSize(t1)
            && out.handle != t1.handle && t0.handle != t1.handle && out.handle != t0.handle;
    }
    bool Label(const Surface& ui) const {
        if (!out.SameSize(ui) || out.fmt != 24 || t0.fmt != 21 || t1.fmt != 91) return false;
        return t1.LabelSize();
    }
};

// Learn the order with untouched frames. Never seed the HUD after Slate starts drawing.
struct Order {
    bool armed = false, world = false, cleared = false, invalid = false, pending = false, copied = false;
    bool World() {
        world = true;
        if (cleared) invalid = true;
        return armed && !invalid;
    }
    bool Clear(bool full) {
        invalid |= cleared || !full;
        cleared = true;
        return pending && !invalid;
    }
    bool Composite(bool same) {
        const bool valid = same && !invalid && cleared && !pending && world;
        *this = {};
        return armed = valid;
    }
};
}
