#!/usr/bin/env python3
"""Draws the gateway's two scenes (res/scene_ph.qoi, res/scene_st.qoi, 1000x720), their titles and its icon (icon.jpg),
and the two games' own icons (games/<game>: frontend/res/icon.jpg and app.ico, the phone's mipmap-*/ic_launcher.png).

Original art made from shapes in this script (no game artwork). Both scenes share one horizon, so side by side they are
one view: a night sea with the moon behind an hourglass, and a sunset behind a locomotive with its rails. Each is an SVG,
drawn by a Chromium browser without a window; Pillow reads the pictures back, and they
are kept as QOI (qoiformat.org), which the gateway reads without a library.

    python tools/gen_scenes.py <msedge or chrome program> [folder for the .svg and .png files]
"""
import math
import pathlib
import random
import subprocess
import sys
import tempfile

from PIL import Image, ImageDraw

W, H, CX, HORIZON = 1000, 720, 500, 430
HERE = pathlib.Path(__file__).resolve().parent.parent
REPO = HERE.parent.parent
TITLE = 'font-family="Georgia" font-weight="bold" font-size="60" text-anchor="middle"'


def svg(defs, body):
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}"><defs>'
            '<filter id="b4" x="-50%" y="-50%" width="200%" height="200%"><feGaussianBlur stdDeviation="4"/></filter>'
            '<filter id="b14" x="-50%" y="-50%" width="200%" height="200%"><feGaussianBlur stdDeviation="14"/></filter>'
            '<filter id="b40" x="-80%" y="-80%" width="260%" height="260%"><feGaussianBlur stdDeviation="40"/></filter>'
            f'{defs}</defs>{body}</svg>')


def gradient(name, *stops, across=False):
    to = 'x2="1" y2="0"' if across else 'x2="0" y2="1"'
    return (f'<linearGradient id="{name}" x1="0" y1="0" {to}>' +
            ''.join(f'<stop offset="{o}" stop-color="{c}" stop-opacity="{a[0] if a else 1}"/>' for o, c, *a in stops) +
            '</linearGradient>')


def cloud(rng, x, y, width, height, colour, opacity=1.0):
    """A flat-bottomed cloud: round puffs along a base line."""
    out, at = f'<g fill="{colour}" opacity="{opacity}"><rect x="{x}" y="{y - 9}" width="{width}" height="9" rx="4.5"/>', x + 8
    while at < x + width - 8:
        t = (at - x) / width
        r = height * (0.35 + 0.65 * math.sin(math.pi * t)) * rng.uniform(0.75, 1.0)
        out += f'<path d="M{at - r:.0f} {y} a{r:.0f} {r:.0f} 0 0 1 {2 * r:.0f} 0z"/>'
        at += r * 0.9
    return out + '</g>'


