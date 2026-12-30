#!/usr/bin/env python3
"""Draws the three banners of the menu, a header and a footer each.

    python3 menu/assets/source/make_banners.py [folder]

Needs Pillow, numpy and scipy. The result is the same each time, up to the versions of those. Without a folder the
pictures go to menu/assets/source/out. Copy them over those in menu/assets, which has the same folders.

The pictures of Wetlands and Map lines hold shares and not colors: red is the share of the left color of the theme, green
the one of the right color, and blue the one of the light color (for the map lines: of the text color). The menu mixes
them. City has colors of its own. Its scene is city.png, which is the picture of OpenLeonidaMenu without its lettering.

x and y are pixels of the banner: 0 to 806, and 0 to 218 for the header. 218 to 294 is the footer. Everything is drawn 4
times larger first. The numbers that start each noise are fixed.
"""

import math
import sys
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage
from scipy.spatial import cKDTree
HERE = Path(__file__).resolve().parent
W, H, F = 806, 218, 76
T = H + F
S = 4
SIZE = (W * S, T * S)
Y, X = np.mgrid[0:T * S, 0:W * S].astype(np.float32) / S
NAME, POWERED, MADE = "LeonidaPro", "Powered by open source", "Made by xEsurient"

def rgb(c):
    if not isinstance(c, str): return np.array(c, np.float32)
    return np.array([int(c[i:i + 2], 16) for i in (0, 2, 4)], np.float32)
def ramp(places, colors, at):
    c = np.stack([rgb(k) for k in colors])
    return np.stack([np.interp(at, places, c[:, i]) for i in range(3)], -1).astype(np.float32)
def put(im, color, mask):
    m = np.clip(mask, 0, 1)[..., None]
    if isinstance(color, str) or np.ndim(color) == 1: color = rgb(color)
    return im * (1 - m) + color * m
def lift(im, color, mask):
    """Light on top: adds up, and never gets darker."""
    m = np.clip(mask, 0, 1)[..., None]
    return 255 - (255 - im) * (1 - rgb(color) / 255 * m)
def draw(f, size=SIZE):
    p = Image.new("L", size); f(ImageDraw.Draw(p)); return np.asarray(p, np.float32) / 255
def poly(*points): return draw(lambda d: d.polygon([(x * S, y * S) for x, y in points], fill=255))
def rect(x0, y0, x1, y1): return draw(lambda d: d.rectangle((x0 * S, y0 * S, x1 * S - 1, y1 * S - 1), fill=255))
def lines(points, wide, closed=False):
    pts = [(x * S, y * S) for x, y in points]
    return draw(lambda d: d.line(pts + (pts[:1] if closed else []), fill=255, width=max(1, round(wide * S)), joint="curve"))
def blur(m, x, y=None): return ndimage.gaussian_filter(m, (S * (x if y is None else y), S * x))
def disc(x, y, r, soft=0.25): return np.clip((r - np.hypot(X - x, Y - y)) / soft + .5, 0, 1)
def glow(x, y, rx, ry=None): return np.exp(-(((X - x) / rx) ** 2 + ((Y - y) / (ry or rx)) ** 2))
def cuts(y0, y1, n, first=1.5, last=6):
    """1 everywhere, but 0 in stripes that get thicker downwards."""
    m = np.ones_like(X)
    for i in range(n):
        t = i / max(n - 1, 1); y = y0 + (y1 - y0) * t; th = first + (last - first) * t
        m *= 1 - np.clip((th / 2 - np.abs(Y - y)) * S + .5, 0, 1)
    return m
def noise(seed, x, y=None, shape=None):
    n = blur(np.random.default_rng(seed).standard_normal(shape or X.shape).astype(np.float32), x, y); return n / n.std()
def fbm(seed, x, y, octaves=4):
    s = 0
    for i in range(octaves): s = s + noise(seed + i, x / 2 ** i, y / 2 ** i) * .55 ** i
    return s / s.std()
def smooth(a, b, v):
    t = np.clip((v - a) / (b - a), 0, 1); return t * t * (3 - 2 * t)
