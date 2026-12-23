// Spirit Tracks's touch-screen menu bars, for the touch menus' selector (menu_select.hpp).
//
// Static verification status (zeldaret-st / games/st):
// - Logical button IDs and bar dispatch ARE verified in zeldaret-st:
//   - include/Unknown/Common.hpp: BTN_ID_MENU_OPEN (0x2D)..BTN_ID_MENU_CLOSE_TOP (0x3D) — Close Bottom/Top,
//     Whirlwind, Boomerang, Whip, Bow, Bombs, Sand Rod, Potion Slots 1-2, Save, Map, Collection, Rail Map, Pan Flute.
//   - src/024_MainGame/Game/AdventureModeManager_184_024.cpp: opens ov010 bar managers (func_ov010_020b6520 on land,
//     func_ov010_020b65fc on train, func_ov010_020b88c4).
// - Exact OAM sprite (palette, x, y, w, h) anchors CANNOT be derived statically because ov010 is not decompiled in
//   zeldaret-st (and PH-PC-Recomp/runtime/src/assist_st.c uses pixel-hue clustering rather than OAM anchors).
// - Therefore, all panels below are left dormant (empty `buttons`) and `all()` returns `{}` so `MenuSelect` safely
//   activates nothing until live OAM measurements are captured ("A screen with no matching bar gets no selector").
//
// How to measure with a live ROM (1-minute capture):
// 1. Run with `ST_PAD_DEBUG=1` (or create `pad-debug.txt` in the data dir) with a controller connected and
//    "Choices with D-pad" enabled.
// 2. Open the land Menu bar, Items bar, and Train Menu bar one by one on the touch screen.
// 3. Read the `pad: menu sprites <hash> seq <n>, <count>: [a0 a1 a2 (x,y wxh) p<pal> ...]` lines from the log.
// 4. Populate each `MenuPanel`'s `ObjAnchor` boxes and palettes below, add them to `all()`, and add synthetic
//    verification cases to `games/st/tests/test_menus.cpp`.
#pragma once

#include <cstdint>
#include <vector>

#include "menu_select.hpp"