def hourglass_scene(icon=False, small=False):
    """icon: only what reads in a square; small: for 16 to 48 px, the glass alone, its lines thick."""
    rng = random.Random(7)
    edge = 13 if small else 8 if icon else 5
    defs = (gradient('sky', (0, '#040a1c'), (0.5, '#0a2140'), (1, '#1d6079')) +
            gradient('sea', (0, '#14546a'), (0.25, '#0b3349'), (1, '#030c1a')) +
            (gradient('moon', (0, '#2c8da0'), (1, '#175a73')) if small else gradient('moon', (0, '#eafaf2'), (1, '#7cc7cd'))) +
            gradient('cap', (0, '#3fb3b0'), (0.5, '#1f7f86'), (1, '#0f4f5e')) +
            gradient('sand', (0, '#ffe39a'), (1, '#e09a35')) +
            gradient('glass', (0, '#0c3550', 0.72), (0.45, '#1b5d73', 0.45), (1, '#0a2c45', 0.8), across=True) +
            gradient('post', (0, '#f6d68c'), (0.4, '#c48a35'), (1, '#7c4f1c'), across=True) +
            gradient('foot', (0, '#030c1a', 0), (1, '#030c1a', 0.85)))
    b = f'<rect width="{W}" height="{H}" fill="url(#sky)"/>'
    for _ in range(0 if icon else 150):
        x, y = rng.uniform(0, W), rng.uniform(0, HORIZON - 60)
        if math.hypot(x - CX, y - 250) < 230:
            continue
        b += f'<circle cx="{x:.1f}" cy="{y:.1f}" r="{rng.choice([0.8, 0.8, 1.1, 1.5, 2])}" fill="#dff5f4" opacity="{rng.uniform(.3, .95):.2f}"/>'
    b += f'<circle cx="{CX}" cy="250" r="250" fill="#4fb3c4" opacity=".45" filter="url(#b40)"/>'
    b += f'<circle cx="{CX}" cy="250" r="192" fill="url(#moon)"/>'
    for x, y, r in ((390, 190, 26), (420, 330, 36), (610, 170, 20), (625, 300, 30), (560, 105, 15), (360, 270, 13)):
        b += f'<circle cx="{x}" cy="{y}" r="{r}" fill="#63b0ba" opacity=".35"/>'
    b += cloud(rng, -40, HORIZON, 330, 62, '#2a6f86', .75) + cloud(rng, 690, HORIZON, 380, 74, '#2a6f86', .75)
    b += cloud(rng, 180, HORIZON, 260, 36, '#1b5068', .95) + cloud(rng, 600, HORIZON, 240, 34, '#1b5068', .95)
    # the sea, its moonlit path and swell lines
    b += f'<rect y="{HORIZON}" width="{W}" height="{H - HORIZON}" fill="url(#sea)"/>'
    b += f'<path d="M{CX - 130} {HORIZON} L{CX + 130} {HORIZON} L{CX + 330} {H} L{CX - 330} {H}z" fill="#7fd6dc" opacity=".16" filter="url(#b14)"/>'
    if icon:  # (two bold swells for the fine ones)
        for y, c in ((436, '#1d7185'), (466, '#0f4459')):
            b += f'<path d="M200 {y} ' + 'q25 -16 50 0 t50 0 ' * 6 + f'L800 {H} L200 {H}z" fill="{c}"/>'
    y = H if icon else HORIZON + 3.0
    while y < H:
        d = (y - HORIZON) / (H - HORIZON)
        for _ in range(7):
            x, w = CX + rng.gauss(0, 60 + 120 * d), rng.uniform(10, 34) * (0.5 + 2.6 * d)
            b += (f'<ellipse cx="{x:.0f}" cy="{y:.1f}" rx="{w:.0f}" ry="{0.8 + 2.6 * d:.1f}" fill="#c9f3ee" '
                  f'opacity="{rng.uniform(.25, .8) * (1 - .55 * d):.2f}"/>')
        for _ in range(3):
            x, w = rng.uniform(0, W), rng.uniform(40, 120) * (0.5 + 2 * d)
            b += f'<ellipse cx="{x:.0f}" cy="{y:.1f}" rx="{w:.0f}" ry="{0.6 + 1.6 * d:.1f}" fill="#3d93a6" opacity=".35"/>'
        y += 5 + 20 * d
    # a small steamer on the horizon, left, with a cannon at its bow
    b += '' if icon else ('<g transform="translate(262 431)" fill="#061a2b"><path d="M-46 -15 L50 -19 L40 2 L-36 2z"/>'
          '<rect x="-24" y="-30" width="34" height="16" rx="2"/><path d="M-11 -54 L3 -54 L1 -30 L-9 -30z"/>'
          '<path d="M20 -15 L24 -25 L36 -25 L40 -17z"/>'
          '<g transform="translate(29 -31) rotate(-24)"><circle cx="-13" cy="0" r="3"/><circle cx="-3" cy="0" r="9"/>'
          '<path d="M-3 -9 L19 -6.5 L19 6.5 L-3 9z"/><path d="M17 -6.5 L25 -10 Q28 0 25 10 L17 6.5z"/>'
          '<path d="M-5 -7.5 L18 -5" stroke="#5fa9b5" stroke-width="1.6" stroke-linecap="round"/></g><circle cx="-18" cy="-9" r="11"/>'
          '<g fill="#ffd27a"><rect x="-19" y="-26" width="5" height="5"/><rect x="-9" y="-26" width="5" height="5"/><rect x="1" y="-26" width="5" height="5"/></g>'
          '<g fill="#9fc9cf" opacity=".5"><circle cx="-8" cy="-62" r="6"/><circle cx="-19" cy="-71" r="8"/><circle cx="-34" cy="-79" r="10"/></g></g>')
    # the hourglass, standing on the water
    glass = ('M412 122 C412 206 484 226 487 268 C484 310 412 330 412 412 L588 412 C588 330 516 310 513 268 '
             'C516 226 588 206 588 122z')
    b += f'<ellipse cx="{CX}" cy="{HORIZON + 8}" rx="150" ry="13" fill="#04121f" opacity=".7" filter="url(#b4)"/>'
    b += f'<ellipse cx="{CX}" cy="350" rx="110" ry="90" fill="#ffd27a" opacity=".35" filter="url(#b40)"/>'
    b += f'<path d="{glass}" fill="url(#glass)"/>'
    b += '<path d="M432 182 Q500 196 568 182 C556 220 516 232 511 266 L489 266 C484 232 444 220 432 182z" fill="url(#sand)"/>'
    b += '<path d="M432 182 Q500 170 568 182 Q500 196 432 182z" fill="#fff0c0"/>'
    b += '<rect x="497.5" y="262" width="5" height="90" fill="#ffd98a"/>'
    b += '<path d="M420 411 C424 384 462 372 500 338 C538 372 576 384 580 411z" fill="url(#sand)"/>'
    b += f'<path d="{glass}" fill="none" stroke="#eafcf8" stroke-width="{edge}"/>'
    b += '<path d="M430 136 C432 186 462 206 478 232" fill="none" stroke="#fff" stroke-width="7" stroke-linecap="round" opacity=".55"/>'
    b += '<path d="M430 396 C432 356 452 336 470 320" fill="none" stroke="#fff" stroke-width="5" stroke-linecap="round" opacity=".35"/>'
    for x in () if small else (384, 602):
        b += f'<rect x="{x}" y="112" width="14" height="306" fill="url(#post)"/>'
        for y in (150, 262, 374):
            b += f'<rect x="{x - 4}" y="{y}" width="22" height="13" rx="5" fill="url(#post)"/>'
    for y in (86, 408):
        b += f'<rect x="362" y="{y}" width="276" height="34" rx="11" fill="url(#cap)" stroke="#d5f5ee" stroke-width="{0 if small else 3.5}"/>'
        b += f'<rect x="376" y="{y + 7}" width="248" height="5" rx="2.5" fill="#b9f0e6" opacity=".6"/>'
        for x in () if small else (430, 500, 570):
            b += f'<path d="M{x} {y + 13} l7 8 l-7 8 l-7 -8z" fill="#ffd27a"/>'
    if not icon:
        b += f'<rect y="{HORIZON + 10}" width="{W}" height="{H - HORIZON - 10}" fill="url(#foot)"/>'
    return svg(defs, b)


