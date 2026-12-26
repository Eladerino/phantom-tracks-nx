#include "options.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <system_error>

#include "jukebox.hpp"

namespace fs = std::filesystem;

namespace gateway {
namespace {

// A game's setting: the choices the game's own menu has on Switch, and how each is written. `preset`: the game's own
// choice when nothing is saved.
struct Setting {
    const char* name;
    const char* key;
    std::vector<std::pair<const char*, const char*>> choices;  // as shown, as written
    int preset;
    const char* help;
};
const std::vector<Setting>& settings_list() {
    static const std::vector<Setting> list = {
        // (Single is not on Switch yet: a saved Single is kept in the file, shows and runs as Touch, and only a
        // change here replaces it, as in the games' own menu.)
        {"Screen", "layout", {{"Touch", "bottom"}, {"Top", "top"}, {"Both", "both"}}, 0,
         "Which DS screen fills the picture. Single is not on Switch yet."},
        {"3D resolution", "deko_scale", {{"1x", "1"}, {"2x", "2"}, {"3x", "3"}, {"4x", "4"}}, 1, "Higher is sharper and slower."},
        {"3D textures", "tex_filter", {{"Pixels", "0"}, {"Smooth", "1"}, {"Sharp", "2"}, {"xBR", "3"}}, 1,
         "How textures are drawn larger."},
        {"3D fixes", "fixes", {{"Off", "0"}, {"Seams", "1"}, {"Warp", "2"}, {"Both", "3"}}, 3,
         "Seams closes gaps between tiles. Warp steadies textures."},
        {"3D frame rate", "frame_rate", {{"The game's own", "0"}, {"60", "1"}}, 0, "60 is smoother, a frame later, and more work."},
        {"FPS counter", "fps", {{"Off", ""}, {"Top left", "0"}, {"Top right", "1"}, {"Bottom left", "2"}, {"Bottom right", "3"}}, 2,
         "Frames a second, in a corner of the picture."},
        {"Flip Grip", "flip_grip", {{"Off", "0"}, {"Left end up", "1"}, {"Right end up", "2"}}, 0,
         "The console held upright: both screens, turned. Pick the end that is up."},
    };
    return list;
}
constexpr int kOwnRows = 3;  // Music, Volume, Opens on

int chosen(const fs::path& file, const Setting& s) {
    std::string v = read_setting(file, s.key);
    if (v.empty()) return s.preset;
    if (std::string(s.key) == "fps") {  // (two lines: shown or not, and the corner)
        if (v != "1") return 0;
        v = read_setting(file, "fps_corner");
        if (v.empty()) return s.preset;
    }
    for (size_t i = 0; i < s.choices.size(); i++)
        if (v == s.choices[i].second) return int(i);
    if (std::string(s.key) == "frame_rate") return std::atoi(v.c_str()) > 0;  // (120 and up are the PC's)
    return s.preset;
}

std::string read_all(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

// One line of text without its end, from `at`, which moves to the next.
std::string line(const std::string& text, size_t& at) {
    const size_t end = std::min(text.find('\n', at), text.size());
    std::string l = text.substr(at, end - at);
    at = end + 1;
    if (!l.empty() && l.back() == '\r') l.pop_back();
    return l;
}

bool write_all(const fs::path& file, const std::string& text) {
    std::error_code ec;
    fs::create_directories(file.parent_path(), ec);
    const fs::path part = file.string() + ".part";
    {
        std::ofstream out(part, std::ios::binary);
        out << text;
        out.close();
        if (!out) return fs::remove(part, ec), false;
    }
    fs::remove(file, ec);  // (Horizon does not rename over a file)
    fs::rename(part, file, ec);
    return !ec;
}

}  // namespace

std::vector<fs::path> own_music(const Places& at) {
    std::vector<fs::path> found;
    for (const fs::path& dir : {at.home() / "music", at.card / "music"}) {
        std::error_code ec;
        for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
            const fs::path& p = it->path();
            std::string ext = p.extension().string(), name = p.filename().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return char(std::tolower(c)); });
            if (ext != ".wav" || name[0] == '.' || p == music_file(at, kGames[0]) || p == music_file(at, kGames[1])) continue;
            if (WavInfo info; read_wav(p, info)) found.push_back(p);
        }
    }
    std::sort(found.begin(), found.end(), [](const fs::path& a, const fs::path& b) {
        return std::pair(a.filename().string(), a.string()) < std::pair(b.filename().string(), b.string());
    });
    return found;
}

