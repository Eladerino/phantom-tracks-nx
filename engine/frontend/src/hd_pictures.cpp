// HD pictures, made and kept (hd_pictures.hpp).
#include "hd_pictures.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <system_error>

#include "texfilter.h"

namespace ntr::hd {
namespace fs = std::filesystem;

namespace {

constexpr int kPad = 2;  // (the filters look two pixels round each)

int filter_mode(Method m, int scale) {
    if (m == kXbr) return scale == 2 ? TF_XBR2 : scale == 3 ? TF_XBR3 : scale == 4 ? TF_XBR4 : TF_OFF;
    if (m == kHqx) return scale == 2 ? TF_HQ2 : scale == 3 ? TF_HQ3 : scale == 4 ? TF_HQ4 : TF_OFF;
    return TF_OFF;
}

bool whole(const RomPicture& p) { return !p.empty() && p.argb.size() == size_t(p.w) * size_t(p.h); }

// The picture with kPad pixels more each side: what is beside its edge.
RomPicture bordered(const RomPicture& p, Edge edge) {
    RomPicture out;
    out.w = p.w + 2 * kPad, out.h = p.h + 2 * kPad;
    out.argb.assign(size_t(out.w) * size_t(out.h), 0);
    for (int y = 0; y < out.h; y++)
        for (int x = 0; x < out.w; x++) {
            int sx = x - kPad, sy = y - kPad;
            if (edge == Edge::Clear) {
                if (sx < 0 || sy < 0 || sx >= p.w || sy >= p.h) continue;
            } else if (edge == Edge::Wrap) {
                sx = ((sx % p.w) + p.w) % p.w, sy = ((sy % p.h) + p.h) % p.h;
            } else {
                sx = std::clamp(sx, 0, p.w - 1), sy = std::clamp(sy, 0, p.h - 1);
            }
            out.argb[size_t(y) * size_t(out.w) + size_t(x)] = p.argb[size_t(sy) * size_t(p.w) + size_t(sx)];
        }
    return out;
}

RomPicture filtered(const RomPicture& from, int mode, int scale, int w, int h) {
    std::vector<uint32_t> big(from.argb.size() * size_t(scale) * size_t(scale));
    if (!texfilter_argb(mode, from.argb.data(), from.w, from.h, big.data())) return {};
    RomPicture out;
    out.w = w * scale, out.h = h * scale;
    out.argb.resize(size_t(out.w) * size_t(out.h));
    const size_t row = size_t(from.w) * size_t(scale);
    for (int y = 0; y < out.h; y++)
        std::copy_n(&big[size_t(y + kPad * scale) * row + size_t(kPad * scale)], out.w, &out.argb[size_t(y) * size_t(out.w)]);
    return out;
}

// Each pixel as a square of its own (a piece that could not be enlarged).
RomPicture squares(const RomPicture& p, int scale) {
    RomPicture out;
    out.w = p.w * scale, out.h = p.h * scale;
    out.argb.resize(size_t(out.w) * size_t(out.h));
    for (int y = 0; y < out.h; y++)
        for (int x = 0; x < out.w; x++)
            out.argb[size_t(y) * size_t(out.w) + size_t(x)] = p.argb[size_t(y / scale) * size_t(p.w) + size_t(x / scale)];
    return out;
}

// ---- the made file: a line of text (what it was made from), then each picture ----

uint64_t hash(const void* data, size_t n, uint64_t h = 0xCBF29CE484222325ull) {  // (FNV-1a, 64 bits)
    const auto* p = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < n; i++) h = (h ^ p[i]) * 0x100000001B3ull;
    return h;
}

uint64_t source_hash(const Source& s) {
    const int32_t head[4] = {s.picture.w, s.picture.h, s.scale, int32_t(s.edge)};
    return hash(s.picture.argb.data(), s.picture.argb.size() * 4, hash(head, sizeof head));
}

std::string head_line(const Request& r) {
    uint64_t h = hash(nullptr, 0);
    for (const Source& s : r.sources) {
        const uint64_t one = source_hash(s);
        h = hash(&one, sizeof one, h);
    }
    char text[64];
    std::snprintf(text, sizeof text, " sources %d %016llx\n", int(r.sources.size()), static_cast<unsigned long long>(h));
    return "PTHD 1 rom " + r.rom + " method " + std::to_string(int(r.method)) + " version " + std::to_string(kVersion) + text;
}

void put_number(std::vector<uint8_t>& out, uint32_t v) {  // (7 bits a byte, the lowest first)
    while (v >= 0x80) out.push_back(uint8_t(v | 0x80)), v >>= 7;
    out.push_back(uint8_t(v));
}
bool get_number(const std::vector<uint8_t>& in, size_t& at, uint32_t& v) {
    v = 0;
    for (int shift = 0; shift < 35; shift += 7) {
        if (at >= in.size()) return false;
        const uint8_t b = in[at++];
        v |= uint32_t(b & 0x7F) << shift;
        if (!(b & 0x80)) return true;
    }
    return false;
}

// Runs: a number (its length, twice, plus 1 when it is the same as the row above), else the one colour it has.
void pack(const RomPicture& p, std::vector<uint8_t>& out) {
    put_number(out, uint32_t(p.w)), put_number(out, uint32_t(p.h));
    const size_t n = p.argb.size(), w = size_t(p.w);
    const auto above = [&](size_t i) { return i >= w && p.argb[i] == p.argb[i - w]; };
    for (size_t i = 0; i < n;) {
        size_t same = 0, one = 1;
        while (i + same < n && above(i + same)) same++;
        while (i + one < n && p.argb[i + one] == p.argb[i]) one++;
        if (same >= one) {
            put_number(out, uint32_t(same) << 1 | 1u), i += same;
        } else {
            put_number(out, uint32_t(one) << 1);
            for (int b = 0; b < 4; b++) out.push_back(uint8_t(p.argb[i] >> (b * 8)));
            i += one;
        }
    }
}
bool unpack_picture(const std::vector<uint8_t>& in, size_t& at, int w, int h, RomPicture& p) {
    uint32_t pw = 0, ph = 0;
    if (!get_number(in, at, pw) || !get_number(in, at, ph) || int(pw) != w || int(ph) != h) return false;
    p.w = w, p.h = h;
    p.argb.assign(size_t(w) * size_t(h), 0);
    for (size_t i = 0; i < p.argb.size();) {
        uint32_t v = 0;
        if (!get_number(in, at, v)) return false;
        const size_t len = v >> 1;
        if (len == 0 || len > p.argb.size() - i) return false;
        if (v & 1) {
            if (i < size_t(w)) return false;
            for (size_t k = 0; k < len; k++) p.argb[i + k] = p.argb[i + k - size_t(w)];
        } else {
            if (in.size() - at < 4) return false;
            const uint32_t c = uint32_t(in[at]) | uint32_t(in[at + 1]) << 8 | uint32_t(in[at + 2]) << 16 | uint32_t(in[at + 3]) << 24;
            at += 4;
            std::fill_n(p.argb.begin() + std::ptrdiff_t(i), len, c);
        }
        i += len;
    }
    return true;
}

bool read_back(const fs::path& file, const std::string& head, const std::vector<Source>& sources,
               std::vector<RomPicture>& out) {
    std::ifstream f(file, std::ios::binary);
    if (!f) return false;
    const std::vector<uint8_t> in((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (in.size() < head.size() + 8 || std::memcmp(in.data(), head.data(), head.size()) != 0) return false;
    uint64_t sum = 0;
    for (int b = 0; b < 8; b++) sum |= uint64_t(in[in.size() - 8 + size_t(b)]) << (b * 8);
    if (sum != hash(in.data(), in.size() - 8)) return false;  // (cut short, or damaged)
    size_t at = head.size();
    std::vector<RomPicture> got(sources.size());
    for (size_t i = 0; i < sources.size(); i++) {
        const Source& s = sources[i];
        if (s.picture.empty()) continue;
        if (!unpack_picture(in, at, s.picture.w * s.scale, s.picture.h * s.scale, got[i])) return false;
    }
    out = std::move(got);
    return true;
}

// Written beside it and moved into place, so a program closed meanwhile leaves the old file or none.
bool keep(const fs::path& file, const std::string& head, const std::vector<RomPicture>& pictures) {
    std::vector<uint8_t> out(head.begin(), head.end());
    for (const RomPicture& p : pictures)
        if (!p.empty()) pack(p, out);
    const uint64_t sum = hash(out.data(), out.size());
    for (int b = 0; b < 8; b++) out.push_back(uint8_t(sum >> (b * 8)));
    std::error_code ec;
    fs::create_directories(file.parent_path(), ec);
    fs::path part = file;
    part += ".part";
    {
        std::ofstream f(part, std::ios::binary | std::ios::trunc);
        f.write(reinterpret_cast<const char*>(out.data()), std::streamsize(out.size()));
        f.close();
        if (!f) {
            fs::remove(part, ec);
            return false;
        }
    }
    fs::rename(part, file, ec);
    if (!ec) return true;
    fs::remove(part, ec);
    return false;
}

// Where a spot's pixels are in the atlas: copied from it, or put in the larger one.
RomPicture taken(const Atlas& a, const Spot& s) {
    RomPicture p;
    if (!a.px || s.empty() || s.x < 0 || s.y < 0 || s.x + s.w > a.w || s.y + s.h > a.h ||
        a.px->size() < size_t(a.w) * size_t(a.h))
        return p;
    p.w = s.w, p.h = s.h;
    p.argb.resize(size_t(s.w) * size_t(s.h));
    for (int y = 0; y < s.h; y++)
        std::copy_n(&(*a.px)[size_t(s.y + y) * size_t(a.w) + size_t(s.x)], s.w, &p.argb[size_t(y) * size_t(s.w)]);
    return p;
}
void put(std::vector<uint32_t>& out, const Atlas& a, int scale, const Spot& s, const RomPicture& p) {
    if (p.w != s.w * scale || p.h != s.h * scale) return;
    const size_t row = size_t(a.w) * size_t(scale);
    for (int y = 0; y < p.h; y++)
        std::copy_n(&p.argb[size_t(y) * size_t(p.w)], p.w, &out[size_t(s.y * scale + y) * row + size_t(s.x * scale)]);
}
RomPicture plain_spot(const Atlas& a, const Spot& s, int scale) {
    const RomPicture from = taken(a, s);
    if (from.empty()) return {};
    RomPicture p = enlarge_plain(from, scale, s.edge == Edge::Wrap ? Edge::Wrap : Edge::Repeat);
    return p.empty() ? squares(from, scale) : p;
}

}  // namespace

RomPicture enlarge(const RomPicture& p, Method method, int scale, Edge edge) {
    const int mode = filter_mode(method, scale);
    if (mode == TF_OFF || !whole(p)) return {};
    return filtered(bordered(p, edge), mode, scale, p.w, p.h);
}

RomPicture enlarge_plain(const RomPicture& p, int scale, Edge edge) {
    const int mode = filter_mode(kXbr, scale);
    if (mode == TF_OFF || !whole(p)) return {};
    // (the DS's colours at the 3D textures' 6 bits a channel, and back, as texfilter_run() does)
    const auto six = [](uint32_t c) { return (c & 0xFC) | (c >> 6 & 3); };
    RomPicture from = bordered(p, edge);
    for (uint32_t& v : from.argb)
        v = ((v >> 27) << 3 | v >> 29) << 24 | six(v >> 16 & 0xFF) << 16 | six(v >> 8 & 0xFF) << 8 | six(v & 0xFF);
    RomPicture out = filtered(from, mode, scale, p.w, p.h);
    const auto back = [](uint32_t c) {
        c = (c * 63 + 127) / 255;
        return c << 2 | c >> 4;
    };
    for (uint32_t& v : out.argb)
        v = ((v >> 24) >= 128 ? 0xFF000000u : 0u) | back(v >> 16 & 0xFF) << 16 | back(v >> 8 & 0xFF) << 8 | back(v & 0xFF);
    return out;
}

RomPicture fitted(const RomPicture& p, int w, int h) {
    RomPicture out;
    if (!whole(p) || w <= 0 || h <= 0) return out;
    out.w = w, out.h = h;
    out.argb.assign(size_t(w) * size_t(h), 0);
    const double k = std::min(double(w) / p.w, double(h) / p.h);
    const int dw = std::clamp(int(p.w * k + 0.5), 1, w), dh = std::clamp(int(p.h * k + 0.5), 1, h);
    const int ox = (w - dw) / 2, oy = (h - dh) / 2;
    // Each pixel the average of what is under it, by how much of each it covers, colours weighted by how solid they are.
    // (Drawn larger than it is: its own pixels, blended only where two meet.)
    for (int y = 0; y < dh; y++) {
        const double y0 = double(y) * p.h / dh, y1 = double(y + 1) * p.h / dh;
        for (int x = 0; x < dw; x++) {
            const double x0 = double(x) * p.w / dw, x1 = double(x + 1) * p.w / dw;
            double a = 0, c[3] = {}, area = 0, flat[3] = {};
            for (int sy = int(y0); sy < p.h && sy < y1; sy++) {
                const double wy = std::min(y1, sy + 1.0) - std::max(y0, double(sy));
                for (int sx = int(x0); sx < p.w && sx < x1; sx++) {
                    const double part = wy * (std::min(x1, sx + 1.0) - std::max(x0, double(sx)));
                    if (part <= 0) continue;
                    const uint32_t v = p.argb[size_t(sy) * size_t(p.w) + size_t(sx)];
                    const double solid = part * (v >> 24);
                    area += part, a += solid;
                    for (int b = 0; b < 3; b++) {
                        c[b] += solid * (v >> (b * 8) & 0xFF);
                        flat[b] += part * (v >> (b * 8) & 0xFF);
                    }
                }
            }
            if (area <= 0) continue;
            uint32_t v = uint32_t(std::clamp(a / area + 0.5, 0.0, 255.0)) << 24;
            for (int b = 0; b < 3; b++)
                v |= uint32_t(std::clamp((a > 0 ? c[b] / a : flat[b] / area) + 0.5, 0.0, 255.0)) << (b * 8);
            out.argb[size_t(oy + y) * size_t(w) + size_t(ox + x)] = v;
        }
    }
    return out;
}

Result make(const Request& r) {
    Result out;
    out.method = r.method;
    out.pictures.resize(r.sources.size());
    if (r.method <= kOff || r.method >= kMethods) return out;
    try {
        const std::string head = head_line(r);
        const fs::path file = r.folder / "made" / (r.set + (r.method == kXbr ? "-xbr" : "-hqx") + ".hdp");
        if (read_back(file, head, r.sources, out.pictures)) {
            for (const RomPicture& p : out.pictures) out.kept += !p.empty();
        } else {
            for (size_t i = 0; i < r.sources.size(); i++) {
                const Source& s = r.sources[i];
                if (s.picture.empty()) continue;
                out.pictures[i] = enlarge(s.picture, r.method, s.scale, s.edge);
                if (!out.pictures[i].empty()) {
                    out.made++;
                    continue;
                }
                out.failed++;
                std::fprintf(stderr, "HD pictures: %s %s (%dx%d) could not be made, the DS's own is drawn\n", r.set.c_str(),
                             s.name.empty() ? "a letter" : s.name.c_str(), s.picture.w, s.picture.h);
            }
            if (!out.failed && out.made && !keep(file, head, out.pictures))
                std::fprintf(stderr, "HD pictures: cannot write %s: they are made again next time\n", file.string().c_str());
        }
        // The player's own, over the made ones.
        std::error_code ec;
        if (r.read_png && fs::is_directory(r.folder, ec))
            for (size_t i = 0; i < r.sources.size(); i++) {
                const Source& s = r.sources[i];
                if (s.name.empty() || s.picture.empty()) continue;
                const fs::path own = r.folder / (s.name + ".png");
                if (!fs::is_regular_file(own, ec)) continue;
                RomPicture p = fitted(r.read_png(own), s.picture.w * s.scale, s.picture.h * s.scale);
                if (p.empty()) {
                    std::fprintf(stderr, "HD pictures: %s.png in the hd-ui folder cannot be read, the made one is drawn\n",
                                 s.name.c_str());
                    continue;
                }
                out.pictures[i] = std::move(p), out.own++;
            }
        std::fprintf(stderr, "HD pictures: %s, %s: %d made, %d kept from before, %d the player's own, %d failed\n",
                     r.set.c_str(), r.method == kXbr ? "xBR" : "HQx", out.made, out.kept, out.own, out.failed);
    } catch (const std::exception& e) {  // (out of memory, a folder that cannot be read)
        std::fprintf(stderr, "HD pictures: %s stopped (%s), the DS's own are drawn\n", r.set.c_str(), e.what());
        out.pictures.assign(r.sources.size(), {});
        out.made = out.kept = out.own = 0, out.failed = int(r.sources.size());
    }
    return out;
}

MenuHd make_menu(const MenuPictures& menu, Request r) {
    static const char* const kNames[kArtSlots] = {"emblem-1", "emblem-2", "emblem-3", "pointer", "section-1", "section-2"};
    r.sources.clear();
    for (size_t i = 0; i < size_t(kArtSlots); i++)
        r.sources.push_back({kNames[i], menu.slot[i].empty() ? RomPicture{} : menu.full[i], kMenuScale, Edge::Clear});
    r.sources.push_back({"bubble", menu.bubble, kMenuScale, Edge::Clear});
    r.sources.push_back({"rupee", menu.rupee, kMenuScale, Edge::Clear});
    Result got = make(r);
    MenuHd out;
    out.method = r.method;
    for (size_t i = 0; i < size_t(kArtSlots); i++) out.slot[i] = std::move(got.pictures[i]);
    out.bubble = std::move(got.pictures[size_t(kArtSlots)]), out.rupee = std::move(got.pictures[size_t(kArtSlots) + 1]);
    return out;
}

std::vector<uint32_t> atlas_plain(const Atlas& a, int scale) {
    std::vector<uint32_t> out(size_t(a.w) * size_t(scale) * size_t(a.h) * size_t(scale), 0);
    for (const Spot& s : a.spots)
        if (!s.empty()) put(out, a, scale, s, plain_spot(a, s, scale));
    return out;
}

std::vector<uint32_t> atlas_made(const Atlas& a, int scale, Request r, Result* result) {
    r.sources.assign(a.spots.size(), {});
    for (size_t i = 0; i < a.spots.size(); i++) {
        const Spot& s = a.spots[i];
        if (s.shadow_of >= 0) continue;  // (from its picture, below)
        r.sources[i] = {s.name, taken(a, s), scale, s.edge};
    }
    Result got = make(r);
    std::vector<uint32_t> out(size_t(a.w) * size_t(scale) * size_t(a.h) * size_t(scale), 0);
    for (size_t i = 0; i < a.spots.size(); i++) {
        const Spot& s = a.spots[i];
        if (s.empty()) continue;
        if (s.shadow_of < 0) {
            put(out, a, scale, s, got.pictures[i].empty() ? plain_spot(a, s, scale) : got.pictures[i]);
        } else if (size_t(s.shadow_of) < got.pictures.size() && !got.pictures[size_t(s.shadow_of)].empty()) {
            RomPicture p = got.pictures[size_t(s.shadow_of)];
            for (uint32_t& v : p.argb) v = (v >> 24) * (s.shadow >> 24) / 255 << 24 | (s.shadow & 0xFFFFFF);
            put(out, a, scale, s, p);
        } else {
            put(out, a, scale, s, plain_spot(a, s, scale));
        }
    }
    if (result) *result = std::move(got);
    return out;
}

}  // namespace ntr::hd
