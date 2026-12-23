// Phantom Hourglass free sailing (Option 2: Invisible Carrot Route Buffer) and stern camera auto-align.
//
// Phase 1 research (USA `AZEE`, checked against zeldaret-ph):
// - Overlay 15 (`ov015`) is the Sea overlay ("Handles the sea, Linebeck's ship, and sea-based actors";
//   docs/overlays.md). Course 0 is `sea`, 1 `sea_minigame`, 2 `sea_fishing`, 3 `sea_salvage` (docs/courses.md).
// - In zeldaret-ph (`config/usa/arm9/overlays/ov015/symbols.txt`), 3226 of 3231 symbols are still unnamed
//   (`func_ov015_*`); only `UnkStruct_ov015_0213ce4c` (GetInstance/GetUnk3f/GetUnk40), `UnkStruct_02128dd8`,
//   and `GiveSalvageItem` are named. Sea actors (docs/actors.md) include `HRCN` (Hurricane), `STND` (Sea Tornado),
//   `GFIS` (Golden Frog), `GSIP` (Ghost Ship), `PSIP`/`PLSP`, `SEOC`, `GYRG`/`GYMG`, `BUII`/`SROP`, and `SLTR`.
// - Already-verified USA `AZEE` addresses in this repo:
//     * `gPlayerPos` = 0x027E0F94 (Q12 x, y, z; at sea the ship follows it — ph_assist.hpp)
//     * `gMapManager` = 0x027E0E60 (course 0 = sea — ph_warp.hpp)
//     * `kTouchMode` = 0x027E077C (4 = map fully open — ph_assist.hpp)
//     * `gItemManager` = 0x027E0FB4 (`kChartSW..kChartNE` = 0x21..0x24 — ph_adventure.hpp)
//     * OAM buffer 0x02063C00..0x02064400, salvage slider 0x021F56E0 (ph_boat.hpp)
// - 5-point gate evaluation:
//     1. Island/reef collision
//     2. Sea quadrant boundary loading
//     3. Cyclones / Golden Frogs (`HRCN`, `STND`, `GFIS`)
//     4. Enemy spawns (`SNGA`, `SEOC`, `PSIP`, `GYRG`)
//     5. Cutscene entry/exit
//   Decision: **Option 2 (Invisible Carrot Route Buffer)**. Because `ov015` is undecompiled and the ship actor's
//   heading/yaw write site and collision hooks have not been verified in a live USA `AZEE` session, directly
//   overwriting ship yaw/velocity (Option 1) risks bypassing PH's island/reef collision, quadrant loading,
//   cyclones, enemy spawns, and cutscenes. Option 2 leaves PH's native route-following physics untouched by
//   projecting a single-segment route waypoint ("carrot") N world units ahead of the ship in the player's
//   steered heading, refreshed periodically while keeping the Go lever engaged and deflecting/clamping away
//   from known island/coastline collision circles.
// - Safe runtime gating: `route_buffer` stays 0 until its exact USA `AZEE` pointer/offset is verified via live
//   memory diffing at sea. While `route_buffer == 0` (or on any non-USA ROM), free sailing degrades cleanly to
//   classic `ph::boat` route mode without mutating unverified RAM.
//
// Pure steering math (no SDL, OpenGL, or runtime globals): tested in games/ph/tests/test_sailing.cpp.
#pragma once

#include <cstdint>
#include <string>

