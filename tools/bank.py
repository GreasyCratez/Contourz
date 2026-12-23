"""Contourz factory programs: the source of truth. Writes src/ct_bank.h.

    python tools/bank.py            write the header (uses tools/bank_levels.json when it is there)
    python tools/bank.py --level    read build/levels.txt (written by the probe) and store a Volume for every program
                                    so they all play at about the same loudness, then write the header

A program is a name plus the parameters that differ from the defaults (ids from tools/panel.py; a choice may be given
by its name). Names are places, weather and plain words, never brands or artists.
"""
import json, sys, pathlib
import panel

root = pathlib.Path(__file__).resolve().parents[1]
TARGET_DB = -19.0       # RMS of the probe's four-note chord (or its one bass note) over three seconds
PEAK_MAX = 0.62         # ... but never a peak above this


def P(name, *parts):
    """a program: later parts win"""
    v = {}
    for part in parts:
        v.update(part)
    for k, x in list(v.items()):
        assert k in panel.ID, (name, k)
        p = panel.params[panel.ID[k]]
        if isinstance(x, str):
            assert p[6] == "choice" and x in p[7], (name, k, x)
            v[k] = p[7].index(x)
    return name, v


K = dict


def amp(a, d, s, r):
    return dict(aatk=a, adec=d, asus=s, arel=r)


def hike(a, d, s, r, size=None, rough=None, morph=None, cut=None):
    """the hike envelope and what it moves"""
    v = dict(eatk=a, edec=d, esus=s, erel=r)
    for k, x in (("esize", size), ("erough", rough), ("emorph", morph), ("ecut", cut)):
        if x is not None:
            v[k] = x
    return v


def land(a, b=None, morph=0, rough=62):
    return dict(terra=a, terrb=b or a, morph=morph, rough=rough)


def orbit(size, x, y, spin=0, stretch=0, petals=3, depth=0):
    return dict(size=size, x=x, y=y, spin=spin, stretch=stretch, petals=petals, petaldepth=depth)


DRY = dict(chorus=0, rmix=0, dmix=0)
STILL = dict(drift=0, wander=0)
MONO = dict(voices="Mono")
LEG = dict(voices="Legato")
ROOM = dict(rmix=20, rsize=45)
HALL = dict(rmix=38, rsize=80, rdamp=35)
SKY = dict(rmix=52, rsize=92, rdamp=28, rmod=45)
WIDE = dict(chorus=42, chdepth=60, width=135)
ECHO = dict(dmix=24, dtime="1/8 D", dfb=45)
PAD = amp(600, 1500, 90, 2200)
SLOW = amp(1800, 2500, 95, 4000)
ORGAN = amp(5, 200, 100, 140)
PLUCK = amp(2, 900, 0, 700)
KEYS = amp(2, 2600, 0, 700)
BASS = amp(2, 500, 80, 160)

LP = lambda hz, reso=8, kind="Low 12", key=0: dict(ftype=kind, cutoff=hz, reso=reso, fkey=key)


def lfo(rate=0.25, shape="Sine", sync="Free", fade=0, size=None, travel=None, morph=None, cut=None):
    """the LFO and what it moves"""
    v = dict(lrate=rate, lshape=shape, lsync=sync, lfade=fade)
    for k, x in (("lsize", size), ("ltravel", travel), ("lmorph", morph), ("lcut", cut)):
        if x is not None:
            v[k] = x
    return v


