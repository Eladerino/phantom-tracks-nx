// What may run on Switch, from what was asked for: Single and One camera are made from the GL renderers' layer
// pictures, which the Switch build has none of, so a saved Single runs as Touch and a saved One camera as the two
// halves. Auto (chosen from what the game shows, auto_settle.hpp) has not been tried on Switch: a saved Auto runs as
// Touch there too, until it is. The asked-for settings are never changed here, and never by an effective value: Settings and MenuState
// keep them as saved, and only a player's explicit supported choice (Top, Both, L3, Tab, F2, a minimap tap)
// replaces them. Pure, with the platform as a parameter, so a host test walks both tables (ntr/runtime.hpp's
// kSwitchBuild by default; nothing at run time can change it). Widescreen's guard is effective_wide_extra there.
#pragma once

#include <array>
#include <optional>

#include "layout.hpp"
#include "ntr/runtime.hpp"

namespace ntr {

constexpr Layout effective_layout(Layout requested, bool switch_build = kSwitchBuild) {
    return switch_build && (requested == Layout::Single || requested == Layout::Auto) ? Layout::Bottom : requested;
}
constexpr bool effective_one_camera(bool requested, bool switch_build = kSwitchBuild) {
    return requested && !switch_build;
}

// The menu's Screen and Two-screen rows (menu_model.cpp): the choice running, and the choices that can be picked,
// one by one. No row reason: that would disable the whole row, Touch, Top and Both with it. The chosen choice is
// always an enabled one, so stepping and the popup start from a choice that can be picked.
constexpr int screen_row_chosen(Layout requested, bool switch_build = kSwitchBuild) {
    return int(effective_layout(requested, switch_build));
}
constexpr std::array<bool, 5> screen_row_enabled(bool switch_build = kSwitchBuild) {
    return {true, true, true, !switch_build, !switch_build};  // Touch, Top, Both, Single, Auto
}
constexpr int two_screen_row_chosen(bool requested, bool switch_build = kSwitchBuild) {
    return effective_one_camera(requested, switch_build) ? 1 : 0;
}
constexpr std::array<bool, 2> two_screen_row_enabled(bool switch_build = kSwitchBuild) {
    return {true, !switch_build};  // Two halves, One camera
}

// A Screen choice: the layout to keep, or nothing when the choice changes nothing. On Switch Single and Auto cannot
// be picked, and confirming the Touch a saved Single or Auto already runs as keeps it; Top and Both are the
// player's own changes and are kept as picked.
constexpr std::optional<Layout> choose_screen_layout(Layout requested, int choice, bool switch_build = kSwitchBuild) {
    if (choice < 0 || choice > 4) return std::nullopt;
    if (switch_build && (choice >= 3 || (effective_layout(requested, true) != requested && choice == 0)))
        return std::nullopt;
    return Layout(choice);
}
// A Two-screen choice: on Switch neither choice changes the saved setting (the two halves already run).
constexpr std::optional<bool> choose_one_camera(int choice, bool switch_build = kSwitchBuild) {
    if (switch_build) return std::nullopt;
    return choice == 1;
}
// The minimap can be placed wherever it is shown: a saved Single or Auto on Switch runs as Touch, minimap and all.
constexpr bool minimap_edit_available(bool minimap, Layout requested, bool switch_build = kSwitchBuild) {
    const Layout shown = effective_layout(requested, switch_build);
    return minimap && shown != Layout::Both && shown != Layout::Single && shown != Layout::Auto;
}

// The layout keys, from the layout running (an explicit press may replace a saved Single): L3 and a minimap tap
// swap the screens (Both goes to Top), Tab swaps them the other way round (Both goes to Touch), F2 shows both or
// the touch screen. Single's map peek is the callers', before these, where Single runs.
constexpr Layout swap_screen_layout(Layout requested, bool switch_build = kSwitchBuild) {
    return effective_layout(requested, switch_build) == Layout::Top ? Layout::Bottom : Layout::Top;
}
constexpr Layout tab_screen_layout(Layout requested, bool switch_build = kSwitchBuild) {
    return effective_layout(requested, switch_build) == Layout::Bottom ? Layout::Top : Layout::Bottom;
}
constexpr Layout both_screen_layout(Layout requested, bool switch_build = kSwitchBuild) {
    return effective_layout(requested, switch_build) == Layout::Both ? Layout::Bottom : Layout::Both;
}

}  // namespace ntr
