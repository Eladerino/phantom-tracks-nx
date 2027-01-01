// HD pictures (the "HD pictures" setting): the game's pictures that our own menus draw (rom_art.hpp, and each game's
// adventure menu), made sharper from the player's own ROM. Nothing of them is in this repository or in a download: the
// program reads each picture from the ROM, enlarges it here with xBR or HQx (third_party/texfilter), and keeps the result
// in the player's data folder:
//   <data>/hd-ui/<name>.png      the player's own picture, if they put one there: it is used instead of the made one
//   <data>/hd-ui/made/<set>.hdp  the made ones, kept with the ROM's SHA-1, the method and kVersion; made again when one
//                                of those, or the picture in the ROM, is another
// A picture that cannot be made comes back empty, and the DS's own is drawn. Off: nothing here runs.
//
// Plain work, no OpenGL nor SDL (engine/tests/test_hd_pictures.cpp). docs/HD-PICTURES.md lists the names.
#pragma once

#include <array>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "background.hpp"
#include "rom_art.hpp"

namespace ntr::hd {

// The setting's values (saved as hd_pictures).
enum Method : int { kOff, kXbr, kHqx, kMethods };

// Counted up when a method's result changes: pictures made before are then made again.
constexpr int kVersion = 1;

// What is beside a picture's edge, for the filters: nothing (an icon cut out of its background), its own edge again (a
// frame or a whole screen), or its other side (a pattern laid side by side).
enum class Edge : uint8_t { Clear, Repeat, Wrap };

// `p` enlarged `scale` (2-4) times; transparent edges blended. Empty when it cannot be.
RomPicture enlarge(const RomPicture& p, Method method, int scale, Edge edge);
// The adventure menus' own enlargement, drawn with the setting off: xBR on the DS's colours, edges on or off.
RomPicture enlarge_plain(const RomPicture& p, int scale, Edge edge);
// `p` scaled to fit w x h in its own shape, centred, the rest clear.
RomPicture fitted(const RomPicture& p, int w, int h);

// One picture of a set.
struct Source {
    std::string name;  // the player's file, without ".png" ("": none, e.g. a letter of the font)
    RomPicture picture;
    int scale = 4;
    Edge edge = Edge::Clear;
};

// Reads a PNG file, any size (hd_png.hpp: SDL's). Empty: it is not one.
using PngReader = std::function<RomPicture(const std::filesystem::path&)>;

struct Request {
    std::filesystem::path folder;  // <data>/hd-ui
    std::string set;               // the made file's name
    std::string rom;               // the ROM's SHA-1, hex
    Method method = kOff;
    std::vector<Source> sources;
    PngReader read_png;
};
struct Result {
    Method method = kOff;
    std::vector<RomPicture> pictures;  // one per source, scale times its size (empty: draw the DS's own)
    int made = 0, kept = 0, own = 0, failed = 0;  // made now, read back, the player's own, could not be made
};
// The set: read back or made (and kept), then the player's own pictures over it. Never throws.
Result make(const Request& request);

// ---- the menu's own pictures (MenuPictures, rom_art.hpp) ----------------------------------------------------------------

constexpr int kMenuScale = 4;
// Each the shape of the DS's own (which still says how large it is drawn), its pixels to be sampled smoothly.
struct MenuHd {
    Method method = kOff;
    std::array<RomPicture, kArtSlots> slot;
    RomPicture bubble, rupee;  // (kMenuScale times the DS's own, exactly)
};
MenuHd make_menu(const MenuPictures& menu, Request request);

// ---- a menu's atlas of pictures (the adventure menus) -------------------------------------------------------------------

// A piece of an atlas, in its pixels.
struct Spot {
    int x = 0, y = 0, w = 0, h = 0;
    Edge edge = Edge::Repeat;
    std::string name;     // (Source::name)
    int shadow_of = -1;   // the silhouette of that spot (an index): drawn from its picture, in `shadow`
    uint32_t shadow = 0;
    bool empty() const { return w <= 0 || h <= 0; }
};
struct Atlas {
    int w = 0, h = 0;  // at the DS's size
    const std::vector<uint32_t>* px = nullptr;
    std::vector<Spot> spots;
};
// The atlas `scale` times larger, each piece enlarged on its own, as drawn with the setting off.
std::vector<uint32_t> atlas_plain(const Atlas& atlas, int scale);
// The same with the setting on: the pieces made (or the player's own) in `request`'s folder; `request.sources` is filled
// in here. A piece that could not be made is as with the setting off.
std::vector<uint32_t> atlas_made(const Atlas& atlas, int scale, Request request, Result* result = nullptr);

// ---- making them beside the game ---------------------------------------------------------------------------------------

// What the setting asks for, made on a thread of its own: the game is never held up. Called from one thread (the one that
// draws): update() each frame, true when `out` has the work asked for last (a T{} when that could not be done).
template <class T>
class Maker {
public:
    bool busy() const { return running_.busy(); }
    template <class Work>  // (T work(Method): must hold copies, or refer to what outlives this)
    bool update(int want, Work&& work, T& out) {
        if (running_.busy()) {
            T done;
            if (!running_.take(done)) return false;
            if (want == asked_) return out = std::move(done), true;
        }
        if (want == asked_) return false;
        asked_ = want;
        running_.start([work, want]() -> T {
            try {
                return work(Method(want));
            } catch (const std::exception&) {  // (out of memory)
                return T{};
            }
        });
        return false;
    }

private:
    int asked_ = kOff;  // (what the program starts with: nothing to make)
    Background<T> running_;
};

}  // namespace ntr::hd
