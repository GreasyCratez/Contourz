// Contourz engine: wave terrain voices, envelopes, LFOs, the filter and the effects. No allocation, locks, files or
// logging anywhere in here; buffers are members sized in the constructor and the tables are built once, before any
// audio runs. Original code (MIT).
//
// How a voice works.
//   A TERRAIN is a landscape z(x, y) that repeats in both directions (walk off one edge of the map and you come back
//   in on the other). An ORBIT is a closed path on it. The voice walks one lap of the orbit for every cycle of the
//   note, and the height under its feet is the sound.
//
//   Every terrain is a short sum of plane waves, z = sum of a * cos(2 pi (kx x + ky y + p)) with whole kx, ky
//   (src/ct_terrains.h, written by tools/terrains.py). That is what keeps this clean and cheap:
//     - no 2D table: one sine look-up a wave, at the phase kx x + ky y;
//     - exact band limiting: a wave with spatial frequency |k| walked on an orbit of radius r gives harmonics up to
//       about 2 pi |k| r, so each wave is faded out, per voice, before its harmonics would pass half the sample rate.
//       High notes lose the finest detail of the ground first, the way a mip-mapped texture does, and nothing folds
//       back;
//     - ROUGH is the same idea as a knob: it fades the waves in from the longest to the shortest;
//     - two terrains MORPH by cross-fading their waves, which is a true blend of the two landscapes;
//     - moving the orbit (X, Y, Drift, Wander, the LFO) only turns the phases of the waves, so it never clicks;
//     - STEREO: the left and right ear walk the same orbit a short distance apart. A wave's phase differs between
//       them by k . distance, so the sine and cosine of one look-up give both ears.
//   The orbit is an ellipse (Size, Stretch, Spin) with an optional second circle rolled round it (Petals), all sums
//   of sines of the lap angle, so the walk is smooth. A small orbit on any ground is nearly a pure sine; a level
//   compensation keeps it audible, so Size works like the cutoff of a filter that is not there.
//   TWIN is a second walker on the same path, a few cents away, mirrored left to right. FEEDBACK lets the height push
//   the walker sideways. SUB is a sine an octave down. Then a DC blocker, a state-variable filter, the amp envelope.
#pragma once
#include "ct_params.h"
#include "ct_terrains.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace ct {
constexpr int TICK = 64, MAXV = 8, MAXC = 2 * NC, SIN_N = 2048, J0_N = 400;
constexpr float kPi = 3.14159265358979f, kTwoPi = 6.28318530717959f;
typedef std::array<float, Count> Patch;

inline float clampf(float x, float lo, float hi) { return x < hi ? (x > lo ? x : lo) : hi; } // NaN comes out as hi
inline float sat(float x) { return clampf(x, 0.0f, 1.0f); }
inline float lerp(float a, float b, float t) { return a + t * (b - a); }
inline float softClip(float x) {
    x = clampf(x, -1.5f, 1.5f);
    return x - (4.0f / 27.0f) * x * x * x; // reaches 1.0 at 1.5, slope 1 at 0
}
inline float fastSin(float phase01) { // sin(2 pi phase), parabolic, within about 0.1 %
    float x = phase01 - std::floor(phase01);
    x = 2.0f * x - 1.0f;
    float y = 4.0f * x * (1.0f - std::fabs(x));
    return -(0.225f * (y * std::fabs(y) - y) + y);
}
inline uint32_t hash32(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x;
}
inline float hashBi(uint32_t x) { return float(hash32(x) >> 8) * (2.0f / 16777216.0f) - 1.0f; }   // -1..1
inline float envCoef(float ms, float sr) { return 1.0f - std::exp(-float(TICK) / (sr * 0.001f * ms * 0.35f)); }
inline float frac(float x) { return x - std::floor(x); }
// a turn (any real number of turns) as a 32-bit phase: the whole range is one turn, so adding wraps by itself
inline uint32_t turn32(float t) {
    t = frac(t);
    return uint32_t(t * 4294967296.0f);        // t < 1, so this is below 2^32
}

// One turn of sine and cosine side by side, and the Bessel function J0 (how much of a wave is left as a steady
// offset when it is walked on a circle: what is left over is the sound).
struct Tables {
    float sc[(SIN_N + 2) * 2], j0[J0_N + 2];
    Tables() {
        const double pi = 3.14159265358979323846;
        for (int i = 0; i <= SIN_N + 1; i++) {
            sc[2 * i] = float(std::sin(2 * pi * i / SIN_N));
            sc[2 * i + 1] = float(std::cos(2 * pi * i / SIN_N));
        }
        for (int i = 0; i <= J0_N + 1; i++) {
            double x = i * 0.1, s = 0;
            for (int m = 0; m < 96; m++) s += std::cos(x * std::sin(pi * (m + 0.5) / 96));
            j0[i] = float(s / 96);
        }
    }
};
inline const Tables& tables() { static const Tables t; return t; }
inline void sinCos(const float* T, uint32_t ph, float& s, float& c) {
    const float* p = T + 2 * (ph >> 21);
    float f = float(ph & 0x1FFFFFu) * (1.0f / 2097152.0f);
    s = p[0] + f * (p[2] - p[0]);
    c = p[1] + f * (p[3] - p[1]);
}
inline float j0At(float x) {
    x = std::fabs(x) * 10.0f;
    if (x >= J0_N) return 0.0f;
    int i = int(x);
    const float* J = tables().j0;
    return J[i] + (x - i) * (J[i + 1] - J[i]);
}

