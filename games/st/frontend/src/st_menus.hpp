// Spirit Tracks's touch-screen menu bars, for the touch menus' selector (menu_select.hpp).
//
// Spirit Tracks draws its bars on a background, not with sprites, so a bar cannot be told by its picture in OAM as
// Phantom Hourglass's are. The game's own bar object is read instead: overlay 10 (ov010) has one for the land bar and
// one for the train's, at fixed places, each with a list of its buttons. A button holds its id, the box the game
// itself hit-tests a touch against, and whether it is there and can be used (an item not found yet, and the Map
// greyed in the Tower of Spirits, are not). So the boxes are the game's for either hand - the left-handed bar is not the
// right-handed one mirrored: its icons keep their order.
//
// Read from the USA release running (land and train, right- and left-handed). The other releases have ov010
// elsewhere, and nothing here is checked on them: usable() is false there, and the pointer and the mouse play their
// bars as before.
//   land:  one panel of two rows. Above: two potions, Whirlwind, Boomerang, Whip, Bow, Bombs, Sand Rod, Spirit
//          Flute. Below: Save, Collection, Map, Rail Map, the close arrow. The Menu button, on top, closes it too.
//   train: Save, Collection, Map, Rail Map, the close arrow, and the Menu button. (Route is not on the bar.)
#pragma once

#include <cstdint>
#include <string>

#include "menu_select.hpp"

namespace st::menus {

// The ids of the bars' buttons (zeldaret/st include/Unknown/Common.hpp BTN_ID_*; each seen in the running game's lists).
enum BtnId : int {
    kCloseBottom = 0x2F,
    kWhirlwind = 0x30,  // the items: in the order of the game's ItemFlag (st_aim.hpp)
    kBoomerang = 0x31,
    kWhip = 0x32,
    kBow = 0x33,
    kBombs = 0x34,
    kSandRod = 0x35,
    kPotion1 = 0x36,
    kPotion2 = 0x37,
    kSave = 0x38,
    kMap = 0x39,
    kCollection = 0x3A,
    kRailMap = 0x3B,
    kFlute = 0x3C,
    kCloseTop = 0x3D,  // the Menu button, while the bar is open
};

// Where ov010 has its two bars, and the vtable each holds at + 0 while it exists (the USA release).
struct Bars {
    uint32_t land = 0x020B929C, land_vtable = 0x020B8D70;
    uint32_t train = 0x020B8E6C, train_vtable = 0x020B8D30;
};
inline bool usable(const std::string& game_code, int revision) { return game_code == "BKIE" && revision == 0; }

constexpr int kUiMenuBar = 6;  // the touch-screen UI (st::ui_mode) while a bar is open and at rest (-1: it slides)

// A bar is on its way in: no UI is shown, and the next one is the bar (+ 8 of the UI's state; `state` is where the
// game keeps the pointer to it, st::mode_addresses().ui).
template <typename Peek>
bool opening(const Peek& peek32, uint32_t state, int ui) {
    return ui == -1 && int(peek32(peek32(state) + 8)) == kUiMenuBar;
}

// The two panels, to tell them apart: their buttons are the game's, read each frame.
inline const ntr::MenuPanel& land_panel() {
    static const ntr::MenuPanel p = [] { ntr::MenuPanel q; q.name = "Menu"; return q; }();
    return p;
}
inline const ntr::MenuPanel& train_panel() {
    static const ntr::MenuPanel p = [] { ntr::MenuPanel q; q.name = "Train menu"; return q; }();
    return p;
}

// The bar open now, its buttons in `out` (each target's id its BtnId): false, and nothing in `out`, if none is, or if
// the memory does not read as one (never a guess). `ui`: st::ui_mode; `equipped`: the item in hand (ItemFlag, -1
// none), where the highlight starts; without one, on Save. The Menu button is left out: B and the close arrow do the
// same, and the mouse still clicks it.
template <typename Peek>
bool read_bar(const Peek& peek32, int ui, int equipped, ntr::MenuMatch& out, const Bars& bars = {}) {
    out = {};
    if (ui != kUiMenuBar) return false;
    // (a bar that is not the open one is not there: its memory is whatever was left in it)
    const bool land = peek32(bars.land) == bars.land_vtable, train = peek32(bars.train) == bars.train_vtable;
    if (land == train) return false;
    const uint32_t end = (land ? bars.land : bars.train) + 0x10;  // the list's own node: it goes round to it
    const auto in_ram = [](uint32_t a) { return a >= 0x02000000u && a < 0x02400000u && (a & 3u) == 0; };
    constexpr int kMost = 32;  // (17 at most)
    ntr::MenuMatch m;
    uint32_t node = peek32(end);
    for (int i = 0; node != end; i++) {
        if (i >= kMost || !in_ram(node)) return false;
        const uint32_t b = node - 4;  // a button: its list node is at + 4
        const int id = int(peek32(b + 0x10));
        const uint32_t at = peek32(b + 0x18), size = peek32(b + 0x1C), flags = peek32(b + 0x28);
        node = peek32(node);
        const bool enabled = flags >> 16 & 0xFF, visible = flags >> 24 & 0xFF;
        if (!enabled || !visible || id < kCloseBottom || id >= kCloseTop) continue;
        const float x = float(int16_t(at)), y = float(int16_t(at >> 16));
        const float w = float(int16_t(size)), h = float(int16_t(size >> 16));
        if (w <= 0 || h <= 0 || x + w <= 0 || x >= 256 || y + h <= 0 || y >= 192) return false;
        if (id == kCloseBottom) m.back = int(m.targets.size());
        m.targets.push_back({id, {x, y, x + w, y + h}});
    }
    if (m.targets.empty()) return false;
    const auto find = [&](int id) {
        for (size_t i = 0; i < m.targets.size(); i++)
            if (m.targets[i].id == id) return int(i);
        return -1;
    };
    int first = land && equipped >= 0 && equipped <= kSandRod - kWhirlwind ? find(kWhirlwind + equipped) : -1;
    if (first < 0) first = find(kSave);
    m.initial = std::max(0, first);
    m.panel = land ? &land_panel() : &train_panel();
    out = m;
    return true;
}

}  // namespace st::menus
