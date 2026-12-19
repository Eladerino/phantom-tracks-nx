// A small software canvas (RGBA8, 1280x720): pictures, boxes and text, for the gateway's screens. Plain
// C++, so the screens can be drawn and looked at on a PC (tests/preview.cpp).
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace gateway {

struct Colour {
    uint8_t r, g, b, a = 255;
};

struct Picture {
    int w = 0, h = 0;
    std::vector<uint32_t> px;  // (RGBA8)
    bool load(const std::string& path);  // a QOI file
};

class Canvas {
public:
    static constexpr int W = 1280, H = 720;
    Canvas() : px_(size_t(W) * H) {}
    bool load_font(const std::string& path);

    void gradient(Colour top, Colour bottom);                              // the whole screen
    void box(float x, float y, float w, float h, float radius, Colour c);  // round corners, smooth edges
    void frame(float x, float y, float w, float h, float radius, float thick, Colour c);
    // A picture behind everything, its column `centre` at x `at`, between two slanted edges: x0 and x1 are where they
    // cross the middle of the screen, kSlant how far they lean (px to the right, a px up). light: 0 black, 1 as it is.
    static constexpr float kSlant = 0.16f;
    void scene(const Picture& p, float centre, float at, float x0, float x1, float light);
    // A picture with see-through parts, scaled, its left edge (align 1: its centre) at x and its top at y.
    void sprite(const Picture& p, float x, float y, float scale, float light, int align = 0);
    // A picture of any size covering between two slanted edges, cropped in the middle. light: 0 black, 1 as it is.
    void cover(const Picture& p, float x0, float x1, float light);
    void slash(float x, float thick, Colour c);                            // such an edge, as a line
    void glow(float x, float y, float radius, Colour c);                   // a soft round light, brightest in the middle
    void shade(float y0, float y1, Colour c, float from, float to);        // full-width, its strength from y0 to y1
    // y is the baseline. align: 0 left, 1 centre, 2 right of x. Returns the width.
    float text(float x, float y, float size, const std::string& s, Colour c, int align = 0);
    float width(float size, const std::string& s);

    const uint32_t* pixels() const { return px_.data(); }

private:
    struct Glyph {
        std::vector<uint8_t> a;
        int w = 0, h = 0, x = 0, y = 0;
        float advance = 0;
    };
    void blend(int x, int y, Colour c, float cover);
    const Glyph& glyph(int size, uint32_t code);

    std::vector<uint32_t> px_;
    std::vector<uint8_t> font_;
    std::vector<uint8_t> info_;  // (stbtt_fontinfo)
    std::map<std::pair<int, uint32_t>, Glyph> glyphs_;
};

}  // namespace gateway
