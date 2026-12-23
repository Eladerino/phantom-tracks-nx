// Phantom Hourglass's faster sailing, hurt rumble (frontend/src/ph_assist.hpp), on a made-up memory, and the map
// opened in a conversation (MapInTalk), on made-up frames.
#include <cstdio>
#include <map>

#include "ph_assist.hpp"

static int failures = 0;
#define CHECK(cond)                                                                       \
    do {                                                                                  \
        if (!(cond)) {                                                                    \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                                                   \
        }                                                                                 \
    } while (0)

using namespace ph::assist;

struct Mem {
    std::map<uint32_t, uint32_t> w;
    Peek peek() {
        return [this](uint32_t a) { auto it = w.find(a & ~3u); return it == w.end() ? 0u : it->second; };
    }
    Poke poke() {
        return [this](uint32_t a, uint32_t v) { w[a & ~3u] = v; return true; };
    }
};

static void test_sail() {
    Mem m;
    SailBoost b;
    m.w[kPlayerPos] = 1000, m.w[kPlayerPos + 8] = uint32_t(-2000);
    b.step(true, 200, m.peek(), m.poke());  // (the first frame: nothing to compare with)
    CHECK(m.w[kPlayerPos] == 1000);
    m.w[kPlayerPos] = 1100, m.w[kPlayerPos + 8] = uint32_t(-2050);  // (the game's step: +100, -50)
    b.step(true, 200, m.peek(), m.poke());
    CHECK(m.w[kPlayerPos] == 1200 && int32_t(m.w[kPlayerPos + 8]) == -2100);  // (2x: the step again)
    m.w[kPlayerPos] = 1300;  // (+100 from the boosted place)
    b.step(true, 150, m.peek(), m.poke());
    CHECK(m.w[kPlayerPos] == 1350);
    m.w[kPlayerPos] = 90000;  // (a warp: left alone)
    b.step(true, 200, m.peek(), m.poke());
    CHECK(m.w[kPlayerPos] == 90000);
    m.w[kPlayerPos] = 90100;  // (not sailing: left alone, and the next sailing frame starts afresh)
    b.step(false, 200, m.peek(), m.poke());
    CHECK(m.w[kPlayerPos] == 90100);
    m.w[kPlayerPos] = 90200;
    b.step(true, 200, m.peek(), m.poke());
    CHECK(m.w[kPlayerPos] == 90200);
    m.w[kPlayerPos] = 90300;  // (Normal: never)
    b.step(true, sail_percent(0), m.peek(), m.poke());
    CHECK(m.w[kPlayerPos] == 90300);
    CHECK(sail_percent(1) == 150 && sail_percent(2) == 200);
}

static void test_hurt() {
    Mem m;
    HurtRumble r;
    const uint32_t hearts = 0x02100000;
    m.w[kHearts] = hearts, m.w[kGameMode] = 2;
    m.w[hearts] = 12 | 12u << 16;  // (3 hearts of 3)
    CHECK(r.step(m.peek()).ms == 0);
    m.w[hearts] = 12 | 10u << 16;  // (half a heart lost)
    Pulse p = r.step(m.peek());
    CHECK(p.ms == 160 + 60 && p.lo == 0x6000 && p.hi == 0x3000);
    m.w[hearts] = 12 | 4u << 16;  // (a heart and a half)
    p = r.step(m.peek());
    CHECK(p.ms == 160 + 180 && p.lo == 0x9000);
    m.w[hearts] = 12 | 0u << 16;  // (fallen)
    p = r.step(m.peek());
    CHECK(p.ms == 600);
    m.w[hearts] = 12 | 12u << 16;  // (healed: nothing)
    CHECK(r.step(m.peek()).ms == 0);
    m.w[kGameMode] = 1;  // (the title: nothing, and the hearts are read afresh after)
    CHECK(r.step(m.peek()).ms == 0);
    m.w[kGameMode] = 2, m.w[hearts] = 12 | 8u << 16;
    CHECK(r.step(m.peek()).ms == 0);
    m.w[kHearts] = 0;  // (no hearts yet)
    CHECK(r.step(m.peek()).ms == 0);
    CHECK(kCannonPulse.ms == 120 && kCannonPulse.lo > 0x7000 && kCannonPulse.lo < 0x7400);
}