def train_scene(icon=False, small=False):
    rng = random.Random(11)
    defs = (gradient('sky', (0, '#1a1036'), (0.42, '#6d2a52'), (0.75, '#d8683f'), (1, '#ffbf6b')) +
            gradient('sun', (0, '#fff3c4'), (1, '#ffb04d')) +
            gradient('land', (0, '#5c3038'), (0.22, '#371c2b'), (1, '#0d0710')) +
            gradient('body', (0, '#4a2436'), (0.5, '#35182a'), (1, '#1c0c18')) +
            gradient('boiler', (0, '#57455a'), (1, '#1d1422')) +
            gradient('brass', (0, '#ffe6a0'), (0.5, '#d99a3c'), (1, '#8a5520')) +
            gradient('red', (0, '#d1503c'), (1, '#7d2426')) +
            gradient('rail', (0, '#ffe0a0'), (1, '#a8714a')) +
            gradient('foot', (0, '#0d0710', 0), (1, '#0d0710', 0.85)))
    b = f'<rect width="{W}" height="{H}" fill="url(#sky)"/>'
    for _ in range(0 if icon else 60):
        b += f'<circle cx="{rng.uniform(0, W):.1f}" cy="{rng.uniform(0, 150):.1f}" r="{rng.choice([0.8, 1.1, 1.5])}" fill="#ffe9d0" opacity="{rng.uniform(.2, .7):.2f}"/>'
    for x, y, w, h in () if icon else ((40, 130, 260, 24), (640, 96, 300, 26), (-60, 250, 250, 26), (760, 235, 280, 30)):
        b += cloud(rng, x, y, w, h, '#f08a56', .32)
    b += f'<circle cx="{CX}" cy="262" r="260" fill="#ffb050" opacity=".55" filter="url(#b40)"/><circle cx="{CX}" cy="250" r="192" fill="url(#sun)"/>'
    # hills, a far tower, woods
    b += f'<path d="M0 {HORIZON} L0 350 Q110 290 230 356 T430 384 L560 388 Q690 300 800 344 T1000 318 L1000 {HORIZON}z" fill="#8c3b4c" opacity=".85"/>'
    b += '' if icon else ('<g fill="#6d2c44"><path d="M727 404 L733 214 L747 214 L753 404z"/><path d="M729 216 L740 180 L751 216z"/>'
          '<rect x="724" y="250" width="32" height="7" rx="2"/><rect x="722" y="300" width="36" height="7" rx="2"/><rect x="720" y="350" width="40" height="7" rx="2"/></g>')
    b += f'<path d="M0 {HORIZON} L0 392 Q140 350 290 398 T560 412 Q720 366 860 396 T1000 378 L1000 {HORIZON}z" fill="#51233a"/>'
    x = -10
    while x < W + 10:
        h = rng.uniform(20, 46) * (0.35 if abs(x - CX) < 130 else 1)
        b += f'<path d="M{x - h * .34:.0f} {HORIZON + 2} L{x:.0f} {HORIZON - h:.0f} L{x + h * .34:.0f} {HORIZON + 2}z" fill="#351629"/>'
        x += rng.uniform(9, 20)
    b += f'<rect y="{HORIZON}" width="{W}" height="{H - HORIZON}" fill="url(#land)"/>'
    for _ in range(170):  # grass, longer nearer
        x, d = rng.uniform(0, W), rng.random() ** .7
        y, l = HORIZON + 6 + d * (H - HORIZON), 4 + 15 * d
        if abs(x - CX) > 120 + 240 * d:
            b += f'<path d="M{x:.0f} {y:.0f} l{-l * .35:.1f} {-l:.1f} M{x:.0f} {y:.0f} l{l * .1:.1f} {-l * 1.2:.1f} M{x:.0f} {y:.0f} l{l * .5:.1f} {-l * .9:.1f}" stroke="#a85a48" stroke-width="{1 + d:.1f}" opacity="{.55 - .3 * d:.2f}"/>'
    # the track: ballast, sleepers closer together towards the engine, rails
    gauge = lambda y: 66 + 150 * (y - HORIZON) / (H - HORIZON)  # noqa: E731  half the gauge
    b += f'<path d="M{CX - 108} {HORIZON} L{CX + 108} {HORIZON} L{CX + 320} {H} L{CX - 320} {H}z" fill="#5d3c3e"/>'
    for _ in range(420):
        d = rng.random()
        y = HORIZON + d * (H - HORIZON)
        x = CX + rng.uniform(-1, 1) * (106 + 208 * d)
        b += f'<ellipse cx="{x:.0f}" cy="{y:.0f}" rx="{1.5 + 4 * d:.1f}" ry="{1 + 2.2 * d:.1f}" fill="{rng.choice(["#7d5450", "#452a30", "#8f655a"])}" opacity=".7"/>'
    z = 1.0
    while True:
        y = HORIZON + 22 / z - 18
        if y > H:
            break
        if y > HORIZON:
            t, g = 3 + 15 * (y - HORIZON) / (H - HORIZON), gauge(y) * 1.32
            b += f'<path d="M{CX - g:.0f} {y:.1f} h{2 * g:.0f} l{t * .5:.1f} {t:.1f} h{-2 * g - t:.0f}z" fill="#2c1519"/><rect x="{CX - g:.0f}" y="{y:.1f}" width="{2 * g:.0f}" height="{t * .22:.1f}" fill="#b8694a" opacity=".75"/>'
        z *= 0.86
    for s in (-1, 1):
        a, c = CX + s * gauge(HORIZON), CX + s * gauge(H)
        b += f'<path d="M{a - 4} {HORIZON} L{a + 4} {HORIZON} L{c + 12} {H} L{c - 12} {H}z" fill="url(#rail)"/><path d="M{a + 4 * s} {HORIZON} L{c + 12 * s} {H} L{c + 18 * s} {H} L{a + 6 * s} {HORIZON}z" fill="#3a1c20"/>'
    # smoke, then the engine from the front
    puffs = ((503, 70, 22), (520, 44, 30), (556, 22, 38), (606, 4, 46), (668, -8, 50), (734, -14, 46))
    for dx, dy, k, colour, o in ((0, 0, 1, '#f2b79a', .95), (-3, -6, .84, '#ffe6cb', .95)):
        b += f'<g opacity="{o}" fill="{colour}">' + ''.join(
            f'<circle cx="{x + dx}" cy="{y + dy}" r="{r * k:.0f}"/>' for x, y, r in puffs) + '</g>'
    b += f'<ellipse cx="{CX}" cy="{HORIZON + 10}" rx="175" ry="15" fill="#0d0710" opacity=".8" filter="url(#b4)"/>'
    b += '<path d="M372 190 Q500 150 628 190 L628 206 L372 206z" fill="#24101f" stroke="#ffb866" stroke-width="3"/>'
    b += '<rect x="384" y="204" width="232" height="170" fill="url(#body)" stroke="#ffb866" stroke-width="2.5"/>'
    for x in (394, 576):
        b += f'<rect x="{x}" y="216" width="30" height="42" rx="7" fill="#ffcf7a" stroke="#1c0c18" stroke-width="3"/>'
    for x in (376, 570):
        b += f'<rect x="{x}" y="288" width="54" height="92" rx="9" fill="url(#red)" stroke="#ffb866" stroke-width="2.5"/><rect x="{x + 8}" y="297" width="38" height="74" rx="5" fill="none" stroke="#ffd98a" stroke-width="2" opacity=".7"/>'
    b += '<path d="M478 168 L472 104 L528 104 L522 168z" fill="url(#boiler)" stroke="#ffb866" stroke-width="2"/><path d="M460 106 Q462 84 474 82 L526 82 Q538 84 540 106z" fill="url(#brass)"/>'
    b += f'<circle cx="{CX}" cy="268" r="100" fill="url(#boiler)"/><circle cx="{CX}" cy="268" r="97" fill="none" stroke="url(#brass)" stroke-width="9"/>'
    b += f'<circle cx="{CX}" cy="268" r="72" fill="#2b1f30" stroke="#6d596e" stroke-width="3"/>'
    for i in range(0 if small else 16):
        a = math.tau * i / 16
        b += f'<circle cx="{CX + 83 * math.cos(a):.1f}" cy="{268 + 83 * math.sin(a):.1f}" r="3" fill="#ffd98a"/>'
    for i in range(6 if small else 10):  # the spoked emblem on its door
        a = math.tau * i / (6 if small else 10)
        b += f'<path d="M{CX} 268 L{CX + 46 * math.cos(a):.1f} {268 + 46 * math.sin(a):.1f}" stroke="#f0b45a" stroke-width="{9 if small else 4}"/>'
    b += f'<circle cx="{CX}" cy="268" r="48" fill="none" stroke="url(#brass)" stroke-width="7"/><circle cx="{CX}" cy="268" r="13" fill="url(#brass)"/>'
    b += f'<circle cx="{CX}" cy="176" r="62" fill="#ffe9a8" opacity=".75" filter="url(#b14)"/><circle cx="{CX}" cy="176" r="25" fill="url(#brass)"/><circle cx="{CX}" cy="176" r="18" fill="#fffbe6"/>'
    b += '<rect x="352" y="366" width="296" height="32" rx="6" fill="url(#red)" stroke="#ffb866" stroke-width="2.5"/>'
    for x in (392, 608):
        b += f'<circle cx="{x}" cy="382" r="20" fill="url(#boiler)" stroke="url(#brass)" stroke-width="5"/><circle cx="{x}" cy="382" r="7" fill="#ffd98a"/>'
    b += f'<path d="M404 398 L596 398 L628 {HORIZON + 14} L372 {HORIZON + 14}z" fill="#2a1522"/>'
    for i in range(9):
        t = i / 8
        b += f'<path d="M{412 + 176 * t:.0f} 400 L{380 + 240 * t:.0f} {HORIZON + 13}" stroke="url(#brass)" stroke-width="6"/>' if i != 4 else f'<rect x="{CX - 3}" y="400" width="6" height="{HORIZON - 387}" fill="url(#brass)"/>'
    b += f'<rect x="366" y="{HORIZON + 9}" width="268" height="8" rx="4" fill="url(#brass)"/>'
    for x, y, r in ((340, 424, 20), (314, 432, 15), (664, 422, 22), (692, 432, 15)):
        b += f'<circle cx="{x}" cy="{y}" r="{r}" fill="#ffe3c4" opacity=".5" filter="url(#b4)"/>'
    if not icon:
        b += f'<rect y="{HORIZON + 10}" width="{W}" height="{H - HORIZON - 10}" fill="url(#foot)"/>'
    return svg(defs, b)


