// Draws the gateway's screens to .ppm files, to look at them on a PC. preview <font> <scenes' folder> <out folder>
#include <cstdio>
#include <string>

#include "screens.hpp"

using namespace gateway;

int main(int argc, char** argv) {
    if (argc < 4) return std::fprintf(stderr, "preview <font> <scenes' folder> <out folder>\n"), 2;
    Canvas c;
    if (!c.load_font(argv[1])) return std::fprintf(stderr, "no font\n"), 1;
    Art art;
    if (!art.load(argv[2])) return std::fprintf(stderr, "no scenes\n"), 1;
    std::vector<HitBox> hits;
    const auto save = [&](const View& v, const char* name) {
        draw(c, art, v, hits);
        std::FILE* f = std::fopen((std::string(argv[3]) + "/" + name + ".ppm").c_str(), "wb");
        if (!f) return;
        std::fprintf(f, "P6 %d %d 255\n", Canvas::W, Canvas::H);
        for (int i = 0; i < Canvas::W * Canvas::H; i++) std::fwrite(&c.pixels()[i], 1, 3, f);
        std::fclose(f);
    };
    View v;
    v.status[0] = {true, "v0.4.0 (abc1234)", Program::Ready, "azee.nds", true};
    v.status[1] = {true, "v0.4.0 (abc1234)", Program::Missing, "", false};
    v.music = View::Music::On;
    save(v, "home");
    v.game = 1;
    step(v, 0.14f);
    save(v, "home-moving");
    step(v, 1);
    save(v, "home-st");
    v.status[1].rom = "bkie.nds";
    save(v, "home-st-ready");
    v.status[1].rom.clear(), v.page = true;
    v.note = "No ROM: put your own dump on the card first", v.note_bad = true;
    save(v, "page-no-rom");
    v.game = 0, v.row = 1, v.note = "Installing Phantom Hourglass", v.note_bad = false, v.progress = 0.4f;
    save(v, "page-install");
    step(v, 1);
    v.page = false, v.progress = -1, v.note_bad = true;
    v.note = "Opened from the Album: the games need a game's memory (hold R on a game, or a forwarder)";
    save(v, "home-note");
    v.note.clear(), v.options = true;
    const Places nowhere{"/nowhere", "/nowhere"};
    Options options(nowhere);
    v.rows = options.rows(0);
    save(v, "options");
    options.music[1].file = "/nowhere/music/A song with quite a long name of its own (live).wav";
    v.game = 1, v.option = 4, v.rows = options.rows(1);
    step(v, 1);
    save(v, "options-st");
    for (const auto& [t, name] : {std::pair{0.7, "splash-mid"}, {1.8, "splash-end"}}) {
        SplashClock clock;
        clock.t = t;
        draw_splash(c, art, clock);
        std::FILE* f = std::fopen((std::string(argv[3]) + "/" + name + ".ppm").c_str(), "wb");
        if (!f) continue;
        std::fprintf(f, "P6 %d %d 255\n", Canvas::W, Canvas::H);
        for (int i = 0; i < Canvas::W * Canvas::H; i++) std::fwrite(&c.pixels()[i], 1, 3, f);
        std::fclose(f);
    }
    return 0;
}
