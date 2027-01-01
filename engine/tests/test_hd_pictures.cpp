// HD pictures (frontend/src/hd_pictures.hpp), on made-up pictures only: the two methods' sizes, colours and edges; the
// setting off, which has to be what the adventure menus drew before; what is kept, and when it is made again; the
// player's own pictures; what cannot be made; the work beside the game; the speech bubble at the larger size.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <future>
#include <iterator>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "action_prompt.hpp"
#include "hd_pictures.hpp"
#include "texfilter.h"

static int failures = 0;
#define CHECK(cond)                                                                       \
    do {                                                                                  \
        if (!(cond)) {                                                                    \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                                                   \
        }                                                                                 \
    } while (0)

using namespace ntr;
using namespace ntr::hd;
namespace fs = std::filesystem;

namespace {

uint32_t g_seed = 12345;
uint32_t rnd() { return g_seed = g_seed * 1664525u + 1013904223u, g_seed >> 8; }

RomPicture pic(int w, int h, const std::function<uint32_t(int, int)>& at) {
    RomPicture p;
    p.w = w, p.h = h;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) p.argb.push_back(at(x, y));
    return p;
}
// A disc of `in` on clear (black, as the ROM's are), a darker rim.
RomPicture disc(int n, uint32_t in, uint32_t rim) {
    return pic(n, n, [=](int x, int y) {
        const int dx = 2 * x - n + 1, dy = 2 * y - n + 1, d = dx * dx + dy * dy;
        return d > n * n ? 0u : d > (n - 4) * (n - 4) ? rim : in;
    });
}
// Noise in a few of the DS's colours, a third of it clear.
RomPicture noise(int w, int h) {
    uint32_t pal[5] = {0, 0, 0, 0, 0};
    for (int i = 1; i < 5; i++) {
        const uint32_t r = (rnd() & 31) * 255 / 31, g = (rnd() & 31) * 255 / 31, b = (rnd() & 31) * 255 / 31;
        pal[i] = 0xFF000000u | r << 16 | g << 8 | b;
    }
    return pic(w, h, [&](int, int) { return pal[rnd() % 6 % 5]; });
}
uint32_t at(const RomPicture& p, int x, int y) { return p.argb[size_t(y) * size_t(p.w) + size_t(x)]; }

const Method kBoth[] = {kXbr, kHqx};

// ---- the methods ----

