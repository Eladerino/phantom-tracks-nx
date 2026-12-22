// The menu's pictures from the player's ROM (rom_art.hpp).
#include "rom_art.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <mutex>

namespace ntr {
namespace rom_art {
namespace {

uint16_t u16(std::span<const uint8_t> d, size_t o) { return o + 2 <= d.size() ? uint16_t(d[o] | d[o + 1] << 8) : 0; }
uint32_t u32(std::span<const uint8_t> d, size_t o) {
    return o + 4 <= d.size() ? uint32_t(d[o] | d[o + 1] << 8 | d[o + 2] << 16 | uint32_t(d[o + 3]) << 24) : 0;
}
std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(uint8_t(c)));
    return s;
}

// The file system's names (FNT): a directory's entries, walked to `path`.
bool find(std::span<const uint8_t> rom, uint32_t fnt, uint32_t dir, const std::string& path, uint16_t& file_id, int depth) {
    if (depth > 16) return false;
    const size_t e = fnt + size_t(dir & 0xFFF) * 8;
    size_t p = fnt + u32(rom, e);
    uint16_t id = u16(rom, e + 4);
    const size_t slash = path.find('/');
    const std::string head = path.substr(0, slash);
    while (p < rom.size()) {
        const uint8_t t = rom[p++];
        if (t == 0) break;
        const size_t n = t & 0x7F;
        if (p + n > rom.size()) return false;
        const std::string name(reinterpret_cast<const char*>(rom.data() + p), n);
        p += n;
        if (t & 0x80) {
            const uint16_t sub = u16(rom, p);
            p += 2;
            if (slash != std::string::npos && name == head) return find(rom, fnt, sub, path.substr(slash + 1), file_id, depth + 1);
        } else {
            if (slash == std::string::npos && name == head) {
                file_id = id;
                return true;
            }
            id++;
        }
    }
    return false;
}

uint32_t bgr555(uint16_t c) {
    const uint32_t r = (c & 31) * 255 / 31, g = (c >> 5 & 31) * 255 / 31, b = (c >> 10 & 31) * 255 / 31;
    return 0xFF000000u | r << 16 | g << 8 | b;
}

// A section of a Nitro file ("TTLP", "RAHC", "KBEC"): its offset, or 0.
size_t section(std::span<const uint8_t> d, const char magic[4]) {
    size_t p = u16(d, 12);
    while (p + 8 <= d.size()) {
        if (std::equal(magic, magic + 4, d.begin() + std::ptrdiff_t(p))) return p;
        const uint32_t size = u32(d, p + 4);
        if (size == 0) break;
        p += size;
    }
    return 0;
}

const NarcFile* by_name(const std::vector<NarcFile>& files, const std::string& name) {
    for (const NarcFile& f : files)
        if (f.name == name) return &f;
    return nullptr;
}

}  // namespace

std::span<const uint8_t> nds_file(std::span<const uint8_t> rom, const std::string& path) {
    if (rom.size() < 0x200) return {};
    const uint32_t fnt = u32(rom, 0x40), fat = u32(rom, 0x48), fat_size = u32(rom, 0x4C);
    if (fnt >= rom.size() || fat >= rom.size()) return {};
    uint16_t id = 0;
    if (!find(rom, fnt, 0xF000, path, id, 0) || size_t(id) * 8 + 8 > fat_size) return {};
    const uint32_t start = u32(rom, fat + size_t(id) * 8), end = u32(rom, fat + size_t(id) * 8 + 4);
    if (end < start || end > rom.size()) return {};
    return rom.subspan(start, end - start);
}