PROGRAMS = [
    # ---- 1-8: the first things to hear ----
    P("First Light", land("Hills", "Glacier", 25), orbit(40, 31, 64), PAD, hike(900, 2500, 55, 2500, size=22, morph=35),
      HALL, K(drift=16, wander=20, twin=22, stereo=60, chorus=25)),
    P("Map Keys", land("Dunes", "Terraces", 30, 70), orbit(30, 22, 40), KEYS, hike(1, 700, 0, 500, size=48), ROOM,
      K(velsize=45, vellevel=60, drift=6, kenv=40, chorus=15)),
    P("Ridge Bass", land("Ridge", rough=80), orbit(34, 50, 50, spin=20), BASS, hike(1, 260, 10, 200, size=42), MONO, STILL, DRY,
      K(sub=45, sizekey=45, velsize=30, glide=40, rmix=6)),
    P("Glass Valley", land("Glacier", "Crater", 40, 85), orbit(24, 60, 30), KEYS, hike(1, 1200, 0, 900, size=35, morph=-30), HALL,
      K(kenv=45, velsize=40, stereo=75, drift=10, dmix=14)),
    P("Slow Weather", land("Badlands", "Hills", 50, 55), orbit(46, 70, 20, stretch=35), SLOW, hike(3000, 4000, 70, 4000, rough=30),
      SKY, WIDE, K(drift=22, heading=120, wander=35, twin=30, stereo=80), lfo(0.07, "Drift", morph=70)),
    P("Fjord Lead", land("Fjord", rough=75), orbit(36, 40, 55), amp(4, 400, 85, 250), hike(3, 500, 35, 300, size=25), LEG, ECHO,
      K(glide=60, spinrate=35, wheelvib=45, twin=18, drift=4, rmix=18)),
    P("Honey Organ", land("Honeycomb", rough=58), orbit(27, 50, 50), ORGAN, hike(1, 200, 100, 200, size=0),
      K(drift=9, wander=5, chorus=40, chrate=0.9, chdepth=45, rmix=20)),
    P("Petal Pluck", land("Peaks", "Dunes", 20, 78), orbit(30, 35, 62, petals=5, depth=45), PLUCK,
      hike(1, 320, 0, 300, size=55, rough=20), ECHO, K(kenv=40, velsize=40, drift=5, rmix=24)),

    # ---- 9-16: pads and air ----
    P("Morning Fog", land("Dunes", "Hills", 50, 45), orbit(52, 15, 80, stretch=-25), SLOW, hike(2500, 3000, 60, 3500, size=18),
      SKY, LP(2400, 10), K(drift=10, heading=200, wander=30, twin=35, stereo=70, chorus=30, lcut=25), lfo(0.11, "Drift", cut=25)),
    P("High Plateau", land("Terraces", "Massif", 35, 66), orbit(44, 58, 42, spin=40), PAD, hike(1200, 2200, 60, 2200, size=20, morph=30),
      HALL, WIDE, K(drift=12, wander=18, twin=40, stereo=65)),
    P("Northern Sky", land("Glacier", "Peaks", 30, 90), orbit(33, 72, 66, petals=4, depth=25), amp(900, 2000, 88, 3200),
      hike(1500, 3500, 45, 3000, size=24, rough=-25), SKY, K(drift=18, heading=300, wander=25, twin=26, stereo=90, high=3, chorus=22),
      lfo(0.16, "Sine", fade=1500, travel=30)),
    P("Tide Pools", land("Crater", "Dunes", 55, 72), orbit(38, 48, 22), PAD, hike(700, 2600, 50, 2400, size=26, morph=-35),
      HALL, K(drift=8, wander=22, stereo=85, twin=20, chorus=28, dmix=16, dtime="1/4"), lfo(0.09, "Triangle", travel=55, size=20)),
    P("Warm Front", land("Massif", "Ridge", 30, 74), orbit(47, 30, 35, stretch=20), amp(350, 1800, 92, 1400),
      hike(600, 2400, 55, 1800, size=14, cut=28), LP(1700, 14, "Low 24", 35), ROOM,
      K(drift=11, wander=14, twin=48, stereo=60, chorus=45, chdepth=55, width=140, rmix=26, analog=20)),
    P("Salt Flats", land("Honeycomb", "Glacier", 28, 64), orbit(35, 50, 50, spin=15), amp(450, 1200, 95, 1800), hike(800, 1500, 80, 1500, size=10),
      HALL, WIDE, K(drift=5, wander=8, twin=30, stereo=55, low=2)),
    P("Dust Devil", land("Badlands", "Canyon", 40, 82), orbit(42, 66, 58, petals=6, depth=35), amp(700, 2000, 85, 2600),
      hike(1800, 2600, 60, 2400, rough=18), LP(1500, 32, "Band", 40), SKY,
      K(drift=26, heading=75, wander=40, spinrate=60, twin=24, stereo=95, chorus=20), lfo(0.21, "Drift", size=35, cut=45)),
    P("Long Shadow", land("Canyon", "Massif", 45, 70), orbit(50, 20, 55, stretch=-40), amp(1400, 2500, 92, 3600),
      hike(4000, 5000, 75, 3500, size=16, cut=22), LP(900, 22, "Low 24", 20), HALL,
      K(octave=-1, sub=35, drift=13, heading=160, wander=28, twin=38, stereo=75, rmix=34, chorus=24), lfo(0.05, "Drift", cut=40, morph=45)),

    # ---- 17-24: keys, plucks and bells ----
    P("Stepping Stones", land("Terraces", "Hills", 22, 68), orbit(32, 44, 28), amp(2, 3200, 0, 500), hike(1, 900, 6, 500, size=44),
      ROOM, K(velsize=55, vellevel=62, kenv=45, drift=4, wander=6, chorus=34, chrate=0.6, chdepth=40, stereo=55, sizekey=38)),
    P("Ice Bells", land("Glacier", rough=100), orbit(26, 12, 12, petals=7, depth=30), amp(1, 5200, 0, 3000),
      hike(1, 2600, 0, 2400, size=30, rough=-30), SKY, K(kenv=55, velsize=35, vellevel=55, stereo=85, drift=7, sizekey=45, dmix=12, dtime="1/4 D", high=2)),
    P("Crater Chime", land("Crater", "Glacier", 35, 92), orbit(20, 55, 45), amp(1, 1800, 0, 1400), hike(1, 500, 0, 600, size=42, morph=40),
      ECHO, HALL, K(kenv=50, velsize=50, stereo=80, drift=9, start="Anywhere", dmix=28, dfb=52)),
    P("Clay Keys", land("Hills", "Canyon", 38, 60), orbit(28, 36, 70), amp(2, 2000, 12, 320), hike(1, 420, 8, 300, size=52, morph=25),
      LP(5200, 12, "Low 12", 55), K(velsize=70, vellevel=65, kenv=40, drift=3, wander=4, chorus=12, rmix=12, rsize=35, stereo=40, drive=18)),
    P("Rain Harp", land("Peaks", "Fjord", 30, 84), orbit(24, 68, 34, petals=4, depth=-40), amp(1, 2400, 0, 1800),
      hike(1, 700, 0, 800, size=46, rough=25), HALL, K(kenv=50, velsize=45, stereo=90, drift=12, wander=20, start="Anywhere",
      dmix=26, dtime="1/8 T", dfb=48, dtone=70)),
    P("Marimba Trail", land("Dunes", "Honeycomb", 25, 55), orbit(22, 40, 40), amp(1, 650, 0, 420), hike(1, 130, 0, 200, size=62, rough=35),
      ROOM, K(kenv=60, velsize=50, vellevel=60, sizekey=50, drift=2, wander=3, stereo=35, chorus=8, rsize=40, rmix=18)),
    P("Tin Roof", land("Honeycomb", "Crater", 50, 95), orbit(27, 77, 23, spin=60, petals=5, depth=30), amp(1, 900, 0, 600),
      hike(1, 240, 0, 300, size=50, morph=-45), LP(700, 20, "High", 60), ECHO,
      K(feedback=45, kenv=45, velsize=45, stereo=85, drift=8, dmix=22, dtime="1/16", dfb=55, rmix=20)),
    P("Lantern", land("Hills", "Honeycomb", 15, 52), orbit(30, 25, 60), amp(6, 2800, 35, 900), hike(4, 1400, 20, 900, size=30),
      ROOM, K(wheelmorph=70, velsize=40, vellevel=50, vib=10, vdelay=600, drift=6, wander=10, chorus=30, stereo=50, rmix=28, rsize=55)),

    # ---- 25-32: basses and leads ----
    P("Bedrock", land("Dunes", rough=40), orbit(36, 50, 50), amp(2, 600, 90, 140), hike(1, 300, 20, 200, size=30), MONO, STILL, DRY,
      LP(1400, 8, "Low 24", 30), K(sub=62, sizekey=40, velsize=20, glide=25, octave=-1, low=2, stereo=0)),
    P("Canyon Bass", land("Canyon", rough=76), orbit(40, 35, 50), amp(1, 450, 70, 130), hike(1, 220, 8, 180, size=20, cut=52), MONO, STILL, DRY,
      LP(260, 30, "Low 24", 40), K(sub=30, sizekey=42, velsize=25, glide=30, stereo=10, drive=22, rmix=4)),
    P("Growl Path", land("Ridge", "Badlands", 35, 88), orbit(44, 62, 38, stretch=30), amp(3, 500, 88, 180), hike(2, 400, 40, 250, size=18), LEG, STILL, DRY,
      LP(600, 38, "Low 24", 30), K(feedback=70, sub=40, sizekey=40, glide=80, stereo=20, drive=30, wheelmorph=60),
      lfo(1, "Sine", "1/8", cut=55, size=20)),
    P("Rubber Road", land("Hills", "Terraces", 30, 66), orbit(18, 30, 45), amp(1, 380, 55, 150), hike(1, 190, 0, 160, size=72), MONO, STILL, DRY,
      K(sub=25, sizekey=48, velsize=45, glide=55, stereo=15, rmix=5, drive=10)),
    P("Summit Lead", land("Peaks", "Ridge", 30, 80), orbit(38, 52, 48), amp(3, 500, 88, 260), hike(2, 700, 45, 300, size=22), MONO, ECHO,
      K(twin=34, glide=45, vib=8, vdelay=450, wheelvib=50, sizekey=40, stereo=45, drift=5, rmix=22, dmix=22, presssize=40)),
    P("Switchback", land("Terraces", "Canyon", 45, 72), orbit(41, 28, 72, spin=30), amp(2, 300, 90, 180), hike(1, 260, 50, 200, size=16), LEG,
      LP(4200, 26, "Low 12", 50), K(glide=110, spinrate=-55, sizekey=36, stereo=35, wheelvib=45, dmix=18, dtime="1/8", rmix=14, wheelmorph=50)),
    P("Night Whistle", land("Dunes", "Hills", 50, 30), orbit(14, 50, 25), amp(40, 300, 95, 260), hike(60, 400, 60, 300, size=10), LEG, HALL,
      K(octave=1, glide=70, vib=22, vrate=5.6, vdelay=250, wheelvib=40, sizekey=20, stereo=30, drift=6, rmix=36, dmix=14)),
    P("Razorback", land("Ridge", "Badlands", 50, 100), orbit(52, 64, 30, stretch=45, petals=3, depth=30), amp(2, 400, 85, 200),
      hike(1, 500, 40, 250, size=20, rough=0), MONO, LP(6500, 28, "Low 12", 45),
      K(feedback=55, twin=22, glide=35, drive=45, sizekey=38, stereo=50, wheelvib=45, dmix=16, dtime="1/8 D", rmix=12)),

    # ---- 33-40: things that move ----
    P("Compass Walk", land("Massif", "Honeycomb", 30, 76), orbit(34, 40, 40), amp(3, 900, 80, 400), hike(2, 600, 30, 400, size=20), ROOM,
      K(heading=45, stereo=70, drift=0, wander=0, chorus=20, dmix=20, dtime="1/8 D", dfb=42), lfo(2, "Steps", "1/8", travel=80)),
    P("Trade Winds", land("Fjord", "Dunes", 40, 70), orbit(45, 10, 50, stretch=25), PAD, hike(1500, 2500, 60, 2500, size=15), SKY, WIDE,
      K(drift=62, heading=20, wander=30, twin=28, stereo=90, spinrate=25)),
    P("Orbit Decay", land("Crater", "Peaks", 40, 88), orbit(36, 58, 62, petals=8, depth=55), amp(2, 4200, 0, 2600),
      hike(1, 3600, 0, 2600, size=45, morph=30), SKY, K(spinrate=100, kenv=35, stereo=95, drift=10, velsize=35, dmix=18, dtime="1/4 D")),
    P("Step Canyon", land("Canyon", "Terraces", 30, 80), orbit(42, 46, 54), amp(2, 500, 90, 220), hike(1, 400, 50, 250, size=10),
      LP(3200, 24, "Low 12", 40), K(stereo=60, drift=0, wander=0, dmix=24, dtime="1/8 D", dfb=45, rmix=16, chorus=14),
      lfo(4, "Steps", "1/16", size=44, cut=40)),
    P("Pulse Map", land("Honeycomb", "Ridge", 50, 74), orbit(37, 33, 67), amp(3, 700, 85, 320), hike(2, 500, 40, 300, size=14), ROOM,
      K(stereo=65, drift=4, chorus=22, dmix=18, dtime="1/8"), lfo(2, "Square", "1/8", morph=100)),
    P("Deep Survey", land("Badlands", "Massif", 50, 78), orbit(55, 80, 15, stretch=-30, petals=5, depth=20), amp(2500, 3000, 95, 5000),
      hike(5000, 6000, 80, 5000, rough=20, morph=30), LP(1100, 30, "Low 24", 15), SKY,
      K(octave=-2, feedback=40, sub=20, drift=17, heading=250, wander=45, twin=44, stereo=100, spinrate=-30, rmix=46),
      lfo(0.04, "Drift", cut=50, size=25)),
    P("Glacier Melt", land("Glacier", "Dunes", 0, 95), orbit(34, 20, 20), amp(30, 6000, 55, 3500), hike(8000, 6000, 100, 4000, morph=100, rough=-55, size=12),
      HALL, K(drift=9, wander=15, twin=20, stereo=80, chorus=26, kenv=0, dmix=12, dtime="1/2")),
    P("Last Light", land("Massif", "Honeycomb", 45, 68), orbit(43, 63, 37, spin=25, stretch=-15), amp(1100, 2500, 90, 4200),
      hike(2000, 4000, 50, 4000, size=20, morph=-30, cut=20), LP(5200, 10, "Low 12", 25), SKY, WIDE,
      K(drift=14, heading=310, wander=24, twin=36, stereo=85, presssize=35), lfo(0.08, "Triangle", fade=2000, travel=40, morph=30)),
]