namespace ph::sailing {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;

// Wrap angle into [-pi, pi].
float wrap_angle(float rad);

// Shortest signed angular delta from `from` to `to` in [-pi, pi].
float angle_diff(float from, float to);

// Release-specific addresses for PH free sailing. Zero fields mean unverified (disabled safely).
struct Addresses {
    bool is_usa = false;        // true only on AZEE
    uint32_t player_pos = 0;    // gPlayerPos (Q12 x, y, z)
    uint32_t route_buffer = 0;  // Sea route waypoint buffer (0 until verified in a live USA AZEE capture)
    uint32_t route_count = 0;   // Waypoint count address (0 until verified)
};

Addresses addresses_for(const std::string& game_code, int revision);
void set_release(const std::string& game_code, int revision);
const Addresses& release_addresses();

// Whether the Free sailing setting can be offered for this release (USA `AZEE`).
bool is_supported(const Addresses& a);
// Whether the invisible-carrot RAM hook is verified and ready to write waypoints live.
bool hook_ready(const Addresses& a);

// Throttle states for free sailing (RT/LT or W/S / Up/Down).
enum class Throttle : uint8_t {
    Stop = 0,
    Cruise = 1,
    Full = 2,
    Reverse = 3,
};

const char* throttle_name(Throttle t);
float throttle_speed_scale(Throttle t);

// Obstacle circle in sea chart/world coordinates for carrot land-avoidance clamping.
struct Obstacle {
    float x = 0.0f;
    float z = 0.0f;
    float radius = 0.0f;
};

// Tuning parameters for the steering model (pure values, easy to test and tune).
struct Config {
    float steer_deadzone = 0.15f;     // stick deadzone before yaw responds
    float max_yaw_rate = 1.65f;       // rad/s at full stick deflection
    float yaw_accel = 8.0f;           // rad/s^2 smoothing toward target yaw rate
    float yaw_curve_exp = 1.6f;       // non-linear stick curve (>1 = finer small turns)
    float carrot_distance = 12.0f;    // world units ahead of ship for the invisible carrot
    float carrot_reverse_dist = 6.0f; // world units behind ship when reversing
    int carrot_refresh_frames = 6;    // minimum frames between carrot route refreshes
    float cam_align_rate = 3.5f;      // 1/s exponential damping toward stern heading
    float cam_align_min_speed = 0.1f; // auto-align only when moving faster than this
    float arrival_radius = 4.0f;      // autopilot clears when within this distance of target
    float sea_min = -128.0f;          // outer sea boundary clamp
    float sea_max = 128.0f;
};

// One frame of player input to the free-sailing controller.
struct Input {
    float steer_x = 0.0f;         // -1 (left) .. +1 (right)
    float throttle_axis = 0.0f;   // -1 (brake/reverse) .. +1 (forward)
    bool throttle_up = false;     // discrete step up (e.g. W / Up pressed)
    bool throttle_down = false;   // discrete step down (e.g. S / Down pressed)
    bool look_modifier = false;   // LB / right-click / look key held (enables free orbit)
    float look_dx = 0.0f;         // free-orbit camera yaw delta (radians this frame)
    bool has_stick_steer = false; // explicit manual steering activity (cancels autopilot)
    float dt = 1.0f / 60.0f;      // frame delta time in seconds
};

// Ship state read from the game (or simulated in tests).
struct ShipState {
    float x = 0.0f;
    float z = 0.0f;
    float heading = 0.0f;  // current heading in radians (0 = +Z/south, pi/2 = +X/east, etc.)
    float cam_yaw = 0.0f;  // current camera yaw in radians
};

// Active autopilot destination (set by ph_sea_chart).
struct AutopilotTarget {
    bool active = false;
    int island_id = -1;
    float x = 0.0f;
    float z = 0.0f;
};

// Computed steering output for one frame.
struct Output {
    bool active = false;           // true when free sailing is driving the ship
    float heading = 0.0f;          // updated desired heading (rad)
    float yaw_rate = 0.0f;         // current yaw rate (rad/s)
    Throttle throttle = Throttle::Stop;
    bool engage_go_lever = false;  // Go lever should be engaged (Cruise / Full / Reverse)
    bool emit_carrot = false;      // true on refresh frames when a new carrot waypoint should be written
    float carrot_x = 0.0f;         // projected (and land-avoided/clamped) carrot world X
    float carrot_z = 0.0f;         // projected (and land-avoided/clamped) carrot world Z
    float cam_yaw = 0.0f;          // updated camera yaw (stern-aligned or free-orbit)
    bool cam_free_orbit = false;   // true when look modifier suspended stern auto-align
    bool autopilot_active = false;
    bool autopilot_arrived = false;
    bool autopilot_cancelled = false;
};

// Pure helper: non-linear steering curve with deadzone.
float apply_steer_curve(float steer_x, float deadzone, float exponent);

// Pure helper: discrete throttle step transitions.
Throttle step_throttle(Throttle current, bool up, bool down);

// Pure helper: project a carrot point ahead of (x, z) along `heading`, clamp to sea bounds,
// and deflect radially outside any overlapping obstacle circle.
void project_carrot(float ship_x, float ship_z, float heading, float dist,
                    const Obstacle* obstacles, int obstacle_count,
                    const Config& cfg, float& out_x, float& out_z);

// Stateful per-frame free-sailing controller.
class Controller {
public:
    explicit Controller(const Config& cfg = {}) : cfg_(cfg) {}

    void reset(float initial_heading = 0.0f, float initial_cam_yaw = 0.0f);

    void set_autopilot(int island_id, float target_x, float target_z);
    void cancel_autopilot();
    const AutopilotTarget& autopilot() const { return autopilot_; }

    Throttle throttle() const { return throttle_; }
    void set_throttle(Throttle t) { throttle_ = t; }
    float heading() const { return heading_; }
    float yaw_rate() const { return yaw_rate_; }
    float cam_yaw() const { return cam_yaw_; }

    Output step(bool enabled, const Addresses& addrs, const Input& in, const ShipState& ship,
                const Obstacle* obstacles = nullptr, int obstacle_count = 0);

private:
    Config cfg_{};
    Throttle throttle_ = Throttle::Stop;
    float heading_ = 0.0f;
    float yaw_rate_ = 0.0f;
    float cam_yaw_ = 0.0f;
    int refresh_cd_ = 0;
    bool heading_synced_ = false;
    AutopilotTarget autopilot_{};
};

}  // namespace ph::sailing
