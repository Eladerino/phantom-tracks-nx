// The picker's options on a made-up card: what is saved, and a game's settings.ini with its other lines kept.
#include <cstdio>
#include <fstream>
#include <iterator>

#include "jukebox.hpp"
#include "options.hpp"

using namespace gateway;
namespace fs = std::filesystem;

static int failed = 0;
#define CHECK(x) ((x) ? void(0) : (failed++, void(std::printf("FAILED line %d: %s\n", __LINE__, #x))))

static void put(const fs::path& p, const std::string& s) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << s;
}
static std::string get(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

int main() {
    const fs::path root = fs::temp_directory_path() / "gateway-options-test";
    fs::remove_all(root);
    const Places at{root / "card" / "", root / "romfs"};  // (as "sdmc:/" ends)
    std::string error;
    Song song;
    song.samples.assign(64000, 100);
    CHECK(write_wav(at.home() / "music" / "b song.wav", song, "", error) && write_wav(at.card / "music" / "A.wav", song, "", error));
    CHECK(write_wav(music_file(at, kGames[0]), song, "", error));  // (the picker's own: not in the list)
    put(at.card / "music" / "broken.wav", "RIFF");
    put(at.card / "music" / "notes.txt", "x");
    CHECK((own_music(at) == std::vector<fs::path>{at.card / "music" / "A.wav", at.home() / "music" / "b song.wav"}));

    // Nothing saved: the title themes. Then through the list, round both ends of it.
    const int last = int(tracks(0).size()) - 1;
    {
        Options o(at);
        CHECK(o.playing && o.volume == 8 && o.start == 0 && o.music[0] == MusicChoice{} && o.music[1] == MusicChoice{});
        CHECK(int(o.rows(0).size()) == Options::kRows && o.rows(0)[0].value == "Title theme" && o.rows(0)[1].value == "80%");
        CHECK(o.change(0, 0, -1) && o.music[0].track == -1 && o.rows(0)[0].value == "Off");
        CHECK(o.change(0, 0, -1) && o.rows(0)[0].value == "b song");
        CHECK(o.change(0, 0, -1) && o.rows(0)[0].value == "A");
        CHECK(o.change(0, 0, -1) && o.music[0] == (MusicChoice{last, {}}));
        CHECK(o.change(0, 0, 1) && o.change(1, 0, 1) && o.change(0, 1, 1) && o.change(0, 1, 1) && o.change(0, 1, 1) && o.change(0, 2, 1));
        CHECK(!o.rows(0)[1].more && o.rows(0)[1].less);
    }
    {
        Options o(at);  // (the next time)
        CHECK(o.music[0].file == at.card / "music" / "A.wav" && o.music[1].track == 1 && o.volume == 10 && o.start == 1);
        CHECK(o.rows(1)[0].value == "Track 2 of " + std::to_string(tracks(1).size()) && o.rows(1)[2].value == "Phantom Hourglass");
        o.playing = false;
        CHECK(o.save() && !Options(at).playing);
        CHECK(o.change(1, 0, 1) && Options(at).playing);  // (choosing some turns it on)
    }
    fs::remove(at.card / "music" / "A.wav");
    CHECK(Options(at).music[0] == MusicChoice{});  // (gone)

    // A game's settings: what it starts with, the lines that are not the picker's kept.
    Options o(at);
    const fs::path ini = o.settings(0);
    CHECK(ini == at.game_dir(kGames[0]) / "data" / "settings.ini" && !fs::exists(ini));
    const auto shown = [&](int row) { return o.rows(0)[size_t(row)].value; };
    CHECK(shown(3) == "Touch" && shown(4) == "2x" && shown(5) == "Smooth" && shown(6) == "Both" && shown(7) == "The game's own" && shown(8) == "Top right");
    put(ini, "layout=both\r\nstick=1\nfps=0\nfps_corner=3\nframe_rate=4\nkeys=a=b\ndeko_scale=9");
    CHECK(shown(3) == "Both" && shown(4) == "2x" && shown(7) == "60" && shown(8) == "Off");
    CHECK(o.change(0, 3, 1) && shown(3) == "Touch" && read_setting(ini, "layout") == "bottom");  // (no Single on Switch)
    CHECK(get(ini) == "stick=1\nfps=0\nfps_corner=3\nframe_rate=4\nkeys=a=b\ndeko_scale=9\nlayout=bottom\n");
    put(ini, "layout=single\nstick=1\n");  // (a saved Single: kept, shown as Touch, replaced only by a change)
    CHECK(shown(3) == "Touch" && get(ini) == "layout=single\nstick=1\n");
    CHECK(o.change(0, 3, 1) && shown(3) == "Top" && read_setting(ini, "layout") == "top");
    put(ini, "stick=1\nfps=0\nfps_corner=3\nframe_rate=4\nkeys=a=b\ndeko_scale=9\nlayout=bottom\n");
    CHECK(o.change(0, 8, 1) && shown(8) == "Top left" && read_setting(ini, "fps") == "1");
    CHECK(o.change(0, 8, -1) && shown(8) == "Off" && read_setting(ini, "fps_corner") == "0");
    CHECK(o.change(0, 7, 1) && read_setting(ini, "frame_rate") == "0" && o.change(0, 4, 1) && read_setting(ini, "deko_scale") == "3");
    // Flip Grip: on, it shows both screens; the other end, or off, leaves Screen as the player has it.
    CHECK(shown(9) == "Off" && o.change(0, 9, 1) && shown(9) == "Left end up" && shown(3) == "Both");
    CHECK(o.change(0, 3, 1) && shown(3) == "Touch" && o.change(0, 9, 1) && shown(9) == "Right end up" && shown(3) == "Touch");
    CHECK(o.change(0, 9, 1) && shown(9) == "Off" && shown(3) == "Touch" && read_setting(ini, "flip_grip") == "0");
    CHECK(read_setting(ini, "keys") == "a=b" && read_setting(ini, "stick") == "1" && !fs::exists(ini.string() + ".part"));
    CHECK(o.change(1, 5, 1) && get(o.settings(1)) == "tex_filter=2\n" && get(ini).find("tex_filter") == std::string::npos);
    put(root / "blocked", "x");
    CHECK(!write_settings(root / "blocked" / "settings.ini", {{"a", "b"}}));
    fs::remove_all(root);
    std::printf(failed ? "%d failed\n" : "ok\n", failed);
    return failed != 0;
}
