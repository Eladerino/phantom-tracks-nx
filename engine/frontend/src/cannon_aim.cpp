#include "cannon_aim.hpp"

#include <algorithm>
#include <cmath>

#include "item_aim.hpp"
#include "vehicle_input.hpp"

namespace ntr {

void CannonAim::reset() {
    active_ = false;
    x_ = 128.0f;
    y_ = 80.0f;
    source_ = CannonSource::None;
    has_last_mouse_ = false;
    last_mouse_x_ = 0.0f;
    last_mouse_y_ = 0.0f;
    last_mouse_left_ = false;
    last_fire_held_ = false;
}

CannonOut CannonAim::step(const CannonRaw& raw) {
    CannonOut out;
    if (!raw.active) {
        reset();
        return out;
    }

    const float margin = float(std::max(0, raw.wide_extra));
    const auto clamp_pos = [margin](float& x, float& y) {
        x = std::clamp(x, -margin, 255.0f + margin);
        y = std::clamp(y, 0.0f, 191.0f);
    };

    if (!active_) {
        active_ = true;
        x_ = raw.ahead_x;
        y_ = raw.ahead_y;
        clamp_pos(x_, y_);
        source_ = CannonSource::None;
    }

    const float speed = aim_speed_px(raw.aim_speed);

    // Right-drag orbits/turns the camera and never aims or fires.
    if (raw.mouse_right) {
        out.mouse_right_drag = true;
        out.look_dx = raw.mouse_dx;
        out.look_dy = raw.mouse_dy;
    }

    const bool mouse_left_edge = raw.mouse_left && !last_mouse_left_ && raw.mouse_valid && !raw.mouse_right;
    const bool fire_btn_edge = raw.fire_pressed || (raw.fire_held && !last_fire_held_);
    const bool mouse_moved = raw.mouse_valid && has_last_mouse_ &&
                             std::hypot(raw.mouse_x - last_mouse_x_, raw.mouse_y - last_mouse_y_) > kMouseMoveEps;

    // 1. Touch viewport tap directly sets aim and fires.
    if (raw.touch_tap) {
        x_ = raw.touch_x;
        y_ = raw.touch_y;
        source_ = CannonSource::Touch;
        out.fire_pressed = true;
    }

    // 2. Mouse left-click directly aims and fires without dragging.
    if (mouse_left_edge) {
        x_ = raw.mouse_x;
        y_ = raw.mouse_y;
        source_ = CannonSource::Mouse;
        out.fire_pressed = true;
    }

    // 3. Gamepad stick: L-stick on ST train and PH route mode, R-stick when PH Free Sailing sets use_right_stick.
    float sx = raw.use_right_stick ? raw.rx : raw.lx;
    float sy = raw.use_right_stick ? raw.ry : raw.ly;
    radial_dead_zone(sx, sy, kDeadZone);
    const bool stick_moved = sx != 0.0f || sy != 0.0f;
    if (stick_moved) {
        x_ += sx * speed;
        y_ += sy * speed;
        source_ = CannonSource::Stick;
    }

    // 4. Optional keyboard aim offset keys.
    float kx = raw.kb_dx, ky = raw.kb_dy;
    const float km = std::hypot(kx, ky);
    const bool kb_moved = km > 0.0f;
    if (kb_moved) {
        if (km > 1.0f) kx /= km, ky /= km;
        x_ += kx * speed;
        y_ += ky * speed;
        source_ = CannonSource::Keyboard;
    }

    // 5. Mouse hover: snaps immediately on first hover (source == None) or after actual cursor movement, so a
    // stationary cursor resting over the window never steals the reticle back from the stick.
    if (raw.mouse_valid && !raw.mouse_right && !raw.touch_tap && !stick_moved && !kb_moved &&
        (mouse_moved || source_ == CannonSource::None)) {
        x_ = raw.mouse_x;
        y_ = raw.mouse_y;
        source_ = CannonSource::Mouse;
    }

    clamp_pos(x_, y_);

    if (fire_btn_edge) out.fire_pressed = true;
    out.fire_held = raw.fire_held || (raw.mouse_left && raw.mouse_valid && !raw.mouse_right);

    out.active = true;
    out.x = x_;
    out.y = y_;
    out.aim_valid = true;
    edge_safe_touch(raw.origin_x, raw.origin_y, x_, y_, out.tap_x, out.tap_y);
    out.source = source_;
    out.shown = raw.show_idle || source_ == CannonSource::Stick || source_ == CannonSource::Keyboard ||
                (source_ == CannonSource::Mouse && raw.mouse_valid);

    if (raw.mouse_valid) {
        last_mouse_x_ = raw.mouse_x;
        last_mouse_y_ = raw.mouse_y;
        has_last_mouse_ = true;
    }
    last_mouse_left_ = raw.mouse_left;
    last_fire_held_ = raw.fire_held;
    return out;
}

}  // namespace ntr
