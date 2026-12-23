// The Rail Map with buttons (frontend/src/st_rail_route.cpp): the game's map read back, routes along open rails only,
// the line drawn, the D-pad's stations, the question's two answers, and the way ahead when the game refuses one.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#include "ntr/runtime.hpp"
#include "st_rail_route.hpp"

static int failures = 0;
#define CHECK(cond)                                                                       \
    do {                                                                                  \
        if (!(cond)) {                                                                    \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                                                   \
        }                                                                                 \
    } while (0)

using namespace st::rail;

namespace {
// A made-up line in the snow: a loop (4..8, 9..11) with the train on its bottom side at (5,11), heading east; f_snow2
// (4,9) is its corner. A spur runs down from (8,11) to (8,13), and a piece at (13,8) is joined to nothing.
void link(Map& m, Tile a, Tile b) {
    const auto side = [&](Tile f, Tile t) { return t.x > f.x ? kEast : t.x < f.x ? kWest : t.y > f.y ? kSouth : kNorth; };
    m.sides[size_t(a.y * kCols + a.x)] |= side(a, b), m.sides[size_t(b.y * kCols + b.x)] |= side(b, a);
}
Map loop() {
    Map m;
    m.valid = true, m.realm = 1, m.left = 16, m.top = 12;
    for (int x = 4; x < 8; x++) link(m, {x, 9}, {x + 1, 9}), link(m, {x, 11}, {x + 1, 11});
    for (int y = 9; y < 11; y++) link(m, {4, y}, {4, y + 1}), link(m, {8, y}, {8, y + 1});
    link(m, {8, 11}, {8, 12}), link(m, {8, 12}, {8, 13});
    link(m, {13, 8}, {14, 8});
    m.train_x = 5.5f, m.train_y = 11.5f, m.ahead_x = 1.3f, m.ahead_y = 0.0f;
    return m;
}
bool along_rails(const Map& m, const std::vector<Tile>& way) {
    for (size_t i = 1; i < way.size(); i++) {
        const int dx = way[i].x - way[i - 1].x, dy = way[i].y - way[i - 1].y;
        if (std::abs(dx) + std::abs(dy) != 1) return false;
        const uint8_t out = dx > 0 ? kEast : dx < 0 ? kWest : dy > 0 ? kSouth : kNorth;
        const uint8_t in = dx > 0 ? kWest : dx < 0 ? kEast : dy > 0 ? kNorth : kSouth;
        if (!(m.at(way[i - 1]) & out) || !(m.at(way[i]) & in)) return false;
    }
    return true;
}
ntr::ObjRect obj(float x, float y, float w, float h, int priority) {
    ntr::ObjRect o;
    o.x0 = x, o.y0 = y, o.x1 = x + w, o.y1 = y + h, o.priority = priority;
    return o;
}
ntr::ObjRect platform(const Map& m, Tile t) { return obj(float(m.px(t) - 8), float(m.py(t) - 4), 16, 8, 2); }
std::vector<ntr::ObjRect> question() {
    return {obj(50, 109, 32, 16, 0), obj(82, 125, 32, 16, 0), obj(136, 109, 32, 16, 0), obj(168, 125, 32, 16, 0)};
}
void finish(ntr::TouchSeq& seq) {
    int x, y;
    while (seq.busy()) seq.step(x, y);
}
bool said(const Picker::Out& o, const char* text) { return o.log && std::strstr(o.log, text); }

void test_route() {
    const Map m = loop();
    const std::vector<Tile> back = route(m, {4, 9}, false), ahead = route(m, {4, 9}, true);
    CHECK(back.size() == 4 && back[0] == m.train() && back[1] == (Tile{4, 11}) && back.back() == (Tile{4, 9}));
    CHECK(ahead.size() == 10 && ahead[1] == (Tile{6, 11}) && ahead.back() == (Tile{4, 9}));  // (round the loop)
    CHECK(along_rails(m, back) && along_rails(m, ahead));
    CHECK(route(m, {13, 8}, false).empty());   // (rails, but not joined)
    CHECK(route(m, {5, 10}, false).empty());   // (no rail there)
    CHECK(route(m, m.train(), false).empty());
    Map cut = m;  // (a rail not open yet: one side missing is no way through)
    cut.sides[size_t(11 * kCols + 4)] &= uint8_t(~kEast);
    CHECK(route(cut, {4, 9}, false).size() == 10);
    Map west = m;
    west.ahead_x = -1.3f;
    CHECK(route(west, {4, 9}, true).size() == 4);
}

void test_draw() {
    const Map m = loop();
    ntr::TouchSeq seq;
    const std::vector<Tile> way = route(m, {4, 9}, true);
    CHECK(draw(m, way, seq) && !draw(m, way, seq));  // (not over a line being drawn)
    int x = 0, y = 0, lx = 0, ly = 0, n = 0;
    bool first = true, on_rails = true, up = false;
    while (seq.busy()) {
        if (!seq.step(x, y)) { up = true; continue; }
        if (first) CHECK(x == m.px(m.train()) && y == m.py(m.train()));
        else on_rails = on_rails && std::abs(x - lx) + std::abs(y - ly) <= 6;  // (no jumps, no cut corners)
        const Tile t{(x - m.left) / 12, (y - m.top) / 12};
        on_rails = on_rails && m.at(t) != 0;
        first = false, lx = x, ly = y, n++;
    }
    CHECK(on_rails && up && lx == m.px({4, 9}) && ly == m.py({4, 9}) && n < 60);
    CHECK(!draw(m, {}, seq) && !draw(m, {m.train()}, seq) && !seq.busy());
    // Too long for the queue: nothing of it is drawn.
    std::vector<Tile> zigzag;
    for (int i = 0; i < 80; i++) zigzag.push_back({i % 2, i / 2});
    CHECK(!draw(m, zigzag, seq) && !seq.busy());
}

void test_stops() {
    const Map m = loop();
    CHECK(reachable(m, {}).empty());  // (a station with no picture yet is not given away)
    const std::vector<ntr::ObjRect> objs{platform(m, {4, 9}), platform(m, {13, 8})};
    const std::vector<Stop> list = reachable(m, objs);
    CHECK(list.size() == 1 && std::string(list[0].scene) == "f_snow2");
    CHECK(reachable(m, {obj(66, 122, 16, 8, 1)}).empty());  // (the train's or the stylus's own sprite)
    const float tx = float(m.px(m.train())), ty = float(m.py(m.train()));
    CHECK(next(m, list, tx, ty, 0, -1) == 0 && next(m, list, tx, ty, -1, 0) == 0 && next(m, list, tx, ty, 1, 0) == -1);
    Map full;
    full.realm = 0;
    // Every stop of every realm can be gone to from every other.
    for (int realm = 0; realm < 4; realm++) {
        const std::vector<Stop>& all = stops(realm);
        CHECK(all.size() >= 13);
        for (size_t s = 0; s < all.size(); s++) {
            std::vector<char> seen(all.size(), 0);
            std::vector<size_t> open{s};
            seen[s] = 1;
            for (size_t k = 0; k < open.size(); k++)
                for (const auto& [dx, dy] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
                    const Tile t = all[open[k]].at;
                    const int i = next(full, all, float(full.px(t)), float(full.py(t)), dx, dy);
                    if (i >= 0 && !seen[size_t(i)]) seen[size_t(i)] = 1, open.push_back(size_t(i));
                }
            CHECK(open.size() == all.size());
            if (open.size() != all.size()) std::fprintf(stderr, "realm %d from %s: %zu of %zu\n", realm, all[s].scene, open.size(), all.size());
        }
    }
    CHECK(stops(-1).empty() && stops(4).empty());
}

void test_picker() {
    const Map m = loop();
    const std::vector<ntr::ObjRect> objs{platform(m, {4, 9})}, asks = question();
    CHECK(asking(asks) && !asking(objs));
    Picker p;
    ntr::TouchSeq seq;
    Picker::Input in;
    in.objs = &objs, in.x = 128, in.y = 160;
    // The pointer starts at the train, whatever is pressed later goes from where it is.
    Picker::Out o = p.step(m, in, seq);
    CHECK(o.move && o.x == float(m.px(m.train())) && o.y == float(m.py(m.train())) && !o.keys);
    CHECK(!p.step(m, in, seq).move);
    in.held = in.pressed = ntr::KeyUp;
    o = p.step(m, in, seq);
    CHECK(o.move && o.x == float(m.px({4, 9})) && o.y == float(m.py({4, 9})) && (o.keys & ntr::KeyUp));
    in.x = o.x, in.y = o.y, in.pressed = 0;
    CHECK((p.step(m, in, seq).keys & ntr::KeyUp) && !p.step(m, in, seq).move);  // (held: still ours, one step a press)
    in.held = 0;
    CHECK(p.step(m, in, seq).keys == 0);
    // A away from a stop is the pointer's.
    in.held = in.pressed = ntr::KeyA, in.x = 200, in.y = 40;
    CHECK(!(p.step(m, in, seq).keys & ntr::KeyA) && !seq.busy());
    // A on it: the shortest way first.
    in.x = float(m.px({4, 9})), in.y = float(m.py({4, 9}));
    o = p.step(m, in, seq);
    CHECK(said(o, "drawing") && p.drawing() && seq.busy() && (o.keys & ntr::KeyA));
    const int back_frames = seq.frames_left();
    in.pressed = in.held = 0;
    finish(seq);
    // The game refuses it: the way ahead is drawn, once.
    for (int i = 0; i < 100 && !seq.busy(); i++) o = p.step(m, in, seq);
    CHECK(said(o, "refused that way") && seq.busy() && seq.frames_left() > back_frames);
    finish(seq);
    // It takes that one: the pointer goes to GO!, Right to CANCEL, Left back.
    in.objs = &asks;
    o = p.step(m, in, seq);
    CHECK(o.move && o.x == kGoX && o.y == kGoY && !p.drawing());
    in.held = in.pressed = ntr::KeyRight;
    o = p.step(m, in, seq);
    CHECK(o.move && o.x == kCancelX);
    in.held = in.pressed = ntr::KeyLeft;
    CHECK(p.step(m, in, seq).x == kGoX);
    in.held = in.pressed = ntr::KeyA;
    CHECK(!(p.step(m, in, seq).keys & ntr::KeyA) && !seq.busy());  // (A is the pointer's tap on the answer)
    in.held = in.pressed = ntr::KeyB;
    o = p.step(m, in, seq);
    int x = 0, y = 0;
    CHECK((o.keys & ntr::KeyB) && p.playing() && seq.step(x, y) && x == kCancelX && y == kCancelY);
    in.held = in.pressed = 0;
    finish(seq), p.step(m, in, seq);
    CHECK(!p.playing());
    // Refused both ways: it ends, and the buttons are the player's again.
    seq.cancel(), p.reset(), in.objs = &objs;
    in.held = in.pressed = ntr::KeyA;
    p.step(m, in, seq);
    in.held = in.pressed = 0;
    int refused = 0;
    for (int i = 0; i < 300; i++) finish(seq), refused += said(p.step(m, in, seq), "refused");
    CHECK(refused == 2 && !p.drawing() && p.step(m, in, seq).keys == 0);
    // No pointer up (the keys, a phone's own pad): the first direction goes from the train, not from where the pointer was.
    p.reset(), in.up = false, in.x = 0, in.y = 0;
    p.step(m, in, seq);
    in.held = in.pressed = ntr::KeyLeft;
    CHECK(p.step(m, in, seq).x == float(m.px({4, 9})));
    // No map: nothing.
    in.held = in.pressed = ntr::KeyUp;
    o = p.step(Map{}, in, seq);
    CHECK(!o.keys && !o.move);
}

// A finger or the mouse: a tap on a station draws the route there, and nothing else does.
void test_tap() {
    const Map m = loop();
    const std::vector<ntr::ObjRect> objs{platform(m, {4, 9})}, asks = question();
    const float sx = float(m.px({4, 9})), sy = float(m.py({4, 9}));
    Picker p;
    ntr::TouchSeq seq;
    Picker::Input in;
    in.up = false;
    const auto touch = [&](const std::vector<ntr::ObjRect>& shown, float x, float y, int frames, float move = 0) {
        seq.cancel(), p.reset(), in.objs = &shown, in.touch = false;
        p.step(m, in, seq);
        for (int i = 0; i < frames; i++) {
            in.touch = true, in.touch_x = x + move * float(i) / float(frames), in.touch_y = y;
            p.step(m, in, seq);
            if (seq.busy()) return true;  // (never while the finger is down)
        }
        in.touch = false;
        p.step(m, in, seq);
        return seq.busy();
    };
    CHECK(touch(objs, sx, sy, 1) && p.drawing() && touch(objs, sx + 8, sy - 8, 6));
    CHECK(!touch(objs, sx + 30, sy, 6));       // (away from it)
    CHECK(!touch(objs, sx, sy, 60));           // (held)
    CHECK(!touch(objs, sx - 10, sy, 10, 20));  // (a line by hand)
    CHECK(!touch({}, sx, sy, 6));              // (a station not on the map yet)
    CHECK(!touch(asks, sx, sy, 6));            // (GO! and CANCEL are the game's)
    CHECK(!touch(objs, float(m.px(m.train())), float(m.py(m.train())), 6));  // (the train: where a line begins)
    // The answer's own tap, the question gone before the finger lifts: not the map's.
    in.objs = &asks, in.touch = true, in.touch_x = sx, in.touch_y = sy;
    p.step(m, in, seq);
    in.objs = &objs;
    p.step(m, in, seq);
    in.touch = false;
    p.step(m, in, seq);
    CHECK(!seq.busy());
    // The back arrow is the game's, a stop under it or not; two stops near: the nearer.
    CHECK(tapped(m, {{"d_main_f", {0, 14}}}, 22, 180) == -1);
    CHECK(tapped(m, {{"a", {10, 5}}, {"b", {11, 5}}}, float(m.px({11, 5}) - 4), float(m.py({11, 5}))) == 1);
}

void test_read() {
    std::map<uint32_t, uint32_t> ram;
    const auto peek = [&](uint32_t a) { return ram.count(a) ? ram[a] : 0u; };
    CHECK(!read(peek).valid);
    ram[0x027E09A4] = 0x02261640, ram[0x02261640] = 5;  // (t_area1)
    ram[0x027E0CF8] = 0x02280bb8, ram[0x02280bb8 + 8] = 0x02282e5c, ram[0x02280bb8 + 0x10] = 0x000c0010;
    ram[0x027E09BC] = 0x02263b64;
    const auto fx = [](double v) { return uint32_t(int32_t(std::lround(v * 4096))); };
    ram[0x02263b64 + 0x98] = fx(-52.1), ram[0x02263b64 + 0xA0] = fx(48.6);
    ram[0x02263b64 + 0xA4] = fx(-53.4), ram[0x02263b64 + 0xAC] = fx(48.0);
    CHECK(!read(peek).valid);  // (no rail under the train)
    const int i = 5 * kRows + 11;  // (column by column)
    ram[0x02282e5c + 0x10 + uint32_t(i & ~3)] = uint32_t(kEast | kWest) << (8 * (i & 3));
    const Map m = read(peek);
    CHECK(m.valid && m.realm == 1 && m.train() == (Tile{5, 11}) && m.at({5, 11}) == (kEast | kWest) && m.at({11, 5}) == 0);
    CHECK(m.px({5, 11}) == 82 && m.py({5, 11}) == 150 && m.ahead_x < 0);
    ram[0x02282e5c + 0x10] = 0x12345678;  // (something else there)
    CHECK(!read(peek).valid);
    ram[0x02282e5c + 0x10] = 0, ram[0x02261640] = 47;  // (not a realm)
    CHECK(!read(peek).valid);
    CHECK(known_release("BKIE") && !known_release("BKIP"));
}
}  // namespace

int main() {
    test_route();
    test_draw();
    test_stops();
    test_picker();
    test_tap();
    test_read();
    if (failures) {
        std::fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    std::printf("rail_route: all checks passed\n");
    return 0;
}
