#include "studio_looks.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <optional>

namespace ntr {

bool studio_look_id_ok(const std::string& id) {
    if (id.empty() || id.size() > 31) return false;
    const auto first_ok = [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'); };
    if (!first_ok(id.front())) return false;
    for (const char c : id)
        if (!first_ok(c) && c != '-') return false;
    return true;
}

namespace {

// A small reader for look.json: one flat object whose values are strings, numbers or booleans.
// Anything richer (nesting, arrays, escapes beyond \" \\ \/ \n \t) is refused, and the caller
// reports the look as unreadable rather than guessing.
struct Json {
    std::string text;
    std::size_t i = 0;

    void ws() {
        while (i < text.size() && (text[i] == ' ' || text[i] == '\t' || text[i] == '\n' || text[i] == '\r')) i++;
    }
    bool eat(char c) {
        ws();
        if (i < text.size() && text[i] == c) {
            i++;
            return true;
        }
        return false;
    }
    std::optional<std::string> string() {
        ws();
        if (i >= text.size() || text[i] != '"') return std::nullopt;
        i++;
        std::string out;
        while (i < text.size() && text[i] != '"') {
            const char c = text[i++];
            if (c == '\\') {
                if (i >= text.size()) return std::nullopt;
                const char e = text[i++];
                if (e == 'n') out += '\n';
                else if (e == 't') out += '\t';
                else if (e == '"' || e == '\\' || e == '/') out += e;
                else return std::nullopt;
            } else {
                out += c;
            }
        }
        if (i >= text.size()) return std::nullopt;
        i++;  // the closing quote
        return out;
    }
    std::optional<double> number() {
        ws();
        const std::size_t start = i;
        if (i < text.size() && (text[i] == '-' || text[i] == '+')) i++;
        bool digits = false;
        while (i < text.size() && (std::isdigit(static_cast<unsigned char>(text[i])) || text[i] == '.')) {
            if (std::isdigit(static_cast<unsigned char>(text[i]))) digits = true;
            i++;
        }
        if (!digits) return std::nullopt;
        return std::stod(text.substr(start, i - start));
    }
    bool skip_value() {  // a value this reader does not model: refuse, do not skip blindly
        return false;
    }
};

// Reads a whole file, at most `cap` bytes; more than that (or an unreadable file) is nullopt.
std::optional<std::string> read_capped(const std::filesystem::path& path, std::size_t cap) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) return std::nullopt;
    const std::streamoff size = in.tellg();
    if (size < 0 || static_cast<std::size_t>(size) > cap) return std::nullopt;
    std::string out(static_cast<std::size_t>(size), '\0');
    in.seekg(0);
    if (size > 0 && !in.read(out.data(), size)) return std::nullopt;
    return out;
}

std::string clean_field(std::string s) {  // a name or author: no control characters, capped
    std::string out;
    for (const char c : s) {
        if (static_cast<unsigned char>(c) < 0x20) continue;
        out += c;
        if (out.size() >= 64) break;
    }
    return out;
}

void read_look(const std::filesystem::path& dir, StudioLook& look) {
    const auto json = read_capped(dir / "look.json", 16 * 1024);
    if (!json) {
        look.error = "look.json is missing or larger than 16 KiB";
        return;
    }
    Json j{*json};
    if (!j.eat('{')) {
        look.error = "look.json is not a JSON object";
        return;
    }
    bool api_seen = false;
    while (true) {
        j.ws();
        if (j.eat('}')) break;
        const auto key = j.string();
        if (!key || !j.eat(':')) {
            look.error = "look.json could not be read";
            return;
        }
        if (*key == "name" || *key == "author") {
            const auto v = j.string();
            if (!v) {
                look.error = "look.json could not be read";
                return;
            }
            if (*key == "name") look.name = clean_field(*v);
            else look.author = clean_field(*v);
        } else if (*key == "version" || *key == "api") {
            const auto v = j.number();
            if (!v) {
                look.error = "look.json could not be read";
                return;
            }
            if (*key == "version") look.version = int(*v);
            else {
                api_seen = true;
                if (int(*v) != 1) {
                    look.error = "the look asks for shader API " + std::to_string(int(*v)) + "; this build has 1";
                    return;
                }
            }
        } else if (*key == "intensity") {
            const auto v = j.number();
            if (!v) {
                look.error = "look.json could not be read";
                return;
            }
            look.default_intensity = float(std::clamp(*v, 0.0, 1.0));
        } else if (*key == "needs_depth") {
            j.ws();
            if (j.text.compare(j.i, 4, "true") == 0) {
                look.needs_depth = true;
                j.i += 4;
            } else if (j.text.compare(j.i, 5, "false") == 0) {
                j.i += 5;
            } else {
                look.error = "look.json could not be read";
                return;
            }
        } else if (!j.skip_value()) {
            look.error = "look.json has a field this build does not know: " + *key;
            return;
        }
        j.ws();
        if (j.eat(',')) continue;
        if (j.eat('}')) break;
        look.error = "look.json could not be read";
        return;
    }
    if (!api_seen) {
        look.error = "look.json does not say which shader API it uses (\"api\": 1)";
        return;
    }
    if (look.name.empty()) look.name = look.id;
    const auto post = read_capped(dir / "post.frag", 16 * 1024 + 1);
    if (!post) {
        look.error = "post.frag is missing or larger than 16 KiB";
        return;
    }
    look.post = *post;
    if (const auto common = read_capped(dir / "common.glsl", 16 * 1024 + 1)) look.common = *common;
    else if (std::filesystem::exists(dir / "common.glsl")) {
        look.error = "common.glsl is larger than 16 KiB";
        return;
    }
}

}  // namespace

std::vector<StudioLook> scan_studio_looks(const std::filesystem::path& looks_dir) {
    std::vector<StudioLook> out;
    std::error_code ec;
    if (!std::filesystem::is_directory(looks_dir, ec)) return out;
    std::vector<std::filesystem::path> dirs;
    for (std::filesystem::directory_iterator it(looks_dir, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code ec2;
        if (it->is_directory(ec2) && !it->is_symlink(ec2)) dirs.push_back(it->path());
    }
    std::sort(dirs.begin(), dirs.end());
    for (const auto& dir : dirs) {
        if (out.size() >= 64) break;
        StudioLook look;
        look.id = dir.filename().string();
        if (!studio_look_id_ok(look.id)) continue;  // not a look folder at all
        look.name = look.id;
        read_look(dir, look);
        out.push_back(std::move(look));
    }
    std::sort(out.begin(), out.end(), [](const StudioLook& a, const StudioLook& b) {
        const auto lower = [](std::string s) {
            for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
            return s;
        };
        const std::string an = lower(a.name), bn = lower(b.name);
        return an != bn ? an < bn : a.id < b.id;
    });
    return out;
}

}  // namespace ntr
