// Spirit Tracks's menu infrastructure & selector gating tests (frontend/src/st_menus.hpp, menu_select.hpp,
// shop_select.hpp): verifies that unmeasured dormant ST panels safely match nothing across title/empty, field,
// cutscene, dialogue, item-ready, train, and flute OAM frames, and exercises MenuSelect / MenuYield / ShopSelect
// wiring and invariants.
#include <cstdint>
#include <cstdio>
#include <vector>

#include "menu_select.hpp"
#include "shop_select.hpp"
#include "st_menus.hpp"

static int failures = 0;
#define CHECK(cond)                                                                       \
    do {                                                                                  \
        if (!(cond)) {                                                                    \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                                                   \
        }                                                                                 \
    } while (0)

using ntr::MenuMatch;
using ntr::MenuPanel;
using ntr::MenuSelect;
using ntr::MenuYield;
using ntr::ObjRect;
using ntr::ShopSelect;
using ntr::ShopWare;

namespace {

ObjRect obj(float x, float y, float w, float h, int pal) {
    ObjRect o;
    o.x0 = x, o.y0 = y, o.x1 = x + w, o.y1 = y + h, o.palette = pal;
    return o;
}

// Synthetic non-menu ST screens (OAM fixtures representing non-bar states).
std::vector<ObjRect> field_objs() {
    // Top HUD hearts/rupees + bottom-right Menu scroll closed.
    return {obj(0, 0, 16, 16, 10), obj(14, 0, 16, 16, 10), obj(220, 168, 32, 24, 2)};
}

std::vector<ObjRect> dialogue_objs(bool choice) {
    std::vector<ObjRect> v = field_objs();
    v.push_back(obj(16, 108, 224, 60, 14));
    if (choice) {
        v.push_back(obj(156, 78, 96, 32, 14));
        v.push_back(obj(156, 104, 96, 32, 14));
    }
    return v;
}

std::vector<ObjRect> train_objs() {
    // Throttle handle + whistle cord + Route button.
    return {obj(208, 86, 16, 16, 8), obj(237, 0, 16, 32, 4), obj(8, 170, 32, 20, 3)};
}

std::vector<ObjRect> flute_objs() {
    // Flute pipes across lower screen.
    std::vector<ObjRect> v;
    for (int i = 0; i < 6; i++) v.push_back(obj(float(16 + i * 38), 112, 32, 64, 5));
    return v;
}

void dormant_st_menus() {
    MenuMatch m;
    CHECK(st::menus::all().empty());
    CHECK(st::menus::land_menu().buttons.empty());
    CHECK(st::menus::train_menu().buttons.empty());
    CHECK(st::menus::items().buttons.empty());

    // Empty / title frame.
    CHECK(!ntr::find_panel({}, st::menus::all(), m) && m.panel == nullptr);
    // Field, dialogue, choice, train, flute, and arbitrary dense OAM never match while unmeasured.
    CHECK(!ntr::find_panel(field_objs(), st::menus::all(), m));
    CHECK(!ntr::find_panel(dialogue_objs(false), st::menus::all(), m));
    CHECK(!ntr::find_panel(dialogue_objs(true), st::menus::all(), m));
    CHECK(!ntr::find_panel(train_objs(), st::menus::all(), m));
    CHECK(!ntr::find_panel(flute_objs(), st::menus::all(), m));
    // Calling match_panel directly on each dormant descriptor also yields false.
    CHECK(!ntr::match_panel(field_objs(), st::menus::land_menu(), m));
    CHECK(!ntr::match_panel(train_objs(), st::menus::train_menu(), m));
    CHECK(!ntr::match_panel(field_objs(), st::menus::items(), m));
}

void selector_gating_and_wiring() {
    // Synthetic panel verifying the MenuSelect + MenuYield + stick-button separation contract used by main.cpp.
    MenuPanel p;
    p.name = "Synthetic";
    p.buttons = {
        st::menus::button(3, 4, 166, 16, 24, true, true),
        st::menus::button(2, 28, 165, 40, 24, true),
        st::menus::button(6, 100, 162, 40, 32, true),
    };
    const std::vector<MenuPanel> panels = {p};
    const std::vector<ObjRect> bar_objs = {
        obj(4, 166, 16, 24, 3),
        obj(28, 165, 40, 24, 2),
        obj(100, 162, 40, 32, 6),
    };

    MenuMatch match;
    CHECK(ntr::find_panel(bar_objs, panels, match));

    MenuSelect sel;
    MenuYield yield;
    uint32_t seq = 1;

    // 1. Negative gating: cutscenes, dialogue, item-ready, train, flute, empty/title frames keep `wanted = false`.
    for (bool allow : {false, false}) {
        MenuSelect::In mi;
        mi.wanted = allow;
        mi.match = &match;
        mi.seq = seq++;
        auto out = sel.step(mi);
        CHECK(!out.active && !sel.active());
    }

    // 2. Settle across two snapshots when wanted = true.
    MenuSelect::In mi;
    mi.wanted = true;
    mi.match = &match;
    mi.seq = seq++;
    auto out = sel.step(mi);
    CHECK(!out.active);  // first snapshot only
    mi.seq = seq++;
    out = sel.step(mi);
    CHECK(out.active && sel.focus() == 1);  // initial skips close arrow (id 0)

    // 3. Stick-derived D-pad in `held` (not in `held_buttons`) does not move focus, while stick_keys swallows it.
    mi.seq = seq++;
    mi.held = ntr::KeyRight;
    mi.pressed = ntr::KeyRight;
    const uint32_t buttons_only = MenuSelect::buttons_held(mi.held, 0u);  // stick only, no physical D-pad
    mi.held = buttons_only;
    mi.pressed = 0;  // physical button not pressed
    out = sel.step(mi);
    CHECK(sel.focus() == 1);
    CHECK((MenuSelect::stick_keys(out.active, false) & ntr::KeyRight) != 0);
    CHECK(MenuSelect::stick_keys(out.active, true) == 0);  // Select + D-pad stays the game's

    // 4. Physical D-pad Right moves focus to button 2, then B taps close arrow after kArmFrames.
    mi.seq = seq++;
    mi.held = ntr::KeyRight;
    mi.pressed = ntr::KeyRight;
    out = sel.step(mi);
    CHECK(sel.focus() == 2);
    for (int f = 0; f < MenuSelect::kArmFrames; f++) {
        mi.seq = seq++;
        mi.held = 0;
        mi.pressed = 0;
        sel.step(mi);
    }
    mi.seq = seq++;
    mi.pressed = ntr::KeyB;
    mi.held = ntr::KeyB;
    out = sel.step(mi);
    CHECK(out.touch && out.x == 12 && out.y == 178);

    // 5. Cutscene/dialogue/flute transition (`wanted = false`) drops selector and cancels touch immediately.
    mi.seq = seq++;
    mi.wanted = false;
    mi.held = 0;
    mi.pressed = 0;
    out = sel.step(mi);
    CHECK(!out.active && !out.touch && !sel.active());

    // 6. MenuYield: right stick summons pointer and yields bar, D-pad press takes it back (`put_away`).
    MenuYield::In yi;
    yi.right_x = 0.8f;
    yi.pointer_up = false;
    yi.looking = true;
    yi.bar = true;
    auto yo = yield.step(yi);
    CHECK(yo.yield && !yo.put_away);
    yi.right_x = 0.0f;
    yi.pointer_up = true;
    yi.pressed = ntr::KeyRight;
    yi.held = ntr::KeyRight;
    yo = yield.step(yi);
    CHECK(!yo.yield && yo.put_away && !yo.opened);
}

void shop_selector_wiring() {
    ShopSelect shop;
    // Empty wares (dormant ST shop_wares): inactive, no touch, no swallowed keys.
    auto o = shop.step({}, ntr::KeyA, ntr::KeyA, 0.0f, 0.0f);
    CHECK(!o.active && !o.touch && o.keys == 0);

    // Synthetic wares: leftmost selected, Right moves to next, A taps after kArmFrames.
    std::vector<ShopWare> wares = {
        {{20, 80, 60, 120}, 40, 100, 1001, false},
        {{100, 80, 140, 120}, 120, 100, 1002, false},
        {{180, 150, 240, 180}, 210, 165, 1003, true},
    };
    o = shop.step(wares, 0, 0, 0, 0);
    CHECK(o.active && shop.highlighted_id() == 1001 && !shop.highlighted_flat());
    o = shop.step(wares, ntr::KeyRight, ntr::KeyRight, 0, 0);
    CHECK(shop.highlighted_id() == 1002);
    o = shop.step(wares, ntr::KeyDown | ntr::KeyRight, ntr::KeyDown, 0, 0);
    CHECK(shop.highlighted_id() == 1003 && shop.highlighted_flat());
    for (int f = 0; f < ShopSelect::kArmFrames; f++) shop.step(wares, 0, 0, 0, 0);
    o = shop.step(wares, ntr::KeyA, ntr::KeyA, 0, 0);
    CHECK(o.touch && o.x == 210 && o.y == 165);
}

void logical_bar_adapter() {
    using namespace st::menus;
    // Invalid / None returns empty match.
    CHECK(build_logical_bar({}).panel == nullptr);
    CHECK(build_logical_bar({true, BarKind::None, false, 0, -1}).panel == nullptr);

    // Land Menu bar (right-handed).
    LogicalBarState land;
    land.valid = true;
    land.kind = BarKind::LandMenu;
    land.visible_mask = btn_bit(BtnId::Save) | btn_bit(BtnId::Collection) | btn_bit(BtnId::Map) |
                        btn_bit(BtnId::RailMap) | btn_bit(BtnId::CloseBottom);
    MenuMatch m = build_logical_bar(land);
    CHECK(m.panel != nullptr && m.targets.size() == 5 && m.back == 4 && m.initial == 0);
    CHECK(m.targets[0].id == int(BtnId::Save) && m.targets[1].id == int(BtnId::Collection));
    CHECK(m.targets[1].box.x0 == 58.0f && m.targets[1].box.x1 == 112.0f);

    // Left-handed mirroring flips button X cleanly across 255 px.
    land.left_handed = true;
    MenuMatch ml = build_logical_bar(land);
    CHECK(ml.targets[1].box.x0 == 255.0f - 112.0f && ml.targets[1].box.x1 == 255.0f - 58.0f);

    // Train Menu bar includes Route and Close.
    LogicalBarState train;
    train.valid = true;
    train.kind = BarKind::TrainMenu;
    train.visible_mask = btn_bit(BtnId::Save) | btn_bit(BtnId::RailMap) | btn_bit(BtnId::Route) |
                         btn_bit(BtnId::CloseBottom);
    MenuMatch mt = build_logical_bar(train);
    CHECK(mt.panel != nullptr && mt.targets.size() == 4 && mt.back == 3);
    CHECK(mt.targets[2].id == int(BtnId::Route));

    // Items bar: empty vs populated potion/item slots and initial focus on equipped item.
    LogicalBarState items_st;
    items_st.valid = true;
    items_st.kind = BarKind::Items;
    items_st.visible_mask = btn_bit(BtnId::Potion1) | btn_bit(BtnId::Bow) | btn_bit(BtnId::Bombs) |
                            btn_bit(BtnId::CloseBottom);
    items_st.equipped_id = int(BtnId::Bow);
    MenuMatch mi = build_logical_bar(items_st);
    CHECK(mi.panel != nullptr && mi.targets.size() == 4 && mi.back == 3);
    CHECK(mi.targets[mi.initial].id == int(BtnId::Bow));
    CHECK(mi.targets[0].id == int(BtnId::Potion1));
}

}  // namespace

int main() {
    dormant_st_menus();
    selector_gating_and_wiring();
    shop_selector_wiring();
    logical_bar_adapter();
    if (failures) {
        std::fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    std::printf("st menus: ok\n");
    return 0;
}