struct Env { float atk, dec, sus, rel; };
struct Lfo { float inc; float fadeTicks; };

// Everything the voices need, worked out from the parameters once a block.
struct Ctl {
    float sr = 44100;
    float size = 0.4f, spin = 0, x = 0.3f, y = 0.6f, morph = 0, rough = 0.6f;
    int ta = 0, tb = 1;
    float stretch = 0, petalDepth = 0, stereo = 0.45f;
    int petals = 3;
    float headC = 1, headS = 0, wander = 0;
    float twin = 0, sub = 0, feedback = 0, sizeKey = 0.3f;
    Env a{}, e{};
    float esize = 0, erough = 0, emorph = 0, ecut = 0, velLevel = 0.4f, velSize = 0, pressSize = 0, wheelMorph = 0;
    int ftype = 0;
    float cutoff = 20000, reso = 0, fkey = 0;
    float lfadeTicks = 0, lsize = 0, ltravel = 0, lmorph = 0, lcut = 0;
    float vib = 0, wheelVib = 0;
    Lfo vlfo{};
    int limit = 6; bool mono = false, legato = false, startFree = false;
    float octave = 0, glide = 0, bendRange = 2, fine = 0, analog = 0, kenv = 0;
    // moved by the plugin as time passes, the same for every voice
    float glfo = 0;                          // the LFO, -1..1
    float driftX = 0, driftY = 0;            // how far the wind has carried the orbit, in maps
    float spinAcc = 0, spinHz = 0;           // the turn Spin Rate has added, and its speed in turns a second
};
struct Controls { float bend = 0, wheel = 0, pressure = 0; bool pedal = false; };

// A free-running LFO shared by all voices, stepped once a chunk.
struct FreeLfo {
    float phase = 0, a = 0, b = 0;
    uint32_t n = 1;
    float step(float inc, int shape) {
        phase += inc;
        if (phase >= 1) { phase -= std::floor(phase); a = b; b = hashBi(n++ * 2654435761u); }
        float p = phase;
        switch (shape) {
        case 0: return fastSin(p);
        case 1: return p < 0.25f ? 4 * p : p < 0.75f ? 2 - 4 * p : 4 * p - 4;
        case 2: return 1 - 2 * p;
        case 3: return p < 0.5f ? 1.0f : -1.0f;
        case 4: return b;
        default: return lerp(a, b, p * p * (3 - 2 * p));
        }
    }
};

// What moves a voice's orbit at one moment.
struct Mods { float he = 0, lfo = 0, wheel = 0, pressure = 0, vel = 0.7f, pitch = 60, hz = 261.6f; };

struct Voice {
    int index = 0, note = -1, ch = 0;
    float vel = 0, pitch = 60, target = 60, glideCoef = 1;
    float aLv = 0, eLv = 0;
    int aSt = 0, eSt = 0;                             // 0 idle, 1 attack, 2 decay / sustain, 3 release
    bool down = false, releasing = false, held = false, fresh = true;
    unsigned stamp = 0;
    int left = 0, age = 0;
    uint32_t rng = 1;
    float lfoPhase = 0, driftTo = 0, driftNow = 0, detune = 0;
    float wanX = 0, wanY = 0, wanToX = 0, wanToY = 0;

    // the walk
    uint32_t th[2] = {0, 0}, inc[2] = {0, 0}, subPh = 0, subInc = 0;
    float co[8] = {0}, coTo[8] = {0}, dco[8] = {0};  // x = co0 cos + co1 sin + co2 cos' + co3 sin', y = co4..7 the same
    int petalM = 0;                                   // the second circle turns this many times a lap (0 = none)
    float cx = 0.3f, cy = 0.6f;                       // where the orbit's centre is now, 0..1 on the map
    float fbNow = 0, fbTo = 0, fbs[2] = {0, 0}, fbp[2] = {0, 0}, kEff = 1, fbRoom = 1;
    float orbNow[2] = {1, 0}, orbTo[2] = {1, 0};
    // the waves under it
    int id[MAXC];                                     // which wave is in each slot (terrain * NC + wave), -1 = none
    int32_t kx[MAXC], ky[MAXC];
    float kmag[MAXC], klog[MAXC], amp[MAXC], poff[MAXC];
    uint32_t phi[MAXC], phiTo[MAXC];
    int32_t dphi[MAXC];
    float gm[MAXC], gs[MAXC], gmTo[MAXC], gsTo[MAXC], dgm[MAXC], dgs[MAXC];
    int act[MAXC], nAct = 0;
    float morphNow = 0;                               // for the display
    // after the walk
    float dcL = 0, dcR = 0, ic[2][2][2] = {{{0}}};
    float gNow = 0, gTo = 0, kq = 1; bool filt = false, wasOpen = true, wasFilt = false; int ftype = 0;
    float ampNow = 0, ampTo = 0, subNow = 0, subTo = 0, level = 0;

