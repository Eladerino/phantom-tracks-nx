// Spirit Tracks Adventure Menu Showcase / Collection panel renderer (st_showcase_draw.hpp).
#include "st_showcase_draw.hpp"

#include <algorithm>
#include <cstdio>
#include <string>

#include "gl_present.hpp"

namespace st::showcase {

namespace {

// Warm wood-and-parchment palette matching PH's Adventure Menu screenshots.
constexpr uint32_t kBackdrop = 0xAA000000u;
constexpr uint32_t kWoodDark = 0xFF4B321Cu;
constexpr uint32_t kWood = 0xFF734F2Eu;
constexpr uint32_t kParchment = 0xFFD8B880u;
constexpr uint32_t kParchmentIn = 0xFFC5A164u;
constexpr uint32_t kBorder = 0xFF8C6234u;
constexpr uint32_t kTabTeal = 0xFFBEE6ECu;
constexpr uint32_t kTabTealEdge = 0xFF5FA8B4u;
constexpr uint32_t kTabBrown = 0xFFAD8248u;
constexpr uint32_t kGoldFrame = 0xFFE3B954u;
constexpr uint32_t kGoldFill = 0xFFB8882Cu;
constexpr uint32_t kSlotEmpty = 0xFF9C763Du;
constexpr uint32_t kSlotSelected = 0xFFFF8C24u;
constexpr uint32_t kInk = 0xFF2E1E0Eu;
constexpr uint32_t kInkDim = 0xFF6B5233u;
constexpr uint32_t kNavy = 0xFF121E6Eu;
constexpr uint32_t kCream = 0xFFFCF6E4u;
constexpr uint32_t kRedBack = 0xFFB83A2Au;
constexpr uint32_t kHeartRed = 0xFFD63838u;
constexpr uint32_t kRupeeGreen = 0xFF2E9E4Cu;
constexpr uint32_t kBanner = 0xFFE9C97Au;
constexpr uint32_t kFooter = 0xFF5B3D22u;
constexpr uint32_t kRowBg = 0xFFB48C50u;
constexpr uint32_t kRowOn = 0xFFE8C87Cu;
constexpr uint32_t kSongOff = 0xFF8B6C40u;
constexpr uint32_t kSongOn = 0xFF2C7F68u;
constexpr uint32_t kBtnBg = 0xFF3E6F94u;
constexpr uint32_t kBtnOff = 0xFF7D6B52u;

struct Painter {
    ntr::GlPresenter& gl;
    Fit f;

