// Spirit Tracks's menu bars (frontend/src/st_menus.hpp): the bar read from the game's own list of buttons, against the
// lists the running game had (USA; land and train, right- and left-handed), memory that is no bar taken for none, and
// every button reached with the D-pad. And the selector's wiring as the main loop has it (menu_select.hpp,
// shop_select.hpp).
#include <cstdint>
#include <cstdio>
#include <map>
#include <set>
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

struct Btn {
    int id, x, y, w, h;
    bool enabled = true, visible = true;
};
using namespace st::menus;

// The lists as the game had them, a save with every item (the Map: greyed there, in the Tower of Spirits).
const std::vector<Btn> kLandRight = {
    {kPotion1, 9, 134, 18, 23},   {kPotion2, 30, 134, 19, 24},  {kWhirlwind, 53, 134, 25, 24}, {kBoomerang, 80, 134, 25, 24},
    {kWhip, 108, 134, 25, 24},    {kBow, 136, 134, 26, 24},     {kBombs, 165, 134, 25, 24},    {kSandRod, 193, 134, 25, 24},
    {kFlute, 221, 134, 25, 24},   {kSave, 9, 162, 40, 25},      {kCollection, 69, 161, 36, 29}, {kMap, 122, 163, 36, 29},
    {kRailMap, 172, 162, 37, 29}, {kCloseBottom, 224, 164, 30, 27}, {kCloseTop, 199, 103, 56, 26}};
const std::vector<Btn> kLandLeft = {
    {kWhirlwind, 12, 134, 25, 24}, {kBoomerang, 38, 134, 25, 24}, {kWhip, 67, 134, 25, 24},  {kBow, 95, 134, 26, 24},
    {kBombs, 123, 134, 25, 24},    {kSandRod, 151, 134, 25, 24},  {kFlute, 179, 134, 25, 24}, {kPotion1, 208, 134, 20, 23},
    {kCollection, 42, 161, 36, 29}, {kMap, 95, 163, 36, 29},      {kRailMap, 146, 162, 37, 29}, {kSave, 206, 163, 40, 25},
    {kCloseBottom, 4, 163, 28, 25}, {kCloseTop, -1, 103, 56, 26}};
const std::vector<Btn> kTrainRight = {{kSave, 7, 163, 40, 25},     {kCollection, 64, 163, 36, 29}, {kMap, 116, 163, 36, 29},
                                      {kRailMap, 165, 163, 37, 29}, {kCloseBottom, 220, 163, 30, 27},
                                      {kCloseTop, 199, 131, 56, 26}};
const std::vector<Btn> kTrainLeft = {{kCollection, 48, 163, 36, 29}, {kMap, 100, 163, 36, 29}, {kRailMap, 149, 163, 37, 29},
                                     {kSave, 209, 164, 40, 25},      {kCloseBottom, 7, 166, 31, 22},
                                     {kCloseTop, 0, 131, 56, 26}};

// The game's memory with one bar in it.
struct Ram {
    std::map<uint32_t, uint32_t> m;
    uint32_t operator()(uint32_t a) const {
        const auto i = m.find(a);
        return i == m.end() ? 0u : i->second;
    }
};
constexpr uint32_t kButtons = 0x022C3000;
Ram ram(bool land, const std::vector<Btn>& v) {
    Ram r;
    const Bars b;
    const uint32_t bar = land ? b.land : b.train, end = bar + 0x10;
    r.m[bar] = land ? b.land_vtable : b.train_vtable;
    uint32_t at = end;
    for (size_t i = 0; i < v.size(); i++) {
        const uint32_t p = kButtons + uint32_t(i) * 0x40;
        r.m[at] = p + 4, at = p + 4;
        r.m[p + 0x10] = uint32_t(v[i].id);
        r.m[p + 0x18] = uint32_t(uint16_t(v[i].x)) | uint32_t(uint16_t(v[i].y)) << 16;
        r.m[p + 0x1C] = uint32_t(uint16_t(v[i].w)) | uint32_t(uint16_t(v[i].h)) << 16;
        r.m[p + 0x28] = (v[i].enabled ? 1u << 16 : 0u) | (v[i].visible ? 1u << 24 : 0u);
    }
    r.m[at] = end;
    return r;
}
const ntr::MenuTarget* target(const MenuMatch& m, int id) {
    for (const ntr::MenuTarget& t : m.targets)
        if (t.id == id) return &t;
    return nullptr;
}

