// CRT Plus bends the picture like a tube. The shader (screen_filter_glsl.hpp) and the touch must agree on that bend, or
// a tap lands beside what is seen: both are made from the one text below.
#pragma once

#include <algorithm>
#include <cmath>

#include "layout.hpp"

// The picture shown at (x, y) (-1..1 from the screen's centre) is the flat picture's at (x, y) times this. Written so
// that it is C++ and GLSL both; the shader has it word for word (tests/test_screen_filter.cpp).
#define NTR_BEND_FUNCTION \
    float bend_scale(float x, float y, float strength) { return 1.0 + 0.10 * strength * (x * x + y * y); }
#define NTR_BEND_TEXT_(...) #__VA_ARGS__
#define NTR_BEND_TEXT(...) NTR_BEND_TEXT_(__VA_ARGS__)

namespace ntr {

inline NTR_BEND_FUNCTION

// A window point on a screen shown bent in `r` to the point of the flat picture seen there, for to_ds (layout.hpp).
// `bend`: the filter's strength (GlPresenter::screen_bend), 0 not bent. The black corners outside the picture are its
// nearest edge.
inline void bend_point(const Rect& r, float bend, float& x, float& y) {
    if (bend <= 0 || r.w <= 0 || r.h <= 0) return;
    const float cx = (x - r.x) / r.w * 2 - 1, cy = (y - r.y) / r.h * 2 - 1, k = bend_scale(cx, cy, bend);
    x = std::clamp(r.x + (cx * k + 1) * 0.5f * r.w, r.x, std::max(r.x, r.x + r.w - 0.5f));
    y = std::clamp(r.y + (cy * k + 1) * 0.5f * r.h, r.y, std::max(r.y, r.y + r.h - 0.5f));
}

// The other way: where the bent screen shows the flat picture's point, for drawing on top of it.
inline void unbend_point(const Rect& r, float bend, float& x, float& y) {
    if (bend <= 0 || r.w <= 0 || r.h <= 0) return;
    const float cx = (x - r.x) / r.w * 2 - 1, cy = (y - r.y) / r.h * 2 - 1;
    float k = 1;  // (k * bend_scale at k times the point is 1: Newton, from above, so it cannot overshoot)
    for (int i = 0; i < 8; i++) {
        const float s = bend_scale(cx * k, cy * k, bend);
        k -= (k * s - 1) / (3 * s - 2);
    }
    x = r.x + (cx * k + 1) * 0.5f * r.w;
    y = r.y + (cy * k + 1) * 0.5f * r.h;
}

// A box of the flat picture (a button) where the bent screen shows it: its four edges' middles moved.
inline Rect unbend_box(const Rect& r, float bend, const Rect& b) {
    float x0 = b.x, y0 = b.y, x1 = b.x + b.w, y1 = b.y + b.h, mx = (x0 + x1) / 2, my = (y0 + y1) / 2, a = my, c = mx;
    unbend_point(r, bend, x0, a), a = my, unbend_point(r, bend, x1, a);
    unbend_point(r, bend, c, y0), c = mx, unbend_point(r, bend, c, y1);
    return {x0, y0, x1 - x0, y1 - y0};
}

// The same for a DS point of a screen shown at `r` (from_ds's `extra`): the DS point to draw at, for a label.
inline void unbend_ds(const Rect& r, int extra, float bend, float& x, float& y) {
    if (bend <= 0) return;
    float px = 0, py = 0;
    from_ds(r, extra, x, y, px, py);
    unbend_point(r, bend, px, py);
    to_ds_aim(r, extra, px, py, x, y);
}

}  // namespace ntr
