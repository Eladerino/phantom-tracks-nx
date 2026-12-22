// fast_cores.hpp -- keeps the game thread off a phone's small, slow cores.
//
// The game thread works for part of each frame, then sleeps until the next one (pace). Android's scheduler takes that
// for a light load and moves the thread to a small core now and then, for a few frames at a time. On a Moto G Stylus
// 2025 a frame's 5-6 ms of work then takes 24-38 ms: 51-55 fps, with gaps in the sound. With no sleep between frames
// the same scene runs at 96 fps and is never moved. The performance hint (perf_hint.hpp) does not prevent it.
//
// So the thread is limited to the other cores (sched_setaffinity, which an app may use on its own threads). Android
// can undo that when the app goes to the background and comes back, so it is looked at again about once a second.
// Anywhere but Android every call here does nothing.
#pragma once

#include <cstdint>
#include <vector>

#ifdef __ANDROID__
#include <sched.h>
#include <unistd.h>
#include <algorithm>
#include <cstdio>
#endif

namespace ntr {

// The cores to keep to, a bit each: all but the slowest kind. `speeds`: each core's speed, any one unit (0: not known,
// that core is left out). 0, keep every core, when the cores are much alike (the slowest has 3/4 of the fastest's
// speed or more) or fewer than two would be left.
inline uint64_t fast_core_mask(const std::vector<long>& speeds) {
    long slowest = 0, fastest = 0;
    for (long s : speeds) {
        if (s <= 0) continue;
        if (!slowest || s < slowest) slowest = s;
        if (s > fastest) fastest = s;
    }
    if (!slowest || slowest >= fastest - fastest / 4) return 0;
    uint64_t mask = 0;
    int count = 0;
    for (size_t i = 0; i < speeds.size() && i < 64; i++)
        if (speeds[i] > slowest) mask |= uint64_t(1) << i, count++;
    return count >= 2 ? mask : 0;
}

class FastCores {
public:
    // Call once per frame on the game thread.
    void frame() {
#ifdef __ANDROID__
        if (frames_++ % 60 != 0) return;
        if (frames_ == 1) {
            mask_ = fast_core_mask(read_speeds());
            if (!mask_) std::fprintf(stderr, "fast cores: every core is used (much alike, or not known)\n");
        }
        if (!mask_) return;
        cpu_set_t now, want;
        CPU_ZERO(&now);
        CPU_ZERO(&want);
        if (sched_getaffinity(0, sizeof now, &now) != 0) return;
        bool slow = false;
        for (int i = 0; i < 64; i++) {
            const bool fast = (mask_ >> i) & 1;
            if (fast) CPU_SET(i, &want);
            slow |= !fast && CPU_ISSET(i, &now);
        }
        if (!slow) return;
        const bool ok = sched_setaffinity(0, sizeof want, &want) == 0;  // (refused in the background: asked again)
        if (!logged_ || ok != ok_)
            std::fprintf(stderr, "fast cores: the game thread %s cores %llx\n", ok ? "keeps to" : "could not be kept to",
                         (unsigned long long)mask_);
        logged_ = true, ok_ = ok;
#endif
    }

private:
#ifdef __ANDROID__
    // Each core's speed: the kernel's own measure (cpu_capacity), or its highest clock where that is not there. One
    // measure for all the cores, so the two are never compared.
    static std::vector<long> read_speeds() {
        const int n = int(std::clamp(sysconf(_SC_NPROCESSORS_CONF), 0L, 64L));
        for (const char* name : {"cpu_capacity", "cpufreq/cpuinfo_max_freq"}) {
            std::vector<long> speeds(size_t(n), 0L);
            bool any = false;
            for (int i = 0; i < n; i++) {
                char path[96];
                std::snprintf(path, sizeof path, "/sys/devices/system/cpu/cpu%d/%s", i, name);
                if (std::FILE* f = std::fopen(path, "r")) {
                    if (std::fscanf(f, "%ld", &speeds[size_t(i)]) != 1) speeds[size_t(i)] = 0;
                    std::fclose(f);
                    any |= speeds[size_t(i)] > 0;
                }
            }
            if (any) return speeds;
        }
        return {};
    }

    uint64_t mask_ = 0;
    uint32_t frames_ = 0;
    bool logged_ = false, ok_ = false;
#endif
};

}  // namespace ntr