void test_enlarge() {
    for (const Method m : kBoth)
        for (int k = 2; k <= 4; k++) {
            // One colour stays that colour, every pixel of it, whatever is beside its edge but nothing.
            const RomPicture flat = pic(7, 5, [](int, int) { return 0xFF9C2A07u; });
            for (const Edge e : {Edge::Repeat, Edge::Wrap}) {
                const RomPicture big = enlarge(flat, m, k, e);
                CHECK(big.w == 7 * k && big.h == 5 * k);
                CHECK(std::all_of(big.argb.begin(), big.argb.end(), [](uint32_t v) { return v == 0xFF9C2A07u; }));
            }
            // A cut-out: its outline is blended, its middle solid, what is far from it clear, and no pixel that shows
            // takes anything from the black under the clear ones.
            const RomPicture d = disc(16, 0xFFFFE0C0u, 0xFFFFE0C0u), big = enlarge(d, m, k, Edge::Clear);
            CHECK(big.w == 16 * k && big.h == 16 * k);
            if (big.empty()) continue;
            int soft = 0;
            bool clean = true;
            for (const uint32_t v : big.argb) {
                const uint32_t a = v >> 24;
                soft += a > 0 && a < 255;
                if (a) clean = clean && (v >> 16 & 0xFF) >= 250 && (v >> 8 & 0xFF) >= 218 && (v & 0xFF) >= 186;
            }
            CHECK(soft > 0 && clean);
            CHECK(at(big, 8 * k, 8 * k) == 0xFFFFE0C0u && at(big, 0, 0) >> 24 == 0);
            // (a clear pixel beside the outline has its colour too, for smooth sampling)
            bool beside = true;
            for (int y = 1; y + 1 < big.h; y++)
                for (int x = 1; x + 1 < big.w; x++)
                    if (!(at(big, x, y) >> 24) && at(big, x + 1, y) >> 24) beside = beside && (at(big, x, y) >> 16 & 0xFF) >= 250;
            CHECK(beside);
            // Other colours, the same shape: the same edges (a picture's look in another palette).
            const RomPicture other = enlarge(disc(16, 0xFF40C8FFu, 0xFF40C8FFu), m, k, Edge::Clear);
            bool same = other.argb.size() == big.argb.size();
            for (size_t i = 0; same && i < big.argb.size(); i++) same = other.argb[i] >> 24 == big.argb[i] >> 24;
            CHECK(same);
            // Nothing invented: no channel leaves the range of what went in.
            const RomPicture n = noise(13, 9), bn = enlarge(n, m, k, Edge::Repeat);
            uint32_t lo[3] = {255, 255, 255}, hi[3] = {};
            for (const uint32_t v : n.argb)
                if (v >> 24)
                    for (int b = 0; b < 3; b++) lo[b] = std::min(lo[b], v >> (8 * b) & 0xFF), hi[b] = std::max(hi[b], v >> (8 * b) & 0xFF);
            bool inside = true;
            for (const uint32_t v : bn.argb)
                if (v >> 24)
                    for (int b = 0; b < 3; b++) inside = inside && (v >> (8 * b) & 0xFF) + 2 >= lo[b] && (v >> (8 * b) & 0xFF) <= hi[b] + 2;
            CHECK(inside);
        }
    // A pattern laid side by side has no seam: its edge as if the next one were there.
    const RomPicture tile = noise(8, 8), two = pic(16, 8, [&](int x, int y) { return at(tile, x % 8, y); });
    for (const Method m : kBoth) {
        const RomPicture one = enlarge(tile, m, 3, Edge::Wrap), both = enlarge(two, m, 3, Edge::Wrap);
        bool same = !one.empty() && !both.empty();
        for (int y = 0; same && y < 24; y++)
            for (int x = 0; same && x < 48; x++) same = at(both, x, y) == at(one, x % 24, y);
        CHECK(same);
    }
    // The methods differ, and the same twice is the same.
    const RomPicture d = disc(16, 0xFFFF0000u, 0xFF200000u);
    CHECK(enlarge(d, kXbr, 4, Edge::Clear).argb != enlarge(d, kHqx, 4, Edge::Clear).argb);
    CHECK(enlarge(d, kXbr, 4, Edge::Clear).argb == enlarge(d, kXbr, 4, Edge::Clear).argb);
    // What cannot be made: nothing, never a crash.
    CHECK(enlarge(d, kOff, 4, Edge::Clear).empty() && enlarge(d, kXbr, 5, Edge::Clear).empty() && enlarge(d, kXbr, 1, Edge::Clear).empty());
    CHECK(enlarge({}, kXbr, 4, Edge::Clear).empty());
    RomPicture torn = d;
    torn.argb.pop_back();
    CHECK(enlarge(torn, kHqx, 4, Edge::Repeat).empty());
    CHECK(!enlarge(pic(1, 1, [](int, int) { return 0xFF112233u; }), kXbr, 4, Edge::Clear).empty());
}

// ---- off ----

// How the adventure menus enlarged their atlas before this setting (their Art::enlarge()), kept here to compare with.
std::vector<uint32_t> before(const std::vector<uint32_t>& px, int w, int h, const std::vector<Spot>& spots, int k) {
    const int mode = k == 2 ? TF_XBR2 : k == 3 ? TF_XBR3 : TF_XBR4;
    std::vector<uint32_t> hd(size_t(w) * size_t(k) * size_t(h) * size_t(k), 0);
    const size_t hw = size_t(w) * size_t(k);
    constexpr int kPad = 2;
    for (const Spot& p : spots) {
        if (p.empty()) continue;
        const bool wrap = p.edge == Edge::Wrap;
        const int pw = p.w + 2 * kPad, ph = p.h + 2 * kPad;
        std::vector<uint8_t> in(size_t(pw) * size_t(ph) * 4);
        for (int r = 0; r < ph; r++)
            for (int c = 0; c < pw; c++) {
                int sr = r - kPad, sc = c - kPad;
                if (wrap) sr = (sr + p.h) % p.h, sc = (sc + p.w) % p.w;
                else sr = std::clamp(sr, 0, p.h - 1), sc = std::clamp(sc, 0, p.w - 1);
                const uint32_t v = px[size_t(p.y + sr) * size_t(w) + size_t(p.x + sc)];
                uint8_t* q = &in[(size_t(r) * size_t(pw) + size_t(c)) * 4];
                q[0] = uint8_t((v >> 18) & 63), q[1] = uint8_t((v >> 10) & 63), q[2] = uint8_t((v >> 2) & 63), q[3] = uint8_t(v >> 27);
            }
        uint8_t* out = nullptr;
        int ow = 0, oh = 0;
        CHECK(texfilter_run(mode, in.data(), pw, ph, 1, &out, &ow, &oh));
        for (int r = 0; r < p.h * k; r++)
            for (int c = 0; c < p.w * k; c++) {
                const uint8_t* q = &out[(size_t(r + kPad * k) * size_t(ow) + size_t(c + kPad * k)) * 4];
                const auto up = [](uint32_t x) { return (x << 2) | (x >> 4); };
                const uint32_t a = (uint32_t(q[3]) << 3) | (uint32_t(q[3]) >> 2);
                hd[size_t(p.y * k + r) * hw + size_t(p.x * k + c)] = (a << 24) | (up(q[0]) << 16) | (up(q[1]) << 8) | up(q[2]);
            }
    }
    return hd;
}

