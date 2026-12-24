// Phantom Hourglass's small helpers that read or change the game's state once a frame (game thread, Host::on_frame):
// faster sailing (the "Sailing speed" setting), the controller's rumble when Link is hurt (the "Rumble" setting), and
// closing a map the player opened in a conversation with B or A (MapInTalk). Pure: the game's memory through `peek` /
// `poke` (tests/test_assist.cpp).
//
// Ported from LinkFarore's PH-PC-Recomp (commit 4797c2a): runtime/src/assist.c sail_boost and the map opened in a
// conversation (assist_frame), and runtime/src/frontend_sdl.c rumble_frame's hearts. The sailing and hearts addresses
// are its, for the USA release (AZEE); the Europe release's are not known, so main.cpp runs neither there. MapInTalk
// reads no address of its own (main.cpp gives it the conversation and the screens).
#pragma once

#include <cstdint>
#include <functional>

namespace ph::assist {

using Peek = std::function<uint32_t(uint32_t)>;
using Poke = std::function<bool(uint32_t, uint32_t)>;

constexpr uint32_t kPlayerPos = 0x027E0F94;  // gPlayerPos: x, y, z (Q12); at sea, the ship's (the ship follows it)
constexpr uint32_t kGameMode = 0x027E0618;   // 2: in the game (not the title or the file screen)
// Before play: the start-up screens (Game::mModeId 1, zeldaret/ph GameMode.hpp), the title (mode 2 as in the game, but
// in a course of its own, "demo_title", a scene with Link at first counted as free) and the file select (3).
constexpr bool main_menu(uint32_t game_mode, bool title_course) {
    return game_mode == 1 || game_mode == 3 || (game_mode == 2 && title_course);
}
constexpr uint32_t kHearts = 0x027E0FBC;     // -> +0 most, +2 now (quarter hearts, 16 bits each)

// The setting's 0 Normal, 1 1.5x, 2 2x, as percent.
constexpr int sail_percent(int setting) { return setting == 2 ? 200 : setting == 1 ? 150 : 100; }

// Faster sailing: each frame the ship sails, the game's own step is added again in part, so it covers more sea at
// the same handling; big jumps (a warp, docking) are left alone.
class SailBoost {
public:
    void step(bool sailing, int percent, const Peek& peek, const Poke& poke) {
        int32_t x = int32_t(peek(kPlayerPos)), z = int32_t(peek(kPlayerPos + 8));
        if (sailing && have_ && percent > 100) {
            const int32_t dx = x - px_, dz = z - pz_;
            if (dx > -4096 && dx < 4096 && dz > -4096 && dz < 4096 && (dx || dz)) {
                x += int32_t(int64_t(dx) * (percent - 100) / 100);
                z += int32_t(int64_t(dz) * (percent - 100) / 100);
                poke(kPlayerPos, uint32_t(x)), poke(kPlayerPos + 8, uint32_t(z));
            }
        }
        px_ = x, pz_ = z, have_ = sailing;
    }

private:
    bool have_ = false;
    int32_t px_ = 0, pz_ = 0;
};

// A rumble: low and high motor strength (0..0xFFFF) for `ms` milliseconds; ms 0: none.
struct Pulse {
    uint16_t lo = 0, hi = 0;
    uint32_t ms = 0;
};

// The cannon's shot: 45% for 120 ms.
constexpr Pulse kCannonPulse{uint16_t(45 * 0xFFFF / 100), uint16_t(45 * 0xFFFF / 100), 120};

// Link hurt: harder for more hearts lost, long when he falls.
class HurtRumble {
public:
    Pulse step(const Peek& peek) {
        Pulse p;
        const uint32_t pm = peek(kHearts);
        if (peek(kGameMode) != 2 || pm < 0x02000000u || pm >= 0x02400000u) {
            last_ = -1;
            return p;
        }
        const int most = half(peek, pm), now = half(peek, pm + 2);
        if (last_ >= 0 && now < last_ && most > 0 && most <= 80) {
            const int d = last_ - now;  // (quarter hearts)
            p.lo = uint16_t(d >= 8 ? 0xC000 : d >= 4 ? 0x9000 : 0x6000);
            p.hi = uint16_t(p.lo / 2);
            p.ms = now == 0 ? 600u : uint32_t(160 + 30 * (d > 8 ? 8 : d));
        }
        last_ = now;
        return p;
    }

private:
    static int half(const Peek& peek, uint32_t a) { return int((peek(a & ~3u) >> (8 * (a & 2))) & 0xFFFF); }
    int last_ = -1;
};

// The map opened by the player in the middle of a conversation (the DS's D-pad Down or B; the game allows it, e.g. at
// a mailbox's question). The game keeps the conversation going under the map, and PT keeps the pointer away while
// anyone talks, so B and A did nothing to the map (A only moved the talk on behind it): only the map's own button
// closed it. Now B or A taps the map's back arrow, and the talk goes on.
// Only a map the player opened: the touch screen's picture (engine A, the 3D) going up to the top screen within
// kAskFrames of the player's map key, while talking. A map or a screen change the game makes itself is left alone.
// The map takes taps only once it is fully open (touch-screen mode 4; it slides in through 2 and 3), so a press made
// while it is still coming up waits for that; and it stays closable until it has really gone (a tap the game didn't
// take no longer leaves it open for good). From LinkFarore's ST-PC-Recomp (commit 3c9ab82, runtime/src/assist.c).
class MapInTalk {
public:
    static constexpr int kAskFrames = 90;  // (the map takes a moment to come up)
    static constexpr int kTapFrames = 4;   // the back arrow's touch, as the pointer's B (pointer.hpp)
    struct In {
        bool talking = false;     // a message box is open
        bool engine_a_top = false;  // the 3D on the top screen (the map came down to the touch screen)
        bool map_key = false;     // the player's map key went down this frame (as the game sees it)
        bool busy = false;        // answers to choose from, a shop's wares, or a finger on the touch screen
        bool map_ready = true;    // the map fully open, taking taps (touch-screen mode 4: kTouchMode)
        uint32_t held = 0, pressed = 0;  // the player's DS buttons
    };
    struct Out {
        bool touch = false;  // touch the back arrow (kBackX, kBackY) this frame
        uint32_t keys = 0;   // the buttons the game and the other selectors must not see this frame
    };
    static constexpr int kBackX = 16, kBackY = 180;  // the back arrow, bottom left (pointer.hpp's kBack)
    static constexpr uint32_t kKeyA = 1u << 0, kKeyB = 1u << 1;  // (DS bits: ntr::KeyA, ntr::KeyB)
    // The touch screen's UI mode (data_027e077c +0, DTCM: the same address on USA and Europe, zeldaret/ph; its low
    // byte): 4 once a map is fully open.
    static constexpr uint32_t kTouchMode = 0x027E077Cu;
    static constexpr uint32_t kMapOpen = 4;

