// Fast travel's guest side (st_fast_travel.hpp): the gate event given to the train. Here, so that the logic has no need
// of the runtime in its test.
#include <cstdio>
#include <cstring>

#include "ntr/recomp.h"
#include "st_fast_travel.hpp"
#include "st_hooks.hpp"
#include "st_showcase.hpp"

namespace st::travel {

namespace {
constexpr uint32_t kTrainEntrance = 0x13C;  // (the train)
constexpr uint32_t kEntranceSpawn = 0x0B;                                        // (EntranceInfo)
constexpr uint32_t kTriggerKind = 0x07, kTriggerParam = 0x08, kGateKind = 41;    // (its trigger)
// (main RAM, or the DTCM: the train is in it)
bool in_ram(uint32_t a) { return a - 0x02000000u < 0x00400000u || a - 0x027E0000u < 0x4000u; }
}  // namespace

// Called by the hook before the adventure update (st_warp_adv_update), once a game frame, on land and on the train.
void guest_update(NtrCpu* c) {
    Request r;
    if (!take(r)) return;
    answer(Answer::Refused);
    const uint32_t fn = st::addresses().train_event, into_gate = st::addresses().train_into_gate;
    const uint32_t player = ntr_rd32(c, st::showcase::kPlayerStatePtr);
    const uint32_t train = in_ram(player) ? ntr_rd32(c, player + st::showcase::kPsTrain) : 0;
    if (!fn || !in_ram(train)) {
        std::fprintf(stderr, "fast travel: no train (player %08X)\n", unsigned(player));
        return;
    }
    uint32_t saved[16];
    std::memcpy(saved, c->r, sizeof saved);
    // (the trigger is built on the guest stack, below the hook's sp)
    const uint32_t sp = (saved[13] - 0x100u) & ~7u, trigger = sp + 0x40u;
    for (uint32_t i = 0; i < 0x20u; i += 4) ntr_wr32(c, trigger + i, 0);
    ntr_wr8(c, trigger + kTriggerKind, uint8_t(kGateKind));
    ntr_wr32(c, trigger + kTriggerParam, uint32_t(r.warp) << 16);
    const uint32_t was = ntr_rd32(c, train + kTrainNow);
    c->r[13] = sp, c->r[0] = train, c->r[1] = 0, c->r[2] = trigger, c->r[3] = 0;
    ntr_call(c, fn);
    std::memcpy(c->r, saved, sizeof saved);
    // (the state asked for is the next one, or already the one now: its start says whether it waits)
    const uint32_t now = ntr_rd32(c, train + kTrainNow), next = ntr_rd32(c, train + kTrainNext);
    const bool taken = was != into_gate && (now == into_gate || next == into_gate);
    if (taken) {
        ntr_wr32(c, train + kTrainEntrance, uint32_t(r.scene));
        ntr_wr8(c, train + kTrainEntrance + kEntranceSpawn, uint8_t(r.spawn));
        answer(Answer::Taken);
    }
    std::fprintf(stderr, "fast travel: gate %02X to scene %d spawn %d %s (train state %08X -> %08X, next %08X)\n", r.warp, r.scene,
                 r.spawn, taken ? "taken" : "refused", unsigned(was), unsigned(now), unsigned(next));
}

}  // namespace st::travel
