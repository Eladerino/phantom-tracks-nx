// HD text behind sprites: the DS draws a text box's sprites in OAM order, so a menu hides the rows of a list that are
// past its edge under other sprites (the strips of cloth above and below Phantom Hourglass's list of ship parts). The
// HD letters are drawn over the finished picture: here each one gets the rows of it that no sprite covers.
// Plain logic, no SDL (engine/tests/test_hd_cover.cpp).
#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

#include "hd_text.hpp"
#include "obj_rect.hpp"

namespace ntr {

// One 2D engine's sprites as the finished picture has them. `rd16(address)` reads the DS's memory.
template <class Read16>
class ObjCover {
public:
    ObjCover(Read16 rd16, int engine, uint32_t dispcnt) : rd16_(rd16), vram_(engine ? 0x06600000u : 0x06400000u), dispcnt_(dispcnt) {
        // Mode 1 sprites are solid here too when the game blends them at (nearly) full weight, as these menus do.
        const uint16_t alpha = uint16_t(rd16_(engine ? 0x04001052u : 0x04000052u));
        blend_solid_ = (alpha & 31) >= 14 && ((alpha >> 8) & 31) <= 2;
        const uint32_t base = engine ? 0x07000400u : 0x07000000u;
        for (uint32_t i = 0; i < 128; i++) {
            const uint32_t a = base + i * 8;
            ObjRect r;
            if (obj_rect(uint16_t(rd16_(a)), uint16_t(rd16_(a + 2)), uint16_t(rd16_(a + 4)), r)) objs_.push_back(r);
        }
    }

    // Cuts the glyphs of one text box ([first, last), all its own). Its sprites are those of its palette inside the box; a
    // box that has none on the screen is left as it is. False: nothing of it is seen.
    bool cut(HdGlyph* first, HdGlyph* last, int palette) const {
        if (first == last) return true;
        size_t at = 0;
        const auto own = [&](const ObjRect& o) {
            return o.palette == palette && !o.affine && o.x0 >= first->box_x0 && o.x1 <= first->box_x1 && o.y0 >= first->box_y0 && o.y1 <= first->box_y1;
        };
        while (at < objs_.size() && !own(objs_[at])) at++;
        if (at == objs_.size()) return true;
        over_.clear();
        for (size_t i = 0; i < objs_.size(); i++) {
            const ObjRect& o = objs_[i];
            const bool front = o.priority < objs_[at].priority || (o.priority == objs_[at].priority && i < at);
            if (front && !o.affine && (o.mode == 0 || (o.mode == 1 && blend_solid_)) && o.x0 < first->box_x1 &&
                o.x1 > first->box_x0 && o.y0 < first->box_y1 && o.y1 > first->box_y0)
                over_.push_back(&o);
        }
        if (over_.empty()) return true;
        bool seen = false;
        for (HdGlyph* g = first; g != last; g++) {
            if (!g->ds_drawn) cut_one(*g);
            seen = seen || g->clip_y1 > g->clip_y0;
        }
        return seen;
    }

private:
    // The longest run of the letter's rows that are not covered (a row: two of three points across it are).
    void cut_one(HdGlyph& g) const {
        const int top = int(g.ds_y), rows = std::max(1, int(g.cell_h));
        const float w = std::max(1.0f, g.slot_w);
        int best = 0, best_at = 0, run = 0;
        for (int k = 0; k < rows; k++) {
            int hit = 0;
            for (const float f : {0.15f, 0.5f, 0.85f}) hit += covered(int(g.ds_x + w * f), top + k);
            run = hit >= 2 ? 0 : run + 1;
            if (run > best) best = run, best_at = k + 1 - run;
        }
        if (best == rows) return;
        // (an end that is free stays free: a letter may reach past its cell)
        if (best_at > 0 || best == 0) g.clip_y0 = float(top + best_at);
        if (best_at + best < rows) g.clip_y1 = float(top + best_at + best);
    }

    bool covered(int x, int y) const {
        for (const ObjRect* o : over_)
            if (float(x) >= o->x0 && float(x) < o->x1 && float(y) >= o->y0 && float(y) < o->y1 && solid(*o, x - int(o->x0), y - int(o->y0))) return true;
        return false;
    }

    // Whether the sprite's own pixel is not see-through.
    bool solid(const ObjRect& o, int x, int y) const {
        const int w = int(o.w()), h = int(o.h());
        if (o.a1 & 0x1000) x = w - 1 - x;
        if (o.a1 & 0x2000) y = h - 1 - y;
        const bool wide = (o.a0 & 0x2000) != 0;  // (256 colours: a byte a pixel)
        const uint32_t cell = wide ? 64 : 32, tile = o.a2 & 0x3FF, tx = uint32_t(x) / 8, ty = uint32_t(y) / 8;
        const uint32_t start = (dispcnt_ & 0x10) ? (tile << (5 + ((dispcnt_ >> 20) & 3))) + (ty * (uint32_t(w) / 8) + tx) * cell
                                                 : (tile + ty * 32) * 32 + tx * cell;
        const uint32_t px = uint32_t(y & 7) * 8 + uint32_t(x & 7), at = vram_ + start + (wide ? px : px / 2);
        const uint32_t byte = (uint32_t(rd16_(at & ~1u)) >> ((at & 1) * 8)) & 0xFF;
        return wide ? byte != 0 : ((byte >> ((px & 1) * 4)) & 0xF) != 0;
    }

    Read16 rd16_;
    uint32_t vram_, dispcnt_;
    bool blend_solid_ = false;
    std::vector<ObjRect> objs_;
    mutable std::vector<const ObjRect*> over_;
};

}  // namespace ntr