struct MadeAtlas {
    std::vector<uint32_t> px;
    Atlas atlas;
    explicit MadeAtlas(const std::vector<std::pair<RomPicture, Edge>>& pics) {
        int x = 0, h = 1;
        for (const auto& [p, e] : pics) h = std::max(h, p.h);
        for (const auto& [p, e] : pics) {
            Spot s;
            s.x = x, s.w = p.w, s.h = p.h, s.edge = e, s.name = "piece-" + std::to_string(atlas.spots.size());
            atlas.spots.push_back(s), x += p.w + 3;
        }
        atlas.w = x, atlas.h = h + 3;
        px.assign(size_t(atlas.w) * size_t(atlas.h), 0);
        for (size_t i = 0; i < pics.size(); i++)
            for (int y = 0; y < pics[i].first.h; y++)
                for (int c = 0; c < pics[i].first.w; c++)
                    px[size_t(y) * size_t(atlas.w) + size_t(atlas.spots[i].x + c)] = at(pics[i].first, c, y);
        atlas.px = &px;
    }
    MadeAtlas(const MadeAtlas&) = delete;
};

void test_off() {
    // Pixel for pixel what was drawn before, for every kind of piece and both edges. (A cut-out's edge was repeated.)
    for (int k = 2; k <= 4; k++)
        for (int turn = 0; turn < 20; turn++) {
            const MadeAtlas a({{noise(int(4 + rnd() % 30), int(4 + rnd() % 30)), Edge::Repeat},
                               {noise(int(4 + rnd() % 30), int(4 + rnd() % 30)), Edge::Wrap},
                               {disc(int(8 + rnd() % 20), 0xFF000000u | rnd(), 0xFF101010u), Edge::Clear},
                               {pic(9, 9, [](int x, int y) { return (x + y) % 3 ? 0xA0201408u : 0u; }), Edge::Repeat}});
            CHECK(atlas_plain(a.atlas, k) == before(a.px, a.atlas.w, a.atlas.h, a.atlas.spots, k));
        }
    // No folder is looked at, nothing is made.
    Request r;
    r.sources = {{"x", disc(16, 0xFFFFFFFFu, 0xFF000000u), 4, Edge::Clear}};
    r.read_png = [](const fs::path&) -> RomPicture {
        CHECK(!"read with the setting off");
        return {};
    };
    const Result got = make(r);
    CHECK(got.pictures.size() == 1 && got.pictures[0].empty() && !got.made && !got.failed && !got.own);
}

// ---- kept, and made again ----

// (two builds' tests may run at once)
const unsigned kRun = std::random_device{}();
fs::path fresh(const char* name) {
    const fs::path p = fs::temp_directory_path() / (std::string("ntr-hd-pictures-") + name + "-" + std::to_string(kRun));
    std::error_code ec;
    fs::remove_all(p, ec);
    return p;
}
std::vector<char> bytes(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}
void write(const fs::path& p, const std::vector<char>& b) {
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    std::ofstream(p, std::ios::binary).write(b.data(), std::streamsize(b.size()));
}
Request request(const fs::path& folder, Method m = kXbr) {
    Request r;
    r.folder = folder, r.set = "menu", r.rom = "00112233445566778899aabbccddeeff00112233", r.method = m;
    r.sources = {{"pointer", disc(16, 0xFFFFD040u, 0xFF302008u), 4, Edge::Clear},
                 {"", noise(12, 15), 3, Edge::Repeat},
                 {"missing", {}, 4, Edge::Clear},
                 {"cloth", noise(8, 8), 2, Edge::Wrap}};
    return r;
}

