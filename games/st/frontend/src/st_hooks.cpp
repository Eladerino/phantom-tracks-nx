// Spirit Tracks's hooks (frontend/config/<code>/hooks.txt): the NitroSDK routines the runtime replaces, and DS Protect.
#include "st_hooks.hpp"
#include "game.hpp"
#include "st_text.hpp"

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "ntr/evidence_hash.hpp"
#include "ntr/nitro.h"
#include "ntr/recomp.h"
#include "ntr/wireless_hooks.hpp"
#include "st_stick.hpp"

#include <algorithm>

namespace {
// BKIE (USA). The decomp (zeldaret/st) leaves the NitroSDK ones unnamed (OS_func_00nn); each was matched to Phantom
// Hourglass's (same SDK): the same sizes in the same order, and the same literals (ST-PORT.md, "Addresses").
// BKIP (Europe, Revision 0 and 1): the same symbols in the decomp's config/eur and config/eur1 (main's bss sits 0x20
// higher; overlay 0 differs between the two revisions). Mapped by name, not tested on a European ROM yet.
using st::Addresses;
using st::ModeAddresses;
constexpr Addresses kUsa = {0x027E0198, 0x01FFBDC8, 0x0204AEFC, 0x0204C38C, 0x0204AEDC, 0x02078678, 0x020764A0,
                         0x020BE554, 0x02088964, 0x020BCF60, 0x0218321C, 0x02070128, 0x01FFD43C, 0x02014230,
                         0x02043E30, 0x02102904, 0x020D8690, 0x02070A7C,
                         {0x021855E8, 0x02185610, 0x02185638, 0x02185660},  // (player_demo: read in the ROM's ov113)
                         {0x021864E8, 0x02186510},                           // (and ov112)
                         0x02070FE0, 0x020D8678, 0x021162FC, 0x020DEA58, 0x02138ED4, 0x02077570};
constexpr Addresses kEur = {0x027E0198, 0x01FFBDC8, 0x0204AF1C, 0x0204C3AC, 0x0204AEFC, 0x02078698, 0x020764C0,
                         0x020BE574, 0x02088984, 0x020BCF80, 0x0218323C, 0x02070148, 0x01FFD43C, 0x02014230,
                         0x02043E50, 0x02102924, 0x020D86B0, 0x02070A9C,
                         {0x02185608, 0x02185630, 0x02185658, 0x02185680}, {0x02186508, 0x02186530}, 0x02071000,
                         0x020D8698, 0x0211631C, 0, 0, 0};
constexpr Addresses kEur1 = {0x027E0198, 0x01FFBDC8, 0x0204AF1C, 0x0204C3AC, 0x0204AEFC, 0x020786CC, 0x020764F4,
                          0x020BE5B4, 0x020889D0, 0x020BCFC0, 0x0218343C, 0x0207017C, 0x01FFD43C, 0x02014230,
                          0x02043E50, 0x02102A44, 0x020D87D0, 0x02070AD0,
                          {0x02185808, 0x02185830, 0x02185858, 0x02185880}, {0x02186708, 0x02186730}, 0x02071034,
                          0x020D87B8, 0x0211645C, 0, 0, 0};
const Addresses* A = &kUsa;
// gGame and the GameMode vtables + 8 (st_hooks.hpp, ModeAddresses).
constexpr ModeAddresses kModeUsa = {0x02049A0C, 0x020C5A48, 0x020D1D6C, 0x020D7B48, 0x0204A068, 0x0204A0F0};
constexpr ModeAddresses kModeEur = {0x02049A2C, 0x020C5A68, 0x020D1D8C, 0x020D7B68, 0x0204A088, 0x0204A110};
constexpr ModeAddresses kModeEur1 = {0x02049A2C, 0x020C5AA8, 0x020D1DCC, 0x020D7C88, 0x0204A088, 0x0204A110};
const ModeAddresses* M = &kModeUsa;
}  // namespace

// Main 0x02022BCC: MTX_PerspectiveW (G3i_PerspectiveW_; r2 = the aspect ratio, 4.12, the DS's 4:3 0x1555), `before`.
// It builds a projection into the game's memory (the camera's at + 0x88), which the game also uses to turn a touch into
// a point in the world (drawing a path for Zelda, tapping things). So the game's copy stays 4:3, and the widened one
// goes to the geometry engine only (st_load_mtx44, below): a wide copy here drew right but put touches up to 1.75 times
// too far out to the sides at 21:9.
extern "C" int ffcc_wide_scene;
extern "C" int ffcc_wide_block;
namespace {
std::atomic<uint32_t> g_aspect{0x1555};
}
extern "C" void st_perspective_aspect(NtrCpu*) {}

// Main 0x020249EC: G3_LoadMtx44 (r0 = the matrix), `instead`: the game's command 0x16 (MTX_LOAD_4x4) and the matrix's
// 16 words, written to the geometry FIFO (0x04000400), as the function itself does. A perspective matrix (_33 = 0,
// _23 < 0, nothing off the diagonal in the first two rows) whose aspect (_11 / _00) is one of ours (4:3 to 21:9) is sent
// with the aspect chosen now instead, and its scene marked wide; the game's own copy is left at, or put back to, 4:3
// (a save state from before kept a widened one). Spirit Tracks loads its camera's projection this way every frame and
// builds it only when the field of view changes, so a widescreen change shows at once.
extern "C" int st_load_mtx44(NtrCpu* c) {
    const uint32_t m = c->r[0];
    if (ntr_rd32(c, m + 0x3C) != 0) return 0;                                // _33: not a perspective projection
    if (int32_t(ntr_rd32(c, m + 0x2C)) >= 0) return 0;                       // _23
    const int32_t m00 = int32_t(ntr_rd32(c, m + 0x00)), m11 = int32_t(ntr_rd32(c, m + 0x14));
    if (m00 <= 0 || m11 <= 0) return 0;
    if (ntr_rd32(c, m + 0x04) | ntr_rd32(c, m + 0x08) | ntr_rd32(c, m + 0x10) | ntr_rd32(c, m + 0x18)) return 0;
    const int64_t now = int64_t(m11) * 4096 / m00;                           // the matrix's aspect, 4.12
    if (now < 0x1500 || now > 0x2800) return 0;                              // (not one of ours: leave it)
    if (std::llabs(now - 0x1555) > 8) ntr_wr32(c, m + 0x00, uint32_t(int64_t(m11) * 4096 / 0x1555));  // the game's: 4:3
    const uint32_t want = ffcc_wide_block == 0 ? g_aspect.load(std::memory_order_relaxed) : 0x1555u;
    if (want != 0x1555u) ffcc_wide_scene = 8;  // GPU3D ph_squeeze widens the 4:3 scene
    return 0;
}