static void test_map_in_talk() {
    using M = MapInTalk;
    const uint32_t A = M::kKeyA, B = M::kKeyB;
    auto frame = [](M& m, bool talking, bool top, bool key, uint32_t held = 0, uint32_t pressed = 0, bool busy = false) {
        M::In in;
        in.talking = talking, in.engine_a_top = top, in.map_key = key, in.busy = busy, in.held = held, in.pressed = pressed;
        return m.step(in);
    };
    {  // the player's map in a conversation: B taps the back arrow for kTapFrames, and is taken until let go
        M m;
        frame(m, true, false, true);
        for (int i = 0; i < 20; i++) frame(m, true, false, false);  // (the map coming down)
        M::Out o = frame(m, true, true, false);
        CHECK(m.opened() && !o.touch && o.keys == 0);
        o = frame(m, true, true, false, B, B);
        CHECK(o.touch && o.keys == B && m.opened());  // (still closable until it has gone)
        int taps = 1;
        for (int i = 0; i < 10; i++) {
            o = frame(m, true, i < 2, false, B, 0);
            taps += o.touch;
            CHECK(o.keys == B);  // (held: still taken)
        }
        CHECK(taps == M::kTapFrames);
        o = frame(m, true, false, false);
        CHECK(o.keys == 0 && !o.touch);  // (let go)
    }
    {  // A too
        M m;
        frame(m, true, false, true);
        frame(m, true, true, false);
        M::Out o = frame(m, true, true, false, A, A);
        CHECK(o.touch && o.keys == A);
    }
    {  // not the player's: the 3D went up with no map key (a scene), or too long after it
        M m;
        frame(m, true, true, false);
        CHECK(!m.opened() && !frame(m, true, true, false, A, A).touch);
        M n;
        frame(n, true, false, true);
        for (int i = 0; i < M::kAskFrames + 1; i++) frame(n, true, false, false);
        frame(n, true, true, false);
        CHECK(!n.opened());
    }
    {  // the 3D already on top at the key (no change of screens to the map): left alone
        M m;
        frame(m, true, true, true);
        frame(m, true, true, false);
        CHECK(!m.opened());
    }
    {  // no conversation: left alone; the conversation ending forgets the map
        M m;
        frame(m, false, false, true);
        frame(m, false, true, false);
        CHECK(!m.opened() && frame(m, false, true, false, B, B).keys == 0);
        M n;
        frame(n, true, false, true);
        frame(n, true, true, false);
        CHECK(n.opened());
        frame(n, false, true, false);
        CHECK(!n.opened() && !frame(n, true, true, false, B, B).touch);
    }
    {  // answers up, a shop or a finger (busy): B and A stay theirs
        M m;
        frame(m, true, false, true);
        frame(m, true, true, false);
        M::Out o = frame(m, true, true, false, B, B, true);
        CHECK(!o.touch && o.keys == 0 && m.opened());
        o = frame(m, true, true, false, 0, 0, false);
        o = frame(m, true, true, false, B, B, false);
        CHECK(o.touch);
    }
    auto step = [](M& m, bool top, bool ready, uint32_t held = 0, uint32_t pressed = 0, bool busy = false,
                   bool talking = true) {
        M::In in;
        in.talking = talking, in.engine_a_top = top, in.map_ready = ready, in.busy = busy, in.held = held,
        in.pressed = pressed;
        return m.step(in);
    };
    {  // a press while the map still slides in (touch-screen mode 2, 3): kept, and the tap made once it is open (4)
        M m;
        frame(m, true, false, true);
        step(m, true, false);
        M::Out o = step(m, true, false, B, B);
        CHECK(!o.touch && o.keys == B && m.pending());
        for (int i = 0; i < 10; i++) {
            o = step(m, true, false, i < 3 ? B : 0, 0);
            CHECK(!o.touch);
        }
        o = step(m, true, true);
        CHECK(o.touch && !m.pending());
    }
    {  // a tap the game didn't take (the map still there): a press again taps again
        M m;
        frame(m, true, false, true);
        step(m, true, true);
        CHECK(step(m, true, true, A, A).touch);
        for (int i = 0; i < M::kTapFrames + 2; i++) step(m, true, true);
        CHECK(m.opened());
        CHECK(step(m, true, true, A, A).touch);
    }
    {  // pending: the talk ending or the map going forgets it
        M m;
        frame(m, true, false, true);
        step(m, true, false, B, B);
        CHECK(m.pending());
        step(m, false, false);
        CHECK(!m.pending() && !m.opened());
        CHECK(!step(m, true, true).touch);
        M n;
        frame(n, true, false, true);
        step(n, true, false, B, B);
        step(n, true, false, 0, 0, false, false);
        CHECK(!n.pending());
    }
    {  // pending, then busy (answers come up): held back until it clears
        M m;
        frame(m, true, false, true);
        step(m, true, false, B, B);
        CHECK(!step(m, true, true, 0, 0, true).touch && m.pending());
        CHECK(step(m, true, true).touch);
    }
}

static void test_main_menu() {
    CHECK(main_menu(1, false) && main_menu(2, true) && main_menu(3, false));  // start-up, the title, the file select
    CHECK(main_menu(3, true));                                                // (the course of the title just left)
    CHECK(!main_menu(0, false) && !main_menu(2, false) && !main_menu(6, false));  // loading, in the game, a battle
}

int main() {
    test_main_menu();
    test_sail();
    test_hurt();
    test_map_in_talk();
    if (failures) {
        std::fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    std::puts("assist: all checks passed");
    return 0;
}
