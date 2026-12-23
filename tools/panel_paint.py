"""panel_paint.py - the print on Contourz's cream enamel panel, one picture per page (3 x screen pixels).

    python tools/panel_paint.py          writes tools/chassis/print_<page>.png

Dark ink on warm cream: the Greasy.wtf mark (gc_mark.stamp, never the name in a font) and the CONTOURZ wordmark in the
header, a thin frame with a dark teal title tab round every Q-Link column, a ring of scale marks round every knob,
the names, the notes. One accent, terracotta, for the bipolar zeros and the dot on the header's little orbit.
Original lettering; no maker's marks but our own.
"""
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gc_mark  # noqa: E402
import panel  # noqa: E402
import panel_geom as G  # noqa: E402

S = 3
OUT = G.CHASSIS


def font(size, kind="semi"):
    name = {"semi": "BarlowSemiCondensed-SemiBold.ttf", "medium": "BarlowSemiCondensed-Medium.ttf",
            "black": "TitilliumWeb-Black.ttf", "bold": "TitilliumWeb-Bold.ttf"}[kind]
    return ImageFont.truetype(os.path.join(HERE, "fonts", name), int(round(size * S)))


def width(s, size, track=0.0, kind="semi"):
    f = font(size, kind)
    return sum(f.getlength(c) for c in s) / S + track * (len(s) - 1) if track else f.getlength(s) / S


def text(d, x, y, s, size, fill=G.INK, anchor="lm", track=0.0, kind="semi"):
    """Text at screen pixel x, y. Returns its width in screen pixels."""
    f = font(size, kind)
    if not track:
        d.text((x * S, y * S), s, font=f, fill=fill, anchor=anchor)
        return f.getlength(s) / S
    w = width(s, size, track, kind)
    cx = x - w / 2.0 if anchor[0] == "m" else x - w if anchor[0] == "r" else x
    for c in s:
        d.text((cx * S, y * S), c, font=f, fill=fill, anchor="l" + anchor[1])
        cx += f.getlength(c) / S + track
    return w


def wrap(s, size, room, track, kind):
    lines, line = [], ""
    for word in s.split():
        t = (line + " " + word).strip()
        if line and width(t, size, track, kind) > room:
            lines.append(line)
            line = word
        else:
            line = t
    return lines + [line]


def frame(d, box, title):
    """A thin rounded frame; its title sits in a dark tab at the top left, cream letters."""
    x0, y0, x1, y1 = box
    d.rounded_rectangle([x0 * S, y0 * S, x1 * S, y1 * S], radius=9 * S, outline=G.SOFT, width=int(1.4 * S))
    w = width(title, 19, 1.8)
    assert x0 + w + 30 < x1, "tab too wide: " + title
    d.rounded_rectangle([x0 * S, y0 * S, (x0 + w + 30) * S, (y0 + G.TAB_H) * S], radius=9 * S, fill=G.TAB)
    d.rectangle([x0 * S, (y0 + 12) * S, (x0 + 12) * S, (y0 + G.TAB_H) * S], fill=G.TAB)          # square where it meets the frame
    d.rectangle([(x0 + w + 18) * S, y0 * S, (x0 + w + 30) * S, (y0 + 12) * S], fill=G.TAB)
    text(d, x0 + 15, y0 + G.TAB_H / 2.0 - 0.5, title, 19, G.TAB_TEXT, "lm", 1.8)