// Overlay 0 0x020764A0 (func_ov000_020764c0), `before`: the camera builds its view planes, which decide which actors
// are drawn, from its field of view and the DS's shape: one pair of planes is the other scaled by 3/4 (192 / 256), a
// value the function computes once into a table, with its square (two "done" bits guard them). In widescreen NPCs,
// grass and signs then popped in and out at the sides. Here the table holds the picture's own 1 / aspect (and its
// square) and the "done" bits are set, so the planes take in the whole wide picture; back in 4:3, the DS's 3/4. The
// table and the bits are found in the function's literal pool (+0x1C8, +0x1CC; the same function in every release).
extern "C" void st_dev_warp_request(NtrCpu* c);  // (st_dev.cpp)
extern "C" void st_warp_scene_request(NtrCpu* c);  // (st_warp.cpp)
extern "C" void st_warp_scene_load(NtrCpu* c);
extern "C" void st_warp_adv_update(NtrCpu* c);
extern "C" void st_bmg_entry(NtrCpu* c);  // (st_dialogue.hpp)

extern "C" void st_camera_planes(NtrCpu* c) {
    const uint32_t fn = A->camera_planes;
    const uint32_t guards = ntr_rd32(c, fn + 0x1C8), table = ntr_rd32(c, fn + 0x1CC);
    if (guards - 0x02000000u >= 0x400000u || table - 0x02000000u >= 0x400000u) return;  // (not the expected code)
    const uint32_t aspect = ffcc_wide_block == 0 ? g_aspect.load(std::memory_order_relaxed) : 0x1555u;
    const uint32_t inv = uint32_t((4096u * 4096u + aspect / 2) / aspect);  // 4.12: 0x0C00 at 4:3
    if (ntr_rd32(c, table + 4) != inv) {
        ntr_wr32(c, table + 4, inv);
        ntr_wr32(c, table + 0, (inv * inv + 0x800u) >> 12);
    }
    ntr_wr32(c, guards + 12, ntr_rd32(c, guards + 12) | 1u);
    ntr_wr32(c, guards + 8, ntr_rd32(c, guards + 8) | 1u);
}

// The native D-pad controls (st_pad.cpp).
extern "C" void st_pad_field(NtrCpu* c);
extern "C" void st_freecam_restore(NtrCpu* c);  // (st_freecam.cpp)
extern "C" int st_freecam_place(NtrCpu* c);
extern "C" void st_freecam_angle(NtrCpu* c, const uint32_t* args);
extern "C" int st_pad_move(NtrCpu* c);
extern "C" int st_pad_action(NtrCpu* c);
extern "C" int st_pad_a_hold(NtrCpu* c);
extern "C" int st_pad_a_tap(NtrCpu* c);
extern "C" int st_pad_roll(NtrCpu* c);
extern "C" int st_pad_by(NtrCpu* c);
extern "C" int st_pad_call_move(NtrCpu* c);
extern "C" int st_pad_call_action(NtrCpu* c);
extern "C" int st_pad_call_by(NtrCpu* c);
extern "C" int st_pad_keys_load(NtrCpu* c);
extern "C" int st_pad_keys_right(NtrCpu* c);
extern "C" int st_pad_keys_down(NtrCpu* c);
extern "C" int st_pad_keys_select(NtrCpu* c);
extern "C" int st_pad_keys_load93(NtrCpu* c);
extern "C" int st_pad_keys_left(NtrCpu* c);
extern "C" int st_train_speed(NtrCpu* c);
extern "C" void st_zelda_step_pre(NtrCpu* c);  // (st_pad.cpp: Phantom Zelda, st_zelda.hpp)
extern "C" void st_zelda_step_post(NtrCpu* c, const uint32_t* args);
extern "C" int st_zelda_pathdraw(NtrCpu* c);
extern "C" int st_zelda_pathmark(NtrCpu* c);

// ITCM 0x01FFBD70: OS_IrqHandler.
extern "C" void st_os_irq_handler(NtrCpu* c) { ntr::nitro::irq_handler(c, A->os_irq_table, A->os_irq_handler_thread_switch); }

// DS Protect (overlay 1): its checks are encrypted in the ROM and decrypted only while they run, so their recompiled
// code would be noise. The game calls them through the DSProt_* wrappers, which these replace with the answers of a
// genuine cartridge. DSProt_Detect<X>(callback): nothing detected, returns 0 and never calls the callback.
extern "C" void st_dsprot_detect(NtrCpu* c) { c->r[0] = 0; }
// DSProt_DetectNot<X>(callback): "not X" holds, so the callback (if any) is called and the result is 1.
extern "C" void st_dsprot_detect_not(NtrCpu* c) {
    const uint32_t callback = c->r[0];
    if (callback) ntr_call(c, callback);
    c->r[0] = 1;
}

namespace {
std::atomic<int> g_flute_pipe{-1};
std::atomic<bool> g_flute_blow{false};
std::atomic<bool> g_flute_auto_duet{false};
std::atomic<bool> g_flute_auto_blow{true};
std::atomic<st::Breath> g_flute_breath{st::Breath::None};
std::atomic<int> g_mouth_pipe{2};  // the pipe the slide has under the mouth (at first the third, as when it is taken out)
// (the game thread's:)
int g_breath_pipe = -1;     // the pipe a blow button sounds
int g_sounded_pipe = -1;    // the pipe a button (or a song played by itself) sounded in the last update
uint32_t g_flute_self = 0;  // the flute's sound object
// Auto Blow's pipe watch (the game thread's alone: st_flute_update): the pipe under Link's mouth last update and how
// many updates it has stayed there. A pipe the slide only passes is not blown (the songs would hear it).
// In a Lokomo duet each landing on a pipe gives one short note (kBlowDuetNote updates), so that sliding on
// does not sound the pipes on the way: its judge (ov063 0x0215E968) counts the notes started, and one off the beat is a
// wrong one.
// The pipe under the mouth when the stylus lands waits longer (kBlowFirst): pressing to grab the pipes and sliding
// to the first note must not sound the resting pipe (teal, then orange, is the Song of Awakening).
int g_blow_pipe = -2;
int g_blow_steady = 0;
bool g_blow_slid = false;
constexpr int kBlowSettle = 4;
constexpr int kBlowFirst = 18;
constexpr int kBlowDuetNote = 12;
std::atomic<int> g_duet_pipe{-1};
std::atomic<bool> g_duet_blow{false};
std::atomic<bool> g_duet_turn{false};
// Frames left before the duet's state lapses: st_duet_update refreshes it whenever it runs, st::duet_frame counts it
// down. The duet's update runs only while a duet is on, so when the duet ends (and the flute's screen stays up, free
// play) nothing else would clear "Link's turn", and st_flute_touch_active would keep the stylus on the flute: the back
// arrow (or B) could no longer put it away.
// (a second's grace: the duet's update need not run every frame, and Link must keep playing between its calls)
constexpr int kDuetGrace = 60;
std::atomic<int> g_duet_live{0};
// Frames since the Spirit Flute's update last ran (st_flute_update). The flute's overlay stays loaded after the flute
// is put away (a song played, its message up, back on the field), so the overlay alone does not say the flute is out.
std::atomic<int> g_flute_age{1 << 20};
}  // namespace