def title(text, face, shade):
    """A game's name on nothing, its baseline at 530 (cut out by main)."""
    return svg('', f'<g {TITLE}><text x="{CX}" y="532" fill="{shade}" stroke="{shade}" stroke-width="11" opacity=".7" filter="url(#b4)">{text}</text>'
                   f'<text x="{CX}" y="530" fill="{face}">{text}</text></g>')


def shoot(browser, folder, name, text, twice=False):
    page, png = folder / f'{name}.html', folder / f'{name}.png'
    (folder / f'{name}.svg').write_text(text, encoding='utf-8')
    page.write_text(f'<!doctype html><meta charset="utf-8"><body style="margin:0">{text}', encoding='utf-8')
    png.unlink(missing_ok=True)
    subprocess.run([browser, '--headless', '--disable-gpu', '--hide-scrollbars', '--force-device-scale-factor=2', '--default-background-color=00000000',
                    f'--user-data-dir={folder / "profile"}', f'--window-size={W},{H}', f'--screenshot={png}', page.as_uri()],
                   check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=120)
    picture = Image.open(png).convert('RGBA')
    return picture if twice else picture.resize((W, H), Image.LANCZOS)


def qoi(picture):
    """An RGBA picture as a QOI file."""
    w, h = picture.size
    out = bytearray(b'qoif' + w.to_bytes(4, 'big') + h.to_bytes(4, 'big') + b'\x04\x00')
    raw, seen, last, run = picture.tobytes(), [None] * 64, (0, 0, 0, 255), 0
    for i in range(0, len(raw), 4):
        c = tuple(raw[i:i + 4])
        if c == last:
            run += 1
            if run == 62:
                out.append(0xC0 | 61)
                run = 0
            continue
        if run:
            out.append(0xC0 | run - 1)
            run = 0
        slot = (c[0] * 3 + c[1] * 5 + c[2] * 7 + c[3] * 11) % 64
        r, g, b = ((n - o + 128) % 256 - 128 for n, o in zip(c[:3], last))
        if seen[slot] == c:
            out.append(slot)
        elif c[3] != last[3]:
            out += bytes((0xFF, *c))
        elif -2 <= r <= 1 and -2 <= g <= 1 and -2 <= b <= 1:
            out.append(0x40 | r + 2 << 4 | g + 2 << 2 | b + 2)
        elif -32 <= g <= 31 and -8 <= r - g <= 7 and -8 <= b - g <= 7:
            out += bytes((0x80 | g + 32, r - g + 8 << 4 | b - g + 8))
        else:
            out += bytes((0xFE, *c[:3]))
        seen[slot] = last = c
    if run:
        out.append(0xC0 | run - 1)
    return bytes(out + b'\0\0\0\0\0\0\0\x01')


