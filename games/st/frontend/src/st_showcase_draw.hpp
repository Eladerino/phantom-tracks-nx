// Drawing for Spirit Tracks's Adventure Menu Showcase / Collection panel (st_showcase.hpp).
//
// Renders the 640 x 360 DS-pixel canvas using GlPresenter's primitives (fill, round_rect, ui_text)
// in the same warm wood-and-parchment palette as PH's Adventure Menu so it runs identically on
// PC OpenGL and Android OpenGL ES with no committed game art. Once ST's ROM UI archive offsets are
// captured, individual widgets can swap in ROM sprites via st_showcase_art.* without changing layout.
#pragma once

#include <string>

#include "st_showcase.hpp"

namespace ntr {
class GlPresenter;
}

namespace st::showcase {

struct Scene {
    bool on_train = false;
    std::string place;
};

// Draws the open panel centered over a window of size `w` x `h` pixels.
void draw(ntr::GlPresenter& gl, const Menu& menu, const Inventory& inv, const Scene& scene, int w, int h);

}  // namespace st::showcase