std::vector<uint8_t> unpack(std::span<const uint8_t> d) {
    if (d.size() < 4 || (d[0] != 0x10 && d[0] != 0x11)) return {d.begin(), d.end()};
    const uint8_t type = d[0];
    const size_t n = size_t(d[1] | d[2] << 8 | d[3] << 16);
    if (n > (64u << 20)) return {d.begin(), d.end()};
    std::vector<uint8_t> out;
    out.reserve(n);
    size_t p = 4;
    auto byte = [&]() -> int { return p < d.size() ? d[p++] : -1; };
    while (out.size() < n) {
        const int flags = byte();
        if (flags < 0) return {d.begin(), d.end()};  // (not LZ after all: as it is)
        for (int i = 0; i < 8 && out.size() < n; i++) {
            if (!(flags & (0x80 >> i))) {
                const int b = byte();
                if (b < 0) return {d.begin(), d.end()};
                out.push_back(uint8_t(b));
                continue;
            }
            size_t count = 0, disp = 0;
            const int a = byte();
            if (a < 0) return {d.begin(), d.end()};
            if (type == 0x10) {
                const int b = byte();
                if (b < 0) return {d.begin(), d.end()};
                count = size_t(a >> 4) + 3, disp = size_t((a & 15) << 8 | b) + 1;
            } else {
                const int ind = a >> 4;
                if (ind == 0) {
                    const int b = byte(), c = byte();
                    if (c < 0) return {d.begin(), d.end()};
                    count = size_t((a & 15) << 4 | b >> 4) + 0x11, disp = size_t((b & 15) << 8 | c) + 1;
                } else if (ind == 1) {
                    const int b = byte(), c = byte(), e = byte();
                    if (e < 0) return {d.begin(), d.end()};
                    count = size_t((a & 15) << 12 | b << 4 | c >> 4) + 0x111, disp = size_t((c & 15) << 8 | e) + 1;
                } else {
                    const int b = byte();
                    if (b < 0) return {d.begin(), d.end()};
                    count = size_t(ind) + 1, disp = size_t((a & 15) << 8 | b) + 1;
                }
            }
            if (disp > out.size()) return {d.begin(), d.end()};
            for (size_t k = 0; k < count && out.size() < n; k++) out.push_back(out[out.size() - disp]);
        }
    }
    return out;
}

std::vector<NarcFile> narc(std::span<const uint8_t> raw) {
    const std::vector<uint8_t> buf = unpack(raw);
    const std::span<const uint8_t> d(buf);
    std::vector<NarcFile> out;
    if (d.size() < 16 || !std::equal(d.begin(), d.begin() + 4, "NARC")) return out;
    const size_t p = u16(d, 12);
    if (p + 12 > d.size() || !std::equal(d.begin() + std::ptrdiff_t(p), d.begin() + std::ptrdiff_t(p) + 4, "BTAF")) return out;
    const uint32_t fat_size = u32(d, p + 4);
    const uint16_t n = u16(d, p + 8);
    const size_t q = p + fat_size;
    if (q + 8 > d.size() || !std::equal(d.begin() + std::ptrdiff_t(q), d.begin() + std::ptrdiff_t(q) + 4, "BTNF")) return out;
    const uint32_t names_size = u32(d, q + 4);
    std::vector<std::string> names;
    {
        const size_t base = q + 8;
        size_t pp = base + u32(d, base);
        while (names.size() < n && pp < q + names_size && pp < d.size()) {
            const uint8_t t = d[pp++];
            if (t == 0) break;
            const size_t len = t & 0x7F;
            if (pp + len > d.size()) break;
            std::string nm(reinterpret_cast<const char*>(d.data() + pp), len);
            pp += len;
            if (t & 0x80) {
                pp += 2;
                continue;
            }
            names.push_back(lower(nm));
        }
    }
    while (names.size() < n) names.push_back("f" + std::to_string(names.size()));
    const size_t g = q + names_size;
    if (g + 8 > d.size() || !std::equal(d.begin() + std::ptrdiff_t(g), d.begin() + std::ptrdiff_t(g) + 4, "GMIF")) return out;
    const size_t data = g + 8;
    for (size_t i = 0; i < n; i++) {
        const uint32_t s = u32(d, p + 12 + i * 8), e = u32(d, p + 16 + i * 8);
        if (e < s || data + e > d.size()) continue;
        out.push_back({names[i], std::vector<uint8_t>(d.begin() + std::ptrdiff_t(data + s), d.begin() + std::ptrdiff_t(data + e))});
    }
    return out;
}

