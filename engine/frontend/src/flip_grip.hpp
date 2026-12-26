// Flip Grip (Switch): the console held upright, both DS screens one over the other as large as they go. The console's
// display is always 1280 x 720, so everything is laid out and drawn as for a 720 x 1280 window (the "picture"), and
// only the presenter's last step and the touch screen's points know about the turn. Pure, for a host test
// (tests/test_display_guards.cpp).
#pragma once

#include <utility>

namespace ntr {

// Which of the console's long-way ends is up: its left end (the left Joy-Con's) or its right one.
enum class ScreenTurn { None, LeftUp, RightUp };

// The Flip Grip setting (0 Off, 1 Left end up, 2 Right end up) as it runs: only in the hands. Docked, the TV is not
// turned, so the picture is not either; the setting is kept.
constexpr ScreenTurn effective_turn(int choice, bool handheld) {
    return !handheld ? ScreenTurn::None : choice == 1 ? ScreenTurn::LeftUp : choice == 2 ? ScreenTurn::RightUp : ScreenTurn::None;
}

// The display's size to the picture's, and back.
constexpr void turn_size(ScreenTurn turn, int& w, int& h) {
    if (turn != ScreenTurn::None) {
        const int was_w = w;
        w = h, h = was_w;
    }
}

// A point on the display (`w` x `h`, a finger) to the picture's.
constexpr std::pair<float, float> to_picture(ScreenTurn turn, float w, float h, float x, float y) {
    if (turn == ScreenTurn::LeftUp) return {h - y, x};
    if (turn == ScreenTurn::RightUp) return {y, w - x};
    return {x, y};
}

// A scissor box of the picture (`w` x `h`; counted from its bottom, as OpenGL does) to the display's.
struct ScissorBox {
    int x, y, w, h;
};
constexpr ScissorBox turn_scissor(ScreenTurn turn, int w, int h, ScissorBox b) {
    if (turn == ScreenTurn::LeftUp) return {h - b.y - b.h, b.x, b.h, b.w};
    if (turn == ScreenTurn::RightUp) return {b.y, w - b.x - b.w, b.h, b.w};
    return b;
}

// The vertex shader's uTurn: (x, y) in clip space goes to (uTurn * y, -uTurn * x), 0 leaves it.
constexpr float turn_uniform(ScreenTurn turn) {
    return turn == ScreenTurn::LeftUp ? -1.0f : turn == ScreenTurn::RightUp ? 1.0f : 0.0f;
}

}  // namespace ntr
