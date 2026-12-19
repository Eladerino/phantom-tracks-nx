// Cartridge blocks read by the CPU and by a DMA, with and without cart_batch (third_party/CMakeLists.txt, NDSCart.cpp):
// the same words in the same order, the transfer ended the same way, and with it no wait for each word. On a made-up
// cartridge.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

#include "Args.h"
#include "NDS.h"
#include "NDSCart.h"

namespace melonDS {
extern bool FfccFastCart;
extern bool FfccCartBatch;
}  // namespace melonDS

using melonDS::u32;
using melonDS::u64;
using melonDS::u8;

static int failures = 0;
#define CHECK(cond)                                                       \
    do {                                                                  \
        if (!(cond)) {                                                    \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                                   \
        }                                                                 \
    } while (0)

namespace {

constexpr u32 kSize = 0x20000, kFrom = 0x9000, kBlocks = 16, kWords = 0x200 / 4;

class Machine final : public melonDS::NDS {
public:
    explicit Machine(melonDS::NDSArgs&& args) : NDS(std::move(args), nullptr) {}
    // Time goes on to the next event.
    void step() {
        const u64 t = std::max(NextTarget(), SysTimestamp + 1);
        ARM9Timestamp = t << ARM9ClockShift;
        ARM7Timestamp = t;
        RunSystem(t);
    }
    void run_dma9() {
        ARM9Target = ARM9Timestamp + 100000;  // (it runs until then)
        for (int i = 0; i < 4; i++) DMAs[i].Run();
    }
};

std::vector<u8> made_up_rom() {
    std::vector<u8> rom(kSize);
    u32 x = 0x12345678;
    for (u8& b : rom) x = x * 1664525 + 1013904223, b = u8(x >> 24);
    std::memset(rom.data(), 0, 0x4000);
    std::memcpy(rom.data(), "CARTTEST", 8);
    std::memcpy(rom.data() + 0x0C, "ATST", 4);
    const auto put = [&](u32 at, u32 v) { std::memcpy(rom.data() + at, &v, 4); };
    put(0x20, 0x4000), put(0x24, 0x02000000), put(0x28, 0x02000000), put(0x2C, 0x200);  // the ARM9's program
    put(0x30, 0x8000), put(0x34, 0x02380000), put(0x38, 0x02380000), put(0x3C, 0x200);  // the ARM7's
    put(0x84, 0x4000);  // the header's size
    return rom;
}

struct Read {
    std::vector<u32> words;
    int waits = 0;
    bool ended = true;
};

Read read_blocks(const std::vector<u8>& rom, bool batch, bool dma) {
    melonDS::FfccFastCart = true;
    melonDS::FfccCartBatch = batch;
    Read out;
    auto cart = melonDS::NDSCart::ParseROM(rom.data(), u32(rom.size()));
    CHECK(cart);
    if (!cart) return out;
    auto n = std::make_unique<Machine>(melonDS::NDSArgs{});
    n->Reset();
    n->SetNDSCart(std::move(cart));
    n->SetupDirectBoot("cart.nds");
    n->CurCPU = 0;
    n->ARM9IOWrite16(0x04000204, n->ARM9IORead16(0x04000204) & ~0x0800);  // (the card is the ARM9's)
    n->ARM9IOWrite16(0x040001A0, 0x8000);
    for (u32 b = 0; b < kBlocks; b++) {
        const u32 at = kFrom + b * 0x200, dst = 0x02100000 + b * 0x200;
        if (dma) {
            n->ARM9IOWrite32(0x040000B0, 0x04100010);
            n->ARM9IOWrite32(0x040000B4, dst);
            n->ARM9IOWrite32(0x040000B8, 0xAF000001);  // (on, repeated, a word per request from the cartridge, fixed source)
        }
        n->ARM9IOWrite32(0x040001A8, 0xB7u | (at >> 24) << 8 | (at >> 16 & 0xFF) << 16 | (at >> 8 & 0xFF) << 24);
        n->ARM9IOWrite32(0x040001AC, at & 0xFF);
        n->ARM9IOWrite32(0x040001A4, 0xA1406000u);  // (start, 0x200 bytes)
        for (int guard = 0; n->ARM9IORead32(0x040001A4) >> 31; guard++) {
            if (guard > 100000) {
                out.ended = false;
                return out;
            }
            if (dma && (n->CPUStop & melonDS::CPUStop_DMA9)) {
                n->run_dma9();
                continue;
            }
            if (!dma && (n->ARM9IORead32(0x040001A4) >> 23 & 1)) {
                out.words.push_back(n->ARM9IORead32(0x04100010));
                continue;
            }
            n->step();
            out.waits++;
        }
        if (dma) {
            n->ARM9IOWrite32(0x040000B8, 0);
            for (u32 i = 0; i < kWords; i++) out.words.push_back(n->ARM9Read32(dst + i * 4));
        }
    }
    return out;
}

}  // namespace

int main() {
    const std::vector<u8> rom = made_up_rom();
    std::vector<u32> want(kBlocks * kWords);
    std::memcpy(want.data(), rom.data() + kFrom, want.size() * 4);
    for (const bool dma : {false, true}) {
        const Read one = read_blocks(rom, false, dma), many = read_blocks(rom, true, dma);
        CHECK(one.ended && many.ended);
        CHECK(one.words == want);
        CHECK(many.words == want);
        std::printf("%s: %d waits a word at a time, %d in blocks\n", dma ? "DMA" : "CPU", one.waits, many.waits);
        if (!dma) CHECK(many.waits * 20 < one.waits);
    }
    if (failures) return 1;
    std::puts("all tests passed");
    return 0;
}
