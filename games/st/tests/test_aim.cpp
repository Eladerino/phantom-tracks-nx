// The item-aware aiming adapter (frontend/src/st_aim.cpp): the equipped item read from the game into an AimCtx.
// The item lives in the ItemManager, two hops from the player struct (the struct's +0x28 -> the manager's +0x00);
// the struct's +0x04 is not it: it sat at 0 through a whole boot (and read garbage once, at a scene change), so the
// adapter aimed every item as the Whirlwind and the Boomerang's Path profile never engaged. Fake memory
// throughout: the item at the two-hop address, the old field holding first 0 and then the scene-change garbage.
#include <cstdint>
#include <cstdio>
#include <map>

#include "ntr/runtime.hpp"
#include "st_aim.hpp"
#include "st_hooks.hpp"

static int failures = 0;
#define CHECK(cond)                                                                       \
    do {                                                                                  \
        if (!(cond)) {                                                                    \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                                                   \
        }                                                                                 \
    } while (0)

// Button actions' hooks (st_pad.cpp) report Link's place and the way he faces; the test stands in for them.
namespace st {
bool link_on_screen(int& x, int& y) {
    x = 128, y = 100;
    return true;
}
bool link_facing(float& x, float& y) {
    x = 0.0f, y = -1.0f;
    return true;
}
}  // namespace st

namespace {
constexpr uint32_t kPlayerPtr = 0x027E0CE0;    // where the game keeps the player struct's address
constexpr uint32_t kPlayer = 0x02000100;       // the player struct
constexpr uint32_t kItemManager = 0x02000200;  // its ItemManager

std::map<uint32_t, uint32_t> g_mem;
uint32_t peek(uint32_t addr) {
    const auto it = g_mem.find(addr);
    return it == g_mem.end() ? 0 : it->second;
}

// One frame with R held and Link free to move: the context the adapter reads.
ntr::AimCtx frame() { return st::aim::context(peek, ntr::KeyR, true, nullptr, 0); }
}  // namespace

static void test_item_from_item_manager() {
    g_mem.clear();
    g_mem[kPlayerPtr] = kPlayer;
    g_mem[kPlayer + 0x04] = 0;  // (the field the adapter used to read: 0 whatever is equipped)
    g_mem[kPlayer + 0x28] = kItemManager;
    g_mem[kItemManager + 0x00] = 1;  // the Boomerang
    ntr::AimCtx c = frame();
    CHECK(c.item == 1);
    CHECK(c.item_out);
    CHECK(c.profile == ntr::AimProfile::Path);
    CHECK(c.range_px == 128);
    // The old field at its scene-change garbage (1346917453, seen in a boot's log): the item does not move.
    g_mem[kPlayer + 0x04] = 1346917453;
    c = frame();
    CHECK(c.item == 1 && c.profile == ntr::AimProfile::Path);
    // The Whirlwind, as ever: Radial at 32 px, and it needs the microphone.
    g_mem[kItemManager + 0x00] = 0;
    c = frame();
    CHECK(c.item == 0 && c.profile == ntr::AimProfile::Radial && c.radius_px == 32 && c.needs_mic);
}

static void test_item_missing() {
    g_mem.clear();
    g_mem[kPlayerPtr] = kPlayer;
    g_mem[kPlayer + 0x28] = 0;  // no ItemManager yet (the title, transitions)
    ntr::AimCtx c = frame();
    CHECK(c.item == -1 && c.profile == ntr::AimProfile::None);
    g_mem.clear();  // no player struct either
    c = frame();
    CHECK(c.item == -1 && c.profile == ntr::AimProfile::None);
}

int main() {
    test_item_from_item_manager();
    test_item_missing();
    if (failures) {
        std::fprintf(stderr, "aim: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("aim: all checks passed\n");
    return 0;
}
