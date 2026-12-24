// fast_core_mask (frontend/src/fast_cores.hpp): which of a phone's cores the game thread keeps to.
#include <cstdint>
#include <cstdio>

#include "fast_cores.hpp"

static int failures = 0;
#define CHECK(cond)                                                                       \
    do {                                                                                  \
        if (!(cond)) {                                                                    \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                                                   \
        }                                                                                 \
    } while (0)

int main() {
    using ntr::fast_core_mask;
    // Moto G Stylus 2025: four small, four big.
    CHECK(fast_core_mask({405, 405, 405, 405, 1024, 1024, 1024, 1024}) == 0xF0);
    // Three kinds: only the smallest are left out.
    CHECK(fast_core_mask({160, 160, 160, 160, 700, 700, 700, 700, 1024}) == 0x1F0);
    // The big ones first.
    CHECK(fast_core_mask({1024, 1024, 300, 300, 300, 300, 300, 300}) == 0x3);
    // Highest clocks instead (kHz).
    CHECK(fast_core_mask({1804800, 1804800, 2803200, 2803200}) == 0xC);
    // Alike, or nearly: every core.
    CHECK(fast_core_mask({1024, 1024, 1024, 1024}) == 0);
    CHECK(fast_core_mask({800, 800, 1024, 1024}) == 0);
    // One fast core alone would be shared with everything else: every core.
    CHECK(fast_core_mask({300, 300, 300, 1024}) == 0);
    // Not known: left out, and never taken for the slowest.
    CHECK(fast_core_mask({400, 0, 1024, 1024}) == 0xC);
    CHECK(fast_core_mask({0, 0, 1024, 1024}) == 0);
    CHECK(fast_core_mask({0, 0}) == 0);
    CHECK(fast_core_mask({}) == 0);
    if (failures == 0) std::printf("fast_cores: all passed\n");
    return failures ? 1 : 0;
}
