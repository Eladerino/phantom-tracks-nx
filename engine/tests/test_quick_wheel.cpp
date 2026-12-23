// Unit tests for ntr::QuickWheel (engine/frontend/src/quick_wheel.hpp).
#include "quick_wheel.hpp"

#include <cstdio>
#include <vector>

namespace {

int g_failures = 0;
#define CHECK(expr)                                                                      \
    do {                                                                                 \
        if (!(expr)) {                                                                   \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr);         \
            g_failures++;                                                                \
        }                                                                                \
    } while (0)

std::vector<ntr::QuickWheelSlot> sample_slots() {
    return {
        {0, false, -1, -1, true,  true,  "Bow"},       // 0: 12 o'clock (up)
        {1, false, -1, -1, true,  false, "Boomerang"}, // 1: 3 o'clock (right)
        {2, false, -1, -1, false, false, "Hammer"},    // 2: 6 o'clock (down, locked)
        {1, true,   0, -1, true,  false, "Red Pot"},   // 3: 9 o'clock (left, potion)
    };
}

void test_pick_wedge_angles_and_deadzone() {
    CHECK(ntr::QuickWheel::pick_wedge(0.0f, 0.0f, 4) == -1);
    CHECK(ntr::QuickWheel::pick_wedge(0.1f, -0.1f, 4) == -1);  // inside deadzone
    CHECK(ntr::QuickWheel::pick_wedge(0.0f, -1.0f, 4) == 0);   // up
    CHECK(ntr::QuickWheel::pick_wedge(1.0f, 0.0f, 4) == 1);    // right
    CHECK(ntr::QuickWheel::pick_wedge(0.0f, 1.0f, 4) == 2);    // down
    CHECK(ntr::QuickWheel::pick_wedge(-1.0f, 0.0f, 4) == 3);   // left
    CHECK(ntr::QuickWheel::pick_wedge(0.0f, -1.0f, 0) == -1);  // empty
}

void test_hold_select_release_equip_and_potion() {
    ntr::QuickWheel qw;
    auto slots = sample_slots();

    // Open and point right -> Boomerang -> release equips it.
    ntr::QuickWheel::In in{true, false, 0.9f, 0.0f, true};
    auto out = qw.step(in, slots);
    CHECK(qw.is_open());
    CHECK(qw.selected() == 1);
    CHECK(out.action == ntr::QuickWheelAction::None);

    in.hold = false;
    out = qw.step(in, slots);
    CHECK(!qw.is_open());
    CHECK(out.action == ntr::QuickWheelAction::Equip);
    CHECK(out.item_id == 1);

    // Point left -> Red Potion -> release drinks it.
    in = {true, false, -0.9f, 0.0f, true};
    qw.step(in, slots);
    CHECK(qw.selected() == 3);
    in.hold = false;
    out = qw.step(in, slots);
    CHECK(out.action == ntr::QuickWheelAction::DrinkPotion);
    CHECK(out.potion_slot == 0);
}

void test_locked_slot_skipped_and_cancel() {
    ntr::QuickWheel qw;
    auto slots = sample_slots();

    // Point down -> locked Hammer -> selected stays -1.
    ntr::QuickWheel::In in{true, false, 0.0f, 1.0f, true};
    qw.step(in, slots);
    CHECK(qw.selected() == -1);
    in.hold = false;
    auto out = qw.step(in, slots);
    CHECK(out.action == ntr::QuickWheelAction::None);

    // Cancel while highlighting unlocked item -> release does nothing.
    in = {true, false, 1.0f, 0.0f, true};
    qw.step(in, slots);
    CHECK(qw.selected() == 1);
    in.cancel = true;
    qw.step(in, slots);
    CHECK(qw.selected() == -1);
    in.hold = false;
    out = qw.step(in, slots);
    CHECK(out.action == ntr::QuickWheelAction::None);
}

void test_quick_cycle_wrap_around() {
    std::vector<ntr::QuickWheelSlot> slots = {
        {0, false, -1, -1, true,  true,  "Bow"},
        {1, false, -1, -1, false, false, "Boomerang"},  // locked
        {2, false, -1, -1, true,  false, "Bombs"},
        {3, false, -1, -1, true,  false, "Hook"},
        {1, true,   0, -1, true,  false, "Red Pot"},    // potion skipped
    };
    CHECK(ntr::QuickWheel::quick_cycle(slots, 0, +1) == 2);
    CHECK(ntr::QuickWheel::quick_cycle(slots, 2, +1) == 3);
    CHECK(ntr::QuickWheel::quick_cycle(slots, 3, +1) == 0);  // wrap forward
    CHECK(ntr::QuickWheel::quick_cycle(slots, 0, -1) == 3);  // wrap backward
    CHECK(ntr::QuickWheel::quick_cycle(slots, 3, -1) == 2);
    CHECK(ntr::QuickWheel::quick_cycle(slots, 99, +1) == 0); // unknown current -> first
}

}  // namespace

int main() {
    test_pick_wedge_angles_and_deadzone();
    test_hold_select_release_equip_and_potion();
    test_locked_slot_skipped_and_cancel();
    test_quick_cycle_wrap_around();
    if (g_failures == 0) std::printf("test_quick_wheel: PASS\n");
    return g_failures ? 1 : 0;
}
