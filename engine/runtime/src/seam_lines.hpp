// Seams between polygons drawn above the DS's own resolution (the deko3d renderer's "3D fixes: Seams").
//
// The DS draws every pixel a polygon's edges touch, so two tiles side by side overlap by a pixel and small differences in
// where their corners land never show. A GPU draws the pixels whose centre is inside: where the corners differ by a
// fraction of a pixel (each tile has its own matrix) or one tile's corner lies on another's side, a thin line of what is
// behind shows through. So each opaque polygon's outline is drawn again, a little behind it: it only shows where there is
// nothing as near, which is in those gaps.
//
// And at the edge of a tile the texture coordinate reaches the texture's end, where a repeating texture starts again:
// a hair over, or with smoothing half a texel before, the opposite edge of the tile is picked up. Each polygon keeps to
// the texels it covers, unless the polygon beside it goes on with the same texture: there the smoothing must look past the
// edge, or a floor of one texture shows a hard line at every tile (TileSides).
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace ntr {

// The texels a polygon covers along one axis, first and last, from its texture coordinates (1/16 texel).
struct TexelRange {
    int16_t first = INT16_MIN, last = INT16_MAX;  // (no limit)
};
inline TexelRange texel_range(int lo, int hi) {
    const int first = lo >> 4, last = std::max(first, ((hi + 15) >> 4) - 1);
    // (clamp<int>: MSVC's INT16_MIN/INT16_MAX are short constants, so with an int value the template can't deduce
    // one type and the Windows build fails; naming int makes all three the same type everywhere.)
    return {int16_t(std::clamp<int>(first, INT16_MIN, INT16_MAX)), int16_t(std::clamp<int>(last, INT16_MIN, INT16_MAX))};
}

// The depth (24 bits) of an outline: 1/64 farther than its polygon. Surfaces that meet are nearer than that to each
// other, half a pixel from the edge, unless seen at a very low angle.
inline uint32_t outline_depth(uint32_t z, bool wbuffer) {
    constexpr uint32_t kFar = 0xFFFFFF;
    z = std::min(z, kFar);
    return std::min(z + (wbuffer ? z : kFar - z) / 64 + 0x100, kFar);
}

// How wide an outline is, in pixels of the upscaled picture: at most a quarter of a DS pixel over the edge at 4x.
inline float outline_width(int scale) { return 0.5f + 0.5f * float(scale); }

// What lies along each side of the scene's polygons, found by their corners on the screen, and from it the texels each
// polygon's smoothing may use. clear(), add() every polygon, then beside() and texels().
class TileSides {
public:
    struct Corner {
        int x, y;  // on the screen, 1/16 pixel
        int s, t;  // 1/16 texel
    };
    // Nothing (an outer edge, or a side that meets only part of another), another picture or the same one turned back,
    // or the same texture going on.
    enum class Beside : uint8_t { Nothing, Another, SameGoesOn };

    void clear() {
        sides_.clear();
        polys_.clear();
        std::fill(std::begin(first_), std::end(first_), -1);
    }
    // The next polygon (they are numbered from 0). `texword`: the shader's word for its texture (deko_shaders.cpp).
    void add(uint32_t tex, uint32_t texword, const Corner* c, int n) {
        Poly p{int(sides_.size()), n, texword, {c[0].s, c[0].t}, {c[0].s, c[0].t}};
        int64_t ms = 0, mt = 0;
        for (int i = 0; i < n; i++) {
            p.lo[0] = std::min(p.lo[0], c[i].s), p.hi[0] = std::max(p.hi[0], c[i].s);
            p.lo[1] = std::min(p.lo[1], c[i].t), p.hi[1] = std::max(p.hi[1], c[i].t);
            ms += c[i].s, mt += c[i].t;
        }
        for (int i = 0; i < n; i++) {
            const Corner &a = c[i], &b = c[(i + 1) % n];
            // (which side of a-b the polygon is on in the texture)
            const int64_t in = int64_t(b.s - a.s) * (mt - int64_t(a.t) * n) - int64_t(b.t - a.t) * (ms - int64_t(a.s) * n);
            link({a, b, tex, texword, int(polys_.size()), -1, -1, int8_t((in > 0) - (in < 0)), Beside::Nothing});
        }
        polys_.push_back(p);
    }
    Beside beside(int poly, int side) const { return sides_[size_t(polys_[size_t(poly)].first + side)].beside; }

    // The texels polygon `poly` may use along an axis (0 s, 1 t).
    TexelRange texels(int poly, int axis) const {
        constexpr int kReach = 4;  // (more than any of the filters)
        const Poly& p = polys_[size_t(poly)];
        TexelRange r = texel_range(p.lo[axis], p.hi[axis]);
        if (goes_past(p, axis, p.lo[axis])) r.first -= kReach;
        if (goes_past(p, axis, p.hi[axis])) r.last += kReach;
        return r;
    }

private:
    static constexpr int kNear = 20, kCell = 64, kBuckets = 4096;  // (a corner may land a DS pixel apart)
    struct Side {
        Corner a, b;
        uint32_t tex, texword;
        int poly, next;
        int goes_on_at;  // the side the same texture goes on past, or -1
        int8_t in;
        Beside beside;
    };
    struct Poly {
        int first, n;
        uint32_t texword;
        int lo[2], hi[2];
    };

    static int coord(const Corner& c, int axis) { return axis ? c.t : c.s; }
    // Does the texture go on past the polygon's limit `at`? Where a side lies along it, that side says. Where only a
    // corner touches it, it does if a polygon the texture goes on to at that corner reaches farther, so that the two agree
    // along the side they share.
    bool goes_past(const Poly& p, int axis, int at) const {
        bool along = false, on = false;
        for (int i = 0; i < p.n; i++) {
            const Side& m = sides_[size_t(p.first + i)];
            if (coord(m.a, axis) != at || coord(m.b, axis) != at || !m.in) continue;
            along = true, on |= m.beside == Beside::SameGoesOn;
        }
        if (along) return on;
        const bool upper = at == p.hi[axis];
        for (int i = 0; i < p.n; i++) {
            const Side& m = sides_[size_t(p.first + i)];
            if (m.goes_on_at < 0 || (coord(m.a, axis) != at && coord(m.b, axis) != at)) continue;
            const Side& o = sides_[size_t(m.goes_on_at)];
            const Poly& q = polys_[size_t(o.poly)];
            // (the same place may be another repeat of the texture there)
            const bool turned = touch(m.a, o.b) && touch(m.b, o.a);
            const int there = at + coord(turned ? o.b : o.a, axis) - coord(m.a, axis);
            if (upper ? q.hi[axis] > there : q.lo[axis] < there) return true;
        }
        return false;
    }
    void link(Side m) {
        const int index = int(sides_.size()), mx = (m.a.x + m.b.x) / 2, my = (m.a.y + m.b.y) / 2;
        int seen[4], n = 0;
        for (int k = 0; k < 4; k++) {
            const int h = bucket(cell(mx + (k & 1 ? kNear : -kNear)), cell(my + (k & 2 ? kNear : -kNear)));
            if (std::find(seen, seen + n, h) != seen + n) continue;
            seen[n++] = h;
            for (int i = first_[h]; i >= 0; i = sides_[size_t(i)].next) {
                Side& o = sides_[size_t(i)];
                if (o.poly == m.poly) continue;
                const bool straight = touch(m.a, o.a) && touch(m.b, o.b), turned = touch(m.a, o.b) && touch(m.b, o.a);
                if (!straight && !turned) continue;
                const bool on = (straight && goes_on(m, o, o.a, o.b, -o.in)) || (turned && goes_on(m, o, o.b, o.a, o.in));
                const Beside b = on ? Beside::SameGoesOn : Beside::Another;
                if (on) m.goes_on_at = i, o.goes_on_at = index;
                m.beside = std::max(m.beside, b), o.beside = std::max(o.beside, b);
            }
        }
        const int h = bucket(cell(mx), cell(my));
        m.next = first_[h];
        sides_.push_back(m);
        first_[h] = index;
    }
    static int cell(int v) { return (v + 0x10000) / kCell; }
    static int bucket(int x, int y) { return int((uint32_t(x) * 73u + uint32_t(y) * 19349u) % kBuckets); }
    static bool touch(const Corner& a, const Corner& b) { return std::abs(a.x - b.x) <= kNear && std::abs(a.y - b.y) <= kNear; }
    // How far apart two coordinates are the same texel: the texture's size, twice it where every other one is flipped, 0
    // for never.
    static int period(uint32_t texword, int axis) {
        if (!(texword & (0x4000u << axis))) return 0;
        const int size = 8 << ((texword >> (8 + 3 * axis)) & 7);
        return (size * 16) << (texword & (0x10000u << axis) ? 1 : 0);
    }
    static bool same(int a, int b, int period) { return period ? (a - b) % period == 0 : a == b; }
    static bool goes_on(const Side& m, const Side& o, const Corner& oa, const Corner& ob, int in) {
        if (!m.texword || m.tex != o.tex || m.texword != o.texword || !m.in || m.in != in) return false;
        const int ps = period(m.texword, 0), pt = period(m.texword, 1);
        return same(m.a.s, oa.s, ps) && same(m.a.t, oa.t, pt) && same(m.b.s, ob.s, ps) && same(m.b.t, ob.t, pt);
    }

    std::vector<Side> sides_;
    std::vector<Poly> polys_;
    int first_[kBuckets];
};

}  // namespace ntr
