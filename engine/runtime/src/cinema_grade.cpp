#include "cinema_grade.hpp"

#include <algorithm>
#include <cmath>

namespace ntr {

namespace {

constexpr float kEps = 1e-6f;
constexpr float kPi = 3.14159265358979323846f;
constexpr float kInvSqrt3 = 0.57735026918962576451f;

// Rec.709 luma (the day/night colour grade's weights, and the saturation mix's).
constexpr float kLumaR = 0.2126f, kLumaG = 0.7152f, kLumaB = 0.0722f;

float held(float v, float lo, float hi, float neutral) {
    return std::isfinite(v) ? std::clamp(v, lo, hi) : neutral;
}

float smoothstep_f(float edge0, float edge1, float x) {
    const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

}  // namespace

bool CinemaGrade::neutral() const {
    return std::fabs(exposure - 1.0f) <= kEps && std::fabs(contrast) <= kEps &&
           std::fabs(highlights) <= kEps && std::fabs(shadows) <= kEps &&
           std::fabs(saturation - 1.0f) <= kEps && std::fabs(hue) <= kEps;
}

CinemaGrade CinemaGrade::clamped() const {
    CinemaGrade out;
    out.exposure = held(exposure, 0.40f, 1.60f, 1.0f);
    out.contrast = held(contrast, -1.0f, 1.0f, 0.0f);
    out.highlights = held(highlights, -1.0f, 1.0f, 0.0f);
    out.shadows = held(shadows, -1.0f, 1.0f, 0.0f);
    out.saturation = held(saturation, 0.0f, 2.0f, 1.0f);
    out.hue = held(hue, -180.0f, 180.0f, 0.0f);
    return out;
}

const char* cinema_grade_fragment() {
    return R"(
in vec2 uv;
out vec4 color;
uniform sampler2D uScene;
uniform vec4 uGradeA;  // exposure, contrast, highlights, shadows
uniform vec4 uGradeB;  // saturation, hue (radians), 0, 0

void main() {
    vec4 src = texture(uScene, uv);
    vec3 c = src.rgb;
    const vec3 kLuma = vec3(0.2126, 0.7152, 0.0722);

    // Exposure.
    c *= uGradeA.x;

    // Shadows and highlights: each works on its own end of the tones (Rec.709 luma masks), by up
    // to a quarter: shadows towards white in the darks, highlights along the colour in the brights.
    float luma_tone = dot(c, kLuma);
    float shadow_w = 1.0 - smoothstep(0.0, 0.55, luma_tone);
    float highlight_w = smoothstep(0.45, 1.0, luma_tone);
    float sh = uGradeA.w * 0.25 * shadow_w;
    float hi = uGradeA.z * 0.25 * highlight_w;
    c += sh * (vec3(1.0) - c) + hi * c;

    // Contrast about 0.5.
    if (uGradeA.y != 0.0) c = vec3(0.5) + (c - vec3(0.5)) * (1.0 + uGradeA.y * 0.5);

    // Saturation: the colour against its own luma.
    float luma_sat = dot(c, kLuma);
    c = mix(vec3(luma_sat), c, uGradeB.x);

    // Hue shift: a turn about the grey axis (Rodrigues' formula).
    if (abs(uGradeB.y) > 1e-6) {
        const float kInvSqrt3 = 0.57735026918962576;
        float cos_a = cos(uGradeB.y);
        float sin_a = sin(uGradeB.y);
        float k_dot_v = (c.r + c.g + c.b) * kInvSqrt3;
        vec3 k_cross_v = vec3(c.b - c.g, c.r - c.b, c.g - c.r) * kInvSqrt3;
        c = c * cos_a + k_cross_v * sin_a + vec3(kInvSqrt3) * k_dot_v * (1.0 - cos_a);
    }

    color = vec4(clamp(c, 0.0, 1.0), src.a);
}
)";
}

std::array<float, 3> apply_cinema_grade(float r, float g, float b, const CinemaGrade& grade) {
    const CinemaGrade p = grade.clamped();
    float c[3] = {r, g, b};

    for (float& v : c) v *= p.exposure;

    const float luma_tone = c[0] * kLumaR + c[1] * kLumaG + c[2] * kLumaB;
    const float shadow_w = 1.0f - smoothstep_f(0.0f, 0.55f, luma_tone);
    const float highlight_w = smoothstep_f(0.45f, 1.0f, luma_tone);
    const float sh = p.shadows * 0.25f * shadow_w;
    const float hi = p.highlights * 0.25f * highlight_w;
    for (float& v : c) v += sh * (1.0f - v) + hi * v;

    if (p.contrast != 0.0f) {
        const float factor = 1.0f + p.contrast * 0.5f;
        for (float& v : c) v = 0.5f + (v - 0.5f) * factor;
    }

    const float luma_sat = c[0] * kLumaR + c[1] * kLumaG + c[2] * kLumaB;
    for (float& v : c) v = luma_sat * (1.0f - p.saturation) + v * p.saturation;  // (GLSL's mix, as written)

    const float hue_rad = p.hue * kPi / 180.0f;
    if (std::fabs(hue_rad) > 1e-6f) {
        const float a = hue_rad;
        const float cos_a = std::cos(a), sin_a = std::sin(a);
        const float k_dot_v = (c[0] + c[1] + c[2]) * kInvSqrt3;
        const float cross[3] = {(c[2] - c[1]) * kInvSqrt3, (c[0] - c[2]) * kInvSqrt3,
                                (c[1] - c[0]) * kInvSqrt3};
        for (int i = 0; i < 3; i++)
            c[i] = c[i] * cos_a + cross[i] * sin_a + kInvSqrt3 * k_dot_v * (1.0f - cos_a);
    }

    for (float& v : c) v = std::clamp(v, 0.0f, 1.0f);
    return {c[0], c[1], c[2]};
}

}  // namespace ntr