void test_kept() {
    const fs::path dir = fresh("kept");
    Request r = request(dir);
    const Result first = make(r);
    CHECK(first.made == 3 && first.kept == 0 && first.failed == 0 && first.pictures.size() == 4);
    CHECK(first.pictures[0].w == 64 && first.pictures[1].h == 45 && first.pictures[2].empty() && first.pictures[3].w == 16);
    CHECK(fs::exists(dir / "made" / "menu-xbr.hdp") && !fs::exists(dir / "made" / "menu-xbr.hdp.part"));
    const auto same = [&](const Result& a) {
        bool all = a.pictures.size() == first.pictures.size();
        for (size_t i = 0; all && i < a.pictures.size(); i++) all = a.pictures[i].w == first.pictures[i].w && a.pictures[i].argb == first.pictures[i].argb;
        return all;
    };
    const Result again = make(r);
    CHECK(again.made == 0 && again.kept == 3 && same(again));
    // The other method has a file of its own: going back and forth makes nothing twice.
    r.method = kHqx;
    CHECK(make(r).made == 3 && make(r).kept == 3);
    r.method = kXbr;
    CHECK(make(r).kept == 3);
    // Another ROM, another version of the method, another picture at the same place, another size: made again, once.
    r.rom[0] = 'f';
    CHECK(make(r).made == 3 && make(r).kept == 3);
    r.sources[0].picture.argb[100] ^= 0x00010000u;
    CHECK(make(r).made == 3 && make(r).kept == 3);
    r.sources[0].scale = 3;
    CHECK(make(r).made == 3 && make(r).kept == 3);
    r = request(dir);
    r.sources.pop_back();
    CHECK(make(r).made == 2 && make(r).kept == 2);
    const fs::path file = dir / "made" / "menu-xbr.hdp";
    std::vector<char> good = bytes(file);
    {
        std::string text(good.begin(), good.end());
        const std::string now = " version " + std::to_string(kVersion) + " ";
        const size_t v = text.find(now);
        CHECK(v != std::string::npos);
        text[v + now.size() - 2] = char(text[v + now.size() - 2] + 1);
        write(file, {text.begin(), text.end()});
        CHECK(make(r).made == 2);
    }
    // A file cut short or damaged anywhere is made again, never trusted.
    good = bytes(file);
    for (const size_t n : {size_t(0), size_t(5), good.size() / 2, good.size() - 1}) {
        write(file, {good.begin(), good.begin() + std::ptrdiff_t(n)});
        const Result got = make(r);
        CHECK(got.made == 2 && got.kept == 0 && got.failed == 0);
    }
    for (int i = 0; i < 60; i++) {
        std::vector<char> bad = good;
        bad[rnd() % bad.size()] ^= char(1 + rnd() % 255);
        write(file, bad);
        CHECK(make(r).made == 2);
    }
    CHECK(bytes(file) == good);
    // Nowhere to keep them: made all the same.
    const fs::path blocked = fresh("blocked");
    write(blocked, {'x'});  // (a file where the folder would be)
    CHECK(make(request(blocked)).made == 3);
    std::error_code ec;
    fs::remove(blocked, ec), fs::remove_all(dir, ec);
}

// ---- the player's own ----

