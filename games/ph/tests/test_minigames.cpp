// Phantom Hourglass mini-game adapters (PR 7):
//   - Ghost Ship chase steering wheel arc geometry & optional PR 4 heading hook
//   - Fishing pull/reel strokes via StrokeEmitter
//   - Salvage Arm relative steering fallback when !rb.valid / non-USA
//   - Temple of the Ocean King FloorPicker navigation & selection
#include <cmath>
#include <cstdio>
#include <vector>

#include "ntr/recomp.h"
#include "ph_boat.hpp"
#include "ph_minigames.hpp"
#include "ph_temple.hpp"

// Stubs for ph_temple.cpp's runtime hook symbols (not exercised in unit tests).
extern "C" {
uint32_t ntr_read32_slow(NtrCpu*, uint32_t) { return 0; }
uint32_t ntr_read8_slow(NtrCpu*, uint32_t) { return 0; }
void ntr_write32_slow(NtrCpu*, uint32_t, uint32_t) {}
void ntr_write8_slow(NtrCpu*, uint32_t, uint32_t) {}
}
namespace ph::warp {
bool take(NtrCpu*, uint32_t) { return false; }
}  // namespace ph::warp

static int failures = 0;
#define CHECK(cond)                                                                       \
    do {                                                                                  \
        if (!(cond)) {                                                                    \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                                                   \
        }                                                                                 \
    } while (0)

namespace {

float g_hook_steer = 0.0f;
int g_hook_calls = 0;
bool fake_heading_hook(float steer_x) {
    g_hook_calls++;
    g_hook_steer = steer_x;
    return true;
}

void test_ghost_wheel_arc() {
    using namespace ph::minigames;
    GhostWheel w;
    CHECK(!w.step(false, 1.0f).on);
    CHECK(!w.step(true, 0.0f).on);  // neutral: no touch
    ntr::TouchPoint t;
    for (int i = 0; i < 15; i++) {
        t = w.step(true, 1.0f);
        CHECK(t.on);
        const float r = std::hypot(float(t.x - kWheelCenterX), float(t.y - kWheelCenterY));
        CHECK(std::fabs(r - kWheelRadius) < 2.0f);
    }
    CHECK(w.angle() > 0.5f && t.x > kWheelCenterX);
    // Let go: returns smoothly toward center and lifts once centered.
    for (int i = 0; i < 40 && t.on; i++) t = w.step(true, 0.0f);
    CHECK(!t.on && !w.down() && std::fabs(w.angle()) < 0.05f);
    // Optional heading hook delegation.
    g_hook_calls = 0;
    w.set_heading_hook(fake_heading_hook);
    t = w.step(true, -0.75f);
    CHECK(!t.on && w.using_hook() && g_hook_calls == 1 && std::fabs(g_hook_steer + 0.75f) < 0.01f);
}

void test_fishing_strokes() {
    using namespace ph::minigames;
    Fishing f;
    FishingIn in;
    CHECK(!f.step(in).on);
    in.active = true;
    CHECK(!f.step(in).on);  // idle
    // Directional rod pull
    in.stick_x = 1.0f, in.stick_y = 0.0f;
    ntr::TouchPoint t;
    for (int i = 0; i < 10; i++) t = f.step(in);
    CHECK(t.on && t.x > kFishCenterX + 10);
    // Hook-set snap upward
    in.action_pressed = true;
    in.action_held = true;
    in.stick_x = 0.0f;
    t = f.step(in);
    CHECK(t.on && f.hook_setting());
    in.action_pressed = false;
    for (int i = 0; i < kFishHookFrames; i++) t = f.step(in);
    CHECK(t.on && t.y < kFishCenterY);
    // Reeling: continuous circular crank motion
    const int x0 = t.x, y0 = t.y;
    for (int i = 0; i < 12; i++) t = f.step(in);
    CHECK(t.on && f.reeling());
    CHECK(t.x != x0 || t.y != y0);
    // Release lifts pen cleanly
    in.action_held = false;
    for (int i = 0; i < 10 && t.on; i++) t = f.step(in);
    CHECK(!t.on);
}

void test_salvage_relative_fallback() {
    using namespace ph::boat;
    // Non-USA release has no verified salvage address -> fallback must steer smoothly without readback.
    CHECK(!addresses_for("AZEP", 0).salvage);
    Salvage s;
    CHECK(!s.step_relative(false, 1.0f, 0.0f).on);
    CHECK(!s.step_relative(true, 0.0f, 0.0f).on);
    ntr::TouchPoint t = s.step_relative(true, 1.0f, 0.0f);
    CHECK(t.on && s.using_relative() && t.x > kSlideX);
    for (int i = 0; i < 30; i++) t = s.step_relative(true, 1.0f, 1.0f);
    CHECK(t.on && t.x == kSlideX + kSlideW && t.y == kSlideY + kSlideH);
    // Return to neutral eases back to center and lifts.
    for (int i = 0; i < 40 && t.on; i++) t = s.step_relative(true, 0.0f, 0.0f);
    CHECK(!t.on && !s.down());
}

void test_temple_floor_picker() {
    using namespace ph::temple;
    const std::vector<int> floors{-1, 2, 4, 7};
    FloorPicker p;
    PickerInput in;
    CHECK(!p.step(in, floors, -1).active);
    in.open = true;
    PickerOutput out = p.step(in, floors, 2);
    CHECK(out.active && out.cursor == 1 && out.chosen_map == 2);
    // Navigate down twice -> 7
    in.nav = +1;
    out = p.step(in, floors, 2);
    CHECK(out.cursor == 2 && out.chosen_map == 4);
    out = p.step(in, floors, 2);
    CHECK(out.cursor == 3 && out.chosen_map == 7);
    // Wrap around -> -1 (B1)
    out = p.step(in, floors, 2);
    CHECK(out.cursor == 0 && out.chosen_map == -1);
    // Navigate up -> wrap back to 7
    in.nav = -1;
    out = p.step(in, floors, 2);
    CHECK(out.cursor == 3 && out.chosen_map == 7);
    // Confirm with A
    in.nav = 0;
    in.confirm_pressed = true;
    out = p.step(in, floors, 2);
    CHECK(out.confirmed && !out.active && out.chosen_map == 7);
    // Cancel with B
    in.confirm_pressed = false;
    in.cancel_pressed = true;
    out = p.step(in, floors, 2);
    CHECK(out.cancelled && !out.active);
    // Mouse click directly on row 2 (floor 4)
    in.cancel_pressed = false;
    in.mouse_clicked = true;
    in.mouse_x = float(FloorPicker::kListX + 20);
    in.mouse_y = float(FloorPicker::kListY + 2 * FloorPicker::kRowH + 5);
    out = p.step(in, floors, -1);
    CHECK(out.confirmed && out.cursor == 2 && out.chosen_map == 4);
}

}  // namespace

int main() {
    test_ghost_wheel_arc();
    test_fishing_strokes();
    test_salvage_relative_fallback();
    test_temple_floor_picker();
    if (failures) {
        std::fprintf(stderr, "test_minigames: %d check(s) failed\n", failures);
        return 1;
    }
    std::puts("test_minigames: all passed");
    return 0;
}
