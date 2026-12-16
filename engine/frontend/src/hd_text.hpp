// HD dialogue text: the glyphs the game's text hooks record (<game>_text.cpp), drawn by the presenter
// (gl_present.cpp) in a TrueType font at the window's resolution.
#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

struct stbtt_fontinfo;

namespace ntr {

// One glyph queued for HD rendering on a DS screen (coordinates in DS pixels, 256x192).
struct HdGlyph {
    uint16_t codepoint = 0;  // UTF-16 code unit (BMP)
    float ds_x = 0.0f;       // DS screen X of the glyph slot (left bearing applied)
    float ds_y = 0.0f;       // DS screen Y of the glyph cell top
    float cell_h = 16.0f;    // NFTR cell height (DS pixels)
    float baseline = 14.0f;  // NFTR baseline offset from cell top (DS pixels)
    float slot_w = 8.0f;     // DS glyph visual width (DS pixels)
    float char_w = 8.0f;     // DS character advance width (DS pixels)
    uint32_t argb = 0xFFFFFFFFu;
    // The whole text box on the DS screen (its canvas: x0, y0, x1, y1): its letters follow a widescreen HUD move only
    // when all of it is inside the moved piece (a choice bubble beside the train lever stays whole).
    float box_x0 = 0.0f, box_y0 = 0.0f, box_x1 = 0.0f, box_y1 = 0.0f;
    // The DS drew this letter itself (HD text off when it was written), recorded only so Top text on touch can show
    // it as a subtitle: never lettered over the screen it is already in.
    bool ds_drawn = false;
};

// A dialogue box on a DS screen (DS pixels, x1/y1 past it), grown from its text canvas to the white speech
// bubble round it (the canvas is the words' own area; the bubble's rim and tail are sprites just outside it).
struct DialogueBox {
    float x0, y0, x1, y1;
    bool operator==(const DialogueBox&) const = default;
};

// The dialogue boxes among `glyphs`: one per text canvas wide and tall enough to be a message (a map label, a
// menu word or a choice is smaller, and is left alone), grown to its bubble and kept to the screen. Top text on
// touch shows these words as subtitles, so the screen they came from is drawn without the box (single_draw.hpp);
// with the setting off nothing here is used, and the box keeps its DS or HD letters as ever.
inline std::vector<DialogueBox> dialogue_boxes(const std::vector<HdGlyph>& glyphs) {
    std::vector<DialogueBox> out;
    for (const HdGlyph& g : glyphs) {
        if (g.box_x1 - g.box_x0 < 112.0f || g.box_y1 - g.box_y0 < 32.0f) continue;
        const DialogueBox b{std::max(0.0f, g.box_x0 - 24.0f), std::max(0.0f, g.box_y0 - 20.0f),
                            std::min(256.0f, g.box_x1 + 24.0f), std::min(192.0f, g.box_y1 + 20.0f)};
        if (std::find(out.begin(), out.end(), b) == out.end()) out.push_back(b);
    }
    return out;
}

namespace game {

// Implemented by the game, at the end of <game>_text.cpp.
// The glyphs shown on `layer` this frame (0 top screen, 1 bottom screen), the DS-drawn ones Top text on touch
// recorded included (HdGlyph::ds_drawn).
void hd_text_draw_list(int layer, std::vector<HdGlyph>& out);
// The embedded HD font, set up (nullptr if that failed).
const stbtt_fontinfo* hd_font_info();

}  // namespace game

}  // namespace ntr
