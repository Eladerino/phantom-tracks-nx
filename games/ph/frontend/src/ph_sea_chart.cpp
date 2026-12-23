#include "ph_sea_chart.hpp"

#include <algorithm>
#include <cmath>
#include <queue>

namespace ph::seachart {

namespace {
constexpr Harbour kHarbours[] = {
    {0, "Molida Island", 51, 118},   {0, "Spirit Island", 55, 165},  {0, "Cannon Island", 168, 127},
    {0, "Isle of Ember", 199, 172},  {0, "Mercay Island", 205, 75},
    {1, "Bannan Island", 121, 27},   {1, "Isle of Gust", 137, 133},  {1, "Zauz's Island", 175, 45},
    {1, "Uncharted Island", 195, 98},
    {2, "Goron Island", 82, 154},    {2, "Harrow Island", 90, 49},   {2, "Dee Ess Island", 156, 163},
    {2, "Isle of Frost", 201, 57},
    {3, "Isle of Ruins", 94, 108},   {3, "Maze Island", 119, 26},    {3, "Isle of the Dead", 183, 63},
};
}  // namespace

std::span<const Harbour> harbours() { return kHarbours; }

int harbour_at(int sea, float x, float y) {
    int best = -1;
    float near = float(kReach) + 0.01f;
    for (int i = 0; i < int(std::size(kHarbours)); i++) {
        const Harbour& h = kHarbours[i];
        const float d = std::hypot(float(h.x) - x, float(h.y) - y);
        if (h.sea == sea && d < near) near = d, best = i;
    }
    return best;
}

int next_harbour(int sea, float x, float y, int dir) {
    int first = -1, last = -1;
    for (int i = 0; i < int(std::size(kHarbours)); i++)
        if (kHarbours[i].sea == sea) last = i, first = first < 0 ? i : first;
    if (first < 0) return -1;
    if (const int at = harbour_at(sea, x, y); at >= 0)
        return dir > 0 ? (at == last ? first : at + 1) : (at == first ? last : at - 1);
    // (from between two: the nearest that way)
    int best = dir > 0 ? first : last;
    for (int i = first; i <= last; i++)
        if (dir > 0 ? float(kHarbours[i].x) > x : float(kHarbours[i].x) < x) {
            best = i;
            if (dir > 0) break;
        }
    return best;
}

void Water::build(const uint32_t* px, int stride) {
    land_.assign(size_t(kW * kH), 0);
    for (int y = 0; y < 192; y++)
        for (int x = 0; x < 256; x++) {
            // (the paper's edge is torn and scrolled: no land there)
            if (x < 10 || x > 245 || y < 10 || y > 181) continue;
            const uint32_t c = px[y * stride + x];
            const int r = int(c >> 16 & 255), g = int(c >> 8 & 255), b = int(c & 255);
            if (g >= b + 8 || std::abs(r - b) < 18 || r > b) land_[size_t(y / 2 * kW + x / 2)] = 1;  // green, grey, brown
        }
    open_.assign(size_t(kW * kH), 0);
    for (int y = 4; y < kH - 4; y++)
        for (int x = 4; x < kW - 4; x++) {
            bool ok = true;
            for (int v = -kClear; v <= kClear && ok; v++)
                for (int u = -kClear; u <= kClear && ok; u++) ok = !land_[size_t((y + v) * kW + x + u)];
            open_[size_t(y * kW + x)] = ok;
        }
}

bool Water::open(int x, int y) const { return known() && x >= 0 && y >= 0 && cell(x / 2, y / 2); }

bool Water::land(int x, int y) const {
    return known() && x >= 0 && y >= 0 && x < kW * 2 && y < kH * 2 && land_[size_t(y / 2 * kW + x / 2)];
}

bool may_back_up(int sea, const Water& water, Point from, Point to) {
    const float dx = to.x - from.x, dy = to.y - from.y, d = std::hypot(dx, dy);
    if (d <= 0) return true;
    const float x = to.x + dx / d * kStern, y = to.y + dy / d * kStern;  // (the stern)
    if ((to.x < kSeaEdge && dx < 0) || (to.x > 256 - kSeaEdge && dx > 0) || (to.y < kSeaEdge && dy < 0) ||
        (to.y > 192 - kSeaEdge && dy > 0))
        return false;
    if (water.land(int(x), int(y))) return false;
    for (const Harbour& h : kHarbours) {
        const float now = std::hypot(float(h.x) - from.x, float(h.y) - from.y);
        if (h.sea == sea && now < kHarbourRoom && std::hypot(float(h.x) - to.x, float(h.y) - to.y) < now) return false;
    }
    return true;
}

bool Water::line(int ax, int ay, int bx, int by) const {
    const int n = std::max({std::abs(bx - ax), std::abs(by - ay), 1}) * 2;
    for (int i = 0; i <= n; i++)
        if (!cell(int(std::lround(ax + (bx - ax) * double(i) / n)), int(std::lround(ay + (by - ay) * double(i) / n))))
            return false;
    return true;
}

std::vector<Point> Water::way(Point from, Point to) const {
    if (!known()) return {};
    // (a harbour, or the ship beside one, is close to land: the nearest open water)
    const auto nearest = [&](Point p) {
        int best = -1;
        float near = 1e9f;
        for (int y = 0; y < kH; y++)
            for (int x = 0; x < kW; x++)
                if (const float d = std::hypot(float(x) * 2 + 1 - p.x, float(y) * 2 + 1 - p.y); cell(x, y) && d < near)
                    near = d, best = y * kW + x;
        return near < 24 ? best : -1;
    };
    const int a = nearest(from), b = nearest(to);
    if (a < 0 || b < 0) return {};
    std::vector<float> cost(size_t(kW * kH), 1e9f);
    std::vector<int> prev(size_t(kW * kH), -1);
    using Item = std::pair<float, int>;
    std::priority_queue<Item, std::vector<Item>, std::greater<>> todo;
    cost[size_t(a)] = 0, todo.push({0, a});
    while (!todo.empty()) {
        const auto [c, at] = todo.top();
        todo.pop();
        if (at == b) break;
        if (c > cost[size_t(at)]) continue;
        const int x = at % kW, y = at / kW;
        for (int v = -1; v <= 1; v++)
            for (int u = -1; u <= 1; u++) {
                if ((!u && !v) || !cell(x + u, y + v) || !cell(x + u, y) || !cell(x, y + v)) continue;
                const int to_i = (y + v) * kW + x + u;
                const float n = c + (u && v ? 1.41421356f : 1.0f);
                if (n < cost[size_t(to_i)]) cost[size_t(to_i)] = n, prev[size_t(to_i)] = at, todo.push({n, to_i});
            }
    }
    if (cost[size_t(b)] >= 1e9f) return {};
    std::vector<int> cells;
    for (int at = b; at >= 0; at = prev[size_t(at)]) cells.push_back(at);
    std::reverse(cells.begin(), cells.end());
    // Straight wherever it can be.
    std::vector<Point> bends{from};
    for (size_t i = 0; i < cells.size();) {
        bends.push_back({float(cells[i] % kW) * 2 + 1, float(cells[i] / kW) * 2 + 1});
        size_t j = cells.size() - 1;
        while (j > i + 1 && !line(cells[i] % kW, cells[i] / kW, cells[j] % kW, cells[j] / kW)) j--;
        if (i == cells.size() - 1) break;
        i = std::max(i + 1, j);
    }
    bends.push_back(to);
    // A point every few pixels, as the game's own routes have.
    float length = 0;
    for (size_t i = 1; i < bends.size(); i++) length += std::hypot(bends[i].x - bends[i - 1].x, bends[i].y - bends[i - 1].y);
    const float gap = std::max(3.0f, length / float(sailing::kRoutePoints - int(bends.size()) - 2));
    std::vector<Point> out{from};
    for (size_t i = 1; i < bends.size(); i++) {
        const Point p = bends[i - 1], q = bends[i];
        const float d = std::hypot(q.x - p.x, q.y - p.y);
        if (d < 0.5f) continue;
        const int n = std::max(1, int(d / gap));
        for (int k = 1; k <= n; k++) out.push_back({p.x + (q.x - p.x) * float(k) / float(n), p.y + (q.y - p.y) * float(k) / float(n)});
    }
    if (out.size() < 2) out.push_back(to);
    // (the game's ship ends its route a point early: one more, past the harbour, takes it all the way in)
    const Point q = out.back();
    size_t before = out.size() - 2;
    while (before > 0 && std::hypot(q.x - out[before].x, q.y - out[before].y) < 6) before--;
    const Point p = out[before];
    const float d = std::max(0.1f, std::hypot(q.x - p.x, q.y - p.y));
    out.push_back({q.x + (q.x - p.x) / d * kPast, q.y + (q.y - p.y) / d * kPast});
    return out;
}

int Click::step(int sea, bool down, int x, int y) {
    int hit = -1;
    if (down && !down_) x_ = x, y_ = y, moved_ = false;
    else if (down && std::hypot(float(x - x_), float(y - y_)) > 5) moved_ = true;
    else if (!down && down_ && !moved_) hit = harbour_at(sea, float(x_), float(y_));
    down_ = down;
    return hit;
}

}  // namespace ph::seachart
