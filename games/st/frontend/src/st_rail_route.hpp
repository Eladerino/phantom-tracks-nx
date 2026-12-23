// The Rail Map with buttons: the D-pad goes from station to station, and A on one draws the route to it with the
// stylus along the rails (touch_seq.hpp), as the player would. The game then asks its own GO! / CANCEL. Nothing is
// written to the game: it takes or refuses the drawn line as always.
//
// The rails are the game's own, read from its memory: the tiles open so far in this realm, the train and the map's
// place on the screen (USA; measured 2026-12-22 in 14 saved scenes, from a new game to a finished one, against the
// ROM's map data). Elsewhere read() finds nothing, and the map is the pointer's as before.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "obj_rect.hpp"
#include "touch_seq.hpp"

namespace st::rail {

constexpr int kCols = 20, kRows = 15;
// The sides of its tile a rail leaves by, as the game's map has them.
enum Side : uint8_t { kSouth = 0x01, kEast = 0x04, kNorth = 0x10, kWest = 0x40 };

struct Tile {
    int x = 0, y = 0;
    bool operator==(const Tile&) const = default;
};

// A stop on the map: a station, or the edge where the rails go on into the next realm.
struct Stop {
    const char* scene;  // the scene it leads to (st_scenes.hpp)
    Tile at;
};
const std::vector<Stop>& stops(int realm);  // (0 forest, 1 snow, 2 ocean, 3 fire; else none)

struct Map {
    bool valid = false;
    int realm = -1;
    std::array<uint8_t, kCols * kRows> sides{};  // the open rails, by row
    int left = 0, top = 0;                       // where the map's corner is on the touch screen (DS pixels)
    float train_x = 0, train_y = 0;              // the train, in tiles
    float ahead_x = 0, ahead_y = 0;              // the way it faces
    uint8_t at(Tile t) const {
        return t.x < 0 || t.x >= kCols || t.y < 0 || t.y >= kRows ? 0 : sides[size_t(t.y * kCols + t.x)];
    }
    Tile train() const;
    int px(Tile t) const { return left + t.x * 12 + 6; }  // a tile's middle on the touch screen
    int py(Tile t) const { return top + t.y * 12 + 6; }
};
// Whether this release's map is known ("BKIE": USA).
bool known_release(const std::string& game_code);
Map read(const std::function<uint32_t(uint32_t)>& peek);

// The shortest way along open rails from the train to `to`, both ends included (empty: none). `ahead`: not starting
// the way the train came from, which the game refuses while it is moving.
std::vector<Tile> route(const Map& m, Tile to, bool ahead);
// The line drawn: the stylus down on the train, along the route, and up. False if it is too long to queue (nothing is).
bool draw(const Map& m, const std::vector<Tile>& way, ntr::TouchSeq& seq);
// The stops the D-pad goes to: those the rails reach and the game shows on its map (a station not found yet has no
// picture there, and stays the player's to find).
std::vector<Stop> reachable(const Map& m, const std::vector<ntr::ObjRect>& objs);
// The stop next to (x, y) (DS pixels) in the direction pushed; -1 if there is none that way.
int next(const Map& m, const std::vector<Stop>& stops, float x, float y, int dx, int dy);

// The game's question once a route is drawn: its two boxes are up. The same places in every language.
bool asking(const std::vector<ntr::ObjRect>& objs);
// The stop a tap at (x, y) means: the nearest within a fingertip; -1 if none, or if the tap is the back arrow's or
// the train's (where a line drawn by hand begins).
int tapped(const Map& m, const std::vector<Stop>& stops, float x, float y);
constexpr int kGoX = 82, kGoY = 125, kCancelX = 168, kCancelY = 125;

// The map's buttons, one frame at a time (pure: tests/test_rail_route.cpp).
class Picker {
public:
    struct Input {
        uint32_t held = 0, pressed = 0;
        bool up = true;      // the pointer is up (else the first direction goes from the train)
        float x = 0, y = 0;  // the pointer (DS pixels)
        bool touch = false;  // the player's own finger or mouse is down, at (touch_x, touch_y) (DS pixels)
        float touch_x = 0, touch_y = 0;
        const std::vector<ntr::ObjRect>* objs = nullptr;
    };
    struct Out {
        uint32_t keys = 0;  // the buttons taken: not the pointer's, nor the game's
        bool move = false;  // the pointer goes to (x, y)
        float x = 0, y = 0;
        const char* log = nullptr;  // what was done, for the debug log
        const char* scene = nullptr;
    };
    Out step(const Map& m, const Input& in, ntr::TouchSeq& seq);
    bool drawing() const { return drawing_; }
    bool playing() const { return playing_; }  // the touches queued are its own: a line, or the tap on CANCEL
    void reset() { *this = Picker(); }

private:
    bool draw_to(const Map& m, const Stop& s, ntr::TouchSeq& seq, Out& o);

    int tap_ = 0;              // frames the finger has been down in one place (0: up; -1: not a tap)
    float tap_x_ = 0, tap_y_ = 0;
    bool open_ = false;       // the map was up last frame
    bool playing_ = false;    // touches of its own are queued
    bool drawing_ = false;    // the line is being drawn
    bool asked_ = false;      // the question was up last frame
    int answer_ = 0;          // frames left for the game to take the line drawn
    const char* scene_ = nullptr;
    std::vector<Tile> other_;  // the way to try if it does not
    uint32_t taken_ = 0;       // buttons taken when they went down: until they are let go
};

}  // namespace st::rail