def stars(seed, n, bottom, right=W):
    r = np.random.default_rng(seed); m = np.zeros_like(X)
    for _ in range(n):
        x, y = r.uniform(0, right), r.uniform(0, bottom); a = r.uniform(.25, 1) * (1 - .7 * y / bottom); q = int(S * r.choice([.75, 1, 1.4]))
        m[int(y * S):int(y * S) + q, int(x * S):int(x * S) + q] = a
    return blur(m, .22) * 1.6

# --- Things ---
def palm(d, foot, crown, size, seed, fronds=11, lean=.25, thick=1):
    """A coconut palm in one color: a bent trunk with rings, and arched fronds with hanging leaflets."""
    r = np.random.default_rng(seed); q = lambda p: (p[0] * S, p[1] * S)
    dx, dy = crown[0] - foot[0], crown[1] - foot[1]; c = (foot[0] + dx * lean, foot[1] + dy * .55)
    left, right = [], []; hgt = abs(dy)
    for i in range(61):
        t = i / 60; x = (1 - t) ** 2 * foot[0] + 2 * t * (1 - t) * c[0] + t * t * crown[0]; y = (1 - t) ** 2 * foot[1] + 2 * t * (1 - t) * c[1] + t * t * crown[1]
        h = thick * size * (.030 + .035 * (1 - t) ** 3 + .010 * (1 - t)) * (1 + .12 * (i % 3 == 0)); left.append(q((x - h, y))); right.append(q((x + h, y)))
    d.polygon(left + right[::-1], fill=255)
    for i in range(6):
        x, y, k = crown[0] + size * r.uniform(-.09, .09), crown[1] + size * r.uniform(.02, .10), size * .037; d.ellipse((*q((x - k, y - k)), *q((x + k, y + k))), fill=255)
    for i in range(fronds):
        a = math.radians(-216 + 252 * (i + r.uniform(-.3, .3)) / (fronds - 1)); up = max(0, -math.sin(a))
        L = size * r.uniform(.84, 1.14) * (1 - .10 * up); ca = math.cos(a)
        p0 = crown; p1 = (crown[0] + ca * L * .55, crown[1] + math.sin(a) * L * .66 - .10 * L); p2 = (crown[0] + ca * L * (1.0 + .04 * up), crown[1] + math.sin(a) * L * .62 + L * (.10 + .34 * abs(ca)) * r.uniform(.75, 1.2))
        sp = [tuple((1 - t) ** 2 * p0[k] + 2 * t * (1 - t) * p1[k] + t * t * p2[k] for k in (0, 1)) for t in np.linspace(0, 1, 34)]
        for j in range(3, 34, 1):
            t = j / 33; (x0, y0), (x1, y1) = sp[j - 1], sp[j]; al = math.atan2(y1 - y0, x1 - x0); lf = size * .20 * math.sin(math.pi * min(1, .16 + .78 * t)) ** .7
            for s in (-1, 1):
                l = lf * r.uniform(.8, 1.12); tu = al + s * math.radians(42 - 16 * t); ex, ey = x1 + math.cos(tu) * l, y1 + math.sin(tu) * l * .9 + l * .20
                mx, my = x1 + math.cos(tu) * l * .5, y1 + math.sin(tu) * l * .42 + l * .06; w = size * .009
                d.polygon([q((x0, y0 - w)), q((mx, my - w)), q((ex, ey)), q((mx, my + w)), q((x1, y1 + w))], fill=255)
        d.line([q(p) for p in sp], fill=255, width=max(1, round(size * .022 * S)), joint="curve")
def palms(*all_): return draw(lambda d: [palm(d, *p[:4], **(p[4] if len(p) > 4 else {})) for p in all_])

def towers(spans, seed, tallest, horizon, wide=(12, 26), low=.45, gap=(-2, 3)):
    """Houses: x, width, height and kind. A span is start, end and share of the largest height."""
    r = np.random.default_rng(seed); out = []
    for a, b, share in spans:
        x = a
        while x < b:
            w = r.uniform(*wide); t = min(max((x + w / 2 - a) / (b - a), 0), 1)
            h = tallest * share * (low + (1 - low) * math.sin(math.pi * t) ** .8) * r.uniform(.55, 1); out.append((x, w, h, int(r.integers(0, 7)))); x += w + r.uniform(*gap)
    return out