// ov012 0x020B7AD4 (`instead`): returns 1 when the stylus is holding the flute, which raises the flute to Link's
// face and enables sound/animation. Report active while pressing a pipe button, auto-playing a song, or during
// Link's turn in Auto Duet so Link holds the flute up and plays visibly without touching the DS screen.
extern "C" int st_flute_touch_active(NtrCpu* c) {
    if (g_flute_blow.load(std::memory_order_relaxed) ||
        g_duet_blow.load(std::memory_order_relaxed) ||
        g_duet_turn.load(std::memory_order_relaxed)) {
        c->r[0] = 1u;
        return 1;
    }
    return 0;
}

// ov012 0x020B7EB4 (`before`): Spirit Flute update. Forces the exact pipe index (self + 16), touch-hold state
// (self + 10 = 1), and the game's built-in auto-blow flag (self + 13 = 1, giving 120 mic volume for this frame).
namespace {
// The pipe the flute is made to play this frame (a song from the drawer, a pipe button, Auto Duet), or -1.
int forced_pipe() {
    const bool manual_blow = g_flute_blow.load(std::memory_order_relaxed);
    const int pipe = manual_blow ? g_flute_pipe.load(std::memory_order_relaxed)
                                 : g_duet_pipe.load(std::memory_order_relaxed);
    const bool blow = manual_blow || g_duet_blow.load(std::memory_order_relaxed);
    return blow && pipe >= 0 && pipe < 6 ? pipe : -1;
}
}  // namespace

// ov012 0x020B7768 (`before`): the flute screen's update, r2 = the pipe under Link's mouth (from the pipes' slide). It
// shows that pipe, hands it to the flute's sound (0x020B8114) and records it for the songs: the pipe forced here, so
// the game hears the song's notes, not the pipe the slide rests on (else every song came out as the Song of
// Awakening, the two middle pipes).
extern "C" void st_flute_screen(NtrCpu* c) {
    // (a pipe played by a button lifts the flute and puts it down again, which can move the slide on by itself: the
    // buttons keep to the pipe they had until the player slides, or takes the flute out anew)
    static int since = 0;       // updates since a button's note
    static bool noted = false;  // ...and no slide after it
    const int pipe = forced_pipe();
    const bool held = g_flute_self && ntr_rd8(c, g_flute_self + 10u) != 0;  // (the last update's: a button's note too)
    if (g_flute_age.load(std::memory_order_relaxed) > 5) noted = false;
    if (pipe >= 0) since = 0, noted = true;
    else if (since < 3) since++;
    else if (held) noted = false;
    if (!noted && c->r[2] < 6u) g_mouth_pipe.store(int(c->r[2]), std::memory_order_relaxed);
    if (noted && pipe < 0 && (since == 1 || !held))  // (and it shows that pipe)
        c->r[2] = uint32_t(g_mouth_pipe.load(std::memory_order_relaxed));
    if (pipe >= 0) c->r[2] = uint32_t(pipe);
    // A button's note is over once another pipe comes under the mouth: the game would still take the last update's sound
    // for one note more, on that pipe.
    else if (g_sounded_pipe >= 0 && c->r[2] != uint32_t(g_sounded_pipe) && g_flute_self &&
             g_flute_breath.load(std::memory_order_relaxed) != st::Breath::Held)
        ntr_wr8(c, g_flute_self + 11u, 0u);
}

extern "C" void st_flute_update(NtrCpu* c) {
    g_flute_age.store(0, std::memory_order_relaxed);
    const uint32_t self = c->r[0];
    g_flute_self = self;
    g_sounded_pipe = -1;
    if (const int pipe = forced_pipe(); pipe >= 0) {
        g_sounded_pipe = pipe;
        ntr_wr8(c, self + 10u, 1u);
        ntr_wr32(c, self + 16u, uint32_t(pipe));
        ntr_wr8(c, self + 13u, 1u);
        g_blow_pipe = -2, g_blow_steady = 0, g_blow_slid = false;
        return;
    }
    // A blow button: the same breath as Auto Blow's below, at once.
    const st::Breath breath = g_flute_breath.load(std::memory_order_relaxed);
    if (breath == st::Breath::None) g_breath_pipe = -1;
    else if (const uint32_t at = ntr_rd32(c, self + 16u); ntr_rd8(c, self + 10u) != 0 && at < 6u) {
        if (breath == st::Breath::Held || g_breath_pipe < 0) g_breath_pipe = int(at);
        if (g_breath_pipe == int(at)) ntr_wr8(c, self + 13u, 1u), g_sounded_pipe = int(at);
    }
    // Auto Blow: the update reads the microphone only while the stylus holds the flute (self + 10) on a pipe
    // (self + 16 >= 0), and hears 120 when self + 13 is set (it clears it after). Set here once the pipe has stayed
    // put for kBlowSettle updates, so the player only slides the pipes; lifting the stylus stops the note.
    // Only for the player's own stylus: never while Auto Duet holds the flute up for Link's turn (st_flute_touch_active),
    // where the pipe resting between its notes would sound.
    if (g_flute_auto_blow.load(std::memory_order_relaxed) && !g_duet_turn.load(std::memory_order_relaxed) &&
        ntr_rd8(c, self + 10u) != 0) {
        const int pipe = int(int32_t(ntr_rd32(c, self + 16u)));
        const bool duet = g_duet_live.load(std::memory_order_relaxed) > 0;
        if (pipe != g_blow_pipe) {
            if (g_blow_pipe != -2) g_blow_slid = true;   // (-2: the stylus has just landed)
            g_blow_pipe = pipe, g_blow_steady = 0;
        }
        const int settle = g_blow_slid ? kBlowSettle : kBlowFirst;
        const int limit = duet ? settle + kBlowDuetNote : settle;
        if (g_blow_steady < limit) g_blow_steady++;
        const bool sound = g_blow_steady >= settle && (!duet || g_blow_steady < limit);
        if (pipe >= 0 && pipe < 6 && sound) ntr_wr8(c, self + 13u, 1u);
    } else {
        g_blow_pipe = -2, g_blow_steady = 0, g_blow_slid = false;
    }
}

