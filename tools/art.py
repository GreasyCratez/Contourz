"""Contourz artwork that is not part of the rendered panel, drawn from code (Pillow + NumPy).

What shows in MAP's two panes of glass: the thirteen terrains as shaded-relief contour maps (drawn from the very waves
the engine reads, tools/terrains.py, so the picture is the sound), the orbit's dots, the walker and the home ring,
the altimeter, the columns of the wave; then the small pictures of the choices in the read-outs and the Sounds mode
tile's background. The panel itself is tools/panel_paint.py + tools/render_plates.py.
"""
import math
from functools import lru_cache
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

import panel
import panel_geom as G
import terrains

HERE = Path(__file__).resolve().parent
# Height tints, lowest first: deep teal, teal, sage, sand, terracotta. Muted and dark, as a printed map behind glass,
# so the cream dots of the orbit read on every one of them.
TINTS = [(0.00, (12, 40, 50)), (0.22, (22, 70, 76)), (0.42, (52, 100, 90)), (0.58, (104, 124, 94)), (0.72, (156, 142, 100)),
         (0.86, (182, 122, 82)), (1.00, (190, 92, 64))]
LEVELS = 16                       # contour lines: one every 1/16 of the height, every fourth a little stronger


@lru_cache(None)
def font(size, kind="semi"):
    name = {"semi": "BarlowSemiCondensed-SemiBold.ttf", "medium": "BarlowSemiCondensed-Medium.ttf",
            "black": "TitilliumWeb-Black.ttf", "bold": "TitilliumWeb-Bold.ttf"}[kind]
    return ImageFont.truetype(str(HERE / "fonts" / name), size)


def strip(frames):
    w, h = frames[0].size
    im = Image.new("RGBA", (w, h * len(frames)))
    for i, f in enumerate(frames):
        im.paste(f, (0, i * h))
    return im


def mix(a, b, t):
    return tuple(int(round(x + (y - x) * t)) for x, y in zip(a, b))


def tint(u):
    """the map's colour at height u (0 = lowest, 1 = highest); u is an array, the result u.shape + (3,) floats"""
    stops = np.array([s for s, _ in TINTS])
    cols = np.array([c for _, c in TINTS], np.float32)
    return np.dstack([np.interp(u, stops, cols[:, k]) for k in range(3)])


# ---- the terrains ----------------------------------------------------------------------------------------------------
@lru_cache(None)
def _peak(t):
    g = (np.arange(256) + 0.5) / 256
    return float(np.abs(terrains.height(t, *np.meshgrid(g, g))).max())


def height(t, x, y):
    """terrain t at map point x, y (y up), -1..1, on the scale of terrains.grid: the ground as written (Rough at
    its middle), its tallest point 1"""
    return terrains.height(t, x, y) / _peak(t)


RELIEF = 0.17                     # how steep the hills are lit


def relief(z, unit, px):
    """A shaded-relief contour map of heights z (-1..1, row 0 = top). unit = pixels of z per map width, px = pixels
    of z per final pixel (it is drawn large and scaled down). Returns float RGB, 0..255."""
    u = np.clip(0.5 + 0.5 * z, 0, 1)
    rgb = tint(u)
    gy, gx = np.gradient(z)
    k = RELIEF * unit
    nx, ny, nz = -gx * k, -gy * k, np.ones_like(z)
    ln = np.sqrt(nx * nx + ny * ny + 1.0)
    lx, ly, lz = -0.50, -0.56, 0.66                       # the sun: upper left, fairly low
    lamb = (nx * lx + ny * ly + nz * lz) / ln
    shade = np.clip(0.80 + 0.62 * (lamb - lz), 0.46, 1.22)
    rgb *= shade[..., None]
    # contour lines: a little lighter than the ground they cross, the index lines more so
    f = u * LEVELS
    near = np.abs(f - np.round(f))
    slope = np.hypot(gx, gy) * 0.5 * LEVELS + 1e-6        # levels per pixel of z
    dist = near / slope                                  # pixels of z to the nearest line
    index = (np.round(f).astype(int) % 4 == 0)
    half = np.where(index, 0.75, 0.5) * px
    line = np.clip(half + 0.5 * px - dist, 0, px) / px * np.clip(slope * px * 90, 0, 1)
    amount = np.where(index, 0.34, 0.17) * line
    cream = np.array(G.DOT, np.float32)
    rgb += (cream - rgb) * amount[..., None]
    return rgb


