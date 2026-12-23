"""The thirteen terrains of Contourz, each as a short sum of plane waves.

A terrain is periodic (walk off one edge of the map and you come back in on the other), so it can be written as
    z(x, y) = sum of  a * cos(2 pi (kx x + ky y) + 2 pi p)        x, y in 0..1, kx and ky whole numbers
Each terrain below is first written as an ordinary formula, then its 2D Fourier transform is taken and only the
strongest NC waves are kept. The last one, Greasy, is a picture instead of a formula: the owner's chrome
Greasy.wtf artwork as a height map (tools/picture_map.py), with twice the waves because lettering is fine detail. The engine reads exactly these waves (src/ct_terrains.h), and the map pictures are drawn
from the same waves, so the picture is the sound.

    python tools/terrains.py        writes src/ct_terrains.h and prints a table
"""
import pathlib

import numpy as np
from PIL import Image

root = pathlib.Path(__file__).resolve().parents[1]
NC = 12          # waves a formula terrain
KMAX = 8         # |kx|, |ky| <= KMAX
PIC_NC, PIC_KMAX = 24, 10        # the same for the picture terrain; every row of the table is PIC_NC long
N = 64           # analysis grid
NAMES = ["Dunes", "Hills", "Ridge", "Terraces", "Canyon", "Crater", "Peaks", "Badlands", "Glacier", "Honeycomb",
         "Fjord", "Massif", "Greasy"]


def _formulas():
    g = (np.arange(N) + 0.0) / N
    x, y = np.meshgrid(g, g, indexing="xy")
    X, Y = 2 * np.pi * x, 2 * np.pi * y
    rng = np.random.default_rng(1207)
    out = []
    # Dunes: long soft waves that lean into each other (the softest ground)
    out.append(np.sin(X + 0.9 * np.sin(Y)) + 0.35 * np.sin(Y - 0.6 * np.sin(X) + 1.0))
    # Hills: rolling, no sharp edge anywhere, a little texture
    z = np.cos(X) + np.cos(Y) + 0.42 * np.cos(X + Y + 0.7) + 0.26 * np.cos(2 * X - Y + 1.9) + 0.16 * np.cos(X - 3 * Y)
    out.append(z + 0.12 * np.cos(3 * X + 2 * Y + 0.5) + 0.09 * np.cos(-2 * X + 4 * Y + 2.6) + 0.07 * np.cos(5 * X + Y + 1.3) + 0.05 * np.cos(4 * X - 5 * Y))
    # Ridge: parallel saw-backed ridges on the diagonal, with a slow swell across them (a saw wave's ground)
    z = sum(np.sin(n * (X + Y)) / n for n in range(1, 9))
    out.append(z + 0.3 * np.cos(X - Y + 0.4) + 0.12 * np.cos(2 * X - Y + 1.0))
    # Terraces: steps cut into a slope, both ways (a square wave's ground: hollow)
    z = sum(np.sin(n * X) / n for n in (1, 3, 5, 7)) + 0.7 * sum(np.sin(n * Y + 0.3) / n for n in (1, 3, 5, 7))
    out.append(z + 0.25 * np.cos(X + 2 * Y) + 0.12 * np.cos(3 * X - 2 * Y + 0.8))
    # Canyon: narrow cuts through flat ground, wider and narrower along their length (a pulse's ground: nasal, bright)
    z = -sum(np.exp(-n / 5.5) * np.cos(n * X) for n in range(1, 9))
    out.append(z + 0.35 * np.cos(X + Y + 0.6) + 0.3 * np.cos(X - Y - 0.9) + 0.2 * np.cos(2 * X + Y + 2.0) + 0.16 * np.cos(Y + 0.8))
    # Crater: rings round one point (the same detail in every direction)
    r = np.hypot(x - 0.5, y - 0.5)
    out.append(np.cos(2 * np.pi * 3.2 * r) * np.exp(-(r / 0.36) ** 2) + 0.2 * np.cos(X) * np.cos(Y))
    # Peaks: a lattice of sharp summits
    out.append(np.exp(4.5 * (np.cos(X) + np.cos(Y) - 2)) + 0.5 * np.exp(5.0 * (np.cos(X + np.pi) + np.cos(Y + np.pi) - 2)))
    # Badlands: broken ground, every direction, every size (the roughest)
    z = np.zeros_like(x)
    for kx, ky in ((1, 0), (-1, 1), (2, 1), (1, -2), (-3, 1), (2, 3), (4, -2), (-1, 5), (5, 3), (-6, 2), (3, 7), (8, -1)):
        z += rng.uniform(0.75, 1.25) * np.cos(kx * X + ky * Y + rng.uniform(0, 2 * np.pi)) / np.hypot(kx, ky) ** 0.85
    out.append(z)
    # Glacier: a broad smooth sheet with fine crevasses across it (glass and bells)
    z = np.cos(X + 0.3) + 0.7 * np.cos(Y - X + 1.2)
    out.append(z + 0.30 * np.cos(7 * X + 2 * Y) + 0.24 * np.cos(-3 * X + 8 * Y + 0.9) + 0.2 * np.cos(5 * X - 6 * Y + 2.2) + 0.16 * np.cos(8 * X + 5 * Y))
    # Honeycomb: three wave directions, close to sixty degrees apart (an organ's ground)
    a, b, c = 2 * X, -X + 2 * Y, -X - 2 * Y
    z = np.cos(a) + np.cos(b) + np.cos(c) + 0.42 * (np.cos(2 * a + 0.5) + np.cos(2 * b + 0.5) + np.cos(2 * c + 0.5))
    out.append(z + 0.3 * np.cos(X) + 0.2 * (np.cos(3 * a + 1.1) + np.cos(a - b)))
    # Fjord: steep and busy north to south, calm east to west (turn the orbit: bright one way, soft the other)
    z = sum(np.sin(n * Y + 1.7 * n * n) / n ** 0.8 for n in range(1, 9))
    out.append(z + 0.45 * np.cos(X + 0.5) + 0.25 * np.cos(X + Y + 2.0) + 0.2 * np.cos(X - Y))
    # Massif: one mountain, rough on its flanks
    z = np.exp(1.5 * (np.cos(X) + np.cos(Y) - 2))
    out.append(z + 0.10 * np.cos(3 * X + 4 * Y + 0.6) + 0.09 * np.cos(5 * X - 2 * Y + 2.0) + 0.07 * np.cos(-6 * X + 3 * Y) + 0.06 * np.cos(2 * X + 7 * Y + 1.1))
    return out


