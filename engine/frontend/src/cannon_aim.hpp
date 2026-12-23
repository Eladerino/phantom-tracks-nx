// Vehicle cannon aiming (Phantom Hourglass ship, Spirit Tracks train): decoupled from ntr::Pointer so gamepad,
// mouse, keyboard and touch operate as native aiming devices without showing the virtual stylus.
// Pure logic, no SDL/GL (engine/tests/test_cannon_aim.cpp).
#pragma once

#include <cstdint>

namespace ntr {

enum class CannonSource : uint8_t {
    None,
    Stick,
    Mouse,
    Keyboard,
    Touch,
};

struct CannonRaw {
    bool active = false;            // driving a cannon-equipped vehicle (false resets state)
    bool use_right_stick = false;   // false: L-stick (ST train, PH route mode); true: R-stick (PH free sailing)
    bool show_idle = false;         // show reticle at ahead/last point even before first move (e.g. gamepad connected)
    float lx = 0, ly = 0;           // left stick, -1..1, y down
    float rx = 0, ry = 0;           // right stick, -1..1, y down
    bool fire_held = false;         // gamepad/keyboard Fire held (kVbFire: A / F)
    bool fire_pressed = false;      // optional explicit Fire edge (OR'd with rising edge of fire_held)
    float kb_dx = 0, kb_dy = 0;     // optional keyboard aim offset (-1..1, y down)
    float mouse_x = 0, mouse_y = 0; // cursor in DS coords (-wide_extra..255+wide_extra x 0..191)
    bool mouse_valid = false;       // cursor is over the touch/bottom screen
    bool mouse_left = false;        // left mouse button held (semantic fire)
    bool mouse_right = false;       // right mouse button held (camera drag, never aim/fire)
    float mouse_dx = 0, mouse_dy = 0; // relative mouse motion this frame (window pixels)
    bool touch_tap = false;         // viewport touch tap this frame (ZoneKind::Viewport)
    float touch_x = 0, touch_y = 0; // tap point in DS coords
    float origin_x = 128, origin_y = 120; // cannon origin for edge_safe_touch (DS pixels)
    float ahead_x = 128, ahead_y = 80;    // default straight-ahead shot point (DS pixels)
    int wide_extra = 0;             // widescreen pixels each side of the 256px DS screen
    int aim_speed = 2;              // Aim speed setting (0..4, default 2 -> aim_speed_px)
};

struct CannonOut {
    float x = 128, y = 80;          // reticle position in DS coords (-wide_extra..255+wide_extra x 0..191)
    int tap_x = 128, tap_y = 80;    // edge_safe_touch-clamped shot coordinates (DS pixels)
    bool active = false;            // cannon aim is active this frame
    bool shown = false;             // draw_cannon_reticle should draw the crosshair
    bool aim_valid = false;         // tap_x/tap_y hold a valid shot point
    bool fire_pressed = false;      // shot edge this frame (stick/keyboard/mouse-left/touch)
    bool fire_held = false;         // fire held this frame
    bool mouse_right_drag = false;  // right mouse button held for camera orbit
    float look_dx = 0, look_dy = 0; // camera motion from mouse right-drag (window pixels)
    CannonSource source = CannonSource::None;
};

class CannonAim {
public:
    static constexpr float kDeadZone = 0.20f;
    static constexpr float kMouseMoveEps = 0.25f;

    CannonOut step(const CannonRaw& raw);
    void reset();

    float x() const { return x_; }
    float y() const { return y_; }
    bool active() const { return active_; }
    CannonSource source() const { return source_; }

private:
    bool active_ = false;
    float x_ = 128.0f, y_ = 80.0f;
    CannonSource source_ = CannonSource::None;
    bool has_last_mouse_ = false;
    float last_mouse_x_ = 0.0f, last_mouse_y_ = 0.0f;
    bool last_mouse_left_ = false;
    bool last_fire_held_ = false;
};

}  // namespace ntr
