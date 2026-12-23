// Shared radial Item/Potion Quick-Wheel (both Phantom Hourglass and Spirit Tracks).
// Pure logic with no SDL or GL dependencies (tested in engine/tests/test_quick_wheel.cpp).
//
// Trigger:
//   - Hold D-pad Down (gamepad) or Tab (keyboard) while on foot (InputMode::Field), or touch pill.
//   - Left/Right stick or mouse vector from center highlights one radial wedge.
//   - Inside kDeadzone: selection is -1 (release cancels cleanly).
//   - Releasing equips the highlighted item or drinks the highlighted potion.
//   - Optional D-pad Left / Right quick-cycle steps through unlocked non-potion items with wrap-around.
#pragma once

#include <cstdint>
#include <vector>

namespace ntr {

struct QuickWheelSlot {
    int id = -1;              // Game item ID (or potion kind: 1 red, 2 purple, 3 yellow)
    bool is_potion = false;   // true for potion bottle slots
    int potion_slot = -1;     // 0 or 1 when is_potion is true
    int count = -1;           // optional ammo count (-1: hidden)
    bool unlocked = false;    // item owned or potion bottle non-empty
    bool equipped = false;    // currently equipped item
    const char* name = "";    // display label (UTF-8 ASCII)
};

enum class QuickWheelAction : uint8_t {
    None = 0,
    Equip,
    DrinkPotion,
};

struct QuickWheelOut {
    QuickWheelAction action = QuickWheelAction::None;
    int slot_index = -1;  // index in the slots vector passed to step()
    int item_id = -1;     // QuickWheelSlot::id
    int potion_slot = -1; // QuickWheelSlot::potion_slot (0 or 1)
};

class QuickWheel {
public:
    static constexpr float kDeadzone = 0.28f;
    static constexpr int kMaxSlots = 10;

    struct In {
        bool hold = false;         // true while D-pad Down / Tab / touch trigger is held
        bool cancel = false;       // B / Escape / Android Back while open
        float aim_x = 0.0f;        // normalized stick/mouse vector (-1..1, right+)
        float aim_y = 0.0f;        // normalized stick/mouse vector (-1..1, down+)
        bool use_aim = false;      // true when aim_x/aim_y comes from active stick or mouse
    };

    void open() {
        open_ = true;
        selected_ = -1;
        cancelled_ = false;
    }

    void close() {
        open_ = false;
        selected_ = -1;
        cancelled_ = false;
    }

    bool is_open() const { return open_; }
    int selected() const { return selected_; }  // -1 when neutral/deadzone

    // Pure wedge-selection helper: angle 0 is straight up (12 o'clock), going clockwise.
    // Returns index in [0, count), or -1 if count <= 0 or vector magnitude < deadzone.
    static int pick_wedge(float dx, float dy, int count, float deadzone = kDeadzone);

    // Advance one frame.
    // On hold rising edge: opens the wheel.
    // While held: updates selected wedge from aim vector (skipping locked/empty slots).
    // On hold falling edge: emits Equip / DrinkPotion for the selected unlocked slot (or None).
    QuickWheelOut step(const In& in, const std::vector<QuickWheelSlot>& slots);

    // Optional D-pad Left (-1) / Right (+1) quick-cycle over unlocked non-potion items.
    // Returns the item ID to equip, or -1 if no unlocked alternative exists.
    static int quick_cycle(const std::vector<QuickWheelSlot>& slots, int current_item_id, int dir);

private:
    bool open_ = false;
    bool cancelled_ = false;
    int selected_ = -1;
};

}  // namespace ntr
