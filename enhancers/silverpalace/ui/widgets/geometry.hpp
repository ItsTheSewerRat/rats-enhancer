// SPDX-License-Identifier: MIT
#pragma once
#include <cmath>

namespace silverpalace::ui_widgets {
// Invert the accumulated Slate paint transform. Layout position alone
// misses DPI scaling, translations and rotated party portraits.
struct PaintGeometry {
    float width, height, scale, left, top, local_x, local_y;
    float xx, xy, yx, yy, origin_x, origin_y;
    bool Contains(float x, float y) const {
        const float det = xx * yy - xy * yx;
        if (!(width > 0 && height > 0 && width <= 32768 && height <= 32768)
            || !std::isfinite(det) || std::abs(det) < 0.000001f) return false;
        const float dx = x - origin_x, dy = y - origin_y;
        const float u = (dx * yy - dy * yx) / det;
        const float v = (dy * xx - dx * xy) / det;
        return u >= 0 && u < width && v >= 0 && v < height;
    }
};
}
