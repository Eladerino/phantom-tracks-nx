// Studio looks (runtime/src/studio_look.cpp): the token scanner's contract. A look is accepted only in
// the sandbox's shape (size caps, no preprocessor characters, no banned identifiers, ptShade defined
// once in post.frag, at most one loop in the one literal form), the loop is rewritten onto the host's
// counter, and the assembled fragment carries the host's declarations, #line markers and main.
#include <cstdio>
#include <string>

#include "studio_look.hpp"

static int failures = 0;
#define CHECK(cond)                                                                       \
    do {                                                                                  \
        if (!(cond)) {                                                                    \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                                                   \
        }                                                                                 \
    } while (0)

namespace {

bool has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

ntr::StudioLookError check(const std::string& common, const std::string& post) {
    std::string co, po;
    return ntr::validate_studio_look(common, post, &co, &po);
}

const char* kPass = "vec3 ptShade(vec3 rgb, vec2 uv) { return rgb; }\n";

void test_pass_through_accepted() {
    std::string co, po;
    const ntr::StudioLookError e = ntr::validate_studio_look("", kPass, &co, &po);
    CHECK(e.ok);
    CHECK(po == kPass);  // no loop: the source passes through untouched
}

void test_common_helper_accepted() {
    const ntr::StudioLookError e =
        check("vec3 warm(vec3 c) { return c * vec3(1.05, 1.0, 0.95); }\n",
              "vec3 ptShade(vec3 rgb, vec2 uv) { return warm(rgb); }\n");
    CHECK(e.ok);
}

void test_loop_rewritten_onto_host_counter() {
    const char* post =
        "vec3 ptShade(vec3 rgb, vec2 uv) {\n"
        "    vec3 glow = vec3(0.0);\n"
        "    for (int i = 0; i < 6; ++i) {\n"
        "        float a = float(i) * 1.04719755;\n"
        "        glow += ptSample(uv + vec2(cos(a), sin(a)) * pixel * 3.0);\n"
        "    }\n"
        "    return rgb + glow * 0.12;\n"
        "}\n";
    std::string co, po;
    const ntr::StudioLookError e = ntr::validate_studio_look("", post, &co, &po);
    CHECK(e.ok);
    CHECK(has(po, "for (int pt_loop_ctr = 0; pt_loop_ctr < 6; ++pt_loop_ctr)"));
    CHECK(has(po, "int i = pt_loop_ctr;"));  // (not const: a const initializer must be a constant
    // expression, and the counter is not one; strict GLSL compilers refuse the shader whole)
    CHECK(!has(po, "for (int i = 0"));
}

void test_oversize_file_rejected() {
    const ntr::StudioLookError e = check("", std::string(ntr::kStudioMaxFileBytes + 1, ' '));
    CHECK(!e.ok);
    CHECK(has(e.message, "16 KiB"));
    CHECK(e.file == "post.frag");
}

void test_oversize_look_rejected() {
    const std::string big(ntr::kStudioMaxFileBytes, ' ');  // each file legal, the pair is not
    const ntr::StudioLookError e = check(big + big, big + big + kPass);
    CHECK(!e.ok);
    CHECK(has(e.message, "64 KiB"));
}

void test_banned_identifiers_rejected() {
    CHECK(!check("", "uniform float x;\n" + std::string(kPass)).ok);
    const ntr::StudioLookError w =
        check("", "vec3 ptShade(vec3 rgb, vec2 uv) { while (true) { } return rgb; }\n");
    CHECK(!w.ok);
    CHECK(has(w.message, "while"));
    CHECK(!check("", "vec3 ptShade(vec3 rgb, vec2 uv) { return texture(ptScene, uv).rgb; }\n").ok);
}

void test_preprocessor_character_rejected() {
    const ntr::StudioLookError e = check("", "#define X 1\n" + std::string(kPass));
    CHECK(!e.ok);
    CHECK(has(e.message, "'#'"));
}

void test_second_loop_rejected() {
    const char* loop = "vec3 spin(vec3 c) { for (int i = 0; i < 2; ++i) { c += vec3(0.01); } return c; }\n";
    const ntr::StudioLookError e =
        check(loop, "vec3 ptShade(vec3 rgb, vec2 uv) { vec3 c = rgb; for (int j = 0; j < 3; ++j) { c += vec3(0.01); } return c; }\n");
    CHECK(!e.ok);
    CHECK(has(e.message, "one loop"));
}

void test_bad_loop_forms_rejected() {
    const auto with_loop = [](const char* header) {
        return check("", std::string("vec3 ptShade(vec3 rgb, vec2 uv) { vec3 c = rgb; ") + header +
                             " { c += vec3(0.01); } return c; }\n");
    };
    CHECK(!with_loop("for (int i = 0; i < 9; ++i)").ok);    // bound above 8
    CHECK(!with_loop("for (int i = 0; i < 0; ++i)").ok);    // bound below 1
    CHECK(!with_loop("for (int i = 0; i < 6; i++)").ok);    // postfix step
    CHECK(!with_loop("for (int i = 0; i < n; ++i)").ok);    // bound not a literal
    CHECK(!with_loop("for (int i = 1; i < 6; ++i)").ok);    // does not start at 0
    CHECK(with_loop("for (int i = 0; i < 8; ++i)").ok);     // the top of the range is fine
}

void test_ptshade_rules() {
    CHECK(!check("", "vec3 other(vec3 rgb) { return rgb; }\n").ok);  // ptShade missing
    const ntr::StudioLookError in_common = check(kPass, kPass);      // ptShade in common.glsl
    CHECK(!in_common.ok);
    CHECK(in_common.file == "common.glsl");
    CHECK(!check("", std::string(kPass) + kPass).ok);  // defined twice
}

void test_host_values_are_read_only() {
    const ntr::StudioLookError e =
        check("", "vec3 ptShade(vec3 rgb, vec2 uv) { time = 1.0; return rgb; }\n");
    CHECK(!e.ok);
    CHECK(has(e.message, "read-only"));
    CHECK(!check("", "vec3 ptShade(vec3 rgb, vec2 uv) { float dayTime = 0.5; return rgb; }\n").ok);
}

void test_helpers_cannot_be_redefined() {
    const ntr::StudioLookError e =
        check("", "vec3 ptSample(vec2 p) { return vec3(0.0); }\n" + std::string(kPass));
    CHECK(!e.ok);
    CHECK(has(e.message, "ptSample"));
}

void test_assembly_shape() {
    std::string co, po;
    CHECK(ntr::validate_studio_look("vec3 warm(vec3 c) { return c; }\n", kPass, &co, &po).ok);
    const std::string frag = ntr::assemble_studio_fragment(co, po);
    CHECK(has(frag, "uniform sampler2D ptScene;"));
    CHECK(has(frag, "uniform float dayTime;"));
    CHECK(has(frag, "uniform float ptIntensity;"));
    CHECK(has(frag, "#line 1 1\n"));
    CHECK(has(frag, "#line 1 2\n"));
    CHECK(has(frag, "void main()"));
    CHECK(has(frag, "ptShade(src.rgb, uv)"));
    CHECK(has(frag, "isnan(shaded)"));  // a NaN or Inf result falls back to the original pixel
    CHECK(has(frag, "mix(src.rgb, clamp(shaded, 0.0, 1.0), ptIntensity)"));
}

void test_diagnostic_translation() {
    const std::string angle = ntr::studio_diagnostic("ERROR: 2:12: 'foo' : undeclared identifier\n");
    CHECK(angle.rfind("post.frag:12:", 0) == 0);
    const std::string mesa = ntr::studio_diagnostic("0:7(3): error: 'foo' undeclared\n");
    CHECK(has(mesa, ":7:"));
    CHECK(has(mesa, "error"));
    CHECK(ntr::studio_diagnostic("") == "the shader did not build");
}

}  // namespace

int main() {
    test_pass_through_accepted();
    test_common_helper_accepted();
    test_loop_rewritten_onto_host_counter();
    test_oversize_file_rejected();
    test_oversize_look_rejected();
    test_banned_identifiers_rejected();
    test_preprocessor_character_rejected();
    test_second_loop_rejected();
    test_bad_loop_forms_rejected();
    test_ptshade_rules();
    test_host_values_are_read_only();
    test_helpers_cannot_be_redefined();
    test_assembly_shape();
    test_diagnostic_translation();
    if (failures) {
        std::fprintf(stderr, "studio_look: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("studio_look: all tests passed\n");
    return 0;
}