def city(ts, horizon, seed=1, lit=.35, cell=(2.9, 3.6), pane=(1.4, 1.7), side=.36):
    """Three masks: the houses, their shaded sides, and their windows."""
    r = np.random.default_rng(seed); body = Image.new("L", SIZE); shade = Image.new("L", SIZE); win = Image.new("L", SIZE)
    b, s_, w_ = (ImageDraw.Draw(p) for p in (body, shade, win))
    R = lambda d, x0, y0, x1, y1, f=255: d.rectangle((x0 * S, y0 * S, max(x1 * S - 1, x0 * S), max(y1 * S - 1, y0 * S)), fill=f)
    for x, w, h, k in ts:
        top = horizon - h; R(b, x, top, x + w, horizon + .5); R(w_, x, top, x + w, horizon, 0); R(s_, x, top, x + w, horizon + .5, 0); R(s_, x + w * (1 - side), top, x + w, horizon + .5)
        if k == 0: R(b, x + w * .18, top - 4, x + w * .82, top); R(b, x + w * .36, top - 9, x + w * .64, top); R(b, x + w * .48, top - 18, x + w * .52 + .3, top)
        elif k == 1: R(b, x + w * .5 - .4, top - 14, x + w * .5 + .4, top); R(b, x + w * .28, top - 3, x + w * .72, top)
        elif k == 2: b.polygon([(p * S, v * S) for p, v in ((x, top + .5), (x + w - .3, top + .5), (x + w - .3, top - w * .4))], fill=255)
        elif k == 3: b.pieslice((x * S, (top - w * .3) * S, (x + w) * S - 1, (top + w * .3) * S), 180, 360, fill=255)
        elif k == 4: R(b, x + w * .12, top - 3, x + w * .5, top)
        cols = int((w - 2) / cell[0]); x0 = x + (w - cols * cell[0]) / 2 + (cell[0] - pane[0]) / 2; dense = lit * r.uniform(.6, 1.5)
        for row in range(int((h - 3) / cell[1])):
            whole = r.random() < .06
            for c in range(cols):
                if whole or r.random() < dense: R(w_, x0 + c * cell[0], top + 2.6 + row * cell[1], x0 + c * cell[0] + pane[0], top + 2.6 + row * cell[1] + pane[1], int(r.integers(80, 256)))
    return tuple(np.asarray(p, np.float32) / 255 for p in (body, shade, win))

def water(im, horizon, seed, dark, amount=(.3, .8), over=120, rough=1.0, long=1.28, bottom=T):
    """Below the horizon, what is above it upside down, in waves that get longer to the front."""
    dep = np.clip(Y - horizon, 0, None); n = noise(seed, 15, .7); sh = n * (1.2 + dep * .2) * rough
    fr = np.clip(horizon - dep * long + sh * 1.3, 0, horizon - .5) * S; fc = np.clip(X + sh * 2.2, 0, W - .3) * S
    sea = np.stack([ndimage.map_coordinates(im[..., i], (fr, fc), order=1) for i in range(3)], -1)
    sea = put(sea, dark, np.clip(amount[0] + dep / over, 0, amount[1])); m = (Y >= horizon)
    return np.where(m[..., None], sea, im), n, dep, m
def glitter(im, n, dep, x, color, a=1.0, narrow=46, spread=.65, far=140, level=.75):
    return put(im, color, np.clip((n - level) * .8, 0, 1) * np.exp(-(((X - x) / (narrow + dep * spread)) ** 2)) * np.clip(.95 - dep / far, 0, 1) * a * (dep > 0))
def clouds(seed, y, high, x=60, thick=4, low=.2, hard=.9):
    n = fbm(seed, x, thick, 4); return smooth(low, low + hard, n * np.exp(-((Y - y) / high) ** 2) ), n
def birds(ps): return draw(lambda d: [d.line([((x + a * s) * S, (y + b * s) * S) for a, b in ((-3, -.6), (-1.7, -1.5), (-.6, -.7), (0, .2), (.6, -.7), (1.7, -1.5), (3, -.6))], fill=255, width=max(2, round(.32 * s * S)), joint="curve") for x, y, s in ps])
def grain(im, seed, a, size=.45): return im + (noise(seed, size) * a)[..., None]

