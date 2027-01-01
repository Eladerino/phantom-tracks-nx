// The adventure menu's pictures from the ROM (st_showcase_art.hpp).
#include "st_showcase_art.hpp"

#include <algorithm>
#include <cstdio>
#include <map>

#include "rom_art.hpp"

namespace st::showcase {

namespace {

namespace ra = ntr::rom_art;

struct Recipe {
    const char* file;
    const char* stem;
    int cell;
    int id;
};

constexpr const char* kLand = "English/Screen/Layout/LandM.bin";
constexpr const char* kCollect = "English/Screen/Layout/CollectM.bin";
constexpr const char* kCmnM = "English/Screen/Layout/CmnM.bin";
constexpr const char* kCmnS = "English/Screen/Layout/CmnS.bin";
constexpr const char* kStamp = "English/Screen/Layout/StampM.bin";
constexpr const char* kFactory = "Screen/Layout/FactoryM.bin";
constexpr const char* kCollectBg = "Screen/Bg/CollectBG.bin";

std::vector<Recipe> recipes() {
    std::vector<Recipe> r = {
        // the land screen's items (item_l: Whirlwind, Boomerang, Whip, Bow, Bow of Light, Bombs, Sand Wand)
        {kLand, "item_l", 0, kPicItem0 + 0}, {kLand, "item_l", 1, kPicItem0 + 1}, {kLand, "item_l", 2, kPicItem0 + 2},
        {kLand, "item_l", 3, kPicItem0 + 3}, {kLand, "item_l", 5, kPicItem0 + 4}, {kLand, "item_l", 6, kPicItem0 + 5},
        {kLand, "item_l", 4, kPicBowOfLight},
        {kLand, "landm", 8, kPicRedPotion}, {kLand, "landm", 9, kPicPurplePotion}, {kLand, "landm", 10, kPicYellowPotion},
        {kLand, "life", 0, kPicHeart},
        // the collection screen: the Spirit Flute, its five notes, a letter, the realms' Lokomo marks
        {kCollect, "collectm", 17, kPicFlute}, {kCollect, "collectm", 28, kPicLetter},
        {kStamp, "stampm", 0, kPicStampBook},
        {kCmnM, "rupy", 1, kPicRupee}, {kCmnS, "list", 24, kPicTear}, {kCmnS, "key", 0, kPicKey},
        {kCmnM, "menu", 9, kPicTabCollection}, {kCmnM, "menu", 11, kPicTabMap}, {kCmnM, "menu", 7, kPicTabRailMap},
        {kCmnM, "menu", 5, kPicTabSave}, {kCmnS, "attention", 0, kPicCorners}, {kCmnM, "back", 0, kPicBack},
    };
    for (int i = 0; i < 5; i++) r.push_back({kCollect, "collectm", 23 + i, kPicNote0 + i});
    for (int i = 0; i < 5; i++) r.push_back({kCollect, "collectm", 18 + i, kPicRealm0 + i});
    // the Trading Post's treasures, in the list's order
    for (int i = 0; i < 16; i++) r.push_back({kFactory, "matelist", 1 + i, kPicTreasure0 + i});
    return r;
}

constexpr uint32_t kSchemeColors[kSchemes][3] = {
    {0xFF3A2414, 0xFF1E120A, 0xFFF6EAD0},  // cream on the dark panels
    {0xFF4A2E10, 0xFF24160A, 0xFFF4C860},  // gold
    {0xFF9C7C50, 0xFFC8A878, 0xFF3A2410},  // ink on parchment
    {0xFF3A2818, 0xFF24180E, 0xFF9C8466},  // faded
    {0xFF183A10, 0xFF0E200A, 0xFFB6E85A},  // the game's green
};

constexpr uint32_t kSilhouette = 0xA0201408u;
uint32_t silhouette_of(uint32_t p) { return (p >> 24) > 40 ? kSilhouette : 0u; }

// The pieces that have a silhouette.
bool icon(int i) { return i < kPicTabCollection; }
// The patterns laid side by side: cloth, wood (no seams).
bool tiled(int i) { return i == kPicCloth || i == kPicWood; }

// One background screen of an archive by its name, drawn with the archive's tiles and colours.
ntr::RomPicture screen_named(const std::vector<ra::NarcFile>& files, const std::string& name) {
    std::vector<ra::NarcFile> one;
    for (const ra::NarcFile& f : files)
        if (f.name == name) one.push_back(f);
    if (one.empty()) return {};
    for (const ra::NarcFile& f : files)
        if (f.name.find(".ncgr") != std::string::npos || f.name.find(".nclr") != std::string::npos) one.push_back(f);
    return ra::screen(one);
}

}  // namespace

void Art::build(std::span<const uint8_t> rom) {
    ok_ = false, missing_ = 0;
    std::vector<ntr::RomPicture> pics(kPics);
    std::map<std::string, std::vector<ra::NarcFile>> files;
    const auto archive = [&](const char* path) -> const std::vector<ra::NarcFile>& {
        auto it = files.find(path);
        if (it == files.end()) it = files.emplace(path, ra::narc(ra::nds_file(rom, path))).first;
        return it->second;
    };
    for (const Recipe& r : recipes()) pics[size_t(r.id)] = ra::cell(archive(r.file), r.stem, r.cell);
    // Frames and backgrounds: the Collection screen's (its cloth, fringe, panels and slots), the list's parchment, the
    // wood.
    {
        const auto& bg = archive(kCollectBg);
        const ntr::RomPicture cloth = screen_named(bg, "collectm3.nscr");
        pics[kPicCloth] = ra::crop(cloth, 0, 0, 256, 144);
        pics[kPicFringe] = ra::crop(cloth, 0, 164, 256, 28);
        const ntr::RomPicture panels = screen_named(bg, "collectm2.nscr");
        pics[kPicPanel] = ra::crop(panels, 64, 8, 129, 97);
        pics[kPicBanner] = ra::crop(panels, 16, 112, 225, 41);
        const ntr::RomPicture slots = screen_named(bg, "collects1.nscr");
        pics[kPicSlot] = ra::crop(slots, 204, 52, 32, 32);
        pics[kPicSlotOn] = ra::crop(slots, 164, 52, 32, 32);
        pics[kPicRealms] = ra::crop(screen_named(bg, "collectm1.nscr"), 76, 20, 104, 74);
        pics[kPicParchment] =
            ra::crop(screen_named(archive("Screen/Bg/ListBG.bin"), "lists2.nscr"), 0, 16, 256, 175);
        pics[kPicWood] = ra::crop(ra::screen(archive("Screen/Bg/BG_wood_bg.bin")), 0, 0, 128, 64);
    }
    for (const ntr::RomPicture& p : pics) missing_ += p.empty();
    const ra::RomFont font = ra::font(ra::nds_file(rom, "Font/DSZ2_msg.nftr"));
    if (!font.ok() || pics[kPicCloth].empty() || pics[kPicPanel].empty() || pics[kPicSlot].empty()) {
        std::fprintf(stderr, "adventure menu: the ROM's pictures are not there (%d missing, font %s)\n", missing_,
                     font.ok() ? "ok" : "missing");
        return;
    }
    font_h_ = font.cell_h;

    // Pack: pieces, their silhouettes (the icons only), then the font in each scheme. Shelves 1024 wide.
    constexpr int kW = 1024, kGap = 3;
    int x = 0, y = 0, shelf = 0;
    const auto place = [&](int w, int h) {
        // (3 pixels apart: the smooth enlarged atlas's smaller copies (mipmaps) keep neighbours apart)
        if (x + w + kGap > kW) x = 0, y += shelf + kGap, shelf = 0;
        const Piece at{x, y, w, h};
        x += w + kGap, shelf = std::max(shelf, h);
        return at;
    };
    pieces_.assign(kPieces, Piece{});
    for (int i = 0; i < kPics; i++)
        if (!pics[size_t(i)].empty()) pieces_[size_t(i)] = place(pics[size_t(i)].w, pics[size_t(i)].h);
    for (int i = 0; i < kPics; i++)
        if (icon(i) && !pics[size_t(i)].empty()) pieces_[size_t(kSil0 + i)] = place(pics[size_t(i)].w, pics[size_t(i)].h);
    glyphs_.assign(size_t(kSchemes) * 96, Glyph{});
    for (int s = 0; s < kSchemes; s++)
        for (int c = 32; c < 128; c++) {
            const ra::RomFont::Glyph* g = font.find(uint16_t(c));
            if (!g) continue;
            Glyph& out = glyphs_[size_t(s * 96 + c - 32)];
            out.at = place(font.cell_w, font.cell_h);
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
        "whirlwind", "boomerang", "whip", "bow", "bombs", "sand-wand", "bow-of-light", "potion-red", "potion-purple",
        "potion-yellow",
        "spirit-flute", "note-1", "note-2", "note-3", "note-4", "note-5", "letter", "stamp-book", "heart", "rupee-item",
        "tear", "key",
        "realm-1", "realm-2", "realm-3", "realm-4", "realm-5",
        "treasure-1", "treasure-2", "treasure-3", "treasure-4", "treasure-5", "treasure-6", "treasure-7", "treasure-8",
        "treasure-9", "treasure-10", "treasure-11", "treasure-12", "treasure-13", "treasure-14", "treasure-15",
        "treasure-16",
        "tab-collection", "tab-map", "tab-rail-map", "tab-save", "corners", "back", "realms",
        "slot", "slot-on", "panel", "banner", "parchment", "cloth", "fringe", "wood",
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
            s.edge = tiled(i) ? ntr::hd::Edge::Wrap : i < kPicRealms ? ntr::hd::Edge::Clear : ntr::hd::Edge::Repeat;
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

}  // namespace st::showcase
