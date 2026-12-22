// The Flip Grip row of the shared menu (menu_model.cpp) as the Switch builds it: this test is compiled with __SWITCH__
// defined, on a PC. The other rows are test_menu.cpp's, which is the PC menu's and has no such row.
#include <cstdio>
#include <string>
#include <vector>

#define STB_TRUETYPE_IMPLEMENTATION  // (for button_icons.cpp, as test_menu.cpp does it)
#include "stb_truetype.h"

#include "menu_model.hpp"

#ifndef __SWITCH__
#error "define __SWITCH__ for this test (tests/CMakeLists.txt)"
#endif

using namespace ntr;

static int failures = 0;
#define CHECK(cond) \
    do { \
        if (!(cond)) std::fprintf(stderr, "%d: CHECK failed: %s\n", __LINE__, #cond), failures++; \
    } while (0)

int main() {
    for (const MenuGame game : {MenuGame::PhantomHourglass, MenuGame::SpiritTracks}) {
        MenuState s;
        s.game = game;
        s.layout = Layout::Bottom;
        // The row, by value: once in Display, and nowhere else.
        const auto row = [&] {
            const std::vector<MenuRow> rows = build_rows(s, MenuTab::Display, MenuPage::Main);
            MenuRow found;
            int n = 0;
            for (const MenuRow& r : rows)
                if (r.id == kRowFlipGrip) found = r, n++;
            CHECK(n == 1);
            return found;
        };
        const MenuRow r = row();
        CHECK(std::string(r.key) == "display.flip_grip" && r.label == "Flip Grip" && r.usable() && r.chosen == 0);
        CHECK((r.choices == std::vector<std::string>{"Off", "Left end up", "Right end up"}));

        // Turned on, it shows both screens. The other end, or off, leaves Screen as the player has it.
        CHECK(choose_row(kRowFlipGrip, 1, s) == MenuResult::Changed && s.flip_grip == 1 && s.layout == Layout::Both);
        CHECK(row().chosen == 1);
        s.layout = Layout::Top;
        CHECK(choose_row(kRowFlipGrip, 2, s) == MenuResult::Changed && s.flip_grip == 2 && s.layout == Layout::Top);
        CHECK(row().chosen == 2);
        CHECK(choose_row(kRowFlipGrip, 0, s) == MenuResult::Changed && s.flip_grip == 0 && s.layout == Layout::Top);

        // Out of range: nothing changes, and a bad value from the settings still draws a row.
        CHECK(choose_row(kRowFlipGrip, 3, s) == MenuResult::None && choose_row(kRowFlipGrip, -1, s) == MenuResult::None);
        CHECK(s.flip_grip == 0 && s.layout == Layout::Top);
        s.flip_grip = 9;
        CHECK(row().chosen == 2);
    }
    std::printf(failures ? "%d failed\n" : "menu (Switch): all checks passed\n", failures);
    return failures != 0;
}