PICTURE = terrains.NAMES.index("Greasy")


def drape(z, unit, plain):
    """The chrome artwork (tools/terrain_art/greasy.png) laid over the ground it became: lit by the same sun as the
    other maps, with the ground's own contour lines on top, so the hills that are heard can still be seen."""
    n = z.shape[0]
    pic = np.asarray(Image.open(HERE / "terrain_art/greasy.png").convert("RGB").resize((n, n), Image.LANCZOS), np.float32)
    ground = tint(np.clip(0.5 + 0.5 * z, 0, 1))
    lit = plain / np.maximum(ground, 1.0)                  # relief()'s light and lines, without its colours
    grey = pic.mean(axis=2, keepdims=True)
    pic = 1.12 * (grey + 0.90 * (pic - grey))              # behind glass, like the printed maps
    return pic * np.clip(lit, 0.66, 1.45)


def terrain_picture(t, n=G.MAP_N):
    """terrain t as the map shows it, n x n, seen through the dark glass"""
    s = 3
    z = terrains.grid(t, n * s)
    rgb = relief(z, n * s, s)
    if t == PICTURE:                                      # the artwork draped over its own ground
        rgb = drape(z, n * s, rgb)
    yy, xx = np.mgrid[0:n * s, 0:n * s] / float(s)
    # a graticule, every quarter of the map: barely there
    for q in (n / 4.0, n / 2.0, 3 * n / 4.0):
        for a in (xx, yy):
            rgb += (np.array(G.DOT, np.float32) - rgb) * (np.clip(0.8 - np.abs(a - q), 0, 0.8) * 0.085)[..., None]
    # the glass: the bezel's shadow along the top and the left, a little less light towards the corners
    edge = 0.30 * np.exp(-yy / 7.0) + 0.24 * np.exp(-xx / 7.0) + 0.10 * np.exp(-(n - yy) / 9.0) + 0.10 * np.exp(-(n - xx) / 9.0)
    r2 = ((xx - n / 2.0) ** 2 + (yy - n / 2.0) ** 2) / (n / 2.0) ** 2
    rgb *= (np.clip(1.0 - edge, 0, 1) * (1.0 - 0.07 * r2))[..., None]
    im = Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8), "RGB").resize((n, n), Image.LANCZOS)
    return im


@lru_cache(None)
def _maps():
    return [terrain_picture(t) for t in range(len(terrains.NAMES))]


def map_strip():
    """Map A: one frame per terrain."""
    return strip([m.convert("RGBA") for m in _maps()])


def veil_strip():
    """Map B, laid over Map A to show a blend: frame 0 is clear, then the terrains at half strength."""
    frames = [Image.new("RGBA", (G.MAP_N, G.MAP_N))]
    for m in _maps():
        f = m.convert("RGBA")
        f.putalpha(128)
        frames.append(f)
    return strip(frames)


# ---- the orbit ---------------------------------------------------------------------------------------------------------
def _disc(z, s=6):
    return Image.new("RGBA", (z * s, z * s)), s


def dot():
    """one of the twelve dots that mark out the path: cream, about 9 px, with a soft dark edge"""
    z = 15
    im, s = _disc(z)
    c = z * s / 2.0
    ImageDraw.Draw(im).ellipse([c - 6.2 * s, c - 6.2 * s, c + 6.2 * s, c + 6.2 * s], fill=(6, 14, 16, 170))
    im = im.filter(ImageFilter.GaussianBlur(1.1 * s))
    ImageDraw.Draw(im).ellipse([c - 4.4 * s, c - 4.4 * s, c + 4.4 * s, c + 4.4 * s], fill=G.DOT + (255,))
    return im.resize((z, z), Image.LANCZOS)