    Voice() { clearWaves(); }
    void clearWaves() {
        for (int j = 0; j < MAXC; j++) {
            id[j] = -1; kx[j] = ky[j] = 0; kmag[j] = klog[j] = amp[j] = poff[j] = 0; phi[j] = phiTo[j] = 0; dphi[j] = 0;
            gm[j] = gs[j] = gmTo[j] = gsTo[j] = dgm[j] = dgs[j] = 0;
        }
        nAct = 0;
    }
    bool active() const { return aSt != 0; }
    bool sounding() const { return active() || left > 0; }
    void kill() {
        aSt = eSt = 0; aLv = eLv = 0; ampNow = ampTo = subNow = subTo = 0;
        level = 0; note = -1; down = releasing = held = false; left = 0; fresh = true;
    }
    void off(bool pedal) {
        down = false;
        if (pedal) { held = true; return; }
        held = false;
        if (aSt) aSt = 3;
        if (eSt) eSt = 3;
        releasing = true;
    }
    float rnd() { rng = rng * 1664525u + 1013904223u; return float(rng >> 8) * (1.0f / 16777216.0f); }   // 0..1
    void start(const Ctl& c, int nn, int channel, int velocity, unsigned seq, float from, bool tie) {
        bool was = active();
        note = nn; ch = channel; stamp = seq; down = true; held = false; releasing = false;
        target = float(nn);
        if (from >= 0 && c.glide > 0) {
            pitch = from;
            glideCoef = 1.0f - std::exp(-float(TICK) / (c.sr * 0.001f * c.glide * 0.33f));
        } else { pitch = target; glideCoef = 1; }
        if (tie) return;                                   // legato: the envelopes carry on, only the pitch moves
        vel = velocity / 127.0f;
        if (!was) {
            rng = hash32(seq * 2246822519u + uint32_t(nn)) | 1u;
            th[0] = c.startFree ? uint32_t(rnd() * 4294967040.0f) : 0u;
            th[1] = uint32_t(rnd() * 4294967040.0f);
            subPh = 0; age = 0; lfoPhase = 0; left = 0; fresh = true;
            aLv = eLv = 0; driftNow = driftTo = 0; detune = 2 * rnd() - 1;
            wanX = wanToX = 2 * rnd() - 1; wanY = wanToY = 2 * rnd() - 1;
            fbs[0] = fbs[1] = fbp[0] = fbp[1] = 0; dcL = dcR = 0;
            std::memset(ic, 0, sizeof(ic));
            clearWaves();
        }
        aSt = 1; eSt = 1;
    }
    static float envStep(float& lv, int& st, const Env& e, float speed) {
        if (st == 1) { lv += std::min(1.0f, e.atk * speed) * (1.3f - lv); if (lv >= 1) { lv = 1; st = 2; } }
        else if (st == 2) lv += std::min(1.0f, e.dec * speed) * (e.sus - lv);
        else if (st == 3) { lv += std::min(1.0f, e.rel * speed) * (0 - lv); if (lv < 1e-4f) { lv = 0; st = 0; } }
        return lv;
    }