def _picture():
    """the height map of tools/terrain_art, on the analysis grid (row 0 is y = 0, the bottom of the picture)"""
    im = Image.open(root / "tools/terrain_art/greasy_height.png").convert("L").resize((N, N), Image.BOX)
    return np.asarray(im, float)[::-1] / 255


def _waves(z, NC=NC, KMAX=KMAX):
    """the NC strongest waves of z as (kx, ky, amplitude, phase in turns), with sum of a*a = 1"""
    F = np.fft.fft2(z) / z.size
    found = []
    for ky in range(0, KMAX + 1):
        for kx in range(-KMAX, KMAX + 1):
            if ky == 0 and kx <= 0:
                continue                      # the other half is the mirror image; (0, 0) is the mean
            c = F[ky % N, kx % N]
            found.append((2 * abs(c), kx, ky, float(np.angle(c)) / (2 * np.pi)))
    found.sort(reverse=True)
    top = [t for t in found[:NC] if t[0] > 1e-3 * found[0][0]]     # a formula with fewer waves leaves slots empty
    norm = np.sqrt(sum(a * a for a, *_ in top))
    top.sort(key=lambda t: (t[1] ** 2 + t[2] ** 2, t[2], t[1]))
    return [(kx, ky, a / norm, p % 1.0) for a, kx, ky, p in top] + [(0, 0, 0.0, 0.0)] * (PIC_NC - len(top))


TERRAINS = [_waves(z) for z in _formulas()] + [_waves(_picture(), PIC_NC, PIC_KMAX)]


def weight(k, rough):
    """how much of a wave of spatial frequency k the Rough knob lets through (the engine does the same):
    up to 60 % it opens a low-pass over the map's detail; from 50 % up it also tilts the ground towards fine detail."""
    kc = 0.8 * 20.0 ** min(1.0, rough / 0.6)
    return k ** (1.4 * max(0.0, rough - 0.5)) / (1.0 + (k / kc) ** 4)


def height(t, x, y, rough=0.5):
    """height of terrain t at x, y (arrays, 0..1); rough as the engine's Rough knob, 0..1 (0.5 = the ground as written)"""
    z = 0.0
    for kx, ky, a, p in TERRAINS[t]:
        if a > 0:
            z = z + a * weight(np.hypot(kx, ky), rough) * np.cos(2 * np.pi * (kx * x + ky * y + p))
    return z


def grid(t, n, rough=0.5):
    """n x n heights, row 0 = the top of the map (y = 1), scaled so the tallest point is 1"""
    g = (np.arange(n) + 0.5) / n
    x, y = np.meshgrid(g, 1.0 - g, indexing="xy")
    z = height(t, x, y, rough)
    return z / np.abs(z).max()


def generate():
    src = ["// Written by tools/terrains.py: do not edit. z = sum of a * cos(2 pi (kx x + ky y + p)).", "#pragma once",
           "namespace ct {", "constexpr int NT = %d, NC = %d;" % (len(TERRAINS), PIC_NC),
           "struct Wave { signed char kx, ky; float a, p; };", "static const Wave kTerrain[NT][NC] = {"]
    for name, t in zip(NAMES, TERRAINS):
        src.append("    { // " + name)
        src.append("        " + ", ".join("{%d,%d,%.5ff,%.5ff}" % w for w in t))
        src.append("    },")
    src += ["};", "}"]
    (root / "src/ct_terrains.h").write_text("\n".join(src) + "\n")
    for name, t in zip(NAMES, TERRAINS):
        t = [w for w in t if w[2] > 0]
        ks = [np.hypot(kx, ky) for kx, ky, a, p in t]
        mean = sum(a * a * k for (kx, ky, a, p), k in zip(t, ks))
        print("%-10s  %2d waves  mean |k| %.2f  max |k| %.1f  strongest %s" % (name, len(t), mean, max(ks), max(t, key=lambda w: w[2])[:2]))


if __name__ == "__main__":
    generate()
