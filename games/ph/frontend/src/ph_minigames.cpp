#include "ph_minigames.hpp"

#include <algorithm>
#include <cmath>

namespace ph::minigames {
namespace {
constexpr float kHalfPi = 1.5707963267948966f;
constexpr float kTwoPi = 6.2831853071795865f;

int clamp_ds_x(float x) { return std::clamp(int(std::lround(x)), 0, 255); }
int clamp_ds_y(float y) { return std::clamp(int(std::lround(y)), 0, 191); }

float approach(float v, float target, float max_step) {
    if (v < target) return std::min(target, v + max_step);
    return std::max(target, v - max_step);
}
}  // namespace

void GhostWheel::reset() {
    angle_ = 0.0f;
    down_ = false;
    used_hook_ = false;
}

ntr::TouchPoint GhostWheel::step(bool active, float steer_x) {
    used_hook_ = false;
    if (!active) {
        reset();
        return {};
    }
    const float sx = std::clamp(steer_x, -1.0f, 1.0f);
    const bool steering = std::fabs(sx) > kWheelDeadzone;
    if (hook_ && hook_(steering ? sx : 0.0f)) {
        used_hook_ = true;
        down_ = false;
        angle_ = steering ? sx * kWheelMaxAngle : 0.0f;
        return {};
    }
    if (!down_ && !steering) {
        angle_ = 0.0f;
        return {};
    }
    down_ = true;
    const float target = steering ? sx * kWheelMaxAngle : 0.0f;
    angle_ = approach(angle_, target, kWheelSpeed);
    if (!steering && std::fabs(angle_) < 0.02f) {
        angle_ = 0.0f;
        down_ = false;
        return {};
    }
    const float theta = -kHalfPi + angle_;
    const float px = float(kWheelCenterX) + std::cos(theta) * kWheelRadius;
    const float py = float(kWheelCenterY) + std::sin(theta) * kWheelRadius;
    return {true, clamp_ds_x(px), clamp_ds_y(py)};
}

void Fishing::reset() {
    pen_.cancel();
    hook_left_ = 0;
    reel_angle_ = 0.0f;
    reeling_ = false;
}

ntr::TouchPoint Fishing::step(const FishingIn& in) {
    if (!in.active) {
        reset();
        return {};
    }
    const bool action = in.action_held || (in.mouse_valid && in.mouse_left);
    if (in.action_pressed) hook_left_ = kFishHookFrames;

    const float stick_mag = std::hypot(in.stick_x, in.stick_y);
    const bool pulling = stick_mag > 0.2f;

    bool want = false;
    float tx = float(kFishCenterX);
    float ty = float(kFishCenterY);
    reeling_ = false;

    if (hook_left_ > 0) {
        // Hook-set: pull firmly upward toward the top of the touch screen.
        hook_left_--;
        want = true;
        tx = float(kFishCenterX) + std::clamp(in.stick_x, -1.0f, 1.0f) * (kFishPullRadius * 0.5f);
        ty = float(kFishHookY);
    } else if (action) {
        // Reeling: continuous circular crank stroke with optional rod tension bias.
        want = true;
        reeling_ = true;
        if (in.mouse_valid && in.mouse_left && !pulling) {
            tx = std::clamp(in.mouse_x, 0.0f, 255.0f);
            ty = std::clamp(in.mouse_y, 0.0f, 191.0f);
        } else {
            reel_angle_ += kFishReelSpeed;
            if (reel_angle_ >= kTwoPi) reel_angle_ -= kTwoPi;
            const float bias_x = pulling ? std::clamp(in.stick_x, -1.0f, 1.0f) * 20.0f : 0.0f;
            const float bias_y = pulling ? std::clamp(in.stick_y, -1.0f, 1.0f) * 14.0f : 0.0f;
            tx = float(kFishReelX) + std::cos(reel_angle_) * kFishReelRadius + bias_x;
            ty = float(kFishReelY) + std::sin(reel_angle_) * kFishReelRadius + bias_y;
        }
    } else if (pulling) {
        // Directional rod pull / tension control.
        want = true;
        const float nx = in.stick_x / stick_mag;
        const float ny = in.stick_y / stick_mag;
        const float m = std::min(1.0f, stick_mag);
        tx = float(kFishCenterX) + nx * (kFishPullRadius * m);
        ty = float(kFishCenterY) + ny * (kFishPullRadius * m);
    }

    tx = std::clamp(tx, 0.0f, 255.0f);
    ty = std::clamp(ty, 0.0f, 191.0f);
    return pen_.step(want, tx, ty);
}

}  // namespace ph::minigames