// ov063 0x0215EA54 (`before`): Lokomo duet per-frame update during Link's turn. Reads the current song tick and
// phrase notes so Link plays every note on beat when Auto Duet is enabled.
extern "C" void st_duet_update(NtrCpu* c) {
    g_duet_live.store(kDuetGrace, std::memory_order_relaxed);
    if (!g_flute_auto_duet.load(std::memory_order_relaxed)) {
        g_duet_pipe.store(-1, std::memory_order_relaxed);
        g_duet_blow.store(false, std::memory_order_relaxed);
        g_duet_turn.store(false, std::memory_order_relaxed);
        return;
    }
    const uint32_t self = c->r[0];
    if (ntr_rd8(c, self + 160u) == 0) {
        g_duet_pipe.store(-1, std::memory_order_relaxed);
        g_duet_blow.store(false, std::memory_order_relaxed);
        g_duet_turn.store(false, std::memory_order_relaxed);
        return;
    }
    g_duet_turn.store(true, std::memory_order_relaxed);
    const uint32_t phrase = ntr_rd32(c, self + 68u);
    const uint32_t bar_len = ntr_rd16(c, self + 140u);
    const uint32_t flute_sound = ntr_rd32(c, 0x027E0CF0u);
    if (!phrase || !bar_len || !flute_sound) {
        g_duet_pipe.store(-1, std::memory_order_relaxed);
        g_duet_blow.store(false, std::memory_order_relaxed);
        return;
    }

    const uint32_t r0 = c->r[0], r1 = c->r[1], r2 = c->r[2], r3 = c->r[3], r12 = c->r[12], r14 = c->r[14];
    const uint32_t fn = c->n, fz = c->z, fc = c->c, fv = c->v;
    c->r[0] = flute_sound;
    ntr_call(c, 0x020B819Du);
    const uint32_t tick = c->r[0];
    c->r[0] = r0, c->r[1] = r1, c->r[2] = r2, c->r[3] = r3, c->r[12] = r12, c->r[14] = r14;
    c->n = fn, c->z = fz, c->c = fc, c->v = fv;

    int32_t rem = int32_t(tick - 2u * bar_len) % int32_t(bar_len);
    if (((tick / bar_len) & 1u) == 0u)
        rem = (rem < int32_t(bar_len / 2u)) ? (rem + int32_t(bar_len)) : (rem - int32_t(bar_len));

    const uint32_t num_notes = std::min<uint32_t>(ntr_rd8(c, phrase + 24u), 8u);
    int want_pipe = -1;
    bool want_blow = false;
    for (uint32_t i = 0; i < num_notes; i++) {
        const int note_pipe = int(ntr_rd8(c, phrase + 4u * i));
        const int32_t note_tick = int32_t(ntr_rd16(c, phrase + 4u * i + 2u));
        const int32_t next_tick =
            (i + 1u < num_notes) ? int32_t(ntr_rd16(c, phrase + 4u * (i + 1u) + 2u)) : (note_tick + 30);
        const int32_t end_tick = std::min(note_tick + 18, next_tick - 6);
        if (rem >= note_tick - 10 && rem <= end_tick) {
            want_pipe = note_pipe;
            want_blow = true;
            break;
        }
    }
    g_duet_pipe.store(want_pipe, std::memory_order_relaxed);
    g_duet_blow.store(want_blow, std::memory_order_relaxed);
}

// ov063 0x0215E860 (`before`): Lokomo duet phrase judge. When Auto Duet is enabled, marks all notes in the current
// phrase as hit, ensures the count of notes started (self + 156) is in the passing range [32, 60], and clears the
// Lokomo-turn blow counter (self + 158) and pipe-switch distance (self + 0x11A) so ov063_0215e968 returns 3 (pass).
extern "C" void st_duet_judge(NtrCpu* c) {
    if (!g_flute_auto_duet.load(std::memory_order_relaxed)) return;
    const uint32_t self = c->r[0];
    const uint32_t phrase = ntr_rd32(c, self + 68u);
    if (!phrase) return;
    const uint32_t n = std::min<uint32_t>(ntr_rd8(c, phrase + 24u), 8u);
    for (uint32_t i = 0; i < n; i++) ntr_wr8(c, self + 0x10Cu + i, 1u);
    const uint16_t blow_frames = ntr_rd16(c, self + 156u);
    if (blow_frames < 32u || blow_frames >= 64u) ntr_wr16(c, self + 156u, 40u);
    ntr_wr16(c, self + 158u, 0u);
    ntr_wr16(c, self + 0x11Au, 0u);
}

