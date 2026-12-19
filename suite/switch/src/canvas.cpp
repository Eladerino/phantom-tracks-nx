#include "canvas.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <utility>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "stb_truetype.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace gateway {
namespace {

Colour mix(Colour a, Colour b, float t) {
    const auto m = [t](uint8_t x, uint8_t y) { return uint8_t(float(x) + (float(y) - float(x)) * t); };
    return {m(a.r, b.r), m(a.g, b.g), m(a.b, b.b)};
}

// How far (px) a point is outside a round-cornered box (negative: inside).
float outside(float px, float py, float x, float y, float w, float h, float r) {
    const float qx = std::abs(px - (x + w / 2)) - w / 2 + r, qy = std::abs(py - (y + h / 2)) - h / 2 + r;
    return std::hypot(std::max(qx, 0.0f), std::max(qy, 0.0f)) + std::min(std::max(qx, qy), 0.0f) - r;
}

bool read_file(const std::string& path, std::vector<uint8_t>& out) {
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    std::fseek(f, 0, SEEK_END);
    out.resize(size_t(std::max(0L, std::ftell(f))));
    std::fseek(f, 0, SEEK_SET);
    const bool ok = !out.empty() && std::fread(out.data(), 1, out.size(), f) == out.size();
    std::fclose(f);
    return ok;
}

uint32_t next_code(const std::string& s, size_t& i) {  // (UTF-8)
    const uint8_t c = uint8_t(s[i++]);
    int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    uint32_t code = more == 3 ? c & 7 : more == 2 ? c & 15 : more == 1 ? c & 31 : c;
    while (more-- > 0 && i < s.size()) code = code << 6 | (uint8_t(s[i++]) & 63);
    return code;
}

}  // namespace

bool Picture::load(const std::string& path) {  // (the format: qoiformat.org)
    w = h = 0, px.clear();
    std::vector<uint8_t> in;
    if (!read_file(path, in) || in.size() < 22 || std::memcmp(in.data(), "qoif", 4) != 0) return false;
    const auto be = [&](size_t i) { return int(uint32_t(in[i]) << 24 | uint32_t(in[i + 1]) << 16 | uint32_t(in[i + 2]) << 8 | in[i + 3]); };
    const int pw = be(4), ph = be(8);
    if (pw <= 0 || ph <= 0 || pw > 4096 || ph > 4096) return false;
    std::vector<uint32_t> out(size_t(pw) * size_t(ph));
    uint8_t c[4] = {0, 0, 0, 255};
    uint32_t seen[64] = {}, p = 0xFF000000u;
    size_t at = 14;
    for (size_t i = 0; i < out.size();) {
        if (at + 5 > in.size()) return false;  // (every picture ends in eight more bytes)
        const uint8_t b = in[at++];
        size_t run = 1;
        if (b == 0xFE || b == 0xFF) {
            for (int k = 0; k < (b == 0xFF ? 4 : 3); k++) c[k] = in[at++];
        } else if (b >> 6 == 0) {
            std::memcpy(c, &seen[b], 4);
        } else if (b >> 6 == 1) {
            c[0] = uint8_t(c[0] + (b >> 4 & 3) - 2), c[1] = uint8_t(c[1] + (b >> 2 & 3) - 2), c[2] = uint8_t(c[2] + (b & 3) - 2);
        } else if (b >> 6 == 2) {
            const int g = (b & 63) - 32, d = in[at++];
            c[0] = uint8_t(c[0] + g - 8 + (d >> 4)), c[1] = uint8_t(c[1] + g), c[2] = uint8_t(c[2] + g - 8 + (d & 15));
        } else {
            run = size_t(b & 63) + 1;
        }
        std::memcpy(&p, c, 4);
        seen[(c[0] * 3 + c[1] * 5 + c[2] * 7 + c[3] * 11) % 64] = p;
        for (; run && i < out.size(); run--) out[i++] = p;
    }
    w = pw, h = ph, px = std::move(out);
    return true;
}

bool Canvas::load_font(const std::string& path) {
    const bool ok = read_file(path, font_);
    info_.resize(sizeof(stbtt_fontinfo));
    if (!ok || !stbtt_InitFont(reinterpret_cast<stbtt_fontinfo*>(info_.data()), font_.data(), 0)) return font_.clear(), false;
    return true;
}

void Canvas::blend(int x, int y, Colour c, float cover) {
    if (x < 0 || y < 0 || x >= W || y >= H || cover <= 0) return;
    const uint32_t a = uint32_t(std::min(cover, 1.0f) * float(c.a) + 0.5f);
    uint32_t& p = px_[size_t(y) * W + size_t(x)];
    const auto m = [a](uint32_t d, uint32_t s) { return (d * (255 - a) + s * a + 127) / 255; };
    p = m(p & 255, c.r) | m(p >> 8 & 255, c.g) << 8 | m(p >> 16 & 255, c.b) << 16 | 0xFF000000u;
}

