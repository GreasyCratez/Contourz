# GreasyCratez Contourz 0.1.0

![Contourz](docs/screenshots/contourz.png)

Standalone instrument • own skin • standard MIDI • 22 December 2026

A wave terrain synthesizer for Akai MPC standalones. The sound is a walk over a landscape. An **orbit** loops across
a **map** of hills and valleys; one lap of the orbit is one cycle of the wave, and the height along the way is what
you hear. Smooth ground and a small orbit give a soft, pure tone; broken ground and a wide orbit give a bright one.
Move the orbit somewhere else on the map and the same note has a different colour.

The map on the first page is live: drag it to place the orbit, and watch the twelve dots of the orbit, the walker
going round it, how high the walker is, and the wave that one lap makes. There are thirteen terrains, two at a time,
with a Morph between them. The orbit can be resized, stretched into an ellipse, turned, and folded into petals.
Wind (Drift) carries it across the map while you hold a note, so a pad never stands still.

The engine, the terrains, the 40 programs and the panel are our own; wave terrain synthesis itself is an idea from
the late 1970s that few instruments have used.

## Status (honest)

- **0.1.0 is tested on an MPC Key 61** (MPC OS 3.11). No hardware CPU figure is claimed, and no other MPC model has
  been tried.
- **Built and tested on the PC** (2026-12-22): engine probe (A4 plays at 440.000 Hz, also while Spin Rate turns the
  orbit; Size and Rough brighten the sound; Morph 100 is exactly Terrain B; Stereo, Twin, Sub, Feedback and the four
  filter types do what they say; moving the orbit, jumping X / Y, switching terrains and full Drift under a held
  note do not click; every program finite, under full scale, balanced left / right and silent after release; the
  live display's limits; played-again notes do not pop; a random stress run at 44.1 / 48 / 96 kHz with blocks of
  1 to 512), SDK validator 0 errors / 0 warnings, host simulator 19 passed / 0 warnings / 0 failures, preset report
  PASS, logo check PASS, native + arm32 + arm64 builds, previews of the pages looked at.
- **How clean**: every terrain is a sum of at most twelve plain waves (Greasy: 24), and each wave is faded out before the
  overtones it makes would fold back, so there is no oversampling and no table of the whole map. Worst power
  between the harmonics from C5 to G7, wide orbit, every terrain: about -56 dB.
- The 40 programs were written from how the engine works and **levelled by measurement** (-19 dB RMS for a held
  chord; plucked ones are held to the same peak instead). Demo renders: `python tools/build_all.py --wav` writes one WAV per program to `build/demo/`.
- CPU on the PC: four voices on one terrain use about 1.4 to 1.8 % of one core; the heaviest setting tried (eight
  voices, two terrains half blended, Twin, Petals, Feedback, Sub, Low 24 filter, all effects) about 6 %. The MPC's
  processor is several times slower and no hardware figure is claimed. If the CPU meter climbs: lower **Voices**
  (PLAY), turn **Twin** to 0 (it doubles the walkers), or set **Morph** to 0 or 100 (one terrain instead of two).
- Worth knowing on an MPC: the live map (the orbit's dots are 13 small display pads
  under one touch pad, a widget the SDK calls less tested; the plugin moves at most 8 of them per audio block,
  about 30 looks a second, and nothing for 2 seconds after a load), and the skin's film strips, which unpack to
  15.2 MB (the two map pictures are 12 MB of that).

## Pages