namespace st {

const Addresses& addresses() { return *A; }

const ModeAddresses& mode_addresses() { return *M; }

int game_mode_playing(const std::function<uint32_t(uint32_t)>& peek32) {
    const uint32_t mode = peek32(M->game);
    if (mode < 0x02000000u || mode >= 0x02400000u) return -1;
    const uint32_t vt = peek32(mode);
    if (vt == M->vt_adventure) return 1;
    if (vt == M->vt_title || vt == M->vt_file_select) return 0;
    return -1;
}

bool game_mode_title(const std::function<uint32_t(uint32_t)>& peek32) {
    const uint32_t mode = peek32(M->game);
    return mode >= 0x02000000u && mode < 0x02400000u && peek32(mode) == M->vt_title;
}

int title_clock(const std::function<uint32_t(uint32_t)>& peek32) {
    return game_mode_title(peek32) ? int(peek32(peek32(M->game) + 0x31Cu)) : -1;
}

bool game_mode_file_select(const std::function<uint32_t(uint32_t)>& peek32) {
    const uint32_t mode = peek32(M->game);
    return mode >= 0x02000000u && mode < 0x02400000u && peek32(mode) == M->vt_file_select;
}

int ui_mode(const std::function<uint32_t(uint32_t)>& peek32) {
    const uint32_t ui = peek32(M->ui);
    if (ui < 0x02000000u || ui >= 0x02400000u) return -2;
    return int(peek32(ui));
}

bool left_handed(const std::function<uint32_t(uint32_t)>& peek32) { return peek32(M->hand) == 1; }

bool select_release(const std::string& game_code, int revision) {
    if (game_code == "BKIE") A = &kUsa, M = &kModeUsa;
    else if (game_code == "BKIP" && revision == 0) A = &kEur, M = &kModeEur;
    else if (game_code == "BKIP" && revision == 1) A = &kEur1, M = &kModeEur1;
    else return false;
    return true;
}

// Wireless evidence (netplay investigation test tool): the `before` hooks on overlay 20's WM library in
// config/bkie/hooks.txt. Each logs the call to the PT_WM_LOG evidence log (engine/runtime/src/wireless_evidence.cpp)
// and returns; the recompiled body runs untouched. With PT_WM_LOG unset, wireless_evidence_enabled() is false and
// every hook returns at once. The line carries the guest cycle count (the DS frame is ~560,190 cycles) and the
// entry registers, so a recorded Battle session shows which WM entry points fired, in which order, and how often:
// the DataSharing family against the standard MP/port family is the distinction the evidence run exists to make.
namespace {
void st_wm_log(const char* name, NtrCpu* c) {
    if (!ntr::wireless_evidence_enabled()) return;
    char line[192];
    std::snprintf(line, sizeof line, "wm %s cycles=%lld r0=%08x r1=%08x r2=%08x r3=%08x", name,
                  (long long)c->cycles, c->r[0], c->r[1], c->r[2], c->r[3]);
    ntr::wireless_evidence_log(line);
}
}  // namespace
#define ST_WM_HOOK(hook, guest) \
    extern "C" void hook(NtrCpu* c) { st_wm_log(guest, c); }
ST_WM_HOOK(st_wm_initialize, "WM_Initialize")
ST_WM_HOOK(st_wm_set_parent_parameter, "WM_SetParentParameter")
ST_WM_HOOK(st_wm_start_parent, "WM_StartParent")
ST_WM_HOOK(st_wm_start_scan, "WM_StartScan")
ST_WM_HOOK(st_wm_start_connect, "WM_StartConnectEx")
ST_WM_HOOK(st_wm_set_game_info, "WM_SetGameInfo")
ST_WM_HOOK(st_wm_end, "WM_End")
ST_WM_HOOK(st_wm_start_data_sharing, "WM_StartDataSharing")
ST_WM_HOOK(st_wm_step_data_sharing, "WM_StepDataSharing")
ST_WM_HOOK(st_wm_end_data_sharing, "WM_EndDataSharing")
ST_WM_HOOK(st_wm_get_shared_data_addr, "WM_GetSharedDataAddress")
ST_WM_HOOK(st_wm_ds_receive_data, "WmDataSharingReceiveData")
ST_WM_HOOK(st_wm_start_key_sharing, "WM_StartKeySharing")
ST_WM_HOOK(st_wm_end_key_sharing, "WM_EndKeySharing")
ST_WM_HOOK(st_wm_start_mp, "WM_StartMP")
ST_WM_HOOK(st_wm_start_mp_ex, "WM_StartMPEx")
ST_WM_HOOK(st_wm_set_mp_data_to_port, "WM_SetMPDataToPortEx")
ST_WM_HOOK(st_wm_end_mp, "WM_EndMP")
ST_WM_HOOK(st_wm_set_port_callback, "WM_SetPortCallback")
ST_WM_HOOK(st_wm_read_mp_data, "WM_ReadMPData")
#undef ST_WM_HOOK
// WmReceiveFifo gets a custom body (v2): beside the entry registers it logs the first words of the
// indication buffer r1 points at (0x020de840 throughout run 1). Those words are the ARM7's own report —
// API id, error code, state code — which is where the radio layer announces a missed ack, a lost beacon
// or a disconnect. V1 logged only the registers, never the indication itself.
extern "C" void st_wm_receive_fifo(NtrCpu* c) {
    if (!ntr::wireless_evidence_enabled()) return;
    char line[320];
    if (ntr::evidence_addr_ok(c->r[1], 16)) {
        std::snprintf(line, sizeof line,
                      "wm WmReceiveFifo cycles=%lld r0=%08x r1=%08x r2=%08x r3=%08x ind=%08x,%08x,%08x,%08x",
                      (long long)c->cycles, c->r[0], c->r[1], c->r[2], c->r[3], ntr_rd32(c, c->r[1]),
                      ntr_rd32(c, c->r[1] + 4), ntr_rd32(c, c->r[1] + 8), ntr_rd32(c, c->r[1] + 12));
    } else {
        std::snprintf(line, sizeof line, "wm WmReceiveFifo cycles=%lld r0=%08x r1=%08x r2=%08x r3=%08x",
                      (long long)c->cycles, c->r[0], c->r[1], c->r[2], c->r[3]);
    }
    ntr::wireless_evidence_log(line);
}
// WMi_SendCommand: every WM call ends up sending its command buffer to the ARM7 through here; the buffer's
// first word is logged with it (the command code lives there), as the catch-all beside WmReceiveFifo.
extern "C" void st_wm_send_command(NtrCpu* c) {
    if (!ntr::wireless_evidence_enabled()) return;
    char line[224];
    std::snprintf(line, sizeof line, "wm WMi_SendCommand cycles=%lld r0=%08x cmd[0]=%08x r1=%08x r2=%08x r3=%08x",
                  (long long)c->cycles, c->r[0], ntr_rd32(c, c->r[0]), c->r[1], c->r[2], c->r[3]);
    ntr::wireless_evidence_log(line);
}

// Wireless evidence v2 (the comm-error chase, 2026-12-27): the v1 hooks above log call entries and rates
// only. The first evidence run's one defect — both games declaring a communication error at the same
// aligned instant after 58 s of in-sync battle, with every logged call healthy to the last step — is
// invisible to entry logs: a DataSharing payload going wrong-valued while arriving on time, or a call
// returning a failure the game acts on, shows nowhere. V2 adds, under the same PT_WM_LOG gate:
//
//   * `after` hooks (the recompiled body runs first; the hook then sees r0 = the return value and `args`
//     = the entry r0-r3) on the whole DataSharing family and on the session calls whose return the game
//     can act on. WM_SetGameInfo, WmReceiveFifo and WMi_SendCommand return void in the SDK, so there is
//     no return to capture for them; they stay entry-only above.
//   * A per-step FNV-1a hash of the DataSharing payload bytes, read-only over guest memory, taken as
//     WM_StepDataSharing returns: the shared area's per-node blocks (this side's own published block and
//     the blocks it holds for the peers sit side by side in that one area) and the receive staging buffer
//     (Step's r1; the area WmDataSharingReceiveData fills). Block addresses are learned from
//     WM_GetSharedDataAddress's returns (logged as `dsmap` when first seen or changed); the per-node
//     length starts at WM_StartDataSharing's r3 (0x40 in the Dec 27 run) and is corrected by the stride
//     between learned block addresses once two are known. The same guest bytes hash identically in both
//     windows, keyed by a per-session step counter, so a divergence — a side's published block differing
//     from what the peer received for the same step, or a received block freezing while steps continue —
//     is directly readable across the two logs. Hashing never writes guest memory.
//   * The step line also carries both areas' head words raw (shw0/rvw0), and WmReceiveFifo's hook logs
//     the indication buffer's first words (ind=). Together with the return codes, that is what lets the
//     next run CLASSIFY the error: a radio-layer give-up (missed ack, lost beacon, disconnect) shows in
//     the indication words, a step return code, or a head-word bitmap losing a player's bit, while the
//     game's own payload check tripping shows as delivered-set hashes diverging with all of those clean.
namespace {
constexpr uint32_t kDsNodes = 4;     // Battle fields at most 4 nodes; run 1 saw aids 0-3 on both sides
constexpr uint32_t kDsMaxAid = 16;   // learned-mapping table size (aids past kDsNodes are still recorded)
uint32_t g_ds_step = 0;              // WM_StepDataSharing calls since WM_StartDataSharing returned
uint32_t g_ds_len_hint = 0;          // per-node bytes from StartDataSharing's r3; 0 = none captured
uint32_t g_ds_shared_base = 0;       // shared area base, from StepDataSharing's r2 (for the End hash)
uint32_t g_ds_block[kDsMaxAid] = {}; // aid -> shared-area block address, from GetSharedDataAddress returns

bool ds_addr_ok(uint32_t a, uint32_t len) { return ntr::evidence_addr_ok(a, len); }

// The payload hash itself (FNV-1a over guest bytes) lives in ntr/evidence_hash.hpp, so the standalone
// smoke test compiles the same code these hooks run.
uint32_t ds_fnv1a(NtrCpu* c, uint32_t addr, uint32_t len) { return ntr::evidence_fnv1a(c, addr, len); }

// The stride between neighbouring learned block addresses, when it is in a sane range; 0 = not known.
uint32_t ds_stride() {
    for (uint32_t a = 0; a + 1 < kDsMaxAid; a++) {
        if (g_ds_block[a] && g_ds_block[a + 1]) {
            const uint32_t d = g_ds_block[a + 1] - g_ds_block[a];
            if (d >= 16 && d <= 512) return d;
        }
    }
    return 0;
}

uint32_t ds_node_len() {
    if (const uint32_t s = ds_stride()) return s;
    if (g_ds_len_hint) return g_ds_len_hint;
    return 64;
}

// Formats one hash field: the hash, or -------- when the area is not readable guest RAM.
void ds_hash_field(char* out, size_t cap, NtrCpu* c, uint32_t addr, uint32_t len) {
    if (ds_addr_ok(addr, len))
        std::snprintf(out, cap, "%08x", ds_fnv1a(c, addr, len));
    else
        std::snprintf(out, cap, "--------");
}

void st_wm_ret(const char* name, NtrCpu* c) {
    if (!ntr::wireless_evidence_enabled()) return;
    char line[160];
    std::snprintf(line, sizeof line, "wm %s ret=%08x cycles=%lld", name, c->r[0], (long long)c->cycles);
    ntr::wireless_evidence_log(line);
}
}  // namespace
#define ST_WM_RET_HOOK(hook, guest) \
    extern "C" void hook(NtrCpu* c, const uint32_t* args) { (void)args; st_wm_ret(guest, c); }
ST_WM_RET_HOOK(st_wm_initialize_ret, "WM_Initialize")
ST_WM_RET_HOOK(st_wm_set_parent_parameter_ret, "WM_SetParentParameter")
ST_WM_RET_HOOK(st_wm_start_parent_ret, "WM_StartParent")
ST_WM_RET_HOOK(st_wm_start_scan_ret, "WM_StartScan")
ST_WM_RET_HOOK(st_wm_start_connect_ret, "WM_StartConnectEx")
ST_WM_RET_HOOK(st_wm_end_ret, "WM_End")
ST_WM_RET_HOOK(st_wm_ds_receive_data_ret, "WmDataSharingReceiveData")
ST_WM_RET_HOOK(st_wm_start_key_sharing_ret, "WM_StartKeySharing")
ST_WM_RET_HOOK(st_wm_end_key_sharing_ret, "WM_EndKeySharing")
ST_WM_RET_HOOK(st_wm_start_mp_ret, "WM_StartMP")
ST_WM_RET_HOOK(st_wm_start_mp_ex_ret, "WM_StartMPEx")
ST_WM_RET_HOOK(st_wm_set_mp_data_to_port_ret, "WM_SetMPDataToPortEx")
ST_WM_RET_HOOK(st_wm_end_mp_ret, "WM_EndMP")
ST_WM_RET_HOOK(st_wm_set_port_callback_ret, "WM_SetPortCallback")
ST_WM_RET_HOOK(st_wm_read_mp_data_ret, "WM_ReadMPData")
#undef ST_WM_RET_HOOK

extern "C" void st_wm_start_data_sharing_ret(NtrCpu* c, const uint32_t* args) {
    if (!ntr::wireless_evidence_enabled()) return;
    g_ds_step = 0;
    g_ds_shared_base = 0;
    std::memset(g_ds_block, 0, sizeof g_ds_block);
    g_ds_len_hint = (args[3] >= 16 && args[3] <= 256) ? args[3] : 0;
    char line[448];
    if (ds_addr_ok(args[0], 32)) {
        // The dsInfo struct's first words (the buffer pointers live there), once per session, so the
        // record can tie the hashed areas to the struct the game passed in.
        std::snprintf(line, sizeof line,
                      "wm WM_StartDataSharing ret=%08x cycles=%lld dsinfo=%08x "
                      "w=%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x len_hint=%u",
                      c->r[0], (long long)c->cycles, args[0], ntr_rd32(c, args[0]), ntr_rd32(c, args[0] + 4),
                      ntr_rd32(c, args[0] + 8), ntr_rd32(c, args[0] + 12), ntr_rd32(c, args[0] + 16),
                      ntr_rd32(c, args[0] + 20), ntr_rd32(c, args[0] + 24), ntr_rd32(c, args[0] + 28),
                      g_ds_len_hint);
    } else {
        std::snprintf(line, sizeof line, "wm WM_StartDataSharing ret=%08x cycles=%lld dsinfo=%08x len_hint=%u",
                      c->r[0], (long long)c->cycles, args[0], g_ds_len_hint);
    }
    ntr::wireless_evidence_log(line);
}

extern "C" void st_wm_step_data_sharing_ret(NtrCpu* c, const uint32_t* args) {
    if (!ntr::wireless_evidence_enabled()) return;
    const uint32_t recv_base = args[1], shared_base = args[2];
    if (shared_base) g_ds_shared_base = shared_base;
    const uint32_t len = ds_node_len();
    char shared[16], recv[16], node[kDsNodes][16];
    ds_hash_field(shared, sizeof shared, c, shared_base, len * kDsNodes);
    ds_hash_field(recv, sizeof recv, c, recv_base, len * kDsNodes);
    for (uint32_t a = 0; a < kDsNodes; a++) {
        // The learned block address wins; until it is known, the block is the a-th slice of the area.
        const uint32_t addr = g_ds_block[a] ? g_ds_block[a] : shared_base + a * len;
        ds_hash_field(node[a], sizeof node[a], c, addr, len);
    }
    // The head words of both areas, raw: if the library keeps the step's per-player received bitmap at
    // the head of either area (the classification signal for a radio-layer give-up), it is readable
    // verbatim here rather than folded into a hash.
    const uint32_t shw0 = ds_addr_ok(shared_base, 4) ? ntr_rd32(c, shared_base) : 0;
    const uint32_t rvw0 = ds_addr_ok(recv_base, 4) ? ntr_rd32(c, recv_base) : 0;
    char line[448];
    std::snprintf(line, sizeof line,
                  "wm WM_StepDataSharing step=%u cycles=%lld ret=%08x len=%u shared=%s n0=%s n1=%s n2=%s "
                  "n3=%s recv=%s shw0=%08x rvw0=%08x",
                  g_ds_step, (long long)c->cycles, c->r[0], len, shared, node[0], node[1], node[2], node[3],
                  recv, shw0, rvw0);
    ntr::wireless_evidence_log(line);
    g_ds_step++;
}

extern "C" void st_wm_end_data_sharing_ret(NtrCpu* c, const uint32_t* args) {
    (void)args;
    if (!ntr::wireless_evidence_enabled()) return;
    const uint32_t len = ds_node_len();
    char shared[16];
    ds_hash_field(shared, sizeof shared, c, g_ds_shared_base, len * kDsNodes);
    char line[224];
    std::snprintf(line, sizeof line, "wm WM_EndDataSharing ret=%08x cycles=%lld steps=%u len=%u final_shared=%s",
                  c->r[0], (long long)c->cycles, g_ds_step, len, shared);
    ntr::wireless_evidence_log(line);
}

extern "C" void st_wm_get_shared_data_addr_ret(NtrCpu* c, const uint32_t* args) {
    if (!ntr::wireless_evidence_enabled()) return;
    const uint32_t addr = c->r[0], aid = args[2];
    if (aid < kDsMaxAid && ds_addr_ok(addr, 4) && g_ds_block[aid] != addr) {
        g_ds_block[aid] = addr;
        char line[128];
        std::snprintf(line, sizeof line, "wm dsmap aid=%u addr=%08x", aid, addr);
        ntr::wireless_evidence_log(line);
    }
    st_wm_ret("WM_GetSharedDataAddress", c);
}

void* find_hook(const char* name) {
    static const struct {
        const char* name;
        void* fn;
    } kHooks[] = {
        {"st_os_irq_handler", reinterpret_cast<void*>(&st_os_irq_handler)},
        {"st_perspective_aspect", reinterpret_cast<void*>(&st_perspective_aspect)},
        {"st_load_mtx44", reinterpret_cast<void*>(&st_load_mtx44)},
        {"st_camera_planes", reinterpret_cast<void*>(&st_camera_planes)},
        {"st_dsprot_detect", reinterpret_cast<void*>(&st_dsprot_detect)},
        {"st_dsprot_detect_not", reinterpret_cast<void*>(&st_dsprot_detect_not)},
        {"st_stick_move", reinterpret_cast<void*>(&st_stick_move)},
        {"st_pad_field", reinterpret_cast<void*>(&st_pad_field)},
        {"st_freecam_restore", reinterpret_cast<void*>(&st_freecam_restore)},
        {"st_freecam_place", reinterpret_cast<void*>(&st_freecam_place)},
        {"st_freecam_angle", reinterpret_cast<void*>(&st_freecam_angle)},
        {"st_pad_move", reinterpret_cast<void*>(&st_pad_move)},
        {"st_pad_action", reinterpret_cast<void*>(&st_pad_action)},
        {"st_pad_a_hold", reinterpret_cast<void*>(&st_pad_a_hold)},
        {"st_pad_a_tap", reinterpret_cast<void*>(&st_pad_a_tap)},
        {"st_pad_roll", reinterpret_cast<void*>(&st_pad_roll)},
        {"st_pad_by", reinterpret_cast<void*>(&st_pad_by)},
        {"st_pad_call_move", reinterpret_cast<void*>(&st_pad_call_move)},
        {"st_pad_call_action", reinterpret_cast<void*>(&st_pad_call_action)},
        {"st_pad_call_by", reinterpret_cast<void*>(&st_pad_call_by)},
        {"st_pad_keys_load", reinterpret_cast<void*>(&st_pad_keys_load)},
        {"st_pad_keys_right", reinterpret_cast<void*>(&st_pad_keys_right)},
        {"st_pad_keys_down", reinterpret_cast<void*>(&st_pad_keys_down)},
        {"st_pad_keys_select", reinterpret_cast<void*>(&st_pad_keys_select)},
        {"st_pad_keys_load93", reinterpret_cast<void*>(&st_pad_keys_load93)},
        {"st_pad_keys_left", reinterpret_cast<void*>(&st_pad_keys_left)},
        {"st_train_speed", reinterpret_cast<void*>(&st_train_speed)},
        {"st_zelda_step_pre", reinterpret_cast<void*>(&st_zelda_step_pre)},
        {"st_zelda_step_post", reinterpret_cast<void*>(&st_zelda_step_post)},
        {"st_zelda_pathdraw", reinterpret_cast<void*>(&st_zelda_pathdraw)},
        {"st_zelda_pathmark", reinterpret_cast<void*>(&st_zelda_pathmark)},
        {"st_dev_warp_request", reinterpret_cast<void*>(&st_dev_warp_request)},
        {"st_warp_scene_request", reinterpret_cast<void*>(&st_warp_scene_request)},
        {"st_warp_scene_load", reinterpret_cast<void*>(&st_warp_scene_load)},
        {"st_warp_adv_update", reinterpret_cast<void*>(&st_warp_adv_update)},
        {"st_bmg_entry", reinterpret_cast<void*>(&st_bmg_entry)},
        {"ntr_nitro_save_context", reinterpret_cast<void*>(&ntr_nitro_save_context)},
        {"ntr_nitro_load_context", reinterpret_cast<void*>(&ntr_nitro_load_context)},
        {"ntr_nitro_init_context", reinterpret_cast<void*>(&ntr_nitro_init_context)},
        {"ntr_arm7_save_context", reinterpret_cast<void*>(&ntr_arm7_save_context)},
        {"ntr_arm7_load_context", reinterpret_cast<void*>(&ntr_arm7_load_context)},
        {"ntr_arm7_init_context", reinterpret_cast<void*>(&ntr_arm7_init_context)},
        {"ntr_arm7_irq_handler", reinterpret_cast<void*>(&ntr_arm7_irq_handler)},
        {"ntr_arm7_nested_switch", reinterpret_cast<void*>(&ntr_arm7_nested_switch)},
        {"st_text_obj_init", reinterpret_cast<void*>(&st_text_obj_init)},
        {"st_text_obj_deinit", reinterpret_cast<void*>(&st_text_obj_deinit)},
        {"st_text_clear", reinterpret_cast<void*>(&st_text_clear)},
        {"st_text_obj_clear", reinterpret_cast<void*>(&st_text_obj_clear)},
        {"st_text_clear_area", reinterpret_cast<void*>(&st_text_clear_area)},
        {"st_text_draw_char", reinterpret_cast<void*>(&st_text_draw_char)},
        {"st_text_obj_draw", reinterpret_cast<void*>(&st_text_obj_draw)},
        {"st_text_oam_flush", reinterpret_cast<void*>(&st_text_oam_flush)},
        {"st_flute_touch_active", reinterpret_cast<void*>(&st_flute_touch_active)},
        {"st_flute_update", reinterpret_cast<void*>(&st_flute_update)},
        {"st_flute_screen", reinterpret_cast<void*>(&st_flute_screen)},
        {"st_duet_update", reinterpret_cast<void*>(&st_duet_update)},
        {"st_duet_judge", reinterpret_cast<void*>(&st_duet_judge)},
        {"st_wm_initialize", reinterpret_cast<void*>(&st_wm_initialize)},
        {"st_wm_set_parent_parameter", reinterpret_cast<void*>(&st_wm_set_parent_parameter)},
        {"st_wm_start_parent", reinterpret_cast<void*>(&st_wm_start_parent)},
        {"st_wm_start_scan", reinterpret_cast<void*>(&st_wm_start_scan)},
        {"st_wm_start_connect", reinterpret_cast<void*>(&st_wm_start_connect)},
        {"st_wm_set_game_info", reinterpret_cast<void*>(&st_wm_set_game_info)},
        {"st_wm_end", reinterpret_cast<void*>(&st_wm_end)},
        {"st_wm_start_data_sharing", reinterpret_cast<void*>(&st_wm_start_data_sharing)},
        {"st_wm_step_data_sharing", reinterpret_cast<void*>(&st_wm_step_data_sharing)},
        {"st_wm_end_data_sharing", reinterpret_cast<void*>(&st_wm_end_data_sharing)},
        {"st_wm_get_shared_data_addr", reinterpret_cast<void*>(&st_wm_get_shared_data_addr)},
        {"st_wm_ds_receive_data", reinterpret_cast<void*>(&st_wm_ds_receive_data)},
        {"st_wm_start_key_sharing", reinterpret_cast<void*>(&st_wm_start_key_sharing)},
        {"st_wm_end_key_sharing", reinterpret_cast<void*>(&st_wm_end_key_sharing)},
        {"st_wm_start_mp", reinterpret_cast<void*>(&st_wm_start_mp)},
        {"st_wm_start_mp_ex", reinterpret_cast<void*>(&st_wm_start_mp_ex)},
        {"st_wm_set_mp_data_to_port", reinterpret_cast<void*>(&st_wm_set_mp_data_to_port)},
        {"st_wm_end_mp", reinterpret_cast<void*>(&st_wm_end_mp)},
        {"st_wm_set_port_callback", reinterpret_cast<void*>(&st_wm_set_port_callback)},
        {"st_wm_read_mp_data", reinterpret_cast<void*>(&st_wm_read_mp_data)},
        {"st_wm_receive_fifo", reinterpret_cast<void*>(&st_wm_receive_fifo)},
        {"st_wm_send_command", reinterpret_cast<void*>(&st_wm_send_command)},
        {"st_wm_initialize_ret", reinterpret_cast<void*>(&st_wm_initialize_ret)},
        {"st_wm_set_parent_parameter_ret", reinterpret_cast<void*>(&st_wm_set_parent_parameter_ret)},
        {"st_wm_start_parent_ret", reinterpret_cast<void*>(&st_wm_start_parent_ret)},
        {"st_wm_start_scan_ret", reinterpret_cast<void*>(&st_wm_start_scan_ret)},
        {"st_wm_start_connect_ret", reinterpret_cast<void*>(&st_wm_start_connect_ret)},
        {"st_wm_end_ret", reinterpret_cast<void*>(&st_wm_end_ret)},
        {"st_wm_start_data_sharing_ret", reinterpret_cast<void*>(&st_wm_start_data_sharing_ret)},
        {"st_wm_step_data_sharing_ret", reinterpret_cast<void*>(&st_wm_step_data_sharing_ret)},
        {"st_wm_end_data_sharing_ret", reinterpret_cast<void*>(&st_wm_end_data_sharing_ret)},
        {"st_wm_get_shared_data_addr_ret", reinterpret_cast<void*>(&st_wm_get_shared_data_addr_ret)},
        {"st_wm_ds_receive_data_ret", reinterpret_cast<void*>(&st_wm_ds_receive_data_ret)},
        {"st_wm_start_key_sharing_ret", reinterpret_cast<void*>(&st_wm_start_key_sharing_ret)},
        {"st_wm_end_key_sharing_ret", reinterpret_cast<void*>(&st_wm_end_key_sharing_ret)},
        {"st_wm_start_mp_ret", reinterpret_cast<void*>(&st_wm_start_mp_ret)},
        {"st_wm_start_mp_ex_ret", reinterpret_cast<void*>(&st_wm_start_mp_ex_ret)},
        {"st_wm_set_mp_data_to_port_ret", reinterpret_cast<void*>(&st_wm_set_mp_data_to_port_ret)},
        {"st_wm_end_mp_ret", reinterpret_cast<void*>(&st_wm_end_mp_ret)},
        {"st_wm_set_port_callback_ret", reinterpret_cast<void*>(&st_wm_set_port_callback_ret)},
        {"st_wm_read_mp_data_ret", reinterpret_cast<void*>(&st_wm_read_mp_data_ret)},
    };
    for (const auto& h : kHooks)
        if (std::strcmp(h.name, name) == 0) return h.fn;
    return nullptr;
}

void set_wide_extra(int extra) {
    g_aspect = extra > 0 ? uint32_t(((256 + 2 * extra) * 4096 + 96) / 192) : 0x1555u;
}

void set_flute_override(int pipe, bool blow) {
    g_flute_pipe.store(pipe, std::memory_order_relaxed);
    g_flute_blow.store(blow, std::memory_order_relaxed);
}

void set_flute_breath(Breath breath) { g_flute_breath.store(breath, std::memory_order_relaxed); }

int flute_pipe() { return g_mouth_pipe.load(std::memory_order_relaxed); }

void set_flute_auto_blow(bool on) { g_flute_auto_blow.store(on, std::memory_order_relaxed); }

void set_flute_auto_duet(bool on) {
    g_flute_auto_duet.store(on, std::memory_order_relaxed);
    if (!on) clear_duet_override();
}

bool flute_frame() {
    const int age = g_flute_age.load(std::memory_order_relaxed);
    if (age < (1 << 20)) g_flute_age.store(age + 1, std::memory_order_relaxed);
    return age < 10;  // (a few frames' grace: the flute's update may skip a frame)
}

void duet_frame() {
    const int n = g_duet_live.load(std::memory_order_relaxed);
    if (n <= 0) return;
    g_duet_live.store(n - 1, std::memory_order_relaxed);
    if (n == 1) clear_duet_override();  // (the duet's update has not run for a second: the duet is over)
}

void clear_duet_override() {
    g_duet_pipe.store(-1, std::memory_order_relaxed);
    g_duet_blow.store(false, std::memory_order_relaxed);
    g_duet_turn.store(false, std::memory_order_relaxed);
}

}  // namespace st

// ntr::game (game.hpp): the hooks, by name.
void* ntr::game::find_hook(const char* name) { return st::find_hook(name); }