# --- Lettering ---
def font(name, size, weight=700):
    face = ImageFont.truetype(str(HERE / "fonts" / (name + ".ttf")), size)
    try: axes = face.get_variation_axes()
    except OSError: return face
    face.set_variation_by_axes([min(max(weight, a["minimum"]), a["maximum"]) for a in axes]); return face
def word(text, face, wide, x, y, by, room=0):
    """A mask of the text, `wide` pixels wide and with its middle at x. The middle of the letters `by` is at y. Also gives
    its left, top, right and bottom, the upper and lower of these for the letters `by`. room: more room between letters,
    in thousandths of the size."""
    def make(px):
        f = font(face, px); at, base = 300., px * 1.7; l = Image.new("L", (int(px * len(text) * 1.1) + 800, int(px * 2.6))); d = ImageDraw.Draw(l)
        for i, c in enumerate(text):
            d.text((at, base), c, font=f, fill=255, anchor="ls"); at += f.getlength(text[i:i + 2]) - f.getlength(text[i + 1:i + 2]) + room / 1000 * px
        return l, base, f.getbbox(by, anchor="ls")
    b = make(400)[0].getbbox(); l, base, c = make(round(400 * wide * S / (b[2] - b[0]))); b = l.getbbox(); l = l.crop(b)
    x0 = round(x * S - l.width / 2); half = (c[3] - c[1]) / 2 / S; o = Image.new("L", SIZE); o.paste(l, (x0, round(y * S - (base + (c[1] + c[3]) / 2 - b[1]))))
    return np.asarray(o, np.float32) / 255, (x0 / S, y - half, (x0 + l.width) / S, y + half)
def ball(r):
    k = np.hypot(*np.mgrid[-int(r * S):int(r * S) + 1, -int(r * S):int(r * S) + 1]) <= r * S; return k
def grow(m, r): return ndimage.grey_dilation(m, footprint=ball(r))
def deeper(m, n):
    out = m.copy()
    for i in range(1, int(n * S) + 1): out = np.maximum(out, np.roll(m, (i, round(i * .55)), (0, 1)))
    return out
def name(im, k, face, wide, x, y, edge=2, deep=2.4, soft=9, halo=.85):
    """The name in light letters, with a dark edge that is deeper to the lower right, and a soft shadow behind."""
    m, b = word(NAME, face, wide, x, y, "LP"); e = grow(m, edge)
    im = put(im, k["dark"], np.clip(blur(e, soft) * halo * 1.1, 0, 1)); im = put(im, k["dark"], blur(deeper(e, deep), .12) * .97)
    return put(im, ramp(np.linspace(b[1], b[3], 3), [k["top"], k["mid"], k["low"]], Y), m)
def small_line(im, k, text, x, y, wide, whole, room, halo=1.0, thin=1.5, r=4.0):
    """A small line in slanted letters, with a diamond and a thin line at each side. All of it is `whole` wide."""
    m, b = word(text, "Kanit-MediumItalic", wide, x, y, "x", 8)
    def ends(d):
        for s, e in ((-1, b[0]), (1, b[2])):
            c = e + s * (room + r); d.polygon([((c + a * r) * S, (y + v * r) * S) for a, v in ((-1, 0), (0, -1), (1, 0), (0, 1))], outline=255, width=round(thin * S))
            a0, a1 = sorted((c + s * (r + 1.2), x + s * whole / 2)); d.rectangle((a0 * S, (y - thin / 2) * S, a1 * S - 1, (y + thin / 2) * S), fill=255)
    o = draw(ends); both = np.maximum(m, o); im = put(im, k["dark"], np.clip(blur(grow(m, 4), 9, 6) * k["dim"], 0, .8)); m = grow(m, k["fat"]) if k["fat"] else m
    im = put(im, k["dark"], np.clip(blur(grow(both, 1.8), 3.2) * 1.15 * halo, 0, .95)); im = put(im, k["dark"], blur(grow(m, .9), .5) * .8 * halo)
    return put(put(im, k["line"], o), k["small"], m)
def small(im):
    im = Image.fromarray(np.clip(im, 0, 255).round().astype(np.uint8)); return tuple(im.crop((0, a * S, W * S, b * S)).resize((W, b - a), Image.Resampling.LANCZOS) for a, b in ((0, H), (H, T)))


