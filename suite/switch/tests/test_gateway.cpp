// The gateway's logic on folders that stand in for the card and the packed files.
#include <cstdio>
#include <fstream>
#include <iterator>

#include "gateway.hpp"

using namespace gateway;
namespace fs = std::filesystem;

static int failed = 0;
#define CHECK(x) ((x) ? void(0) : (failed++, void(std::printf("FAILED line %d: %s\n", __LINE__, #x))))

static void put(const fs::path& p, const std::string& s) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << s;
}
static std::string get(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}
static std::string rom(const char* code) { return std::string("TITLE       ") + code + std::string(100, 'x'); }

int main() {
    const fs::path root = fs::temp_directory_path() / "gateway-test";
    fs::remove_all(root);
    const Places at{root / "card", root / "romfs"};
    const Game &ph = kGames[0], &st = kGames[1];
    const std::string program(3 * 1024 * 1024 + 17, 'p');
    put(at.packed / "ph.nro", program);
    put(at.packed / "ph.txt", sha256_hex(program) + "\nv1 (one)\n");  // (a stamp's first line is the hash)

    // An empty card.
    Status s = look(at, ph);
    CHECK(s.packed && s.version == "v1 (one)" && s.program == Program::Missing && s.rom.empty() && !s.save);
    CHECK(!look(at, st).packed);
    std::string error;
    CHECK(!install(at, st, nullptr, error) && !error.empty());

    // Unpacked, whole, then the same build again.
    float last = 0;
    CHECK(install(at, ph, [&](float p) { return last = p, true; }, error));
    CHECK(last == 1.0f && get(at.program(ph)) == program && look(at, ph).program == Program::Ready);
    CHECK(!fs::exists(at.program(ph).string() + ".part") && fs::exists(at.game_dir(ph) / "rom"));

    // A program damaged on the card - the same size, other bytes - under its good stamp is not Ready,
    // and unpacking it again makes it Ready.
    put(at.program(ph), std::string(program.size(), 'q'));
    CHECK(look(at, ph).program == Program::Old);
    CHECK(install(at, ph, nullptr, error) && look(at, ph).program == Program::Ready);

    // Another build: old until unpacked; stopped half way it is not taken for ready, and the next time it is done again.
    put(at.packed / "ph.txt", sha256_hex(program) + "\nv2 (two)\n");
    CHECK(look(at, ph).program == Program::Old);
    CHECK(!install(at, ph, [](float p) { return p < 0.5f; }, error) && error == "stopped");
    CHECK(look(at, ph).program == Program::Old && !fs::exists(at.program(ph).string() + ".part"));
    CHECK(install(at, ph, nullptr, error) && look(at, ph).program == Program::Ready);

    // ROMs: by header, the usual name first; the other game's is not taken.
    const fs::path roms = at.game_dir(ph) / "rom";
    put(roms / "Spirit Tracks.nds", rom("BKIE"));
    put(roms / "short.nds", "x");
    CHECK(find_rom(at, ph).empty());
    put(roms / "My Dump.NDS", rom("AZEP"));
    CHECK(find_rom(at, ph) == roms / "My Dump.NDS");
    put(roms / "azee.nds", rom("AZEE"));
    CHECK(find_rom(at, ph) == roms / "azee.nds");
    put(at.game_dir(ph) / "data" / "saves" / "azep.sav", "s");
    CHECK(look(at, ph).save);

    // The command line.
    const Places sw;
    CHECK(arguments(sw, st, "sdmc:/switch/st-recomp/rom/My Dump.nds", "sdmc:/switch/phantom-tracks.nro") ==
          "\"sdmc:/switch/phantom-tracks/st-recomp.nro\" --gateway \"sdmc:/switch/phantom-tracks.nro\" "
          "\"sdmc:/switch/st-recomp/rom/My Dump.nds\"");
    CHECK(arguments(sw, ph, "", "") == "\"sdmc:/switch/phantom-tracks/ph-recomp.nro\"");
    fs::remove_all(root);
    std::printf(failed ? "%d failed\n" : "ok\n", failed);
    return failed != 0;
}
