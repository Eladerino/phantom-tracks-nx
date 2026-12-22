// Post-processing screen filter fragment shader bodies (appended to kHeader / ES 3.00 or GL 3.30 header in
// GlPresenter). Each shader uses uTex (sampler2DArray), uLayer, uSwap, uSrc, uGrid, uDst, uOpts, uCrop, uTexInfo,
// and uFade. Avoids unsigned integer shifts and implicit int-to-float literals for Adreno 5xx GLES 3.00 safety.
#pragma once

#include "screen_bend.hpp"

namespace ntr {

namespace detail {

inline constexpr const char* kFilterCommon = R"(
in vec2 vUV;
in vec2 vPos;
out vec4 oColor;
uniform sampler2DArray uTex;
uniform float uLayer;
uniform int uSwap;
uniform float uFade;
uniform vec4 uSrc;      // visible texels: (w, h, 1/w, 1/h)
uniform vec4 uGrid;     // logical DS grid: (w, h, 1/w, 1/h)
uniform vec4 uDst;      // destination rect: (w, h, 1/w, 1/h)
uniform vec4 uOpts;     // (strength, 0, 0, 0)
uniform vec4 uCrop;     // (u0, v0, spanU, spanV)
uniform vec4 uTexInfo;  // (texW, texH, 0, 0)

vec2 to_local_uv(vec2 uv) {
    return clamp((uv - uCrop.xy) / uCrop.zw, 0.0, 1.0);
}

vec3 sample_rgb(vec2 uv_local) {
    vec2 tex_uv = uCrop.xy + clamp(uv_local, 0.0, 1.0) * uCrop.zw;
    vec3 c = texture(uTex, vec3(tex_uv, uLayer)).rgb;
    return uSwap == 1 ? c.bgr : c;
}

vec3 texel_at(ivec2 p) {
    ivec2 p0 = ivec2(floor(uCrop.xy * uTexInfo.xy + 0.001));
    ivec2 span = max(ivec2(floor(uCrop.zw * uTexInfo.xy + 0.5)), ivec2(1));
    ivec2 tp = clamp(p0 + clamp(p, ivec2(0), span - 1), ivec2(0), ivec2(uTexInfo.xy) - 1);
    vec3 c = texelFetch(uTex, ivec3(tp, int(uLayer + 0.5)), 0).rgb;
    return uSwap == 1 ? c.bgr : c;
}

vec3 sample_sharp(vec2 local_uv) {
    vec2 pos = local_uv * uSrc.xy;
    vec2 scale = max(floor(uDst.xy * uSrc.zw), vec2(1.0));
    vec2 region = 0.5 - 0.5 / scale;
    vec2 d = fract(pos) - 0.5;
    vec2 f = (d - clamp(d, -region, region)) * scale + 0.5;
    vec2 uv_s = (floor(pos) + f) * uSrc.zw;
    return sample_rgb(uv_s);
}

float integrated_scanline(float source_y, float scale_y) {
    float footprint = 1.0 / max(scale_y, 0.0001);
    float line = 0.0;
    for (int tap = 0; tap < 8; tap++) {
        float offset = ((float(tap) + 0.5) / 8.0 - 0.5) * footprint;
        float phase = fract(source_y + offset);
        float dark = 1.0 - smoothstep(0.16, 0.18, abs(phase - 0.75));
        line += 1.0 - 0.30 * dark;
    }
    return line / 8.0;
}

float integrated_row_gap(float source_y, float scale_y, float gap_width) {
    float footprint = 1.0 / max(scale_y, 0.0001);
    float gap = 0.0;
    for (int tap = 0; tap < 8; tap++) {
        float offset = ((float(tap) + 0.5) / 8.0 - 0.5) * footprint;
        float phase = fract(source_y + offset);
        gap += smoothstep(0.0, gap_width, 1.0 - phase);
    }
    return gap / 8.0;
}
)";

// 1: Sharp pixels (sharp bilinear)
inline constexpr const char* kFilterSharp = R"(
void main() {
    vec2 luv = to_local_uv(vUV);
    oColor = vec4(sample_sharp(luv), uFade);
}
)";