RomPicture cell(const std::vector<NarcFile>& files, const std::string& stem, int cell_index, uint32_t pieces) {
    RomPicture pic;
    const NarcFile* cer = by_name(files, stem + ".ncer");
    const NarcFile* cgr = by_name(files, stem + ".ncgr");
    const NarcFile* clr = by_name(files, stem + ".nclr");
    if (!clr)
        for (const NarcFile& f : files)
            if (f.name.size() > 5 && f.name.substr(f.name.size() - 5) == ".nclr") {
                clr = &f;
                break;
            }
    if (!cer || !cgr || !clr) return pic;
    // Colours.
    std::vector<uint32_t> pal;
    {
        const std::span<const uint8_t> d(clr->data);
        const size_t p = section(d, "TTLP");
        if (!p) return pic;
        uint32_t size = u32(d, p + 16);
        const uint32_t off = u32(d, p + 20);
        const size_t start = p + 8 + off;
        if (start > d.size()) return pic;
        if (size == 0 || start + size > d.size()) size = uint32_t(d.size() - start);
        for (size_t i = 0; i + 1 < size; i += 2) pal.push_back(bgr555(u16(d, start + i)));
    }
    // Tiles.
    const std::span<const uint8_t> gd(cgr->data);
    const size_t gp = section(gd, "RAHC");
    if (!gp) return pic;
    const uint32_t bpp = u32(gd, gp + 12), mapping = u32(gd, gp + 16), tsize = u32(gd, gp + 24), toff = u32(gd, gp + 28);
    const size_t tstart = gp + 8 + toff;
    if (tstart + tsize > gd.size()) return pic;
    const std::span<const uint8_t> tiles = gd.subspan(tstart, tsize);
    const bool four = bpp == 3;
    const size_t tile_bytes = four ? 32 : 64;
    const int shift = (mapping & 0x10) ? int(mapping >> 20 & 7) : 0;
    // The cell's pieces.
    const std::span<const uint8_t> cd(cer->data);
    const size_t cp = section(cd, "KBEC");
    if (!cp) return pic;
    const uint16_t cells = u16(cd, cp + 8), attr = u16(cd, cp + 10);
    const uint32_t coff = u32(cd, cp + 12);
    const size_t base = cp + 8 + coff, esz = (attr & 1) ? 16 : 8, oam_base = base + size_t(cells) * esz;
    if (cell_index < 0 || cell_index >= cells) return pic;
    const uint16_t count = u16(cd, base + size_t(cell_index) * esz);
    const uint32_t oam_off = u32(cd, base + size_t(cell_index) * esz + 4);
    static const int kSizes[3][4][2] = {{{8, 8}, {16, 16}, {32, 32}, {64, 64}},
                                        {{16, 8}, {32, 8}, {32, 16}, {64, 32}},
                                        {{8, 16}, {8, 32}, {16, 32}, {32, 64}}};
    struct Piece {
        int x, y, w, h, tile, pal;
        bool hf, vf;
    };
    std::vector<Piece> list;
    for (int k = 0; k < count && k < 128; k++) {
        if (pieces && !(pieces & (1u << k))) continue;
        const size_t o = oam_base + oam_off + size_t(k) * 6;
        if (o + 6 > cd.size()) break;
        const uint16_t a0 = u16(cd, o), a1 = u16(cd, o + 2), a2 = u16(cd, o + 4);
        const int shape = a0 >> 14, size = a1 >> 14;
        if (shape > 2) continue;
        const bool affine = (a0 & 0x100) != 0;
        int x = a1 & 0x1FF;
        if (x > 255) x -= 512;
        const int y = int(int8_t(a0 & 0xFF));
        list.push_back({x, y, kSizes[shape][size][0], kSizes[shape][size][1], a2 & 0x3FF, a2 >> 12,
                        !affine && (a1 & 0x1000), !affine && (a1 & 0x2000)});
    }
    if (list.empty()) return pic;
    int x0 = 1 << 20, y0 = 1 << 20, x1 = -(1 << 20), y1 = -(1 << 20);
    for (const Piece& q : list) x0 = std::min(x0, q.x), y0 = std::min(y0, q.y), x1 = std::max(x1, q.x + q.w), y1 = std::max(y1, q.y + q.h);
    const int W = x1 - x0, H = y1 - y0;
    if (W <= 0 || H <= 0 || W > 512 || H > 512) return pic;
    std::vector<uint32_t> px(size_t(W) * size_t(H), 0);
    for (auto it = list.rbegin(); it != list.rend(); ++it) {  // (the first piece is in front)
        const Piece& q = *it;
        const size_t t0 = (size_t(q.tile) << shift) * 32 / tile_bytes;
        for (int ty = 0; ty < q.h / 8; ty++)
            for (int tx = 0; tx < q.w / 8; tx++) {
                const size_t ti = t0 + size_t(ty * (q.w / 8) + tx);
                if ((ti + 1) * tile_bytes > tiles.size()) continue;
                for (int i = 0; i < 64; i++) {
                    const int v = four ? (tiles[ti * 32 + size_t(i >> 1)] >> ((i & 1) * 4)) & 15 : tiles[ti * 64 + size_t(i)];
                    if (v == 0) continue;
                    const size_t ci = size_t(four ? q.pal * 16 + v : v);
                    const uint32_t c = ci < pal.size() ? pal[ci] : 0xFFFF00FFu;
                    int sx = tx * 8 + (i & 7), sy = ty * 8 + (i >> 3);
                    if (q.hf) sx = q.w - 1 - sx;
                    if (q.vf) sy = q.h - 1 - sy;
                    const int X = q.x - x0 + sx, Y = q.y - y0 + sy;
                    if (X >= 0 && X < W && Y >= 0 && Y < H) px[size_t(Y) * size_t(W) + size_t(X)] = c;
                }
            }
    }
    // Cropped to what is drawn.
    int cx0 = W, cy0 = H, cx1 = -1, cy1 = -1;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
            if (px[size_t(y) * size_t(W) + size_t(x)] >> 24)
                cx0 = std::min(cx0, x), cy0 = std::min(cy0, y), cx1 = std::max(cx1, x), cy1 = std::max(cy1, y);
    if (cx1 < 0) return pic;
    pic.w = cx1 - cx0 + 1, pic.h = cy1 - cy0 + 1;
    pic.argb.resize(size_t(pic.w) * size_t(pic.h));
    for (int y = 0; y < pic.h; y++)
        for (int x = 0; x < pic.w; x++) pic.argb[size_t(y) * size_t(pic.w) + size_t(x)] = px[size_t(y + cy0) * size_t(W) + size_t(x + cx0)];
    return pic;
}