    Out step(const In& in) {
        Out o;
        if (in.map_key && in.talking && !in.engine_a_top) asked_ = kAskFrames;
        else if (!in.talking) asked_ = 0;  // (the talk over: a key from it is forgotten)
        else if (asked_ > 0) asked_--;
        if (!in.talking || !in.engine_a_top) opened_ = pend_ = false;
        else if (asked_ > 0) opened_ = true;
        if (opened_ && !in.busy && tap_ == 0 && (in.pressed & (kKeyA | kKeyB))) {
            pend_ = true, asked_ = 0;
            swallow_ = in.pressed & (kKeyA | kKeyB);
        }
        // (the tap once the map takes it; the map stays opened() until it has gone, so a press again taps again)
        if (pend_ && !in.busy && tap_ == 0 && in.map_ready) tap_ = kTapFrames, pend_ = false;
        if (tap_ > 0) tap_--, o.touch = true;
        swallow_ &= in.held | in.pressed;  // (taken until let go: the press is not also the talk's next page)
        o.keys = swallow_;
        return o;
    }
    bool opened() const { return opened_; }
    bool pending() const { return pend_; }
    void reset() { asked_ = tap_ = 0, opened_ = pend_ = false, swallow_ = 0; }

private:
    int asked_ = 0, tap_ = 0;
    bool opened_ = false, pend_ = false;
    uint32_t swallow_ = 0;
};

}  // namespace ph::assist