void test_own() {
    const fs::path dir = fresh("own");
    Request r = request(dir);
    int asked = 0;
    RomPicture theirs = pic(64, 64, [](int, int) { return 0xFF00FF00u; });
    r.read_png = [&](const fs::path& p) {
        asked++;
        return p.filename() == "pointer.png" ? theirs : RomPicture{};
    };
    CHECK(make(r).own == 0 && asked == 0);  // (no folder yet, then none of theirs in it)
    write(dir / "pointer.png", {'x'});
    for (int turn = 0; turn < 2; turn++) {
        const Result got = make(r);
        CHECK(got.own == 1 && got.kept == 3 && got.pictures[0].argb == theirs.argb);
        CHECK(got.pictures[1].argb == enlarge(r.sources[1].picture, kXbr, 3, Edge::Repeat).argb);
    }
    // It is not what is kept: taken away, the made one is back.
    std::error_code ec;
    fs::remove(dir / "pointer.png", ec);
    CHECK(make(r).pictures[0].argb == enlarge(r.sources[0].picture, kXbr, 4, Edge::Clear).argb);
    // One that cannot be read, and a picture the ROM has not: the made one, and none.
    write(dir / "cloth.png", {'x'}), write(dir / "missing.png", {'x'});
    const Result got = make(r);
    CHECK(got.own == 0 && !got.pictures[3].empty() && got.pictures[2].empty());
    // Theirs also where ours cannot be made.
    write(dir / "pointer.png", {'x'});
    r.sources[0].scale = 5;
    const Result odd = make(r);
    CHECK(odd.failed == 1 && odd.own == 1 && odd.pictures[0].w == 80);
    fs::remove_all(dir, ec);

    // Any size, in its own shape.
    const RomPicture tall = fitted(pic(10, 40, [](int, int) { return 0xFFFF8000u; }), 64, 64);
    CHECK(tall.w == 64 && tall.h == 64 && at(tall, 32, 32) == 0xFFFF8000u && at(tall, 32, 0) == 0xFFFF8000u);
    CHECK(at(tall, 20, 32) == 0 && at(tall, 44, 32) == 0);
    const RomPicture d = disc(64, 0xFFFFE0C0u, 0xFFFFE0C0u), half = fitted(d, 32, 32);
    bool clean = true;
    for (const uint32_t v : half.argb) clean = clean && (!(v >> 24) || (v & 0xFFFFFF) == 0xFFE0C0);
    CHECK(clean && at(half, 16, 16) == 0xFFFFE0C0u && at(half, 0, 0) >> 24 == 0);
    CHECK(fitted(d, 64, 64).argb == d.argb && fitted({}, 8, 8).empty() && fitted(d, 0, 8).empty());
}

// ---- what cannot be made ----

void test_failure() {
    const fs::path dir = fresh("failure");
    Request r = request(dir);
    r.sources[1].scale = 7;
    for (int turn = 0; turn < 2; turn++) {
        const Result got = make(r);  // (that one empty, so the DS's own is drawn; the others made; not kept as whole)
        CHECK(got.failed == 1 && got.made == 2 && got.kept == 0 && got.pictures[1].empty() && !got.pictures[0].empty());
    }
    r = request(dir);
    r.read_png = [](const fs::path&) -> RomPicture { throw std::bad_alloc(); };
    write(dir / "pointer.png", {'x'});
    const Result got = make(r);
    CHECK(got.failed == 4 && std::all_of(got.pictures.begin(), got.pictures.end(), [](const RomPicture& p) { return p.empty(); }));
    std::error_code ec;
    fs::remove_all(dir, ec);
}

// ---- an atlas ----

