#include "gateway.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;

namespace gateway {

const Game kGames[2] = {
    {"ph", "Phantom Hourglass", {"AZEE", "AZEP"}, "azee.nds", "azee.sav"},
    {"st", "Spirit Tracks", {"BKIE", "BKIP"}, "bkie.nds", "bkie.sav"},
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

}  // namespace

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
    if (is_file(at.program(g))) s.program = s.packed && read_text(at.stamp(g)) == want ? Program::Ready : Program::Old;
    s.rom = find_rom(at, g);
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
