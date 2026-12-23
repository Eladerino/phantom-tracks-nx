// The RUB! prompt (frontend/src/ph_rub.hpp): the sweep while the buttons are mashed, and that the game's
// own count of the stylus's turns wins the clash with it. Link frozen too: mashing alone starts
// the rubbing, and gets him free.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include "ph_rub.hpp"

static int failures = 0;
#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                                      \
        }                                                                    \
    } while (0)

using namespace ph::rub;

// The game's own count of the stylus's turns (USA func_020b78c4, func_020af3f4), one touch, every second frame a tick.
struct Count {
    int px = 0, py = 0, mx = 0, my = 0, turn = 0, last = -1, held = -1, hits = 0;
    void tick(const ntr::TouchPoint& t) {
        if (!t.on) {
            *this = Count{0, 0, 0, 0, 0, -1, -1, hits};
            return;
        }
        if (held < 0) {
            held = last = 0;
        } else {
            const int dx = t.x - px, dy = t.y - py;
            if (turn > 0x800) last = held;
            if (dx * dx + dy * dy <= 8) {
                turn = 0;
            } else {
                if (mx != 0 && my != 0) {  // (a level or an upright move before: not compared)
                    const double k = 32768.0 / 3.14159265358979;
                    const int a = int(std::lround(std::atan2(double(dx), double(dy)) * k));
                    const int b = int(std::lround(std::atan2(double(mx), double(my)) * k));
                    turn = std::abs(int(int16_t(uint16_t(a - b)))) >> 3;
                }
                mx = dx, my = dy;
            }
            held += 2;
        }
        px = t.x, py = t.y;
        if (turn > 0x800 && last > 0 && last <= held && held < last + 15) hits++;
    }
};

static void test_rub_wins() {
    for (int odd = 0; odd < 2; odd++) {           // (the game's tick on either frame of the two)
        for (const int every : {1, 6, 10, 18}) {  // (held, and mashed: a press every so many frames)
            Rub r;
            Count sweep, level;
            int won = 0;
            for (int f = 0; f < 300; f++) {
                ntr::TouchPoint t = r.step(true, f >= 20 && f % every == 0);  // (the first press a third of a second in)
                if (f % 2 != odd) continue;
                sweep.tick(t);
                t.y = kY;
                level.tick(t);
                if (!won && sweep.hits >= 30) won = f;
            }
            CHECK(won > 0 && won < 170);  // (before the shortest clash's 3 seconds are up)
            CHECK(level.hits == 0);       // (the same sweep kept level never counts)
        }
    }
}

// Link frozen (USA LinkStateDamage::vfunc_1c), a tick of its branch: it asks for a turn of the stylus (the clash's own
// count), without one it is done, and with one it counts down from 15 and goes on to the stylus's angle. `at_start`:
// where the frame is noted for ph::padhooks::frozen(), the branch's start (ph_rub_frozen) or that angle's read.
static int frozen_freed(int every, int odd, bool at_start) {
    Rub r;
    Count turns;
    int left = 15, seen = -100;
    for (int f = 0; f < 300; f++) {
        const ntr::TouchPoint t = r.step(f - seen <= 4, f >= 20 && f % every == 0);  // (frozen()'s own 4 frames)
        if (f % 2 != odd) continue;
        if (at_start) seen = f;
        const int before = turns.hits;
        turns.tick(t);
        if (turns.hits == before) continue;
        if (--left == 0) return f;
        seen = f;
    }
    return 0;
}

static void test_frozen() {
    for (int odd = 0; odd < 2; odd++) {
        for (const int every : {1, 6, 10, 18}) {
            const int freed = frozen_freed(every, odd, true);
            CHECK(freed > 0 && freed < 120);                // (mashing alone gets free, in under 2 seconds)
            CHECK(frozen_freed(every, odd, false) == 0);    // (noted at the angle's read: never, no turn to start it)
        }
    }
}

// Held by an enemy (held_by): the flags the game keeps on Link, only the ones rubbing answers.
static void test_held() {
    uint32_t link = 0x02200000, flags = 0;
    const auto peek = [&](uint32_t a) { return a == kPlayerLink ? link : a == link + kHeldFlags ? flags : 0u; };
    CHECK(!held_by(peek));
    for (const uint32_t f : {kStuckOn, kSandworm, kSwallowed}) {
        flags = f;
        CHECK(held_by(peek));
    }
    for (const uint32_t f : {0x01u, 0x04u, 0x20u, 0x20000u}) {
        flags = f;
        CHECK(!held_by(peek));  // (other holds; the next field)
    }
    flags = kSwallowed, link = 0;
    CHECK(!held_by(peek));  // (no Link: the title)
}

// A Like Like (USA func_ov005_021078d4): his time inside runs a tick at a time, and each tick the stylus's turn counts
// takes 20 more. Mashed, he is out in well under half of it.
static void test_swallowed() {
    for (int odd = 0; odd < 2; odd++) {
        Rub r;
        Count turns;
        int left = 90, out = 0;
        for (int f = 0; f < 300 && !out; f++) {
            const ntr::TouchPoint t = r.step(true, f % 10 == 0);
            if (f % 2 != odd) continue;
            const int before = turns.hits;
            turns.tick(t);
            left -= turns.hits != before ? 20 : 1;
            if (left <= 0) out = f;
        }
        CHECK(out > 0 && out < 60);
    }
}

static void test_rub() {
    Rub r;
    CHECK(!r.step(true, false).on);                     // (no press: no touch)
    int lo = 999, hi = -1;
    for (int i = 0; i < 60; i++) {                       // a press every 10 frames: down the whole time, sweeping
        const ntr::TouchPoint t = r.step(true, i % 10 == 0);
        CHECK(t.on && std::abs(t.y - kY) <= 8);
        lo = std::min(lo, t.x), hi = std::max(hi, t.x);
    }
    CHECK(lo == kX0 && hi == kX1);
    for (int i = 0; i < kHold; i++) r.step(true, false);
    CHECK(!r.step(true, false).on);                     // (the presses stopped: up)
    r.step(true, true);
    CHECK(!r.step(false, true).on);                     // (no prompt: nothing)
}

int main() {
    test_rub();
    test_rub_wins();
    test_frozen();
    test_held();
    test_swallowed();
    if (failures) {
        std::fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    std::printf("test_rub: all passed\n");
    return 0;
}