std::string read_setting(const fs::path& file, const std::string& key) {
    const std::string text = read_all(file);
    std::string value;
    for (size_t at = 0; at < text.size();)
        if (const std::string l = line(text, at); l.rfind(key + "=", 0) == 0) value = l.substr(key.size() + 1);
    return value;
}

bool write_settings(const fs::path& file, const Values& values) {
    std::error_code ec;
    const std::string before = read_all(file);
    if (before.empty() && fs::exists(file, ec) && fs::file_size(file, ec) > 0) return false;  // (cannot be read: leave it)
    std::string after;
    for (size_t at = 0; at < before.size();) {
        const std::string l = line(before, at);
        if (std::none_of(values.begin(), values.end(), [&](const auto& v) { return l.rfind(v.first + "=", 0) == 0; })) after += l + "\n";
    }
    for (const auto& [key, value] : values) after += key + "=" + value + "\n";
    return write_all(file, after);
}

Options::Options(const Places& at) : at_(at) {
    const fs::path file = at.home() / "options.txt";
    const auto number = [&](const char* key, int preset, int most) {
        const std::string v = read_setting(file, key);
        return v.empty() ? preset : std::clamp(std::atoi(v.c_str()), 0, most);
    };
    playing = number("playing", 1, 1) != 0;
    volume = number("volume", volume, 10);
    start = number("start", 0, 2);
    sounds = number("launcher_sounds", 0, 2);
    {  // per game; the one shared key from the first test build is each game's starting point
        const int shared = number("continue_picture", 0, 1);
        for (int g = 0; g < 2; g++)
            continue_picture[g] = number((std::string("continue_picture_") + kGames[g].id).c_str(), shared, 1) != 0;
    }
    splash_seen = number("splash_seen", 0, 1) != 0;
    splash_fade = number("splash_fade", 0, 1) != 0;
    for (int g = 0; g < 2; g++) {
        const std::string v = read_setting(file, std::string("music_") + kGames[g].id);
        if (v == "off") music[g].track = -1;
        else if (v.rfind("file ", 0) == 0) {
            std::error_code ec;
            if (const fs::path p = at.card / v.substr(5); fs::exists(p, ec)) music[g].file = p;  // (gone: the title theme)
        } else if (v.rfind("track ", 0) == 0) {
            const auto& list = tracks(g);
            const auto it = std::find(list.begin(), list.end(), std::atoi(v.c_str() + 6));
            if (it != list.end()) music[g].track = int(it - list.begin());
        }
    }
    look_for_music();
}

bool Options::save() const {
    Values v = {{"playing", playing ? "1" : "0"}, {"volume", std::to_string(volume)}, {"start", std::to_string(start)},
                {"launcher_sounds", std::to_string(sounds)},
                {"splash_seen", splash_seen ? "1" : "0"},
                {"splash_fade", splash_fade ? "1" : "0"}};
    for (int g = 0; g < 2; g++)
        v.emplace_back(std::string("continue_picture_") + kGames[g].id, continue_picture[g] ? "1" : "0");
    for (int g = 0; g < 2; g++) {
        const MusicChoice& m = music[g];
        // (the track by its number in the ROM, so a longer list later keeps the choice)
        v.emplace_back(std::string("music_") + kGames[g].id,
                       !m.file.empty() ? "file " + m.file.lexically_relative(at_.card).generic_string()
                       : m.track < 0 ? "off" : "track " + std::to_string(tracks(g)[size_t(m.track)]));
    }
    return write_settings(at_.home() / "options.txt", v);
}