RomPicture half_size(const RomPicture& p) {
    RomPicture out;
    if (p.empty()) return out;
    out.w = (p.w + 1) / 2, out.h = (p.h + 1) / 2;
    out.argb.assign(size_t(out.w) * size_t(out.h), 0);
    for (int y = 0; y < out.h; y++)
        for (int x = 0; x < out.w; x++) {
            uint32_t r = 0, g = 0, b = 0, n = 0;
            for (int k = 0; k < 4; k++) {
                const int sx = std::min(2 * x + (k & 1), p.w - 1), sy = std::min(2 * y + (k >> 1), p.h - 1);
                const uint32_t c = p.argb[size_t(sy) * size_t(p.w) + size_t(sx)];
                if (!(c >> 24)) continue;
                r += c >> 16 & 0xFF, g += c >> 8 & 0xFF, b += c & 0xFF, n++;
            }
            if (n >= 2) out.argb[size_t(y) * size_t(out.w) + size_t(x)] = 0xFF000000u | (r / n) << 16 | (g / n) << 8 | (b / n);
        }
    return out;
}

RomPicture outlined(const RomPicture& p, uint32_t argb) {
    RomPicture out;
    if (p.empty()) return out;
    out.w = p.w + 2, out.h = p.h + 2;
    out.argb.assign(size_t(out.w) * size_t(out.h), 0);
    auto at = [&](int x, int y) { return x >= 0 && y >= 0 && x < p.w && y < p.h && (p.argb[size_t(y) * size_t(p.w) + size_t(x)] >> 24); };
    for (int y = 0; y < out.h; y++)
        for (int x = 0; x < out.w; x++) {
            uint32_t& o = out.argb[size_t(y) * size_t(out.w) + size_t(x)];
            if (at(x - 1, y - 1)) o = p.argb[size_t(y - 1) * size_t(p.w) + size_t(x - 1)];
            else if (at(x, y - 1) || at(x - 2, y - 1) || at(x - 1, y) || at(x - 1, y - 2)) o = argb;
        }
    return out;
}

}  // namespace rom_art

