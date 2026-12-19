// The gateway's screens: the games side by side, the chosen one wider and lit, one game's page (Play, Install, its
// folders and controls), and the options (options.hpp).
// Drawing only; main.cpp moves the choice and acts on it.
#pragma once

#include <string>
#include <vector>

#include "canvas.hpp"
#include "gateway.hpp"
#include "launcher_ux.hpp"
#include "options.hpp"

namespace gateway {

enum class Hit { None, Game0, Game1, Play, Continue, Install, Back, Options, Other, Row, Less, More };

// The games' scenes (tools/gen_scenes.py), 1000x720, what each shows around column 500; their titles.
struct Art {
    Picture scene[2], title[2];
    bool load(const std::string& folder);
};

struct View {
    bool page = false;       // a game's page, else the two games
    bool options = false;    // the options, over either
    std::vector<OptionRow> rows;
    int option = 0;          // the row chosen
    int game = 0;            // the one chosen
    float side = 0;          // how far the split has moved to the second game: 0..1, on its way to `game` (step)
    float time = 0;          // seconds: the lights' slow breath
    enum class Music { None, Making, On, Off } music = Music::None;  // the chosen game's (None: nothing to play)
    int row = 0;             // on the page: 0 Play, 1 Install, 2 Back
    Status status[2];
    const Picture* picture[2] = {};  // continue pictures, only when the player asked for them
    std::string note;        // one line at the bottom, over the hints
    bool note_bad = false;
    float progress = -1;     // 0..1 while a game is unpacked
};

struct HitBox {
    float x, y, w, h;
    Hit hit;
    int row = 0;  // Row, Less, More: which option
};

// Moves the split and the clock on by `seconds`.
void step(View& v, float seconds);
void draw(Canvas& c, const Art& art, const View& v, std::vector<HitBox>& hits);
// The intro, provisional Two Moons: the two drawn scenes, a gold seam, a title card. No game artwork, and it
// reads in silence. `under` is drawn first by the caller on the last fade, so there is no black frame.
void draw_splash(Canvas& c, const Art& art, const SplashClock& clock);
struct Under {
    Hit hit = Hit::None;
    int row = 0;
    bool operator==(const Under&) const = default;
};
Under hit_at(const std::vector<HitBox>& hits, float x, float y);

}  // namespace gateway