// 2: Smooth edges (diagonal-directed xBR-style 1-pass smoothing)
inline constexpr const char* kFilterSmooth = R"(
float yuv_diff(vec3 a, vec3 b) {
    vec3 d = a - b;
    float y = dot(d, vec3(0.299, 0.587, 0.114));
    float u = dot(d, vec3(-0.169, -0.331, 0.5));
    float v = dot(d, vec3(0.5, -0.419, -0.081));
    return abs(y) * 48.0 + abs(u) * 7.0 + abs(v) * 6.0;
}
bool same_col(vec3 a, vec3 b) { return yuv_diff(a, b) < 1.0; }

void main() {
    vec2 luv = to_local_uv(vUV);
    vec2 pos = luv * uSrc.xy;
    ivec2 ip = ivec2(floor(pos));
    vec2 fp = fract(pos);
    ivec2 dir = ivec2(fp.x < 0.5 ? -1 : 1, fp.y < 0.5 ? -1 : 1);

    vec3 e = texel_at(ip);
    vec3 h = texel_at(ip + ivec2(dir.x, 0));
    vec3 v = texel_at(ip + ivec2(0, dir.y));
    vec3 c = texel_at(ip + dir);
    vec3 ho = texel_at(ip - ivec2(dir.x, 0));
    vec3 vo = texel_at(ip - ivec2(0, dir.y));

    vec3 color = e;
    if (same_col(h, v) && !same_col(e, h) && (!same_col(h, ho) || !same_col(v, vo) || same_col(c, h))) {
        vec2 q = abs(fp - 0.5) * 2.0;
        float d = q.x + q.y;
        float aa = max(fwidth(d), 0.02) * 0.75;
        float w = smoothstep(1.0 - aa, 1.0 + aa, d) * uOpts.x;
        color = mix(e, h, w);
    }
    oColor = vec4(color, uFade);
}
)";

// 3: CRT (Gaussian beam scanlines + horizontal bleed + aperture grille mask)
inline constexpr const char* kFilterCrt = R"(
vec3 to_lin(vec3 c) { return pow(max(c, 0.0), vec3(2.2)); }

vec3 sample_horiz(float uv_x, float line_v) {
    float dx = 0.35 * uGrid.z;
    vec3 c0 = to_lin(sample_rgb(vec2(uv_x - dx, line_v)));
    vec3 c1 = to_lin(sample_rgb(vec2(uv_x,      line_v)));
    vec3 c2 = to_lin(sample_rgb(vec2(uv_x + dx, line_v)));
    return c1 * 0.60 + (c0 + c2) * 0.20;
}

void main() {
    vec2 luv = to_local_uv(vUV);
    float strength = uOpts.x;
    if (strength <= 0.0) {
        oColor = vec4(sample_rgb(luv), uFade);
        return;
    }
    vec2 pos = luv * uGrid.xy;
    float iy = floor(pos.y);
    float fy = fract(pos.y) - 0.5;
    float ny = fy < 0.0 ? iy - 1.0 : iy + 1.0;

    vec3 a = sample_horiz(luv.x, (iy + 0.5) * uGrid.w);
    vec3 b = sample_horiz(luv.x, clamp(ny + 0.5, 0.5, uGrid.y - 0.5) * uGrid.w);

    vec3 wa = mix(vec3(0.30), vec3(0.45), sqrt(a));
    vec3 wb = mix(vec3(0.30), vec3(0.45), sqrt(b));
    vec3 beam = a * exp(-0.5 * (fy * fy) / (wa * wa))
              + b * exp(-0.5 * ((1.0 - abs(fy)) * (1.0 - abs(fy))) / (wb * wb));
    beam *= 1.25;
    beam *= mix(1.0, integrated_scanline(pos.y, uDst.y * uGrid.w), strength);

    vec3 mask = vec3(1.0);
    if (uDst.x * uGrid.z >= 3.0) {
        int col = int(mod(gl_FragCoord.x, 3.0));
        mask = col == 0 ? vec3(1.0, 0.7, 0.7) : col == 1 ? vec3(0.7, 1.0, 0.7) : vec3(0.7, 0.7, 1.0);
        beam *= 1.2;
    }
    vec3 plain = to_lin(sample_rgb(luv));
    vec3 c = mix(plain, beam * mask, strength);
    oColor = vec4(pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2)), uFade);
}
)";