def walker():
    """the dot that walks the orbit: terracotta, about 18 px, glowing"""
    z = 42
    im, s = _disc(z)
    c = z * s / 2.0
    ImageDraw.Draw(im).ellipse([c - 13 * s, c - 13 * s, c + 13 * s, c + 13 * s], fill=G.CORAL + (150,))
    im = im.filter(ImageFilter.GaussianBlur(4.2 * s))
    d = ImageDraw.Draw(im)
    d.ellipse([c - 10.2 * s, c - 10.2 * s, c + 10.2 * s, c + 10.2 * s], fill=(40, 14, 8, 200))
    d.ellipse([c - 9 * s, c - 9 * s, c + 9 * s, c + 9 * s], fill=G.CORAL + (255,))
    hi = Image.new("RGBA", im.size)
    ImageDraw.Draw(hi).ellipse([c - 5.4 * s, c - 6.2 * s, c + 2.6 * s, c + 1.8 * s], fill=mix(G.CORAL, (255, 232, 208), 0.6) + (150,))
    im.alpha_composite(hi.filter(ImageFilter.GaussianBlur(1.6 * s)))
    return im.resize((z, z), Image.LANCZOS)


def home():
    """where the player put the orbit: a thin cream ring with four ticks, about 40 px"""
    z = 46
    im, s = _disc(z)
    c = z * s / 2.0

    def ring(d, col, wd):
        r = 19 * s
        d.ellipse([c - r, c - r, c + r, c + r], outline=col, width=int(wd * s))
        for a in range(4):
            dx, dy = math.cos(a * math.pi / 2), math.sin(a * math.pi / 2)
            d.line([c + dx * 13 * s, c + dy * 13 * s, c + dx * 19 * s, c + dy * 19 * s], fill=col, width=int(wd * s))
        d.ellipse([c - 1.5 * s, c - 1.5 * s, c + 1.5 * s, c + 1.5 * s], fill=col)

    ring(ImageDraw.Draw(im), (4, 12, 14, 150), 3.6)
    im = im.filter(ImageFilter.GaussianBlur(0.9 * s))
    ring(ImageDraw.Draw(im), G.DOT + (235,), 1.7)
    return im.resize((z, z), Image.LANCZOS)


# ---- the altimeter -----------------------------------------------------------------------------------------------------
def _alt_y(level):
    """y in the altimeter's strip of a height 0..1"""
    return G.MAP_N - G.ALT_PAD - level * (G.MAP_N - 2 * G.ALT_PAD)


def alt_bed():
    """the scale: the map's own tints from the lowest ground to the highest, ruled every eighth"""
    w, h, s = G.ALT_W, G.MAP_N, 3
    bx, bw = G.ALT_BAR
    y = (np.arange(h * s) + 0.5) / s
    u = np.clip((h - G.ALT_PAD - y) / (h - 2.0 * G.ALT_PAD), 0, 1)
    col = tint(u[:, None])[:, 0, :]
    im = Image.new("RGBA", (w * s, h * s))
    bar = np.zeros((h * s, bw * s, 4), np.uint8)
    bar[..., :3] = np.clip(col * 1.04, 0, 255)[:, None, :]
    bar[..., 3] = 255
    mask = Image.new("L", (bw * s, h * s))
    ImageDraw.Draw(mask).rounded_rectangle([0, (G.ALT_PAD - 5) * s, bw * s - 1, (h - G.ALT_PAD + 5) * s], radius=5 * s, fill=255)
    im.paste(Image.fromarray(bar, "RGBA"), (bx * s, 0), mask)
    d = ImageDraw.Draw(im)
    for i in range(9):
        yy = _alt_y(i / 8.0) * s
        big = i % 4 == 0
        d.line([(bx + bw + 4) * s, yy, (bx + bw + (11 if big else 7)) * s, yy], fill=G.DOT + (150 if big else 90,), width=int(1.3 * s))
    return im.resize((w, h), Image.LANCZOS)


ALT_MARK_X, ALT_MARK_W = 6, 26    # the marker's own strip, inside the altimeter's


