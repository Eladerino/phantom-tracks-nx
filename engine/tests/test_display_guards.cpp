// The Switch display guards (ntr/runtime.hpp's effective_wide_extra, frontend/src/display_guard.hpp): what a
// copied settings file or the command line may ask for against what may actually run, both platforms' tables.
// The asked-for settings are never the guards' to change; these are the derived values only.
#include <cstdio>

#include "display_guard.hpp"
#include "flip_grip.hpp"

static int failures = 0;
#define CHECK(cond) \
    do { \
        if (!(cond)) std::fprintf(stderr, "%d: CHECK failed: %s\n", __LINE__, #cond), failures++; \
    } while (0)

// Flip Grip: the shader's turn, the scissor's and the touch screen's must agree, or a tap lands beside what is drawn.
static void check_flip_grip() {
    using namespace ntr;
    CHECK(effective_turn(1, true) == ScreenTurn::LeftUp && effective_turn(2, true) == ScreenTurn::RightUp);
    CHECK(effective_turn(0, true) == ScreenTurn::None && effective_turn(7, true) == ScreenTurn::None);
    CHECK(effective_turn(1, false) == ScreenTurn::None && effective_turn(2, false) == ScreenTurn::None);  // docked
    const float dw = 1280, dh = 720;  // the display
    // The picture's top middle is at the end that is up.
    CHECK(to_picture(ScreenTurn::LeftUp, dw, dh, 0, 360) == std::make_pair(360.0f, 0.0f));
    CHECK(to_picture(ScreenTurn::RightUp, dw, dh, 1280, 360) == std::make_pair(360.0f, 0.0f));
    for (const ScreenTurn t : {ScreenTurn::None, ScreenTurn::LeftUp, ScreenTurn::RightUp}) {
        int w = 1280, h = 720;
        turn_size(t, w, h);
        CHECK(t == ScreenTurn::None ? w == 1280 && h == 720 : w == 720 && h == 1280);
        // What the vertex shader does with a picture point, then the viewport: the display's pixel.
        const auto drawn = [&](float x, float y) {
            float nx = x / float(w) * 2 - 1, ny = 1 - y / float(h) * 2;
            if (const float k = turn_uniform(t); k != 0) {
                const float was = nx;
                nx = k * ny, ny = -k * was;
            }
            return std::make_pair((nx + 1) / 2 * dw, (1 - ny) / 2 * dh);
        };
        const auto near = [](float a, float b) { return a - b < 0.01f && b - a < 0.01f; };
        for (float x = 0; x <= float(w); x += 60)
            for (float y = 0; y <= float(h); y += 80) {
                const auto [px, py] = drawn(x, y);
                const auto [bx, by] = to_picture(t, dw, dh, px, py);
                CHECK(near(bx, x) && near(by, y));
            }
        // A clip box covers just what is drawn in it.
        const int x = 30, y = 200, cw = 100, ch = 50;  // (top down)
        const ScissorBox b = turn_scissor(t, w, h, {x, h - (y + ch), cw, ch});
        const auto p = drawn(float(x), float(y)), q = drawn(float(x + cw), float(y + ch));
        const float left = p.first < q.first ? p.first : q.first, right = p.first < q.first ? q.first : p.first;
        const float top = p.second < q.second ? p.second : q.second, bottom = p.second < q.second ? q.second : p.second;
        CHECK(near(float(b.x), left) && near(float(b.x + b.w), right));
        CHECK(near(dh - float(b.y + b.h), top) && near(dh - float(b.y), bottom));
    }
    // Both screens as wide as the upright console: 2.8x the DS's.
    const Views v = compute_views(720, 1280, Layout::Both);
    CHECK(v.top.w == 720 && v.top.h == 540 && v.bottom.w == 720 && v.bottom.y == v.top.y + 540);
}

int main() {
    using namespace ntr;
    check_flip_grip();
    // Widescreen: every renderer, both platforms, every extra the games ask for (16:10, 16:9, 21:9, both screens).
    for (const int asked : {0, 26, 43, 96, 213, 320}) {
        for (const Renderer r : {Renderer::Software, Renderer::OpenGL, Renderer::Compute, Renderer::Deko})
            CHECK(effective_wide_extra(r, asked, true) == 0);  // Switch: none, a compute run included
        CHECK(effective_wide_extra(Renderer::Software, asked, false) == 0);
        CHECK(effective_wide_extra(Renderer::Deko, asked, false) == 0);
        CHECK(effective_wide_extra(Renderer::OpenGL, asked, false) == asked);
        CHECK(effective_wide_extra(Renderer::Compute, asked, false) == asked);
    }
    // Layout and One camera: only Switch Single and One camera change, and only in the derived value.
    for (const Layout l : {Layout::Bottom, Layout::Top, Layout::Both, Layout::Single, Layout::Auto}) {
        CHECK(effective_layout(l, false) == l);
        CHECK(effective_layout(l, true) == (l == Layout::Single || l == Layout::Auto ? Layout::Bottom : l));
    }
    CHECK(effective_one_camera(true, false) && !effective_one_camera(false, false));
    CHECK(!effective_one_camera(true, true) && !effective_one_camera(false, true));

    // The menu rows: on Switch the running choice is chosen and enabled, Single and One camera greyed one by one,
    // the rest of each row still pickable. (Menu::step walks to the next enabled choice and does not wrap, and the
    // popup starts at the chosen one: menu.cpp, so no step or popup can land on a greyed choice from these.)
    const auto step = [](const auto& enabled, int chosen, int dir) {
        for (int c = chosen + dir; c >= 0 && c < int(enabled.size()); c += dir)
            if (enabled[size_t(c)]) return c;
        return -1;
    };
    CHECK((screen_row_enabled(true) == std::array<bool, 5>{true, true, true, false, false}));
    CHECK((screen_row_enabled(false) == std::array<bool, 5>{true, true, true, true, true}));
    CHECK((two_screen_row_enabled(true) == std::array<bool, 2>{true, false}));
    CHECK((two_screen_row_enabled(false) == std::array<bool, 2>{true, true}));
    for (const Layout l : {Layout::Bottom, Layout::Top, Layout::Both, Layout::Single, Layout::Auto}) {
        CHECK(screen_row_enabled(true)[size_t(screen_row_chosen(l, true))]);
        CHECK(screen_row_chosen(l, false) == int(l));
    }
    CHECK(screen_row_chosen(Layout::Single, true) == 0);
    CHECK(step(screen_row_enabled(true), 2, 1) == -1 && step(screen_row_enabled(true), 0, 1) == 1);
    CHECK(step(screen_row_enabled(true), 2, -1) == 1 && step(screen_row_enabled(false), 2, 1) == 3);
    CHECK(two_screen_row_chosen(true, true) == 0 && two_screen_row_chosen(true, false) == 1);
    CHECK(step(two_screen_row_enabled(true), 0, 1) == -1 && step(two_screen_row_enabled(false), 0, 1) == 1);

    // Choosing: on Switch Single is refused, Touch keeps a saved Single (nothing to keep anew), Top and Both are
    // the player's own changes, and neither Two-screen choice touches the saved setting. Elsewhere as before.
    CHECK(!choose_screen_layout(Layout::Bottom, 3, true) && !choose_screen_layout(Layout::Single, 3, true));
    CHECK(!choose_screen_layout(Layout::Single, 0, true));
    CHECK(choose_screen_layout(Layout::Single, 1, true) == Layout::Top);
    CHECK(choose_screen_layout(Layout::Single, 2, true) == Layout::Both);
    CHECK(choose_screen_layout(Layout::Top, 0, true) == Layout::Bottom);
    CHECK(choose_screen_layout(Layout::Bottom, 3, false) == Layout::Single);
    CHECK(choose_screen_layout(Layout::Single, 0, false) == Layout::Bottom);
    for (const bool sw : {true, false}) CHECK(!choose_screen_layout(Layout::Bottom, -1, sw) && !choose_screen_layout(Layout::Bottom, 5, sw));
    // Auto as Single: refused on Switch, a saved Auto kept by Touch there; picked as any other on PC.
    CHECK(!choose_screen_layout(Layout::Bottom, 4, true) && !choose_screen_layout(Layout::Auto, 0, true));
    CHECK(choose_screen_layout(Layout::Auto, 1, true) == Layout::Top);
    CHECK(choose_screen_layout(Layout::Bottom, 4, false) == Layout::Auto);
    CHECK(minimap_edit_available(true, Layout::Auto, true) && !minimap_edit_available(true, Layout::Auto, false));
    CHECK(!choose_one_camera(0, true) && !choose_one_camera(1, true));
    CHECK(choose_one_camera(1, false) == true && choose_one_camera(0, false) == false);

    // The minimap can be placed for a saved Single on Switch (it runs as Touch), not in Both, not in a real Single.
    CHECK(minimap_edit_available(true, Layout::Single, true));
    CHECK(!minimap_edit_available(true, Layout::Single, false));
    CHECK(!minimap_edit_available(true, Layout::Both, true) && !minimap_edit_available(false, Layout::Bottom, true));
    CHECK(minimap_edit_available(true, Layout::Top, true) && minimap_edit_available(true, Layout::Bottom, false));

    // The layout keys from the layout running: a saved Single on Switch swaps to Top and F2 goes Both, as Touch
    // does. (L3 keeps the asked-for layout before swapping, in the games, so a shout puts the saved Single back.)
    CHECK(swap_screen_layout(Layout::Single, true) == Layout::Top);
    CHECK(tab_screen_layout(Layout::Single, true) == Layout::Top);
    CHECK(both_screen_layout(Layout::Single, true) == Layout::Both);
    CHECK(swap_screen_layout(Layout::Top, true) == Layout::Bottom && swap_screen_layout(Layout::Both, true) == Layout::Top);
    CHECK(tab_screen_layout(Layout::Top, false) == Layout::Bottom && tab_screen_layout(Layout::Both, false) == Layout::Bottom);
    CHECK(both_screen_layout(Layout::Both, false) == Layout::Bottom && both_screen_layout(Layout::Top, false) == Layout::Both);

    // Fix K: a menu save writes the display settings back through the same choices the menu makes.
    // On Switch a saved Single shows in the menu state as its effective layout (Bottom, running as
    // Touch) and a saved One camera shows as off; writing those shown values straight back would
    // clobber the saved settings on any unrelated menu edit. Routed through choose_*, the write-back
    // keeps both, and a real pick still lands.
    {
        Layout saved_layout = Layout::Single;
        bool saved_one_camera = true;
        const Layout shown_layout = effective_layout(saved_layout, true);
        const bool shown_one_camera = effective_one_camera(saved_one_camera, true);
        CHECK(shown_layout == Layout::Bottom && !shown_one_camera);
        if (const auto c = choose_screen_layout(saved_layout, int(shown_layout), true)) saved_layout = *c;
        if (const auto c = choose_one_camera(shown_one_camera ? 1 : 0, true)) saved_one_camera = *c;
        CHECK(saved_layout == Layout::Single && saved_one_camera);
        if (const auto c = choose_screen_layout(saved_layout, 1, true)) saved_layout = *c;  // (a real pick: Top)
        CHECK(saved_layout == Layout::Top);
        if (const auto c = choose_one_camera(1, false)) saved_one_camera = *c;  // (off Switch the choice lands)
        CHECK(saved_one_camera);
    }

    if (failures) std::fprintf(stderr, "%d failures\n", failures);
    return failures ? 1 : 0;
}
