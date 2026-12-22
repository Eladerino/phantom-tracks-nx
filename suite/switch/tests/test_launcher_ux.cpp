// Launcher UX on made-up data: one-shot mixing, the intro clock, the
// continue picture, and the new settings. No ROM and no game data.
#include <cstdio>
#include <cstring>
#include <fstream>
#include <vector>

#include "launcher_ux.hpp"
#include "options.hpp"
#include "title_music.hpp"

using namespace gateway;
namespace fs = std::filesystem;
static int failed = 0;
#define CHECK(x) ((x) ? void(0) : (failed++, void(std::printf("FAILED line %d: %s\n", __LINE__, #x))))

// The engine's PNG shape, written here: uncompressed RGB, no filters.
static void png(const fs::path& p, int w, int h, bool blank) {
    fs::create_directories(p.parent_path());
    std::vector<uint8_t> raw;
    for (int y = 0; y < h; y++) {
        raw.push_back(0);
        for (int x = 0; x < w; x++) {
            raw.push_back(blank ? 4 : uint8_t(x * 3 + y));
            raw.push_back(blank ? 4 : uint8_t(y * 5));
            raw.push_back(blank ? 4 : uint8_t(x + y * 2));
        }
    }
    std::vector<uint8_t> z = {0x78, 0x01};
    for (size_t at = 0;;) {
        const size_t n = std::min<size_t>(65535, raw.size() - at);
        const bool last = at + n >= raw.size();
        z.push_back(last ? 1 : 0), z.push_back(uint8_t(n)), z.push_back(uint8_t(n >> 8));
        z.push_back(uint8_t(~n)), z.push_back(uint8_t(~n >> 8));
        z.insert(z.end(), raw.begin() + long(at), raw.begin() + long(at + n));
        at += n;
        if (last) break;
    }
    z.insert(z.end(), {0, 0, 0, 0});
    std::vector<uint8_t> out = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    const auto be = [&](std::vector<uint8_t>& v, uint32_t x) {
        for (int i = 24; i >= 0; i -= 8) v.push_back(uint8_t(x >> i));
    };
    const auto chunk = [&](const char* t, const std::vector<uint8_t>& d) {
        be(out, uint32_t(d.size()));
        out.insert(out.end(), t, t + 4);
        out.insert(out.end(), d.begin(), d.end());
        be(out, 0);  // (the reader does not need the crc)
    };
    std::vector<uint8_t> ihdr;
    be(ihdr, uint32_t(w)), be(ihdr, uint32_t(h));
    ihdr.insert(ihdr.end(), {8, 2, 0, 0, 0});
    chunk("IHDR", ihdr), chunk("IDAT", z), chunk("IEND", {});
    std::ofstream(p, std::ios::binary).write(reinterpret_cast<const char*>(out.data()), long(out.size()));
}

