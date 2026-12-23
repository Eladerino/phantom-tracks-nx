// Explicit per-frame input mode registry and Virtual stylus policy (shared by PH and ST).
// Pure C++ (no SDL/GL), unit-tested in engine/tests/test_input_mode.cpp.
#pragma once

#include <algorithm>
#include <cstdint>

namespace ntr {

// The active semantic input context for the current frame.
enum class InputMode : uint8_t {
    Field,        // On foot, Link free
    Dialogue,     // ChoiceSelect active or text advancing
    Shop,         // ShopSelect active
    MenuBar,      // MenuSelect active (PH/ST touch bars)
    OverlayMenu,  // ph_adventure / st_showcase / QuickWheel open
    SaveScreen,   // Native save flow active
    MapChart,     // Sea Chart / Rail Map / land map
    Vehicle,      // PH Boat or ST Train driving
    Minigame,     // Fishing, Ghost Ship wheel, Salvage, TotOK picker
    SpiritFlute,  // ST Spirit Flute
    Cutscene,     // Non-interactive scene (skip/advance only)
    Unmapped      // Genuine unknown/puzzle screen (only Fallback pointer target)
};

// User setting for the legacy controller pointer (ntr::Pointer) and mouse-as-stylus fallback.
enum class VirtualStylusMode : uint8_t {
    Off = 0,       // Never auto-activate or right-stick-summon the controller pointer
    Fallback = 1,  // Default: auto-activate only on InputMode::Unmapped; no right-stick summon
    Always = 2,    // Legacy behavior: auto-activate on non-cutscene interactive screens; allow summon
};

inline const char* input_mode_name(InputMode m) {
    switch (m) {
        case InputMode::Field: return "Field";
        case InputMode::Dialogue: return "Dialogue";
        case InputMode::Shop: return "Shop";
        case InputMode::MenuBar: return "MenuBar";
        case InputMode::OverlayMenu: return "OverlayMenu";
        case InputMode::SaveScreen: return "SaveScreen";
        case InputMode::MapChart: return "MapChart";
        case InputMode::Vehicle: return "Vehicle";
        case InputMode::Minigame: return "Minigame";
        case InputMode::SpiritFlute: return "SpiritFlute";
        case InputMode::Cutscene: return "Cutscene";
        case InputMode::Unmapped: return "Unmapped";
    }
    return "Unmapped";
}

inline VirtualStylusMode virtual_stylus_mode(int v) {
    return VirtualStylusMode(std::clamp(v, 0, 2));
}

inline const char* virtual_stylus_mode_name(VirtualStylusMode v) {
    switch (v) {
        case VirtualStylusMode::Off: return "Off";
        case VirtualStylusMode::Fallback: return "Fallback";
        case VirtualStylusMode::Always: return "Always";
    }
    return "Fallback";
}

// Per-frame signals gathered by the game host to classify InputMode.
struct InputModeSignals {
    bool overlay_menu = false;   // ph_adventure / st_showcase / QuickWheel open
    bool save_screen = false;    // native save flow active
    bool cutscene = false;       // non-interactive scene
    bool spirit_flute = false;   // ST Spirit Flute
    bool minigame = false;       // Fishing, Ghost Ship wheel, Salvage, TotOK picker
    bool shop = false;           // ShopSelect active
    bool dialogue = false;       // ChoiceSelect active or text advancing
    bool menu_bar = false;       // MenuSelect active (PH/ST touch bars)
    bool map_chart = false;      // Sea Chart / Rail Map / land map
    bool vehicle = false;        // PH Boat or ST Train driving
    bool link_free = false;      // Link can walk on foot
    bool at_block = false;       // holding push-block / pull-lever with buttons
    bool item_aiming = false;    // item out with item-aware aiming active
    bool item_unmapped = false;  // item out without item-aware aiming
};

// Priority-ordered classification into a single semantic InputMode.
inline InputMode classify_input_mode(const InputModeSignals& s) {
    if (s.overlay_menu) return InputMode::OverlayMenu;
    if (s.save_screen) return InputMode::SaveScreen;
    if (s.cutscene) return InputMode::Cutscene;
    if (s.spirit_flute) return InputMode::SpiritFlute;
    if (s.minigame) return InputMode::Minigame;
    if (s.shop) return InputMode::Shop;
    if (s.dialogue) return InputMode::Dialogue;
    if (s.menu_bar) return InputMode::MenuBar;
    if (s.map_chart) return InputMode::MapChart;
    if (s.vehicle) return InputMode::Vehicle;
    if (s.item_unmapped) return InputMode::Unmapped;
    if (s.link_free || s.at_block || s.item_aiming) return InputMode::Field;
    return InputMode::Unmapped;
}

struct PointerPolicy {
    bool allow_auto = false;       // may ntr::Pointer come up automatically on this frame
    bool allow_summon = false;     // may the right stick summon ntr::Pointer
    bool mouse_as_stylus = false;  // may raw mouse L-button pass through to ntr::Stylus
};

// Decides whether the legacy virtual pointer and mouse-as-stylus passthrough are permitted.
// `map_draw`: true when the player is dragging on a MapChart or has a Draw/Note toggle enabled.
inline PointerPolicy pointer_policy(InputMode mode, VirtualStylusMode setting, bool map_draw = false) {
    PointerPolicy p;
    switch (setting) {
        case VirtualStylusMode::Off:
            p.allow_auto = false;
            p.allow_summon = false;
            break;
        case VirtualStylusMode::Fallback:
            p.allow_auto = (mode == InputMode::Unmapped);
            p.allow_summon = false;
            break;
        case VirtualStylusMode::Always:
            p.allow_auto = (mode != InputMode::Cutscene && mode != InputMode::OverlayMenu &&
                            mode != InputMode::SaveScreen && mode != InputMode::Field);
            p.allow_summon = (mode != InputMode::Cutscene && mode != InputMode::OverlayMenu &&
                              mode != InputMode::SaveScreen);
            break;
    }
    p.mouse_as_stylus = (setting == VirtualStylusMode::Always) || (mode == InputMode::Unmapped) ||
                        (mode == InputMode::MapChart && map_draw);
    return p;
}

}  // namespace ntr
