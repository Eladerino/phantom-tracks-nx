// The launcher's launch options (frontend/src/launch_options.hpp, issue #316): the shell line made from them, run by
// a real /bin/sh where there is one, and the one-line text field.
#include "launch_options.hpp"

#include <cstdio>
#include <string>
#include <vector>

#ifndef _WIN32
#include <sys/wait.h>
#endif

static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::printf("FAIL line %d: %s\n", __LINE__, #x); failures++; } } while (0)

namespace lo = ntr::launch_options;

#ifndef _WIN32
static std::string run(const std::string& line, int* status = nullptr) {
    std::string out;
    FILE* p = popen(line.c_str(), "r");
    if (!p) return "(popen failed)";
    char buf[256];
    for (size_t n; (n = fread(buf, 1, sizeof buf, p)) > 0;) out.append(buf, n);
    const int rc = pclose(p);
    if (status) *status = WIFEXITED(rc) ? WEXITSTATUS(rc) : -1;
    return out;
}
#endif

int main() {
    const std::vector<std::string> argv = {"/opt/My Games/ST", "/roms/it's.nds", "--wide"};
    const std::string cmd = "'/opt/My Games/ST' '/roms/it'\\''s.nds' '--wide'";
    CHECK(lo::key("st") == "launch_options_st");
    // none: the game starts as it always did
    CHECK(lo::shell_line("", argv).empty() && lo::shell_line("  \t ", argv).empty() && lo::shell_line("x", {}).empty());
    CHECK(lo::shell_line("obs-gamecapture %command%", argv) == "obs-gamecapture " + cmd);
    CHECK(lo::shell_line(" A=1 B=2 wrap -- %command% --fullscreen ", argv) == "A=1 B=2 wrap -- " + cmd + " --fullscreen");
    CHECK(lo::shell_line("%command%", argv) == cmd);
    CHECK(lo::shell_line("%command% %command%", argv) == cmd + " " + cmd);
    // without %command%: a wrapper goes in front, options for the game after
    CHECK(lo::shell_line("obs-gamecapture", argv) == "obs-gamecapture " + cmd);
    CHECK(lo::shell_line("--fullscreen --scale 6", argv) == cmd + " --fullscreen --scale 6");
    CHECK(lo::clean("  a\r\nb\t ") == "a  b");
#ifndef _WIN32
    {
        const std::vector<std::string> echo = {"printf", "[%s]", "a b", "it's", "$HOME `id` \"q\" \\ *", ""};
        const std::string plain = "[a b][it's][$HOME `id` \"q\" \\ *][]";
        CHECK(run(lo::shell_line("%command%", echo)) == plain);
        CHECK(run(lo::shell_line("env X=1 %command% 'more args'", echo)) == plain + "[more args]");
        CHECK(run(lo::shell_line("LO_TEST=yes %command%", {"sh", "-c", "printf %s \"$LO_TEST\""})) == "yes");
        int rc = 0;
        run(lo::shell_line("%command%", {"sh", "-c", "exit 7"}), &rc);
        CHECK(rc == 7);  // (the game's own exit code comes back)
        run(lo::shell_line("no-such-wrapper-316 %command% 2>/dev/null", {"true"}), &rc);
        CHECK(rc == 127);  // (what the launcher's "command not found" note goes by)
    }
#endif
    // the text field
    lo::LineEdit e;
    e.set("ab");
    e.insert("c");
    CHECK(e.text == "abc" && e.caret == 3);
    e.home(), e.insert("x\ny"), e.del();
    CHECK(e.text == "x ybc" && e.caret == 3);
    e.backspace(), e.backspace(), e.backspace(), e.backspace();
    CHECK(e.text == "bc" && e.caret == 0);
    e.end(), e.right(), e.del();
    CHECK(e.text == "bc" && e.caret == 2);
    e.set("a\xC3\xA9\xE2\x82\xAC");  // a, e acute, euro sign: whole characters at a time
    e.left();
    CHECK(e.caret == 3);
    e.left();
    CHECK(e.caret == 1);
    e.del();
    CHECK(e.text == "a\xE2\x82\xAC" && e.caret == 1);
    e.end(), e.backspace();
    CHECK(e.text == "a");
    e.set(std::string(lo::kMaxLength - 1, 'a'));
    e.insert("\xC3\xA9");
    CHECK(e.text.size() == lo::kMaxLength - 1);  // (no half character at the limit)
    e.insert("bc");
    CHECK(e.text.size() == lo::kMaxLength && e.text.back() == 'b');
    if (!failures) std::puts("launch options: all pass");
    return failures ? 1 : 0;
}