namespace {

// Where each picture is (a release's English folder: the menu is the same in every language).
struct Recipe {
    MenuArtSlot slot;
    const char* file;
    const char* stem;
    int cell;
    uint32_t pieces;  // (0: all)
    bool half, outline;
};

constexpr uint32_t kInk = 0xFF161106;

// Phantom Hourglass: the Phantom Hourglass in its three sand states (the item screen; at half size, to fit the
// header), and a fairy (the pointer).
constexpr Recipe kPhRecipes[] = {
    {kArtEmblem0, "English/Menu/UI_main/cltItemU.bin", "cltitemu", 18, 0, true, false},
    {kArtEmblem1, "English/Menu/UI_main/cltItemU.bin", "cltitemu", 19, 0, true, false},
    {kArtEmblem2, "English/Menu/UI_main/cltItemU.bin", "cltitemu", 20, 0, true, false},
    {kArtCursor, "English/Menu/UI_sub/cltItemD.bin", "cltitemd", 0, 0, false, false},
};
// Spirit Tracks: the train (the depot's, without its name plate: pieces 0-3), and the Spirit Flute (the collection
// screen's, at half size: the pointer).
constexpr Recipe kStRecipes[] = {
    {kArtEmblem0, "Screen/Layout/FactoryS.bin", "factorys", 0, 0xF, false, true},
    {kArtCursor, "English/Screen/Layout/CollectM.bin", "collectm", 17, 0, true, true},
};

// A green rupee and not something else: taller than it is wide, a price's size, and a good part of it green. A release
// whose cell is another picture gives none, and the shop draws its own green mark instead.
bool green_rupee(const RomPicture& p) {
    if (p.w < 6 || p.w > 20 || p.h < 10 || p.h > 28 || p.h <= p.w) return false;
    int shown = 0, green = 0;
    for (const uint32_t v : p.argb) {
        if (!(v >> 24)) continue;
        shown++;
        const int r = int(v >> 16 & 0xFF), g = int(v >> 8 & 0xFF), b = int(v & 0xFF);
        if (g > r + 25 && g > b + 10) green++;
    }
    return shown > 0 && green * 4 >= shown;
}

// ---- the game's menu pieces (MenuPiece) -----------------------------------------------------------------------------
// Each piece is a cell of one of the game's own screens, and the numbers beside it say which part of it is used and how
// it stretches. They were read off the cells by eye, so a release whose cells differ draws the menu's own look.

enum PieceFix { kFixNone, kFixCloseTail, kFixTakeWordOut };
struct PieceRecipe {
    MenuPiece piece;
    const char* files;  // where it may be, '|' between the places tried (only some are known for certain)
    const char* stem;
    int cell;
    uint32_t pieces;
    int x0, y0, x1, y1;  // the part of the cell used (all 0: all of it; x1 / y1 0: to its edge)
    int l, r, m0, m1;
    bool mirror_left;
    PieceFix fix;
    int arg;  // (kFixCloseTail: the rows above the tail)
};

// Phantom Hourglass: the pause screen's gold plaque under the row chosen, the menu's green scrolls for the tabs and the
// section heads, the orange scroll and its rod for the open tab, the item screen's gold panel, brown slot and banner,
// and Ciela's speech bubble. The plaque's word ("Continue") is in its middle, which is never drawn: only its ends and
// a plain column beside them. (Where the pause screen's pictures are is a guess, so several places are tried.)
#define PH_UIM "English/Menu/UI_main/UIM.bin"
#define PH_CLTU "English/Menu/UI_main/cltItemU.bin"
#define PH_CLTD "English/Menu/UI_sub/cltItemD.bin"
#define PH_PAUSE "English/Menu/UI_main/pauseM.bin|English/Menu/UI_sub/pauseM.bin|Menu/UI_main/pauseM.bin|Menu/UI_sub/pauseM.bin"
constexpr PieceRecipe kPhPieces[] = {
    {kPieceRowLit, PH_PAUSE, "pausem", 0, 0, 0, 0, 0, 0, 14, 14, 16, 24, false, kFixNone, 0},
    {kPieceHead, PH_UIM, "uim", 27, 0, 0, 0, 0, 0, 14, 10, 30, 110, false, kFixNone, 0},
    {kPieceTab, PH_UIM, "uim", 4, 0, 0, 0, 0, 0, 14, 10, 40, 200, false, kFixNone, 0},
    {kPieceTabOn, PH_UIM, "uim", 8, 0, 0, 0, 0, 0, 2, 14, 20, 150, false, kFixNone, 0},
    {kPieceTabRod, PH_UIM, "uim", 10, 0, 0, 0, 11, 0, 0, 0, 0, 0, false, kFixNone, 0},
    {kPiecePanel, PH_CLTD, "cltitemd", 39, 0, 0, 0, 0, 0, 7, 7, 20, 18, false, kFixNone, 0},
    {kPieceRowsPane, PH_CLTU, "cltitemu", 16, 0, 0, 0, 0, 0, 6, 6, 6, 6, false, kFixNone, 0},
    {kPieceBubble, PH_UIM, "uim", 31, 0, 0, 0, 0, 0, 8, 8, 8, 8, false, kFixCloseTail, 26},
    {kPieceTitle, PH_CLTU, "cltitemu", 58, 0, 0, 0, 0, 0, 40, 40, 44, 64, false, kFixNone, 0},
    {kPieceArrowL, PH_UIM, "uim", 5, 0, 0, 0, 0, 0, 0, 0, 0, 0, false, kFixNone, 0},
    {kPieceArrowR, PH_UIM, "uim", 9, 0, 0, 0, 0, 0, 0, 0, 0, 0, false, kFixNone, 0},
    {kPieceOn, PH_UIM, "uim", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, false, kFixNone, 0},
    {kPieceDim, PH_PAUSE, "pausem", 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, false, kFixNone, 0},
};
// Spirit Tracks: the letter list's bars (teal, the chosen one yellow, a lime one for a section head), the menu's tab
// pill with its word taken out, the options board's wood and its dark slots and arrows, the depot's name plate and the
// speech bubble. A list bar's left end shows a letter, so it is cut off and the right end, turned around, put there.
#define ST_LETTER "English/Screen/Layout/LetterM.bin"
#define ST_CMN "English/Screen/Layout/CmnM.bin"
#define ST_SELECT "English/Screen/Layout/SelectM.bin"
constexpr PieceRecipe kStPieces[] = {
    {kPieceRowLit, ST_LETTER, "letterm", 13, 0, 40, 0, 0, 0, 2, 12, 4, 120, true, kFixNone, 0},
    {kPieceRow, ST_LETTER, "letterm", 10, 0, 40, 0, 0, 0, 2, 12, 4, 120, true, kFixNone, 0},
    {kPieceHead, ST_LETTER, "letterm", 12, 0, 40, 0, 0, 0, 2, 12, 4, 120, true, kFixNone, 0},
    {kPieceTab, ST_CMN, "tab", 0, 0, 0, 0, 0, 0, 14, 14, 26, 28, false, kFixTakeWordOut, 0},
    {kPiecePanel, ST_SELECT, "option", 1, 0, 14, 137, 238, 152, 0, 0, 0, 0, false, kFixNone, 0},
    {kPieceBubble, ST_CMN, "cmnm", 39, 0, 0, 0, 0, 0, 8, 8, 8, 8, false, kFixCloseTail, 24},
    {kPieceTitle, "Screen/Layout/FactoryS.bin", "factorys", 0, 0, 60, 0, 0, 0, 10, 12, 30, 60, false, kFixNone, 0},
    {kPieceValue, ST_SELECT, "option", 0, 0, 0, 0, 0, 0, 22, 22, 60, 120, false, kFixNone, 0},
    {kPieceArrowL, ST_SELECT, "option", 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, false, kFixNone, 0},
    {kPieceArrowR, ST_SELECT, "option", 5, 0, 0, 0, 0, 0, 0, 0, 0, 0, false, kFixNone, 0},
};

RomPicture crop(const RomPicture& p, int x0, int y0, int x1, int y1) {
    x1 = x1 > 0 ? std::min(x1, p.w) : p.w, y1 = y1 > 0 ? std::min(y1, p.h) : p.h;
    RomPicture out;
    if (x0 >= x1 || y0 >= y1) return out;
    out.w = x1 - x0, out.h = y1 - y0;
    out.argb.resize(size_t(out.w) * size_t(out.h));
    for (int y = 0; y < out.h; y++)
        for (int x = 0; x < out.w; x++) out.argb[size_t(y) * size_t(out.w) + size_t(x)] = p.argb[size_t(y + y0) * size_t(p.w) + size_t(x + x0)];
    return out;
}

// The speech bubble without its tail: the rows above it, the gap the tail leaves in its bottom edge filled from the
// edge beside it (the help pane has nobody speaking).
void close_tail(RomPicture& p, int rows) {
    p = crop(p, 0, 0, 0, rows);
    for (int y = std::max(0, p.h - 2); y < p.h; y++)
        for (int x = 9; x < std::min(23, p.w); x++) p.argb[size_t(y) * size_t(p.w) + size_t(x)] = p.argb[size_t(y) * size_t(p.w) + 6];
}

// The tab pill without its word ("Menu"): in its middle, what is neither the pill's green nor its wooden frame
// becomes the pill's own light green.
void take_word_out(RomPicture& p) {
    auto rgb = [](uint32_t v, int& r, int& g, int& b) { r = int(v >> 16 & 255), g = int(v >> 8 & 255), b = int(v & 255); };
    uint32_t inner = 0;
    for (int y = 0; y < p.h && !inner; y++) {
        int r, g, b;
        const uint32_t v = p.argb[size_t(y) * size_t(p.w) + size_t(p.w / 2)];
        rgb(v, r, g, b);
        if (g > 180 && r < 200 && b < 120) inner = v;
    }
    if (!inner) return;
    for (int y = 0; y < p.h; y++)
        for (int x = 12; x < p.w - 12; x++) {
            uint32_t& v = p.argb[size_t(y) * size_t(p.w) + size_t(x)];
            int r, g, b;
            rgb(v, r, g, b);
            const bool green = g > r + 20 && g > b + 40, wood = r > g && r > 90 && b < 80;
            if ((v >> 24) && !green && !wood) v = inner;
        }
}


}  // namespace

