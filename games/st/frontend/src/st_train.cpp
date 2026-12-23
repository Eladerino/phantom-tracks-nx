#include "st_train.hpp"

#include <algorithm>
#include <cmath>

namespace st::train {

Addresses addresses_for(const std::string& game_code, int revision) {
    (void)revision;
    // USA: 0x0213F558 (in the train overlay's data) points to the train's object, its controller at +0x80 (also
    // pointed to from DTCM, 0x027E04D8); on foot the overlay's place holds other code, which the checks in read()
    // turn away. Europe: not measured yet (no ROM to hand), so nothing is read there and the controls keep their own
    // count.
    if (game_code == "BKIE") return {0x0213F558, 0x80};
    return {};
}

namespace {
Addresses g_release;
}  // namespace

void set_release(const std::string& game_code, int revision) { g_release = addresses_for(game_code, revision); }
const Addresses& release_addresses() { return g_release; }

Readback read(const Addresses& a, const std::function<uint32_t(uint32_t)>& peek) {
    Readback r;
    if (!a.train_ptr || !peek) return r;
    const uint32_t t = peek(a.train_ptr);
    if (t - 0x02000000u >= 0x400000u || (t & 3)) return r;
    const uint32_t c = t + a.ctrl_offset;
    if (peek(c + 0x0C) != c + 0x10) return r;  // (the controller's own signature: its constructor sets it)
    const uint32_t gear = peek(c + 0x1FC);
    if (gear > kFast) return r;
    r.valid = true;
    r.gear = int(gear);
    r.switch_shown = (peek(c + 0x354) & 0xFF) == 1;  // (the handle up: a fork ahead)
    r.whistling = peek(c + 0x33C) == 4;
    return r;
}

int controls_side(const std::vector<ntr::ObjRect>& objs) {
    float left = 0, right = 0;
    for (const auto& o : objs) {
        const float y0 = std::max(o.y0, 64.0f), y1 = std::min(o.y1, 160.0f);
        if (y1 <= y0) continue;
        if (o.x1 <= 64) left += (o.x1 - o.x0) * (y1 - y0);
        else if (o.x0 >= 192) right += (o.x1 - o.x0) * (y1 - y0);
    }
    if (left > 400 && left > right * 2) return -1;
    if (right > 400 && right > left * 2) return 1;
    return 0;
}

namespace {
// The measured right-handed touch points, mirrored for a left-handed save (measured in play, 2026-12-16: the
// unmirrored cord turned the camera, Route tapped Menu, and the lever and Menu were dead).
int mx(bool left, int x) { return left ? 255 - x : x; }
}  // namespace

void Train::reset() {
    gear_ = target_ = kStop;
    want_ = false, attempts_ = 0;
    stop_frames_ = kDetentFrames;
    cue_frames_ = 0;
    queued_ = 0;
    whistle_ = looking_ = readback_ = pending_whistle_ = pending_route_ = pending_menu_ = touch_down_ = false;
    clear_route();
}

void Train::clear_route() {
    route_active_ = false;
    route_ = {};
    route_step_idx_ = 0;
    route_hud_ = {};
    last_demon_edges_.clear();
}

void Train::refresh_route_hud() {
    if (!route_active_ || !route_graph_) {
        route_hud_.active = false;
        route_hud_.next_turn = 0;
        return;
    }
    route_hud_.active = true;
    route_hud_.dest_station = route_.dest_station;
    if (const auto* dn = route_graph_->find_node(route_.dest_station)) {
        route_hud_.destination = dn->name;
    } else {
        route_hud_.destination.clear();
    }
    route_hud_.next_turn =
        (route_step_idx_ < route_.steps.size()) ? route_.steps[route_step_idx_].switch_dir : 0;
}

bool Train::set_route(const st::track::TrackGraph* graph, const st::track::TrackUnlockMask& unlocked, int start_edge,
                      int heading, int dest_station, const std::vector<int>& blocked_edges) {
    if (!graph) {
        clear_route();
        return false;
    }
    route_graph_ = graph;
    route_unlocked_ = unlocked;
    const auto r = st::track::find_route(*graph, unlocked, start_edge, heading, dest_station, blocked_edges);
    if (!r.found) {
        clear_route();
        return false;
    }
    route_ = r;
    route_active_ = true;
    route_step_idx_ = 0;
    last_segment_ = start_edge;
    last_heading_ = heading;
    route_hud_.reroute_prompt = false;
    route_hud_.off_route = false;
    refresh_route_hud();
    return true;
}

bool Train::reroute() {
    if (!route_active_ || !route_graph_ || last_segment_ < 0) return false;
    const std::vector<int> blocked = options_.demon_avoidance ? last_demon_edges_ : std::vector<int>{};
    const auto r = st::track::find_route(*route_graph_, route_unlocked_, last_segment_, last_heading_,
                                         route_.dest_station, blocked);
    if (!r.found) {
        route_hud_.off_route = true;
        route_hud_.reroute_prompt = false;
        return false;
    }
    route_ = r;
    route_step_idx_ = 0;
    queued_ = 0;
    route_hud_.reroute_prompt = false;
    route_hud_.off_route = false;
    refresh_route_hud();
    return true;
}

void Train::update_route_state(const ntr::VehicleIntent& in, const Readback& rb) {
    if (rb.segment >= 0) {
        last_segment_ = rb.segment;
        if (rb.heading != 0) last_heading_ = rb.heading;
    }
    last_demon_edges_ = rb.demon_edges;
    if (!route_active_ || !route_graph_) return;

    // Detect if the train has arrived at the destination station.
    if (rb.segment >= 0 && !route_.edges.empty() && rb.segment == route_.edges.back() && rb.progress >= 0.95f) {
        clear_route();
        return;
    }

    // Advance step index when the train moves onto the exit edge of the current planned junction.
    while (route_step_idx_ < route_.steps.size()) {
        const auto& st = route_.steps[route_step_idx_];
        if (rb.segment == st.exit_edge) {
            route_step_idx_++;
        } else {
            break;
        }
    }

    // Demon Train avoidance check: flag reroute_prompt when a Demon Train occupies a remaining route edge.
    bool demon_on_route = false;
    if (options_.demon_avoidance && !rb.demon_edges.empty()) {
        size_t start_idx = 0;
        if (rb.segment >= 0) {
            for (size_t i = 0; i < route_.edges.size(); ++i) {
                if (route_.edges[i] == rb.segment) {
                    start_idx = i;
                    break;
                }
            }
        }
        for (int de : rb.demon_edges) {
            for (size_t i = start_idx; i < route_.edges.size(); ++i) {
                if (de == route_.edges[i]) {
                    demon_on_route = true;
                    break;
                }
            }
            if (demon_on_route) break;
        }
    }
    route_hud_.reroute_prompt = demon_on_route;

    // Manual switch override: if the player explicitly overrides a planned junction direction,
    // recalculate from the chosen branch (or cancel cleanly if no path exists).
    if (in.switch_dir != 0 && route_step_idx_ < route_.steps.size()) {
        const auto& next_step = route_.steps[route_step_idx_];
        if (in.switch_dir != next_step.switch_dir) {
            const int alt_edge =
                route_graph_->junction_exit_for(next_step.junction_id, next_step.entry_edge, in.switch_dir);
            if (alt_edge >= 0) {
                const auto* ae = route_graph_->find_edge(alt_edge);
                const int alt_heading = (ae && ae->node_a == next_step.junction_id) ? +1 : -1;
                const std::vector<int> blocked = options_.demon_avoidance ? rb.demon_edges : std::vector<int>{};
                const auto r = st::track::find_route(*route_graph_, route_unlocked_, alt_edge, alt_heading,
                                                     route_.dest_station, blocked);
                if (r.found) {
                    route_ = r;
                    route_step_idx_ = 0;
                } else {
                    clear_route();
                    return;
                }
            } else {
                clear_route();
                return;
            }
        }
    }

    // Auto-inject the planned switch_dir into queued_ when approaching the next junction.
    if (queued_ == 0 && !in.switch_dir && route_step_idx_ < route_.steps.size()) {
        const auto& next_step = route_.steps[route_step_idx_];
        const bool approaching =
            rb.switch_shown ||
            (rb.segment == next_step.entry_edge && rb.progress >= kPreQueueProgress);
        if (approaching) {
            queued_ = next_step.switch_dir;
        }
    }

    refresh_route_hud();
}

void Train::start(ntr::TouchSeq& seq) {
    // One pen, explicit ownership: any touch down (the view's, a real finger, the pointer) lifts for a frame
    // first, so a gesture is a fresh grab, never one continuous touch jumping across the screen.
    if (looking_ || touch_down_) seq.release();
    looking_ = false;
}

void Train::step(const ntr::VehicleIntent& in, const Readback& rb, ntr::TouchSeq& seq, ntr::TouchPoint& look) {
    look = {};
    readback_ = rb.valid;
    touch_down_ = in.touch_down;
    if (rb.valid) gear_ = rb.gear;
    if (in.whistle_pressed) pending_whistle_ = true;
    if (in.map_pressed) pending_route_ = true;
    if (in.menu_pressed) pending_menu_ = true;

    // The gear: one step a press, from the gear asked for so far (two quick presses are two steps).
    const int base = want_ ? target_ : gear_;
    if (base == kStop) stop_frames_ = std::min(stop_frames_ + 1, kDetentFrames);
    else stop_frames_ = 0, cue_frames_ = 0;
    if (cue_frames_ > 0) cue_frames_--;
    int next = base;
    if (in.throttle >= kReverse && in.throttle <= kFast) next = in.throttle;
    else if (in.gear_step > 0) next = std::min(base + 1, int(kFast));
    else if (in.gear_step < 0) {
        if (base > kStop) next = base - 1;
        else if (base == kStop && (!options_.reverse_detent || stop_frames_ >= kDetentFrames)) next = kReverse;
    }
    if (next != base) {
        target_ = next, want_ = true, attempts_ = 0;
        if (next == kStop && in.gear_step < 0) stop_frames_ = 0, cue_frames_ = kDetentCueFrames;
        if (next == kReverse) cue_frames_ = 0;
    }
    // Priority on the one stylus, explicit: gear, switch, fire and Route/Menu preempt a held whistle (the cord
    // is let go and re-pulled after while still held), so a long whistle never starves driving. A gesture that
    // is not the whistle is never broken.
    if (whistle_ && seq.busy() &&
        ((want_ && gear_ != target_) ||
         ((in.switch_dir || queued_) && (!options_.queued_switches || !rb.valid || rb.switch_shown)) ||
         (in.fire_pressed && in.aim_valid) ||
         pending_route_ || pending_menu_)) {
        seq.cancel();
        seq.release();
        whistle_ = false;
    }
    const bool idle = !seq.busy();
    if (want_ && idle) {
        if (gear_ == target_) {
            want_ = false;
        } else if (rb.valid && attempts_ >= 2) {
            want_ = false, target_ = gear_;  // (the lever did not move: leave it to the player)
        } else {
            start(seq);
            seq.drag(mx(options_.left_handed, kLeverX), kNotchY[gear_], mx(options_.left_handed, kLeverX), kNotchDragY[target_], kDragFrames);
            seq.press(mx(options_.left_handed, kLeverX), kNotchDragY[target_], kHoldFrames);
            attempts_++;
            if (!rb.valid) gear_ = target_, want_ = false;  // (nothing to read back: taken as made)
        }
    }

    // The rail switch: asked for any time, slid when its handle is up (read back), else at once. The drag starts on
    // the far side, so it moves the handle wherever it is (already that way: it does nothing).
    if (in.switch_dir) queued_ = (in.switch_dir == queued_) ? 0 : in.switch_dir;  // (the same way again: cancelled)
    update_route_state(in, rb);
    const bool slide_now = !options_.queued_switches || !rb.valid || rb.switch_shown;
    if (queued_ && slide_now && !seq.busy()) {
        start(seq);
        if (queued_ > 0) seq.drag(kSwitchLeftX, kSwitchY, kSwitchRightX, kSwitchY, kDragFrames);
        else seq.drag(kSwitchRightX, kSwitchY, kSwitchLeftX, kSwitchY, kDragFrames);
        seq.press(queued_ > 0 ? kSwitchRightX : kSwitchLeftX, kSwitchY, kHoldFrames);
        queued_ = 0;
    }

    // A tap on the view (the touch zones, touch_zones.hpp): tapped there for the game - the cannon fires at it, the
    // game's own buttons take it. After what is queued, lifted first (a gesture is never broken, and two touches in a
    // row are two); a cord held down is let go for it and pulled again after while the whistle is still held.
    if (in.fire_pressed && in.aim_valid) {
        if (seq.busy()) seq.release();
        else start(seq);
        seq.tap(int(in.aim_x), int(in.aim_y));
        whistle_ = false;
    }

    // Route and Menu: taps on the game's own buttons, latched until the stylus is free.
    if ((pending_route_ || pending_menu_) && !seq.busy()) {
        start(seq);
        if (pending_route_) seq.tap(mx(options_.left_handed, kRouteX), kRouteY), pending_route_ = false;
        else seq.tap(mx(options_.left_handed, kMenuX), kMenuY), pending_menu_ = false;
    }

    // The whistle: the cord pulled while the button is held (at least a short toot); held through a gear's drag or a
    // tap, it is pulled when they end.
    if (!in.whistle && !pending_whistle_) whistle_ = false;
    if ((in.whistle || pending_whistle_) && !whistle_ && !seq.busy()) {
        pending_whistle_ = false;
        start(seq);
        seq.drag(mx(options_.left_handed, kCordX), kCordTopY, mx(options_.left_handed, kCordX), kCordPulledY, kDragFrames);
        seq.press(mx(options_.left_handed, kCordX), kCordPulledY, 2 * kHoldFrames);
        whistle_ = true;
    } else if (whistle_ && in.whistle && seq.frames_left() <= 2) {
        seq.press(mx(options_.left_handed, kCordX), kCordPulledY, 4);  // (held on: the sequence is the cord's alone meanwhile)
    }

    // The view: a touch held at the screen's edge the stick (or the mouse) points to, the stronger way.
    if (!seq.busy()) {
        const float dx = in.cam_dx, dy = in.cam_dy;
        if (std::max(std::fabs(dx), std::fabs(dy)) > 0.5f) {
            const int* p = std::fabs(dx) >= std::fabs(dy) ? (dx < 0 ? kLookLeft : kLookRight)
                                                           : (dy < 0 ? kLookUp : kLookDown);
            look = {true, p[0], p[1]};
        }
    }
    looking_ = look.on;
}

ntr::VehicleHud Train::hud() const {
    ntr::VehicleHud h;
    const int g = want_ ? target_ : gear_;
    h.valid = true;
    h.gear = gear_ - 1;  // (-1 reverse, 0 stop, 1 slow, 2 fast), as last known, never the wish
    h.target_gear = g - 1;
    // (shown a while after a step down stopped there, not all the time the train stands)
    h.reverse_armed = options_.reverse_detent && g == kStop && stop_frames_ >= kDetentFrames && cue_frames_ > 0;
    h.queued_switch = queued_;
    return h;
}

}  // namespace st::train
