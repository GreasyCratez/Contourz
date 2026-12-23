"""One ordered contract for Contourz: the parameter list (order and ids are permanent once released), which page and
Q-Link column each parameter is on, and src/ct_params.h for the engine. tools/make_skin.py imports it to draw the skin.

    python tools/panel.py        writes src/ct_params.h and refreshes plugin.json
"""
import json, pathlib

VERSION = "0.1.0"
UID = "Cntz"
DESCRIPTION = ("Wave terrain synthesizer. The sound is a walk over a landscape: an orbit loops across a map of hills "
               "and valleys, one lap is one cycle of the wave, and the height along the way is what you hear. Smooth "
               "ground is soft and pure, broken ground is bright. Thirteen terrains that blend into each other, an "
               "orbit you place with a finger and then resize, stretch, spin and fold into petals, wind that carries "
               "it across the map, two readers for stereo, a detuned twin, a filter, two envelopes, an LFO, chorus, "
               "delay and reverb. The map shows the orbit and the wave it makes while you play. Up to eight voices, "
               "40 programs.")
root = pathlib.Path(__file__).resolve().parents[1]

TERRAINS = ["Dunes", "Hills", "Ridge", "Terraces", "Canyon", "Crater", "Peaks", "Badlands", "Glacier", "Honeycomb",
            "Fjord", "Massif", "Greasy"]
FTYPES = ["Low 12", "Low 24", "Band", "High"]
LSHAPES = ["Sine", "Triangle", "Saw", "Square", "Steps", "Drift"]
SYNC = ["Free", "8 Bars", "4 Bars", "2 Bars", "1 Bar", "1/2", "1/4", "1/8", "1/16"]
DIVS = ["1/16", "1/8 T", "1/8", "1/8 D", "1/4", "1/4 D", "1/2"]
VOICES = ["Mono", "Legato", "4", "6", "8"]
STARTS = ["Same Place", "Anywhere"]

pages = {}      # page -> list of columns, each (caption, [parameter indices])
params = []     # (id, name, default, lo, hi, unit, kind, choices, decimals)


def page(label):
    global cols
    cols = pages.setdefault(label, [])


def col(caption):
    global slots
    slots = []
    cols.append((caption, slots))


def add(id, name, val, lo=0, hi=100, unit="%", kind="float", choices=None, dec=0):
    slots.append(len(params))
    params.append((id, name, val, lo, hi, unit, kind, choices, dec))


def again(id):
    """the same parameter in a second place"""
    slots.append(next(i for i, p in enumerate(params) if p[0] == id))


def choice(id, name, opts, index=0):
    add(id, name, index, 0, len(opts) - 1, "", "choice", opts)


def whole(id, name, val, lo, hi, unit=""):
    add(id, name, val, lo, hi, unit, "int")


def adsr(pre, name, a, d, s, r):
    add(pre + "atk", name + " Attack", a, 1, 8000, "ms", "log")
    add(pre + "dec", name + " Decay", d, 5, 10000, "ms", "log")
    add(pre + "sus", name + " Sustain", s)
    add(pre + "rel", name + " Release", r, 5, 12000, "ms", "log")


# Parameter 0 is the master volume: the MPC nudges parameter 0 on every load. It is drawn on MAP (OUT) and FX (TONE).
page("MAP")
col("OUT")
add("volume", "Volume", -8, -40, 6, "dB", dec=1)
out = slots

col("ORBIT")
add("size", "Size", 38)                              # how wide the lap is: wider = brighter
add("spin", "Spin", 0, 0, 360, "deg")                # the orbit turned on the map
add("x", "X", 31)                                    # where the orbit sits (also the pad on the map)
add("y", "Y", 64)
col("LAND")
choice("terra", "Terrain A", TERRAINS, 1)
choice("terrb", "Terrain B", TERRAINS, 8)
add("morph", "Morph", 0)                             # A blends into B
add("rough", "Rough", 62)                            # how much fine detail the ground has
slots = out
add("cutoff", "Cutoff", 20000, 40, 20000, "Hz", "log")
add("drift", "Drift", 14)                            # wind: the orbit travels across the map
add("rmix", "Reverb", 22)
# on screen OUT is the last column, with Volume at the bottom
pages["MAP"] = pages["MAP"][1:] + [("OUT", out[1:] + out[:1])]