void menu_pieces(MenuPictures& out, MenuGame game, const CellReader& cell) {
    const bool st = game == MenuGame::SpiritTracks;
    const std::span<const PieceRecipe> recipes = st ? std::span<const PieceRecipe>(kStPieces) : std::span<const PieceRecipe>(kPhPieces);
    std::array<RomPicture, kMenuPieces> got{};
    int found = 0;
    for (const PieceRecipe& r : recipes) {
        RomPicture p;
        for (std::string places = r.files; p.empty() && !places.empty();) {
            const size_t bar = places.find('|');
            p = cell(places.substr(0, bar), r.stem, r.cell, r.pieces);
            places = bar == std::string::npos ? std::string() : places.substr(bar + 1);
        }
        if (p.empty()) continue;
        if (r.piece == kPiecePanel && !st) out.panel_fill = p.argb[size_t(std::min(6, p.h - 1)) * size_t(p.w) + size_t(std::min(60, p.w - 1))];
        if (r.x0 || r.y0 || r.x1 || r.y1) p = crop(p, r.x0, r.y0, r.x1, r.y1);
        if (r.fix == kFixCloseTail) close_tail(p, r.arg);
        else if (r.fix == kFixTakeWordOut) take_word_out(p);
        // (a stretch that does not fit the piece: a cell other than the one read off; no piece rather than a wrong one)
        if (p.empty() || (r.m1 > 0 && r.piece != kPiecePanel && r.piece != kPieceRowsPane && r.piece != kPieceBubble &&
                          (r.l + r.r > p.w || r.m1 > p.w))) continue;
        got[size_t(r.piece)] = std::move(p);
        MenuPieceBox& b = out.piece_box[size_t(r.piece)];
        b.l = r.l, b.r = r.r, b.m0 = r.m0, b.m1 = r.m1, b.mirror_left = r.mirror_left;
        found++;
    }
    // One sheet, the pieces in rows, a clear pixel between them (nothing of one bleeds into the next).
    constexpr int kSheetW = 512;
    int x = 1, y = 1, row_h = 0;
    for (int i = 0; i < kMenuPieces; i++) {
        const RomPicture& p = got[size_t(i)];
        if (p.empty()) continue;
        if (x + p.w + 1 > kSheetW) x = 1, y += row_h + 1, row_h = 0;
        MenuPieceBox& b = out.piece_box[size_t(i)];
        b.x = x, b.y = y, b.w = p.w, b.h = p.h;
        x += p.w + 1, row_h = std::max(row_h, p.h);
    }
    if (!found) return;
    out.pieces.w = kSheetW, out.pieces.h = y + row_h + 1;
    out.pieces.argb.assign(size_t(out.pieces.w) * size_t(out.pieces.h), 0);
    for (int i = 0; i < kMenuPieces; i++) {
        const RomPicture& p = got[size_t(i)];
        const MenuPieceBox& b = out.piece_box[size_t(i)];
        for (int py = 0; py < p.h; py++)
            std::copy_n(p.argb.begin() + std::ptrdiff_t(size_t(py) * size_t(p.w)), p.w,
                        out.pieces.argb.begin() + std::ptrdiff_t(size_t(b.y + py) * size_t(out.pieces.w) + size_t(b.x)));
    }
    std::fprintf(stderr, "menu: %d of %d menu pieces from the ROM\n", found, int(recipes.size()));
}

