#include "screens.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace gateway {
namespace {

constexpr Colour kWhite{247, 248, 246}, kSoft{196, 204, 214}, kGood{150, 226, 170}, kBad{255, 170, 146};
constexpr Colour kSeam{255, 226, 160}, kInk{8, 12, 24};
// Each game's light (the moon, the lamp), the dark of its ground, and a panel on it.
constexpr Colour kLight[2] = {{140, 218, 222}, {255, 196, 110}};
constexpr Colour kGround[2] = {{5, 16, 32}, {20, 11, 22}};
constexpr Colour kPanel[2] = {{12, 38, 60}, {50, 26, 42}};

const char* const kControls[2][8][2] = {
    {{"Left stick, D-pad", "Walk and run"},
     {"B", "Sword"},
     {"A", "Talk, read, pick up (with a direction: roll)"},
     {"L or R held", "Ready the item"},
     {"Right stick, ZR, ZL", "Aim, use, quick action"},
     {"At sea: Up / Down", "Go and stop the ship"},
     {"L3  |  R3", "Swap screens  |  Blow into the microphone"},
     {"- and + together", "The port's menu: settings, states, Quit"}},
    {{"Left stick, D-pad", "Walk and run"},
     {"B", "Sword"},
     {"A", "Talk, read, pick up (with a direction: roll)"},
     {"L or R held", "Ready the item"},
     {"Right stick, ZR, ZL", "Aim, use, quick action"},
     {"Train: Up / Down", "The lever (Left / Right: the rail switch)"},
     {"L3  |  R3", "Swap screens  |  Blow (the Spirit Flute)"},
     {"- and + together", "The port's menu: settings, states, Quit"}},
};

const char* program_line(const Status& s) {
    if (!s.packed) return "Not in this build";
    return s.program == Program::Ready ? "Installed" : s.program == Program::Old ? "Update ready" : "Installs on first play";
}

// What the chosen game's line says under Play: what stands in the way, else what Play will do.
std::pair<std::string, Colour> home_line(const Status& s) {
    if (!s.packed) return {"Not in this build", kBad};
    if (s.rom.empty()) return {"ROM not found. Details shows where it goes", kBad};
    if (s.rom_state == Rom::Refused) return {"This dump is not supported. Details shows why", kBad};
    if (s.rom_state == Rom::Unknown) return {"This dump is not recognised. Details shows why", kBad};
    if (s.program != Program::Ready) return {s.program == Program::Old ? "Updates when you play" : "Installs when you play", kSoft};
    return {s.save ? "Save found" : "No save yet", s.save ? kGood : kSoft};
}

void line(Canvas& c, float x, float y, const std::string& label, const std::string& value, Colour colour) {
    c.text(x, y, 24, label, kSoft);
    c.text(x + 100, y, 24, value, colour);
}

void key(Canvas& c, float x, float y, const char* name, Colour face, Colour letter) {  // a button, its centre at x, y
    c.box(x - 16, y - 16, 32, 32, 16, face);
    c.text(x, y + 8, 24, name, letter, 1);
}

// The buttons at the bottom right. A finger can tap the one for the options.
void hints(Canvas& c, const std::vector<std::pair<const char*, const char*>>& keys, std::vector<HitBox>* hits = nullptr) {
    float x = Canvas::W - 48;
    for (auto it = keys.rbegin(); it != keys.rend(); ++it) {
        x -= c.width(24, it->second);
        c.text(x, 692, 24, it->second, kWhite);
        x -= 26;
        key(c, x, 684, it->first, kWhite, kInk);
        if (hits && *it->first == '-') hits->push_back({x - 20, 660, c.width(24, it->second) + 60, 60, Hit::Options});
        x -= 46;
    }
}

void footer(Canvas& c, const View& v, float x) {
    if (v.progress >= 0) {
        c.box(x, 676, 360, 14, 7, {255, 255, 255, 60});
        if (v.progress > 0.02f) c.box(x, 676, 360 * v.progress, 14, 7, kLight[v.game]);
        c.text(x + 380, 692, 24, v.note, kWhite);
    } else if (!v.note.empty()) {
        c.text(x, 692, 24, v.note, v.note_bad ? kBad : kWhite);
    }
}

// The lights that breathe: the sand's glow, the engine's lamp. `at`: where the scene's column 500 is on the screen.
void lights(Canvas& c, int game, float at, float time, float strength) {
    const float breath = 0.5f + 0.5f * std::sin(time * 1.6f);
    const Colour warm{255, 226, 150, uint8_t(strength * (40 + 70 * breath))};
    if (game) c.glow(at, 176, 92, warm);
    else c.glow(at, 372, 105, warm);
}

// What Y does, where there is music for the game (or will be in a moment).
std::vector<std::pair<const char*, const char*>> with_music(const View& v, std::vector<std::pair<const char*, const char*>> keys) {
    if (v.music != View::Music::None)
        keys.insert(keys.begin(), {"Y", v.music == View::Music::Off ? "Music on" : v.music == View::Music::Making ? "Making its music" : "Music off"});
    return keys;
}

void home(Canvas& c, const Art& art, const View& v, std::vector<HitBox>& hits) {
    const float side = v.side * v.side * (3 - 2 * v.side);  // (eases in and out)
    const float seam = 770 - 260 * side;
    const float mid[2] = {seam / 2, (seam + Canvas::W) / 2}, on[2] = {1 - side, side};
    for (int i = 0; i < 2; i++) {
        if (v.picture[i])  // faded well down; the buttons keep their own plates below
            c.cover(*v.picture[i], i ? seam : -200, i ? Canvas::W + 200 : seam, 0.30f + 0.22f * on[i]);
        else
            c.scene(art.scene[i], 500, mid[i], i ? seam : -200, i ? Canvas::W + 200 : seam, 0.42f + 0.58f * on[i]);
        // (the name in the middle of its side, at its own height: the split leans)
        const float scale = 0.72f + 0.28f * on[i];
        c.sprite(art.title[i], mid[i] - 12 * (1 - on[i]), 530 - 60 * scale, scale, 0.6f + 0.4f * on[i], 1);
        if (on[i] > 0.5f) lights(c, i, mid[i], v.time, on[i] * 2 - 1);
    }
    c.slash(seam, 5, kSeam);
    c.shade(640, Canvas::H, kInk, 0, 0.75f);
    const int g = v.game;
    const Status& s = v.status[g];
    // Play and its line, under the chosen game's title once the split has come to it.
    if (const float shown = std::clamp(on[g] * 3 - 2, 0.0f, 1.0f); shown > 0) {
        const auto faded = [&](Colour k) { return k.a = uint8_t(float(k.a) * shown), k; };
        const bool ready = s.packed && !s.rom.empty();
        const char* verb = ready ? "Play" : "Details";
        const float w = ready ? 190 : 220, x = mid[g] - w / 2;
        c.box(x, 560, w, 58, 29, faded(kLight[g]));
        key(c, x + 38, 589, ready ? "A" : "X", faded(kInk), faded(kLight[g]));
        c.text(x + 64 + (w - 84) / 2, 600, 32, verb, faded(kInk), 1);
        const auto [text, colour] = home_line(s);
        if (v.picture[g])  // no text on the game: its own opaque plate
            c.box(mid[g] - c.width(24, text) / 2 - 18, 622, c.width(24, text) + 36, 40, 20,
                  {kInk.r, kInk.g, kInk.b, uint8_t(235 * shown)});
        c.text(mid[g], 651, 24, text, faded(colour), 1);
    }
    hits.push_back({0, 0, seam, 660, Hit::Game0});
    hits.push_back({seam, 0, Canvas::W - seam, 660, Hit::Game1});
    footer(c, v, 48);
    if (v.note.empty()) {
        if (s.packed && !s.rom.empty()) hints(c, with_music(v, {{"X", "Details"}, {"-", "Options"}, {"+", "Exit"}}), &hits);
        else hints(c, {{"-", "Options"}, {"+", "Exit"}}, &hits);  // (Details is the button above)
    }
}

void page(Canvas& c, const Art& art, const View& v, std::vector<HitBox>& hits) {
    const Game& g = kGames[v.game];
    const Status& s = v.status[v.game];
    const Colour light = kLight[v.game], panel = kPanel[v.game];
    constexpr float kMid = 215, kSeamAt = 440;
    c.gradient(panel, kGround[v.game]);
    c.scene(art.scene[v.game], 500, kMid, -200, kSeamAt, 0.8f);
    c.slash(kSeamAt, 5, kSeam);
    const std::string cont = s.resume ? (s.resume_time.empty() ? "Continue" : "Continue  " + s.resume_time) : "Continue";
    const std::string rows[4] = {"Play", cont,
                                 s.program == Program::Missing ? "Install" : s.program == Program::Old ? "Update" : "Install again",
                                 "Back"};
    const Hit row_hits[4] = {Hit::Play, Hit::Continue, Hit::Install, Hit::Back};
    for (int i = 0; i < 4; i++) {
        const float x = 52, y = 408 + 66 * float(i), w = 290;
        const bool on = v.row == i, dead = i == 1 && !s.resume;
        c.box(x, y, w, 56, 28, on ? light : Colour{kInk.r, kInk.g, kInk.b, 235});
        c.text(x + w / 2, y + 39, 27, rows[i], dead && !on ? kSoft : on ? kInk : kWhite, 1);
        hits.push_back({x, y, w, 56, row_hits[i]});
    }
    // (the column at the right of the split: it starts past the split's lean at the top)
    c.sprite(art.title[v.game], 534, 30, 0.8f, 1);
    c.text(540, 120, 24, s.version.empty() ? program_line(s) : s.version + ", " + (s.program == Program::Ready ? "installed" :
           s.program == Program::Old ? "update ready" : "installs on first play"), kSoft);
    for (int i = 0; i < 8; i++) {
        const float y = 180 + 38 * float(i);
        c.text(540, y, 22, kControls[v.game][i][0], light);
        c.text(772, y, 22, kControls[v.game][i][1], kWhite);
    }
    const std::string dir = std::string("/switch/") + g.id + "-recomp/";
    c.box(500, 490, 780 - 48, 150, 18, {kInk.r, kInk.g, kInk.b, 120});
    if (s.rom_state == Rom::Refused) {
        line(c, 528, 534, "ROM", s.rom_found + ", not supported", kBad);
        c.text(628, 568, 24, "The supported dump is " + s.rom_supported + ".", kWhite);
    } else if (s.rom_state == Rom::Unknown) {
        line(c, 528, 534, "ROM", "Not recognised", kBad);
        c.text(628, 568, 24, "The supported dump is " + s.rom_supported + ".", kWhite);
    } else {
        line(c, 528, 534, "ROM", s.rom.empty() ? "Not found. Put your own dump at" : dir + "rom/" + s.rom.filename().string(),
             s.rom.empty() ? kBad : kGood);
        if (s.rom.empty()) c.text(628, 568, 24, dir + "rom/" + g.rom_name, kWhite);
    }
    line(c, 528, 612, "Saves", dir + "data/saves/", kWhite);
    footer(c, v, 500);
    if (v.note.empty()) hints(c, with_music(v, {{"A", "Choose"}, {"B", "Back"}, {"-", "Options"}, {"+", "Exit"}}), &hits);
}

// `s`, cut short with dots where it is wider than `most`.
std::string fitted(Canvas& c, float size, std::string s, float most) {
    if (c.width(size, s) <= most) return s;
    while (!s.empty() && c.width(size, s + "...") > most) {
        while (s.size() > 1 && (uint8_t(s.back()) & 0xC0) == 0x80) s.pop_back();  // (a whole letter)
        s.pop_back();
    }
    return s + "...";
}

void options(Canvas& c, const Art& art, const View& v, std::vector<HitBox>& hits) {
    const Colour light = kLight[v.game], panel = kPanel[v.game];
    constexpr float kMid = 190, kSeamAt = 390;
    c.gradient(panel, kGround[v.game]);
    c.scene(art.scene[v.game], 500, kMid, -200, kSeamAt, 0.8f);
    c.slash(kSeamAt, 5, kSeam);
    const std::pair<const char*, Hit> sides[2] = {{kGames[1 - v.game].title, Hit::Other}, {"Back", Hit::Back}};
    for (int i = 0; i < 2; i++) {
        const float x = 28, y = 518 + 66 * float(i), w = 284;
        c.box(x, y, w, 56, 28, {kInk.r, kInk.g, kInk.b, 205});
        c.text(x + w / 2, y + 37, 25, sides[i].first, kWhite, 1);
        hits.push_back({x, y, w, 56, sides[i].second});
    }
    constexpr float kLeft = 470, kRight = 1232, kValue = 880, kRow = 33;
    float y = 16;
    for (size_t i = 0; i < v.rows.size(); i++) {
        const OptionRow& r = v.rows[i];
        if (r.section) {
            if (i) y += 8;
            c.text(kLeft + 20, y + 26, 26, r.section, light);
            y += 34;
        }
        const bool on = int(i) == v.option;
        const Colour ink = on ? kInk : kWhite;
        if (on) c.box(kLeft, y, kRight - kLeft, kRow, kRow / 2, light);
        c.text(kLeft + 20, y + 24.5f, 23, r.name, on ? kInk : kSoft);
        c.text((kValue + kRight) / 2, y + 24.5f, 23, fitted(c, 23, r.value, kRight - kValue - 90), ink, 1);
        if (r.less) c.text(kValue + 22, y + 25.5f, 27, "\u2039", ink, 1);
        if (r.more) c.text(kRight - 22, y + 25.5f, 27, "\u203A", ink, 1);
        hits.push_back({kLeft, y, kValue - kLeft, kRow, Hit::Row, int(i)});
        hits.push_back({kValue, y, (kRight - kValue) / 2, kRow, Hit::Less, int(i)});
        hits.push_back({(kValue + kRight) / 2, y, (kRight - kValue) / 2, kRow, Hit::More, int(i)});
        y += kRow;
    }
    if (size_t(v.option) < v.rows.size()) c.text(kLeft + 20, y + 32, 20, fitted(c, 20, v.rows[size_t(v.option)].help, kRight - kLeft - 40), kSoft);
    footer(c, v, kLeft);
    if (v.note.empty()) hints(c, {{v.game ? "L" : "R", kGames[1 - v.game].title}, {"B", "Back"}, {"+", "Exit"}});
}

}  // namespace

