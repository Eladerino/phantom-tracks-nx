// The Switch gateway's logic, apart from the console (so the tests run it on a PC): the two games it holds, what is on
// the card for each, unpacking a game's program from the NRO, and the arguments it is started with.
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>

namespace gateway {

struct Game {
    const char* id;         // "ph": the packed program's name (romfs:/ph.nro, romfs:/ph.txt)
    const char* title;
    const char* codes[2];   // the header's game codes: USA, Europe
    const char* rom_name;   // the name to put the ROM under
    const char* save_name;  // the save's, in <dir>/data/saves
    // The packed program's game module was made from one ROM (its NtrGameInfo, in the build's generated
    // func_table.c: PH "AZEE" from the USA clean dump, ST "BKIE" from the USA clean dump), and the game
    // refuses a ROM whose release is not the module's own. These two fields are that identity, so the
    // picker can run the same pairing: PH's game pairs by game code alone, ST's by code and revision.
    const char* module_code;  // the module's game code
    int module_revision;      // the module's revision, or -1 where the pairing is by code alone (PH)
};
extern const Game kGames[2];

// The card and the packed files, as paths (the tests use folders).
struct Places {
    std::filesystem::path card = "sdmc:/";
    std::filesystem::path packed = "romfs:/";
    std::filesystem::path game_dir(const Game& g) const { return card / "switch" / (std::string(g.id) + "-recomp"); }
    std::filesystem::path home() const { return card / "switch" / "phantom-tracks"; }
    std::filesystem::path program(const Game& g) const { return home() / (std::string(g.id) + "-recomp.nro"); }
    std::filesystem::path stamp(const Game& g) const { return home() / (std::string(g.id) + "-recomp.txt"); }
};

enum class Program { Missing, Old, Ready };  // not unpacked yet; from another build of the gateway; this build's

// What the ROM check (gateway.cpp) found, running the same check the game runs at boot: the dump's SHA-1
// into the game's own table, then the pairing against the packed module's release.
enum class Rom { None, Ok, Refused, Unknown };  // no ROM; the game will take it; the game will refuse it; not recognised

struct Status {
    bool packed = false;             // this NRO holds the game
    std::string version;             // the packed program's, "v0.4.0 (abc1234)"
    Program program = Program::Missing;
    std::filesystem::path rom;       // "" when there is none
    bool save = false;
    bool resume = false;            // a resume state Continue can load
    std::string resume_time;
    // The ROM check's findings (kept last: preview.cpp and the tests build Status in order).
    Rom rom_state = Rom::None;
    std::string rom_note;            // the one message, when the game will not take the ROM
    std::string rom_found;           // what the check found ("Europe (Rev 1)"), for the game's page
    std::string rom_supported;       // the dump this build takes ("USA (Rev 0)"), for the game's page
};
Status look(const Places& at, const Game& g);

// The DS ROM for the game: its usual name first, then any .nds in <game dir>/rom whose header has the game's code.
std::filesystem::path find_rom(const Places& at, const Game& g);

// SHA-256 (FIPS 180-4), the check the stamps are packed with (pack.cmake): of a file, or of bytes in memory.
// "" when the file cannot be read.
std::string sha256_file_hex(const std::filesystem::path& p);
std::string sha256_hex(const std::string& data);

// Unpacks the game's program next to its stamp. The copy goes to a .part file, checked by its size, and the stamp is
// written last: an unpacking cut short is done again the next time. progress: 0..1; false from it cancels.
bool install(const Places& at, const Game& g, const std::function<bool(float)>& progress, std::string& error);

// The command line hbloader gives the game: its own path, the way back here, the ROM. Each argument quoted.
std::string arguments(const Places& at, const Game& g, const std::filesystem::path& rom, const std::string& gateway_path,
                      bool continue_game = false);

}  // namespace gateway