// 4: Scanlines (240p clean integrated scanlines over sharp-bilinear picture)
inline constexpr const char* kFilterScanlines = R"(
void main() {
    vec2 luv = to_local_uv(vUV);
    float strength = uOpts.x;
    if (strength <= 0.0) {
        oColor = vec4(sample_rgb(luv), uFade);
        return;
    }
    vec3 color = sample_sharp(luv);
    float scale_y = uDst.y * uGrid.w;
    float factor = mix(1.0, integrated_scanline(luv.y * uGrid.y, scale_y), strength);
    oColor = vec4(color * factor, uFade);
}
)";

// 5: LCD Grid (DSi subpixel RGB stripes + pixel gaps)
inline constexpr const char* kFilterLcdGrid = R"(
void main() {
    vec2 luv = to_local_uv(vUV);
    float strength = uOpts.x;
    if (strength <= 0.0) {
        oColor = vec4(sample_rgb(luv), uFade);
        return;
    }
    vec3 color = sample_sharp(luv);
    vec2 pos = luv * uGrid.xy;
    vec2 scale = max(floor(uDst.xy * uGrid.zw), vec2(1.0));

    float t = fract(pos.x);
    float w = 0.04;
    float bR = 1.0 - smoothstep(1.0 / 3.0 - w, 1.0 / 3.0 + w, t);
    float bG = smoothstep(1.0 / 3.0 - w, 1.0 / 3.0 + w, t)
             * (1.0 - smoothstep(2.0 / 3.0 - w, 2.0 / 3.0 + w, t));
    float bB = smoothstep(2.0 / 3.0 - w, 2.0 / 3.0 + w, t);
    vec3 weights = vec3(0.95 + 0.15 * bR, 0.95 + 0.15 * bG, 0.95 + 0.15 * bB);
    float stripeMix = smoothstep(2.0, 4.0, scale.x);
    vec3 sub = mix(vec3(1.0), weights, stripeMix);

    float minScale = min(scale.x, scale.y);
    float scale_y = uDst.y * uGrid.w;
    float gw = min(1.0 / max(scale_y, 1.0), 0.15);
    float gapFade = smoothstep(1.0, 2.0, minScale);
    float ex = smoothstep(0.0, gw, 1.0 - fract(pos.x));
    float ey = integrated_row_gap(pos.y, scale_y, gw);
    float gap = ex * ey;

    float gap_fraction = 2.0 * gw - gw * gw;
    float depth = strength * gapFade;
    float gapMul = mix(0.78, 1.0, gap);
    float denom = max(1.0 - gap_fraction * 0.22 * depth, 0.5);

    vec3 masked = color * sub * mix(1.0, gapMul, gapFade);
    vec3 outc = mix(color, masked, strength) * (1.0 / denom);
    oColor = vec4(clamp(outc, 0.0, 1.0), uFade);
}
)";

// 6: Handheld Color (early-2000s warm washed handheld gamma curve)
inline constexpr const char* kFilterHandheld = R"(
void main() {
    vec2 luv = to_local_uv(vUV);
    vec3 color = sample_sharp(luv);
    float strength = uOpts.x;

    vec3 gray = vec3(dot(color, vec3(0.299, 0.587, 0.114)));
    vec3 washed = mix(gray, color, 0.55);
    washed = pow(clamp(washed, 0.0, 1.0), vec3(1.15));
    washed.r *= 1.06;
    washed.b *= 0.92;
    vec3 outc = mix(color, washed, strength);
    oColor = vec4(clamp(outc, 0.0, 1.0), uFade);
}
)";

