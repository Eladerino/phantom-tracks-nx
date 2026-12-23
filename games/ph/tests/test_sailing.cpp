// Unit tests for PH free sailing (ph_sailing.hpp/.cpp) and Sea Chart autopilot (ph_sea_chart.hpp/.cpp).
#include <cassert>
#include <cmath>
#include <cstdio>

#include "ph_sailing.hpp"
#include "ph_sea_chart.hpp"

using namespace ph::sailing;
namespace sc = ph::seachart;

namespace {

bool near(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) <= eps; }

void test_release_gating() {
    const Addresses usa = addresses_for("AZEE", 0);
    assert(usa.is_usa);
    assert(usa.player_pos == 0x027E0F94u);
    assert(is_supported(usa));
    // route_buffer stays 0 until live-verified on hardware/ROM.
    assert(!hook_ready(usa));

    const Addresses eur = addresses_for("AZEP", 0);
    assert(!is_supported(eur));
    assert(!hook_ready(eur));

    const Addresses jpn = addresses_for("AZEJ", 0);
    assert(!is_supported(jpn));
    assert(!hook_ready(jpn));

    Controller c;
    Input in;
    in.steer_x = 1.0f;
    in.throttle_up = true;
    const Output out_eur = c.step(true, eur, in, {});
    assert(!out_eur.active);
    assert(!out_eur.engage_go_lever);
    assert(!out_eur.emit_carrot);

    const Output out_off = c.step(false, usa, in, {});
    assert(!out_off.active);
}

void test_angles_and_curve() {
    assert(near(wrap_angle(kPi + 0.5f), -kPi + 0.5f));
    assert(near(wrap_angle(-kPi - 0.5f), kPi - 0.5f));
    assert(near(angle_diff(3.0f, -3.0f), kTwoPi - 6.0f));
    assert(near(angle_diff(-3.0f, 3.0f), -(kTwoPi - 6.0f)));

    assert(apply_steer_curve(0.0f, 0.15f, 1.6f) == 0.0f);
    assert(apply_steer_curve(0.10f, 0.15f, 1.6f) == 0.0f);
    assert(apply_steer_curve(-0.14f, 0.15f, 1.6f) == 0.0f);
    assert(near(apply_steer_curve(1.0f, 0.15f, 1.6f), 1.0f));
    assert(near(apply_steer_curve(-1.0f, 0.15f, 1.6f), -1.0f));
    const float half = apply_steer_curve(0.575f, 0.15f, 1.6f);  // norm = 0.5
    assert(half > 0.0f && half < 0.5f);  // non-linear finer small turns
}

void test_throttle_transitions() {
    assert(step_throttle(Throttle::Stop, true, false) == Throttle::Cruise);
    assert(step_throttle(Throttle::Cruise, true, false) == Throttle::Full);
    assert(step_throttle(Throttle::Full, true, false) == Throttle::Full);
    assert(step_throttle(Throttle::Full, false, true) == Throttle::Cruise);
    assert(step_throttle(Throttle::Cruise, false, true) == Throttle::Stop);
    assert(step_throttle(Throttle::Stop, false, true) == Throttle::Reverse);
    assert(step_throttle(Throttle::Reverse, false, true) == Throttle::Reverse);
    assert(step_throttle(Throttle::Reverse, true, false) == Throttle::Stop);
    assert(step_throttle(Throttle::Cruise, true, true) == Throttle::Cruise);
}

void test_carrot_projection_and_land_avoidance() {
    Config cfg;
    float cx = 0.0f, cz = 0.0f;

    // Open sea straight ahead (heading = 0 -> +Z).
    project_carrot(0.0f, 0.0f, 0.0f, 12.0f, nullptr, 0, cfg, cx, cz);
    assert(near(cx, 0.0f));
    assert(near(cz, 12.0f));

    // Outer boundary clamp.
    project_carrot(125.0f, 125.0f, kPi * 0.25f, 20.0f, nullptr, 0, cfg, cx, cz);
    assert(near(cx, cfg.sea_max));
    assert(near(cz, cfg.sea_max));

    // Obstacle circle directly ahead: carrot is deflected outside radius + 1.0.
    const Obstacle ob{0.0f, 12.0f, 6.0f};
    project_carrot(0.0f, 0.0f, 0.0f, 12.0f, &ob, 1, cfg, cx, cz);
    const float dist = std::hypot(cx - ob.x, cz - ob.z);
    assert(dist >= ob.radius + 0.99f);
    assert(cz < 6.0f);  // pushed back toward the ship's side
}

void test_yaw_refresh_and_camera() {
    const Addresses usa = addresses_for("AZEE", 0);
    Config cfg;
    cfg.carrot_refresh_frames = 4;
    Controller c(cfg);
    c.reset(0.0f, 0.5f);

    ShipState ship{0.0f, 0.0f, 0.0f, 0.5f};
    Input in;
    in.throttle_up = true;  // Stop -> Cruise
    in.steer_x = 1.0f;
    in.dt = 1.0f / 60.0f;

    int emit_count = 0;
    float last_cam = 0.5f;
    for (int i = 0; i < 12; ++i) {
        in.throttle_up = (i == 0);
        const Output out = c.step(true, usa, in, ship);
        assert(out.active);
        assert(out.engage_go_lever);
        assert(out.throttle == Throttle::Cruise);
        if (out.emit_carrot) ++emit_count;
        assert(!out.cam_free_orbit);
        ship.heading = out.heading;
        ship.cam_yaw = out.cam_yaw;
        last_cam = out.cam_yaw;
    }
    assert(ship.heading > 0.05f);
    assert(emit_count >= 2 && emit_count <= 4);
    assert(std::fabs(angle_diff(last_cam, ship.heading)) < 0.5f);

    // Free-orbit override ignores stern auto-align.
    Input look_in;
    look_in.look_modifier = true;
    look_in.look_dx = 0.25f;
    const Output look_out = c.step(true, usa, look_in, ship);
    assert(look_out.cam_free_orbit);
    assert(near(look_out.cam_yaw, wrap_angle(last_cam + 0.25f)));
}