    // ---- where the orbit and its waves should be a tick from now ---------------------------------------------
    // snap: jump there (a new note, or the display's stand-in voice) instead of gliding.
    void aim(const Ctl& c, const Mods& m, bool snap) {
        const float* T = tables().sc;
        // the orbit: an ellipse of radius r, squeezed by Stretch, with a second circle rolled round it, turned by Spin
        float sz = sat(c.size + c.esize * m.he + 0.5f * c.velSize * (m.vel - 0.7f) + 0.5f * c.lsize * m.lfo + 0.5f * c.pressSize * m.pressure);
        float r = 0.6f * sz * std::sqrt(sz) * std::exp2(-c.sizeKey * clampf((m.pitch - 60.0f) * (1.0f / 12.0f), -3.0f, 4.0f));
        r = std::min(r, 0.8f);
        float ax = r * (1 - 0.85f * std::max(0.0f, -c.stretch)), by = r * (1 - 0.85f * std::max(0.0f, c.stretch));
        float rl = 0.5f * r * std::fabs(c.petalDepth);
        petalM = rl > 0 ? (c.petalDepth >= 0 ? c.petals + 1 : -(c.petals - 1)) : 0;
        float sn, cs;
        sinCos(T, turn32(c.spin + c.spinAcc), sn, cs);
        const float to[8] = {ax * cs, -by * sn, rl * cs, -rl * sn, ax * sn, by * cs, rl * sn, rl * cs};
        for (int k = 0; k < 8; k++) coTo[k] = to[k];
        // its centre, on a map that wraps, never moving more than a fiftieth of the map a tick
        float tx = c.x + c.driftX + 0.12f * c.wander * wanX + 0.25f * c.ltravel * m.lfo * c.headC;
        float ty = c.y + c.driftY + 0.12f * c.wander * wanY + 0.25f * c.ltravel * m.lfo * c.headS;
        if (snap) { cx = frac(tx); cy = frac(ty); }
        else {
            float d = tx - cx; d -= std::floor(d + 0.5f); cx = frac(cx + clampf(d, -0.02f, 0.02f));
            d = ty - cy; d -= std::floor(d + 0.5f); cy = frac(cy + clampf(d, -0.02f, 0.02f));
        }
        // the ground: two terrains blended, detail faded in by Rough, and each wave faded out before it would alias
        float mo = c.ta == c.tb ? 0.0f : sat(c.morph + c.emorph * m.he + 0.5f * c.lmorph * m.lfo + c.wheelMorph * m.wheel);
        morphNow = mo;
        float ro = sat(c.rough + c.erough * m.he);
        // Rough: up to 60 % it opens a low-pass over the map's detail, from 50 % up it tilts the ground towards fine detail
        float kc = 0.8f * std::exp2(4.3219f * std::min(1.0f, ro * (1.0f / 0.6f))), kc4 = 1.0f / (kc * kc * kc * kc);
        float tilt = 1.4f * std::max(0.0f, ro - 0.5f);
        float top = 0.45f * c.sr / std::max(20.0f, m.hz), wide = 1.0f + 1.5f * c.feedback;
        float sx = 0.026f * c.stereo, sy = 0.019f * c.stereo;          // the two ears are at most a thirtieth of the map apart
        float power = 0, kSum = 0;
        nAct = 0;
        for (int j = 0; j < MAXC; j++) {
            bool second = j >= NC;
            int t = second ? c.tb : c.ta, want = t * NC + (second ? j - NC : j);
            const Wave& w = kTerrain[t][want - t * NC];
            float share = second ? mo : 1.0f - mo;
            if (w.a <= 0 || share <= 0.0005f) want = -1;
            bool fadingOut = false;
            if (want != id[j]) {
                if (!snap && id[j] >= 0 && (gm[j] != 0 || gs[j] != 0)) fadingOut = true;    // let the old wave go first
                else {
                    id[j] = want;
                    if (want >= 0) {
                        kx[j] = w.kx; ky[j] = w.ky; amp[j] = w.a; poff[j] = w.p + 0.25f;    // a quarter turn: sine look-up, cosine wave
                        kmag[j] = std::sqrt(float(w.kx * w.kx + w.ky * w.ky));
                        klog[j] = std::log2(kmag[j]);
                    }
                    gm[j] = gs[j] = 0;
                    phi[j] = turn32(float(kx[j]) * cx + float(ky[j]) * cy + poff[j]);
                    dphi[j] = 0;
                }
            }
            if (id[j] < 0) { gmTo[j] = gsTo[j] = dgm[j] = dgs[j] = 0; continue; }
            phiTo[j] = turn32(float(kx[j]) * cx + float(ky[j]) * cy + poff[j]);
            if (snap) { phi[j] = phiTo[j]; dphi[j] = 0; }
            else dphi[j] = int32_t(phiTo[j] - phi[j]) / TICK;
            float g = 0;
            if (!fadingOut) {
                float fx = float(kx[j]), fy = float(ky[j]);
                float ie = kTwoPi * std::sqrt((fx * to[0] + fy * to[4]) * (fx * to[0] + fy * to[4]) + (fx * to[1] + fy * to[5]) * (fx * to[1] + fy * to[5]));
                float il = kTwoPi * rl * kmag[j];
                float highest = (ie + (petalM ? std::abs(petalM) * (il + 1.5f) : 0.0f) + 2.5f) * wide;
                float u = sat((highest - 0.70f * top) / (0.25f * top));
                float k4 = kmag[j] * kmag[j]; k4 *= k4;
                g = amp[j] * share * (1.0f - u * u * (3 - 2 * u)) / (1.0f + k4 * kc4);
                if (tilt > 0) g *= std::exp2(tilt * klog[j]);
                float a = j0At(ie), b = j0At(il);
                power += 0.5f * g * g * (1.0f - a * a * b * b);
                kSum += g * std::abs(fx);
                float ds, dc;
                sinCos(T, turn32(0.5f * (fx * sx + fy * sy)), ds, dc);
                gmTo[j] = g * dc; gsTo[j] = g * ds;
            } else gmTo[j] = gsTo[j] = 0;
            act[nAct++] = j;
        }
        // a small orbit, or smooth ground, is nearly a pure sine and would be very quiet: bring it up (to a limit)
        float comp = std::min(12.0f, std::sqrt(0.5f / (power + 0.003f)));
        kEff = std::max(0.5f, kTwoPi * comp * kSum);                  // the steepest the ground can be along x, for Feedback
        fbRoom = sat(top * (1.0f / 40.0f));                          // high notes have no room for its overtones
        int keep = 0;
        for (int q = 0; q < nAct; q++) {
            int j = act[q];
            gmTo[j] *= comp; gsTo[j] *= comp;
            if (std::abs(gmTo[j]) + std::abs(gsTo[j]) < 0.003f) gmTo[j] = gsTo[j] = 0;     // 47 dB down: not worth a look-up
            if (snap) { gm[j] = gmTo[j]; gs[j] = gsTo[j]; }
            if (gmTo[j] == 0 && gsTo[j] == 0 && gm[j] == 0 && gs[j] == 0) {                // a silent wave costs nothing
                phi[j] = phiTo[j]; dphi[j] = 0; dgm[j] = dgs[j] = 0;
                continue;
            }
            dgm[j] = (gmTo[j] - gm[j]) * (1.0f / TICK); dgs[j] = (gsTo[j] - gs[j]) * (1.0f / TICK);
            act[keep++] = j;
        }
        nAct = keep;
        if (snap) for (int k = 0; k < 8; k++) co[k] = coTo[k];
        for (int k = 0; k < 8; k++) dco[k] = (coTo[k] - co[k]) * (1.0f / TICK);
    }

