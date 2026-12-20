#include "gateway.hpp"

#include "ntr/game_registry.hpp"  // the games' ROM tables and the shared lookup (engine/common)

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;

namespace gateway {

const Game kGames[2] = {
    {"ph", "Phantom Hourglass", {"AZEE", "AZEP"}, "azee.nds", "azee.sav", "AZEE", -1},
    {"st", "Spirit Tracks", {"BKIE", "BKIP"}, "bkie.nds", "bkie.sav", "BKIE", 0},
};

namespace {

struct Close {
    void operator()(std::FILE* f) const { std::fclose(f); }
};
using File = std::unique_ptr<std::FILE, Close>;

std::string read_text(const fs::path& p) {
    File f(std::fopen(p.string().c_str(), "rb"));
    if (!f) return {};
    char buf[512];
    std::string s(buf, std::fread(buf, 1, sizeof buf, f.get()));
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
    return s;
}

bool is_rom_of(const fs::path& p, const Game& g) {
    File f(std::fopen(p.string().c_str(), "rb"));
    char header[16];
    if (!f || std::fread(header, 1, sizeof header, f.get()) != sizeof header) return false;
    return !std::memcmp(header + 12, g.codes[0], 4) || !std::memcmp(header + 12, g.codes[1], 4);
}

bool is_file(const fs::path& p) {
    std::error_code ec;
    return fs::is_regular_file(p, ec);
}

fs::path packed_program(const Places& at, const Game& g) { return at.packed / (std::string(g.id) + ".nro"); }
fs::path packed_stamp(const Places& at, const Game& g) { return at.packed / (std::string(g.id) + ".txt"); }

// SHA-256 (FIPS 180-4), the same implementation the PC updater checks its downloads with
// (engine/frontend/src/pc_updater.cpp), kept here because the gateway links none of the frontend.
class Sha256 {
public:
    void update(const uint8_t* p, size_t n) {
        len_ += n;
        while (n > 0) {
            const size_t take = std::min(n, size_t(64) - used_);
            std::memcpy(block_ + used_, p, take);
            used_ += take, p += take, n -= take;
            if (used_ == 64) compress(), used_ = 0;
        }
    }
    std::string hex() {
        const uint64_t bits = len_ * 8;
        const uint8_t one = 0x80, zero = 0;
        update(&one, 1);
        while (used_ != 56) update(&zero, 1);
        uint8_t lb[8];
        for (int i = 0; i < 8; i++) lb[i] = uint8_t(bits >> (56 - 8 * i));
        update(lb, 8);
        static const char* kHex = "0123456789abcdef";
        std::string out;
        for (uint32_t v : h_)
            for (int s = 28; s >= 0; s -= 4) out.push_back(kHex[(v >> s) & 0xF]);
        return out;
    }

private:
    static uint32_t rotr(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
    void compress() {
        static constexpr uint32_t k[64] = {
            0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
            0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
            0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
            0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
            0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
            0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
            0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
            0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
        uint32_t w[64];
        for (int i = 0; i < 16; i++)
            w[i] = uint32_t(block_[4 * i]) << 24 | uint32_t(block_[4 * i + 1]) << 16 | uint32_t(block_[4 * i + 2]) << 8 |
                   uint32_t(block_[4 * i + 3]);
        for (int i = 16; i < 64; i++) {
            const uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = h_[0], b = h_[1], c = h_[2], d = h_[3], e = h_[4], f = h_[5], g = h_[6], h = h_[7];
        for (int i = 0; i < 64; i++) {
            const uint32_t t1 = h + (rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25)) + ((e & f) ^ (~e & g)) + k[i] + w[i];
            const uint32_t t2 = (rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
            h = g, g = f, f = e, e = d + t1, d = c, c = b, b = a, a = t1 + t2;
        }
        h_[0] += a, h_[1] += b, h_[2] += c, h_[3] += d, h_[4] += e, h_[5] += f, h_[6] += g, h_[7] += h;
    }
    uint32_t h_[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    uint8_t block_[64] = {};
    size_t used_ = 0;
    uint64_t len_ = 0;
};

// ---- the ROM check: the one the games run at boot, run here so the refusal happens at the picker ----

// The pairing, as the games state it: PH's module check is the game code alone (its main.cpp), ST's is
// the game code and the revision together (its main.cpp, over the same table).
bool pairs_with_module(const Game& g, const char* code, int revision) {
    return code && std::string(code) == g.module_code && (g.module_revision < 0 || revision == g.module_revision);
}

std::string region_base(const char* region) {  // "USA (D-pad patch)" -> "USA"
    std::string r = region ? region : "";
    if (const size_t p = r.find(" ("); p != std::string::npos) r.erase(p);
    return r;
}

// What the check found, named as the picker names it: the variant, with its revision where that is the
// point. `code` is the dump's game code (the table entry's, or the header's for an unlisted dump).
std::string found_name(const Game& g, const char* code, int revision, const ntr::KnownRom* k) {
    if (code && std::string(code) == g.codes[1])  // the Europe code
        return "Europe" + (revision > 0 ? " (Rev " + std::to_string(revision) + ")" : "");
    if (revision > 0) return "Rev " + std::to_string(revision);
    return k ? region_base(k->region) : "USA";
}

// The dump this build takes, from the module's own entry in the game's table (never a second list).
std::string supported_name(const Game& g, std::span<const ntr::KnownRom> table) {
    for (const ntr::KnownRom& r : table)
        if (r.supported && pairs_with_module(g, r.game_code, r.revision)) {
            std::string s = region_base(r.region);
            if (g.module_revision >= 0) s += " (Rev " + std::to_string(g.module_revision) + ")";
            return s;
        }
    return g.module_revision >= 0 ? "USA (Rev " + std::to_string(g.module_revision) + ")" : "USA";
}

void check_rom(Status& s, const Game& g) {
    const ntr::GameDescriptor* d = ntr::game::find_game(g.id);
    const std::span<const ntr::KnownRom> table = d ? d->known_roms : std::span<const ntr::KnownRom>{};
    s.rom_supported = supported_name(g, table);
    const auto not_recognised = [&] {
        s.rom_state = Rom::Unknown;
        s.rom_note = "This dump is not recognised. The supported dump is " + s.rom_supported + ".";
    };
    // The header: the game code (find_rom has matched it to this game) and the ROM version byte (0x1E).
    char header[0x20] = {};
    {
        File f(std::fopen(s.rom.string().c_str(), "rb"));
        if (!f || std::fread(header, 1, sizeof header, f.get()) != sizeof header) return not_recognised();
    }
    const std::string code(header + 12, 4);
    const int revision = uint8_t(header[0x1E]);
    // The whole dump, looked up exactly as the game looks it up at boot: engine/common's shared lookup
    // over this game's own table (by SHA-1, else by CRC-32 and size for the entries without a SHA-1).
    std::vector<uint8_t> bytes;
    {
        std::ifstream f(s.rom, std::ios::binary | std::ios::ate);
        const std::streamoff size = f ? static_cast<std::streamoff>(f.tellg()) : std::streamoff(-1);
        if (size > 0) {
            bytes.resize(size_t(size));
            f.seekg(0);
            if (!f.read(reinterpret_cast<char*>(bytes.data()), size)) bytes.clear();
        }
    }
    const ntr::KnownRom* k = bytes.empty() ? nullptr : ntr::game::find_known_rom_in(table, bytes);
    if (k && k->supported && pairs_with_module(g, k->game_code, k->revision)) {
        s.rom_state = Rom::Ok;  // a supported dump: the picker shows exactly what it showed before
        return;
    }
    if (k || !pairs_with_module(g, code.c_str(), revision)) {
        // Listed but not this build's release, or unlisted but its header names a release this build
        // does not take: the game refuses either at boot, so the picker refuses here, once, in words.
        s.rom_state = Rom::Refused;
        s.rom_found = k ? found_name(g, k->game_code, k->revision, k) : found_name(g, code.c_str(), revision, nullptr);
        s.rom_note = s.rom_found + " dump, not supported yet. The supported dump is " + s.rom_supported + ".";
        return;
    }
    not_recognised();
}

}  // namespace

std::string sha256_hex(const std::string& data) {
    Sha256 h;
    h.update(reinterpret_cast<const uint8_t*>(data.data()), data.size());
    return h.hex();
}

std::string sha256_file_hex(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return {};
    Sha256 h;
    std::vector<char> buf(65536);
    while (f) {
        f.read(buf.data(), std::streamsize(buf.size()));
        const std::streamsize n = f.gcount();
        if (n > 0) h.update(reinterpret_cast<const uint8_t*>(buf.data()), size_t(n));
    }
    if (f.bad()) return {};
    return h.hex();
}

fs::path find_rom(const Places& at, const Game& g) {
    const fs::path dir = at.game_dir(g) / "rom";
    for (const char* code : g.codes) {
        std::string name = code;
        std::transform(name.begin(), name.end(), name.begin(), [](char c) { return char(c - 'A' + 'a'); });
        if (const fs::path p = dir / (name + ".nds"); is_rom_of(p, g)) return p;
    }
    std::vector<fs::path> found;
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        std::string ext = it->path().extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        if (ext == ".nds" && is_rom_of(it->path(), g)) found.push_back(it->path());
    }
    std::sort(found.begin(), found.end());  // (the same one every time, whatever the folder's order)
    return found.empty() ? fs::path() : found.front();
}

// A stamp is two lines: the program's SHA-256, and its version as shown.
Status look(const Places& at, const Game& g) {
    Status s;
    const std::string want = read_text(packed_stamp(at, g));
    s.packed = !want.empty() && is_file(packed_program(at, g));
    if (const size_t nl = want.find('\n'); nl != std::string::npos) s.version = want.substr(nl + 1);
    if (is_file(at.program(g))) {
        s.program = Program::Old;
        // Ready takes more than the two stamps agreeing: the stamp's first line is the packed program's
        // SHA-256 (pack.cmake), so hash the program on the card and compare. A damaged or swapped program
        // of the right size, under a stamp that survived, is Old (unpack it again), never Ready.
        if (s.packed && read_text(at.stamp(g)) == want &&
            sha256_file_hex(at.program(g)) == want.substr(0, want.find('\n')))
            s.program = Program::Ready;
    }
    s.rom = find_rom(at, g);
    if (!s.rom.empty()) check_rom(s, g);
    std::error_code ec;
    for (const char* code : g.codes) {
        std::string name = code;
        std::transform(name.begin(), name.end(), name.begin(), [](char c) { return char(c - 'A' + 'a'); });
        s.save |= is_file(at.game_dir(g) / "data" / "saves" / (name + ".sav"));
    }
    s.resume = is_file(at.game_dir(g) / "data" / "states" / "resume.state");
    if (s.resume) s.resume_time = read_text(at.game_dir(g) / "data" / "states" / "resume.txt");
    return s;
}

bool install(const Places& at, const Game& g, const std::function<bool(float)>& progress, std::string& error) {
    std::error_code ec;
    fs::create_directories(at.home(), ec);
    fs::create_directories(at.game_dir(g) / "rom", ec);  // (so there is a folder to put the ROM in)
    const fs::path part = at.program(g).string() + ".part";
    const std::string stamp = read_text(packed_stamp(at, g));
    File in(std::fopen(packed_program(at, g).string().c_str(), "rb"));
    if (!in || stamp.empty()) return error = "this NRO does not hold the game", false;
    std::fseek(in.get(), 0, SEEK_END);
    const long size = std::ftell(in.get());
    std::fseek(in.get(), 0, SEEK_SET);
    fs::remove(at.stamp(g), ec);  // (from here on the program is not whole until the new stamp is there)
    File out(std::fopen(part.string().c_str(), "wb"));
    if (!out) return error = "cannot write to " + at.home().string(), false;
    std::vector<char> buf(1 << 20);
    long done = 0;
    bool ok = true;
    while (ok && done < size) {
        const size_t n = std::fread(buf.data(), 1, buf.size(), in.get());
        if (n == 0 || std::fwrite(buf.data(), 1, n, out.get()) != n) {
            error = n ? "the card is full, or cannot be written" : "the game could not be read from this NRO";
            ok = false;
            break;
        }
        done += long(n);
        if (progress && !progress(float(double(done) / double(size)))) error = "stopped", ok = false;
    }
    if (std::fclose(out.release()) != 0 && ok) error = "the card is full, or cannot be written", ok = false;
    if (ok && (long(fs::file_size(part, ec)) != size || ec)) error = "the copy on the card is not whole", ok = false;
    if (!ok) return fs::remove(part, ec), false;
    fs::remove(at.program(g), ec);  // (Horizon does not rename over a file)
    fs::rename(part, at.program(g), ec);
    if (ec) return error = "cannot put the program in place: " + ec.message(), false;
    File s(std::fopen(at.stamp(g).string().c_str(), "wb"));
    if (!s || std::fwrite(stamp.data(), 1, stamp.size(), s.get()) != stamp.size() || std::fclose(s.release()) != 0)
        return error = "cannot write to " + at.home().string(), false;
    return true;
}

std::string arguments(const Places& at, const Game& g, const fs::path& rom, const std::string& gateway_path, bool continue_game) {
    const auto quoted = [](const std::string& s) { return "\"" + s + "\""; };
    std::string a = quoted(at.program(g).string());
    if (!gateway_path.empty()) a += " --gateway " + quoted(gateway_path);
    if (continue_game) a += " --continue";
    if (!rom.empty()) a += " " + quoted(rom.string());
    return a;
}

}  // namespace gateway
