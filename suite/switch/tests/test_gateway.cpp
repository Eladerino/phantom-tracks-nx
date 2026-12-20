// The gateway's logic on folders that stand in for the card and the packed files.
#include <cstdio>
#include <cstring>
#include <deque>
#include <fstream>
#include <iterator>

#include "gateway.hpp"
#include "ntr/game_registry.hpp"  // the fabricated registry below
#include "ntr/rom.hpp"            // the engine's own SHA-1, for the fabricated table's entries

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

    // The ROM check: the game's own verdict, at the picker. A fabricated registry stands in for the
    // real tables (whose entries are real dumps' SHA-1s): each entry here carries its own dump's
    // SHA-1, worked out with the engine's SHA-1, so the check runs exactly as it runs on a card.
    const auto dump = [](const char* code, int version, char fill) {
        std::string s(4096, fill);
        std::memcpy(s.data() + 12, code, 4);
        s[0x1E] = char(version);  // the header's ROM version byte
        return s;
    };
    const std::string ph_usa = dump("AZEE", 0, 'a'), ph_eur = dump("AZEP", 0, 'b');
    const std::string st_usa = dump("BKIE", 0, 'c'), st_rev1 = dump("BKIE", 1, 'd'), st_eur = dump("BKIP", 0, 'e'),
                      st_eur1 = dump("BKIP", 1, 'f');
    std::deque<std::string> hexes;  // (the entries hold const char*: the strings must outlive the table)
    const auto sha_of = [&](const std::string& bytes) {
        hexes.push_back(ntr::to_hex(ntr::sha1({reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size()})));
        return hexes.back().c_str();
    };
    const ntr::KnownRom ph_table[] = {
        {sha_of(ph_usa), "", 0, "AZEE", "USA", "", true, 0},
        {sha_of(ph_eur), "", 0, "AZEP", "Europe", "", true, 0},
    };
    const ntr::KnownRom st_table[] = {
        {sha_of(st_usa), "", 0, "BKIE", "USA", "", true, 0},
        {sha_of(st_rev1), "", 0, "BKIE", "USA (Rev 1)", "", true, 1},
        {sha_of(st_eur), "", 0, "BKIP", "Europe", "", true, 0},
        {sha_of(st_eur1), "", 0, "BKIP", "Europe (Rev 1)", "", true, 1},
    };
    ntr::GameDescriptor fabricated[2] = {};
    fabricated[0].id = "ph", fabricated[0].known_roms = ph_table;
    fabricated[1].id = "st", fabricated[1].known_roms = st_table;
    ntr::game::set_registry(fabricated);

    // ST unpacked too, so a supported dump shows the whole game Ready, as it does on a card.
    put(at.packed / "st.nro", program);
    put(at.packed / "st.txt", sha256_hex(program) + "\nv1 (one)\n");
    CHECK(install(at, st, nullptr, error));

    const fs::path st_roms = at.game_dir(st) / "rom";
    const auto only_rom = [](const fs::path& dir, const std::string& bytes) {
        fs::remove_all(dir);
        put(dir / "dump.nds", bytes);
    };

    // A supported dump of each game: the program Ready and the ROM taken, exactly as before this check.
    only_rom(roms, ph_usa);
    s = look(at, ph);
    CHECK(s.program == Program::Ready && s.rom_state == Rom::Ok && s.rom_note.empty());
    only_rom(st_roms, st_usa);
    s = look(at, st);
    CHECK(s.program == Program::Ready && s.rom_state == Rom::Ok && s.rom_note.empty());

    // ST Rev 1, listed in the table: refused at the picker, named, the supported dump named.
    only_rom(st_roms, st_rev1);
    s = look(at, st);
    CHECK(s.rom_state == Rom::Refused && s.rom_found == "Rev 1" &&
          s.rom_note == "Rev 1 dump, not supported yet. The supported dump is USA (Rev 0).");

    // ST Rev 1, listed nowhere: its header names it, and the refusal is the same.
    only_rom(st_roms, dump("BKIE", 1, 'z'));
    s = look(at, st);
    CHECK(s.rom_state == Rom::Refused && s.rom_found == "Rev 1");

    // ST Europe, Rev 0 and Rev 1: refused, named.
    only_rom(st_roms, st_eur);
    s = look(at, st);
    CHECK(s.rom_state == Rom::Refused && s.rom_found == "Europe" &&
          s.rom_note == "Europe dump, not supported yet. The supported dump is USA (Rev 0).");
    only_rom(st_roms, st_eur1);
    s = look(at, st);
    CHECK(s.rom_state == Rom::Refused && s.rom_found == "Europe (Rev 1)" &&
          s.rom_note == "Europe (Rev 1) dump, not supported yet. The supported dump is USA (Rev 0).");

    // A dump of the supported release that the table does not know: not recognised.
    only_rom(st_roms, dump("BKIE", 0, 'z'));
    s = look(at, st);
    CHECK(s.rom_state == Rom::Unknown &&
          s.rom_note == "This dump is not recognised. The supported dump is USA (Rev 0).");

    // PH Europe: the packed module is the USA one, so the picker refuses it the same way.
    only_rom(roms, ph_eur);
    s = look(at, ph);
    CHECK(s.rom_state == Rom::Refused && s.rom_found == "Europe" &&
          s.rom_note == "Europe dump, not supported yet. The supported dump is USA.");

    // PH, of the supported release but unknown to the table: not recognised.
    only_rom(roms, dump("AZEE", 0, 'z'));
    s = look(at, ph);
    CHECK(s.rom_state == Rom::Unknown && s.rom_note == "This dump is not recognised. The supported dump is USA.");

    fs::remove_all(root);
    std::printf(failed ? "%d failed\n" : "ok\n", failed);
    return failed != 0;
}