    // ---- once a tick (64 samples): envelopes, LFOs, pitch, then aim() --------------------------------------
    void tick(const Ctl& c, const Controls& kc) {
        lfoPhase += c.vlfo.inc;
        if (lfoPhase >= 1) lfoPhase -= std::floor(lfoPhase);
        float vfade = c.vlfo.fadeTicks > 0 ? std::min(1.0f, age / c.vlfo.fadeTicks) : 1.0f;
        float lf = fastSin(lfoPhase) * vfade;
        if ((age & 127) == 0) driftTo = 2 * rnd() - 1;
        if ((age & 511) == 0) { wanToX = 2 * rnd() - 1; wanToY = 2 * rnd() - 1; }
        float lfade = c.lfadeTicks > 0 ? std::min(1.0f, age / c.lfadeTicks) : 1.0f;
        age++;
        driftNow += 0.03f * (driftTo - driftNow);
        wanX += 0.004f * (wanToX - wanX); wanY += 0.004f * (wanToY - wanY);
        pitch += glideCoef * (target - pitch);
        float speed = std::exp2(c.kenv * (float(note) - 60.0f) * (1.0f / 24.0f));
        float ae = envStep(aLv, aSt, c.a, speed);
        float he = envStep(eLv, eSt, c.e, speed);
        if (!aSt) eSt = 0;
        level = ae;
        float p = pitch + kc.bend * c.bendRange + c.fine + 12.0f * c.octave + 0.5f * (c.vib + c.wheelVib * kc.wheel) * lf +
                  c.analog * (0.07f * detune + 0.10f * driftNow);
        float tw = sat(c.twin * 8), det = (0.03f + 0.17f * c.twin) * c.twin;        // semitones each side
        float hz0 = 440.0f * std::exp2((p - det - 69.0f) * (1.0f / 12.0f)), hz1 = 440.0f * std::exp2((p + det - 69.0f) * (1.0f / 12.0f));
        hz0 = clampf(hz0, 4.0f, 0.24f * c.sr); hz1 = clampf(hz1, 4.0f, 0.24f * c.sr);
        // Spin Rate turns the orbit; the lap is slowed by the same amount, so the note stays in tune
        inc[0] = uint32_t(std::max(0.0f, (hz0 - c.spinHz) / c.sr) * 4294967296.0f);
        inc[1] = uint32_t(std::max(0.0f, (hz1 - c.spinHz) / c.sr) * 4294967296.0f);
        subInc = uint32_t(0.5f * hz0 / c.sr * 4294967296.0f);
        orbTo[0] = 1.0f - 0.25f * tw; orbTo[1] = 0.75f * tw;
        Mods m;
        m.he = he; m.lfo = c.glfo * lfade; m.wheel = kc.wheel; m.pressure = kc.pressure; m.vel = vel; m.pitch = p;
        m.hz = std::max(hz0, hz1);
        aim(c, m, fresh);
        // Feedback: the height pushes the walker sideways. Scaled by the steepest slope the ground can have, so the
        // push never outruns the ground: past that point the walker stumbles at random, which is noise, not a note.
        fbTo = c.feedback * std::sqrt(c.feedback) * 2.5f * fbRoom / kEff;
        // filter
        float semis = c.ecut * he * 60.0f + c.lcut * m.lfo * 36.0f + c.fkey * (p - 60.0f);
        float fc = clampf(c.cutoff * std::exp2(semis * (1.0f / 12.0f)), 20.0f, 0.45f * c.sr);
        ftype = c.ftype;
        bool open = ftype < 2 && fc >= 19000.0f;                      // a low-pass that is wide open is left out
        if (fresh) wasOpen = open;
        filt = !(open && wasOpen);
        if (!filt && wasFilt) std::memset(ic, 0, sizeof(ic));
        wasOpen = open; wasFilt = filt;
        gTo = std::tan(kPi * fc / c.sr);
        kq = 1.0f / (0.6f * std::exp2(4.64f * c.reso));                // Q from 0.6 to 15
        float velGain = 1 - c.velLevel + c.velLevel * vel * vel;
        ampTo = ae * ae * 0.20f * velGain * (c.mono ? 1.6f : 1.0f);
        subTo = c.sub * c.sub * 0.9f;
        if (fresh) {
            gNow = gTo; fbNow = fbTo; subNow = subTo; orbNow[0] = orbTo[0]; orbNow[1] = orbTo[1];
            fresh = false;
        }
    }

