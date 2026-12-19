// The Switch gateway: one NRO holding Phantom Hourglass and Spirit Tracks. It shows the two games; the chosen one's
// program is unpacked to the card once (and again after an update) and started through hbloader, and comes back here
// when the player quits it (--gateway, each game's main.cpp).
//
// Each game stays a program of its own, in a process state of its own: both define the same engine symbols and fill the
// same globals (the recompiled code's function table, melonDS's state, the presenter), so one program for both would
// hold two copies of everything and would have to reset the first game fully before the second could start.
#include <switch.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

#include "canvas.hpp"
#include "gateway.hpp"
#include "jukebox.hpp"
#include "launcher_ux.hpp"
#include "title_music.hpp"
#include "options.hpp"
#include "screens.hpp"

using namespace gateway;

namespace {

Canvas canvas;
Art art;
Framebuffer screen;

void present() {
    u32 stride = 0;
    u8* out = static_cast<u8*>(framebufferBegin(&screen, &stride));
    for (int y = 0; y < Canvas::H; y++)
        std::memcpy(out + size_t(y) * stride, canvas.pixels() + size_t(y) * Canvas::W, size_t(Canvas::W) * 4);
    framebufferEnd(&screen);
}
void show(const View& v, std::vector<HitBox>& hits) {
    draw(canvas, art, v, hits);
    present();
}

// Where this NRO is, for the games' way back: argv[0], when the loader gave a path on the card.
std::string own_path(int argc, char** argv) {
    if (argc < 1 || !argv || !argv[0]) return {};
    std::string p = argv[0];
    if (!p.empty() && p[0] == '/') p = "sdmc:" + p;
    if (p.rfind("sdmc:/", 0) != 0) return {};
    std::FILE* f = std::fopen(p.c_str(), "rb");
    if (!f) return {};
    std::fclose(f);
    return p;
}

int last_game(const Places& at) {
    int g = 0;
    if (std::FILE* f = std::fopen((at.home() / "last.txt").c_str(), "r")) {
        if (std::fscanf(f, "%d", &g) != 1 || g < 0 || g > 1) g = 0;
        std::fclose(f);
    }
    return g;
}

void remember_game(const Places& at, int game) {
    if (std::FILE* f = std::fopen((at.home() / "last.txt").c_str(), "w")) {
        std::fprintf(f, "%d\n", game);
        std::fclose(f);
    }
}

// The chosen game's music (options.hpp). A track of its ROM is made into a file first (jukebox.hpp): one thread makes
// them, another feeds the console's sound output. Everything is stopped before a game starts.
class Music {
public:
    Music(const Places& at, const Options& options) : at_(at), options_(options) {}
    ~Music() { stop(); }
    Music(const Music&) = delete;
    Music& operator=(const Music&) = delete;

