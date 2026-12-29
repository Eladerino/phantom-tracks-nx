// The built-in colour grade (runtime/src/cinema_grade.cpp): the parameters' ranges and neutrality,
// and the CPU reference's arithmetic. Neutral values must be an exact pass-through (bit for bit,
// not merely close), each slider must move the picture the way its name says, and the fragment the
// pass compiles must carry the uniforms the host sets. (That the shader itself, compiled by a real
// driver, agrees with this reference is the Mesa harness's check, recorded with the build.)
#include <array>
#include <cmath>
#include <cstdio>
#include <string>

#include "cinema_grade.hpp"

static int failures = 0;
#define CHECK(cond)                                                                       \
    do {                                                                                  \
        if (!(cond)) {                                                                    \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                                                   \
        }                                                                                 \
    } while (0)

namespace {

bool near(float a, float b, float eps = 1e-6f) { return std::fabs(a - b) <= eps; }

std::array<float, 3> apply(float r, float g, float b, const ntr::CinemaGrade& grade) {
    return ntr::apply_cinema_grade(r, g, b, grade);
}

void test_neutral_is_neutral() {
    CHECK(ntr::CinemaGrade{}.neutral());
    ntr::CinemaGrade g;
    g.exposure = 1.2f;
    CHECK(!g.neutral());
    g = ntr::CinemaGrade{};
    g.hue = -30.0f;
    CHECK(!g.neutral());
    g = ntr::CinemaGrade{};
    g.shadows = 0.5f;
    CHECK(!g.neutral());
}

void test_clamped_holds_the_ranges() {
    ntr::CinemaGrade g;
    g.exposure = 99.0f;
    g.contrast = -99.0f;
    g.saturation = -1.0f;
    g.hue = 720.0f;
    const ntr::CinemaGrade c = g.clamped();
    CHECK(near(c.exposure, 1.60f));
    CHECK(near(c.contrast, -1.0f));
    CHECK(near(c.saturation, 0.0f));
    CHECK(near(c.hue, 180.0f));
    ntr::CinemaGrade bad;
    bad.exposure = std::nanf("");
    bad.hue = std::nanf("");
    const ntr::CinemaGrade fixed = bad.clamped();
    CHECK(near(fixed.exposure, 1.0f));
    CHECK(near(fixed.hue, 0.0f));
    CHECK(fixed.neutral());
}

// The point of the grade's defaults: a picture graded with them comes out exactly as it went in.
void test_defaults_are_the_identity() {
    const ntr::CinemaGrade neutral;
    for (int i = 0; i <= 255; i++) {  // every grey, exactly
        const float v = float(i) / 255.0f;
        const auto out = apply(v, v, v, neutral);
        CHECK(out[0] == v && out[1] == v && out[2] == v);
    }
    unsigned seed = 12345;  // and a spread of colours, exactly (a small LCG, no <random> needed)
    for (int i = 0; i < 4096; i++) {
        float c[3];
        for (float& v : c) {
            seed = seed * 1664525u + 1013904223u;
            v = float((seed >> 8) & 0xFFFF) / 65535.0f;
        }
        const auto out = apply(c[0], c[1], c[2], neutral);
        CHECK(out[0] == c[0] && out[1] == c[1] && out[2] == c[2]);
    }
}

void test_exposure_scales() {
    ntr::CinemaGrade g;
    g.exposure = 1.6f;
    const auto out = apply(0.25f, 0.5f, 0.75f, g);
    CHECK(near(out[0], 0.4f));
    CHECK(near(out[1], 0.8f));
    CHECK(near(out[2], 1.0f));  // (0.75 * 1.6 = 1.2, clamped)
    g.exposure = 0.4f;
    const auto dark = apply(0.5f, 0.5f, 0.5f, g);
    CHECK(near(dark[0], 0.2f));
}

void test_contrast_pivots_at_half() {
    ntr::CinemaGrade g;
    g.contrast = 1.0f;  // factor 1.5
    CHECK(near(apply(0.5f, 0.5f, 0.5f, g)[0], 0.5f));  // the pivot itself does not move
    CHECK(near(apply(0.75f, 0.75f, 0.75f, g)[0], 0.875f));
    CHECK(near(apply(0.25f, 0.25f, 0.25f, g)[0], 0.125f));
    g.contrast = -1.0f;  // factor 0.5: everything towards the pivot
    CHECK(near(apply(0.75f, 0.75f, 0.75f, g)[0], 0.625f));
}

void test_shadows_and_highlights_work_their_own_ends() {
    ntr::CinemaGrade g;
    g.shadows = 1.0f;
    const float dark_lift = apply(0.05f, 0.05f, 0.05f, g)[0];
    const float bright_lift = apply(0.95f, 0.95f, 0.95f, g)[0];
    CHECK(dark_lift > 0.05f + 0.1f);   // the darks move a lot
    CHECK(bright_lift < 0.95f + 0.01f);  // the brights barely do
    g.shadows = -1.0f;
    CHECK(apply(0.05f, 0.05f, 0.05f, g)[0] < 0.05f);  // and back down when cut

    ntr::CinemaGrade h;
    h.highlights = 1.0f;
    const float bright_up = apply(0.95f, 0.95f, 0.95f, h)[0];
    const float dark_up = apply(0.05f, 0.05f, 0.05f, h)[0];
    CHECK(bright_up > 0.95f);              // the brights move
    CHECK(dark_up < 0.05f + 0.01f);        // the darks barely do
    h.highlights = -1.0f;
    CHECK(apply(0.95f, 0.95f, 0.95f, h)[0] < 0.9f);  // cut: the brights come down
}

void test_saturation() {
    ntr::CinemaGrade g;
    g.saturation = 0.0f;  // no colour at all: every channel is the luma
    const auto grey = apply(0.8f, 0.2f, 0.1f, g);
    CHECK(near(grey[0], grey[1]) && near(grey[1], grey[2]));
    CHECK(near(grey[0], 0.8f * 0.2126f + 0.2f * 0.7152f + 0.1f * 0.0722f));
    g.saturation = 2.0f;  // twice the colour: the spread doubles about the luma
    const auto vivid = apply(0.6f, 0.4f, 0.4f, g);
    CHECK(vivid[0] > 0.6f && vivid[1] < 0.4f);
}

void test_hue_shift() {
    ntr::CinemaGrade g;
    g.hue = 180.0f;
    const auto turned = apply(1.0f, 0.0f, 0.0f, g);  // red turned halfway: cyan-ward
    CHECK(turned[0] < 0.2f && turned[1] > 0.4f && turned[2] > 0.4f);
    g.hue = -180.0f;  // the same turn the other way lands in the same place
    const auto other = apply(1.0f, 0.0f, 0.0f, g);
    for (int i = 0; i < 3; i++) CHECK(near(turned[i], other[i], 1e-5f));
    g.hue = 0.0f;  // grey has no hue to turn
    const auto grey = apply(0.4f, 0.4f, 0.4f, ntr::CinemaGrade{});
    CHECK(near(grey[0], 0.4f));
    ntr::CinemaGrade spin;
    spin.hue = 120.0f;  // a third of a turn: red goes to green
    const auto green = apply(1.0f, 0.0f, 0.0f, spin);
    CHECK(green[1] > 0.9f && green[0] < 0.1f);
}

void test_fragment_carries_the_contract() {
    const std::string body = ntr::cinema_grade_fragment();
    CHECK(body.find("uniform vec4 uGradeA") != std::string::npos);
    CHECK(body.find("uniform vec4 uGradeB") != std::string::npos);
    CHECK(body.find("uniform sampler2D uScene") != std::string::npos);
    CHECK(body.find("void main()") != std::string::npos);
}

}  // namespace

int main() {
    test_neutral_is_neutral();
    test_clamped_holds_the_ranges();
    test_defaults_are_the_identity();
    test_exposure_scales();
    test_contrast_pivots_at_half();
    test_shadows_and_highlights_work_their_own_ends();
    test_saturation();
    test_hue_shift();
    test_fragment_carries_the_contract();
    if (failures) {
        std::fprintf(stderr, "grade: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("grade: all checks passed\n");
    return 0;
}