def main():
    levels_file = root / "tools/bank_levels.json"
    levels = json.loads(levels_file.read_text()) if levels_file.exists() else {}
    if "--level" in sys.argv:
        import math
        for line in (root / "build/levels.txt").read_text().splitlines():
            parts = line.split("\t")
            if len(parts) < 4 or parts[0] != "LEVEL":
                continue
            name, rms, peak = parts[1], float(parts[2]), float(parts[3])
            now = levels.get(name, panel.params[0][2])
            step = min(TARGET_DB - rms, 20 * math.log10(PEAK_MAX / max(peak, 1e-6)))
            levels[name] = round(max(-30.0, min(3.0, now + step)), 1)
        levels_file.write_text(json.dumps(levels, indent=1) + "\n")
    names = [n for n, _ in PROGRAMS]
    assert len(set(names)) == len(names)
    out = ["// Written by tools/bank.py: do not edit.", "#pragma once", '#include "ct_params.h"', "namespace ct {",
           "struct BankValue { int id; float value; };", "struct BankProgram { const char* name; int count; BankValue values[56]; };",
           "static const BankProgram factoryBank[] = {"]
    for name, v in PROGRAMS:
        v = dict(v)
        if name in levels:
            v["volume"] = levels[name]
        for k, x in v.items():
            _, _, _, lo, hi, _, _, _, _ = panel.params[panel.ID[k]]
            assert lo <= x <= hi, (name, k, x)
        assert len(v) <= 56 and len(name) <= 24, name
        items = ", ".join("{k%s, %gf}" % (k, x) if isinstance(x, float) and x != int(x) else "{k%s, %d}" % (k, x)
                          for k, x in v.items())
        out.append('    {"%s", %d, {%s}},' % (name, len(v), items))
    out += ["};", "}"]
    (root / "src/ct_bank.h").write_text("\n".join(out) + "\n")
    print("bank: %d programs%s" % (len(PROGRAMS), "" if levels else " (not levelled yet)"))


if __name__ == "__main__":
    main()