    void start(const Status (&status)[2], int game) {
        for (int i = 0; i < 2; i++) rom_[i] = status[i].rom;
        follow(game);
        maker_ = std::thread([this] { make(); });
        sounds_ = std::thread([this] { load_sounds(); });
        output_ = std::thread([this] { feed(); });
    }
    // Each frame: the chosen game's music, once it is there.
    View::Music follow(int game) {
        focus_ = game;
        box_.volume(float(options_.volume * options_.volume) / 100);  // (evenly louder to the ear)
        for (int g = 0; g < 2; g++) {
            const MusicChoice& m = options_.music[g];
            want_[g] = options_.playing && m.file.empty() && m.track >= 0 && !rom_[g].empty() ? tracks(g)[size_t(m.track)] : -1;
        }
        const MusicChoice& m = options_.music[game];
        const int track = want_[game];
        const bool own = !m.file.empty();
        std::filesystem::path file;
        if (options_.playing && own) file = m.file;
        else if (track >= 0 && made_[game] == track) file = music_file(at_, kGames[game]);
        if (file != chosen_) box_.choose(chosen_ = file);
        if (!options_.sounds) box_.shots().mute();  // off cuts a playing tail
        if (own ? false : m.track < 0 || rom_[game].empty() || (track >= 0 && failed_[game] == track)) return View::Music::None;
        return !options_.playing ? View::Music::Off : file.empty() ? View::Music::Making : View::Music::On;
    }
    // Short sounds, in memory only, from the player's own ROM. No ROM or a
    // sound that cannot be made is silence. Fixed gains well under the music;
    // the volume row and the console's own volume stay in charge.
    void puzzle(int game) {
        if (options_.sounds) box_.shots().trigger(game * 2, 0.55f, now_ms());
    }
    void navigation() {
        if (options_.sounds == 2) box_.shots().trigger(1, 0.30f, now_ms());  // the PH candidate, to try only
    }
    void stop() {
        quit_ = true;
        if (maker_.joinable()) maker_.join();
        if (sounds_.joinable()) sounds_.join();
        box_.choose({});
        if (output_.joinable()) output_.join();
    }

private:
    static uint64_t now_ms() { return armTicksToNs(armGetSystemTick()) / 1000000; }
    void load_sounds() {
        svcSetThreadPriority(CUR_THREAD_HANDLE, 0x2D);
        // Effects render far quieter than the normalised music. A bounded
        // peak gain, not the music normalisation: a chime stays a chime.
        const auto level = [](Song& song) {
            int peak = 1;
            for (const int16_t s : song.samples) peak = std::max(peak, std::abs(int(s)));
            const double gain = std::min(8.0, 14000.0 / peak);
            for (int16_t& s : song.samples) s = int16_t(s * gain);
        };
        for (int g = 0; g < 2 && !quit_; g++) {
            if (rom_[g].empty()) continue;
            Song song;
            std::string error;
            if (render_archive_sequence(rom_[g], kPuzzleSound.archive, kPuzzleSound.entry, song, error))
                level(song), box_.shots().set(g * 2, std::move(song.samples));
            else
                std::fprintf(stderr, "[sounds] %s puzzle: %s\n", kGames[g].id, error.c_str());
            if (g == 0 && !quit_ && render_archive_sequence(rom_[g], kNavCandidate.archive, kNavCandidate.entry, song, error))
                level(song), box_.shots().set(1, std::move(song.samples));
        }
    }
    // The wanted tracks, the chosen game's first. Going through a list of them leaves the ones passed by unfinished.
    void make() {
        svcSetThreadPriority(CUR_THREAD_HANDLE, 0x2D);  // (behind the picture)
        while (!quit_) {
            int g = focus_;
            const auto due = [&] { return want_[g] >= 0 && want_[g] != made_[g] && want_[g] != failed_[g]; };
            if (!due()) g = 1 - g;
            if (!due()) {
                svcSleepThread(30000000);
                continue;
            }
            const int track = want_[g];
            const std::filesystem::path file = music_file(at_, kGames[g]);
            made_[g] = -1;
            const auto still = [&](float) { return !quit_ && want_[g] == track && (g == focus_ || want_[focus_] < 0 || made_[focus_] == want_[focus_] || failed_[focus_] == want_[focus_]); };
            for (int i = 0; i < 10 && still(0); i++) svcSleepThread(30000000);  // (passed by, or staying?)
            while (still(0) && box_.uses(file)) svcSleepThread(10000000);       // (the one before fades out)
            if (!still(0)) continue;
            std::string error;
            if (make_music(at_, kGames[g], track, rom_[g], still, error)) made_[g] = track;
            else if (still(0)) failed_[g] = track, std::fprintf(stderr, "[music] %s %d: %s\n", kGames[g].id, track, error.c_str());
        }
    }