void Canvas::gradient(Colour top, Colour bottom) {
    for (int y = 0; y < H; y++) {
        const Colour c = mix(top, bottom, float(y) / float(H - 1));
        std::fill_n(px_.begin() + y * W, W, 0xFF000000u | uint32_t(c.b) << 16 | uint32_t(c.g) << 8 | c.r);
    }
}

void Canvas::box(float x, float y, float w, float h, float r, Colour c) {
    r = std::min(r, std::min(w, h) / 2);
    for (int j = std::max(0, int(y) - 1); j < std::min(H, int(y + h) + 2); j++)
        for (int i = std::max(0, int(x) - 1); i < std::min(W, int(x + w) + 2); i++)
            blend(i, j, c, 0.5f - outside(float(i) + 0.5f, float(j) + 0.5f, x, y, w, h, r));
}

void Canvas::frame(float x, float y, float w, float h, float r, float t, Colour c) {
    for (int j = std::max(0, int(y) - 1); j < std::min(H, int(y + h) + 2); j++)
        for (int i = std::max(0, int(x) - 1); i < std::min(W, int(x + w) + 2); i++) {
            const float d = outside(float(i) + 0.5f, float(j) + 0.5f, x, y, w, h, r);
            blend(i, j, c, std::clamp(0.5f - d, 0.0f, 1.0f) * std::clamp(0.5f + d + t, 0.0f, 1.0f));
        }
}

void Canvas::scene(const Picture& p, float centre, float at, float x0, float x1, float light) {
    const uint32_t k = uint32_t(std::clamp(light, 0.0f, 1.0f) * 256);
    const int dx = int(std::lround(at - centre));
    for (int y = 0; y < H; y++) {
        const float lean = (float(H) / 2 - float(y)) * kSlant;
        const int a = std::clamp(int(std::lround(x0 + lean)), 0, W), b = std::clamp(int(std::lround(x1 + lean)), a, W);
        uint32_t* out = px_.data() + size_t(y) * W;
        if (y >= p.h || p.w <= 0) {
            std::fill(out + a, out + b, 0xFF000000u);
            continue;
        }
        const uint32_t* in = p.px.data() + size_t(y) * size_t(p.w);
        const int l = std::clamp(dx, a, b), r = std::clamp(dx + p.w, l, b);  // (past the picture: its edge column)
        const auto lit = [k](uint32_t c) {
            return 0xFF000000u | (((c & 0xFF00FFu) * k >> 8) & 0xFF00FFu) | (((c & 0xFF00u) * k >> 8) & 0xFF00u);
        };
        std::fill(out + a, out + l, lit(in[0]));
        for (int x = l; x < r; x++) out[x] = lit(in[x - dx]);
        std::fill(out + r, out + b, lit(in[p.w - 1]));
    }
}

void Canvas::cover(const Picture& p, float x0, float x1, float light) {
    if (p.w <= 0 || p.h <= 0 || int(p.px.size()) < p.w * p.h) return;
    const float scale = std::max((x1 - x0) / float(p.w), float(H) / float(p.h));
    const float ox = (x0 + x1) / 2 - float(p.w) * scale / 2, oy = float(H) / 2 - float(p.h) * scale / 2;
    // Bilinear, on pixel centres: today's Switch resume picture is only
    // 256x192, so nearest-neighbour showed every block. This cannot invent
    // detail the capture never had, but it stops throwing away the edges.
    for (int y = 0; y < H; y++) {
        const float lean = (float(H) / 2 - float(y)) * kSlant;
        const int a = std::clamp(int(std::lround(x0 + lean)), 0, W), b = std::clamp(int(std::lround(x1 + lean)), a, W);
        const float fv = std::clamp((float(y) + 0.5f - oy) / scale - 0.5f, 0.0f, float(p.h - 1));
        const int v0 = int(fv), v1 = std::min(v0 + 1, p.h - 1);
        const float ty = fv - float(v0);
        for (int x = a; x < b; x++) {
            const float fu = std::clamp((float(x) + 0.5f - ox) / scale - 0.5f, 0.0f, float(p.w - 1));
            const int u0 = int(fu), u1 = std::min(u0 + 1, p.w - 1);
            const float tx = fu - float(u0);
            float sum[3] = {};
            const int us[2] = {u0, u1}, vs[2] = {v0, v1};
            const float wx[2] = {1 - tx, tx}, wy[2] = {1 - ty, ty};
            for (int j = 0; j < 2; j++)
                for (int i = 0; i < 2; i++) {
                    const uint32_t c = p.px[size_t(vs[j]) * size_t(p.w) + size_t(us[i])];
                    const float w = wx[i] * wy[j];
                    sum[0] += float(c & 255) * w, sum[1] += float(c >> 8 & 255) * w, sum[2] += float(c >> 16 & 255) * w;
                }
            blend(x, y, {uint8_t(std::lround(sum[0] * light)), uint8_t(std::lround(sum[1] * light)),
                         uint8_t(std::lround(sum[2] * light))}, 1.0f);
        }
    }
}

