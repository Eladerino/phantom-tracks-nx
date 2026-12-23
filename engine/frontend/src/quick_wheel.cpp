// Shared radial Item/Potion Quick-Wheel logic (quick_wheel.hpp).
#include "quick_wheel.hpp"

#include <cmath>

namespace ntr {

namespace {
constexpr float kTwoPi = 6.28318530717958647692f;
}  // namespace

int QuickWheel::pick_wedge(float dx, float dy, int count, float deadzone) {
    if (count <= 0) return -1;
    const float mag = std::hypot(dx, dy);
    if (mag < deadzone) return -1;
    // Angle clockwise from straight up (0 = -Y, pi/2 = +X, pi = +Y, 3pi/2 = -X).
    float ang = std::atan2(dx, -dy);
    if (ang < 0.0f) ang += kTwoPi;
    const float sector = kTwoPi / float(count);
    // Offset by half a sector so wedge 0 is centered at 12 o'clock.
    int idx = int(std::floor((ang + sector * 0.5f) / sector)) % count;
    if (idx < 0) idx += count;
    return idx;
}

QuickWheelOut QuickWheel::step(const In& in, const std::vector<QuickWheelSlot>& slots) {
    QuickWheelOut out;
    if (!in.hold) {
        if (open_) {
            if (!cancelled_ && selected_ >= 0 && size_t(selected_) < slots.size()) {
                const QuickWheelSlot& s = slots[size_t(selected_)];
                if (s.unlocked) {
                    out.action = s.is_potion ? QuickWheelAction::DrinkPotion : QuickWheelAction::Equip;
                    out.slot_index = selected_;
                    out.item_id = s.id;
                    out.potion_slot = s.potion_slot;
                }
            }
            close();
        }
        return out;
    }

    if (!open_) open();
    if (in.cancel) {
        cancelled_ = true;
        selected_ = -1;
        return out;
    }
    if (cancelled_) return out;

    const int n = int(slots.size());
    if (n <= 0) {
        selected_ = -1;
        return out;
    }
    if (!in.use_aim) return out;

    const int idx = pick_wedge(in.aim_x, in.aim_y, n, kDeadzone);
    if (idx < 0) {
        selected_ = -1;
        return out;
    }
    // Skip locked / empty slots cleanly.
    if (slots[size_t(idx)].unlocked) selected_ = idx;
    else selected_ = -1;
    return out;
}

int QuickWheel::quick_cycle(const std::vector<QuickWheelSlot>& slots, int current_item_id, int dir) {
    if (dir == 0 || slots.empty()) return -1;
    std::vector<int> unlocked_items;
    unlocked_items.reserve(slots.size());
    int cur_idx = -1;
    for (const QuickWheelSlot& s : slots) {
        if (!s.is_potion && s.unlocked) {
            if (s.id == current_item_id) cur_idx = int(unlocked_items.size());
            unlocked_items.push_back(s.id);
        }
    }
    const int n = int(unlocked_items.size());
    if (n == 0) return -1;
    if (n == 1) return unlocked_items[0] == current_item_id ? -1 : unlocked_items[0];
    const int step = dir > 0 ? 1 : -1;
    if (cur_idx < 0) return unlocked_items[step > 0 ? 0 : size_t(n - 1)];
    const int next_idx = (cur_idx + step + n) % n;
    return unlocked_items[size_t(next_idx)];
}

}  // namespace ntr