def icon(left, right):
    """The two scenes split by the same slanted line, 256x256."""
    size, k = 256, 4
    n, slant = size * k, 0.16
    a, c = (s.crop((CX - 200, 46, CX + 200, 446)).convert('RGB').resize((n, n), Image.LANCZOS) for s in (left, right))
    out, pa, pc = Image.new('RGB', (n, n)), a.load(), c.load()
    po = out.load()
    for y in range(n):
        edge = n / 2 + (n / 2 - y) * slant
        for x in range(n):
            d = x - edge
            po[x, y] = (255, 226, 160) if abs(d) < 3.2 * k else pa[min(n - 1, int(x + n * .25)), y] if d < 0 else pc[max(0, int(x - n * .25)), y]
    return out.resize((size, size), Image.LANCZOS)


def square(picture, side, x=CX, y=262):
    """A square of a picture shot at twice its size."""
    return picture.crop((2 * x - side, 2 * y - side, 2 * x + side, 2 * y + side))


def rounded(picture, size):
    n = size * 4
    mask = Image.new('L', (n, n))
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, n - 1, n - 1), n * 0.2, 255)
    out = picture.resize((size, size), Image.LANCZOS).convert('RGB')
    out.putalpha(mask.resize((size, size), Image.LANCZOS))
    return out


