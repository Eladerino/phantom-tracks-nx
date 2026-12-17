// The Switch display guards (ntr/runtime.hpp's effective_wide_extra): what a
// copied settings file or the command line may ask for against what may actually run, both platforms' tables.
// The asked-for settings are never the guards' to change; these are the derived values only.
#include <cstdio>

#include "ntr/runtime.hpp"

static int failures = 0;
#define CHECK(cond) \
    do { \
        if (!(cond)) std::fprintf(stderr, "%d: CHECK failed: %s\n", __LINE__, #cond), failures++; \
    } while (0)

int main() {
    using namespace ntr;
    // Widescreen: every renderer, both platforms, every extra the games ask for (16:10, 16:9, 21:9, both screens).
    for (const int asked : {0, 26, 43, 96, 213, 320}) {
        for (const Renderer r : {Renderer::Software, Renderer::OpenGL, Renderer::Compute, Renderer::Deko})
            CHECK(effective_wide_extra(r, asked, true) == 0);  // Switch: none, a compute run included
        CHECK(effective_wide_extra(Renderer::Software, asked, false) == 0);
        CHECK(effective_wide_extra(Renderer::Deko, asked, false) == 0);
        CHECK(effective_wide_extra(Renderer::OpenGL, asked, false) == asked);
        CHECK(effective_wide_extra(Renderer::Compute, asked, false) == asked);
    }
    if (failures) std::fprintf(stderr, "%d failures\n", failures);
    return failures ? 1 : 0;
}