std::vector<OptionRow> Options::rows(int game) const {
    std::vector<OptionRow> out;
    const MusicChoice& m = music[game];
    const std::string many = std::to_string(tracks(game).size());
    out.push_back({"Music", !m.file.empty() ? m.file.stem().string() : m.track < 0 ? "Off" : m.track == 0 ? "Title theme"
                                              : "Track " + std::to_string(m.track + 1) + " of " + many,
                   own_.empty() ? "From your ROM. For your own, put 16 bit .wav files in /music on the card."
                                : "From your ROM, or your own 16 bit .wav files in /music on the card."});
    out.back().section = "Home screen";
    out.push_back({"Volume", std::to_string(volume * 10) + "%", "Of the home screen's music, for both games.", volume > 0, volume < 10});
    out.push_back({"Opens on", start == 0 ? "Last played" : kGames[start - 1].title, "The game chosen when this screen opens."});
    for (const Setting& s : settings_list())
        out.push_back({s.name, s.choices[size_t(chosen(settings(game), s))].first, s.help});
    out[kOwnRows].section = kGames[game].title;
    out.push_back({"Launcher sounds", sounds == 0 ? "Off" : sounds == 1 ? "On" : "On, try the fairy",
                   "From your own ROM, in memory only. Silence before a ROM. The fairy is a candidate to hear."});
    out.back().section = "Launcher";
    out.push_back({"Continue picture", continue_picture[game] ? "Picture" : "Logo",
                   "For this game: where you left off, faded behind the buttons, or its logo. Anyone who opens this can see it."});
    out.push_back({"Intro motion", splash_fade ? "Fade only" : "Full", "The intro on every open. Any button skips it."});
    out.push_back({"Replay intro", "Play it", "The intro again. The music does not restart."});
    return out;
}

bool Options::change(int game, int row, int by) {
    const auto round = [by](int at, int n) { return (at + by + n) % n; };
    if (row == kMusicRow) {  // Off, the ROM's tracks, the player's files
        MusicChoice& m = music[game];
        const int ours = int(tracks(game).size()), all = 1 + ours + int(own_.size());
        int at = m.track + 1;
        if (!m.file.empty()) {
            const auto it = std::find(own_.begin(), own_.end(), m.file);
            at = it == own_.end() ? 0 : 1 + ours + int(it - own_.begin());
        }
        at = round(at, all);
        m = at <= ours ? MusicChoice{at - 1, {}} : MusicChoice{0, own_[size_t(at - 1 - ours)]};
        playing = true;
        return save();
    }
    if (row == 1) return volume = std::clamp(volume + by, 0, 10), save();
    if (row == 2) return start = round(start, 3), save();
    if (row == 10) return sounds = round(sounds, 3), save();
    if (row == 11) return continue_picture[game] = !continue_picture[game], save();
    if (row == 12) return splash_fade = !splash_fade, save();
    if (row == 13) return replay_requested = true, true;
    const Setting& s = settings_list()[size_t(row - kOwnRows)];
    const std::string value = s.choices[size_t(round(chosen(settings(game), s), int(s.choices.size())))].second;
    // (on: both screens, as the games' own menu does it; Screen can still change that)
    if (std::string(s.key) == "flip_grip" && chosen(settings(game), s) == 0)
        return write_settings(settings(game), {{s.key, value}, {"layout", "both"}});
    if (std::string(s.key) != "fps") return write_settings(settings(game), {{s.key, value}});
    if (value.empty()) return write_settings(settings(game), {{"fps", "0"}});
    return write_settings(settings(game), {{"fps", "1"}, {"fps_corner", value}});
}

}  // namespace gateway
