// The 60 fps 3D's blended scenes made on their own thread (runtime/src/gx_stream.cpp, Worker): the same polygon lists as
// made in place on the console's thread, with the console's geometry engine left as it was. On made-up scenes.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>

#include "Args.h"
#include "GPU3D.h"
#include "NDS.h"
#include "gx_hook.hpp"
#include "gx_stream.hpp"

static int failures = 0;
#define CHECK(cond)                                                       \
    do {                                                                  \
        if (!(cond)) {                                                    \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                                   \
        }                                                                 \
    } while (0)

using melonDS::GPU3D;

namespace {

void command(GPU3D& g, uint8_t op, std::initializer_list<uint32_t> params) {
    using Cmd = std::remove_reference_t<decltype(g.CmdPIPE)>;
    (void)sizeof(Cmd);
    const auto one = [&](uint32_t p) {
        decltype(g.CmdPIPE.Read()) c{};
        c.Command = op;
        c.Param = p;
        g.CmdPIPE.Write(c);
        g.ExecuteCommand();
    };
    if (!params.size()) one(0);
    for (uint32_t p : params) one(p);
}

// A floor of quads and some triangle strips, turned and moved a little more with each `step`.
void scene(GPU3D& g, int step) {
    command(g, 0x60, {0xBFFF0000u});  // viewport: the whole screen
    command(g, 0x10, {0});
    command(g, 0x16, {0x1000, 0, 0, 0, 0, 0x1555, 0, 0, 0, 0, uint32_t(-0x1100), uint32_t(-0x1000), 0, 0, uint32_t(-0x400), 0});
    command(g, 0x10, {2});
    for (int k = 0; k < 40; k++) {
        command(g, 0x15, {});
        command(g, 0x1C, {uint32_t((k % 8 - 4) * 0x700 + step * 0x40), uint32_t(-0x600 + (k % 3) * 0x100), uint32_t(-0x3000 - (k / 8) * 0x900)});
        const int s = step * 0x60 + k * 0x30, c = 0x1000 - s / 8;
        command(g, 0x1A, {uint32_t(c), 0, uint32_t(s), 0, 0x1000, 0, uint32_t(-s), 0, uint32_t(c)});
        command(g, 0x29, {uint32_t((k % 5 == 0 ? 0x0F : 0x1F) << 16 | 0xC0 | k % 7 << 24)});
        command(g, 0x20, {uint32_t(k * 731) & 0x7FFF});
        if (k & 1) {
            command(g, 0x40, {1});
            command(g, 0x23, {0xFC00FC00u, 0});
            command(g, 0x23, {0x0000FC00u | 0x04000000u, 0x0400});
            command(g, 0x23, {0x04000400u, 0});
            command(g, 0x23, {0x0400FC00u, 0xFC00});
        } else {
            command(g, 0x40, {2});
            for (int v = 0; v < 8; v++) command(g, 0x23, {uint32_t((v & 1 ? 0x0400 : 0xFC00) << 16 | ((v * 0x180 - 0x500) & 0xFFFF)), uint32_t(v * 0x40)});
        }
        command(g, 0x41, {});
    }
    command(g, 0x50, {uint32_t(step & 1)});
}

uint64_t hash(const GPU3D& g) {
    uint64_t h = 1469598103934665603ull;
    const auto mix = [&](const auto& v) {
        const auto* b = reinterpret_cast<const uint8_t*>(&v);
        for (size_t i = 0; i < sizeof v; i++) h = (h ^ b[i]) * 1099511628211ull;
    };
    mix(g.RenderNumPolygons);
    for (uint32_t i = 0; i < g.RenderNumPolygons; i++) {
        const melonDS::Polygon& p = *g.RenderPolygonRAM[i];
        mix(p.NumVertices), mix(p.Attr), mix(p.TexParam), mix(p.Translucent), mix(p.SortKey), mix(p.Degenerate);
        mix(p.YTop), mix(p.YBottom), mix(p.VTop), mix(p.Type), mix(p.WBuffer);
        for (uint32_t v = 0; v < p.NumVertices; v++) {
            const melonDS::Vertex& x = *p.Vertices[v];
            mix(p.FinalZ[v]), mix(p.FinalW[v]), mix(x.FinalPosition), mix(x.FinalColor), mix(x.TexCoords), mix(x.HiresPosition);
        }
    }
    return h;
}

struct Seen {
    std::vector<uint64_t> lists, after;
    std::vector<uint32_t> polygons;
};

// A scene every `every` frames: the list each frame's 3D is drawn from, and the console's own one after each VBlank.
Seen play(bool worker, int every, bool settle) {
    auto nds = std::make_unique<melonDS::NDS>(melonDS::NDSArgs{});
    nds->Reset();
    GPU3D& g = nds->GPU.GPU3D;
    g.SetEnabled(true, true);
    ntr::gx::Streams s(g);
    s.interpolate = true;
    s.worker = worker;
    Seen out;
    for (int f = 0; f < 36; f++) {
        if (f % every == 0) scene(g, f / every);
        g.VBlank();
        if (melonDS::FfccGxRenderHook) melonDS::FfccGxRenderHook(melonDS::FfccGxCommandHookContext);
        out.lists.push_back(hash(g));
        out.polygons.push_back(g.RenderNumPolygons);
        if (settle && f % 5 == 0) {  // (as before a save state)
            s.settle();
            for (uint32_t i = 0; i < g.RenderNumPolygons; i++)
                CHECK(g.RenderPolygonRAM[i] >= &g.PolygonRAM[0] && g.RenderPolygonRAM[i] < &g.PolygonRAM[0] + 4096);
        }
        out.after.push_back(g.NumPolygons * 7919ull + g.CurRAMBank + uint64_t(uint32_t(g.ClipMatrix[12])) * 31 + g.PosMatrixStackPointer);
    }
    return out;
}

}  // namespace

int main() {
    for (const int every : {2, 3, 4, 5}) {
        for (const bool settle : {false, true}) {
            const Seen in_place = play(false, every, settle), apart = play(true, every, settle);
            CHECK(in_place.lists == apart.lists);
            CHECK(in_place.after == apart.after);
            int changes = 0;
            for (size_t i = 1; i < apart.lists.size(); i++) changes += apart.lists[i] != apart.lists[i - 1];
            std::printf("a scene every %d frames: %u polygons, %d pictures changed in %zu frames\n", every,
                        unsigned(apart.polygons.back()), changes, apart.lists.size());
            CHECK(apart.polygons.back() > 40);
            if (!settle && every < 5) CHECK(changes > int(apart.lists.size()) / every + 4);  // (the ones in between are there)
        }
    }
    if (failures) return 1;
    std::puts("all tests passed");
    return 0;
}
