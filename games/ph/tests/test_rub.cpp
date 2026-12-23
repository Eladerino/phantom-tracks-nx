// The RUB! prompt (frontend/src/ph_rub.hpp): the sweep while the buttons are mashed, and that the game's
// own count of the stylus's turns wins the clash with it. The frozen escape too (LinkStateDamage rubbing
// to get free): what its site takes of the stylus, and that the same sweep answers it.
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

// The frozen escape's own take of the stylus. Its site (USA LinkStateDamage::vfunc_1c, azee/hooks.txt)
// holds one thing: the angle the stylus moved at on the screen (r0 there, a whole turn 0x10000), the
// angle the free camera's hook at that same site adjusts. So what the frozen state can count is how
// that angle changes from one move to the next — the same family the clash's Count above counts turns
// of. This model adds up the whole angle change between successive moves, ticked as the game ticks.
struct AngleTravel {
    int px = 0, py = 0, prev = 0;
    bool have = false, have_angle = false;
    long travel = 0;  // angle changed, in 0x10000ths of a turn (0x8000: a half turn, a rub's reversal)
    void tick(const ntr::TouchPoint& t) {
        if (!t.on) {
            have = have_angle = false;
            return;
        }
        if (have) {
            const int dx = t.x - px, dy = t.y - py;
            if (dx * dx + dy * dy > 8) {  // (a move too small to have an angle: as the game's count)
                const double k = 32768.0 / 3.14159265358979;
                const int a = int(std::lround(std::atan2(double(dx), double(dy)) * k));
                if (have_angle) travel += std::abs(int(int16_t(uint16_t(a - prev))));
                prev = a, have_angle = true;
            }
        }
        px = t.x, py = t.y, have = true;
    }
};

// (1) What the frozen state counts, the sweep answers as it stands: through the game's own turn
// count (the clash's model, on the frozen state's own input) and through the angle's whole travel,
// mashing frees Link well inside a clash's shortest time. What does not answer it: a stylus held
// still (no move, no angle) and one dragged one way (an angle that never changes).
static void test_frozen_counts() {
    for (int odd = 0; odd < 2; odd++) {           // (the game's tick on either frame of the two)
        for (const int every : {1, 6, 10, 18}) {  // (held, and mashed: a press every so many frames)
            Rub r;
            Count turns;
            AngleTravel angles;
            int freed = 0;
            for (int f = 0; f < 300; f++) {
                const ntr::TouchPoint t = r.step(true, f >= 20 && f % every == 0);
                if (f % 2 != odd) continue;
                turns.tick(t);
                angles.tick(t);
                if (!freed && angles.travel >= 8 * 0x8000) freed = f;  // (eight reversals of the stylus)
            }
            CHECK(turns.hits >= 30);              // (the clash's winning count, reached the same way)
            CHECK(freed > 0 && freed < 170);      // (the angle swung back and forth, in good time)
        }
    }
    Count turns;
    AngleTravel still, oneway;
    for (int f = 0; f < 300; f++) {
        if (f % 2) continue;
        turns.tick({true, 128, kY});              // (held still in the middle of the sweep's own span)
        still.tick({true, 128, kY});
        oneway.tick({true, 20 + (f / 2) % 200, kY});  // (dragged one way, level: its angle never changes)
    }
    CHECK(turns.hits == 0);
    CHECK(still.travel == 0);
    CHECK(oneway.travel == 0);
}

// (2) Where the stylus is cannot enter into it: the frozen site takes the angle alone, and an angle
// is made of one move's difference from the last point, never of the points themselves. The same
// sweep picked up and set down anywhere on the screen reads exactly the same to both counts.
static void test_frozen_position() {
    const int offs[][2] = {{0, 0}, {40, -30}, {-86, -60}, {-30, 45}, {13, 7}};
    int want_hits = -1;
    long want_travel = -1;
    for (const auto& o : offs) {
        Rub r;
        Count turns;
        AngleTravel angles;
        for (int f = 0; f < 300; f++) {
            ntr::TouchPoint t = r.step(true, f >= 20 && f % 6 == 0);
            if (t.on) t.x += o[0], t.y += o[1];
            if (f % 2) continue;
            turns.tick(t);
            angles.tick(t);
        }
        if (want_hits < 0) want_hits = turns.hits, want_travel = angles.travel;
        CHECK(turns.hits == want_hits);
        CHECK(angles.travel == want_travel);
    }
    CHECK(want_hits >= 30);  // (the untranslated run really did count: the comparison is not 0 == 0)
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
    test_frozen_counts();
    test_frozen_position();
    if (failures) {
        std::fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    std::printf("test_rub: all passed\n");
    return 0;
}