def alt_strip():
    """the walker's height: a bright line across the scale and a small pointer at its left, panel.ALT_LEVELS frames"""
    w, h, s = ALT_MARK_W, G.MAP_N, 4
    bx, bw = G.ALT_BAR[0] - ALT_MARK_X, G.ALT_BAR[1]
    frames = []
    for f in range(panel.ALT_LEVELS):
        y = _alt_y(f / (panel.ALT_LEVELS - 1.0)) * s
        im = Image.new("RGBA", (w * s, h * s))
        d = ImageDraw.Draw(im)
        d.rounded_rectangle([(bx - 2) * s, y - 4.5 * s, (bx + bw + 2) * s, y + 4.5 * s], radius=3 * s, fill=G.CORAL + (120,))
        im = im.filter(ImageFilter.GaussianBlur(2.2 * s))
        d = ImageDraw.Draw(im)
        d.rounded_rectangle([(bx - 3) * s, y - 2.2 * s, (bx + bw + 3) * s, y + 2.2 * s], radius=2 * s, fill=(30, 12, 8, 220))
        d.rounded_rectangle([(bx - 2) * s, y - 1.3 * s, (bx + bw + 2) * s, y + 1.3 * s], radius=1.3 * s, fill=mix(G.CORAL, (255, 240, 222), 0.5) + (255,))
        frames.append(im.resize((w, h), Image.LANCZOS))
    return strip(frames)


# ---- the wave ----------------------------------------------------------------------------------------------------------
def _scope_y(level):
    return G.SCOPE_H / 2.0 - (level - (panel.SCOPE_LEVELS - 1) / 2.0) / ((panel.SCOPE_LEVELS - 1) / 2.0) * (G.SCOPE_H / 2.0 - 8)


def scope_strip():
    """one column of the wave at each height (frame 0 = bottom, 10 = the centre line, 20 = top): a short glowing
    cream bar over a faint fill down to the centre line, so thirty-two of them read as a drawn wave"""
    w, h, s = G.SCOPE_W, G.SCOPE_H, 4
    frames = []
    for lv in range(panel.SCOPE_LEVELS):
        y = _scope_y(lv) * s
        c = h * s / 2.0
        im = Image.new("RGBA", (w * s, h * s))
        d = ImageDraw.Draw(im)
        d.rounded_rectangle([0.5 * s, y - 3.6 * s, (w - 0.5) * s, y + 3.6 * s], radius=3 * s, fill=G.DOT + (95,))
        im = im.filter(ImageFilter.GaussianBlur(2.0 * s))
        d = ImageDraw.Draw(im)
        if abs(y - c) > 2 * s:                               # the ground between the wave and its centre line, as a soft fill
            d.rectangle([0, min(y, c), w * s, max(y, c)], fill=mix(G.DOT, G.TEAL, 0.62) + (58,))
        d.rounded_rectangle([1.5 * s, y - 2.0 * s, (w - 1.5) * s, y + 2.0 * s], radius=2.0 * s, fill=G.DOT + (255,))
        frames.append(im.resize((w, h), Image.LANCZOS))
    return strip(frames)


def scope_bed():
    """behind the wave: a faint centre line and quarter marks"""
    x0, y0, x1, y1 = G.WAVE_GLASS
    im = Image.new("RGBA", (x1 - x0, y1 - y0))
    d = ImageDraw.Draw(im)
    sx, sy, sw = G.SCOPE_X - x0, G.SCOPE_Y - y0, G.SCOPE_W * panel.SCOPE
    cy = sy + G.SCOPE_H / 2.0
    d.line([sx, cy, sx + sw, cy], fill=G.DOT + (46,))
    for q in range(5):
        x = sx + sw * q / 4.0 - (1 if q == 4 else 0)
        d.line([x, cy - (7 if q % 2 == 0 else 4), x, cy + (7 if q % 2 == 0 else 4)], fill=G.DOT + (64,))
    return im


