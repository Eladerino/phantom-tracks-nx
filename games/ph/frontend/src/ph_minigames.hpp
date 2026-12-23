// Phantom Hourglass mini-game adapters (PR 7 of the Zero-Pointer Input roadmap):
//   1. Ghost Ship chase steering wheel: maps L-stick X / Left-Right / A-D to a continuous circular-arc drag around the
//      wheel center (or delegates to PR 4's heading hook if registered).
//   2. Fishing: maps L-stick / D-pad / mouse X-Y to rod pull & tension direction, and A / Space / left-click to
//      hook-set and reel via StrokeEmitter.
//   3. Salvage Arm relative fallback helper (complements ph::boat::Salvage::step_relative when !rb.valid / non-USA).
// Pure logic, no SDL/GL (games/ph/tests/test_minigames.cpp).
#pragma once

#include <cstdint>

#include "stroke.hpp"
#include "touch_seq.hpp"

namespace ph::minigames {

// ---- Ghost Ship Chase Steering Wheel ----
constexpr int kWheelCenterX = 128;
constexpr int kWheelCenterY = 124;
constexpr float kWheelRadius = 42.0f;
constexpr float kWheelMaxAngle = 1.35f;  // radians (~77 degrees each way)
constexpr float kWheelSpeed = 0.08f;     // radians per frame at full deflection
constexpr float kWheelDeadzone = 0.15f;

// Optional direct heading hook (PR 4 Option 1 reusable interface). Returns true if it consumed steering.
using HeadingHook = bool (*)(float steer_x);

class GhostWheel {
public:
    void set_heading_hook(HeadingHook hook) { hook_ = hook; }
    HeadingHook heading_hook() const { return hook_; }

    // One frame: `active` true while on the Ghost Ship chase wheel screen; `steer_x` in [-1, 1].
    ntr::TouchPoint step(bool active, float steer_x);
    void reset();

    float angle() const { return angle_; }
    bool down() const { return down_; }
    bool using_hook() const { return used_hook_; }

private:
    HeadingHook hook_ = nullptr;
    float angle_ = 0.0f;  // offset from top of wheel (-pi/2)
    bool down_ = false;
    bool used_hook_ = false;
};

// ---- Fishing ----
constexpr int kFishCenterX = 128;
constexpr int kFishCenterY = 120;
constexpr int kFishHookY = 36;
constexpr int kFishReelX = 128;
constexpr int kFishReelY = 136;
constexpr float kFishPullRadius = 72.0f;
constexpr float kFishReelRadius = 36.0f;
constexpr float kFishReelSpeed = 0.28f;  // radians per frame
constexpr int kFishHookFrames = 8;

struct FishingIn {
    bool active = false;
    float stick_x = 0.0f, stick_y = 0.0f;  // L-stick / D-pad / arrows rod pull & tension
    float mouse_x = 0.0f, mouse_y = 0.0f;
    bool mouse_valid = false;
    bool mouse_left = false;
    bool action_held = false;     // A / Space / left-click: reel
    bool action_pressed = false;  // rising edge: hook-set snap upward
};

class Fishing {
public:
    ntr::TouchPoint step(const FishingIn& in);
    void reset();

    bool hook_setting() const { return hook_left_ > 0; }
    bool reeling() const { return reeling_; }
    float reel_angle() const { return reel_angle_; }

private:
    ntr::StrokeEmitter pen_;
    int hook_left_ = 0;
    float reel_angle_ = 0.0f;
    bool reeling_ = false;
};

// ---- Combined mode hint for InputMode classification ----
enum class ActiveMinigame : uint8_t { None, GhostWheel, Fishing, SalvageFallback };

}  // namespace ph::minigames