def game_icons(browser, folder):
    """Each game's icon: its Switch NRO's, its PC program's and its phone app's."""
    for game, scene, side in (('ph', hourglass_scene, 300), ('st', train_scene, 250)):
        big = square(shoot(browser, folder, f'icon_{game}', scene(True), True), 430)
        little = square(shoot(browser, folder, f'icon_small_{game}', scene(True, True), True), side * 1.3 if game == 'ph' else side)
        res = REPO / 'games' / game / 'frontend/res'
        big.resize((256, 256), Image.LANCZOS).convert('RGB').save(res / 'icon.jpg', quality=95, subsampling=0)
        sizes = [rounded(little if n <= 48 else big, n) for n in (16, 24, 32, 48, 64, 128, 256)]
        sizes[-1].save(res / 'app.ico', format='ICO', sizes=[i.size for i in sizes], append_images=sizes[:-1])
        for density, n in (('mdpi', 48), ('hdpi', 72), ('xhdpi', 96), ('xxhdpi', 144), ('xxxhdpi', 192)):
            rounded(big, n).save(REPO / f'games/{game}/android/app/src/main/res/mipmap-{density}/ic_launcher.png', optimize=True)


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
        folder = pathlib.Path(sys.argv[2] if len(sys.argv) > 2 else tmp).resolve()
        folder.mkdir(parents=True, exist_ok=True)
        ph, st = shoot(sys.argv[1], folder, 'scene_ph', hourglass_scene()), shoot(sys.argv[1], folder, 'scene_st', train_scene())
        (HERE / 'res').mkdir(exist_ok=True)
        names = (shoot(sys.argv[1], folder, 'title_ph', title('Phantom Hourglass', '#f3fbf8', '#020914')),
                 shoot(sys.argv[1], folder, 'title_st', title('Spirit Tracks', '#fff6e6', '#0d0710')))
        for game, scene, name in (('ph', ph, names[0]), ('st', st, names[1])):
            (HERE / f'res/scene_{game}.qoi').write_bytes(qoi(scene))
            box = name.getbbox()
            (HERE / f'res/title_{game}.qoi').write_bytes(qoi(name.crop((box[0], 470, box[2], 560))))
        icon(ph, st).save(HERE / 'icon.jpg', quality=95, subsampling=0)
        game_icons(sys.argv[1], folder)


if __name__ == '__main__':
    main()