void bars_read() {
    const struct {
        const std::vector<Btn>& v;
        bool land;
    } cases[] = {{kLandRight, true}, {kLandLeft, true}, {kTrainRight, false}, {kTrainLeft, false}};
    for (const auto& c : cases) {
        MenuMatch m;
        CHECK(read_bar(ram(c.land, c.v), 6, -1, m));
        CHECK(m.panel == (c.land ? &land_panel() : &train_panel()));
        CHECK(m.targets.size() == c.v.size() - 1 && !target(m, kCloseTop));  // (all but the Menu button)
        for (const Btn& b : c.v) {
            const ntr::MenuTarget* t = target(m, b.id);
            if (b.id == kCloseTop) continue;
            CHECK(t && t->box.x0 == float(b.x) && t->box.y0 == float(b.y) && t->box.w() == float(b.w) &&
                  t->box.h() == float(b.h));
        }
        CHECK(m.back >= 0 && m.targets[size_t(m.back)].id == kCloseBottom);
        CHECK(m.targets[size_t(m.initial)].id == kSave);  // (nothing in hand)

        // Every button is reached with the D-pad from the one the highlight starts on.
        std::set<int> seen = {m.initial};
        std::vector<int> todo = {m.initial};
        while (!todo.empty()) {
            const int at = todo.back();
            todo.pop_back();
            for (const auto& d : {std::pair{-1, 0}, {1, 0}, {0, -1}, {0, 1}})
                if (const int n = ntr::menu_neighbour(m.targets, at, d.first, d.second); n >= 0 && seen.insert(n).second)
                    todo.push_back(n);
        }
        CHECK(seen.size() == m.targets.size());
    }
    // The item in hand is where the highlight starts, on land; the train has none.
    MenuMatch m;
    CHECK(read_bar(ram(true, kLandRight), 6, 3, m) && m.targets[size_t(m.initial)].id == kBow);
    CHECK(read_bar(ram(true, kLandLeft), 6, 5, m) && m.targets[size_t(m.initial)].id == kSandRod);
    CHECK(read_bar(ram(true, kLandRight), 6, 99, m) && m.targets[size_t(m.initial)].id == kSave);
    CHECK(read_bar(ram(false, kTrainRight), 6, 3, m) && m.targets[size_t(m.initial)].id == kSave);
    // The Map greyed: Right from the Collection is the Rail Map, not an item of the row above; and back.
    for (const auto* list : {&kLandRight, &kLandLeft}) {
        std::vector<Btn> g = *list;
        for (Btn& b : g) b.enabled = b.id != kMap;
        CHECK(read_bar(ram(true, g), 6, -1, m) && !target(m, kMap));
        const auto at = [&](int id) { return int(target(m, id) - m.targets.data()); };
        CHECK(ntr::menu_neighbour(m.targets, at(kCollection), 1, 0) == at(kRailMap));
        CHECK(ntr::menu_neighbour(m.targets, at(kRailMap), -1, 0) == at(kCollection));
    }
    // Items not found yet, and a greyed Map, are no buttons; nor is one of only the two flags.
    std::vector<Btn> v = kLandRight;
    for (Btn& b : v) {
        if (b.id <= kPotion2 && b.id >= kWhirlwind) b.enabled = b.visible = false;
        if (b.id == kMap) b.enabled = false;
        if (b.id == kFlute) b.visible = false;
    }
    CHECK(read_bar(ram(true, v), 6, 3, m) && m.targets.size() == 4);
    CHECK(!target(m, kBow) && !target(m, kMap) && !target(m, kFlute) && m.targets[size_t(m.initial)].id == kSave);
}