# --- The colors of a theme ---
def A(l, r, t=0): return np.array([l, r, t], np.float32) * 255
SKY = dict(s0=A(0, .52), s1=A(.10, .95), s2=A(.52, .62), s3=A(.95, .10, .06), s4=A(.72, 0, .62), n0=A(.24, 0, 1), n1=A(.14, 0, 1), n2=A(.06, 0, .97), ln=A(1, 0, .34), sh=A(.02, .30), dark=A(0, .28))
L0, L1, L2, LN, SH, DARK = (SKY[k] for k in ("n0", "n1", "n2", "ln", "sh", "dark"))
WHITE, BLACK = A(0, 0, 1), A(0, 0, 0)


# --- Wetlands ---
def dusk(hz, sx, wide=230, dim=None):
    im = ramp([0, hz * .32, hz * .64, hz], [A(.02, .58), A(.16, .92), A(.52, .58), A(.82, .05, .46)], Y); im = lift(im, A(.95, 0, .22), .75 * glow(sx, hz - 18, wide, 95))
    return im if dim is None else im * (1 - .40 * smooth(dim, 0, X))[..., None]


def streaks(im, sx, *rows):
    for sd, y, h in rows: m, n = clouds(sd, y, h, 110, 4, .2, 1.1); im = put(im, A(.22, .66), m * .5); im = put(im, A(.8, 0, .55), np.clip(m - np.roll(m, -int(1.5 * S), 0), 0, 1) * 1.6 * glow(sx, 110, 300, 90))
    return im


def wetlands():
    """Wetlands with sun, airboat and heron, between tall palms and layers of mist."""
    hz, sx = 138, 190; im = dusk(hz, sx, 330); im = put(im, L0, disc(sx, 104, 34, .8)); im = lift(im, A(.9, 0, .4), glow(sx, 104, 64) * .5); im = streaks(im, 260, (88, 40, 20))
    mist = A(.72, .10, .42)
    b, s, w = city(towers([(330, 640, 1)], 5, 44, hz, (10, 18), gap=(-3, 0)), hz, 2); im = put(im, A(.70, .32, .16), b * .7)
    row = palms(((292, hz + 2), (296, 104), 15, 21), ((352, hz + 2), (346, 112), 13, 22), ((584, hz + 2), (590, 100), 17, 23), ((640, hz + 2), (634, 108), 14, 24), ((120, hz + 2), (114, 108), 14, 25)); im = put(im, A(.52, .48, .06), row * .85); im = put(im, mist, smooth(96, hz, Y) * .42)
    tl = 131 + 2.4 * noise(61, 7, 400)[:1] + 1.6 * noise(62, 2, 400)[:1]; im = put(im, A(.30, .58), np.clip((Y - tl) * S, 0, 1) * (Y < hz + 1) * (1 - .4 * glow(sx, 128, 80, 40)))
    im, n, d, m = water(im, hz, 58, A(.10, .58), (.10, .6), 130, .55, 1.0); im = glitter(im, n, d, sx, A(.4, 0, .9), .9, 26, .4, 120); im = put(im, mist, np.exp(-((Y - hz - 5) / 7) ** 2) * (.55 + .1 * noise(51, 60, 3)))
    x, y = 470, 168; q = lambda *ps: poly(*[(x + a, y + b_) for a, b_ in ps]); D = lambda f: draw(f)
    cage = np.maximum(np.clip(1.0 - np.abs(np.hypot(X - x - 30, Y - y + 21) - 17), 0, 1), D(lambda d: [d.line(((x + 30 + 17 * math.cos(a)) * S, (y - 21 + 17 * math.sin(a)) * S, (x + 30 - 17 * math.cos(a)) * S, (y - 21 - 17 * math.sin(a)) * S), fill=255, width=3) for a in np.linspace(0, math.pi, 7)[:-1]]))
    boat = np.maximum.reduce([q((-52, -6), (-38, 0), (48, 0), (48, -6)), cage, q((40, -34), (52, -34), (50, -8), (44, -8)), q((-6, -17), (8, -17), (10, -6), (-8, -6)), D(lambda d: d.ellipse(((x - 3) * S, (y - 36) * S, (x + 4) * S, (y - 29) * S), fill=255)), q((-4, -29), (6, -29), (8, -15), (-5, -15)), lines([(x - 3, y - 20), (x - 14, y - 14), (x - 14, y - 6)], 3)])
    im = put(im, DARK, boat); im = put(im, DARK, .35 * blur(np.roll(boat[::-1], int((2 * y - T) * S), 0), .8, 1.5) * (Y > y)); im = put(im, L1, rect(x + 50, y + 1, x + 104, y + 1.9) * .5)
    r = np.random.default_rng(4)
    def reeds(d, a, b_, y0, lo, hi, n_):
        for _ in range(n_):
            px = r.uniform(a, b_); h = r.uniform(lo, hi); be = r.uniform(-.35, .35) * h; w = r.uniform(.9, 1.8); pts = [(px + be * t ** 2, y0 - h * t, w * (1 - t)) for t in np.linspace(0, 1, 9)]; d.polygon([((u - k) * S, v * S) for u, v, k in pts] + [((u + k) * S, v * S) for u, v, k in pts[::-1]], fill=255)
    im = put(im, A(.10, .46), D(lambda d: (reeds(d, -5, 300, 216, 12, 32, 150), reeds(d, 540, 810, 216, 12, 32, 140)))); im = put(im, mist, np.exp(-((Y - 200) / 9) ** 2) * .22)
    hx, hy = 652, 112; h = lambda *ps: poly(*[(hx + a, hy + b_) for a, b_ in ps]); im = put(im, DARK, np.maximum.reduce([D(lambda d: d.ellipse(((hx - 12) * S, (hy + 24) * S, (hx + 15) * S, (hy + 40) * S), fill=255)), h((8, 30), (26, 42), (10, 40)), lines([(hx - 9, hy + 30), (hx - 14, hy + 22), (hx - 7, hy + 12), (hx - 9, hy + 3)], 3), D(lambda d: d.ellipse(((hx - 14) * S, (hy - 1) * S, (hx - 5) * S, (hy + 5) * S), fill=255)), h((-12, 0), (-30, 4), (-12, 4)), lines([(hx, hy + 38), (hx - 1, hy + 90)], 1.4), lines([(hx + 4, hy + 38), (hx + 7, hy + 62), (hx + 4, hy + 90)], 1.4)]))
    im = put(im, DARK, np.maximum.reduce([D(lambda d: (reeds(d, -5, 130, 228, 24, 70, 90), reeds(d, 690, 812, 228, 24, 74, 90), reeds(d, 130, 690, 228, 10, 26, 200))), rect(0, 220, W, T), palms(((44, 262), (62, 52), 68, 41), ((764, 262), (748, 36), 74, 43), ((806, 262), (810, 104), 52, 44), ((4, 262), (-4, 100), 54, 45))]))
    return np.where((Y >= H)[..., None], put(im, SH, np.full(X.shape, .3)), im)


