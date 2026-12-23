// The sea chart's autopilot (free sailing: ph_sailing.hpp): pick an island's harbour on the chart and the ship sails
// there by itself, round land and rocks. The harbours are the anchors the chart shows. A click or tap on one, or the
// D-pad to go from one to the next and A. A line drawn from the ship is still the player's own route.
//
// Where they are: the game's own list of what stands at sea (Map/sea/map00..03.bin, the anchors' objects), in chart
// pixels. Where the sea is open: the chart's own picture, from the player's ROM (ph_adventure_art.hpp kPicChart0).
#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "ph_sailing.hpp"

namespace ph::seachart {

using sailing::Point;

struct Harbour {
    int sea;  // the sea's map (0 southwest, 1 northwest, 2 southeast, 3 northeast)
    const char* name;
    int x, y;  // the anchor, chart pixels
};
std::span<const Harbour> harbours();
// The harbour at (x, y) on that sea's chart, as near as a finger can tell; -1 none.
constexpr int kReach = 9;
int harbour_at(int sea, float x, float y);
// The next (dir 1) or last (-1) harbour of that sea after the one at (x, y); left to right.
int next_harbour(int sea, float x, float y, int dir);

// A sea's open water, 2 x 2 pixels a cell, kept clear of land.
class Water {
public:
    static constexpr int kW = 128, kH = 96, kClear = 2;
    static constexpr float kPast = 4.0f;  // the route goes this far past the harbour
    void build(const uint32_t* argb, int stride);  // the chart's picture, 256 x 192
    bool known() const { return !open_.empty(); }
    bool open(int x, int y) const;                 // chart pixels
    bool land(int x, int y) const;                 // on land or a rock itself
    // A way from `from` to `to`, a point every few pixels, and one past `to`; empty if there is none.
    std::vector<Point> way(Point from, Point to) const;

private:
    bool cell(int cx, int cy) const { return cx >= 0 && cy >= 0 && cx < kW && cy < kH && open_[size_t(cy * kW + cx)]; }
    bool line(int ax, int ay, int bx, int by) const;
    std::vector<uint8_t> open_, land_;
};

// Whether the ship at `from` may back up to `to` there: not onto land or rocks, off the sea's edge, or into a harbour
// (the game docks a ship that comes near one).
constexpr float kStern = 5.0f, kHarbourRoom = 10.0f;
constexpr float kSeaEdge = 22.0f;  // from the chart's edge (measured: the game goes to the next sea at y 176 of 192)
bool may_back_up(int sea, const Water& water, Point from, Point to);

// A click or tap on the chart: the harbour under it, once it is let go without having moved.
class Click {
public:
    int step(int sea, bool down, int x, int y);  // -> harbours()' index or -1

private:
    bool down_ = false, moved_ = false;
    int x_ = 0, y_ = 0;
};

}  // namespace ph::seachart