    ntr::Rect r(float x, float y, float w, float h) const {
        return {float(f.x) + x * f.scale, float(f.y) + y * f.scale, w * f.scale, h * f.scale};
    }
    void fill(float x, float y, float w, float h, uint32_t c) const { gl.fill(r(x, y, w, h), c); }
    void round(float x, float y, float w, float h, float rad, uint32_t c, float border = 0) const {
        gl.round_rect(r(x, y, w, h), rad * f.scale, c, border * f.scale);
    }
    // Text: align 0 left, 1 center, 2 right; cy is vertical center in canvas coordinates.
    float text(float x, float cy, float px, const std::string& s, uint32_t c, int align = 0) const {
        return gl.ui_text(float(f.x) + x * f.scale, float(f.y) + cy * f.scale, std::max(8.0f, px * f.scale), s, c,
                          align);
    }
};

void draw_chrome(const Painter& p, const Menu& menu, int w, int h) {
    // Dim the paused game behind the panel.
    p.gl.fill({0, 0, float(w), float(h)}, kBackdrop);

    // Outer wooden frame and stitched parchment body.
    p.round(14, 34, kCanvasW - 28, kCanvasH - 76, 8, kWoodDark);
    p.round(18, 38, kCanvasW - 36, kCanvasH - 84, 6, kParchment);
    p.round(24, 44, kCanvasW - 48, kCanvasH - 96, 4, kBorder, 1.5f);

    // Tab bar (Items | Collection | Map | Rail Map | Save).
    p.text(44, 18, 12, "[L]", kCream, 1);
    for (int t = 0; t < int(Tab::Count); t++) {
        const Box b = tab_box(t);
        const bool active = t == int(menu.tab());
        p.round(float(b.x), float(b.y), float(b.w), float(b.h), 6, active ? kTabTeal : kTabBrown);
        p.round(float(b.x), float(b.y), float(b.w), float(b.h), 6, active ? kTabTealEdge : kWoodDark, 1.5f);
        p.text(float(b.x + b.w / 2), float(b.y + b.h / 2), 11, tab_name(Tab(t)), active ? kNavy : kCream, 1);
    }
    p.text(kCanvasW - 44, 18, 12, "[R]", kCream, 1);

    // Red back arrow (bottom left).
    const Box back = back_box();
    p.round(float(back.x), float(back.y), float(back.w), float(back.h), 5, kRedBack);
    p.round(float(back.x), float(back.y), float(back.w), float(back.h), 5, kWoodDark, 1.5f);
    p.text(float(back.x + back.w / 2), float(back.y + back.h / 2), 13, "<", kCream, 1);

    // Footer hint bar.
    p.round(352, 324, 274, 26, 4, kFooter);
    p.round(352, 324, 274, 26, 4, kGoldFrame, 1.2f);
    const char* hint = menu.tab() == Tab::Items        ? "A Equip  L/R Tabs  B Close"
                       : menu.tab() == Tab::Collection ? "A Play Song  L/R Tabs  B Close"
                                                       : "A Open  L/R Tabs  B Close";
    p.text(489, 337, 10, hint, kCream, 1);
}

void draw_items(const Painter& p, const Menu& menu, const Inventory& inv) {
    // Left panel: field items + potions.
    p.round(34, 54, 240, 244, 5, kParchmentIn);
    p.round(34, 54, 240, 244, 5, kBorder, 1.5f);
    p.text(46, 70, 12, "Items", kInk, 0);

    char rupee_buf[32];
    std::snprintf(rupee_buf, sizeof rupee_buf, "%d", inv.rupees);
    p.round(202, 59, 60, 20, 4, kWoodDark);
    p.text(210, 69, 10, "R", kRupeeGreen, 0);
    p.text(254, 69, 10, rupee_buf, kCream, 2);

    p.text(46, 198, 12, "Potions", kInk, 0);

    for (int s = 0; s < kSlots; s++) {
        const Box b = slot_box(s);
        const bool sel = menu.cursor() == s;
        const bool is_item = s < kItemCount;
        const bool owned = is_item ? inv.has_item(kItemSlots[size_t(s)]) : inv.potions[size_t(s - kItemCount)] != 0;
        const bool eq = is_item && owned && inv.equipped == kItemSlots[size_t(s)];

        p.round(float(b.x), float(b.y), float(b.w), float(b.h), 5, owned ? kGoldFill : kSlotEmpty);
        p.round(float(b.x), float(b.y), float(b.w), float(b.h), 5, sel ? kSlotSelected : kGoldFrame, sel ? 2.5f : 1.5f);

        const char* tag = "";
        if (is_item) {
            static const char* const kShort[kItemCount] = {"WH", "BM", "WP", "BW", "BB", "SW"};
            tag = kShort[s];
        } else {
            tag = owned ? "P" : "-";
        }
        p.text(float(b.x + b.w / 2), float(b.y + b.h / 2 - (eq ? 5 : 0)), 11, tag, owned ? kCream : kInkDim, 1);
        if (eq) p.text(float(b.x + b.w / 2), float(b.y + b.h - 8), 8, "EQ", kGoldFrame, 1);
    }

    // Right panel: selected item details.
    p.round(290, 54, 316, 244, 5, kParchmentIn);
    p.round(290, 54, 316, 244, 5, kBorder, 1.5f);

    const int cur = menu.cursor();
    if (cur < kItemCount) {
        const int id = kItemSlots[size_t(cur)];
        const bool owned = inv.has_item(id);
        p.round(316, 114, 264, 28, 4, kBanner);
        p.round(316, 114, 264, 28, 4, kBorder, 1.2f);
        p.text(448, 128, 13, owned ? item_name(id) : "???", kInk, 1);

        if (owned) {
            const std::string desc = item_text(id);
            const size_t nl = desc.find('\n');
            if (nl == std::string::npos) {
                p.text(448, 174, 11, desc, kInk, 1);
            } else {
                p.text(448, 166, 11, desc.substr(0, nl), kInk, 1);
                p.text(448, 184, 11, desc.substr(nl + 1), kInk, 1);
            }
            if (id == kBow || id == kBombs) {
                char ammo_buf[32];
                std::snprintf(ammo_buf, sizeof ammo_buf, id == kBow ? "Arrows: %d" : "Bombs: %d",
                              id == kBow ? inv.arrows : inv.bombs);
                p.text(448, 224, 11, ammo_buf, kNavy, 1);
            }
            p.text(448, 266, 10, inv.equipped == id ? "Currently equipped" : "Press A or tap again to equip",
                   kInkDim, 1);
        } else {
            p.text(448, 176, 11, "Not found yet.", kInkDim, 1);
        }
    } else {
        const int pidx = cur - kItemCount;
        const int pot = inv.potions[size_t(pidx)];
        p.round(316, 114, 264, 28, 4, kBanner);
        p.round(316, 114, 264, 28, 4, kBorder, 1.2f);
        p.text(448, 128, 13, pot ? "Potion" : "Empty Bottle", kInk, 1);
        p.text(448, 176, 11, pot ? "Restores health when used." : "No potion stored.", kInkDim, 1);
    }
}

void draw_collection(const Painter& p, const Menu& menu, const Inventory& inv, const Scene& scene) {
    // Left panel: verified ST progress showcase.
    p.round(34, 54, 300, 244, 5, kParchmentIn);
    p.round(34, 54, 300, 244, 5, kBorder, 1.5f);
    p.text(48, 72, 12, "Collection", kInk, 0);
    if (!scene.place.empty()) p.text(320, 72, 9, scene.place, kInkDim, 2);

    char buf[64];
    std::snprintf(buf, sizeof buf, "Hearts: %d / %d", inv.hearts / 4, inv.max_hearts / 4);
    p.text(48, 102, 11, buf, kHeartRed, 0);

    std::snprintf(buf, sizeof buf, "Rupees: %d", inv.rupees);
    p.text(200, 102, 11, buf, kRupeeGreen, 0);

    std::snprintf(buf, sizeof buf, "Stamps: %d / %d", inv.stamp_count(), kTotalStamps);
    p.text(48, 130, 11, buf, kInk, 0);

    std::snprintf(buf, sizeof buf, "Tears of Light: %d", inv.tears);
    p.text(200, 130, 11, buf, kInk, 0);

    std::snprintf(buf, sizeof buf, "Small Keys: %d", inv.small_keys);
    p.text(48, 158, 11, buf, kInk, 0);

    std::snprintf(buf, sizeof buf, "Letters Read: %d", inv.letter_count());
    p.text(200, 158, 11, buf, kInk, 0);

    std::snprintf(buf, sizeof buf, "Track Flags: %d", inv.have_tracks ? inv.track_bits() : 0);
    p.text(48, 186, 11, buf, kInk, 0);

    // Pending verified ST offsets (drop in once confirmed via dev flag diff).
    p.round(46, 210, 276, 74, 4, kRowBg);
    p.round(46, 210, 276, 74, 4, kBorder, 1.0f);
    std::snprintf(buf, sizeof buf, "Treasures:   %s",
                  inv.treasures_verified ? std::to_string(inv.treasures_found).c_str() : "pending offset");
    p.text(58, 228, 10, buf, inv.treasures_verified ? kInk : kInkDim, 0);
    std::snprintf(buf, sizeof buf, "Force Gems:  %s",
                  inv.force_gems_verified ? std::to_string(inv.force_gems_found).c_str() : "pending offset");
    p.text(58, 248, 10, buf, inv.force_gems_verified ? kInk : kInkDim, 0);
    std::snprintf(buf, sizeof buf, "Train Parts: %s",
                  inv.train_parts_verified ? std::to_string(inv.train_parts_found).c_str() : "pending offset");
    p.text(58, 268, 10, buf, inv.train_parts_verified ? kInk : kInkDim, 0);

    // Right panel: selectable Spirit Flute songs (A / double-tap queues PendingSong).
    p.round(344, 54, 262, 244, 5, kParchmentIn);
    p.round(344, 54, 262, 244, 5, kBorder, 1.5f);
    std::snprintf(buf, sizeof buf, "Spirit Flute (%d/%d)", inv.song_count(), kTotalSongs);
    p.text(358, 72, 12, buf, kInk, 0);

    for (int i = 0; i < kTotalSongs; i++) {
        const Box b = song_box(i);
        const bool sel = menu.cursor() == i;
        const bool learned = inv.has_song(i);
        p.round(float(b.x), float(b.y), float(b.w), float(b.h), 4, sel ? kRowOn : kRowBg);
        p.round(float(b.x), float(b.y), float(b.w), float(b.h), 4, sel ? kSlotSelected : kBorder, sel ? 2.0f : 1.0f);
        p.round(float(b.x + 6), float(b.y + 6), 12, 12, 6, learned ? kSongOn : kSongOff);
        p.text(float(b.x + 24), float(b.y + b.h / 2), 10, learned ? song_name(i) : "???", learned ? kInk : kInkDim,
               0);
    }

    p.text(475, 256, 9, "Press A or tap again on a learned song.", kInkDim, 1);
    p.text(475, 272, 9, "Plays automatically when Flute opens.", kInkDim, 1);
}

void draw_action_tab(const Painter& p, Tab tab, const char* title, const char* subtitle, const char* btn_label,
                     bool enabled) {
    p.round(80, 74, 480, 210, 6, kParchmentIn);
    p.round(80, 74, 480, 210, 6, kBorder, 1.5f);
    p.text(320, 122, 16, title, kInk, 1);
    p.text(320, 158, 11, subtitle, kInkDim, 1);
    const Box b = button_box(tab, 0);
    p.round(float(b.x), float(b.y), float(b.w), float(b.h), 5, enabled ? kBtnBg : kBtnOff);
    p.round(float(b.x), float(b.y), float(b.w), float(b.h), 5, kWoodDark, 1.5f);
    p.text(float(b.x + b.w / 2), float(b.y + b.h / 2), 11, btn_label, kCream, 1);
}

}  // namespace

void draw(ntr::GlPresenter& gl, const Menu& menu, const Inventory& inv, const Scene& scene, int w, int h) {
    if (!menu.is_open() || w <= 0 || h <= 0) return;
    const Painter p{gl, fit(w, h)};
    draw_chrome(p, menu, w, h);
    switch (menu.tab()) {
        case Tab::Items: draw_items(p, menu, inv); break;
        case Tab::Collection: draw_collection(p, menu, inv, scene); break;
        case Tab::Map:
            draw_action_tab(p, Tab::Map, "Map", "Open the game's floor map.", "Open Map", true);
            break;
        case Tab::RailMap:
            draw_action_tab(p, Tab::RailMap, "Rail Map",
                            scene.on_train ? "Open the Spirit Tracks rail map." : "Available while riding the train.",
                            "Open Rail Map", scene.on_train);
            break;
        case Tab::Saves:
            draw_action_tab(p, Tab::Saves, "Save", "Open the game's save prompt.", "Open Save", true);
            break;
        default: break;
    }
}

}  // namespace st::showcase