MenuPictures menu_pictures(std::span<const uint8_t> rom, MenuGame game) {
    MenuPictures out;
    const std::span<const Recipe> recipes = game == MenuGame::SpiritTracks ? std::span<const Recipe>(kStRecipes)
                                                                           : std::span<const Recipe>(kPhRecipes);
    std::string open_file;
    std::vector<rom_art::NarcFile> files;
    int found = 0;
    for (const Recipe& r : recipes) {
        if (open_file != r.file) {
            open_file = r.file;
            files = rom_art::narc(rom_art::nds_file(rom, r.file));
        }
        RomPicture p = rom_art::cell(files, r.stem, r.cell, r.pieces);
        if (p.empty()) continue;
        if (r.half) p = rom_art::half_size(p);
        if (r.outline) p = rom_art::outlined(p, kInk);
        out.slot[size_t(r.slot)] = std::move(p);
        found++;
    }
    const bool st = game == MenuGame::SpiritTracks;
    const std::vector<rom_art::NarcFile> ui =
        rom_art::narc(rom_art::nds_file(rom, st ? "English/Screen/Layout/CmnM.bin" : "English/Menu/UI_main/UIM.bin"));
    out.bubble = rom_art::cell(ui, st ? "cmnm" : "uim", st ? 39 : 31);
    // Phantom Hourglass's green rupee, from the same pictures as its bubble: the one the game puts beside its money.
    if (!st) {
        RomPicture p = rom_art::cell(ui, "uim", 0);
        if (green_rupee(p)) out.rupee = std::move(p);
    }
    std::fprintf(stderr, "menu: %d of %d pictures from the ROM\n", found, int(recipes.size()));
    // The menu in the game's own style is the Switch's for now (the PC's and the phone's keep their look).
    // PT_MENU_PIECES=1 turns it on elsewhere too, so the ROM paths and the look can be checked on a PC.
#ifdef __SWITCH__
    const bool game_look = true;
#else
    const char* want = std::getenv("PT_MENU_PIECES");
    const bool game_look = want && want[0] == '1';
#endif
    if (game_look) {
        std::string piece_file;
        std::vector<rom_art::NarcFile> piece_files;
        menu_pieces(out, game, [&](const std::string& file, const std::string& stem, int c, uint32_t pieces) {
            if (piece_file != file) piece_file = file, piece_files = rom_art::narc(rom_art::nds_file(rom, file));
            return rom_art::cell(piece_files, stem, c, pieces);
        });
    }
    return out;
}

namespace {
std::mutex g_published_mutex;
MenuPictures g_published;
}  // namespace

void publish_menu_pictures(const MenuPictures& pictures) {
    std::lock_guard<std::mutex> lock(g_published_mutex);
    g_published = pictures;
}

RomPicture published_menu_picture(int slot) {
    std::lock_guard<std::mutex> lock(g_published_mutex);
    if (slot < 0 || slot >= int(g_published.slot.size())) return {};
    return g_published.slot[size_t(slot)];
}

}  // namespace ntr