// 7: LCD Grid + Handheld Color
inline constexpr const char* kFilterLcdHandheld = R"(
void main() {
    vec2 luv = to_local_uv(vUV);
    float strength = uOpts.x;
    vec3 color = sample_sharp(luv);
    vec2 pos = luv * uGrid.xy;
    vec2 scale = max(floor(uDst.xy * uGrid.zw), vec2(1.0));

    vec3 gray = vec3(dot(color, vec3(0.299, 0.587, 0.114)));
    vec3 washed = mix(gray, color, 0.55);
    washed = pow(clamp(washed, 0.0, 1.0), vec3(1.15));
    washed.r *= 1.06;
    washed.b *= 0.92;
    vec3 c = washed;

    float t = fract(pos.x);
    float w = 0.04;
    float bR = 1.0 - smoothstep(1.0 / 3.0 - w, 1.0 / 3.0 + w, t);
    float bG = smoothstep(1.0 / 3.0 - w, 1.0 / 3.0 + w, t)
             * (1.0 - smoothstep(2.0 / 3.0 - w, 2.0 / 3.0 + w, t));
    float bB = smoothstep(2.0 / 3.0 - w, 2.0 / 3.0 + w, t);
    vec3 weights = vec3(0.95 + 0.15 * bR, 0.95 + 0.15 * bG, 0.95 + 0.15 * bB);
    float stripeMix = smoothstep(2.0, 4.0, scale.x);
    vec3 sub = mix(vec3(1.0), weights, stripeMix);

    float minScale = min(scale.x, scale.y);
    float scale_y = uDst.y * uGrid.w;
    float gw = min(1.0 / max(minScale, 1.0), 0.15);
    float gapFade = smoothstep(1.0, 2.0, minScale);
    float ex = smoothstep(0.0, gw, 1.0 - fract(pos.x));
    float ey = integrated_row_gap(pos.y, scale_y, gw);
    float gap = ex * ey;

    float gap_fraction = 2.0 * gw - gw * gw;
    float depth = strength * gapFade;
    float gapMul = mix(0.78, 1.0, gap);
    float denom = max(1.0 - gap_fraction * 0.22 * depth, 0.5);

    vec3 masked = c * sub * mix(1.0, gapMul, gapFade);
    vec3 outc = mix(color, masked, strength) * (1.0 / denom);
    oColor = vec4(clamp(outc, 0.0, 1.0), uFade);
}
)";

// 8: CRT Plus (curvature, phosphor mask, scanline beams, bloom, vignette)
inline constexpr const char* kFilterCrtPlus = NTR_BEND_TEXT(NTR_BEND_FUNCTION) R"(
vec3 to_lin(vec3 c) { return pow(max(c, 0.0), vec3(2.2)); }
vec3 to_srgb(vec3 c) { return pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2)); }