bool Art::load(const std::string& folder) {
    bool ok = true;
    for (int i = 0; i < 2; i++) {
        ok &= scene[i].load(folder + "/scene_" + kGames[i].id + ".qoi");
        ok &= title[i].load(folder + "/title_" + kGames[i].id + ".qoi");
    }
    return ok;
}

void step(View& v, float seconds) {
    v.time += seconds;
    const float to = float(v.game), by = seconds / 0.28f;
    v.side = v.side < to ? std::min(to, v.side + by) : std::max(to, v.side - by);
}

void draw(Canvas& c, const Art& art, const View& v, std::vector<HitBox>& hits) {
    hits.clear();
    if (v.options) options(c, art, v, hits);
    else if (v.page) page(c, art, v, hits);
    else home(c, art, v, hits);
}

void draw_splash(Canvas& c, const Art& art, const SplashClock& clock) {
    const double t = clock.shown_t();
    const auto ease = [](double a, double b, double x) {
        const double u = std::clamp((x - a) / (b - a), 0.0, 1.0);
        return float(u * u * (3 - 2 * u));
    };
    const float gone = clock.fade_out();
    const float ph = ease(0, 0.95, t), st = ease(0.12, 0.95, t);
    if (gone <= 0) c.gradient(kGround[0], kInk);  // on the fade the picker is already underneath
    // The scenes slide in from their own sides and settle where the picker keeps them.
    // (scene() is opaque, so on the last fade only the card is left over the picker)
    if (gone <= 0) c.scene(art.scene[0], 500, 320 - 260 * (1 - ph), -200, 640, (0.25f + 0.75f * ph) * (1 - gone));
    if (gone <= 0) c.scene(art.scene[1], 500, 960 + 260 * (1 - st), 640, Canvas::W + 200, (0.25f + 0.75f * st) * (1 - gone));
    if (const float seam = ease(0.72, 1.18, t); seam > 0)
        c.slash(640, 5 * seam, {kSeam.r, kSeam.g, kSeam.b, uint8_t(255 * seam * (1 - gone))});
    if (const float card = ease(1.15, 1.55, t); card > 0) {
        const float y = 292 + 36 * (1 - card);
        const auto a = [&](int v) { return uint8_t(float(v) * card * (1 - gone)); };
        c.box(390, y, 500, 136, 22, {10, 16, 34, a(242)});
        c.frame(390, y, 500, 136, 22, 2, {kSeam.r, kSeam.g, kSeam.b, a(255)});
        c.text(640, y + 68, 44, "Phantom Tracks", {kWhite.r, kWhite.g, kWhite.b, a(255)}, 1);
        c.text(640, y + 104, 21, "Phantom Hourglass  \u00B7  Spirit Tracks", {kSoft.r, kSoft.g, kSoft.b, a(255)}, 1);
    }
}

Under hit_at(const std::vector<HitBox>& hits, float x, float y) {
    for (const HitBox& b : hits)
        if (x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h) return {b.hit, b.row};
    return {};
}

}  // namespace gateway