    // Adds n samples of this voice to L and R.
    void render(const Ctl& c, const Controls& kc, float* L, float* R, int n) {
        const float* T = tables().sc;
        const float dcC = 1.0f - std::exp(-kTwoPi * 14.0f / c.sr);
        int done = 0;
        while (done < n) {
            if (left == 0) {
                for (int q = 0; q < nAct; q++) { int j = act[q]; gm[j] = gmTo[j]; gs[j] = gsTo[j]; }
                for (int k = 0; k < 8; k++) co[k] = coTo[k];
                ampNow = ampTo; subNow = subTo; fbNow = fbTo; gNow = gTo; orbNow[0] = orbTo[0]; orbNow[1] = orbTo[1];
                tick(c, kc);
                if (!active() && ampNow <= 0) { ampTo = 0; return; }
                left = TICK;
            }
            int m = std::min(n - done, left);
            const bool twin = orbNow[1] > 0 || orbTo[1] > 0, subOn = subNow > 0 || subTo > 0, petal = petalM != 0;
            const bool fbOn = fbNow > 0 || fbTo > 0;
            const uint32_t pm = uint32_t(int32_t(petalM));
            const int orbits = twin ? 2 : 1, count = nAct;
            const float inv = 1.0f / TICK;
            float a1 = 0, a2 = 0, a3 = 0, c1 = 0, c2 = 0, c3 = 0;
            for (int i = 0; i < m; i++) {
                int pos = TICK - left + i;
                float t = pos * inv;
                if (filt && ((pos & 15) == 0 || i == 0)) {     // the filter's cutoff glides in sixteenths of a tick
                    float g = lerp(gNow, gTo, t);
                    a1 = 1.0f / (1.0f + g * (g + kq)); a2 = g * a1; a3 = g * a2;
                    c1 = 1.0f / (1.0f + g * (g + 1.4142f)); c2 = g * c1; c3 = g * c2;
                }
                float fb = fbOn ? lerp(fbNow, fbTo, t) : 0.0f;
                float outL = 0, outR = 0;
                for (int o = 0; o < orbits; o++) {
                    th[o] += inc[o];
                    float u, v;
                    sinCos(T, th[o], v, u);
                    float dx = co[0] * u + co[1] * v, dy = co[4] * u + co[5] * v;
                    if (petal) {
                        float u2, v2;
                        sinCos(T, th[o] * pm, v2, u2);
                        dx += co[2] * u2 + co[3] * v2; dy += co[6] * u2 + co[7] * v2;
                    }
                    if (fbOn) dx = clampf(dx + fb * fbs[o], -3.9f, 3.9f);
                    const uint32_t xi = uint32_t(int32_t(dx * 536870912.0f)) << 3, yi = uint32_t(int32_t(dy * 536870912.0f)) << 3;
                    float mid = 0, side = 0;
                    for (int q = 0; q < count; q++) {
                        const int j = act[q];
                        float s, cs;
                        sinCos(T, phi[j] + uint32_t(kx[j]) * xi + uint32_t(ky[j]) * yi, s, cs);
                        mid += gm[j] * s; side += gs[j] * cs;
                    }
                    fbs[o] = 0.5f * (mid + fbp[o]); fbp[o] = mid;
                    float og = lerp(orbNow[o], orbTo[o], t);
                    if (o == 0) { outL += og * (mid - side); outR += og * (mid + side); }
                    else { outL += og * (mid + side); outR += og * (mid - side); }
                }
                for (int q = 0; q < count; q++) {
                    const int j = act[q];
                    phi[j] += uint32_t(dphi[j]); gm[j] += dgm[j]; gs[j] += dgs[j];
                }
                for (int k = 0; k < 8; k++) co[k] += dco[k];
                if (subOn) {
                    subPh += subInc;
                    float s, cs;
                    sinCos(T, subPh, s, cs);
                    s *= lerp(subNow, subTo, t);
                    outL += s; outR += s;
                }
                dcL += dcC * (outL - dcL); dcR += dcC * (outR - dcR);
                outL -= dcL; outR -= dcR;
                if (filt) {
                    for (int chn = 0; chn < 2; chn++) {
                        float x = chn ? outR : outL;
                        if (ftype == 1) {                      // Low 24: a plain stage first, the resonant one after it
                            float* z = ic[0][chn];
                            float v3 = x - z[1], v1 = c1 * z[0] + c2 * v3, v2 = z[1] + c2 * z[0] + c3 * v3;
                            z[0] = 2 * v1 - z[0]; z[1] = 2 * v2 - z[1];
                            x = v2;
                        }
                        float* z = ic[1][chn];
                        float v3 = x - z[1], v1 = a1 * z[0] + a2 * v3, v2 = z[1] + a2 * z[0] + a3 * v3;
                        z[0] = 2 * v1 - z[0]; z[1] = 2 * v2 - z[1];
                        (chn ? outR : outL) = ftype < 2 ? v2 : ftype == 2 ? v1 * kq : x - kq * v1 - v2;
                    }
                }
                float a = lerp(ampNow, ampTo, t);
                L[done + i] += outL * a; R[done + i] += outR * a;
            }
            left -= m; done += m;
        }
    }
};

