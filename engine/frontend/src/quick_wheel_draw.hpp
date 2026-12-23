// Drawing helpers for the radial Item/Potion Quick-Wheel and native Save dialog / toast.
// Uses GlPresenter::fill and ui_text (no extra textures required; works identically on desktop GL and Android GLES).
#pragma once

#include <vector>

#include "quick_wheel.hpp"
#include "save_flow.hpp"

namespace ntr {

class GlPresenter;

// Draw the radial Quick-Wheel centered in a (win_w x win_h) window.
void draw_quick_wheel(GlPresenter& gl, int win_w, int win_h, const QuickWheel& wheel,
                      const std::vector<QuickWheelSlot>& slots);

// Draw the native Save confirmation modal ("Save your adventure? [Save] [Cancel]") and/or toast ("Saved!").
void draw_save_overlay(GlPresenter& gl, int win_w, int win_h, const SaveFlow& flow);

// Hit-test a window pixel click/tap against the Save confirmation dialog buttons.
// Returns 0 = Save, 1 = Cancel, -1 = outside buttons.
int save_dialog_hit_test(int win_w, int win_h, int px, int py);

}  // namespace ntr