void test_atlas() {
    const fs::path dir = fresh("atlas");
    MadeAtlas a({{disc(16, 0xFFFFD040u, 0xFF302008u), Edge::Clear}, {noise(12, 10), Edge::Repeat}, {noise(8, 8), Edge::Wrap},
                 {pic(16, 16, [](int, int) { return 0u; }), Edge::Repeat}});
    a.atlas.spots[3].shadow_of = 0, a.atlas.spots[3].shadow = 0x80102030u, a.atlas.spots[3].name.clear();
    Request r;
    r.folder = dir, r.set = "items", r.rom = "abc", r.method = kHqx;
    const auto cut = [&](const std::vector<uint32_t>& px, int i, int k) {
        const Spot& s = a.atlas.spots[size_t(i)];
        return pic(s.w * k, s.h * k, [&](int x, int y) { return px[size_t(s.y * k + y) * size_t(a.atlas.w * k) + size_t(s.x * k + x)]; });
    };
    Result got;
    const std::vector<uint32_t> px = atlas_made(a.atlas, 3, r, &got);
    CHECK(px.size() == a.px.size() * 9 && got.made == 3);
    const RomPicture icon = cut(px, 0, 3), shadow = cut(px, 3, 3);
    CHECK(icon.argb == enlarge(disc(16, 0xFFFFD040u, 0xFF302008u), kHqx, 3, Edge::Clear).argb);
    // The silhouette is its picture's shape, in its one colour.
    bool same = true;
    for (size_t i = 0; i < icon.argb.size(); i++) same = same && shadow.argb[i] == ((icon.argb[i] >> 24) * 0x80 / 255 << 24 | 0x102030u);
    CHECK(same);
    // ... the player's own picture's too.
    r.read_png = [](const fs::path&) { return pic(48, 48, [](int x, int) { return x < 24 ? 0xFFABCDEFu : 0u; }); };
    write(dir / "piece-0.png", {'x'});
    const std::vector<uint32_t> own = atlas_made(a.atlas, 3, r, &got);
    CHECK(got.own == 1 && got.kept == 3 && at(cut(own, 0, 3), 5, 20) == 0xFFABCDEFu);
    CHECK(at(cut(own, 3, 3), 5, 20) == 0x80102030u && at(cut(own, 3, 3), 40, 20) >> 24 == 0);
    // Nothing made at all: the whole atlas as with the setting off.
    r.read_png = [](const fs::path&) -> RomPicture { throw std::bad_alloc(); };
    CHECK(atlas_made(a.atlas, 3, r) == atlas_plain(a.atlas, 3));
    // A spot outside its atlas is left out.
    a.atlas.spots[1].x = a.atlas.w - 2;
    CHECK(atlas_made(a.atlas, 3, r).size() == px.size() && atlas_plain(a.atlas, 3).size() == px.size());
    std::error_code ec;
    fs::remove_all(dir, ec);
}

// ---- the menu's ----

void test_menu() {
    // An odd picture made even, then halved: exactly half, at the same place; its outline as thick.
    const RomPicture odd = disc(19, 0xFFFFFFFFu, 0xFF808080u), even = rom_art::evened(odd);
    CHECK(even.w == 20 && even.h == 20 && at(even, 9, 9) == at(odd, 9, 9) && at(even, 19, 9) == 0);
    CHECK(rom_art::evened(even).w == 20 && rom_art::half_size(even).w == 10 && rom_art::half_size(odd).w == 10);
    const fs::path dir = fresh("menu");
    MenuPictures m;
    m.slot[kArtEmblem0] = rom_art::half_size(odd), m.full[kArtEmblem0] = even;
    m.slot[kArtCursor] = m.full[kArtCursor] = disc(14, 0xFFFF0000u, 0xFF000000u);
    m.full[kArtEmblem1] = even;  // (none to draw: none made)
    m.bubble = pic(32, 26, [](int x, int y) { return y < 20 && x > 0 && x < 31 ? 0xFFF8F8F0u : 0u; });
    Request r;
    r.folder = dir, r.rom = "abc", r.set = "menu", r.method = kXbr;
    const MenuHd hd = make_menu(m, r);
    CHECK(hd.method == kXbr && hd.slot[kArtEmblem0].w == 80 && hd.slot[kArtCursor].w == 56);
    CHECK(hd.slot[kArtEmblem1].empty() && hd.slot[kArtSection0].empty() && hd.rupee.empty());
    CHECK(hd.bubble.w == 32 * kMenuScale && hd.bubble.h == 26 * kMenuScale);
    // What the phone's menu asks for.
    publish_menu_pictures(m);
    const int plain = published_menu_pictures_state();
    CHECK(plain % 2 == 0 && published_menu_picture(kArtEmblem0).w == 10);
    publish_hd_menu_pictures(hd.slot);
    CHECK(published_menu_pictures_state() != plain && published_menu_pictures_state() % 2 == 1);
    CHECK(published_menu_picture(kArtEmblem0).w == 80 && published_menu_picture(kArtSection0).empty());
    publish_hd_menu_pictures({});
    CHECK(published_menu_pictures_state() % 2 == 0 && published_menu_pictures_state() != plain);
    CHECK(published_menu_picture(kArtEmblem0).w == 10 && published_menu_picture(-1).empty() && published_menu_picture(99).empty());
    std::error_code ec;
    fs::remove_all(dir, ec);
}

