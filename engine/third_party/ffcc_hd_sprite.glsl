// ffcc patch: HD pictures (FfccHdSprites), spliced in before main() in 2DSpriteFS.glsl. The game's sprites (the rail map's
// train and places, the items, hearts and rupees) drawn sharper at a higher internal resolution.
//
// Hyllian's xBR (level 2), for each pixel drawn from the sprite's own 21 texels around it: the maths of xbr_scale() in
// texfilter/texfilter.c, which is at 2, 3 or 4 times (there: his MIT notice, which holds here too). So there is no larger
// copy of a sprite to make or keep: what the game does to one (its palette, flips, turns, a move of the HUD) is there
// already, and all that follows it (order, windows, blending, fades) is as before. It only ever reads the game's picture.
//
// A sprite's pixel stays see-through or solid, as the DS has it: the outline is cut where the blend is half covered.
// Past the sprite's edge its last texel goes on, so a picture made of several sprites has no gap where they meet.
// HdKey: a texel's brightness (0 to 48) and 1 if it is solid, 0 if see-through (then its colour counts for nothing).
vec4 HdTexel(ivec2 base, ivec2 at, ivec2 last)
{
    return texelFetch(SpriteTex, base + clamp(at, ivec2(0), last), 0);
}

vec2 HdKey(vec4 c)
{
    return c.a == 0.0 ? vec2(0.0) : vec2(dot(c.rgb, vec3(14.352, 28.176, 5.472)), 1.0);
}

// (two sets of four texels: their brightnesses and solid marks)
vec4 HdFar(vec4 la, vec4 sa, vec4 lb, vec4 sb)
{
    return abs(sa - sb) * 48.0 + abs(la - lb) * sa * sb;
}

vec4 HdOther(vec4 la, vec4 sa, vec4 lb, vec4 sb)
{
    return step(vec4(0.01), HdFar(la, sa, lb, sb));
}

vec4 HdNear(vec4 la, vec4 sa, vec4 lb, vec4 sb)
{
    return step(HdFar(la, sa, lb, sb), vec4(15.0));
}

