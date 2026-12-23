// Phantom Hourglass Sea Chart one-click island autopilot picker (pure logic, no SDL/GL).
//
// In InputMode::MapChart:
// - D-pad / stick / arrow keys cycle through unlocked islands (gated by kChartSW..kChartNE from ph_adventure.hpp).
// - A / Enter / single mouse or touch click on an island picks an autopilot course and signals closing the chart.
// - Mouse / touch dragging (beyond a small threshold) or toggling Draw Notes mode falls back to PH's native
//   freehand stylus drawing so players can still write map notes or custom paths.
#pragma once

#include <cstdint>
#include <vector>

#include "ph_adventure.hpp"
#include "ph_sailing.hpp"

namespace ph::seachart {

// The four Sea Chart quadrants (bit indices match Item::kChartSW..kChartNE order).
enum class Quadrant : uint8_t {
    SW = 0,
    NW = 1,
    SE = 2,
    NE = 3,
};

constexpr int quadrant_item_flag(Quadrant q) {
    switch (q) {
        case Quadrant::SW: return ph::adventure::kChartSW;
        case Quadrant::NW: return ph::adventure::kChartNW;
        case Quadrant::SE: return ph::adventure::kChartSE;
        case Quadrant::NE: return ph::adventure::kChartNE;
    }
    return ph::adventure::kChartSW;
}

const char* quadrant_name(Quadrant q);

// Static metadata for a single Phantom Hourglass island on the Sea Chart.
struct Island {
    int id = 0;               // stable index in island_table()
    int course_id = -1;       // ph_warp.hpp course index
    Quadrant quadrant = Quadrant::SW;
    const char* name = "";
    int chart_x = 0;          // DS touch-screen X (0..255) on the quadrant chart
    int chart_y = 0;          // DS touch-screen Y (0..191) on the quadrant chart
    float world_x = 0.0f;     // approximate sea world X for autopilot & land-avoidance
    float world_z = 0.0f;     // approximate sea world Z for autopilot & land-avoidance
    float land_radius = 6.0f; // collision margin radius for carrot deflection
};

// Static table of PH islands across SW, NW, SE, and NE quadrants.
const Island* island_table(int& count);
const Island* find_island(int id);

// Build an obstacle list from the island table for ph_sailing::project_carrot().
std::vector<ph::sailing::Obstacle> island_obstacles();

// Bitmask helper: bit 0=SW, 1=NW, 2=SE, 3=NE.
inline uint8_t chart_mask_from_flags(bool sw, bool nw, bool se, bool ne) {
    return uint8_t((sw ? 1u : 0u) | (nw ? 2u : 0u) | (se ? 4u : 0u) | (ne ? 8u : 0u));
}

inline bool is_quadrant_unlocked(uint8_t chart_mask, Quadrant q) {
    return (chart_mask & (1u << uint8_t(q))) != 0u;
}

// Find the nearest unlocked island to a DS touch-screen point (within max_dist_px).
const Island* hit_test_island(uint8_t chart_mask, Quadrant active_quadrant, int ds_x, int ds_y,
                              int max_dist_px = 18);

enum class Action : uint8_t {
    None = 0,
    SetAutopilot,     // autopilot target set (close Sea Chart)
    PassthroughDraw,  // drag or Draw Notes active: let PH native stylus draw
};

struct Input {
    bool open = false;              // Sea Chart currently active
    uint8_t chart_mask = 0x01;      // unlocked quadrants bitmask (SW=1, NW=2, SE=4, NE=8)
    Quadrant quadrant = Quadrant::SW;
    bool prev_pressed = false;      // D-pad Left/Up or stick left/up edge
    bool next_pressed = false;      // D-pad Right/Down or stick right/down edge
    bool confirm_pressed = false;   // A / Enter
    bool toggle_draw_pressed = false; // Draw Notes mode toggle
    // Pointer (mouse / touch) state in DS pixels:
    bool pointer_down = false;
    bool pointer_just_down = false;
    bool pointer_just_up = false;
    int pointer_x = 0;
    int pointer_y = 0;
};

struct Output {
    Action action = Action::None;
    bool draw_notes_mode = false;
    int selected_island_id = -1;
    bool close_chart = false;
    float target_x = 0.0f;
    float target_z = 0.0f;
};

// Stateful Sea Chart autopilot picker (supports keyboard/gamepad cycling, single-click pick,
// and drag/Draw-Notes fallback to PH's freehand stylus drawing).
class Picker {
public:
    static constexpr int kDragThresholdPx = 8;

    void reset();
    bool draw_notes_mode() const { return draw_notes_; }
    void set_draw_notes_mode(bool on) { draw_notes_ = on; }
    int selected_island_id() const { return selected_id_; }

    Output step(const Input& in);

private:
    std::vector<const Island*> unlocked_in(uint8_t chart_mask, Quadrant q) const;
    void ensure_selection(const std::vector<const Island*>& list);

    bool draw_notes_ = false;
    int selected_id_ = -1;
    bool tracking_press_ = false;
    bool dragging_ = false;
    int down_x_ = 0;
    int down_y_ = 0;
};

}  // namespace ph::seachart