// The bubble made wider from a larger picture is the one from the DS's, larger.
void test_bubble() {
    const RomPicture art = pic(32, 26, [](int x, int y) {
        if (y >= 20) return std::abs(2 * x - 31) < 2 * (26 - y) ? 0xFFEEDDCCu : 0u;
        return (x < 2 || x > 29) && (y < 2 || y > 17) ? 0u : x < 1 || x > 30 || y < 1 || y > 18 ? 0xFF303030u : 0xFFEEDDCCu;
    });
    for (int k = 1; k <= 4; k++) {
        const RomPicture big = pic(32 * k, 26 * k, [&](int x, int y) { return at(art, x / k, y / k); });
        for (const auto& [w, tip] : {std::pair{40, 20}, {23, 9}, {70, 60}}) {
            const RomPicture one = prompt::bubble(art, w, 14, tip), many = prompt::bubble(big, w, 14, tip, k);
            CHECK(!one.empty() && many.w == one.w * k && many.h == one.h * k);
            bool same = !many.empty();
            for (int y = 0; same && y < many.h; y++)
                for (int x = 0; same && x < many.w; x++) same = at(many, x, y) == at(one, x / k, y / k);
            CHECK(same);
        }
    }
    CHECK(prompt::bubble(art, 40, 14, 20, 4).empty() && prompt::bubble(art, 40, 14, 20, 0).empty());  // (not that much larger)
}

// ---- beside the game ----

void test_maker() {
    using std::chrono::milliseconds;
    Maker<int> maker;
    int out = -1;
    std::atomic<int> runs{0};
    const auto never = [&](Method) {
        CHECK(!"off at the start: nothing to do");
        return 0;
    };
    for (int i = 0; i < 5; i++) CHECK(!maker.update(kOff, never, out));
    // The one that asks is never held up, whatever the work takes.
    std::promise<void> go;
    std::shared_future<void> gone = go.get_future().share();
    const auto work = [&, gone](Method m) { return runs++, gone.wait(), int(m) * 10; };
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < 100; i++) CHECK(!maker.update(kXbr, work, out));
    // Changed meanwhile: what was asked for first is dropped, the last one comes.
    for (int i = 0; i < 100; i++) CHECK(!maker.update(kHqx, work, out));
    CHECK(std::chrono::steady_clock::now() - start < milliseconds(500) && maker.busy());
    go.set_value();
    const auto wait_for = [&](int want, const auto& w) {
        for (int i = 0; i < 2000; i++) {
            if (maker.update(want, w, out)) return true;
            std::this_thread::sleep_for(milliseconds(1));
        }
        return false;
    };
    CHECK(wait_for(kHqx, work) && out == 20 && runs == 2);
    for (int i = 0; i < 20; i++) CHECK(!maker.update(kHqx, work, out));  // (once)
    CHECK(wait_for(kOff, work) && out == 0 && runs == 3);                // (and off again)
    // Work that throws: an empty result, no end of the program.
    CHECK(wait_for(kXbr, [](Method) -> int { throw std::bad_alloc(); }) && out == 0);

    // The 3D's texture filter at work on the game's thread meanwhile: neither spoils the other.
    const RomPicture d = noise(40, 40);
    const std::vector<uint32_t> want = enlarge(d, kXbr, 4, Edge::Clear).argb;
    std::vector<uint8_t> tex(size_t(32 * 32 * 4));
    for (size_t i = 0; i < tex.size(); i++) tex[i] = i % 4 == 3 ? 31 : uint8_t(rnd() & 63);
    uint8_t* px = nullptr;
    int w = 0, h = 0;
    CHECK(texfilter_run(TF_XBR2, tex.data(), 32, 32, 1, &px, &w, &h));
    const std::vector<uint8_t> tex_want(px, px + w * h * 4);
    std::atomic<bool> ok{true};
    std::thread other([&] {
        for (int i = 0; i < 20; i++) ok = ok && enlarge(d, kXbr, 4, Edge::Clear).argb == want;
    });
    for (int i = 0; i < 100; i++) {
        CHECK(texfilter_run(TF_XBR2, tex.data(), 32, 32, 1, &px, &w, &h));
        CHECK(std::equal(tex_want.begin(), tex_want.end(), px));
    }
    other.join();
    CHECK(ok);
}

}  // namespace

int main() {
    test_enlarge();
    test_off();
    test_kept();
    test_own();
    test_failure();
    test_atlas();
    test_menu();
    test_bubble();
    test_maker();
    if (failures) return std::fprintf(stderr, "%d failure(s)\n", failures), 1;
    std::puts("HD pictures: all checks passed");
    return 0;
}