void no_bar() {
    MenuMatch m;
    const Bars b;
    const auto none = [&](const Ram& r, int ui = 6) {
        m.panel = &land_panel(), m.targets = {{1, {}}};  // (what was in it does not stay)
        return !read_bar(r, ui, 3, m) && !m.panel && m.targets.empty();
    };
    // Another screen, or the bar sliding in or out, with the bar's memory still there.
    for (int ui : {-2, -1, 0, 1, 2, 9, 16}) CHECK(none(ram(true, kLandRight), ui));
    CHECK(none({}));
    // What a closed bar's place held, and both bars at once.
    Ram r = ram(true, kLandRight);
    r.m[b.land] = 0x02620000;
    CHECK(none(r));
    r = ram(true, kLandRight);
    r.m[b.train] = b.train_vtable;
    CHECK(none(r));
    // A list that is none: nowhere, not aligned, out of memory, going round without its end, empty.
    for (uint32_t bad : {0u, 0x02000001u, 0x04000000u, 0xFFFFFFFFu}) {
        r = ram(true, kLandRight);
        r.m[b.land + 0x10] = bad;
        CHECK(none(r));
        r = ram(true, kLandRight);
        r.m[kButtons + 4] = bad;
        CHECK(none(r));
    }
    r = ram(true, kLandRight);
    r.m[kButtons + 0x40 + 4] = kButtons + 4;
    CHECK(none(r));
    CHECK(none(ram(true, {})));
    // A button with no size, or off the screen: not the list this knows.
    std::vector<Btn> v = kLandRight;
    v[4].w = 0;
    CHECK(none(ram(true, v)));
    v = kLandRight, v[4].y = 192;
    CHECK(none(ram(true, v)));
    // Sliding in: no UI yet, and the next one the bar; not sliding away, nor at rest.
    const uint32_t state = 0x0204A068, ui = 0x02050000;
    const auto going = [&](int now, uint32_t from, uint32_t to) {
        Ram u;
        u.m[state] = ui, u.m[ui] = uint32_t(now), u.m[ui + 4] = from, u.m[ui + 8] = to;
        return opening(u, state, now);
    };
    CHECK(going(-1, 1, 6) && !going(-1, 6, 1) && !going(6, ~0u, ~0u) && !going(1, ~0u, ~0u) && !going(-2, 0, 6));
    // Only the USA release's addresses are known.
    CHECK(usable("BKIE", 0) && !usable("BKIP", 0) && !usable("BKIP", 1) && !usable("BKIJ", 0) && !usable("", 0));
}

// The bar with the selector, a frame at a time as the main loop has it (the frame is the snapshot).
void bar_played() {
    MenuSelect sel;
    const Ram r = ram(true, kLandRight);
    uint32_t f = 100;
    int ui = 6;
    const auto step = [&](uint32_t pressed) {
        MenuMatch m;
        read_bar(r, ui, 3, m);
        MenuSelect::In in;
        in.wanted = m.panel != nullptr, in.match = m.panel ? &m : nullptr, in.seq = ++f;
        in.pressed = in.held = pressed;
        return sel.step(in);
    };
    step(0), step(0);
    CHECK(sel.active() && sel.focus() == kBow);
    for (int i = 0; i < MenuSelect::kArmFrames; i++) step(0);
    step(ntr::KeyDown);
    CHECK(sel.focus() == kMap);
    step(0), step(ntr::KeyLeft);
    CHECK(sel.focus() == kCollection);
    MenuSelect::Out o = step(ntr::KeyA);
    CHECK(o.touch && o.x == 87 && o.y == 176);
    for (int i = 0; i < 6; i++) o = step(0);
    CHECK(!o.touch);
    o = step(ntr::KeyB);
    CHECK(o.touch && o.x == 239 && o.y == 178);  // (the close arrow)
    // It slides away: gone at once, the stylus up, and the B still down is not the game's.
    ui = -1;
    o = step(ntr::KeyB);
    CHECK(!o.active && !o.touch && !sel.active() && (o.keys & ntr::KeyB));
    CHECK(!(step(0).keys & ntr::KeyB));
}

void selector_gating_and_wiring() {
    // Synthetic panel verifying the MenuSelect + MenuYield + stick-button separation contract used by main.cpp.
    MenuPanel p;
    p.name = "Synthetic";
    const auto button = [](int pal, float x, float y, float w, float h, bool back = false) {
        const ntr::ObjAnchor a{pal, x, y, w, h};
        return ntr::MenuButton{a, a.box(), true, back};
    };
    p.buttons = {button(3, 4, 166, 16, 24, true), button(2, 28, 165, 40, 24), button(6, 100, 162, 40, 32)};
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
    for (int i = 0; i < 2; i++) {
        MenuSelect::In mi;
        mi.wanted = false;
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

}  // namespace

int main() {
    bars_read();
    no_bar();
    bar_played();
    selector_gating_and_wiring();
    shop_selector_wiring();
    if (failures) {
        std::fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    std::printf("st menus: ok\n");
    return 0;
}
