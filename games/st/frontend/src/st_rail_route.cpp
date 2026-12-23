#include "st_rail_route.hpp"

#include <algorithm>
#include <cmath>
#include <deque>

#include "ntr/runtime.hpp"

namespace st::rail {

namespace {
constexpr uint32_t kMapPtr = 0x027E0CF8;    // the rail map: +0x08 its rails, +0x10 / +0x12 its corner on the screen
constexpr uint32_t kTrainPtr = 0x027E09BC;  // the train: +0x98 its back end's x, y, z, +0xA4 its front end's
constexpr uint32_t kScenePtr = 0x027E09A4;  // the current scene (st_hooks.hpp kSceneState)
constexpr uint32_t kGrid = 0x10;            // the open rails in the rails' object: a byte a tile, column by column
constexpr int kFirstRealm = 4;              // t_area0 .. t_area3 (st_scenes.hpp)
constexpr int kFramesATile = 3;             // (the game takes a line drawn at one frame a tile: measured)
constexpr int kAnswerFrames = 40;           // the question comes well within this
constexpr int kTapFrames = 30;              // a finger down longer than this is no tap,
constexpr float kTapMove = 5.0f;            // nor one that moves farther (a line drawn by hand)
constexpr float kTapReach = 14.0f;          // a fingertip: a tile is 12 pixels, a station's picture a little more
constexpr float kArrowX = 32.0f, kArrowY = 160.0f;  // the back arrow, in the bottom left corner

constexpr uint32_t kDpad = ntr::KeyUp | ntr::KeyDown | ntr::KeyLeft | ntr::KeyRight;
constexpr uint32_t kKeys = kDpad | ntr::KeyA | ntr::KeyB;

struct Dir {
    int dx, dy;
    uint8_t out, in;  // the side it leaves a tile by, and enters the next by
};
constexpr Dir kDirs[4] = {{1, 0, kEast, kWest}, {-1, 0, kWest, kEast}, {0, -1, kNorth, kSouth}, {0, 1, kSouth, kNorth}};

bool in_ram(uint32_t a) { return a >= 0x02000000 && a < 0x02400000 && !(a & 3); }
float fx32(uint32_t v) { return float(int32_t(v)) / 4096.0f; }
}  // namespace

// From the ROM's map data (each realm's STAB list).
const std::vector<Stop>& stops(int realm) {
    static const std::vector<Stop> kStops[4] = {
        {{"f_htown", {15, 3}}, {"d_main_f", {19, 0}}, {"f_forest1", {12, 9}}, {"f_forest2", {7, 8}}, {"f_first", {8, 13}},
         {"d_forest", {7, 1}}, {"f_bridge2", {15, 12}}, {"f_rabbit", {3, 4}}, {"f_trnnpc", {0, 2}}, {"t_area1", {2, 0}},
         {"t_area1", {5, 0}}, {"t_area1", {11, 0}}, {"t_area1", {15, 0}}, {"t_area2", {19, 7}}, {"t_area2", {19, 12}}},
        {{"f_snow", {5, 11}}, {"d_snow", {3, 1}}, {"f_snow2", {4, 9}}, {"f_tetsuo", {13, 8}}, {"f_bridge", {14, 11}},
         {"d_main_f", {19, 14}}, {"f_trnnpc", {0, 1}}, {"f_kakushi1", {1, 1}}, {"f_kakushi1", {14, 1}}, {"t_area0", {2, 14}},
         {"t_area0", {5, 14}}, {"t_area0", {11, 14}}, {"t_area0", {15, 14}}, {"t_area3", {19, 4}}, {"t_area3", {19, 10}}},
        {{"d_water", {17, 5}}, {"f_water", {3, 12}}, {"f_water2", {8, 12}}, {"f_sand", {7, 2}}, {"d_sand", {14, 2}},
         {"d_main_f", {0, 0}}, {"f_ajito", {2, 7}}, {"f_trnnpc", {0, 1}}, {"f_water3", {18, 14}}, {"t_area3", {3, 0}},
         {"t_area3", {10, 0}}, {"t_area3", {18, 0}}, {"t_area0", {0, 7}}, {"t_area0", {0, 12}}},
        {{"f_flame5", {8, 9}}, {"d_main_f", {0, 14}}, {"f_flame4", {18, 4}}, {"f_flame3", {5, 8}}, {"d_flame", {12, 5}},
         {"f_trnnpc", {0, 1}}, {"f_kakushi3", {18, 1}}, {"f_kakushi2", {3, 1}}, {"t_area2", {3, 14}}, {"t_area2", {10, 14}},
         {"t_area2", {18, 14}}, {"t_area1", {0, 4}}, {"t_area1", {0, 10}}},
    };
    static const std::vector<Stop> kNone;
    return realm >= 0 && realm < 4 ? kStops[realm] : kNone;
}

bool known_release(const std::string& game_code) { return game_code == "BKIE"; }

Tile Map::train() const { return {int(std::floor(train_x)), int(std::floor(train_y))}; }

Map read(const std::function<uint32_t(uint32_t)>& peek) {
    Map m;
    const uint32_t scene = peek(kScenePtr), map = peek(kMapPtr), train = peek(kTrainPtr);
    if (!in_ram(scene) || !in_ram(map) || !in_ram(train)) return m;
    const int realm = int(peek(scene)) - kFirstRealm;
    const uint32_t rails = peek(map + 8);
    if (realm < 0 || realm > 3 || !in_ram(rails)) return m;
    m.realm = realm;
    for (int i = 0; i < kCols * kRows; i += 4) {
        const uint32_t w = peek(rails + kGrid + uint32_t(i));
        for (int b = 0; b < 4; b++) {
            const uint8_t s = uint8_t(w >> (8 * b));
            if (s & ~(kSouth | kEast | kNorth | kWest)) return m;  // (not the rails: other data there)
            m.sides[size_t(((i + b) % kRows) * kCols + (i + b) / kRows)] = s;
        }
    }
    const uint32_t corner = peek(map + 0x10);
    m.left = int16_t(corner & 0xFFFF), m.top = int16_t(corner >> 16);
    if (std::abs(m.left) > 64 || std::abs(m.top) > 64) return m;
    const float bx = fx32(peek(train + 0x98)), bz = fx32(peek(train + 0xA0));
    const float fx = fx32(peek(train + 0xA4)), fz = fx32(peek(train + 0xAC));
    m.train_x = bx / 12.0f + 10.0f, m.train_y = bz / 12.0f + 7.5f;
    m.ahead_x = fx - bx, m.ahead_y = fz - bz;
    m.valid = m.at(m.train()) != 0;
    return m;
}

namespace {
// The side the train came from: of its tile's own, the one farthest behind it. (An end of the line has one side only,
// and that may be the way ahead.)
uint8_t side_behind(const Map& m) {
    const Tile t = m.train();
    const uint8_t sides = m.at(t);
    uint8_t behind = 0;
    float worst = 0.0f;
    for (const Dir& d : kDirs) {
        if (!(sides & d.out)) continue;
        const float sx = float(t.x) + 0.5f + 0.5f * float(d.dx) - m.train_x, sy = float(t.y) + 0.5f + 0.5f * float(d.dy) - m.train_y;
        const float n = std::hypot(sx, sy);
        const float along = n > 0.01f ? (sx * m.ahead_x + sy * m.ahead_y) / n : 0.0f;
        if (along < worst) worst = along, behind = d.out;
    }
    return behind;
}
}  // namespace

std::vector<Tile> route(const Map& m, Tile to, bool ahead) {
    std::vector<Tile> way;
    const Tile from = m.train();
    if (!m.valid || !m.at(from) || !m.at(to) || from == to) return way;
    const uint8_t barred = ahead ? side_behind(m) : 0;
    std::array<int, kCols * kRows> prev;
    prev.fill(-1);
    const auto id = [](Tile t) { return t.y * kCols + t.x; };
    std::deque<Tile> open{from};
    prev[size_t(id(from))] = id(from);
    while (!open.empty() && prev[size_t(id(to))] < 0) {
        const Tile t = open.front();
        open.pop_front();
        for (const Dir& d : kDirs) {
            const Tile n{t.x + d.dx, t.y + d.dy};
            if (!(m.at(t) & d.out) || !(m.at(n) & d.in) || prev[size_t(id(n))] >= 0) continue;
            if (t == from && d.out == barred) continue;
            prev[size_t(id(n))] = id(t);
            open.push_back(n);
        }
    }
    if (prev[size_t(id(to))] < 0) return way;
    for (int i = id(to); i != id(from); i = prev[size_t(i)]) way.push_back({i % kCols, i / kCols});
    way.push_back(from);
    std::reverse(way.begin(), way.end());
    return way;
}

bool draw(const Map& m, const std::vector<Tile>& way, ntr::TouchSeq& seq) {
    if (way.size() < 2 || seq.busy()) return false;
    bool ok = seq.press(m.px(way[0]), m.py(way[0]), 4);
    for (size_t a = 0, b = 1; b < way.size(); b++) {  // (a straight run is one drag)
        const int dx = way[b].x - way[b - 1].x, dy = way[b].y - way[b - 1].y;
        if (b + 1 < way.size() && way[b + 1].x - way[b].x == dx && way[b + 1].y - way[b].y == dy) continue;
        ok = ok && seq.drag(m.px(way[a]), m.py(way[a]), m.px(way[b]), m.py(way[b]), int(b - a) * kFramesATile + 1);
        a = b;
    }
    ok = ok && seq.press(m.px(way.back()), m.py(way.back()), 3) && seq.release();
    if (!ok) seq.cancel();
    return ok;
}

std::vector<Stop> reachable(const Map& m, const std::vector<ntr::ObjRect>& objs) {
    std::vector<Stop> out;
    for (const Stop& s : stops(m.realm)) {
        if (route(m, s.at, false).empty()) continue;
        const float x = float(m.px(s.at)), y = float(m.py(s.at));
        const bool edge = s.scene[0] == 't';
        // (the map's own pictures: behind the train and the stylus, priority 2)
        const bool shown = std::any_of(objs.begin(), objs.end(), [&](const ntr::ObjRect& o) {
            return o.priority == 2 && x >= o.x0 && x < o.x1 && y >= o.y0 && y < o.y1;
        });
        if (edge || shown) out.push_back(s);
    }
    return out;
}

int next(const Map& m, const std::vector<Stop>& stops, float x, float y, int dx, int dy) {
    int best = -1;
    float best_score = 0.0f;
    for (size_t i = 0; i < stops.size(); i++) {
        const float ox = float(m.px(stops[i].at)) - x, oy = float(m.py(stops[i].at)) - y;
        const float along = ox * float(dx) + oy * float(dy), across = std::abs(ox * float(dy)) + std::abs(oy * float(dx));
        if (along < 4.0f) continue;
        const float score = along + 2.0f * across;
        if (best < 0 || score < best_score) best = int(i), best_score = score;
    }
    return best;
}

int tapped(const Map& m, const std::vector<Stop>& stops, float x, float y) {
    if (x < kArrowX && y >= kArrowY) return -1;
    const Tile t = m.train();
    float best = std::min(kTapReach, std::hypot(float(m.px(t)) - x, float(m.py(t)) - y));
    int found = -1;
    for (size_t i = 0; i < stops.size(); i++) {
        const float d = std::hypot(float(m.px(stops[i].at)) - x, float(m.py(stops[i].at)) - y);
        if (d < best) best = d, found = int(i);
    }
    return found;
}

bool asking(const std::vector<ntr::ObjRect>& objs) {
    // (each box is four 32x16 sprites: a corner of GO! and one of CANCEL)
    const auto has = [&](float x, float y) {
        return std::any_of(objs.begin(), objs.end(), [&](const ntr::ObjRect& o) {
            return o.priority == 0 && o.x0 == x && o.y0 == y && o.w() == 32.0f && o.h() == 16.0f;
        });
    };
    return has(50, 109) && has(82, 125) && has(136, 109) && has(168, 125);
}

bool Picker::draw_to(const Map& m, const Stop& s, ntr::TouchSeq& seq, Out& o) {
    // (the shortest way, whichever end of the train it leaves from; a moving train's is refused if it is behind)
    std::vector<Tile> way = route(m, s.at, false), ahead = route(m, s.at, true);
    if (way.size() < 2) return false;
    drawing_ = draw(m, way, seq);
    other_ = ahead.size() > 1 && !(ahead[1] == way[1]) ? std::move(ahead) : std::vector<Tile>();
    scene_ = s.scene;
    o.log = drawing_ ? "drawing the route to" : "the route is too long to draw to", o.scene = s.scene;
    return true;
}

Picker::Out Picker::step(const Map& m, const Input& in, ntr::TouchSeq& seq) {
    static const std::vector<ntr::ObjRect> kNoObjs;
    const std::vector<ntr::ObjRect>& objs = in.objs ? *in.objs : kNoObjs;
    Out o;
    if (!m.valid) {
        reset();
        return o;
    }
    const uint32_t pressed = in.pressed & kKeys;
    playing_ = playing_ && seq.busy();
    const float train_x = float(m.px(m.train())), train_y = float(m.py(m.train()));
    const float x = in.up ? in.x : train_x, y = in.up ? in.y : train_y;
    taken_ &= in.held;
    const auto go = [&](float x, float y) { o.move = true, o.x = x, o.y = y; };
    const bool asks = asking(objs);
    const int dx = (pressed & ntr::KeyRight) ? 1 : (pressed & ntr::KeyLeft) ? -1 : 0;
    const int dy = dx ? 0 : (pressed & ntr::KeyDown) ? 1 : (pressed & ntr::KeyUp) ? -1 : 0;
    if (!open_) open_ = true, go(train_x, train_y), o.log = "the pointer starts at the train";
    if (drawing_ && !seq.busy()) drawing_ = false, answer_ = kAnswerFrames;
    // A tap, known when the finger lifts: one begun over the question, or while a line is drawn, is not the map's.
    const bool quiet = !drawing_ && !asks && answer_ == 0 && !seq.busy();
    bool tap = false;
    if (in.touch) {
        if (tap_ == 0) tap_ = quiet ? 1 : -1, tap_x_ = in.touch_x, tap_y_ = in.touch_y;
        else if (tap_ > 0 && (++tap_ > kTapFrames || std::hypot(in.touch_x - tap_x_, in.touch_y - tap_y_) > kTapMove)) tap_ = -1;
    } else {
        tap = tap_ > 0 && quiet, tap_ = 0;
    }
    if (drawing_) {
        taken_ |= pressed;
    } else if (asks) {
        answer_ = 0, other_.clear();
        if (!asked_) go(kGoX, kGoY), o.log = "the game asks", o.scene = scene_;
        if (dx) go(dx < 0 ? kGoX : kCancelX, kGoY);
        if ((pressed & ntr::KeyB) && seq.tap(kCancelX, kCancelY, 4)) playing_ = true, o.log = "cancelled", o.scene = scene_;
        taken_ |= pressed & (kDpad | ntr::KeyB);
    } else if (answer_ > 0) {
        taken_ |= pressed;
        if (--answer_ == 0) {
            const std::vector<Tile> way = std::move(other_);
            other_.clear();
            drawing_ = draw(m, way, seq);
            o.log = drawing_ ? "refused that way, drawing the way ahead" : "refused", o.scene = scene_;
        }
    } else if (tap) {
        const std::vector<Stop> list = reachable(m, objs);
        if (const int i = tapped(m, list, tap_x_, tap_y_); i >= 0) draw_to(m, list[size_t(i)], seq, o);
    } else if (dx || dy) {
        const std::vector<Stop> list = reachable(m, objs);
        if (const int i = next(m, list, o.move ? o.x : x, o.move ? o.y : y, dx, dy); i >= 0) {
            go(float(m.px(list[size_t(i)].at)), float(m.py(list[size_t(i)].at)));
            o.log = "at", o.scene = list[size_t(i)].scene;
        }
        taken_ |= pressed & kDpad;
    } else if ((pressed & ntr::KeyA) && !seq.busy()) {
        for (const Stop& s : reachable(m, objs)) {
            if (std::hypot(float(m.px(s.at)) - x, float(m.py(s.at)) - y) > 7.0f) continue;
            if (draw_to(m, s, seq, o)) taken_ |= ntr::KeyA;
            break;
        }
    }
    asked_ = asks, playing_ = playing_ || drawing_;
    // (a press can be down and up within one frame: its bit is taken now, and until it is let go)
    o.keys = taken_ | (drawing_ || answer_ > 0 ? kKeys : 0);
    return o;
}

}  // namespace st::rail