page("PATH")
col("SHAPE")
add("stretch", "Stretch", 0, -100, 100)              # circle -> ellipse, wide or tall
whole("petals", "Petals", 3, 2, 8)                   # how many loops are folded into a lap
add("petaldepth", "Petal Depth", 0, -100, 100)       # how deep: + loops inward, - loops outward
add("stereo", "Stereo", 45)                          # how far apart the left and right readers walk
col("MOTION")
again("drift")
add("heading", "Heading", 35, 0, 360, "deg")         # which way the wind blows
add("spinrate", "Spin Rate", 0, -100, 100)           # the orbit keeps turning
add("wander", "Wander", 12)                          # every voice strays a little on its own
col("BODY")
add("twin", "Twin", 0)                               # a second, detuned walker on the same path
add("sub", "Sub", 0)                                 # a sine an octave down
add("feedback", "Feedback", 0)                       # the height pushes the walker sideways
add("sizekey", "Key Track", 30)                      # higher keys walk a smaller orbit

page("ENV")
col("LOUDNESS")
adsr("a", "Amp", 4, 700, 85, 450)
col("HIKE ENVELOPE")
adsr("e", "Hike", 2, 900, 30, 600)
col("HIKE MOVES")
add("esize", "Env Size", 30, -100, 100)
add("erough", "Env Rough", 0, -100, 100)
add("emorph", "Env Morph", 0, -100, 100)
add("ecut", "Env Cutoff", 0, -100, 100)
col("TOUCH")
add("vellevel", "Vel Level", 45)
add("velsize", "Vel Size", 25)
add("presssize", "Press Size", 0)
add("wheelmorph", "Wheel Morph", 0)

page("MOVE")
col("FILTER")
choice("ftype", "Filter Type", FTYPES, 0)
again("cutoff")
add("reso", "Resonance", 8)
add("fkey", "Filter Key", 0)
col("LFO")
add("lrate", "LFO Rate", 0.25, 0.02, 30, "Hz", "log", dec=2)
choice("lshape", "LFO Shape", LSHAPES, 0)
choice("lsync", "LFO Sync", SYNC, 0)
add("lfade", "LFO Fade", 0, 0, 5000, "ms")
col("LFO MOVES")
add("lsize", "LFO Size", 0, -100, 100)
add("ltravel", "LFO Travel", 0, -100, 100)           # the orbit swings to and fro along the Heading
add("lmorph", "LFO Morph", 0, -100, 100)
add("lcut", "LFO Cutoff", 0, -100, 100)
col("VIBRATO")
add("vib", "Vibrato", 0)
add("vrate", "Vibrato Rate", 5.2, 0.1, 20, "Hz", "log", dec=2)
add("vdelay", "Vibrato Delay", 300, 0, 5000, "ms")
add("wheelvib", "Wheel Vibrato", 35)

page("FX")
col("CHORUS")
add("chorus", "Chorus", 18)
add("chrate", "Chorus Rate", 0.45, 0.05, 8, "Hz", "log", dec=2)
add("chdepth", "Chorus Depth", 50)
add("width", "Width", 100, 0, 200)
col("DELAY")
add("dmix", "Delay", 0)
choice("dtime", "Delay Time", DIVS, 3)
add("dfb", "Delay Repeat", 40, 0, 95)
add("dtone", "Delay Tone", 60)
col("REVERB")
again("rmix")
add("rsize", "Reverb Size", 62)
add("rdamp", "Reverb Damp", 45)
add("rmod", "Reverb Mod", 30)
col("TONE")
add("drive", "Drive", 0)
add("low", "Low", 0, -12, 12, "dB", dec=1)
add("high", "High", 0, -12, 12, "dB", dec=1)
again("volume")

