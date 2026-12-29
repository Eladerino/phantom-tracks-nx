// The cinema pass's built-in colour grade (gl_cinema.cpp's second stage, after a player's Studio
// look and before the depth of field and the bars): six sliders in the spirit of NX Optimizer's
// "Grade It Yourself" (exposure, contrast, highlights, shadows, saturation, hue shift), where the
// upstream day/night work's colour grade uses the same six shapes (plus warmth) as CPU parameters.
// Neutral values are an exact pass-through: the stage does not run at all while the parameters are
// neutral (GlCinema::grade_wanted), and the shader's own math at neutral values is the identity too
// (the host tests hold both).
//
// This file is pure text and arithmetic (no GL), so the host tests can hold the whole contract.
#pragma once

#include <array>

namespace ntr {

// The grade's parameters, in the units the runtime takes (Runtime::set_grade): exposure and
// saturation as multipliers, contrast / highlights / shadows in -1..1, hue in degrees.
struct CinemaGrade {
    float exposure = 1.0f;    // 0.40..1.60, neutral 1
    float contrast = 0.0f;    // -1..1, neutral 0 (the factor is 1 + 0.5 * contrast, about 0.5)
    float highlights = 0.0f;  // -1..1, neutral 0 (upper-luma lift or cut, up to a quarter)
    float shadows = 0.0f;     // -1..1, neutral 0 (lower-luma lift or deepen, up to a quarter)
    float saturation = 1.0f;  // 0..2, neutral 1
    float hue = 0.0f;         // degrees -180..180, neutral 0

    // Every parameter at its neutral (within a hair): the picture is left exactly as it was.
    bool neutral() const;
    // The parameters held to their ranges (a value that is not finite becomes its neutral).
    CinemaGrade clamped() const;
};

// The grade stage's fragment shader body (everything after the renderer's version header, which
// gl_cinema.cpp prepends as it does for its own shaders). Uniforms: uScene (the picture),
// uGradeA (exposure, contrast, highlights, shadows), uGradeB (saturation, hue in radians, 0, 0).
const char* cinema_grade_fragment();

// The shader's arithmetic for one pixel, operation for operation (the reference the host tests
// check, and the Mesa harness checks the shader against). The result is clamped to 0..1.
std::array<float, 3> apply_cinema_grade(float r, float g, float b, const CinemaGrade& grade);

}  // namespace ntr