    void feed() {
        constexpr size_t kFrames = 2048, kBuffers = 4, kBytes = (kFrames * 4 + 0xFFF) & ~size_t(0xFFF);
        alignas(0x1000) static u8 memory[kBuffers][kBytes];
        static AudioOutBuffer buffers[kBuffers];
        svcSetThreadPriority(CUR_THREAD_HANDLE, 0x2B);  // (little work, but on time)
        if (R_FAILED(audoutInitialize())) return;
        if (R_SUCCEEDED(audoutStartAudioOut())) {
            const auto send = [&](AudioOutBuffer& b) {
                box_.fill(static_cast<int16_t*>(b.buffer), kFrames);
                return R_SUCCEEDED(audoutAppendAudioOutBuffer(&b));
            };
            bool ok = true;
            for (size_t i = 0; i < kBuffers; i++) {
                buffers[i] = {};
                buffers[i].buffer = memory[i], buffers[i].buffer_size = kBytes, buffers[i].data_size = kFrames * 4;
                ok = ok && send(buffers[i]);
            }
            // (after the last fade, what is still queued plays out: the buffers are silent by then)
            for (size_t after = 0; ok && after < kBuffers;) {
                AudioOutBuffer* done = nullptr;
                u32 n = 0;
                if (R_FAILED(audoutWaitPlayFinish(&done, &n, 200000000ull)) || !done) {
                    if (quit_) break;
                    continue;
                }
                ok = send(*done);
                after = quit_ && box_.silent() ? after + 1 : 0;
            }
            audoutStopAudioOut();
        }
        audoutExit();
    }

    const Places& at_;
    const Options& options_;
    Jukebox box_;
    std::filesystem::path rom_[2], chosen_;
    std::atomic<int> focus_{0}, want_[2] = {-1, -1}, made_[2] = {-1, -1}, failed_[2] = {-1, -1};  // (track numbers)
    std::atomic<bool> quit_{false};
    std::thread maker_, sounds_, output_;
};

}  // namespace