# --- Map lines ---
def base(l0, r0, l1, r1, ang=.2, p=1.0):
    t = np.clip(X / W * (1 - ang) + Y / H * ang, 0, 1)[..., None] ** p; im = A(l0, r0) * (1 - t) + A(l1, r1) * t; return np.broadcast_to(im, (*X.shape, 3)).astype(np.float32).copy()


def map_lines():
    """The lines of a map with a mark on it."""
    im = base(.50, .35, .05, .85, .3); f = noise(31, 46, 30) + .5 * noise(32, 20, 14) + X / W * 1.2; gx = np.hypot(*np.gradient(f)) * S + 1e-6
    for k in np.arange(-3, 4, .22):
        big = round(k / .22) % 4 == 0; wd = 1.5 if big else .75; m = np.clip(wd / 2 + .3 - np.abs(f - k) / gx, 0, 1); im = put(im, A(1, .0, .30 if big else .06), m * (.75 if big else .5) * smooth(230, 560, X + Y * .3) + 0)
    im = put(im, A(.02, .3), (f > 1.32) * .35 * smooth(330, 560, X)); p = (682, 92); im = put(im, WHITE, np.clip(1.3 - np.abs(np.hypot(X - p[0], Y - p[1]) - 11), 0, 1)); im = put(im, WHITE, disc(*p, 4)); 
    return np.where((Y >= H)[..., None], ramp([H, T], [A(0, .62), A(0, .62 * .7)], Y), im)


