// A bar as wide as the DS screen widened to the wide picture (ntr/wide_bar.hpp).
#include <cstdio>
#include <vector>

#include "ntr/wide_bar.hpp"

static int fails = 0;
#define CHECK(c) ((c) ? void() : (void)(std::printf("line %d: %s\n", __LINE__, #c), fails++))

// Which columns of row `y` the pieces and copies cover, in the wide picture.
static std::vector<int> covered(const std::vector<ntr::BarPiece>& p, const ntr::BarCopy* c, int nc, int extra, int y) {
    std::vector<int> on(size_t(256 + 2 * extra), 0);
    const auto add = [&](const ntr::BarPiece& q, int x) {
        if (q.y0 > y || q.y1 <= y) return;
        for (int k = x; k < x + q.x1 - q.x0; k++)
            if (k + extra >= 0 && k + extra < int(on.size())) on[size_t(k + extra)]++;
    };
    for (const auto& q : p) add(q, q.x0 + q.dx);
    for (int i = 0; i < nc; i++) add(p[size_t(c[i].piece)], c[i].x);
    return on;
}

int main() {
    constexpr int extra = 43;
    ntr::BarCopy copy[64];
    {   // eight equal body pieces, a button on each half
        std::vector<ntr::BarPiece> p;
        for (int i = 0; i < 8; i++) p.push_back({i * 32, 163, i * 32 + 32, 192, 3, 100});
        p.push_back({24, 167, 56, 183, 5, 7});
        p.push_back({200, 167, 216, 183, 6, 9});
        int cut = 0;
        const int n = ntr::widen_bar(p.data(), int(p.size()), extra, copy, 64, &cut);
        CHECK(cut == 128);
        CHECK(p[0].dx == -extra && p[3].dx == -extra && p[4].dx == extra && p[7].dx == extra);
        CHECK(p[8].dx == -extra && p[9].dx == extra);  // (a button goes with its half)
        CHECK(n >= 3);
        for (int i = 0; i < n; i++) CHECK(p[size_t(copy[i].piece)].tile == 100);  // (never a button again)
        for (int v : covered(p, copy, n, extra, 188)) CHECK(v > 0);
    }
    {   // a piece across the middle is not cut: the seam is beside it
        std::vector<ntr::BarPiece> p{{0, 163, 64, 192, 1, 1}, {64, 163, 112, 192, 1, 2}, {112, 163, 144, 192, 1, 3},
                                     {144, 163, 200, 192, 1, 4}, {200, 163, 256, 192, 1, 5}};
        int cut = 0;
        const int n = ntr::widen_bar(p.data(), int(p.size()), extra, copy, 64, &cut);
        CHECK(cut == 112 || cut == 144);
        for (const auto& q : p) CHECK(q.dx == (q.x1 <= cut ? -extra : extra));
        for (int v : covered(p, copy, n, extra, 180)) CHECK(v > 0);  // (no repeated piece: the slot by the cut)
    }
    {   // two panels, each its own palette: the left one's end goes right, the left one is the one widened
        std::vector<ntr::BarPiece> p;
        for (int i = 0; i < 4; i++) p.push_back({i * 32, 163, i * 32 + 32, 192, 2, 50});
        p.push_back({124, 163, 128, 192, 2, 51});
        for (int i = 4; i < 8; i++) p.push_back({i * 32, 163, i * 32 + 32, 192, 4, 60});
        int cut = 0;
        const int n = ntr::widen_bar(p.data(), int(p.size()), extra, copy, 64, &cut);
        CHECK(cut == 128 && p[4].dx == extra);
        for (int i = 0; i < n; i++) CHECK(p[size_t(copy[i].piece)].pal == 2);
        for (int v : covered(p, copy, n, extra, 180)) CHECK(v > 0);
    }
    {   // nothing to widen; never more copies than asked
        std::vector<ntr::BarPiece> p{{0, 163, 128, 192, 1, 1}, {128, 163, 256, 192, 1, 1}};
        CHECK(ntr::widen_bar(p.data(), 2, 0, copy, 64) == 0);
        CHECK(ntr::widen_bar(p.data(), 0, extra, copy, 64) == 0);
        std::vector<ntr::BarPiece> q;
        for (int i = 0; i < 32; i++) q.push_back({i * 8, 163, i * 8 + 8, 192, 1, 1});
        CHECK(ntr::widen_bar(q.data(), 32, 200, copy, 5) <= 5);
    }
    std::printf(fails ? "%d failed\n" : "wide bar: all passed\n", fails);
    return fails ? 1 : 0;
}