void main() {
    vec2 luv = to_local_uv(vUV);
    float strength = uOpts.x;
    if (strength <= 0.0) {
        oColor = vec4(sample_rgb(luv), uFade);
        return;
    }
    vec2 cc = luv * 2.0 - 1.0;
    float r2 = dot(cc, cc);
    cc *= bend_scale(cc.x, cc.y, strength);  // (screen_bend.hpp: the touch bends the same)
    vec2 uv = cc * 0.5 + 0.5;
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) {
        oColor = vec4(0.0, 0.0, 0.0, uFade);
        return;
    }

    vec2 gpos = uv * uGrid.xy;
    vec3 plain = to_lin(sample_rgb(uv));
    float scan = mix(1.0, integrated_scanline(gpos.y, uDst.y * uGrid.w), strength);

    vec3 mask = vec3(1.0);
    if (uDst.x * uGrid.z >= 2.0) {
        int col = int(mod(gl_FragCoord.x, 3.0));
        mask = col == 0 ? vec3(1.15, 0.8, 0.8) : col == 1 ? vec3(0.8, 1.15, 0.8) : vec3(0.8, 0.8, 1.15);
        mask = mix(vec3(1.0), mask, strength);
    }

    vec3 bloom = vec3(0.0);
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++)
            bloom += to_lin(sample_rgb(uv + vec2(float(dx), float(dy)) * uGrid.zw));
    bloom /= 9.0;
    bloom = smoothstep(0.3, 0.8, bloom) * bloom * 0.4 * strength;

    vec3 c = plain * scan * mask + bloom;
    c *= 1.0 - 0.35 * strength * r2;
    oColor = vec4(to_srgb(c), uFade);
}
)";

// 9: Edge Smoothing (3x3 EPX-inspired diagonal smoothing)
inline constexpr const char* kFilterEdgeSmoothing = R"(
vec3 col_eq(vec3 a, vec3 b) { return step(abs(a - b), vec3(0.08)); }
bool vec_one(vec3 v) { return v.x > 0.5 && v.y > 0.5 && v.z > 0.5; }

void main() {
    float strength = uOpts.x;
    vec2 luv = to_local_uv(vUV);
    vec2 pos = luv * uSrc.xy;
    ivec2 ic = ivec2(floor(pos));

    vec3 a = texel_at(ic + ivec2(-1, -1)), b = texel_at(ic + ivec2(0, -1)), c = texel_at(ic + ivec2(1, -1));
    vec3 d = texel_at(ic + ivec2(-1,  0)), e = texel_at(ic),                 f = texel_at(ic + ivec2(1,  0));
    vec3 g = texel_at(ic + ivec2(-1,  1)), h = texel_at(ic + ivec2(0,  1)), i = texel_at(ic + ivec2(1,  1));

    vec3 col = e;
    if (vec_one(col_eq(a, d)) && vec_one(col_eq(a, b)) && !vec_one(col_eq(a, e))) col = mix(col, a, 0.5 * strength);
    if (vec_one(col_eq(c, b)) && vec_one(col_eq(c, f)) && !vec_one(col_eq(c, e))) col = mix(col, c, 0.5 * strength);
    if (vec_one(col_eq(g, d)) && vec_one(col_eq(g, h)) && !vec_one(col_eq(g, e))) col = mix(col, g, 0.5 * strength);
    if (vec_one(col_eq(i, f)) && vec_one(col_eq(i, h)) && !vec_one(col_eq(i, e))) col = mix(col, i, 0.5 * strength);

    vec2 fr = fract(pos);
    vec3 bilin = mix(mix(e, f, fr.x), mix(h, i, fr.x), fr.y);
    col = mix(col, bilin, (1.0 - strength) * 0.25);
    oColor = vec4(clamp(col, 0.0, 1.0), uFade);
}
)";

// 10: DS Colour (lifted blacks, lower contrast, cool washed gamma)
inline constexpr const char* kFilterDsColour = R"(
void main() {
    float strength = uOpts.x;
    vec2 luv = to_local_uv(vUV);
    vec3 c = texel_at(ivec2(floor(luv * uSrc.xy)));
    vec3 graded = c * 0.85 + 0.06;
    float luma = dot(graded, vec3(0.299, 0.587, 0.114));
    graded = mix(graded, vec3(luma), 0.35);
    graded *= vec3(0.92, 0.95, 1.08);
    graded = pow(clamp(graded, 0.0, 1.0), vec3(0.9));
    vec3 outc = mix(c, graded, strength);
    oColor = vec4(clamp(outc, 0.0, 1.0), uFade);
}
)";

}  // namespace detail
}  // namespace ntr