| Key | Page | What is on it |
|---|---|---|
| 1 | **MAP** | The live map, altimeter and wave. ORBIT: Size, Spin, X, Y. LAND: Terrain A, Terrain B, Morph, Rough. OUT: Cutoff, Drift, Reverb, Volume |
| 2 | **PATH** | SHAPE: Stretch, Petals, Petal Depth, Stereo. MOTION: Drift, Heading, Spin Rate, Wander. BODY: Twin, Sub, Feedback, Key Track (higher keys walk a smaller orbit) |
| 3 | **ENV** | LOUDNESS: Attack, Decay, Sustain, Release. HIKE ENVELOPE: the same, for the orbit. HIKE MOVES: how far it moves Size, Rough, Morph, Cutoff. TOUCH: Vel Level, Vel Size, Press Size, Wheel Morph |
| 4 | **MOVE** | FILTER: Type (Low 12, Low 24, Band, High), Cutoff, Resonance, Key Follow. LFO: Rate, Shape, Sync (to the MPC's tempo), Fade. LFO MOVES: Size, Travel, Morph, Cutoff. VIBRATO: Depth, Rate, Delay, Wheel Vib |
| 5 | **FX** | Chorus, delay (in time with the MPC), reverb, Drive, Low, High, Volume |
| 6 | **PLAY** | Voices (Mono, Legato, 4, 6, 8), Glide, Bend, Octave; Fine Tune, Analog, Env Keys, Start; two short notes on how it works |

Every page is laid out in vertical columns of four for the Q-Links.

The terrains: Dunes, Hills, Ridge, Terraces, Canyon, Crater, Peaks, Badlands, Glacier, Honeycomb, Fjord, Massif, and
Greasy: the chrome Greasy.wtf artwork as ground, where the lettering and the crate are the hills.
Dunes and Hills are the softest; Ridge, Canyon and Peaks the brightest; Crater and Glacier ring like glass and bells.

## Playing it

- **Size is the brightness.** A tiny orbit barely leaves its spot: nearly a sine. A wide one crosses many hills in
  one lap. The **hike envelope** to Size does what a filter envelope does on other synths: a fast decay is a pluck.
- **X and Y are the colour.** Hold a chord and drag the map. The level is kept even, so you hear the tone change.
- **Rough** fades the fine detail of the ground in. Low is round; from half way up it starts to favour the detail.
- **Morph** blends Terrain A into Terrain B. The wheel, the hike envelope and the LFO can all move it.
- **Stretch, Spin and Petals** change which hills one lap crosses. Spin matters most on ground that runs one way
  (Ridge, Fjord, Canyon): across it is bright, along it is soft.
- **Drift and Heading**: wind that carries the orbit across the map while notes sound. A little keeps a pad alive.
  **Travel** (LFO MOVES) walks the orbit back and forth along the Heading instead; with Steps and Sync it is a
  rhythm of colours.
- **Twin** adds a second, slightly detuned walker going the other way round, spread left and right.
- **Feedback** lets the height push the walker sideways: more bite, most on rough ground. It stops short of noise.
- **Spin Rate** turns the orbit slowly while it plays: a slow beating that no chorus makes.
- The **filter** is there when you want one. Wide open (Low 12 or Low 24 at 20 kHz) it is switched out.

## Not in this version

No MPE, no drawing an orbit freehand (the finger places it; its shape
comes from the knobs), no loading your own pictures as terrains, no arpeggiator, no desktop (MPC software) layout
(the desktop shows the touch pages side by side), no BENT page, no hardware-controller CC map. The altimeter shows
how high the walker is within the lap it is walking, not against the whole map.

## Install

Copy the folder `GreasyCratez - VST - Contourz` into a `VST2 Plugins` folder on a drive of your MPC. The MPC needs
MPC OS 3.10.1 or later, and External plugins switched on: Preferences → Enhancements (Beta) → Enable Enhancements and
External Plugin Support. It is an instrument, so it does not run on the MPC Sample.

## Building

`python tools/build_all.py` from this folder (inside the MPC Plugin SDK at `plugins/Contourz`): terrain tables,
parameter contract, factory bank, engine probe, native build, skin, logo check, tile, arm32 + arm64, host simulator,
preset report, previews, zip. The panel plates in `tools/chassis/` are baked art: `python tools/panel_paint.py`, then
`blender -b -P tools/render_plates.py -- --all` (Blender 5.x); the normal build never runs Blender.

All DSP is our own; no code, tables or samples from anyone else (see `docs/DESIGN.md` for what was read).

## Changes

- **0.1.0** (2026-12-22): first public release.

## Contact

Found a bug? Open an issue here with the plugin version, your MPC model and MPC OS version.
Anything else: [support@greasy.wtf](mailto:support@greasy.wtf). New releases and announcements:
[Discord](https://greasy.wtf/discord). Made something with it? We love being tagged:
[X @GreasyCratez](https://x.com/GreasyCratez) · [Instagram @greasy.wtf](https://instagram.com/greasy.wtf) ·
[Reddit u/GreasyCratez](https://www.reddit.com/user/GreasyCratez/),
or post it in #show-and-tell on [Discord](https://greasy.wtf/discord).
All GreasyCratez plugins: [greasy.wtf/cratez](https://greasy.wtf/cratez).

## Licence

MIT, Copyright (c) 2026 GreasyCratez. Fonts: Barlow Semi Condensed and Titillium Web (SIL Open Font License, see
`tools/fonts/`).
