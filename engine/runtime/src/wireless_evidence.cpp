// Wireless evidence tooling: the test tool for the netplay investigation's evidence steps
// (Dan's NETPLAY.md, steps 1-2). Two environment gates, both OFF by default:
//
//   PT_WM_LOG=<path>   Log every wireless call to that file ("1" = ./pt_wm_log.txt). Two layers
//                      write here, interleaved in time order: the Platform::MP_* seam below
//                      (lines starting "mp") and Spirit Tracks's hooked WM library calls
//                      (lines starting "wm", games/st/frontend/src/st_hooks.cpp). With only
//                      this gate on, the hooks below answer exactly as the stubs did (every
//                      receive returns 0): logging changes no behaviour.
//   PT_LOCAL_LINK=1    Route the MP calls to the revived same-PC local wireless link
//                      (local_wireless.cpp), so two windows on one PC find each other through
//                      the emulated DS radio.
//
// With neither variable set, step_wireless_evidence_frame() installs nothing and the games
// behave exactly as before. Installed from the runtime's frame loop (runtime.cpp), beside the
// lid pulse, the same pattern as the other per-frame host services.

#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>

#include "local_wireless.hpp"
#include "ntr/wireless_hooks.hpp"
#include "runtime_internal.hpp"

namespace ntr {
namespace {

const char* log_env() {
    static const char* const e = std::getenv("PT_WM_LOG");
    return e;
}
bool env_on(const char* e) { return e && e[0] && std::strcmp(e, "0") != 0; }

bool link_on() {
    static const bool on = env_on(std::getenv("PT_LOCAL_LINK"));
    return on;
}

std::mutex g_log_mutex;
std::FILE* g_log_file = nullptr;
bool g_log_tried = false;

int64_t now_ms() {
    using namespace std::chrono;
    static const steady_clock::time_point start = steady_clock::now();
    return duration_cast<milliseconds>(steady_clock::now() - start).count();
}

std::FILE* log_file() {
    if (!g_log_tried) {
        g_log_tried = true;
        const char* e = log_env();
        const char* path = (e && std::strcmp(e, "1") == 0) ? "pt_wm_log.txt" : e;
        if (path) g_log_file = std::fopen(path, "a");
        if (!g_log_file) log("wireless evidence: PT_WM_LOG set but the log file could not be opened\n");
    }
    return g_log_file;
}

// One formatted evidence line (the caller supplies the "mp"/"wm" prefix and fields).
void log_line(const char* fmt, ...) {
    char body[512];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(body, sizeof body, fmt, ap);
    va_end(ap);
    std::lock_guard lock(g_log_mutex);
    if (std::FILE* f = log_file()) {
        std::fprintf(f, "[%9lld ms] %s\n", (long long)now_ms(), body);
        std::fflush(f);
    }
}

// ---- the evidence hooks table: logs (when gated) and forwards to the local link (when gated) ----

LocalWireless* link() { return link_on() ? LocalWireless::get() : nullptr; }

// Empty receives are polled constantly by the core; logging every one would bury the traffic
// that matters. Real traffic is logged line by line; empty polls are counted and summarised.
std::atomic<uint64_t> g_empty_recv{0}, g_empty_host{0}, g_empty_replies{0};
void count_empty(std::atomic<uint64_t>& counter, const char* fn) {
    if (!wireless_evidence_enabled()) return;
    if (counter.fetch_add(1, std::memory_order_relaxed) % 1024 == 1023)
        log_line("mp %s (1024 empty polls)", fn);
}

void ev_begin(void*) {
    if (LocalWireless* lw = link()) lw->begin();
    if (wireless_evidence_enabled()) log_line("mp MP_Begin link=%s", link_on() ? "on" : "off");
}
void ev_end(void*) {
    if (LocalWireless* lw = link()) lw->end();
    if (wireless_evidence_enabled()) log_line("mp MP_End");
}
int ev_send_packet(void*, const uint8_t* data, int len, uint64_t timestamp) {
    LocalWireless* lw = link();
    const int ret = lw ? lw->send_packet(const_cast<uint8_t*>(data), len, timestamp) : 0;
    if (wireless_evidence_enabled())
        log_line("mp MP_SendPacket len=%d ts=%llu -> %d", len, (unsigned long long)timestamp, ret);
    return ret;
}
int ev_recv_packet(void*, uint8_t* data, uint64_t* timestamp) {
    LocalWireless* lw = link();
    const int ret = lw ? lw->recv_packet(data, timestamp) : 0;
    if (ret > 0) {
        if (wireless_evidence_enabled())
            log_line("mp MP_RecvPacket len=%d ts=%llu", ret,
                     (unsigned long long)(timestamp ? *timestamp : 0));
    } else {
        count_empty(g_empty_recv, "MP_RecvPacket");
    }
    return ret;
}
int ev_send_cmd(void*, const uint8_t* data, int len, uint64_t timestamp) {
    LocalWireless* lw = link();
    const int ret = lw ? lw->send_cmd(const_cast<uint8_t*>(data), len, timestamp) : 0;
    if (wireless_evidence_enabled())
        log_line("mp MP_SendCmd len=%d ts=%llu -> %d", len, (unsigned long long)timestamp, ret);
    return ret;
}
int ev_send_reply(void*, const uint8_t* data, int len, uint64_t timestamp, uint16_t aid) {
    LocalWireless* lw = link();
    const int ret = lw ? lw->send_reply(const_cast<uint8_t*>(data), len, timestamp, aid) : 0;
    if (wireless_evidence_enabled())
        log_line("mp MP_SendReply len=%d ts=%llu aid=%u -> %d", len, (unsigned long long)timestamp,
                 unsigned(aid), ret);
    return ret;
}
int ev_send_ack(void*, const uint8_t* data, int len, uint64_t timestamp) {
    LocalWireless* lw = link();
    const int ret = lw ? lw->send_ack(const_cast<uint8_t*>(data), len, timestamp) : 0;
    if (wireless_evidence_enabled())
        log_line("mp MP_SendAck len=%d ts=%llu -> %d", len, (unsigned long long)timestamp, ret);
    return ret;
}
int ev_recv_host_packet(void*, uint8_t* data, uint64_t* timestamp) {
    LocalWireless* lw = link();
    const int ret = lw ? lw->recv_host_packet(data, timestamp) : 0;
    if (ret != 0) {
        if (wireless_evidence_enabled())
            log_line("mp MP_RecvHostPacket -> %d ts=%llu", ret,
                     (unsigned long long)(timestamp ? *timestamp : 0));
    } else {
        count_empty(g_empty_host, "MP_RecvHostPacket");
    }
    return ret;
}
uint16_t ev_recv_replies(void*, uint8_t* data, uint64_t timestamp, uint16_t aidmask) {
    LocalWireless* lw = link();
    const uint16_t ret = lw ? lw->recv_replies(data, timestamp, aidmask) : 0;
    if (ret != 0) {
        if (wireless_evidence_enabled())
            log_line("mp MP_RecvReplies ts=%llu aidmask=%04x -> %04x", (unsigned long long)timestamp,
                     unsigned(aidmask), unsigned(ret));
    } else {
        count_empty(g_empty_replies, "MP_RecvReplies");
    }
    return ret;
}

const WirelessPlatformHooks kEvidenceHooks = {nullptr, ev_begin,         ev_end,  ev_send_packet,
                                              ev_recv_packet, ev_send_cmd, ev_send_reply, ev_send_ack,
                                              ev_recv_host_packet, ev_recv_replies};

}  // namespace

bool wireless_evidence_enabled() { return env_on(log_env()); }

void wireless_evidence_log(const char* line) {
    if (wireless_evidence_enabled()) log_line("%s", line);
}

void step_wireless_evidence_frame() {
    static std::once_flag once;
    std::call_once(once, [] {
        if (!wireless_evidence_enabled() && !link_on()) return;  // the default: nothing installed
        set_wireless_platform_hooks(&kEvidenceHooks);
        int slot = -1;
        uint32_t running = 0;
        if (LocalWireless* lw = link()) {  // claim the slot now, not mid-session
            slot = lw->slot();
            running = lw->running();
        }
        log("wireless evidence: hooks installed (log %s, local link %s%s)\n",
            wireless_evidence_enabled() ? "on" : "off", link_on() ? "on" : "off",
            link_on() && !link() ? " - UNAVAILABLE on this platform" : "");
        if (wireless_evidence_enabled())
            log_line("evidence start: link=%s slot=%d others_running=%04x", link_on() ? "on" : "off",
                     slot, running);
    });
}

}  // namespace ntr