void test_autopilot_arrival_and_cancel() {
    const Addresses usa = addresses_for("AZEE", 0);
    Controller c;
    c.reset(0.0f, 0.0f);
    c.set_autopilot(1, 0.0f, 30.0f);
    assert(c.autopilot().active);
    assert(c.throttle() == Throttle::Cruise);

    // Manual steer cancels autopilot.
    Input manual;
    manual.steer_x = -0.8f;
    const Output cancel_out = c.step(true, usa, manual, {0.0f, 0.0f, 0.0f, 0.0f});
    assert(cancel_out.autopilot_cancelled);
    assert(!cancel_out.autopilot_active);

    // Arrival stops the ship cleanly.
    c.set_autopilot(2, 10.0f, 10.0f);
    Input idle;
    const Output arr_out = c.step(true, usa, idle, {10.0f, 12.0f, 0.0f, 0.0f});
    assert(arr_out.autopilot_arrived);
    assert(!arr_out.autopilot_active);
    assert(arr_out.throttle == Throttle::Stop);
    assert(!arr_out.engage_go_lever);
}

void test_sea_chart_picker() {
    int count = 0;
    const sc::Island* tbl = sc::island_table(count);
    assert(tbl && count >= 16);
    assert(sc::island_obstacles().size() == size_t(count));
    assert(sc::quadrant_item_flag(sc::Quadrant::SW) == ph::adventure::kChartSW);
    assert(sc::quadrant_item_flag(sc::Quadrant::NW) == ph::adventure::kChartNW);
    assert(sc::quadrant_item_flag(sc::Quadrant::SE) == ph::adventure::kChartSE);
    assert(sc::quadrant_item_flag(sc::Quadrant::NE) == ph::adventure::kChartNE);

    const uint8_t sw_only = sc::chart_mask_from_flags(true, false, false, false);
    assert(sc::is_quadrant_unlocked(sw_only, sc::Quadrant::SW));
    assert(!sc::is_quadrant_unlocked(sw_only, sc::Quadrant::NE));
    assert(sc::hit_test_island(sw_only, sc::Quadrant::NE, 76, 136) == nullptr);

    sc::Picker p;
    sc::Input in;
    in.open = true;
    in.chart_mask = sw_only;
    in.quadrant = sc::Quadrant::SW;

    // Initial selection is first SW island (Mercay, id 0).
    sc::Output out = p.step(in);
    assert(out.selected_island_id == 0);

    // Cycle next -> Isle of Ember (id 1).
    in.next_pressed = true;
    out = p.step(in);
    in.next_pressed = false;
    assert(out.selected_island_id == 1);

    // Confirm via A/Enter sets autopilot and closes chart.
    in.confirm_pressed = true;
    out = p.step(in);
    in.confirm_pressed = false;
    assert(out.action == sc::Action::SetAutopilot);
    assert(out.close_chart);
    assert(out.selected_island_id == 1);
    assert(near(out.target_x, tbl[1].world_x));
    assert(near(out.target_z, tbl[1].world_z));

    // Single click picks Cannon Island (id 2, chart 108,72).
    in.pointer_just_down = true;
    in.pointer_down = true;
    in.pointer_x = 108;
    in.pointer_y = 72;
    out = p.step(in);
    assert(out.action == sc::Action::None);

    in.pointer_just_down = false;
    in.pointer_down = false;
    in.pointer_just_up = true;
    out = p.step(in);
    in.pointer_just_up = false;
    assert(out.action == sc::Action::SetAutopilot);
    assert(out.selected_island_id == 2);
    assert(out.close_chart);

    // Drag beyond threshold passes through to PH native stylus drawing.
    in.pointer_just_down = true;
    in.pointer_down = true;
    in.pointer_x = 108;
    in.pointer_y = 72;
    p.step(in);

    in.pointer_just_down = false;
    in.pointer_x = 130;
    in.pointer_y = 82;
    out = p.step(in);
    assert(out.action == sc::Action::PassthroughDraw);

    in.pointer_down = false;
    in.pointer_just_up = true;
    out = p.step(in);
    in.pointer_just_up = false;
    assert(out.action == sc::Action::PassthroughDraw);

    // Draw Notes toggle forces PassthroughDraw until toggled off.
    in.toggle_draw_pressed = true;
    out = p.step(in);
    in.toggle_draw_pressed = false;
    assert(out.draw_notes_mode);
    assert(out.action == sc::Action::PassthroughDraw);

    in.toggle_draw_pressed = true;
    out = p.step(in);
    in.toggle_draw_pressed = false;
    assert(!out.draw_notes_mode);
}

}  // namespace

int main() {
    test_release_gating();
    test_angles_and_curve();
    test_throttle_transitions();
    test_carrot_projection_and_land_avoidance();
    test_yaw_refresh_and_camera();
    test_autopilot_arrival_and_cancel();
    test_sea_chart_picker();
    std::printf("test_sailing: all tests passed\n");
    return 0;
}
