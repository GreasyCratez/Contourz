"""panel_geom.py - where everything sits on Contourz's six pages, in final screen pixels (1280 x 628).

The print painter (panel_paint.py), the Blender bake (render_plates.py) and the skin (make_skin.py) all read this one
file, so the art, the hardware and the touch areas cannot drift apart. It needs only panel.py (the parameter contract).

The bake's camera is orthographic and tilted TILT degrees, so a rectangle on the panel stays a rectangle on the screen
and a point of the panel's top lands exactly where it is written here. Only things that stand up shift upwards, by
height * sin(TILT) * PPU pixels (a knob's cap: about 9 px).

The instrument: a cream enamel panel with dark ink print between two walnut cheeks, petrol-teal knobs, dark glass.
Every Q-Link column is a printed frame with a title tab; in it up to four cells, each a knob on the left, its name in
print and its live value in a small dark glass. MAP adds the live block on the left: the terrain as a contour map
with the orbit walking over it, an altimeter, and one cycle of the wave under it.
Same route as Strataz (handbook references/synth-panel.md).
"""
import math
import os

import panel

W, H = 1280, 628
PPU = 100.0
TILT = 15.0
CT = math.cos(math.radians(TILT))    # a circle on the panel is this much flatter on the screen
PANEL_Z = 0.42                    # top of the panel over the chassis
CHEEK = 36                        # each wooden cheek, in screen pixels
KNOB = (0.33, 0.37)               # skirt radius and height, in units (1 unit = PPU pixels)
CAP = 0.56                        # the cap's radius, in skirt radii
SWEEP = 270.0                     # a knob's travel in degrees, centred on 12 o'clock

HEADER_Y = 32                     # centre line of the header print
COL_TOP, COL_BOT = 64, 620        # a column's printed frame
TAB_H = 26                        # its title tab
ROW0, PITCH, CELL_H = 98, 129, 124
WIN_H = 42                        # a read-out's glass

# ---- the colours every tool shares (RGB) -----------------------------------------------------------------------------
CREAM = (247, 241, 223)           # the enamel as painted; the bake lands near 232 224 206
INK = (36, 38, 38)                # print
SOFT = (88, 86, 80)               # notes, the page's description
RULE = (150, 143, 128)            # frames' thin lines, small scale marks
TAB = (28, 72, 76)                # a column's title tab: dark teal ink
TAB_TEXT = (247, 241, 226)
TEAL = (38, 112, 116)             # the knobs
CORAL = (222, 110, 74)            # the walker, the focus outline: used sparingly
CORAL_INK = (204, 92, 58)         # the same as a print: the bipolar zeros, the dot in the header
WARM = (250, 240, 220)            # live text on dark glass
DOT = (246, 238, 220)             # the orbit's dots


def columns_x(page):
    """(x of the first column, column width, gap)."""
    return (470, 250, 8) if page == "MAP" else (44, 292, 8)


def cell_rect(page, c, r):
    x0, w, gap = columns_x(page)
    x = x0 + (w + gap) * c
    return (x + 5, ROW0 + PITCH * r, x + w - 5, ROW0 + PITCH * r + CELL_H)


def parts(cell):
    """Where a cell's parts are: knob centre on the panel, the name's left-middle point, the read-out's glass."""
    x0, y0, x1, y1 = cell
    return dict(knob=(x0 + 50, y0 + 66), name=(x0 + 104, y0 + 36), window=(x0 + 100, y0 + 56, x1 - 9, y0 + 56 + WIN_H))


# ---- MAP's left side: the live block ---------------------------------------------------------------------------------
MAP_FRAME = (44, COL_TOP, 462, COL_BOT)
MAP_GLASS = (58, 96, 448, 436)            # 390 x 340: the map and, at its right, the altimeter
MAP_N = 336                               # the map picture, square
MAP_XY = (60, 98)                         # its top left; the XY pads cover exactly this square
ALT_X, ALT_W = 400, 44                    # the altimeter's strip in the glass (as tall as the map)
ALT_BAR = (12, 14)                        # the tinted scale in it: x offset, width
ALT_PAD = 16                              # the scale stops this far short of the strip's top and bottom
WAVE_GLASS = (58, 448, 448, 548)          # 390 x 100: one cycle of the wave
SCOPE_X, SCOPE_Y = 61, 452                # 32 columns of 12 px
SCOPE_W, SCOPE_H = 12, 92
LEGEND = (62, 574, 27, ["One lap of the orbit is one cycle of the wave.", "Drag the map to move the orbit."])