# ---- small pictures of the choices ------------------------------------------------------------------------------------
def _curve(ys, size, colour, steps=False):
    s = 4
    im = Image.new("RGBA", (size * s, size * s))
    d = ImageDraw.Draw(im)
    p = 7 * s
    pts = [(p + i * (size * s - 2 * p) / (len(ys) - 1), size * s - p - (y + 1) / 2 * (size * s - 2 * p)) for i, y in enumerate(ys)]
    if steps:
        pts = [q for a, b in zip(pts, pts[1:]) for q in (a, (b[0], a[1]))] + [pts[-1]]
    d.line(pts, fill=colour + (255,), width=int(2.4 * s), joint="curve")
    return im.resize((size, size), Image.LANCZOS)


def icons(kind, size, colour):
    """A film strip of pictures, one per choice of the parameter `kind` (panel.LSHAPES, panel.FTYPES)."""
    t = [i / 40.0 for i in range(41)]
    sin = lambda x: math.sin(2 * math.pi * x)
    r = [.2, -.7, .9, -.2, .5, -.9, .3]
    low = lambda x, knee, fall: .55 if x < knee else max(-1.0, .55 - fall * (x - knee))
    sets = {
        "lshape": [([sin(x) for x in t], 0), ([1 - 4 * abs(((x + .25) % 1) - .5) for x in t], 0), ([1 - 2 * ((2 * x) % 1) for x in t], 0),
                   ([1 if (2 * x) % 1 < .5 else -1 for x in t], 0), (r, 1), ([.6 * sin(x * 1.3 + .1) + .35 * sin(3.1 * x) for x in t], 0)],
        "ftype": [([low(x, .42, 2.4) for x in t], 0), ([low(x, .5, 5.5) for x in t], 0),
                  ([1.35 * math.exp(-((x - .5) / .17) ** 2) - .8 for x in t], 0), ([low(1 - x, .5, 4.0) for x in t], 0)],
    }
    assert len(sets["lshape"]) == len(panel.LSHAPES) and len(sets["ftype"]) == len(panel.FTYPES)
    return strip([_curve(y, size, colour, bool(st)) for y, st in sets[kind]])


# ---- a believable orbit, for the previews and the tile ------------------------------------------------------------------
def orbit(cx, cy, rx, ry, turn, n=panel.DOTS):
    """n points of an ellipse round cx, cy (map units, y up)"""
    out = []
    for i in range(n):
        a = 2 * math.pi * i / n
        x, y = rx * math.cos(a), ry * math.sin(a)
        out.append((cx + x * math.cos(turn) - y * math.sin(turn), cy + x * math.sin(turn) + y * math.cos(turn)))
    return out


def tile_art(w=1080, h=440):
    """Background for the Sounds mode tile: a stretch of the Hills map, lit a little brighter than behind the glass,
    with an orbit of dots on it."""
    s = 2
    span = 1.18                                             # map units across the tile's height
    gx = (np.arange(w * s) + 0.5) / (h * s) * span + 0.52
    gy = 0.98 - (np.arange(h * s) + 0.5) / (h * s) * span
    x, y = np.meshgrid(gx, gy, indexing="xy")
    z = height(1, x, y)
    rgb = relief(z, h * s / span, s) * 1.22
    im = Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8), "RGB").resize((w, h), Image.LANCZOS).convert("RGBA")
    to = lambda mx, my: ((mx - 0.52) / span * h, (0.98 - my) / span * h)
    k = 2.3
    d_im, w_im = dot(), walker()
    d_im = d_im.resize((int(d_im.width * k), int(d_im.height * k)), Image.LANCZOS)
    w_im = w_im.resize((int(w_im.width * k), int(w_im.height * k)), Image.LANCZOS)
    cx, cy = 0.52 + w / 2.0 / h * span, 0.98 - span / 2.0             # the orbit frames the name make_tile sets in the middle
    pts = orbit(cx, cy, 0.41 * w / h * span, 0.37 * span, 0.0, 22)
    for i, (mx, my) in enumerate(pts):
        px, py = to(mx, my)
        p = w_im if i == 3 else d_im
        im.alpha_composite(p, (int(px - p.width / 2), int(py - p.height / 2)))
    return im.convert("RGB")
