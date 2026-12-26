// Launch options (GitHub issue #316): what the player adds around a game's command line, as in Steam, for tools that
// start the game themselves: "obs-gamecapture %command%", "MANGOHUD=1 %command%". Linux only (the launcher's other
// systems have no such tools, and Android starts a game without a command line). Header only, no SDL:
// engine/tests/test_launch_options.cpp.
#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace ntr::launch_options {

#if defined(__linux__) && !defined(__ANDROID__)
constexpr bool kSupported = true;
#else
constexpr bool kSupported = false;
#endif

constexpr std::string_view kCommand = "%command%";
constexpr size_t kMaxLength = 1024;

// The key in shared.ini for a game ("ph", "st"). Not in the game's own settings.ini: the game writes that file anew
// with only the keys it knows.
inline std::string key(std::string_view game_id) { return "launch_options_" + std::string(game_id); }

// One line, without control characters or blanks at its ends: what the ini file can hold.
inline std::string clean(std::string_view s) {
    std::string out;
    for (const char c : s) out += static_cast<unsigned char>(c) < 0x20 || c == 0x7F ? ' ' : c;
    const size_t a = out.find_first_not_of(' ');
    if (a == std::string::npos) return {};
    return out.substr(a, out.find_last_not_of(' ') - a + 1);
}

// `s` as one word for /bin/sh, whatever is in it.
inline std::string shell_quote(std::string_view s) {
    std::string out = "'";
    for (const char c : s) {
        if (c == '\'') out += "'\\''";
        else out += c;
    }
    return out + "'";
}

// The line /bin/sh -c runs for `argv` (the program, then its arguments) with the player's `options`; "" when there
// are none (start the program as it is). %command% stands for the game's command. Without it, options beginning with
// "-" go to the game after its own arguments, and anything else goes in front of the command.
inline std::string shell_line(std::string_view options, const std::vector<std::string>& argv) {
    const std::string opts = clean(options);
    if (opts.empty() || argv.empty()) return {};
    std::string command;
    for (const std::string& a : argv) command += (command.empty() ? "" : " ") + shell_quote(a);
    if (opts.find(kCommand) == std::string::npos) return opts[0] == '-' ? command + " " + opts : opts + " " + command;
    std::string out;
    for (size_t at = 0;;) {
        const size_t hit = opts.find(kCommand, at);
        out.append(opts, at, hit == std::string::npos ? hit : hit - at);
        if (hit == std::string::npos) return out;
        out += command;
        at = hit + kCommand.size();
    }
}

// The text being typed into the launcher's one-line field: UTF-8, the caret always between whole characters.
struct LineEdit {
    std::string text;
    size_t caret = 0;

    void set(std::string s) { text = std::move(s), caret = text.size(); }
    // Puts `s` in at the caret (typed or pasted: line breaks become blanks). Whole characters only, up to kMaxLength.
    void insert(std::string_view s) {
        std::string add;
        for (const char c : s) add += static_cast<unsigned char>(c) < 0x20 || c == 0x7F ? ' ' : c;
        size_t room = text.size() < kMaxLength ? kMaxLength - text.size() : 0;
        if (add.size() > room) {
            while (room > 0 && tail(add[room])) room--;
            add.resize(room);
        }
        text.insert(caret, add);
        caret += add.size();
    }
    void left() {
        if (caret > 0) caret--;
        while (caret > 0 && tail(text[caret])) caret--;
    }
    void right() {
        if (caret < text.size()) caret++;
        while (caret < text.size() && tail(text[caret])) caret++;
    }
    void home() { caret = 0; }
    void end() { caret = text.size(); }
    void backspace() {
        const size_t to = caret;
        left();
        text.erase(caret, to - caret);
    }
    void del() {
        const size_t from = caret;
        right();
        text.erase(from, caret - from);
        caret = from;
    }

private:
    static bool tail(char c) { return (static_cast<unsigned char>(c) & 0xC0) == 0x80; }  // (inside a UTF-8 character)
};

}  // namespace ntr::launch_options
