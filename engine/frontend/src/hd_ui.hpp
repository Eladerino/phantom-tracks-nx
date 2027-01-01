// The HD pictures setting at work in a game's window (hd_pictures.hpp makes the pictures): asks for them when the setting
// is on or changes, and hands them to what draws them: the menu (menu_draw.cpp; the phone's GameMenu.java through
// rom_art.hpp), the action prompt's bubble, the shop's rupee and the adventure menu's atlas. Both games, PC and phone.
#pragma once

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include "action_prompt.hpp"
#include "gl_present.hpp"
#include "hd_pictures.hpp"
#include "hd_png.hpp"
#include "single_draw.hpp"

namespace ntr::hd {

// `Art`: the game's adventure menu pictures (ph_adventure_art.hpp, st_showcase_art.hpp).
template <class Art>
class Ui {
public:
    // Each frame, on the thread that draws. `menu` and `art` outlive this. What was given to the presenter is asked for
    // again when the pictures changed: `menu_given`, `atlas_given` (false) and `bubble` (as new).
    void update(GlPresenter& gl, int method, const MenuPictures& menu, Art& art, const std::filesystem::path& data,
                const std::string& rom, bool& menu_given, prompt::Bubble& bubble, bool& atlas_given) {
        const auto request = [folder = data / "hd-ui", rom](const char* set, Method m) {
            Request r;
            r.folder = folder, r.set = set, r.rom = rom, r.method = m, r.read_png = read_png_file;
            return r;
        };
        if (MenuHd got; menu_maker_.update(
                method, [&menu, request](Method m) { return m == kOff ? MenuHd{} : make_menu(menu, request("menu", m)); },
                got)) {
            menu_ = std::move(got);
            publish_hd_menu_pictures(menu_.slot);  // (the phone's menu)
            menu_given = false;
            gl.set_ui_image(prompt::kBubbleSlot, 0, 0, nullptr), bubble = {};
            gl.set_ui_image(kShopRupeeSlot, 0, 0, nullptr);
        }
        if (menu_maker_.busy() || !art.ok()) return;  // (one after the other: a phone starting a game has enough to do)
        if (std::vector<uint32_t> px; atlas_maker_.update(
                method,
                [&art = std::as_const(art), request](Method m) {
                    return m == kOff ? atlas_plain(art.atlas(), art.hd_scale())
                                     : atlas_made(art.atlas(), art.hd_scale(), request("items", m));
                },
                px)) {
            art.use_hd(std::move(px));  // (nothing made: as it was)
            atlas_given = false;
        }
    }

    // Empty: the DS's own is drawn.
    const RomPicture& slot(int i) const { return menu_.slot[size_t(i)]; }
    const RomPicture& bubble() const { return menu_.bubble; }
    const RomPicture& rupee() const { return menu_.rupee; }

private:
    MenuHd menu_;
    Maker<MenuHd> menu_maker_;
    Maker<std::vector<uint32_t>> atlas_maker_;
};

}  // namespace ntr::hd