int main() {
    // One-shots: silence with nothing, fixed gain, coalesce, instant mute, no pile-up.
    OneShots s;
    std::vector<int16_t> out(480 * 2, 0);
    CHECK(!s.trigger(0, 0.5f, 1000));  // no ROM made it: silence
    s.mix(out.data(), 480, 48000, 1);
    CHECK(out[0] == 0 && out[100] == 0);
    s.set(0, std::vector<int16_t>(3200 * 2, 10000));  // a tenth of a second
    CHECK(s.have(0) && s.trigger(0, 0.5f, 1000));
    CHECK(!s.trigger(0, 0.5f, 1040));  // held repeat coalesced
    s.mix(out.data(), 480, 48000, 1);
    CHECK(out[0] == 5000 && s.active());
    s.mute();
    CHECK(!s.active());
    std::fill(out.begin(), out.end(), 0);
    s.mix(out.data(), 480, 48000, 1);
    CHECK(out[0] == 0);  // the tail was cut
    CHECK(s.trigger(0, 1.0f, 2000));
    std::fill(out.begin(), out.end(), 30000);
    s.mix(out.data(), 480, 48000, 1);
    CHECK(out[0] == 32767);  // clamped over loud music, never wrapped

    // A corrupt or missing ROM is an error string, not a crash, for both kinds.
    Song song;
    std::string error;
    CHECK(!render_archive_sequence("no-such-rom.nds", 0, 1, song, error) && !error.empty());
    const fs::path root = fs::temp_directory_path() / "gateway-ux-test";
    fs::remove_all(root);
    fs::create_directories(root);
    std::ofstream(root / "bad.nds", std::ios::binary) << std::string(4096, 'x');
    CHECK(!render_archive_sequence(root / "bad.nds", 0, 1, song, error) && !error.empty());

    // Intro: a held launch button is not a skip; after release any button is.
    SplashClock c;
    CHECK(!c.step(0.5, true) && c.skip_at < 0);
    CHECK(!c.step(0.1, false));
    CHECK(!c.step(0.01, true) && c.skip_at >= 0);
    CHECK(c.step(0.2, false) && c.fade_out() == 1.0f);
    SplashClock whole;
    whole.step(0.1, false);
    CHECK(!whole.step(2.0, false) && whole.step(0.5, false));
    SplashClock fade;
    fade.fade_only = true;
    fade.step(0.1, false);
    CHECK(fade.shown_t() == SplashClock::kDuration);  // final picture only

    // Continue picture: bottom half, blank and corrupt refused, stale refused.
    Picture pic;
    png(root / "states" / "resume.png", 256, 384, false);
    CHECK(load_continue_picture(root / "states" / "resume.png", true, pic) && pic.w == 256 && pic.h == 192);
    png(root / "blank.png", 256, 192, true);
    CHECK(!load_continue_picture(root / "blank.png", false, pic));
    std::ofstream(root / "junk.png", std::ios::binary) << "not a png at all, and long enough to look";
    CHECK(!load_continue_picture(root / "junk.png", false, pic));
    CHECK(!continue_picture(root / "states", pic));  // no resume state: no promise
    std::ofstream(root / "states" / "resume.state", std::ios::binary) << "state";
    CHECK(continue_picture(root / "states", pic));
    png(root / "states" / "resume_bottom.png", 512, 384, false);
    CHECK(continue_picture(root / "states", pic) && pic.w == 512);  // current-scale file wins

    // Settings: defaults are the quiet ones, and every new key round-trips.
    const Places at{root / "card" / "", root / "romfs"};
    {
        Options o(at);
        CHECK(o.sounds == 0 && !o.continue_picture[0] && !o.continue_picture[1] && !o.splash_seen && !o.splash_fade);
        CHECK(int(o.rows(0).size()) == Options::kRows);
        CHECK(o.change(0, 10, 1) && o.sounds == 1);
        CHECK(o.change(0, 11, 1) && o.continue_picture[0] && !o.continue_picture[1]);  // PH only
        CHECK(o.rows(0)[11].value == "Picture" && o.rows(1)[11].value == "Logo");
        CHECK(o.change(0, 12, 1) && o.splash_fade);
        o.splash_seen = true;
        CHECK(o.save());
        CHECK(o.change(0, 13, 1) && o.replay_requested);
    }
    {
        Options o(at);
        CHECK(o.sounds == 1 && o.continue_picture[0] && !o.continue_picture[1] && o.splash_seen && o.splash_fade && !o.replay_requested);
        CHECK(o.change(1, 11, 1) && o.continue_picture[0] && o.continue_picture[1]);
    }
    {  // the first test build's shared key starts both games, then they part
        const Places old{root / "old-card" / "", root / "romfs"};
        fs::create_directories(old.home());
        std::ofstream(old.home() / "options.txt") << "continue_picture=1\n";
        Options o(old);
        CHECK(o.continue_picture[0] && o.continue_picture[1]);
        CHECK(o.change(1, 11, 1) && o.continue_picture[0] && !o.continue_picture[1]);
        Options again(old);
        CHECK(again.continue_picture[0] && !again.continue_picture[1]);  // per-game keys win over the shared one
    }
    {  // cover blends between source pixels instead of showing nearest blocks
        Canvas canvas;
        Picture two;
        two.w = 2, two.h = 2, two.px = {0xff000000u, 0xffffffffu, 0xff000000u, 0xffffffffu};
        canvas.cover(two, 0, float(Canvas::W), 1.0f);
        bool middle = false;
        for (int x = 0; x < Canvas::W; x++) {
            const int r = int(canvas.pixels()[size_t(Canvas::H / 2) * Canvas::W + x] & 255);
            middle = middle || (r > 20 && r < 235);
        }
        CHECK(middle);
    }
    // Continue is an argument, and only when asked.
    const Places sw;
    CHECK(arguments(sw, kGames[0], "", "").find("--continue") == std::string::npos);
    CHECK(arguments(sw, kGames[0], "", "", true).find("--continue") != std::string::npos);
    fs::remove_all(root);
    std::printf(failed ? "%d failed\n" : "ok\n", failed);
    return failed != 0;
}
