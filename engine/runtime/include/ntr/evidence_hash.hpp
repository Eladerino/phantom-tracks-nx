#pragma once

// Wireless evidence tooling: the payload hash the guest-side WM hooks (Spirit Tracks's
// st_hooks.cpp) stamp on each DataSharing step. Kept in the runtime's include tree, beside
// wireless_hooks.hpp, so the standalone smoke test compiles the very code the hooks run —
// not a copy of it. Read-only over guest memory; used only under the PT_WM_LOG gate.

#include <cstdint>

#include "ntr/recomp.h"

namespace ntr {

// Main RAM only, bounded: the only areas the evidence hooks may read.
static inline bool evidence_addr_ok(uint32_t a, uint32_t len) {
    return len <= 1024 && a >= 0x02000000u && a <= 0x02400000u - len;
}

// FNV-1a (32-bit) over guest bytes in address order. Bytes are taken from the word value by
// shifts, so the result depends only on the guest bytes, never on the host's endianness:
// the same bytes hash identically in every window.
static inline uint32_t evidence_fnv1a(NtrCpu* c, uint32_t addr, uint32_t len) {
    uint32_t h = 2166136261u;
    uint32_t i = 0;
    for (; i + 4 <= len; i += 4) {
        const uint32_t v = ntr_rd32(c, addr + i);
        for (int b = 0; b < 4; b++) {
            h ^= (v >> (8 * b)) & 0xFFu;
            h *= 16777619u;
        }
    }
    for (; i < len; i++) {
        h ^= ntr_rd8(c, addr + i) & 0xFFu;
        h *= 16777619u;
    }
    return h;
}

}  // namespace ntr
