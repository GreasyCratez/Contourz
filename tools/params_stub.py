"""A stand-in for build/params.json, written from tools/panel.py alone, so the skin can be drawn before the engine
compiles.

    python tools/params_stub.py            writes build/params_stub.json

The real file comes from  python <sdk>/tools/build.py . --target native  and is what tools/build_all.py uses.
The value texts here are a guess at what the engine will show (Contourz.cpp is the authority). The unit is in the
text and the unit field is empty: the MPC's value label shows the text alone.
"""
import json
import math
import pathlib

import panel

root = pathlib.Path(__file__).resolve().parents[1]
SIGNED = {"octave", "spinrate", "stretch", "petaldepth"}


def shown(id, v, unit, kind, choices, dec):
    if kind == "choice":
        return choices[int(v)]
    if id == "cutoff" and v >= 20000:
        return "Open"
    if id in SIGNED:
        return "%+d" % v if v else "0"
    return ("%.*f" % (dec, v) if kind in ("float", "log") else "%d" % v) + (" " + unit if unit else "")


out = []
for i, (id, name, v, lo, hi, unit, kind, choices, dec) in enumerate(panel.params):
    norm = math.log(v / lo) / math.log(hi / lo) if kind == "log" else (v - lo) / float(hi - lo)
    live = i >= panel.SOUND
    text = "" if live else shown(id, v, unit, kind, choices, dec)
    out.append(dict(index=i, id=None, name=name, label="", display=text, default=round(norm, 6),
                    automatable=not live, kind="float" if kind == "log" else kind, choices=choices or []))
(root / "build").mkdir(exist_ok=True)
(root / "build/params_stub.json").write_text(json.dumps(dict(name="Contourz", vendor="GreasyCratez", params=out), indent=1) + "\n")
print("params_stub: %d parameters" % len(out))
