// Unit tests for engine/frontend/src/input_mode.hpp: every (InputMode, VirtualStylusMode) combination,
// classification priority, can_summon suppression, semantic mouse vs MapChart drag fallback, and mode names.
#include "input_mode.hpp"

#include <cstdio>
#include <cstring>

namespace {

int g_failures = 0;

void check(bool cond, const char* msg) {
    if (!cond) {
        std::fprintf(stderr, "FAIL: %s\n", msg);
        g_failures++;
    }
}

void test_names_and_clamp() {
    using namespace ntr;
    const InputMode all_modes[] = {
        InputMode::Field, InputMode::Dialogue, InputMode::Shop, InputMode::MenuBar,
        InputMode::OverlayMenu, InputMode::SaveScreen, InputMode::MapChart, InputMode::Vehicle,
        InputMode::Minigame, InputMode::SpiritFlute, InputMode::Cutscene, InputMode::Unmapped,
    };
    for (InputMode m : all_modes) {
        const char* n = input_mode_name(m);
        check(n && std::strlen(n) > 0, "input_mode_name non-empty");
    }
    check(virtual_stylus_mode(-1) == VirtualStylusMode::Off, "clamp -1 -> Off");
    check(virtual_stylus_mode(0) == VirtualStylusMode::Off, "0 -> Off");
    check(virtual_stylus_mode(1) == VirtualStylusMode::Fallback, "1 -> Fallback");
    check(virtual_stylus_mode(2) == VirtualStylusMode::Always, "2 -> Always");
    check(virtual_stylus_mode(99) == VirtualStylusMode::Always, "clamp 99 -> Always");
    check(std::strcmp(virtual_stylus_mode_name(VirtualStylusMode::Fallback), "Fallback") == 0, "Fallback name");
}

void test_classify_priority() {
    using namespace ntr;
    // Empty signals -> Unmapped
    check(classify_input_mode({}) == InputMode::Unmapped, "empty -> Unmapped");

    InputModeSignals s;
    s.link_free = true;
    check(classify_input_mode(s) == InputMode::Field, "link_free -> Field");

    s.item_unmapped = true;
    check(classify_input_mode(s) == InputMode::Unmapped, "item_unmapped overrides link_free");

    s.item_unmapped = false;
    s.at_block = true;
    check(classify_input_mode(s) == InputMode::Field, "at_block -> Field");

    s.vehicle = true;
    check(classify_input_mode(s) == InputMode::Vehicle, "vehicle -> Vehicle");

    s.map_chart = true;
    check(classify_input_mode(s) == InputMode::MapChart, "map_chart > vehicle");

    s.menu_bar = true;
    check(classify_input_mode(s) == InputMode::MenuBar, "menu_bar > map_chart");

    s.dialogue = true;
    check(classify_input_mode(s) == InputMode::Dialogue, "dialogue > menu_bar");

    s.shop = true;
    check(classify_input_mode(s) == InputMode::Shop, "shop > dialogue");

    s.minigame = true;
    check(classify_input_mode(s) == InputMode::Minigame, "minigame > shop");

    s.spirit_flute = true;
    check(classify_input_mode(s) == InputMode::SpiritFlute, "spirit_flute > minigame");

    s.cutscene = true;
    check(classify_input_mode(s) == InputMode::Cutscene, "cutscene > spirit_flute");

    s.save_screen = true;
    check(classify_input_mode(s) == InputMode::SaveScreen, "save_screen > cutscene");

    s.overlay_menu = true;
    check(classify_input_mode(s) == InputMode::OverlayMenu, "overlay_menu highest priority");

    // Item-aware aiming on foot stays Field
    InputModeSignals aim_sig;
    aim_sig.item_aiming = true;
    check(classify_input_mode(aim_sig) == InputMode::Field, "item_aiming -> Field");
}

void test_policy_matrix() {
    using namespace ntr;
    const InputMode all_modes[] = {
        InputMode::Field, InputMode::Dialogue, InputMode::Shop, InputMode::MenuBar,
        InputMode::OverlayMenu, InputMode::SaveScreen, InputMode::MapChart, InputMode::Vehicle,
        InputMode::Minigame, InputMode::SpiritFlute, InputMode::Cutscene, InputMode::Unmapped,
    };

    for (InputMode m : all_modes) {
        // Off: never auto, never summon; mouse stylus only in Unmapped or MapChart drag
        const PointerPolicy off = pointer_policy(m, VirtualStylusMode::Off, false);
        check(!off.allow_auto, "Off never allow_auto");
        check(!off.allow_summon, "Off never allow_summon");
        check(off.mouse_as_stylus == (m == InputMode::Unmapped), "Off mouse_as_stylus only Unmapped");

        const PointerPolicy off_drag = pointer_policy(m, VirtualStylusMode::Off, true);
        check(off_drag.mouse_as_stylus == (m == InputMode::Unmapped || m == InputMode::MapChart),
              "Off drag mouse_as_stylus in Unmapped or MapChart");

        // Fallback (default): auto only in Unmapped, never summon; mouse stylus in Unmapped or MapChart drag
        const PointerPolicy fb = pointer_policy(m, VirtualStylusMode::Fallback, false);
        check(fb.allow_auto == (m == InputMode::Unmapped), "Fallback allow_auto only Unmapped");
        check(!fb.allow_summon, "Fallback never allow_summon");
        check(fb.mouse_as_stylus == (m == InputMode::Unmapped), "Fallback mouse_as_stylus only Unmapped");

        const PointerPolicy fb_drag = pointer_policy(m, VirtualStylusMode::Fallback, true);
        check(fb_drag.mouse_as_stylus == (m == InputMode::Unmapped || m == InputMode::MapChart),
              "Fallback drag mouse_as_stylus in Unmapped or MapChart");

        // Always: legacy auto on non-cutscene/overlay/save/field screens; summon on non-cutscene/overlay/save; mouse always
        const bool non_blocking = (m != InputMode::Cutscene && m != InputMode::OverlayMenu && m != InputMode::SaveScreen);
        const PointerPolicy al = pointer_policy(m, VirtualStylusMode::Always, false);
        check(al.allow_auto == (non_blocking && m != InputMode::Field), "Always allow_auto");
        check(al.allow_summon == non_blocking, "Always allow_summon");
        check(al.mouse_as_stylus, "Always mouse_as_stylus true");
    }
}

}  // namespace

int main() {
    test_names_and_clamp();
    test_classify_priority();
    test_policy_matrix();
    if (g_failures == 0) {
        std::printf("test_input_mode: PASS\n");
        return 0;
    }
    std::fprintf(stderr, "test_input_mode: %d failure(s)\n", g_failures);
    return 1;
}
