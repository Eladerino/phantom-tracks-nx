// The seam fixes' arithmetic (runtime/src/seam_lines.hpp).
#include <cstdio>

#include "seam_lines.hpp"

static int failures = 0;
#define CHECK(cond) \
    do { \
        if (!(cond)) std::fprintf(stderr, "%d: CHECK failed: %s\n", __LINE__, #cond), failures++; \
    } while (0)

int main() {
    using namespace ntr;
    CHECK(texel_range(0, 16 * 16).first == 0 && texel_range(0, 16 * 16).last == 15);        // a whole 16 texel tile
    CHECK(texel_range(-16 * 16, 0).first == -16 && texel_range(-16 * 16, 0).last == -1);    // one to the left
    CHECK(texel_range(8, 24).first == 0 && texel_range(8, 24).last == 1);                   // half texels are covered
    CHECK(texel_range(256, 256).first == 16 && texel_range(256, 256).last == 16);           // one point
    for (const uint32_t z : {0u, 0x1000u, 0x800000u, 0xFF0000u}) {
        CHECK(outline_depth(z, true) > z && outline_depth(z, true) <= 0xFFFFFF);
        CHECK(outline_depth(z, false) > z && outline_depth(z, false) <= 0xFFFFFF);
    }
    CHECK(outline_depth(0xFFFFFF, true) == 0xFFFFFF && outline_depth(0xFFFFFFFF, false) == 0xFFFFFF);
    CHECK(outline_width(1) == 1.0f && outline_width(4) == 2.5f);

    // Tiles of a 16x16 repeating texture, 32 pixels wide: what the first one's right side meets, and the texels it keeps.
    using B = TileSides::Beside;
    const uint32_t word = 1 << 8 | 1 << 11 | 0xC000 | 1 << 18;
    struct Got {
        B right;
        int first, last;
        bool operator==(const Got&) const = default;
    };
    const auto beside = [&](uint32_t texword, int s0, int s1, int t, uint32_t tex, int moved) {
        TileSides sides;
        sides.clear();
        const int l = 512, m = 1024 + moved, r = 1536;
        const TileSides::Corner a[4] = {{l, 0, 0, 0}, {1024, 0, 256, 0}, {1024, 512, 256, 256}, {l, 512, 0, 256}};
        const TileSides::Corner b[4] = {{m, 0, s0, t}, {r, 0, s1, t}, {r, 512, s1, 256 + t}, {m, 512, s0, 256 + t}};
        sides.add(5, texword, a, 4);
        sides.add(tex, texword, b, 4);
        CHECK(sides.beside(0, 3) == B::Nothing && sides.beside(0, 1) == sides.beside(1, 3));
        CHECK(sides.texels(0, 1).first == 0 && sides.texels(0, 1).last == 15);
        const TexelRange s = sides.texels(0, 0);
        return Got{sides.beside(0, 1), s.first, s.last};
    };
    const Got on{B::SameGoesOn, 0, 19}, stop{B::Another, 0, 15}, alone{B::Nothing, 0, 15};
    CHECK(beside(word, 0, 256, 0, 5, 0) == on);       // the same tile again
    CHECK(beside(word, 256, 512, 0, 5, 15) == on);    // its next repeat, a pixel off
    CHECK(beside(word, 256, 0, 0, 5, 0) == stop);     // turned back
    CHECK(beside(word, 0, 256, 64, 5, 0) == stop);    // shifted along the side
    CHECK(beside(word, 0, 256, 0, 6, 0) == stop);     // another texture
    CHECK(beside(word, 0, 256, 0, 5, 64) == alone);   // not touching
    CHECK(beside(word & ~0x4000u, 0, 256, 0, 5, 0) == stop && beside(word & ~0x4000u, 256, 512, 0, 5, 0) == on);
    CHECK(beside(word | 0x10000, 0, 256, 0, 5, 0) == stop && beside(word | 0x10000, 256, 512, 0, 5, 0) == on);
    {
        // Half a tile each, split along the diagonal: a corner of the first touches the last row, where the second one's
        // side ends for good, so both stop there.
        TileSides sides;
        sides.clear();
        const TileSides::Corner a[3] = {{0, 0, 0, 0}, {512, 0, 256, 0}, {0, 512, 0, 256}};
        const TileSides::Corner b[3] = {{512, 0, 256, 0}, {512, 512, 256, 256}, {0, 512, 0, 256}};
        sides.add(5, word, a, 3);
        sides.add(5, word, b, 3);
        CHECK(sides.beside(0, 1) == B::SameGoesOn && sides.beside(0, 0) == B::Nothing);
        for (int i = 0; i < 2; i++) CHECK(sides.texels(i, 1).first == 0 && sides.texels(i, 1).last == 15);
        // The second one reaching farther down: there it goes on.
        const TileSides::Corner c[3] = {{512, 0, 256, 0}, {512, 1024, 256, 512}, {0, 512, 0, 256}};
        sides.clear();
        sides.add(5, word, a, 3);
        sides.add(5, word, c, 3);
        CHECK(sides.texels(0, 1).first == 0 && sides.texels(0, 1).last == 19 && sides.texels(1, 1).last == 31);
    }
    if (failures) return 1;
    std::puts("all tests passed");
    return 0;
}
