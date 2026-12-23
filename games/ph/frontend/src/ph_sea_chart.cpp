#include "ph_sea_chart.hpp"

#include <algorithm>
#include <cmath>

namespace ph::seachart {

namespace {

// Canonical Phantom Hourglass islands per Sea Chart quadrant (course ids from zeldaret/ph docs/courses.md).
// Chart coordinates are approximate DS touch-screen positions (0..255 x 0..191) within each quadrant map.
// World coordinates are normalized sea coordinates matching ph_sailing::Config bounds (-128..128).
constexpr Island kIslands[] = {
    // SW Quadrant (kChartSW)
    {0,  11, Quadrant::SW, "Mercay Island",     176, 128, -24.0f,  52.0f, 8.0f},
    {1,  13, Quadrant::SW, "Isle of Ember",     206,  62,  -8.0f,  20.0f, 6.5f},
    {2,  19, Quadrant::SW, "Cannon Island",     108,  72, -62.0f,  26.0f, 6.0f},
    {3,  12, Quadrant::SW, "Molida Island",      58, 122, -90.0f,  50.0f, 7.0f},
    {4,  23, Quadrant::SW, "Spirit Island",      52,  46, -94.0f,  12.0f, 5.0f},

    // NW Quadrant (kChartNW)
    {5,  14, Quadrant::NW, "Isle of Gust",      172, 134, -26.0f, -24.0f, 7.0f},
    {6,  20, Quadrant::NW, "Bannan Island",     116,  86, -58.0f, -52.0f, 7.0f},
    {7,  22, Quadrant::NW, "Zauz's Island",      64,  64, -88.0f, -68.0f, 6.0f},
    {8,  26, Quadrant::NW, "Uncharted Island",   78, 138, -80.0f, -22.0f, 6.0f},

    // SE Quadrant (kChartSE)
    {9,  16, Quadrant::SE, "Goron Island",       72,  76,  42.0f,  28.0f, 7.5f},
    {10, 15, Quadrant::SE, "Isle of Frost",     184, 124,  92.0f,  54.0f, 8.0f},
    {11, 24, Quadrant::SE, "Harrow Island",     142,  60,  70.0f,  18.0f, 5.5f},
    {12, 27, Quadrant::SE, "Dee Ess Island",     82, 146,  46.0f,  66.0f, 6.5f},

    // NE Quadrant (kChartNE)
    {13, 21, Quadrant::NE, "Isle of the Dead",   76, 136,  44.0f, -24.0f, 7.0f},
    {14, 17, Quadrant::NE, "Isle of Ruins",     182,  72,  92.0f, -62.0f, 8.5f},
    {15, 25, Quadrant::NE, "Maze Island",       128, 126,  64.0f, -30.0f, 6.5f},
};

constexpr int kIslandCount = int(sizeof(kIslands) / sizeof(kIslands[0]));

}  // namespace

const char* quadrant_name(Quadrant q) {
    switch (q) {
        case Quadrant::SW: return "SW";
        case Quadrant::NW: return "NW";
        case Quadrant::SE: return "SE";
        case Quadrant::NE: return "NE";
    }
    return "SW";
}

const Island* island_table(int& count) {
    count = kIslandCount;
    return kIslands;
}

const Island* find_island(int id) {
    if (id < 0 || id >= kIslandCount) return nullptr;
    return &kIslands[id];
}

std::vector<ph::sailing::Obstacle> island_obstacles() {
    std::vector<ph::sailing::Obstacle> obs;
    obs.reserve(kIslandCount);
    for (int i = 0; i < kIslandCount; ++i) {
        obs.push_back({kIslands[i].world_x, kIslands[i].world_z, kIslands[i].land_radius});
    }
    return obs;
}

const Island* hit_test_island(uint8_t chart_mask, Quadrant active_quadrant, int ds_x, int ds_y, int max_dist_px) {
    if (!is_quadrant_unlocked(chart_mask, active_quadrant)) return nullptr;
    const Island* best = nullptr;
    float best_d = float(max_dist_px);
    for (int i = 0; i < kIslandCount; ++i) {
        if (kIslands[i].quadrant != active_quadrant) continue;
        const float d = std::hypot(float(ds_x - kIslands[i].chart_x), float(ds_y - kIslands[i].chart_y));
        if (d <= best_d) {
            best_d = d;
            best = &kIslands[i];
        }
    }
    return best;
}

void Picker::reset() {
    draw_notes_ = false;
    selected_id_ = -1;
    tracking_press_ = false;
    dragging_ = false;
    down_x_ = 0;
    down_y_ = 0;
}

std::vector<const Island*> Picker::unlocked_in(uint8_t chart_mask, Quadrant q) const {
    std::vector<const Island*> out;
    if (!is_quadrant_unlocked(chart_mask, q)) return out;
    for (int i = 0; i < kIslandCount; ++i) {
        if (kIslands[i].quadrant == q) out.push_back(&kIslands[i]);
    }
    return out;
}

void Picker::ensure_selection(const std::vector<const Island*>& list) {
    if (list.empty()) {
        selected_id_ = -1;
        return;
    }
    for (const Island* isl : list) {
        if (isl->id == selected_id_) return;
    }
    selected_id_ = list.front()->id;
}

Output Picker::step(const Input& in) {
    Output out;
    if (!in.open) {
        tracking_press_ = false;
        dragging_ = false;
        out.draw_notes_mode = draw_notes_;
        return out;
    }

    if (in.toggle_draw_pressed) {
        draw_notes_ = !draw_notes_;
        tracking_press_ = false;
        dragging_ = false;
    }
    out.draw_notes_mode = draw_notes_;

    if (draw_notes_) {
        out.action = Action::PassthroughDraw;
        out.selected_island_id = selected_id_;
        return out;
    }

    const auto list = unlocked_in(in.chart_mask, in.quadrant);
    ensure_selection(list);

    // Cycle islands with D-pad / stick / arrow edges.
    if (!list.empty() && (in.prev_pressed != in.next_pressed)) {
        int idx = 0;
        for (int i = 0; i < int(list.size()); ++i) {
            if (list[i]->id == selected_id_) {
                idx = i;
                break;
            }
        }
        const int n = int(list.size());
        idx = in.next_pressed ? (idx + 1) % n : (idx + n - 1) % n;
        selected_id_ = list[size_t(idx)]->id;
    }
    out.selected_island_id = selected_id_;

    // Track pointer press to distinguish single-click island pick from freehand drag drawing.
    if (in.pointer_just_down) {
        tracking_press_ = true;
        dragging_ = false;
        down_x_ = in.pointer_x;
        down_y_ = in.pointer_y;
    }
    if (tracking_press_ && in.pointer_down) {
        const float move = std::hypot(float(in.pointer_x - down_x_), float(in.pointer_y - down_y_));
        if (move >= float(kDragThresholdPx)) dragging_ = true;
    }
    if (dragging_ && in.pointer_down) {
        out.action = Action::PassthroughDraw;
        return out;
    }
    if (in.pointer_just_up && tracking_press_) {
        const bool was_drag = dragging_;
        tracking_press_ = false;
        dragging_ = false;
        if (was_drag) {
            out.action = Action::PassthroughDraw;
            return out;
        }
        // Single click: pick island under pointer.
        if (const Island* hit = hit_test_island(in.chart_mask, in.quadrant, in.pointer_x, in.pointer_y)) {
            selected_id_ = hit->id;
            out.selected_island_id = hit->id;
            out.action = Action::SetAutopilot;
            out.close_chart = true;
            out.target_x = hit->world_x;
            out.target_z = hit->world_z;
            return out;
        }
    }

    // Confirm selected island via A / Enter.
    if (in.confirm_pressed && selected_id_ >= 0) {
        if (const Island* sel = find_island(selected_id_)) {
            if (is_quadrant_unlocked(in.chart_mask, sel->quadrant)) {
                out.action = Action::SetAutopilot;
                out.close_chart = true;
                out.target_x = sel->world_x;
                out.target_z = sel->world_z;
            }
        }
    }

    return out;
}

}  // namespace ph::seachart