void Canvas::sprite(const Picture& p, float x, float y, float scale, float light, int align) {
    if (p.w < 2 || p.h < 2) return;
    x -= align ? float(p.w) * scale / 2 : 0;
    for (int j = int(y); j < int(y + float(p.h) * scale) + 1; j++)
        for (int i = int(x); i < int(x + float(p.w) * scale) + 1; i++) {
            const float u = (float(i) + 0.5f - x) / scale - 0.5f, v = (float(j) + 0.5f - y) / scale - 0.5f;
            if (u < 0 || v < 0 || u >= float(p.w - 1) || v >= float(p.h - 1)) continue;
            const int a = int(u), b = int(v);
            const float fu = u - float(a), fv = v - float(b);
            float sum[4] = {};  // (colours weighed by how solid they are)
            for (int k = 0; k < 4; k++) {
                const uint32_t c = p.px[size_t(b + k / 2) * size_t(p.w) + size_t(a + k % 2)];
                const float w = (k % 2 ? fu : 1 - fu) * (k / 2 ? fv : 1 - fv) * float(c >> 24) / 255;
                sum[0] += w * float(c & 255), sum[1] += w * float(c >> 8 & 255), sum[2] += w * float(c >> 16 & 255), sum[3] += w;
            }
            if (sum[3] <= 0) continue;
            const float q = light / sum[3];
            blend(i, j, {uint8_t(sum[0] * q), uint8_t(sum[1] * q), uint8_t(sum[2] * q)}, sum[3]);
        }
}

void Canvas::slash(float x, float thick, Colour c) {
    for (int y = 0; y < H; y++) {
        const float at = x + (float(H) / 2 - float(y) - 0.5f) * kSlant;
        for (int i = int(at - thick) - 1; i <= int(at + thick) + 1; i++)
            blend(i, y, c, std::clamp(thick / 2 + 0.5f - std::abs(float(i) + 0.5f - at), 0.0f, 1.0f));
    }
}

void Canvas::glow(float x, float y, float radius, Colour c) {
    for (int j = int(y - radius); j <= int(y + radius); j++)
        for (int i = int(x - radius); i <= int(x + radius); i++) {
            const float d = std::hypot(float(i) + 0.5f - x, float(j) + 0.5f - y) / radius;
            if (d < 1) blend(i, j, c, (1 - d) * (1 - d));
        }
}

void Canvas::shade(float y0, float y1, Colour c, float from, float to) {
    for (int y = std::max(0, int(y0)); y < std::min(H, int(y1)); y++) {
        const float cover = from + (to - from) * (float(y) - y0) / (y1 - y0);
        for (int x = 0; x < W; x++) blend(x, y, c, cover);
    }
}

const Canvas::Glyph& Canvas::glyph(int size, uint32_t code) {
    const auto [it, fresh] = glyphs_.try_emplace({size, code});
    Glyph& g = it->second;
    if (!fresh || font_.empty()) return g;
    const auto* info = reinterpret_cast<const stbtt_fontinfo*>(info_.data());
    const float scale = stbtt_ScaleForPixelHeight(info, float(size));
    int advance = 0, bearing = 0;
    stbtt_GetCodepointHMetrics(info, int(code), &advance, &bearing);
    g.advance = float(advance) * scale;
    if (uint8_t* bits = stbtt_GetCodepointBitmap(info, scale, scale, int(code), &g.w, &g.h, &g.x, &g.y)) {
        g.a.assign(bits, bits + size_t(g.w) * size_t(g.h));
        stbtt_FreeBitmap(bits, nullptr);
    }
    return g;
}

float Canvas::width(float size, const std::string& s) {
    float w = 0;
    for (size_t i = 0; i < s.size();) w += glyph(int(size), next_code(s, i)).advance;
    return w;
}

float Canvas::text(float x, float y, float size, const std::string& s, Colour c, int align) {
    const float w = width(size, s);
    x -= align == 2 ? w : align == 1 ? w / 2 : 0;
    for (size_t i = 0; i < s.size();) {
        const Glyph& g = glyph(int(size), next_code(s, i));
        const int gx = int(std::lround(x)) + g.x, gy = int(std::lround(y)) + g.y;
        for (int v = 0; v < g.h; v++)
            for (int u = 0; u < g.w; u++)
                if (const uint8_t a = g.a[size_t(v) * size_t(g.w) + size_t(u)]) blend(gx + u, gy + v, c, float(a) / 255.0f);
        x += g.advance;
    }
    return w;
}

}  // namespace gateway