// Chorus, tempo delay, reverb, drive and two shelves on the sum of the voices (the family's shared block).
struct Fx {
    static constexpr int kCh = 8192, kDl = 1 << 18, kRv = 16384;
    std::vector<float> ch[2], dl[2], rv[8], ap[4];
    int chW = 0, dlW = 0, rvW = 0, apW = 0;
    float chPh = 0, dlLp[2] = {0, 0}, rvLp[8] = {0}, rvPh = 0, lowS[2] = {0, 0}, highS[2] = {0, 0}, dlTime = 0, dc[2] = {0, 0};
    float sr = 44100;
    Fx() {
        for (auto& b : ch) b.assign(kCh, 0.0f);
        for (auto& b : dl) b.assign(kDl, 0.0f);
        for (auto& b : rv) b.assign(kRv, 0.0f);
        for (auto& b : ap) b.assign(2048, 0.0f);
    }
    void clear() {
        for (auto& b : ch) std::fill(b.begin(), b.end(), 0.0f);
        for (auto& b : dl) std::fill(b.begin(), b.end(), 0.0f);
        for (auto& b : rv) std::fill(b.begin(), b.end(), 0.0f);
        for (auto& b : ap) std::fill(b.begin(), b.end(), 0.0f);
        dlLp[0] = dlLp[1] = lowS[0] = lowS[1] = highS[0] = highS[1] = dc[0] = dc[1] = 0;
        for (float& v : rvLp) v = 0;
        dlTime = 0;
    }
    static float tap(const std::vector<float>& b, int w, float d, int mask) {
        int i = int(d);
        float f = d - i;
        float a = b[(w - i) & mask], c = b[(w - i - 1) & mask];
        return a + f * (c - a);
    }
    struct Set {
        float drive, chorus, chRate, chDepth, width, dMix, dSamples, dFb, dTone, rMix, rSize, rDamp, rMod, low, high, volume;
    };
    void process(float* L, float* R, int n, const Set& s) {
        const float k = sr / 44100.0f;
        static const float len[8] = {1423, 1637, 1877, 2141, 2399, 2687, 2957, 3251};
        static const float apLen[4] = {347, 113, 397, 131};
        float scale = (0.45f + 0.75f * s.rSize) * k;
        float t60 = 0.5f * std::pow(24.0f, s.rSize);
        float fb[8];
        for (int i = 0; i < 8; i++) fb[i] = std::pow(10.0f, -3.0f * len[i] * scale / (sr * t60));
        float damp = 0.08f + 0.8f * (1 - s.rDamp) * (1 - s.rDamp);
        damp = 1.0f - std::exp(-damp * 3.0f * 44100.0f / sr);
        float dCoef = 1.0f - std::exp(-kTwoPi * (300.0f * std::pow(40.0f, s.dTone)) / sr);
        float lowC = 1.0f - std::exp(-kTwoPi * 180.0f / sr), highC = 1.0f - std::exp(-kTwoPi * 4200.0f / sr);
        float dcC = 1.0f - std::exp(-kTwoPi * 12.0f / sr);
        float drv = 1.0f + 5.0f * s.drive * s.drive, comp = 1.0f / (1.0f + 1.6f * s.drive * s.drive);
        if (dlTime <= 0) dlTime = s.dSamples;
        for (int i = 0; i < n; i++) {
            float l = L[i], r = R[i];
            dc[0] += dcC * (l - dc[0]); dc[1] += dcC * (r - dc[1]);       // the drive can leave a little DC: block it
            l -= dc[0]; r -= dc[1];
            float mid = 0.5f * (l + r), side = 0.5f * (l - r) * s.width;
            l = mid + side; r = mid - side;
            if (s.drive > 0) { l = softClip(l * drv) * comp; r = softClip(r * drv) * comp; }
            lowS[0] += lowC * (l - lowS[0]); lowS[1] += lowC * (r - lowS[1]);
            highS[0] += highC * (l - highS[0]); highS[1] += highC * (r - highS[1]);
            l += s.low * lowS[0] + s.high * (l - highS[0]);
            r += s.low * lowS[1] + s.high * (r - highS[1]);
            ch[0][chW] = l; ch[1][chW] = r;
            if (s.chorus > 0) {
                chPh += s.chRate / sr;
                if (chPh > 1) chPh -= 1;
                float base = 0.012f * sr, dep = 0.0045f * sr * s.chDepth;
                float a = tap(ch[0], chW, base + dep * fastSin(chPh), kCh - 1);
                float b = tap(ch[1], chW, base + dep * fastSin(chPh + 0.333f), kCh - 1);
                float c = tap(ch[0], chW, 1.6f * base + dep * fastSin(chPh + 0.666f), kCh - 1);
                float d = tap(ch[1], chW, 1.6f * base + dep * fastSin(chPh + 0.5f), kCh - 1);
                l = l * (1 - 0.3f * s.chorus) + s.chorus * 0.55f * (a + 0.6f * d);
                r = r * (1 - 0.3f * s.chorus) + s.chorus * 0.55f * (b + 0.6f * c);
            }
            chW = (chW + 1) & (kCh - 1);
            dlTime += (s.dSamples - dlTime) * 0.0005f;
            float dL = tap(dl[0], dlW, dlTime, kDl - 1), dR = tap(dl[1], dlW, dlTime, kDl - 1);
            dlLp[0] += dCoef * (dL - dlLp[0]); dlLp[1] += dCoef * (dR - dlLp[1]);
            dl[0][dlW] = (l + r) * 0.5f * (s.dMix > 0 ? 1.0f : 0.0f) + s.dFb * dlLp[1] + 1e-20f;
            dl[1][dlW] = s.dFb * dlLp[0] + 1e-20f;
            dlW = (dlW + 1) & (kDl - 1);
            l += s.dMix * dlLp[0]; r += s.dMix * dlLp[1];
            {
                float in[2] = {l, r};
                for (int q = 0; q < 4; q++) {
                    float d = apLen[q] * k;
                    float o = tap(ap[q], apW, d, 2047);
                    float v = in[q & 1] - 0.6f * o;
                    ap[q][apW] = v + 1e-20f;
                    in[q & 1] = o + 0.6f * v;
                }
                rvPh += 0.31f / sr;
                if (rvPh > 1) rvPh -= 1;
                float o[8];
                for (int q = 0; q < 8; q++) {
                    float d = len[q] * scale + s.rMod * 9.0f * k * (1.0f + fastSin(rvPh + q * 0.125f));
                    float v = tap(rv[q], rvW, d, kRv - 1);
                    rvLp[q] += damp * (v - rvLp[q]);
                    o[q] = rvLp[q];
                }
                float wl = 0.5f * (o[0] - o[2] + o[4] - o[6]), wr = 0.5f * (o[1] - o[3] + o[5] - o[7]);
                for (int step = 1; step < 8; step <<= 1)
                    for (int a = 0; a < 8; a += step << 1)
                        for (int b = a; b < a + step; b++) {
                            float u = o[b], v = o[b + step];
                            o[b] = u + v; o[b + step] = u - v;
                        }
                for (int q = 0; q < 8; q++) rv[q][rvW] = in[q & 1] * 0.5f + o[q] * 0.35355339f * fb[q] + 1e-20f;
                l += s.rMix * wl; r += s.rMix * wr;
            }
            apW = (apW + 1) & 2047;
            rvW = (rvW + 1) & (kRv - 1);
            L[i] = softClip(l * s.volume);
            R[i] = softClip(r * s.volume);
        }
    }
};
} // namespace ct