# --- City ---
def city_scene():
    p = Image.open(HERE / "city.png").convert("RGB").resize(SIZE, Image.Resampling.BICUBIC); return np.asarray(p, np.float32).copy()


# --- The lettering of each banner ---
WETLANDS = dict(top=L0, mid=L1, low=L2, line=LN, dark=SH, small=L0, dim=.75, fat=.25)
MAP = dict(top=WHITE, mid=WHITE, low=A(.05, 0, .93), line=A(1, 0, .42), dark=A(0, .26), small=WHITE, dim=.2, fat=0)
CITY = dict(top="FFF6E2", mid="FFEBCD", low="FFDCBC", line="F0A898", dark="1C0F24", small="FFF4E0", dim=.3, fat=0)
# The scene and its colors, the look of the name, and the height of the small line. That one is as wide as the name.
SCENES = {
    "map": (map_lines, MAP, dict(face="Unbounded", wide=392, x=230, y=92, edge=1.5, deep=1.8, soft=7, halo=.9), 143),
    "wetlands": (wetlands, WETLANDS, dict(face="Shrikhand-Regular", wide=384, x=440, y=52, edge=1.9, deep=2.8), 104),
    "city": (city_scene, CITY, dict(face="Shrikhand-Regular", wide=384, x=412, y=92, edge=1.9, deep=2.8), 145),
}


# --- Files ---
def few_colors(picture, most=256):
    """The same picture with the colors that suit it best. Smooth places, such as a sky, count more, because edges
    between colors show there. A regular pattern of the two nearest colors hides them, and packs better than noise."""
    image = np.asarray(picture, float)
    pixels = image.reshape(-1, 3)
    rough = np.sqrt(sum(ndimage.generic_gradient_magnitude(image[..., i], ndimage.sobel) ** 2 for i in range(3)))
    weight = 1 + 14 * np.exp(-((ndimage.uniform_filter(rough, 5) / 24) ** 2)).reshape(-1)

    def measured(group):
        part, count = pixels[group], weight[group]
        middle = np.average(part, 0, count)
        return ((part - middle) ** 2 * count[:, None]).sum(0), middle, group

    groups = [measured(np.arange(len(pixels)))]
    while len(groups) < most:
        widest = max(range(len(groups)), key=lambda i: groups[i][0].max())
        spread, middle, group = groups[widest]
        axis = spread.argmax()
        low = pixels[group, axis] <= middle[axis]
        if spread[axis] < 1e-6 or low.all():
            break
        groups[widest] = measured(group[low])
        groups.append(measured(group[~low]))
    colors = np.array([middle for _, middle, _ in groups])
    for _ in range(16):
        near = cKDTree(colors).query(pixels)[1]
        amount = np.bincount(near, weight, len(colors))
        for i in range(3):
            total = np.bincount(near, pixels[:, i] * weight, len(colors))
            colors[:, i] = np.where(amount > 0, total / np.maximum(amount, 1e-9), colors[:, i])
    colors = colors.round()
    near = cKDTree(colors).query(pixels, k=2)[1]
    first, second = colors[near[:, 0]], colors[near[:, 1]]
    way = second - first
    place = ((pixels - first) * way).sum(1) / np.maximum((way**2).sum(1), 1e-9)
    pattern = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16 - 15 / 32
    rows, columns = np.mgrid[0 : picture.height, 0 : picture.width] % 4
    place += (pattern[rows, columns] * (ndimage.maximum_filter(rough, 5) < 26)).reshape(-1)
    result = np.where(place[:, None] > 0.5, second, first).reshape(picture.height, picture.width, 3)
    return Image.fromarray(result.astype(np.uint8))


def main():
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else HERE / "out"
    for folder, (scene, colors, look, y) in SCENES.items():
        (out / folder).mkdir(parents=True, exist_ok=True)
        im = np.clip(scene(), 0, 255).astype(np.float16).astype(np.float32)  # changes no pixel to be seen, but the palette
        im = small_line(name(im, colors, **look), colors, POWERED, look["x"], y, 302, look["wide"], 9)
        im = small_line(im, colors, MADE, W / 2, H + F / 2, 250, 396, 14, .8)
        for part, picture in zip(("header", "footer"), small(im)):
            few_colors(picture).save(out / folder / f"{part}.png", optimize=True)


if __name__ == "__main__":
    main()
