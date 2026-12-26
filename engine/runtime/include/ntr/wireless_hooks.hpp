#pragma once

#include <cstdint>

namespace ntr {

// Function-pointer bridge between melonDS Platform::MP_* callbacks (in engine/runtime)
// and backends/melonds/src/melon_ds_wireless_bridge.cpp, keeping zero circular dependencies.
struct WirelessPlatformHooks {
    void* ctx = nullptr;
    void (*mp_begin)(void* ctx) = nullptr;
    void (*mp_end)(void* ctx) = nullptr;
    int (*mp_send_packet)(void* ctx, const uint8_t* data, int len, uint64_t timestamp) = nullptr;
    int (*mp_recv_packet)(void* ctx, uint8_t* data, uint64_t* timestamp) = nullptr;
    int (*mp_send_cmd)(void* ctx, const uint8_t* data, int len, uint64_t timestamp) = nullptr;
    int (*mp_send_reply)(void* ctx, const uint8_t* data, int len, uint64_t timestamp, uint16_t aid) = nullptr;
    int (*mp_send_ack)(void* ctx, const uint8_t* data, int len, uint64_t timestamp) = nullptr;
    int (*mp_recv_host_packet)(void* ctx, uint8_t* data, uint64_t* timestamp) = nullptr;
    uint16_t (*mp_recv_replies)(void* ctx, uint8_t* data, uint64_t timestamp, uint16_t aidmask) = nullptr;
};

void set_wireless_platform_hooks(const WirelessPlatformHooks* hooks);

// ---- Wireless evidence tooling (netplay investigation test tool; both gates default OFF) ----
// PT_WM_LOG=<path> (or 1 for ./pt_wm_log.txt) turns on the wireless evidence log: every
// Platform::MP_* call and (in Spirit Tracks) every hooked WM library call is written to it, so a
// recorded session shows which wireless mode a game mode actually uses. PT_LOCAL_LINK=1
// additionally routes the MP calls to the revived same-PC local wireless link
// (engine/runtime/src/local_wireless.cpp), so two windows on one PC can find each other.
// With neither variable set, step_wireless_evidence_frame() installs nothing and the MP_*
// platform functions behave exactly as they did before (the game's Wi-Fi hears no one).
bool wireless_evidence_enabled();              // the log gate (PT_WM_LOG)
void wireless_evidence_log(const char* line);  // one line to the evidence log (no-op when off)
void step_wireless_evidence_frame();           // per-frame: installs the evidence hooks once, when gated

}  // namespace ntr
