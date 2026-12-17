// The picker's music on a made-up ROM: a sound archive written here, with a tune of its own.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>

#include "jukebox.hpp"

using namespace gateway;
namespace fs = std::filesystem;

static int failed = 0;
#define CHECK(x) ((x) ? void(0) : (failed++, void(std::printf("FAILED line %d: %s\n", __LINE__, #x))))

using Bytes = std::vector<uint8_t>;
static void u(Bytes& b, uint32_t v, int n) {
    for (int i = 0; i < n; i++) b.push_back(uint8_t(v >> (8 * i)));
}
static void set(Bytes& b, size_t at, uint32_t v) {
    for (size_t i = 0; i < 4; i++) b[at + i] = uint8_t(v >> (8 * i));
}
static void add(Bytes& b, std::initializer_list<int> v) {
    for (const int x : v) b.push_back(uint8_t(x));
}
static Bytes file(const char* magic, size_t header) {
    Bytes b(magic, magic + 4);
    b.resize(header);
    return b;
}

// Two tracks: a sampled sine (its loop is one wave) and a square wave. `ticks` a bar; an intro bar, then `bars` that loop.
static Bytes sequence(int bars, bool loops) {
    Bytes b = file("SSEQ", 0x1C);
    set(b, 0x18, 0x1C);
    const auto at = [&] { return uint32_t(b.size() - 0x1C); };
    add(b, {0xFE, 3, 0});
    add(b, {0x93, 1});
    const size_t second = b.size();
    add(b, {0, 0, 0});
    const auto track = [&](int program, int key) {
        add(b, {0x81, program, 0xC0, 64, 0xC1, 127});
        if (!program) add(b, {0xE1, 240, 0});  // 240 a minute: 192 ticks a second
        add(b, {key, 100, 0x83, 0x00});        // the intro's note: 384 ticks, two seconds
        const uint32_t start = at();
        for (int i = 0; i < bars; i++) add(b, {key + 12, 127, 0x81, 0x40, 0x80, 0x81, 0x40});  // a second on, then a second's rest
        if (loops) add(b, {0x94}), u(b, start, 3);
        else add(b, {0xFF});
    };
    track(0, 69);
    const uint32_t to = at();
    b[second] = uint8_t(to), b[second + 1] = uint8_t(to >> 8);
    track(1, 45);
    return b;
}

static Bytes bank() {
    Bytes b = file("SBNK", 0x3C);
    set(b, 0x38, 2);
    u(b, 1 | (0x44 << 8), 4), u(b, 2 | (0x4E << 8), 4);
    u(b, 0, 2), u(b, 0, 2), add(b, {69, 127, 127, 127, 127, 64});   // the sample, recorded at A4
    u(b, 3, 2), u(b, 0, 2), add(b, {60, 127, 127, 60, 120, 127});   // a square wave, to the right
    return b;
}

static Bytes waves() {
    Bytes b = file("SWAR", 0x3C);
    set(b, 0x38, 1);
    u(b, 0x40, 4);
    add(b, {1, 1}), u(b, 28160, 2), u(b, 0, 2), u(b, 0, 2), u(b, 32, 4);  // 16 bit, 64 samples a wave: 440 Hz
    for (int i = 0; i < 64; i++) u(b, uint32_t(int(std::lround(12000 * std::sin(i * 6.283185307 / 64)))) & 0xFFFF, 2);
    return b;
}

// `title`: the sequence's number; everything below it is empty.
static Bytes rom(const char* code, uint32_t title, const Bytes& seq) {
    const Bytes parts[3] = {seq, bank(), waves()};
    Bytes sdat = file("SDAT", 0x40);
    const size_t info = sdat.size();
    sdat.resize(info + 0x40);
    const auto here = [&] { return uint32_t(sdat.size() - info); };
    const auto table = [&](int kind, uint32_t index, std::initializer_list<int> record) {
        set(sdat, info + 8 + size_t(kind) * 4, here());
        u(sdat, index + 1, 4);
        for (uint32_t i = 0; i < index; i++) u(sdat, 0, 4);
        u(sdat, here() + 4, 4);
        add(sdat, record);
    };
    table(0, title, {0, 0, 0, 0, 0, 0, 127, 64, 64, 0, 0, 0});
    table(2, 0, {1, 0, 0, 0, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF});
    table(3, 0, {2, 0, 0, 0});
    set(sdat, 0x18, uint32_t(info)), set(sdat, 0x1C, here());
    const size_t fat = sdat.size();
    sdat.resize(fat + 12 + 3 * 16);
    set(sdat, 0x20, uint32_t(fat)), set(sdat, 0x24, 12 + 3 * 16);
    for (size_t i = 0; i < 3; i++) {
        set(sdat, fat + 12 + i * 16, uint32_t(sdat.size())), set(sdat, fat + 16 + i * 16, uint32_t(parts[i].size()));
        sdat.insert(sdat.end(), parts[i].begin(), parts[i].end());
    }
    Bytes b(0x200);
    std::copy_n(code, 4, b.begin() + 12);
    set(b, 0x48, 0x200), set(b, 0x4C, 16);
    u(b, 0, 4), u(b, 4, 4), u(b, 0x210, 4), u(b, uint32_t(0x210 + sdat.size()), 4);
    b.insert(b.end(), sdat.begin(), sdat.end());
    return b;
}