page("PLAY")
col("KEYS")
choice("voices", "Voices", VOICES, 3)
add("glide", "Glide", 0, 0, 2000, "ms")
whole("bend", "Bend", 2, 1, 24, "st")
whole("octave", "Octave", 0, -3, 3)
col("FEEL")
add("tune", "Fine Tune", 0, -100, 100, "ct")
add("analog", "Analog", 8)                           # each voice a little out of tune, and slowly moving
add("kenv", "Env Key Follow", 25)                    # higher keys run their envelopes faster
choice("start", "Start", STARTS, 0)                  # every note starts its lap at the same place, or anywhere

# Display parameters, appended after the sound. Not on a Q-Link, not automatable, no value text. The engine sets
# them (Contourz.cpp, show()); nothing in the sound reads them.
DOTS, SCOPE, SCOPE_LEVELS, ALT_LEVELS = 12, 32, 21, 21
page("LIVE")
col("LIVE")
add("hx", "Walker X", 0.5, 0, 1, "")                 # the bright dot that walks the orbit
add("hy", "Walker Y", 0.5, 0, 1, "")
for n in range(1, DOTS + 1):                         # twelve dots that mark out the path
    add("d%02dx" % n, "Path %d X" % n, 0.5, 0, 1, "")
    add("d%02dy" % n, "Path %d Y" % n, 0.5, 0, 1, "")
for n in range(1, SCOPE + 1):                        # one cycle of the wave, 32 columns of SCOPE_LEVELS heights
    add("s%02d" % n, "Wave %d" % n, 0.5, 0, 1, "")
add("alt", "Altitude", 0.5, 0, 1, "")                # the height under the walker, ALT_LEVELS steps
add("mapa", "Map A", 0, 0, 1, "")                    # which terrain picture: 0..12 over 12
add("mapb", "Map B", 0, 0, 1, "")                    # the picture laid over it half clear: 0 = none, 1..13 over 13

ID = {p[0]: i for i, p in enumerate(params)}
SOUND = ID["hx"]         # number of sound parameters (programs set these)
TABS = [("MAP", 0, 0), ("PATH", 1, 0), ("ENV", 2, 0), ("MOVE", 3, 0), ("FX", 4, 0), ("PLAY", 5, 0)]


def generate():
    path = root / "plugin.json"
    p = json.loads(path.read_text())
    p.update(version=VERSION, uid=UID, url="https://greasy.wtf/cratez", description=DESCRIPTION)
    path.write_text(json.dumps(p, indent=2) + "\n")
    enum = ", ".join("k" + a[0] for a in params)
    counts = "constexpr int kSound = k%s, kDots = %d, kScope = %d, kScopeLevels = %d, kAltLevels = %d;" % (
        params[SOUND][0], DOTS, SCOPE, SCOPE_LEVELS, ALT_LEVELS)
    src = ["// Written by tools/panel.py: do not edit. The order and the ids are permanent.", "#pragma once",
           '#include "mpc_plugin.h"', "namespace ct {", "enum Param { " + enum + ", Count };", counts,
           "inline mpc::Param descriptor(int i) {", "    switch (i) {"]
    for i, (id, name, v, lo, hi, u, k, c, dec) in enumerate(params):
        a = '%s,%s,%s,""' % (lo, hi, v)                       # the unit is part of the value's text (unitOf), so no host shows it twice
        if k in ("float", "log"):
            a += ",%d" % dec
        if k == "choice":
            a = "{" + ",".join(json.dumps(t) for t in c) + "}," + str(v)
        src.append('    case %d: return mpc::%sParam("%s","%s",%s);' % (i, k, id, name, a))
    (root / "src/ct_params.h").write_text("\n".join(src + ["    default: return {};", "    }", "}",
        "constexpr const char* unitOf[] = {" + ",".join('"%s"' % p[5] for p in params) + "};", "}"]) + "\n")
    print("panel: %d parameters (%d sound + %d display), %d pages" % (len(params), SOUND, len(params) - SOUND, len(TABS)))


if __name__ == "__main__":
    generate()
