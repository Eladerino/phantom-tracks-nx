// Studio looks on disk: a folder of looks, one folder per look, in the game's data directory
// (<data dir>/looks/<id>/), each holding look.json (name, author, version, api, default intensity,
// needs-depth) and post.frag (the look's shader, runtime/src/studio_look.hpp), with an optional
// common.glsl of shared helpers. The menu cycles this folder; the scan is the only reader, and a
// look that cannot be read or understood is carried with its reason instead of being dropped, so
// the menu can show why it is not offered.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace ntr {

struct StudioLook {
    std::string id;    // the folder's name (lowercase letters, digits, hyphens)
    std::string name;  // look.json's name (the id when it has none)
    std::string author;
    int version = 1;
    float default_intensity = 1.0f;  // 0..1
    bool needs_depth = false;
    std::string common, post;  // the sources (post empty when unreadable)
    std::string error;         // why this look cannot run ("" : it can)
};

// Reads every look in `looks_dir` (a missing folder is an empty list), sorted by display name,
// then id. At most 64 looks are taken. File sizes are capped as the runtime's checker caps them.
std::vector<StudioLook> scan_studio_looks(const std::filesystem::path& looks_dir);

// A look id: lowercase letters, digits and hyphens, 1 to 31 characters, starting with a letter or
// a digit (the SlyForge Shader Studio's rules).
bool studio_look_id_ok(const std::string& id);

}  // namespace ntr
