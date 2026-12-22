#undef NDEBUG  // (a Release test must still run the assertions)
#include <cassert>
#include <cmath>
#include <string>

#include "screen_bend.hpp"
#include "screen_filter.hpp"

// CRT Plus's bend: a touch lands on what the shader shows there, and what is drawn on top goes where it is seen.
static void test_bend() {
    // The shader has the touch's own function, and bends the picture with it and nothing else.
    for (const bool es : {false, true}) {
        const std::string s = ntr::screen_filter_glsl(ntr::ScreenFilter::CrtPlus, es);
        assert(s.find(NTR_BEND_TEXT(NTR_BEND_FUNCTION)) != std::string::npos);
        assert(s.find("vec2 cc = luv * 2.0 - 1.0;") != std::string::npos);
        assert(s.find("cc *= bend_scale(cc.x, cc.y, strength);") != std::string::npos);
        assert(s.find("vec2 uv = cc * 0.5 + 0.5;") != std::string::npos);
        assert(s.find("float strength = uOpts.x;") != std::string::npos);
        size_t uses = 0;
        for (size_t at = 0; (at = s.find("cc *= ", at)) != std::string::npos; at++) uses++;
        assert(uses == 1);
        // No other filter moves the picture.
        for (int i = 1; i < ntr::kScreenFilterCount; i++)
            if (ntr::ScreenFilter(i) != ntr::ScreenFilter::CrtPlus)
                assert(ntr::screen_filter_glsl(ntr::ScreenFilter(i), es).find("bend_scale") == std::string::npos);
    }
    const ntr::Rect r{420, 0, 1440, 1080};
    for (const float strength : {0.0f, 0.5f, 1.0f})
        for (int iy = 0; iy <= 16; iy++)
            for (int ix = 0; ix <= 16; ix++) {  // (corners, edges and the centre among them)
                const float u = float(ix) / 16, v = float(iy) / 16;
                // The shader's main(), step by step.
                float cx = u * 2 - 1, cy = v * 2 - 1;
                const float r2 = cx * cx + cy * cy;
                cx *= 1.0f + 0.10f * strength * r2, cy *= 1.0f + 0.10f * strength * r2;
                const float su = cx * 0.5f + 0.5f, sv = cy * 0.5f + 0.5f;
                const bool black = su < 0 || su > 1 || sv < 0 || sv > 1;
                float x = r.x + u * r.w, y = r.y + v * r.h;
                const float wx = x, wy = y;
                ntr::bend_point(r, strength, x, y);
                if (strength == 0) assert(x == wx && y == wy);  // (not bent: not touched at all)
                if (!black) {
                    assert(std::fabs(x - (r.x + su * r.w)) <= 0.51f && std::fabs(y - (r.y + sv * r.h)) <= 0.51f);
                    float bx = r.x + su * r.w, by = r.y + sv * r.h;  // and back
                    ntr::unbend_point(r, strength, bx, by);
                    assert(std::fabs(bx - wx) < 0.05f && std::fabs(by - wy) < 0.05f);
                } else {  // the black corners: the nearest edge
                    assert(r.contains(x, y));
                }
            }
    // Spirit Tracks' Menu button as reported: seen at (1641, 925) on a 2280x1080 phone, with a press there on Link.
    int tx = 0, ty = 0;
    float x = 1641, y = 925;
    ntr::to_ds(r, 0, x, y, tx, ty);
    assert(ty < 168);
    ntr::bend_point(r, 1.0f, x, y);
    ntr::to_ds(r, 0, x, y, tx, ty);
    assert(ty > 170 && tx > 220);
    // A label's DS point, and a button's box: seen where a touch on them lands.
    float dx = 230, dy = 180, px = 0, py = 0;
    ntr::unbend_ds(r, 0, 1.0f, dx, dy);
    ntr::from_ds(r, 0, dx, dy, px, py);
    ntr::bend_point(r, 1.0f, px, py);
    ntr::to_ds_aim(r, 0, px, py, dx, dy);
    assert(std::fabs(dx - 230) < 0.05f && std::fabs(dy - 180) < 0.05f);
    const ntr::Rect b = ntr::unbend_box(r, 0.0f, {500, 200, 300, 100});
    assert(b.x == 500 && b.y == 200 && b.w == 300 && b.h == 100);
}

int main() {
    test_bend();
    static_assert(ntr::kScreenFilterCount == 11, "None + 10 GLSL screen filters");
    assert(ntr::screen_filter_fragment_source(ntr::ScreenFilter::None) == nullptr);
    assert(ntr::screen_filter_glsl(ntr::ScreenFilter::None, false).empty());
    assert(!ntr::screen_filter_has_strength(ntr::ScreenFilter::None));
    assert(!ntr::screen_filter_has_strength(ntr::ScreenFilter::Sharp));
    assert(ntr::screen_filter_has_strength(ntr::ScreenFilter::Crt));

    for (int i = 1; i < ntr::kScreenFilterCount; ++i) {
        const auto f = ntr::ScreenFilter(i);
        const std::string desktop = ntr::screen_filter_glsl(f, false);
        const std::string gles = ntr::screen_filter_glsl(f, true);
        assert(!desktop.empty() && !gles.empty());
        assert(desktop.find("#version 330 core") == 0);
        assert(gles.find("#version 300 es") == 0);
        assert(gles.find("precision highp float;") != std::string::npos);
        assert(gles.find("precision highp sampler2DArray;") != std::string::npos);
        // Adreno 5xx driver rule: no integer shift operators in shaders.
        assert(desktop.find("<<") == std::string::npos && desktop.find(">>") == std::string::npos);
        assert(std::string(ntr::screen_filter_name(f)) != "?");
        assert(!std::string(ntr::screen_filter_help(f)).empty());
        assert(ntr::parse_screen_filter(ntr::screen_filter_key(f)) == f);
        assert(ntr::parse_screen_filter(std::to_string(i)) == f);
    }

    assert(ntr::parse_screen_filter("") == ntr::ScreenFilter::None);
    assert(ntr::parse_screen_filter("LCD Grid + Handheld Color") == ntr::ScreenFilter::LcdGridHandheldColor);
    assert(ntr::parse_screen_filter("crt-plus") == ntr::ScreenFilter::CrtPlus);
    return 0;
}