def glasses(page):
    return [MAP_GLASS, WAVE_GLASS] if page == "MAP" else []


# ---- what is on each page -------------------------------------------------------------------------------------------
PAGES = [t[0] for t in panel.TABS]
SUBTITLE = {
    "MAP": "wave terrain synthesizer",
    "PATH": "the shape of the orbit and what carries it",
    "ENV": "loudness, and the hike envelope that moves the orbit",
    "MOVE": "filter, LFO and vibrato",
    "FX": "chorus, delay, reverb",
    "PLAY": "voices and feel",
}
# Notes: (column, title, paragraphs). They fill the columns a page does not use; panel_paint breaks the lines.
NOTES = {
    "PATH": [(3, "THE ORBIT", ["One lap of the orbit is one cycle of the wave. A wider lap crosses more ground: brighter.",
                               "Stretch and Spin change which hills it crosses. Petals fold extra loops into the lap.",
                               "Drift is wind: it carries the orbit across the map, so a held note keeps changing."])],
    "PLAY": [(2, "START HERE", ["Hold a chord and drag the map. Turn Size for brightness, Rough for detail, Morph to blend Terrain A into B.",
                                "The dots are the orbit. The bright one walks it; the strip under the map is the wave it makes."]),
             (3, "TRY THIS", ["Fjord with Spin: bright one way, soft the other.", "Twin and a little Drift for wide pads.",
                              "Feedback for growl.", "Hike envelope to Size: a pluck with no filter."])],
}
NOTE_SIZE, NOTE_PITCH, NOTE_GAP = 23, 30, 17

# A cell's printed name drops its column's own word. PREFIX is tried in order; NAMES overrides by parameter id.
PREFIX = ("Amp ", "Hike ", "Env ", "LFO ", "Filter ", "Vibrato ", "Chorus ", "Delay ", "Reverb ")
NAMES = {"fkey": "KEY FOLLOW", "kenv": "ENV KEYS", "wheelvib": "WHEEL VIB", "petaldepth": "PETAL DEPTH", "tune": "FINE TUNE"}
OWN = {"Vibrato": "DEPTH", "Chorus": "AMOUNT", "Delay": "AMOUNT", "Reverb": "AMOUNT"}     # a column's own amount
ICONS = {"ftype": "ftype", "lshape": "lshape"}


def short(i, caption=""):
    pid, name = panel.params[i][:2]
    if pid in NAMES:
        return NAMES[pid]
    if name.upper() == caption and name in OWN:
        return OWN[name]
    for pre in PREFIX:
        if name.startswith(pre) and len(name) > len(pre):
            name = name[len(pre):]
            break
    return name.upper()


def columns(page):
    """[(caption, frame rectangle, [(parameter index, cell rectangle)])] for a page's Q-Link columns."""
    x0, w, gap = columns_x(page)
    out = []
    for c, (caption, ids) in enumerate(panel.pages[page]):
        x = x0 + (w + gap) * c
        out.append((caption, (x, COL_TOP, x + w, COL_BOT), [(i, cell_rect(page, c, r)) for r, i in enumerate(ids)]))
    return out


def cells(page):
    """Every knob cell of a page: (parameter index, cell rectangle, printed name)."""
    return [(i, q, short(i, caption)) for caption, _, col in columns(page) for i, q in col]


def notes(page):
    """(frame rectangle, title, x, first line's centre y, text width, paragraphs) for each block of notes."""
    x0, w, gap = columns_x(page)
    out = []
    for c, title, paragraphs in NOTES.get(page, []):
        assert c >= len(panel.pages[page]), "notes go in a spare column"
        x = x0 + (w + gap) * c
        out.append(((x, COL_TOP, x + w, COL_BOT), title, x + 18, COL_TOP + 62, w - 34, paragraphs))
    return out


def plate(page, kind="plate"):
    return "%s_%s.png" % (kind, page.lower())


CHASSIS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "chassis")