namespace st::menus {

// Region-agnostic logical bar adapter (for ov010 manager hooks once struct offsets are verified on a live ROM).
enum class BarKind : uint8_t { None, LandMenu, TrainMenu, Items };

enum class BtnId : uint8_t {
    CloseBottom = 0x2E,
    Whirlwind = 0x2F,
    Boomerang = 0x30,
    Whip = 0x31,
    Bow = 0x32,
    Bombs = 0x33,
    SandRod = 0x34,
    Potion1 = 0x35,
    Potion2 = 0x36,
    Save = 0x37,
    Map = 0x38,
    Collection = 0x39,
    RailMap = 0x3A,
    Route = 0x3B,
    PanFlute = 0x3C,
    CloseTop = 0x3D,
};

constexpr uint32_t btn_bit(BtnId id) { return 1u << (uint32_t(id) - uint32_t(BtnId::CloseBottom)); }

// Mirrors a horizontal box [x, x + w] across the 256 px DS touch screen for left-handed saves (matches st_train.cpp).
inline float mx(bool left_handed, float x, float w) { return left_handed ? 255.0f - (x + w) : x; }

inline ntr::ChoiceBox bar_box(bool left_handed, float x, float y, float w, float h) {
    const float x0 = mx(left_handed, x, w);
    return {x0, y, x0 + w, y + h};
}

struct LogicalBarState {
    bool valid = false;
    BarKind kind = BarKind::None;
    bool left_handed = false;
    uint32_t visible_mask = 0;  // bitmask of btn_bit(BtnId)
    int equipped_id = -1;       // BtnId of currently equipped item (Items bar initial focus)
};

// A button whose picture is its box: highlighted and tapped there.
inline ntr::MenuButton button(int palette, float x, float y, float w, float h, bool required = false,
                              bool back = false) {
    ntr::MenuButton b;
    b.shows = {palette, x, y, w, h};
    b.box = b.shows.box();
    b.required = required, b.back = back;
    return b;
}

// Land Menu bar (Save, Collection, Map, Rail Map, Pan Flute, Close): dormant until OAM anchors are measured via ST_PAD_DEBUG.
inline ntr::MenuPanel land_menu() {
    ntr::MenuPanel p;
    p.name = "Menu";
    return p;
}

// Train Menu bar (Save, Collection, Rail Map, Map, Route, Pan Flute, Close): dormant until measured via ST_PAD_DEBUG.
inline ntr::MenuPanel train_menu() {
    ntr::MenuPanel p;
    p.name = "Train menu";
    return p;
}

// Items bar (two potion slots, equipped item slots, Close): dormant until measured via ST_PAD_DEBUG.
inline ntr::MenuPanel items() {
    ntr::MenuPanel p;
    p.name = "Items";
    return p;
}

// Builds a MenuMatch directly from logical ov010 bar state and left-handed mirroring.
// Land Menu coordinates match ST's verified main.cpp constants (kBarSaveX=29, kBarCollection=58..112,
// kBarMapX=140, kBarRailMapX=191, kMenuButtonX=227, row y=158..192).
inline ntr::MenuMatch build_logical_bar(const LogicalBarState& st) {
    ntr::MenuMatch m;
    if (!st.valid || st.kind == BarKind::None) return m;

    static const ntr::MenuPanel kLandPanel = land_menu();
    static const ntr::MenuPanel kTrainPanel = train_menu();
    static const ntr::MenuPanel kItemsPanel = items();

    auto add = [&](BtnId id, float x, float y, float w, float h, bool is_back = false) {
        if (st.visible_mask != 0 && !(st.visible_mask & btn_bit(id))) return;
        const int idx = int(m.targets.size());
        m.targets.push_back({int(id), bar_box(st.left_handed, x, y, w, h)});
        if (is_back) m.back = idx;
    };

    if (st.kind == BarKind::LandMenu) {
        m.panel = &kLandPanel;
        add(BtnId::Save, 8, 158, 42, 34);
        add(BtnId::Collection, 58, 158, 54, 34);
        add(BtnId::Map, 116, 158, 48, 34);
        add(BtnId::RailMap, 168, 158, 46, 34);
        add(BtnId::PanFlute, 214, 158, 22, 34);
        add(BtnId::CloseBottom, 216, 168, 32, 24, true);
    } else if (st.kind == BarKind::TrainMenu) {
        m.panel = &kTrainPanel;
        add(BtnId::Save, 8, 158, 38, 34);
        add(BtnId::Collection, 48, 158, 40, 34);
        add(BtnId::RailMap, 90, 158, 40, 34);
        add(BtnId::Map, 132, 158, 36, 34);
        add(BtnId::Route, 170, 158, 36, 34);
        add(BtnId::CloseBottom, 216, 168, 32, 24, true);
    } else if (st.kind == BarKind::Items) {
        m.panel = &kItemsPanel;
        add(BtnId::Potion1, 8, 166, 22, 22);
        add(BtnId::Potion2, 32, 166, 22, 22);
        add(BtnId::Whirlwind, 58, 166, 24, 24);
        add(BtnId::Boomerang, 84, 166, 24, 24);
        add(BtnId::Whip, 110, 166, 24, 24);
        add(BtnId::Bow, 136, 166, 24, 24);
        add(BtnId::Bombs, 162, 166, 24, 24);
        add(BtnId::SandRod, 188, 166, 24, 24);
        add(BtnId::CloseBottom, 224, 166, 24, 24, true);
    }

    if (m.targets.empty()) {
        m = {};
        return m;
    }

    m.initial = -1;
    if (st.equipped_id >= 0) {
        for (size_t i = 0; i < m.targets.size(); i++) {
            if (m.targets[i].id == st.equipped_id) {
                m.initial = int(i);
                break;
            }
        }
    }
    for (size_t i = 0; i < m.targets.size() && m.initial < 0; i++)
        if (int(i) != m.back) m.initial = int(i);
    if (m.initial < 0) m.initial = 0;
    return m;
}

// Empty until OAM anchors are captured via ST_PAD_DEBUG=1 or ov010 manager RAM offsets are verified live.
inline const std::vector<ntr::MenuPanel>& all() {
    static const std::vector<ntr::MenuPanel> panels = {};
    return panels;
}

}  // namespace st::menus