// `coord`: where in the sprite, in its texels; `size`: the sprite's; `px`: how many texels a drawn pixel covers.
vec4 HdSpritePixel(int sprite, vec2 coord, ivec2 size, float px)
{
    ivec2 base = ivec2((sprite & 0xF) * 64, (sprite >> 4) * 64);
    ivec2 last = size - 1;
    ivec2 at = clamp(ivec2(coord), ivec2(0), last);
    vec4 E = texelFetch(SpriteTex, base + at, 0);
    if (px > 0.75) return E; // the DS's own resolution: its own pixels

    vec4 B = HdTexel(base, at + ivec2(0, -1), last), D = HdTexel(base, at + ivec2(-1, 0), last);
    vec4 H = HdTexel(base, at + ivec2(0, 1), last), F = HdTexel(base, at + ivec2(1, 0), last);
    vec2 kb = HdKey(B), kd = HdKey(D), kh = HdKey(H), kf = HdKey(F), ke = HdKey(E);

    // Four corners at once: x below right, y above right, z above left, w below left. (l: brightness, s: solid)
    vec4 lb = vec4(kb.x, kd.x, kh.x, kf.x), sb = vec4(kb.y, kd.y, kh.y, kf.y);
    vec4 ld = lb.yzwx, sd = sb.yzwx, lf = lb.wxyz, sf = sb.wxyz, lh = lb.zwxy, sh = sb.zwxy;
    vec4 le = vec4(ke.x), se = vec4(ke.y);
    vec4 edge = HdOther(le, se, lf, sf) * HdOther(le, se, lh, sh);
    if (edge == vec4(0.0)) return E;

    vec2 k0 = HdKey(HdTexel(base, at + ivec2(1, -1), last)), k1 = HdKey(HdTexel(base, at + ivec2(-1, -1), last));
    vec2 k2 = HdKey(HdTexel(base, at + ivec2(-1, 1), last)), k3 = HdKey(HdTexel(base, at + ivec2(1, 1), last));
    vec4 lc = vec4(k0.x, k1.x, k2.x, k3.x), sc = vec4(k0.y, k1.y, k2.y, k3.y);
    vec4 lg = lc.zwxy, sg = sc.zwxy, li = lc.wxyz, si = sc.wxyz;
    k0 = HdKey(HdTexel(base, at + ivec2(2, 1), last)), k1 = HdKey(HdTexel(base, at + ivec2(1, -2), last));
    k2 = HdKey(HdTexel(base, at + ivec2(-2, -1), last)), k3 = HdKey(HdTexel(base, at + ivec2(-1, 2), last));
    vec4 li4 = vec4(k0.x, k1.x, k2.x, k3.x), si4 = vec4(k0.y, k1.y, k2.y, k3.y);
    k0 = HdKey(HdTexel(base, at + ivec2(1, 2), last)), k1 = HdKey(HdTexel(base, at + ivec2(2, -1), last));
    k2 = HdKey(HdTexel(base, at + ivec2(-1, -2), last)), k3 = HdKey(HdTexel(base, at + ivec2(-2, 1), last));
    vec4 li5 = vec4(k0.x, k1.x, k2.x, k3.x), si5 = vec4(k0.y, k1.y, k2.y, k3.y);
    k0 = HdKey(HdTexel(base, at + ivec2(0, 2), last)), k1 = HdKey(HdTexel(base, at + ivec2(2, 0), last));
    k2 = HdKey(HdTexel(base, at + ivec2(0, -2), last)), k3 = HdKey(HdTexel(base, at + ivec2(-2, 0), last));
    vec4 lh5 = vec4(k0.x, k1.x, k2.x, k3.x), sh5 = vec4(k0.y, k1.y, k2.y, k3.y);
    vec4 lf4 = lh5.yzwx, sf4 = sh5.yzwx;

    vec4 one = vec4(1.0);
    vec4 near_eg = HdNear(le, se, lg, sg), near_ec = HdNear(le, se, lc, sc);
    vec4 corner = (one - HdNear(lf, sf, lb, sb)) * (one - HdNear(lf, sf, lc, sc))
        + (one - HdNear(lh, sh, ld, sd)) * (one - HdNear(lh, sh, lg, sg))
        + HdNear(le, se, li, si) * ((one - HdNear(lf, sf, lf4, sf4)) * (one - HdNear(lf, sf, li4, si4))
            + (one - HdNear(lh, sh, lh5, sh5)) * (one - HdNear(lh, sh, li5, si5)))
        + near_eg + near_ec;
    vec4 along = HdFar(le, se, lc, sc) + HdFar(le, se, lg, sg) + HdFar(li, si, lh5, sh5) + HdFar(li, si, lf4, sf4)
        + 4.0 * HdFar(lh, sh, lf, sf);
    vec4 across = HdFar(lh, sh, ld, sd) + HdFar(lh, sh, li5, si5) + HdFar(lf, sf, li4, si4) + HdFar(lf, sf, lb, sb)
        + 4.0 * HdFar(le, se, li, si);
    vec4 fg = HdFar(lf, sf, lg, sg), hc = HdFar(lh, sh, lc, sc);
    vec4 soft = step(along, across) * edge;
    vec4 full = step(along + 0.1, across) * step(vec4(0.5), edge * corner);
    vec4 flatter = step(2.0 * fg, hc) * HdOther(le, se, lg, sg) * HdOther(ld, sd, lg, sg) * full;
    vec4 steeper = step(2.0 * hc, fg) * HdOther(le, se, lc, sc) * HdOther(lb, sb, lc, sc) * full;

    vec2 p = coord - vec2(at);
    const vec4 ay = vec4(1.0, -1.0, -1.0, 1.0), co = vec4(1.5, 0.5, -0.5, 0.5);
    vec4 r45 = ay * p.y + vec4(1.0, 1.0, -1.0, -1.0) * p.x;
    vec4 r30 = ay * p.y + vec4(0.5, 2.0, -0.5, -2.0) * p.x;
    vec4 r60 = ay * p.y + vec4(2.0, 0.5, -2.0, -0.5) * p.x;
    vec4 d30 = vec4(0.5, 1.0, 0.5, 1.0) * px, d60 = vec4(1.0, 0.5, 1.0, 0.5) * px;
    vec4 m = clamp((r45 + px - co - 0.25) / (2.0 * px), 0.0, 1.0) * soft;
    m = max(m, clamp((r45 + px - co) / (2.0 * px), 0.0, 1.0) * full);
    m = max(m, clamp((r30 + d30 - vec4(1.0, 1.0, -0.5, 0.0)) / (2.0 * d30), 0.0, 1.0) * flatter);
    m = max(m, clamp((r60 + d60 - vec4(2.0, 0.0, -1.0, 0.5)) / (2.0 * d60), 0.0, 1.0) * steeper);
    vec4 first = step(HdFar(le, se, lf, sf), HdFar(le, se, lh, sh));

    // (colours weighted by being solid, so that a see-through texel's own colour never shows)
    B = vec4(B.rgb, 1.0) * kb.y, D = vec4(D.rgb, 1.0) * kd.y, H = vec4(H.rgb, 1.0) * kh.y, F = vec4(F.rgb, 1.0) * kf.y;
    vec4 e = vec4(E.rgb, 1.0) * ke.y;
    vec4 r1 = mix(e, first.x > 0.5 ? F : H, m.x);
    r1 = mix(r1, first.z > 0.5 ? D : B, m.z);
    vec4 r2 = mix(e, first.y > 0.5 ? B : F, m.y);
    r2 = mix(r2, first.w > 0.5 ? H : D, m.w);
    vec4 r = dot(abs(e - r2), one) >= dot(abs(e - r1), one) ? r2 : r1;
    return r.a < 0.5 ? vec4(0.0) : vec4(r.rgb / r.a, 1.0);
}

