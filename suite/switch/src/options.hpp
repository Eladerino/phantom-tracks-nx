// The picker's options, apart from the console: the music of each game, the volume, the game it opens on, and each
// game's main picture settings (kept in the game's own settings.ini, where its menu has them too).
#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "gateway.hpp"

namespace gateway {

// What plays while a game is chosen: nothing, one of its ROM's own tracks (jukebox.hpp: tracks()), or the player's file.
struct MusicChoice {
    int track = 0;               // its place among tracks(), 0 the title theme; -1 nothing
    std::filesystem::path file;  // the player's own, else ""
    bool operator==(const MusicChoice&) const = default;
};

// The player's own music: the .wav files that can be played, in <card>/switch/phantom-tracks/music and <card>/music.
std::vector<std::filesystem::path> own_music(const Places& at);

// One line of a game's settings.ini: "" when it is not there.
std::string read_setting(const std::filesystem::path& file, const std::string& key);
// Writes `values` (key, value) into it, every other line as it was. false when the card cannot be written.
using Values = std::vector<std::pair<std::string, std::string>>;
bool write_settings(const std::filesystem::path& file, const Values& values);

struct OptionRow {
    const char* name;
    std::string value, help;
    bool less = true, more = true;  // there is one before, one after
    const char* section = nullptr;  // a heading over it
};

class Options {
public:
    explicit Options(const Places& at);

    MusicChoice music[2];
    bool playing = true;  // Y turns all of it off and on
    int volume = 8;       // 0..10
    int start = 0;        // the game chosen when the picker opens: 0 the last one played, 1 and 2 that one

    static constexpr int kRows = 9, kMusicRow = 0;
    std::vector<OptionRow> rows(int game) const;
    // The next (by = 1) or the one before (-1) in a row, saved at once. false when it could not be saved.
    bool change(int game, int row, int by);
    bool save() const;
    void look_for_music() { own_ = own_music(at_); }
    std::filesystem::path settings(int game) const { return at_.game_dir(kGames[game]) / "data" / "settings.ini"; }

private:
    const Places& at_;
    std::vector<std::filesystem::path> own_;
};

}  // namespace gateway
