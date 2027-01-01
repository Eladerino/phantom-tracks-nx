// The adventure menu's pictures from the ROM (ph_adventure_art.hpp).
#include "ph_adventure_art.hpp"

#include <algorithm>
#include <cstdio>
#include <map>

#include "rom_art.hpp"

namespace ph::adventure {

namespace {

namespace ra = ntr::rom_art;

struct Recipe {
    const char* file;
    int cell;
    int id;
};

constexpr const char* kField = "English/Menu/UI_main/UIMField.bin";
constexpr const char* kItemU = "English/Menu/UI_main/cltItemU.bin";
constexpr const char* kItemD = "English/Menu/UI_sub/cltItemD.bin";
constexpr const char* kComD = "English/Menu/UI_sub/cltComD.bin";

std::vector<Recipe> recipes() {
    std::vector<Recipe> r = {
        {kField, 1, kPicShovel}, {kField, 2, kPicBow}, {kField, 3, kPicBombs}, {kField, 4, kPicBoomerang},
        {kField, 5, kPicChus}, {kField, 7, kPicHook}, {kField, 8, kPicHammer}, {kField, 39, kPicRedPotion},
        {kField, 40, kPicPurplePotion}, {kField, 41, kPicYellowPotion},
        {kItemU, 17, kPicShield}, {kItemU, 19, kPicHourglass}, {kItemU, 21, kPicSword}, {kItemU, 27, kPicPhantomSword},
        {kItemU, 22, kPicAzurine}, {kItemU, 23, kPicCrimsonine}, {kItemU, 24, kPicAquanine},
        {kItemU, 29, kPicHourglassPanel}, {kItemU, 30, kPicSlot}, {kItemU, 16, kPicSlotWide},
        {kItemU, 31, kPicMetalsPanel},
        {kItemD, 1, kPicSpiritPower}, {kItemD, 2, kPicSpiritWisdom}, {kItemD, 3, kPicSpiritCourage},
        {kItemD, 6, kPicGemWisdom}, {kItemD, 7, kPicGemPower}, {kItemD, 8, kPicGemCourage}, {kItemD, 20, kPicSunKey},
        {kItemD, 21, kPicGhostKey}, {kItemD, 22, kPicKingsKey}, {kItemD, 24, kPicTreasureMap},
        {kItemD, 38, kPicCorners}, {kItemD, 39, kPicSpiritPanel},
        {kComD, 0, kPicQuiver0}, {kComD, 1, kPicQuiver1}, {kComD, 2, kPicBombBag0}, {kComD, 3, kPicBombBag1},
        {kComD, 4, kPicChuBag0}, {kComD, 5, kPicChuBag1}, {kComD, 10, kPicNext}, {kComD, 11, kPicPrev},
        {kComD, 12, kPicBack}, {kComD, 21, kPicTabTeal}, {kComD, 22, kPicTabTealOn}, {kComD, 23, kPicTabBrown},
        {"Menu/UI_sub/cltShipD.bin", 4, kPicPartTile},
        {"English/Menu/UI_sub/mapSea.bin", 5, kPicCyclone}, {"English/Menu/UI_sub/mapSea.bin", 22, kPicShip},
        {"English/Menu/UI_main/UIM.bin", 0, kPicRupee}, {"English/Menu/UI_main/UIMSea.bin", 10, kPicSlate},
        {kField, 27, kPicHeart},
    };
    for (int d = 0; d < 10; d++) r.push_back({kItemU, 4 + d, kPicDigit0 + d});
    // (in the order the game keeps their counts: pink coral, white pearl loop, dark pearl loop, Zora scale, Goron
    // amber, Ruto crown, Helmaroc plume, regal ring)
    static const int kTreasureCells[8] = {8, 6, 7, 9, 4, 3, 10, 5};
    for (int i = 0; i < 8; i++) r.push_back({"Menu/UI_sub/cltTresrD.bin", kTreasureCells[i], kPicTreasure0 + i});
    // (ship parts in the game's order: anchor, prow, hull, cannon, handrail, wheel, chimney, bridge)
    static const int kPartCells[8] = {8, 9, 10, 11, 12, 13, 14, 15};
    for (int i = 0; i < 8; i++) r.push_back({"Menu/UI_sub/cltShipD.bin", kPartCells[i], kPicPart0 + i});
    return r;
}

constexpr uint32_t kSchemeColors[kSchemes][3] = {
    {0xFF5A4228, 0xFFB8945C, 0xFF2E1E0E},  // ink on sand
    {0xFF60401A, 0xFFBE9656, 0xFF3A240C},  // ink on gold
    {0xFF968C78, 0xFF281C10, 0xFFFCF6E4},  // cream, dark shadow
    {0xFF5A6E96, 0xFFBEE6EC, 0xFF121E6E},  // the selected tab's navy
    {0xFF6E5638, 0xFFB89662, 0xFF644C2E},  // faded
};

// A Map2D screen (the sea chart's quarters): a NARC of raw parts, 8-bit tiles (.nbfc), 256 colours (.nbfp) and a
// 32 x 24 map of tiles (.nbfs).
ntr::RomPicture raw_screen(const std::vector<ra::NarcFile>& files) {
    const std::vector<uint8_t>*chr = nullptr, *pal = nullptr, *scr = nullptr;
    for (const ra::NarcFile& f : files) {
        const std::string& n = f.name;
        if (n.size() >= 5 && n.compare(n.size() - 5, 5, ".nbfc") == 0) chr = &f.data;
        if (n.size() >= 5 && n.compare(n.size() - 5, 5, ".nbfp") == 0) pal = &f.data;
        if (n.size() >= 5 && n.compare(n.size() - 5, 5, ".nbfs") == 0) scr = &f.data;
    }
    ntr::RomPicture p;
    if (!chr || !pal || !scr || pal->size() < 512 || scr->size() < 32 * 24 * 2) return p;
    p.w = 256, p.h = 192;
    p.argb.assign(size_t(p.w) * size_t(p.h), 0);
    for (int ty = 0; ty < 24; ty++)
        for (int tx = 0; tx < 32; tx++) {
            const size_t e = size_t(ty * 32 + tx) * 2;
            const int v = (*scr)[e] | ((*scr)[e + 1] << 8), tile = v & 0x3FF;
            const bool hf = (v >> 10) & 1, vf = (v >> 11) & 1;
            for (int y = 0; y < 8; y++)
                for (int x = 0; x < 8; x++) {
                    const size_t i = size_t(tile) * 64 + size_t((vf ? 7 - y : y) * 8 + (hf ? 7 - x : x));
                    const int c = i < chr->size() ? (*chr)[i] : 0;
                    const int col = (*pal)[size_t(c) * 2] | ((*pal)[size_t(c) * 2 + 1] << 8);
                    const auto up = [](int f) { return uint32_t((f << 3) | (f >> 2)); };
                    p.argb[size_t(ty * 8 + y) * 256 + size_t(tx * 8 + x)] =
                        0xFF000000u | (up(col & 31) << 16) | (up((col >> 5) & 31) << 8) | up((col >> 10) & 31);
                }
        }
    return p;
}

constexpr uint32_t kSilhouette = 0x96604A28u;
uint32_t silhouette_of(uint32_t p) { return (p >> 24) > 40 ? kSilhouette : 0u; }

// The pieces that are cut out of their background, and have a silhouette.
bool icon(int i) {
    return i < kPicSand && i != kPicSlot && i != kPicSlotWide && i != kPicHourglassPanel && i != kPicMetalsPanel &&
           i != kPicSpiritPanel;
}
// The patterns laid side by side: sand, wood, sea (no seams).
bool tiled(int i) { return i == kPicSand || i == kPicWood || i == kPicSea; }

}  // namespace

// ---- building the atlas -----------------------------------------------------------------------------------------------
void Art::build(std::span<const uint8_t> rom) {
    ok_ = false, missing_ = 0;
    std::vector<ntr::RomPicture> pics(kPics);
    // Cells, by file.
    std::map<std::string, std::vector<ra::NarcFile>> files;
    const auto archive = [&](const char* path) -> const std::vector<ra::NarcFile>& {
        auto it = files.find(path);
        if (it == files.end()) it = files.emplace(path, ra::by_kind(ra::narc(ra::nds_file(rom, path)))).first;
        return it->second;
    };
    for (const Recipe& r : recipes()) pics[size_t(r.id)] = ra::cell(archive(r.file), "a", r.cell);
    // Backgrounds: the Collection screen's sand and its stitched panel, the wood plank, the sea chart's water.
    {
        const ntr::RomPicture col = ra::screen(ra::narc(ra::nds_file(rom, "Menu/Bg/cltComBgD.bin")));
        pics[kPicSand] = ra::crop(col, 24, 12, 224, 164);
        pics[kPicPanel] = ra::crop(col, 262, 0, 244, 180);
        pics[kPicWood] = ra::crop(ra::screen(ra::narc(ra::nds_file(rom, "Menu/Bg/woodBg.bin"))), 0, 40, 256, 40);
        pics[kPicSea] = ra::crop(ra::screen(ra::narc(ra::nds_file(rom, "Menu/Bg/seamapSBg0.bin"))), 0, 0, 128, 96);
        static const char* const kCharts[4] = {"Map2D/sea/map00.bin", "Map2D/sea/map01.bin", "Map2D/sea/map02.bin",
                                               "Map2D/sea/map03.bin"};
        for (int q = 0; q < 4; q++) pics[size_t(kPicChart0 + q)] = raw_screen(ra::narc(ra::nds_file(rom, kCharts[q])));
    }
    for (const ntr::RomPicture& p : pics) missing_ += p.empty();
    const ra::RomFont font = ra::font(ra::nds_file(rom, "Font/zeldaDS_15.nftr"));
    // Without the backgrounds, the slots or the font it would not look like the game: not offered.
    if (!font.ok() || pics[kPicSand].empty() || pics[kPicSlot].empty() || pics[kPicTabBrown].empty()) {
        std::fprintf(stderr, "adventure menu: the ROM's pictures are not there (%d missing, font %s)\n", missing_,
                     font.ok() ? "ok" : "missing");
        return;
    }
    font_h_ = font.cell_h;

    // Pack: pieces, their silhouettes (the icons only), then the font in each scheme. Shelves 1024 wide.
    constexpr int kW = 1024, kGap = 3;
    std::vector<std::pair<int, int>> places(kPieces, {-1, -1});
    int x = 0, y = 0, shelf = 0;
    const auto place = [&](int w, int h) {
        // (3 pixels apart: the smooth enlarged atlas's smaller copies (mipmaps) keep neighbours apart)
        if (x + w + kGap > kW) x = 0, y += shelf + kGap, shelf = 0;
        const std::pair<int, int> at{x, y};
        x += w + kGap, shelf = std::max(shelf, h);
        return at;
    };
    pieces_.assign(kPieces, Piece{});
    for (int i = 0; i < kPics; i++)
        if (!pics[size_t(i)].empty()) {
            places[size_t(i)] = place(pics[size_t(i)].w, pics[size_t(i)].h);
            pieces_[size_t(i)] = {places[size_t(i)].first, places[size_t(i)].second, pics[size_t(i)].w, pics[size_t(i)].h};
        }
    for (int i = 0; i < kPics; i++)
        if (icon(i) && !pics[size_t(i)].empty()) {
            places[size_t(kSil0 + i)] = place(pics[size_t(i)].w, pics[size_t(i)].h);
            pieces_[size_t(kSil0 + i)] = {places[size_t(kSil0 + i)].first, places[size_t(kSil0 + i)].second,
                                          pics[size_t(i)].w, pics[size_t(i)].h};
        }
    glyphs_.assign(size_t(kSchemes) * 96, Glyph{});
    for (int s = 0; s < kSchemes; s++)
        for (int c = 32; c < 128; c++) {
            const ra::RomFont::Glyph* g = font.find(uint16_t(c));
            if (!g) continue;
            Glyph& out = glyphs_[size_t(s * 96 + c - 32)];
            const auto at = place(font.cell_w, font.cell_h);
            out.at = {at.first, at.second, font.cell_w, font.cell_h};
            out.left = g->left, out.advance = g->advance;
        }
    w_ = kW, h_ = y + shelf + kGap;
    px_.assign(size_t(w_) * size_t(h_), 0);
    const auto blit = [&](const ntr::RomPicture& p, const Piece& at, bool sil) {
        for (int r = 0; r < p.h; r++)
            for (int c = 0; c < p.w; c++) {
                const uint32_t v = p.argb[size_t(r) * size_t(p.w) + size_t(c)];
                px_[size_t(at.y + r) * size_t(w_) + size_t(at.x + c)] = sil ? silhouette_of(v) : v;
            }
    };
    for (int i = 0; i < kPics; i++) {
        if (!pieces_[size_t(i)].empty()) blit(pics[size_t(i)], pieces_[size_t(i)], false);
        if (!pieces_[size_t(kSil0 + i)].empty()) blit(pics[size_t(i)], pieces_[size_t(kSil0 + i)], true);
    }
    for (int s = 0; s < kSchemes; s++)
        for (int c = 32; c < 128; c++) {
            const ra::RomFont::Glyph* g = font.find(uint16_t(c));
            const Glyph& at = glyphs_[size_t(s * 96 + c - 32)];
            if (!g || at.at.empty()) continue;
            for (int r = 0; r < font.cell_h; r++)
                for (int k = 0; k < font.cell_w; k++) {
                    const int v = g->px[size_t(r * font.cell_w + k)];
                    if (v) px_[size_t(at.at.y + r) * size_t(w_) + size_t(at.at.x + k)] = kSchemeColors[s][std::min(v, 3) - 1];
                }
        }
    ok_ = true;
    hd_k_ = 3;  // (3x: the phone's and a 1080p window's own size; mipmaps for smaller, smooth for larger)
    hd_px_ = ntr::hd::atlas_plain(atlas(), hd_k_);
    std::fprintf(stderr, "adventure menu: %d of %d pictures from the ROM, atlas %dx%d (xBR %dx)\n", kPics - missing_,
                 kPics, w_, h_, hd_k_);
}

std::string piece_name(int id) {
    static const char* const kNames[] = {
        "shovel", "bow", "bombs", "boomerang", "bombchus", "grappling-hook", "hammer", "potion-red", "potion-purple",
        "potion-yellow",
        "digit-0", "digit-1", "digit-2", "digit-3", "digit-4", "digit-5", "digit-6", "digit-7", "digit-8", "digit-9",
        "shield", "hourglass", "sword", "phantom-sword", "azurine", "crimsonine", "aquanine", "panel-hourglass", "slot",
        "slot-wide", "panel-metals",
        "spirit-power", "spirit-wisdom", "spirit-courage", "gem-wisdom", "gem-power", "gem-courage", "key-sun",
        "key-ghost", "key-king", "treasure-map", "corners", "panel-spirits",
        "quiver-1", "quiver-2", "bomb-bag-1", "bomb-bag-2", "bombchu-bag-1", "bombchu-bag-2", "next", "previous", "back",
        "tab-teal", "tab-teal-on", "tab-brown",
        "treasure-1", "treasure-2", "treasure-3", "treasure-4", "treasure-5", "treasure-6", "treasure-7", "treasure-8",
        "part-tile",
        "part-anchor", "part-prow", "part-hull", "part-cannon", "part-handrail", "part-wheel", "part-chimney",
        "part-bridge",
        "cyclone", "ship", "rupee-item", "cyclone-slate", "heart",
        "sand", "panel", "wood", "sea", "chart-nw", "chart-ne", "chart-sw", "chart-se",
    };
    static_assert(sizeof kNames / sizeof kNames[0] == kPics);
    return id >= 0 && id < kPics ? kNames[id] : "";
}

ntr::hd::Atlas Art::atlas() const {
    ntr::hd::Atlas a;
    a.w = w_, a.h = h_, a.px = &px_;
    const auto spot = [&](const Piece& p) {
        ntr::hd::Spot s;
        s.x = p.x, s.y = p.y, s.w = p.w, s.h = p.h;
        return s;
    };
    for (int i = 0; i < int(pieces_.size()); i++) {
        ntr::hd::Spot s = spot(pieces_[size_t(i)]);
        if (i >= kSil0) {
            s.shadow_of = i - kSil0, s.shadow = kSilhouette;
        } else {
            s.name = piece_name(i);
            s.edge = tiled(i) ? ntr::hd::Edge::Wrap : icon(i) ? ntr::hd::Edge::Clear : ntr::hd::Edge::Repeat;
        }
        a.spots.push_back(std::move(s));
    }
    for (const Glyph& g : glyphs_) {
        a.spots.push_back(spot(g.at));
        a.spots.back().edge = ntr::hd::Edge::Clear;
    }
    return a;
}

void Art::use_hd(std::vector<uint32_t>&& px) {
    if (!ok_ || px.size() != hd_px_.size()) return;
    hd_px_ = std::move(px);
}

const Art::Piece& Art::piece(int id) const {
    static const Piece kNone;
    return id >= 0 && id < int(pieces_.size()) ? pieces_[size_t(id)] : kNone;
}

const Art::Glyph* Art::glyph(int scheme, unsigned char c) const {
    if (c < 32 || c >= 128 || scheme < 0 || scheme >= kSchemes) return nullptr;
    const Glyph& g = glyphs_[size_t(scheme * 96 + c - 32)];
    return g.at.empty() ? nullptr : &g;
}

int Art::text_width(const std::string& s) const {
    int w = 0;
    for (const char c : s)
        if (const Glyph* g = glyph(0, uint8_t(c))) w += g->advance + 1;
    return w > 0 ? w - 1 : 0;
}

}  // namespace ph::adventure
