#include "ph_sailing.hpp"

#include <algorithm>
#include <cmath>

namespace ph::sailing {

namespace {
Addresses g_release;
}  // namespace

float wrap_angle(float rad) {
    rad = std::fmod(rad + kPi, kTwoPi);
    if (rad < 0.0f) rad += kTwoPi;
    return rad - kPi;
}

float angle_diff(float from, float to) { return wrap_angle(to - from); }

Addresses addresses_for(const std::string& game_code, int revision) {
    (void)revision;
    if (game_code == "AZEE") {
        // USA `AZEE`: gPlayerPos is verified (ph_assist.hpp). `route_buffer` and `route_count`
        // remain 0 until verified in a live USA sea capture (see header comment).
        return {true, 0x027E0F94u, 0u, 0u};
    }
    return {};
}

void set_release(const std::string& game_code, int revision) { g_release = addresses_for(game_code, revision); }

const Addresses& release_addresses() { return g_release; }

bool is_supported(const Addresses& a) { return a.is_usa; }

bool hook_ready(const Addresses& a) { return a.is_usa && a.route_buffer != 0u && a.route_count != 0u; }

const char* throttle_name(Throttle t) {
    switch (t) {
        case Throttle::Stop: return "Stop";
        case Throttle::Cruise: return "Cruise";
        case Throttle::Full: return "Full";
        case Throttle::Reverse: return "Reverse";
    }
    return "Stop";
}

float throttle_speed_scale(Throttle t) {
    switch (t) {
        case Throttle::Stop: return 0.0f;
        case Throttle::Cruise: return 0.65f;
        case Throttle::Full: return 1.0f;
        case Throttle::Reverse: return -0.4f;
    }
    return 0.0f;
}

float apply_steer_curve(float steer_x, float deadzone, float exponent) {
    const float clamped = std::clamp(steer_x, -1.0f, 1.0f);
    const float mag = std::fabs(clamped);
    if (mag <= deadzone) return 0.0f;
    const float norm = (mag - deadzone) / (1.0f - deadzone);
    const float curved = std::pow(norm, std::max(0.1f, exponent));
    return clamped < 0.0f ? -curved : curved;
}

Throttle step_throttle(Throttle current, bool up, bool down) {
    if (up == down) return current;
    if (up) {
        switch (current) {
            case Throttle::Reverse: return Throttle::Stop;
            case Throttle::Stop: return Throttle::Cruise;
            case Throttle::Cruise: return Throttle::Full;
            case Throttle::Full: return Throttle::Full;
        }
    } else {
        switch (current) {
            case Throttle::Full: return Throttle::Cruise;
            case Throttle::Cruise: return Throttle::Stop;
            case Throttle::Stop: return Throttle::Reverse;
            case Throttle::Reverse: return Throttle::Reverse;
        }
    }
    return current;
}

void project_carrot(float ship_x, float ship_z, float heading, float dist,
                    const Obstacle* obstacles, int obstacle_count,
                    const Config& cfg, float& out_x, float& out_z) {
    float cx = ship_x + std::sin(heading) * dist;
    float cz = ship_z + std::cos(heading) * dist;

    // Clamp to sea outer bounds first.
    cx = std::clamp(cx, cfg.sea_min, cfg.sea_max);
    cz = std::clamp(cz, cfg.sea_min, cfg.sea_max);

    // Deflect radially outside any obstacle circle so the invisible carrot never projects onto land.
    if (obstacles && obstacle_count > 0) {
        for (int i = 0; i < obstacle_count; ++i) {
            const Obstacle& ob = obstacles[i];
            if (ob.radius <= 0.0f) continue;
            const float dx = cx - ob.x;
            const float dz = cz - ob.z;
            const float d = std::hypot(dx, dz);
            const float safe_r = ob.radius + 1.0f;
            if (d < safe_r) {
                float nx = 0.0f;
                float nz = 1.0f;
                if (d > 1e-4f) {
                    nx = dx / d;
                    nz = dz / d;
                } else {
                    // Carrot landed at obstacle center: push away from the ship's side.
                    const float sx = ship_x - ob.x;
                    const float sz = ship_z - ob.z;
                    const float sd = std::hypot(sx, sz);
                    if (sd > 1e-4f) {
                        nx = sx / sd;
                        nz = sz / sd;
                    }
                }
                cx = std::clamp(ob.x + nx * safe_r, cfg.sea_min, cfg.sea_max);
                cz = std::clamp(ob.z + nz * safe_r, cfg.sea_min, cfg.sea_max);
            }
        }
    }

    out_x = cx;
    out_z = cz;
}

void Controller::reset(float initial_heading, float initial_cam_yaw) {
    throttle_ = Throttle::Stop;
    heading_ = wrap_angle(initial_heading);
    yaw_rate_ = 0.0f;
    cam_yaw_ = wrap_angle(initial_cam_yaw);
    refresh_cd_ = 0;
    heading_synced_ = true;
    autopilot_ = {};
}

void Controller::set_autopilot(int island_id, float target_x, float target_z) {
    autopilot_.active = true;
    autopilot_.island_id = island_id;
    autopilot_.x = target_x;
    autopilot_.z = target_z;
    if (throttle_ == Throttle::Stop || throttle_ == Throttle::Reverse) throttle_ = Throttle::Cruise;
    refresh_cd_ = 0;
}

void Controller::cancel_autopilot() { autopilot_ = {}; }

Output Controller::step(bool enabled, const Addresses& addrs, const Input& in, const ShipState& ship,
                        const Obstacle* obstacles, int obstacle_count) {
    Output out;
    if (!enabled || !is_supported(addrs)) {
        yaw_rate_ = 0.0f;
        autopilot_ = {};
        heading_synced_ = false;
        return out;
    }

    out.active = true;
    if (!heading_synced_) {
        heading_ = wrap_angle(ship.heading);
        cam_yaw_ = wrap_angle(ship.cam_yaw);
        heading_synced_ = true;
    }

    const float dt = std::max(0.0f, std::min(in.dt, 0.1f));

    // Discrete throttle steps (W/S, Up/Down).
    if (in.throttle_up || in.throttle_down) {
        throttle_ = step_throttle(throttle_, in.throttle_up, in.throttle_down);
    } else if (std::fabs(in.throttle_axis) > 0.5f) {
        if (in.throttle_axis > 0.85f) throttle_ = Throttle::Full;
        else if (in.throttle_axis > 0.5f && throttle_ == Throttle::Stop) throttle_ = Throttle::Cruise;
        else if (in.throttle_axis < -0.5f) throttle_ = Throttle::Reverse;
    }

    // Manual steering input cancels active autopilot cleanly.
    const float curved_steer = apply_steer_curve(in.steer_x, cfg_.steer_deadzone, cfg_.yaw_curve_exp);
    const bool manual_steer = in.has_stick_steer || std::fabs(curved_steer) > 0.0f;
    if (autopilot_.active && manual_steer) {
        autopilot_ = {};
        out.autopilot_cancelled = true;
    }

    float target_yaw_rate = 0.0f;
    if (autopilot_.active) {
        const float dx = autopilot_.x - ship.x;
        const float dz = autopilot_.z - ship.z;
        const float dist = std::hypot(dx, dz);
        if (dist <= cfg_.arrival_radius) {
            autopilot_ = {};
            throttle_ = Throttle::Stop;
            out.autopilot_arrived = true;
        } else {
            const float desired_heading = std::atan2(dx, dz);
            const float err = angle_diff(heading_, desired_heading);
            target_yaw_rate = std::clamp(err * 2.5f, -cfg_.max_yaw_rate, cfg_.max_yaw_rate);
        }
    } else {
        target_yaw_rate = curved_steer * cfg_.max_yaw_rate;
    }

    // Smooth yaw-rate integration.
    const float max_dv = cfg_.yaw_accel * dt;
    const float dv = target_yaw_rate - yaw_rate_;
    if (std::fabs(dv) <= max_dv) yaw_rate_ = target_yaw_rate;
    else yaw_rate_ += (dv > 0.0f ? max_dv : -max_dv);

    heading_ = wrap_angle(heading_ + yaw_rate_ * dt);

    // Stern camera auto-align vs free-orbit override (LB / right-click / look modifier).
    if (in.look_modifier) {
        cam_yaw_ = wrap_angle(cam_yaw_ + in.look_dx);
        out.cam_free_orbit = true;
    } else if (std::fabs(throttle_speed_scale(throttle_)) >= cfg_.cam_align_min_speed) {
        const float err = angle_diff(cam_yaw_, heading_);
        const float alpha = 1.0f - std::exp(-cfg_.cam_align_rate * dt);
        cam_yaw_ = wrap_angle(cam_yaw_ + err * alpha);
    }

    // Carrot projection & periodic refresh.
    const bool moving = throttle_ != Throttle::Stop;
    out.engage_go_lever = moving;
    if (refresh_cd_ > 0) --refresh_cd_;
    if (moving) {
        const bool reverse = throttle_ == Throttle::Reverse;
        const float dist = reverse ? -cfg_.carrot_reverse_dist : cfg_.carrot_distance;
        project_carrot(ship.x, ship.z, heading_, dist, obstacles, obstacle_count, cfg_, out.carrot_x, out.carrot_z);
        if (refresh_cd_ == 0) {
            out.emit_carrot = true;
            refresh_cd_ = std::max(1, cfg_.carrot_refresh_frames);
        }
    } else {
        out.carrot_x = ship.x;
        out.carrot_z = ship.z;
    }

    out.heading = heading_;
    out.yaw_rate = yaw_rate_;
    out.throttle = throttle_;
    out.cam_yaw = cam_yaw_;
    out.autopilot_active = autopilot_.active;
    return out;
}

}  // namespace ph::sailing
