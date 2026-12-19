#include "launcher_ux.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <system_error>

#include "title_music.hpp"

namespace fs = std::filesystem;

namespace gateway {

void OneShots::set(int slot, std::vector<int16_t> samples) {
    if (slot < 0 || slot >= kSlots) return;
    const std::lock_guard hold(lock_);
    buffers_[size_t(slot)] = std::move(samples);
    if (slot_ == slot) slot_ = -1;
}
bool OneShots::have(int slot) const {
    const std::lock_guard hold(lock_);
    return slot >= 0 && slot < kSlots && buffers_[size_t(slot)].size() >= 2;
}
bool OneShots::trigger(int slot, float gain, uint64_t now_ms) {
    const std::lock_guard hold(lock_);
    if (slot < 0 || slot >= kSlots || buffers_[size_t(slot)].size() < 2) return false;
    if (slot == last_slot_ && now_ms - last_ms_ < 90) return false;  // held repeat: one sound, not chatter
    slot_ = slot, at_ = 0, gain_ = gain, last_slot_ = slot, last_ms_ = now_ms;
    return true;
}
void OneShots::mute() {
    const std::lock_guard hold(lock_);
    slot_ = -1;
}
bool OneShots::active() const {
    const std::lock_guard hold(lock_);
    return slot_ >= 0;
}
void OneShots::mix(int16_t* out, size_t frames, int output_rate, float volume) {
    const std::lock_guard hold(lock_);
    if (slot_ < 0 || volume <= 0) return;
    const std::vector<int16_t>& b = buffers_[size_t(slot_)];
    const size_t n = b.size() / 2;
    const double step = double(kMusicRate) / double(output_rate);
    for (size_t i = 0; i < frames; i++, at_ += step) {
        if (at_ >= double(n)) { slot_ = -1; return; }
        const size_t a = size_t(at_), c = std::min(a + 1, n - 1);
        const float f = float(at_ - double(a));
        for (size_t ch = 0; ch < 2; ch++) {
            const float s = (float(b[a * 2 + ch]) + (float(b[c * 2 + ch]) - float(b[a * 2 + ch])) * f) * gain_ * volume;
            out[i * 2 + ch] = int16_t(std::clamp(float(out[i * 2 + ch]) + s, -32767.f, 32767.f));
        }
    }
}

bool SplashClock::step(double seconds, bool held) {
    if (!held) released = true;
    else if (released && skip_at < 0) skip_at = t;
    t += std::max(0.0, seconds);
    return t >= end();
}
float SplashClock::fade_out() const {
    return float(std::clamp((t - (end() - kFade)) / kFade, 0.0, 1.0));
}

namespace {
// Only the PNG the engine writes: 8-bit RGB, stored deflate, no filters.
// Anything else is not ours and is refused rather than guessed at.
bool read_own_png(const fs::path& path, std::vector<uint32_t>& px, int& w, int& h) {
    std::FILE* f = std::fopen(path.string().c_str(), "rb");
    if (!f) return false;
    std::vector<uint8_t> in;
    uint8_t buf[65536];
    for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) in.insert(in.end(), buf, buf + n);
    std::fclose(f);
    const auto be32 = [&](size_t at) {
        return uint32_t(in[at]) << 24 | uint32_t(in[at + 1]) << 16 | uint32_t(in[at + 2]) << 8 | in[at + 3];
    };
    if (in.size() < 33 || in[0] != 0x89 || std::memcmp(&in[1], "PNG", 3)) return false;
    std::vector<uint8_t> z;
    w = h = 0;
    for (size_t at = 8; at + 12 <= in.size();) {
        const uint32_t len = be32(at);
        if (len > in.size() || at + 12 + len > in.size()) return false;
        const char* type = reinterpret_cast<const char*>(&in[at + 4]);
        const uint8_t* body = &in[at + 8];
        if (!std::memcmp(type, "IHDR", 4)) {
            if (len < 13) return false;
            w = int(be32(at + 8)), h = int(be32(at + 12));
            if (body[8] != 8 || body[9] != 2 || body[12] != 0) return false;
        } else if (!std::memcmp(type, "IDAT", 4)) {
            z.insert(z.end(), body, body + len);
        }
        at += 12 + len;
    }
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096 || z.size() < 2) return false;
    std::vector<uint8_t> raw;
    for (size_t at = 2; at + 5 <= z.size();) {
        if ((z[at] >> 1) & 3) return false;  // compressed: not one of ours
        const size_t n = size_t(z[at + 1]) | size_t(z[at + 2]) << 8;
        if (at + 5 + n > z.size()) return false;
        raw.insert(raw.end(), z.begin() + long(at + 5), z.begin() + long(at + 5 + n));
        const bool last = z[at] & 1;
        at += 5 + n;
        if (last) break;
    }
    const size_t stride = 1 + size_t(w) * 3;
    if (raw.size() < stride * size_t(h)) return false;
    px.resize(size_t(w) * size_t(h));
    for (int y = 0; y < h; y++) {
        const uint8_t* row = &raw[size_t(y) * stride];
        if (row[0] != 0) return false;
        for (int x = 0; x < w; x++) {
            const uint8_t* p = row + 1 + x * 3;
            px[size_t(y) * w + x] = uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | 0xFF000000u;
        }
    }
    return true;
}
}  // namespace

bool load_continue_picture(const fs::path& path, bool bottom_half, Picture& out) {
    std::vector<uint32_t> px;
    int w = 0, h = 0;
    if (!read_own_png(path, px, w, h)) return false;
    const int y0 = bottom_half ? h / 2 : 0, hh = h - y0;
    if (w < 64 || hh < 48) return false;
    // A fade, a black frame or a plain colour is not a continue picture.
    double sum = 0, sum2 = 0;
    size_t n = 0;
    for (int y = y0; y < h; y += 3)
        for (int x = 0; x < w; x += 3) {
            const uint32_t p = px[size_t(y) * w + x];
            const double l = 0.299 * (p & 255) + 0.587 * (p >> 8 & 255) + 0.114 * (p >> 16 & 255);
            sum += l, sum2 += l * l, n++;
        }
    const double mean = sum / double(n), var = sum2 / double(n) - mean * mean;
    if (var < 64.0) return false;  // under 8 levels of spread: blank
    out.w = w, out.h = hh;
    out.px.assign(px.begin() + size_t(y0) * w, px.end());
    return true;
}

bool continue_picture(const fs::path& states, Picture& out) {
    std::error_code ec;
    const fs::path state = states / "resume.state";
    if (!fs::is_regular_file(state, ec)) return false;
    const auto fresh = [&](const fs::path& p) {
        std::error_code e1, e2;
        const auto a = fs::last_write_time(state, e1), b = fs::last_write_time(p, e2);
        if (e1 || e2) return false;
        const auto d = a > b ? a - b : b - a;
        return d < std::chrono::minutes(10);
    };
    // The current-scale bottom screen when the game wrote one, else the
    // bottom half of the resume thumbnail that already exists.
    if (fresh(states / "resume_bottom.png") && load_continue_picture(states / "resume_bottom.png", false, out)) return true;
    return fresh(states / "resume.png") && load_continue_picture(states / "resume.png", true, out);
}

}  // namespace gateway