static void save(const fs::path& p, const Bytes& b) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary).write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
}

// How much of `hz` is in half a second of one side, from `seconds` on.
static double tone(const Song& s, double seconds, double hz, size_t side) {
    double re = 0, im = 0;
    const size_t from = size_t(seconds * kMusicRate), n = kMusicRate / 2;
    if (from + n > s.frames()) return 0;
    for (size_t i = 0; i < n; i++) {
        const double v = s.samples[(from + i) * 2 + side], a = 6.283185307 * hz * double(i) / kMusicRate;
        re += v * std::cos(a), im += v * std::sin(a);
    }
    return 2 * std::hypot(re, im) / double(n);
}

int main() {
    const fs::path root = fs::temp_directory_path() / "gateway-music-test";
    fs::remove_all(root);
    const fs::path file = root / "made-up.nds";
    std::string error;

    // The intro (2 s), then six bars of 2 s that loop.
    save(file, rom("AZEE", 1, sequence(6, true)));
    Song s;
    std::vector<NoteEvent> notes;
    CHECK(render_sequence(file, 1, s, error, {}, &notes));
    CHECK(std::abs(double(s.frames()) / kMusicRate - 26) < 0.1 && std::abs(double(s.loop_start) / kMusicRate - 14) < 0.1);
    CHECK(notes.size() == 2 * 13 && notes[0].key == 69 && notes[1].key == 45 && notes[2].key == 81);
    CHECK(tone(s, 0.5, 440, 0) > 500 && tone(s, 0.5, 880, 0) < 50);    // the intro's A
    CHECK(tone(s, 2.25, 880, 0) > 500 && tone(s, 2.25, 440, 0) < 50);  // an octave up
    CHECK(tone(s, 0.5, 110, 1) > 500 && tone(s, 0.5, 110, 0) < 50);    // the square wave, on the right only
    CHECK(tone(s, 3.4, 880, 0) < 5);                                   // the rest
    CHECK(std::abs(tone(s, 14.25, 880, 0) - tone(s, 2.25, 880, 0)) < 5);  // (the loop's start)

    // One that ends; one that is not there; a ROM cut short; stopped.
    save(root / "ends.nds", rom("AZEE", 1, sequence(2, false)));
    CHECK(render_sequence(root / "ends.nds", 1, s, error) && s.loop_start == 0 && s.frames() > size_t(kMusicRate) * 5);
    CHECK(!render_sequence(file, 0, s, error) && !render_sequence(file, 7, s, error) && !error.empty());
    Bytes cut = rom("AZEE", 1, sequence(6, true));
    for (size_t n = 0; n < cut.size(); n += 37) {  // (no length of it crashes the player)
        save(root / "cut.nds", Bytes(cut.begin(), cut.begin() + std::ptrdiff_t(n)));
        CHECK(!render_sequence(root / "cut.nds", 1, s, error));
    }
    CHECK(!render_sequence(file, 1, s, error, [](float) { return false; }) && error == "stopped");

    // A short tail of a loop after a long song: faded out, and from the start again.
    Song tail;
    tail.samples.assign(size_t(kMusicRate) * 2 * 60, 1000), tail.loop_start = size_t(kMusicRate) * 50;
    finish_song(tail);
    CHECK(tail.loop_start == 0 && tail.frames() == size_t(kMusicRate) * 61 && tail.samples.back() == 0);
    CHECK(tail.samples[0] > 2000 && std::abs(tail.samples[size_t(kMusicRate) * 2 * 60 - 2]) < 10);

    // The file on the card: made once per ROM, whole or not at all.
    const Places at{root / "card", root / "romfs"};
    const Game& ph = kGames[0];
    CHECK(make_music(at, ph, 1, file, {}, error));
    WavInfo info;
    CHECK(read_wav(music_file(at, ph), info) && info.loop_start > 0 && info.frames > info.loop_start && !info.tag.empty());
    CHECK(!fs::exists(music_file(at, ph).string() + ".part"));
    int asked = 0;
    const Progress count = [&](float) { return asked++, true; };
    CHECK(make_music(at, ph, 1, file, count, error) && asked == 0);  // (there already)
    Bytes other = rom("AZEP", 1, sequence(6, true));
    save(root / "other.nds", other);
    const std::string tag = info.tag;
    CHECK(make_music(at, ph, 1, root / "other.nds", count, error) && asked > 0 && read_wav(music_file(at, ph), info) && info.tag != tag);
    CHECK(!make_music(at, ph, 9, root / "other.nds", {}, error));  // (another track: not the file that is there)
    fs::resize_file(music_file(at, ph), fs::file_size(music_file(at, ph)) - 100);
    CHECK(!read_wav(music_file(at, ph), info));

    // Playing it: fades in, goes round its loop, fades out, then the next.
    Song ramp;
    for (int i = 0; i < kMusicRate * 2; i++) ramp.samples.push_back(int16_t(i / 4)), ramp.samples.push_back(int16_t(-i / 4));
    ramp.loop_start = size_t(kMusicRate);
    const fs::path a = root / "a.wav", b = root / "b.wav";
    CHECK(write_wav(a, ramp, "a", error));
    for (int16_t& v : ramp.samples) v = 500;
    CHECK(write_wav(b, ramp, "b", error));
    Jukebox box;
    std::vector<int16_t> out(size_t(kOutputRate) * 2);  // a second
    box.fill(out.data(), kOutputRate);
    CHECK(box.silent() && out[1000] == 0);
    box.choose(a);
    box.fill(out.data(), kOutputRate);
    CHECK(!box.silent() && out[0] == 0 && std::abs(out[size_t(kOutputRate) * 2 - 2] - 8000) < 3 && std::abs(out[size_t(kOutputRate) * 2 - 1] + 8000) < 3);
    box.fill(out.data(), kOutputRate);  // the second half, then back to the loop's start
    CHECK(std::abs(out[size_t(kOutputRate) * 2 - 8] - 16000) < 3);
    box.fill(out.data(), kOutputRate);
    CHECK(std::abs(out[4] - 8000) < 12 && std::abs(out[kOutputRate] - 12000) < 12);
    box.choose(b);
    box.fill(out.data(), kOutputRate);
    CHECK(out[8] > 7500 && out[size_t(kOutputRate) * 2 - 2] == 500);
    int jump = 0;
    for (size_t i = 8; i < out.size(); i += 2) jump = std::max(jump, std::abs(out[i] - out[i - 2]));
    CHECK(jump < 50);  // (no click)
    CHECK(box.uses(b) && !box.uses(a));
    box.volume(0.5f);
    box.fill(out.data(), kOutputRate);
    CHECK(out[size_t(kOutputRate) * 2 - 2] == 250);
    box.volume(1);
    // The player's own: one channel, another rate, notes before the samples, no loop in it.
    {
        Bytes w = ::file("RIFF", 8);
        w.insert(w.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '});
        u(w, 16, 4), u(w, 1, 2), u(w, 1, 2), u(w, 8000, 4), u(w, 16000, 4), u(w, 2, 2), u(w, 16, 2);
        w.insert(w.end(), {'L', 'I', 'S', 'T'}), u(w, 5001, 4), w.resize(w.size() + 5002);
        w.insert(w.end(), {'d', 'a', 't', 'a'}), u(w, 16000, 4);
        for (int i = 0; i < 8000; i++) u(w, uint32_t(i), 2);
        save(root / "own.wav", w);
        CHECK(read_wav(root / "own.wav", info) && info.rate == 8000 && info.channels == 1 && info.frames == 8000 && info.loop_start == 0);
        box.choose(root / "own.wav");
        box.fill(out.data(), kOutputRate);  // (the one before fades out for a quarter of a second)
        CHECK(std::abs(out[size_t(kOutputRate) * 2 - 2] - 6000) < 5 && std::abs(out[size_t(kOutputRate) * 2 - 1] - 6000) < 5);
        w[8 + 4 + 8 + 14] = 24;  // (24 bit: not played)
        save(root / "own24.wav", w);
        CHECK(!read_wav(root / "own24.wav", info));
    }
    box.choose(root / "none.wav");
    box.fill(out.data(), kOutputRate);
    CHECK(out[size_t(kOutputRate) * 2 - 2] == 0);
    box.choose({});
    box.fill(out.data(), kOutputRate);
    CHECK(box.silent());
    fs::remove_all(root);
    std::printf(failed ? "%d failed\n" : "ok\n", failed);
    return failed != 0;
}
