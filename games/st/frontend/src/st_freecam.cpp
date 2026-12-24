// Spirit Tracks's free camera (st_freecam.hpp).
#include "st_freecam.hpp"

#include "ntr/recomp.h"

namespace st::freecam {

namespace {
ntr::freecam::FreeCam g_state;
bool g_enabled = false;
uint32_t g_play_camera = 0;
// The camera swung: the position the game gave it, the one put in its place, and the turn.
struct Swung {
    uint32_t cam = 0, game[3] = {}, placed[3] = {}, turn = 0;  // (cam 0: none)
} g_swung;
}  // namespace

ntr::freecam::FreeCam& state() { return g_state; }
void set_enabled(bool on) { g_enabled = on; }
bool enabled() { return g_enabled; }
void note_play_camera(uint32_t camera) { g_play_camera = camera; }
uint32_t play_camera() { return g_play_camera; }
uint32_t turn_of(uint32_t camera) { return camera && camera == g_swung.cam ? g_swung.turn : 0; }

}  // namespace st::freecam

using namespace st::freecam;
namespace detail = ntr::freecam::detail;

// Overlay 0 0x02077C24 (BKIE), `before`: the camera's update (r0: the camera) starts from the game's own position.
extern "C" void st_freecam_restore(NtrCpu* c) {
    const uint32_t cam = c->r[0];
    if (!g_swung.cam || cam != g_swung.cam) return;
    bool ours = true;  // (not when the game, or a loaded state, has moved it since)
    for (int i = 0; i < 3; i++) ours = ours && ntr_rd32(c, cam + kPos + 4 * i) == g_swung.placed[i];
    for (int i = 0; ours && i < 3; i++) ntr_wr32(c, cam + kPos + 4 * i, g_swung.game[i]);
    g_swung.cam = 0;
}

// Overlay 0 0x02077E7C (BKIE) in the same function, `at`: the camera (r10) has its position for this frame.
extern "C" int st_freecam_place(NtrCpu* c) {
    const uint32_t cam = c->r[10];
    const ntr::freecam::FreeCam& fc = g_state;
    if (!g_enabled || cam != g_play_camera || !detail::in_ram(cam) || fc.weight() < 0.002f) return 0;
    float p[3], l[3], np[3];
    for (int i = 0; i < 3; i++)
        p[i] = detail::q12(ntr_rd32(c, cam + kPos + 4 * i)), l[i] = detail::q12(ntr_rd32(c, cam + kTarget + 4 * i));
    int32_t m[12];  // (the game makes its own from the position)
    const float yaw = fc.yaw() * fc.weight();
    if (!ntr::freecam::orbit(p, l, yaw, fc.height() * fc.weight(), np, m)) return 0;
    g_swung.cam = cam, g_swung.turn = uint32_t(ntr::freecam::game_angle(yaw));
    for (int i = 0; i < 3; i++) {
        g_swung.game[i] = ntr_rd32(c, cam + kPos + 4 * i), g_swung.placed[i] = uint32_t(detail::to_q12(np[i]));
        ntr_wr32(c, cam + kPos + 4 * i, g_swung.placed[i]);
    }
    return 0;
}

// Overlay 0 0x02078678 (BKIE), `after` (args[0]: the camera; r0: its angle, 16 bits signed).
extern "C" void st_freecam_angle(NtrCpu* c, const uint32_t* args) {
    if (const uint32_t turn = turn_of(args[0])) c->r[0] = uint32_t(int32_t(int16_t((c->r[0] + turn) & 0xFFFF)));
}