def scale(d, x, y, bipolar, steps=0):
    """Scale marks round a knob: eleven (the ends and the middle longer), or one per choice of a short list. A knob
    that goes both ways has its zero in terracotta."""
    r = G.KNOB[0] * G.PPU
    n = steps if 2 <= steps <= 12 else 11
    for i in range(n):
        a = math.radians(-G.SWEEP / 2.0 + G.SWEEP * i / (n - 1))
        major = i in (0, n - 1) or (n % 2 == 1 and i == n // 2) or 2 <= steps <= 12
        centre = bipolar and n % 2 == 1 and i == n // 2
        p = [(x + q * math.sin(a), y - q * math.cos(a)) for q in (r + 5, r + (13.5 if centre else 12 if major else 9.5))]
        d.line([(p[0][0] * S, p[0][1] * S), (p[1][0] * S, p[1][1] * S)], fill=G.CORAL_INK if centre else G.INK if major else G.SOFT,
               width=int((3.4 if centre else 2.2 if major else 1.5) * S))


def enamel():
    """Cream enamel: all but flat, with the faintest cloud and speck so it does not look like a computer's fill."""
    rng = np.random.default_rng(12)
    h, w = G.H * S, G.W * S
    cloud = Image.fromarray((rng.random((h // 96 + 2, w // 96 + 2)) * 255).astype(np.uint8)).resize((w, h), Image.BICUBIC)
    speck = Image.fromarray((rng.random((h // 2, w // 2)) * 255).astype(np.uint8)).resize((w, h), Image.BILINEAR).filter(ImageFilter.GaussianBlur(1.0))
    v = (np.asarray(cloud, np.float32) - 127) * 0.012 + (np.asarray(speck, np.float32) - 127) * 0.022
    im = np.array(G.CREAM, np.float32)[None, None] + v[..., None] * np.array([1, .97, .9], np.float32)
    return Image.fromarray(np.clip(im, 0, 255).astype(np.uint8))


def header(im, d, page):
    gc_mark.stamp(im, 64 * S, int((G.HEADER_Y - 100 / gc_mark.ASPECT / 2) * S), 100 * S, G.INK)
    x = 182 + text(d, 182, G.HEADER_Y - 1, "CONTOURZ", 31, G.INK, "lm", 5.5, "black") + 20
    d.line([x * S, (G.HEADER_Y - 14) * S, x * S, (G.HEADER_Y + 14) * S], fill=G.SOFT, width=int(1.4 * S))
    end = x + 20 + text(d, x + 20, G.HEADER_Y, G.SUBTITLE[page], 22, G.SOFT, "lm", 0.4, "medium")
    w = text(d, G.W - 74, G.HEADER_Y, page, 22, G.INK, "rm", 3.2)
    # the instrument in miniature: an orbit with its walker
    cx, cy, rx, ry = G.W - 74 - w - 34, G.HEADER_Y, 15, 9
    assert end < cx - rx - 20, "header text collides on " + page
    d.ellipse([(cx - rx) * S, (cy - ry) * S, (cx + rx) * S, (cy + ry) * S], outline=G.TAB, width=int(1.8 * S))
    a = math.radians(-38)
    px, py = cx + rx * math.cos(a), cy + ry * math.sin(a)
    d.ellipse([(px - 5.2) * S, (py - 5.2) * S, (px + 5.2) * S, (py + 5.2) * S], fill=G.CREAM)
    d.ellipse([(px - 3.8) * S, (py - 3.8) * S, (px + 3.8) * S, (py + 3.8) * S], fill=G.CORAL_INK)
    d.line([44 * S, 57 * S, (G.W - 44) * S, 57 * S], fill=G.RULE, width=int(1.2 * S))


def paint(page, ground):
    im = ground.copy()
    d = ImageDraw.Draw(im)
    header(im, d, page)
    for caption, box, _ in G.columns(page):
        frame(d, box, caption)
    if page == "MAP":
        frame(d, G.MAP_FRAME, "THE MAP")
        x, y, pitch, lines = G.LEGEND
        for line in lines:
            assert x + text(d, x, y, line, 22, G.SOFT, "lm", 0.2, "medium") < G.MAP_FRAME[2] - 8, line
            y += pitch
    for i, cell, name in G.cells(page):
        p = G.parts(cell)
        par = panel.params[i]
        steps = len(par[7]) if par[6] == "choice" else par[4] - par[3] + 1 if par[6] == "int" else 0      # one mark per choice or whole step
        scale(d, p["knob"][0], p["knob"][1], par[3] == -par[4], steps)
        assert p["name"][0] + text(d, p["name"][0], p["name"][1], name, 22, G.INK, "lm", 1.4) <= cell[2] - 2, "name too wide: " + name
    for box, title, x, y, room, paragraphs in G.notes(page):
        frame(d, box, title)
        for n, para in enumerate(paragraphs):
            y += G.NOTE_GAP if n else 0
            for line in wrap(para, G.NOTE_SIZE, room, 0.2, "medium"):
                text(d, x, y, line, G.NOTE_SIZE, G.SOFT, "lm", 0.2, "medium")
                y += G.NOTE_PITCH
        assert y - G.NOTE_PITCH + 12 < box[3] - 8, "notes too long on " + page
    im.save(os.path.join(OUT, G.plate(page, "print")))


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    ground = enamel()
    for page in G.PAGES:
        paint(page, ground)
    print("print: %d pages" % len(G.PAGES))
