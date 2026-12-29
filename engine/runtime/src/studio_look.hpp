// Studio looks: a player's own GLSL colour grade for the cinema pass (gl_cinema.cpp), written against a
// small host-owned API (ptShade / ptSample / ptDepth, the values pixel, time and dayTime) and checked by
// the token scanner below before any driver sees it. Modelled on the SlyForge Shader Studio's sandbox:
// 16 KiB per file, no preprocessor characters at all, a banned-identifier list (no main, no uniforms, no
// texture objects, no while), and exactly one loop per look, in the single literal form
// `for (int i = 0; i < N; ++i) { ... }` with N from 1 to 8, rewritten here onto a host-owned counter.
//
// This file is pure text work (no GL), so the host tests can hold the whole contract.
#pragma once

#include <string>

namespace ntr {

// One problem in a look's sources. `file` is "common.glsl" or "post.frag"; `line` is 1-based in it.
struct StudioLookError {
    bool ok = true;
    std::string file;
    int line = 0;
    std::string message;
};

inline constexpr std::size_t kStudioMaxFileBytes = 16 * 1024;  // per source file
inline constexpr std::size_t kStudioMaxLookBytes = 64 * 1024;  // both files together

// Checks the pair and, when they pass, writes the rewritten sources (the one loop put on the host's
// counter) to `common_out` / `post_out`. On failure the outputs are untouched.
StudioLookError validate_studio_look(const std::string& common, const std::string& post,
                                     std::string* common_out, std::string* post_out);

// The fragment shader's body (everything after the renderer's version header, which gl_cinema.cpp
// prepends as it does for its own shaders): the host's declarations and helpers, the two files under
// #line markers (source 1 is common.glsl, source 2 is post.frag), and the host's main, which replaces
// a NaN or Inf result with the original pixel, clamps to 0..1, mixes by the intensity, and keeps the
// pixel's own alpha. Takes the rewritten sources from validate_studio_look.
std::string assemble_studio_fragment(const std::string& common, const std::string& post);

// A driver info log, shortened to its first error and put in the author's terms where the #line
// markers make that possible: "post.frag:12: 'foo' : undeclared identifier". Falls back to the log's
// first non-empty line.
std::string studio_diagnostic(const std::string& driver_log);

}  // namespace ntr