int main(int argc, char** argv) {
    const Places at;
    const std::string self = own_path(argc, argv);
    const bool packed = R_SUCCEEDED(romfsInit());
    framebufferCreate(&screen, nwindowGetDefault(), Canvas::W, Canvas::H, PIXEL_FORMAT_RGBA_8888, 2);
    framebufferMakeLinear(&screen);
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);
    hidInitializeTouchScreen();
    canvas.load_font("romfs:/Inter-Bold.ttf");
    art.load("romfs:");

    View v;
    std::vector<HitBox> hits;
    Options options(at);
    v.game = options.start ? options.start - 1 : last_game(at), v.side = float(v.game);
    const auto look_again = [&] {
        for (int i = 0; i < 2; i++) v.status[i] = look(at, kGames[i]);
    };
    const auto say = [&](const std::string& s, bool bad) { v.note = s, v.note_bad = bad; };
    look_again();
    const AppletType type = appletGetAppletType();
    const bool whole_memory = type == AppletType_Application || type == AppletType_SystemApplication;
    if (!packed) say("This NRO's files cannot be read: copy it to the card again", true);
    else if (!whole_memory) say("Opened from the Album: the games need a game's memory (hold R on a game, or a forwarder)", true);

    Music music(at, options);
    music.start(v.status, v.game);  // at t=0: the intro never delays or restarts it
    Picture pictures[2];
    bool have_picture[2] = {};
    for (int i = 0; i < 2; i++)
        have_picture[i] = continue_picture(at.game_dir(kGames[i]) / "data" / "states", pictures[i]);
    const auto run_splash = [&] {
        SplashClock clock;
        clock.fade_only = options.splash_fade;
        u64 before = armGetSystemTick();
        for (bool done = false; !done && appletMainLoop();) {
            padUpdate(&pad);
            HidTouchScreenState ts{};
            const bool held = padGetButtons(&pad) != 0 || (hidGetTouchScreenStates(&ts, 1) && ts.count > 0);
            const u64 now = armGetSystemTick();
            done = clock.step(double(armTicksToNs(now - before)) / 1e9, held);
            before = now;
            if (clock.fade_out() > 0) draw(canvas, art, v, hits);  // the picker underneath: no black frame
            draw_splash(canvas, art, clock);
            present();
        }
    };
    if (!options.splash_seen) {
        run_splash();
        options.splash_seen = true;  // shown or skipped, shown is shown
        options.save();
    }

    const auto unpack = [&]() -> bool {
        const Game& g = kGames[v.game];
        if (!v.status[v.game].packed) return say("This build does not hold " + std::string(g.title), true), false;
        say("Installing " + std::string(g.title), false);
        std::string error;
        u64 shown = 0;
        const bool ok = install(at, g, [&](float p) {
            if (const u64 now = armTicksToNs(armGetSystemTick()); now - shown > 100000000ull || p >= 1) {
                shown = now, v.progress = p;
                show(v, hits);
            }
            return appletMainLoop();
        }, error);
        v.progress = -1;
        look_again();
        if (!ok) say("Not installed: " + error, true);
        else say(std::string(g.title) + " is installed", false);
        return ok;
    };
    const auto play = [&](bool continue_game = false) -> bool {  // true: the game is set to start when this program ends
        const Game& g = kGames[v.game];
        look_again();
        if (v.status[v.game].rom.empty()) {
            v.page = true;
            return say("No ROM: put your own dump on the card first", true), false;
        }
        if (v.status[v.game].rom_state == Rom::Refused || v.status[v.game].rom_state == Rom::Unknown) {
            v.page = true;  // the refusal is the picker's, with the one message: the game never starts
            return say(v.status[v.game].rom_note, true), false;
        }
        if (!envHasNextLoad()) return say("This launcher cannot start another program: open the NRO from hbmenu", true), false;
        if (continue_game && !v.status[v.game].resume) return say("Nothing to continue from", true), false;
        music.puzzle(v.game);  // accepted, once, as the transition begins; it never delays the load
        if (v.status[v.game].program != Program::Ready && !unpack()) return false;
        remember_game(at, v.game);
        const std::string args = arguments(at, g, v.status[v.game].rom, self, continue_game);
        const Result rc = envSetNextLoad(at.program(g).c_str(), args.c_str());
        if (R_FAILED(rc)) return say("The loader refused the game", true), false;
        say("Starting " + std::string(g.title), false);
        show(v, hits);
        return true;
    };

    bool dirty = true, touching = false;
    u64 before = armGetSystemTick();
    Under touched;
    PadRepeater repeat;
    padRepeaterInitialize(&repeat, 20, 6);
    const auto set_option = [&](int by) {
        if (!options.change(v.game, v.option, by)) say("Not saved: the card cannot be written", true);
    };
    for (bool done = false; !done && appletMainLoop();) {
        const auto focus_before = std::tuple(v.game, v.page, v.row, v.options, v.option);
        padUpdate(&pad);
        const u64 down = padGetButtonsDown(&pad);
        padRepeaterUpdate(&repeat, padGetButtons(&pad) & (HidNpadButton_AnyLeft | HidNpadButton_AnyRight | HidNpadButton_AnyUp | HidNpadButton_AnyDown));
        const u64 again = down | padRepeaterGetButtons(&repeat);  // (held: again and again)
        Hit act = Hit::None;  // a button pressed or tapped
        if (again) dirty = true, v.note.clear();
        if (down & HidNpadButton_Plus) break;
        if ((down & HidNpadButton_Y) && v.music != View::Music::None && !v.options) options.playing = !options.playing, options.save();
        if (v.options) {
            if (again & HidNpadButton_AnyUp) v.option = (v.option + Options::kRows - 1) % Options::kRows;
            if (again & HidNpadButton_AnyDown) v.option = (v.option + 1) % Options::kRows;
            if (again & HidNpadButton_AnyLeft) act = Hit::Less;
            if (again & (HidNpadButton_AnyRight | HidNpadButton_A)) act = Hit::More;
            if (down & (HidNpadButton_L | HidNpadButton_R | HidNpadButton_ZL | HidNpadButton_ZR)) act = Hit::Other;
            if (down & (HidNpadButton_B | HidNpadButton_Minus)) act = Hit::Back;
        } else if (down & HidNpadButton_Minus) {
            act = Hit::Options;
        } else if (!v.page) {
            if (down & HidNpadButton_AnyLeft) v.game = 0;
            if (down & HidNpadButton_AnyRight) v.game = 1;
            if (down & HidNpadButton_A) act = Hit::Play;
            if (down & HidNpadButton_X) v.page = true, v.row = 0;
        } else {
            if (down & HidNpadButton_AnyUp) v.row = (v.row + 3) % 4;
            if (down & HidNpadButton_AnyDown) v.row = (v.row + 1) % 4;
            if (down & HidNpadButton_A)
                act = v.row == 0 ? Hit::Play : v.row == 1 ? Hit::Continue : v.row == 2 ? Hit::Install : Hit::Back;
            if (down & HidNpadButton_B) act = Hit::Back;
        }
        // A tap: the finger goes down and up on the same thing. On a game it chooses it, on the chosen one it plays.
        HidTouchScreenState ts{};
        const bool finger = hidGetTouchScreenStates(&ts, 1) && ts.count > 0;
        if (finger) {
            const Under under = hit_at(hits, float(ts.touches[0].x), float(ts.touches[0].y));
            if (!touching) touched = under;
            else if (!(under == touched)) touched = {};
        } else if (touching && touched.hit != Hit::None) {
            dirty = true, v.note.clear();
            const int game = touched.hit == Hit::Game1 ? 1 : 0;
            if (touched.hit == Hit::Row || touched.hit == Hit::Less || touched.hit == Hit::More) v.option = touched.row;
            if (touched.hit != Hit::Game0 && touched.hit != Hit::Game1) act = touched.hit;
            else if (v.game == game) act = Hit::Play;
            else v.game = game;
        }
        touching = finger;

        if (act == Hit::Play) done = play();
        else if (act == Hit::Continue) done = play(true);
        else if (act == Hit::Install) unpack();
        else if (act == Hit::Options) options.look_for_music(), v.options = true, v.option = 0;
        else if (act == Hit::Other) v.game = 1 - v.game;
        else if (act == Hit::Less || act == Hit::More) set_option(act == Hit::More ? 1 : -1);
        else if (act == Hit::Back) (v.options ? v.options : v.page) = false;
        // A sound only when focus actually changed: never a blocked edge,
        // the same row again, a drag, or a value changing under the focus.
        if (!done && act != Hit::Play && act != Hit::Continue &&
            focus_before != std::tuple(v.game, v.page, v.row, v.options, v.option))
            music.navigation();
        if (options.replay_requested) options.replay_requested = false, run_splash(), dirty = true;
        for (int i = 0; i < 2; i++) v.picture[i] = options.continue_picture[i] && have_picture[i] ? &pictures[i] : nullptr;
        if (const View::Music now = music.follow(v.game); now != v.music) v.music = now, dirty = true;
        if (v.options && dirty) {
            v.rows = options.rows(v.game);
            if (v.music == View::Music::Making) v.rows[Options::kMusicRow].help = "Making it from your ROM. This takes a few seconds.";
            else if (v.music == View::Music::None && options.music[v.game].track >= 0)
                v.rows[Options::kMusicRow].help = v.status[v.game].rom.empty() ? "No ROM to take it from. Your own .wav files in /music play too."
                                                                               : "This one could not be made from your ROM.";
        }
        // The home screen moves all the time (its lights, the split); the other two only when something changed.
        const u64 now = armGetSystemTick();
        step(v, float(double(armTicksToNs(now - before)) / 1e9));
        before = now;
        if (done) break;
        if (dirty || (!v.page && !v.options)) show(v, hits), dirty = false;
        else svcSleepThread(16000000);
    }
    music.stop();
    framebufferClose(&screen);
    romfsExit();
    return 0;
}
