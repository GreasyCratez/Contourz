// GreasyCratez Contourz: a wave terrain synthesizer.
//
// Signal flow:
//   MIDI -> up to eight voices (src/ct_engine.h). A voice walks an ORBIT (a closed path: an ellipse you can resize,
//   stretch, spin and fold into petals) across a TERRAIN (a landscape of hills that repeats in every direction, one
//   of thirteen, or a blend of two). One lap is one cycle of the note and the height under the walker is the sound:
//   a small lap on smooth ground is a soft sine, a wide lap over broken ground is bright. Two readers a short way
//   apart give left and right; Twin adds a detuned second walker; Feedback lets the height push the walker; Sub is
//   a sine an octave down. Drift (wind), Wander, Spin Rate, the hike envelope and the LFO keep the orbit moving, so
//   a held note keeps changing.
//   -> DC blocker -> filter (low 12 / low 24 / band / high) -> amp envelope, per voice
//   -> width -> drive -> low / high shelves -> chorus -> ping-pong delay (in time with the MPC) -> reverb -> volume
//      -> soft clip -> out.
//
// Parameters (the list, order and ids live in tools/panel.py, which writes src/ct_params.h; never reorder them):
//   0 Volume (the MPC nudges parameter 0 on every load, so it is the harmless one), then MAP (the orbit: Size, Spin,
//   X, Y; the land: Terrain A, Terrain B, Morph, Rough; Cutoff, Drift, Reverb), PATH (the orbit's shape, what moves
//   it, Twin / Sub / Feedback / Key Track), ENV (loudness, the hike envelope and what it moves, touch), MOVE (filter,
//   LFO, vibrato), FX, PLAY. The last 61 are display parameters: the walker's place on the map, twelve dots that
//   mark the orbit, 32 columns of the wave it makes, the height under the walker and which map picture to show. They
//   are worked out on the audio thread about 30 times a second and reported at most eight a time, only when a
//   picture would change, never in the two seconds after a load. Nothing in the sound reads them.
#include "ct_engine.h"
#include "ct_bank.h"
#include "gc_preset_report.h"

using namespace ct;

class Contourz : public mpc::Plugin {
    Ctl ctl;
    Fx fx;
    FreeLfo lfo;
    Voice voice[MAXV], ghost;                         // ghost: never heard, it stands in on the display when no note sounds
    Controls ctrl[16]{};
    std::atomic<bool> clear{true};
    float sr = 44100, lastPitch = -1, volume = 0, bpm = 120;
    float lfoInc = 0, driftSpeed = 0, driftX = 0, driftY = 0, spinAcc = 0, lfoNow = 0;
    int lfoShape = 0;
    unsigned sequence = 0;
    int stack[16]{}, stackCh[16]{}, stackN = 0;       // held notes, for Mono and Legato
    // live display
    static constexpr int kShow = Count - kSound, kPerLook = 8;
    int shown[kShow], liveClock = 0, liveQuiet = 0, liveNext = 2, mapState = 0;
    float walker = 0;

    static mpc::PluginInfo infoForHost() {
        mpc::PluginInfo i;
        i.name = "Contourz";
        i.vendor = "GreasyCratez";
        i.isInstrument = true;
        i.uniqueId = MPC_FOURCC('C', 'n', 't', 'z');
        i.version = 1000;                               // 0.1.0 = X*10000 + Y*1000 + Z*10
        i.numInputs = 0;
        i.numOutputs = 2;
        i.tailSamples = 441000;
        return i;
    }

    void bank() {
        Patch seedPatch{};
        for (int j = 0; j < Count; j++) {
            auto d = descriptor(j);
            if (j >= kSound) d.automatable = false;
            addParam(d);
            seedPatch[j] = d.def;
        }
        for (const auto& program : factoryBank) {
            Patch p = seedPatch;
            for (int j = 0; j < program.count; j++) p[program.values[j].id] = program.values[j].value;
            addProgram(program.name, std::vector<float>(p.begin(), p.end()));
        }
    }

    static int pick(float x, int n) { return std::min(n - 1, std::max(0, int(x + 0.5f))); }
    static int whole(float x) { return int(std::floor(x + 0.5f)); }

    // ---- parameters -> engine settings, once a block ------------------------------------------------------
    void derive(const Patch& p, const mpc::ProcessContext& ctx) {
        Ctl& c = ctl;
        c.sr = sr;
        bpm = float(ctx.transport.bpm);
        if (!ctx.transport.tempoValid || !(bpm >= 20 && bpm <= 400)) bpm = 120;
        c.size = p[ksize] * 0.01f; c.spin = p[kspin] * (1.0f / 360.0f); c.x = p[kx] * 0.01f; c.y = p[ky] * 0.01f;
        c.ta = pick(p[kterra], NT); c.tb = pick(p[kterrb], NT);
        c.morph = p[kmorph] * 0.01f; c.rough = p[krough] * 0.01f;
        c.stretch = p[kstretch] * 0.01f; c.petals = std::min(8, std::max(2, whole(p[kpetals])));
        c.petalDepth = p[kpetaldepth] * 0.01f; c.stereo = p[kstereo] * 0.01f;
        float d = p[kdrift] * 0.01f, head = p[kheading] * (kTwoPi / 360.0f), s = p[kspinrate] * 0.01f;
        driftSpeed = d * d;                                           // maps a second
        c.headC = std::cos(head); c.headS = std::sin(head);
        c.spinHz = 0.5f * s * std::fabs(s);                           // turns a second
        c.wander = p[kwander] * 0.01f;
        c.twin = p[ktwin] * 0.01f; c.sub = p[ksub] * 0.01f; c.feedback = p[kfeedback] * 0.01f; c.sizeKey = p[ksizekey] * 0.01f;
        c.a = {envCoef(p[kaatk], sr), envCoef(p[kadec], sr), p[kasus] * 0.01f, envCoef(p[karel], sr)};
        c.e = {envCoef(p[keatk], sr), envCoef(p[kedec], sr), p[kesus] * 0.01f, envCoef(p[kerel], sr)};
        c.esize = p[kesize] * 0.01f; c.erough = p[kerough] * 0.01f; c.emorph = p[kemorph] * 0.01f; c.ecut = p[kecut] * 0.01f;
        c.velLevel = p[kvellevel] * 0.01f; c.velSize = p[kvelsize] * 0.01f; c.pressSize = p[kpresssize] * 0.01f;
        c.wheelMorph = p[kwheelmorph] * 0.01f;
        c.ftype = pick(p[kftype], 4); c.cutoff = p[kcutoff]; c.reso = p[kreso] * 0.01f; c.fkey = p[kfkey] * 0.01f;
        static const float beats[] = {0, 32, 16, 8, 4, 2, 1, 0.5f, 0.25f};
        int sync = pick(p[klsync], 9);
        lfoInc = (sync > 0 ? bpm / (60.0f * beats[sync]) : p[klrate]) / sr;        // a sample
        lfoShape = pick(p[klshape], 6);
        c.lfadeTicks = p[klfade] * 0.001f * sr / TICK;
        c.lsize = p[klsize] * 0.01f; c.ltravel = p[kltravel] * 0.01f; c.lmorph = p[klmorph] * 0.01f; c.lcut = p[klcut] * 0.01f;
        c.vib = p[kvib] * 0.01f; c.wheelVib = p[kwheelvib] * 0.01f;
        c.vlfo = {p[kvrate] * TICK / sr, p[kvdelay] * 0.001f * sr / TICK};
        static const int limits[] = {1, 1, 4, 6, 8};
        int mode = pick(p[kvoices], 5);
        c.limit = limits[mode]; c.mono = mode < 2; c.legato = mode == 1;
        c.octave = float(whole(p[koctave]));
        c.glide = p[kglide]; c.bendRange = p[kbend]; c.fine = p[ktune] * 0.01f;
        c.analog = p[kanalog] * 0.01f; c.kenv = p[kkenv] * 0.01f; c.startFree = pick(p[kstart], 2) == 1;
    }
    Fx::Set effects(const Patch& p) const {
        Fx::Set s;
        static const float beats[] = {0.25f, 1.0f / 3, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f};
        s.drive = p[kdrive] * 0.01f;
        s.chorus = p[kchorus] * 0.01f; s.chRate = p[kchrate]; s.chDepth = p[kchdepth] * 0.01f;
        s.width = p[kwidth] * 0.01f;
        s.dMix = p[kdmix] * 0.01f;
        s.dSamples = clampf(beats[pick(p[kdtime], 7)] * 60.0f / bpm * sr, 64.0f, Fx::kDl - 4.0f);
        s.dFb = p[kdfb] * 0.01f; s.dTone = p[kdtone] * 0.01f;
        s.rMix = p[krmix] * 0.01f * 0.9f; s.rSize = p[krsize] * 0.01f; s.rDamp = p[krdamp] * 0.01f; s.rMod = p[krmod] * 0.01f;
        s.low = std::pow(10.0f, p[klow] / 20.0f) - 1.0f; s.high = std::pow(10.0f, p[khigh] / 20.0f) - 1.0f;
        s.volume = std::pow(10.0f, p[kvolume] / 20.0f);
        return s;
    }

    // ---- notes ---------------------------------------------------------------------------------------------
    void noteOn(int ch, int n, int vel) {
        const Ctl& c = ctl;
        float from = c.glide > 0 ? lastPitch : -1.0f;
        lastPitch = float(n);
        if (c.mono) {
            if (stackN < 16) { stack[stackN] = n; stackCh[stackN++] = ch; }
            Voice& v = voice[0];
            bool tie = c.legato && v.active() && v.down;
            if (v.active() && c.glide > 0) from = v.pitch;
            v.start(c, n, ch, vel, ++sequence, from, tie);
            return;
        }
        Voice* pick = nullptr;
        for (int i = 0; i < c.limit && !pick; i++)
            if (voice[i].active() && voice[i].note == n && voice[i].ch == ch) pick = &voice[i];   // played again: same voice
        for (int i = 0; i < c.limit && !pick; i++)
            if (!voice[i].sounding()) pick = &voice[i];
        if (!pick) {
            pick = &voice[0];
            for (int i = 1; i < c.limit; i++) {
                Voice& v = voice[i];
                bool better = v.releasing != pick->releasing ? v.releasing
                              : v.releasing ? v.level < pick->level : v.stamp < pick->stamp;
                if (better) pick = &v;
            }
        }
        pick->start(c, n, ch, vel, ++sequence, from, false);
    }
    void noteOff(int ch, int n) {
        const Ctl& c = ctl;
        if (c.mono) {
            for (int i = 0; i < stackN; i++)
                if (stack[i] == n && stackCh[i] == ch) {
                    for (int j = i; j + 1 < stackN; j++) { stack[j] = stack[j + 1]; stackCh[j] = stackCh[j + 1]; }
                    stackN--;
                    break;
                }
            Voice& v = voice[0];
            if (!v.active() || v.note != n) return;
            if (stackN > 0) {       // fall back to the key still held
                float from = v.pitch;
                v.start(c, stack[stackN - 1], stackCh[stackN - 1], int(v.vel * 127), ++sequence,
                        c.glide > 0 ? from : -1.0f, true);
                return;
            }
            v.off(ctrl[ch].pedal);
            return;
        }
        for (auto& v : voice)
            if (v.active() && v.ch == ch && v.note == n && v.down) v.off(ctrl[ch].pedal);
    }
    void midi(const mpc::MidiEvent& e) {
        int ch = e.channel();
        Controls& k = ctrl[ch];
        if (e.isNoteOn()) { noteOn(ch, e.note(), e.velocity()); return; }
        if (e.isNoteOff()) { noteOff(ch, e.note()); return; }
        if (e.isPitchBend()) k.bend = e.pitchBend() / 8192.0f;
        if (e.isAftertouch()) k.pressure = e.data[1] / 127.0f;
        if (e.isController()) {
            int cc = e.controller();
            float x = e.controllerValue() / 127.0f;
            if (cc == 1) k.wheel = x;
            if (cc == 64) {
                k.pedal = x >= 0.5f;
                if (!k.pedal)
                    for (auto& v : voice)
                        if (v.active() && v.ch == ch && v.held) v.off(false);
            }
            if (cc == 121) k = Controls{};
            if (cc == 123 || cc == 120) {
                stackN = 0;
                for (auto& v : voice)
                    if (v.sounding() && v.ch == ch) {
                        if (cc == 120) v.kill(); else v.off(false);
                    }
            }
        }
    }

    // ---- the live picture: audio thread, about 30 looks a second, at most kPerLook reports a look -------------
    static void place(const Voice& v, float turn, float& dx, float& dy) {
        const float* T = tables().sc;
        float s, c;
        sinCos(T, turn32(turn), s, c);
        dx = v.coTo[0] * c + v.coTo[1] * s; dy = v.coTo[4] * c + v.coTo[5] * s;
        if (v.petalM) {
            sinCos(T, turn32(turn * float(v.petalM)), s, c);
            dx += v.coTo[2] * c + v.coTo[3] * s; dy += v.coTo[6] * c + v.coTo[7] * s;
        }
    }
    static float heightAt(const Voice& v, float dx, float dy) {
        const float* T = tables().sc;
        const uint32_t xi = uint32_t(int32_t(clampf(dx, -3.9f, 3.9f) * 536870912.0f)) << 3;
        const uint32_t yi = uint32_t(int32_t(clampf(dy, -3.9f, 3.9f) * 536870912.0f)) << 3;
        float z = 0;
        for (int q = 0; q < v.nAct; q++) {
            int j = v.act[q];
            float s, c;
            sinCos(T, v.phiTo[j] + uint32_t(v.kx[j]) * xi + uint32_t(v.ky[j]) * yi, s, c);
            z += v.gmTo[j] * s;
        }
        return z;
    }
    void show(int frames) {
        if (liveQuiet > 0) { liveQuiet -= frames; return; }
        if ((liveClock -= frames) > 0) return;
        liveClock = int(sr / 30);
        const Voice* v = nullptr;
        for (const auto& w : voice)
            if (w.active() && (!v || w.stamp > v->stamp)) v = &w;
        bool playing = v != nullptr;
        if (!v) {                                   // nobody plays: show where the knobs put the orbit
            Mods m;
            m.he = ctl.e.sus;
            ghost.aim(ctl, m, true);
            v = &ghost;
            walker = 0;
        } else {
            float lap = clampf(2.6f * std::exp2(-(v->pitch - 60.0f) * (1.0f / 36.0f)), 0.9f, 6.0f);   // seconds
            walker = frac(walker + 1.0f / (30.0f * lap));
        }
        int want[kShow];
        float dx, dy;
        place(*v, walker, dx, dy);
        want[0] = int(frac(v->cx + dx) * 255.0f + 0.5f); want[1] = int(frac(v->cy + dy) * 255.0f + 0.5f);
        float here = heightAt(*v, dx, dy);
        for (int j = 0; j < kDots; j++) {
            place(*v, j / float(kDots), dx, dy);
            want[2 + 2 * j] = int(frac(v->cx + dx) * 255.0f + 0.5f);
            want[3 + 2 * j] = int(frac(v->cy + dy) * 255.0f + 0.5f);
        }
        float z[kScope], lo = 0, hi = 0;
        for (int i = 0; i < kScope; i++) {
            place(*v, (i + 0.5f) / kScope, dx, dy);
            z[i] = heightAt(*v, dx, dy);
            lo = std::min(lo, z[i]); hi = std::max(hi, z[i]);
        }
        // the wave is drawn round its own middle and as tall as the glass; ground that is all but flat is a flat line
        float mid = 0.5f * (lo + hi), span = 0.5f * (hi - lo), gain = span > 0.02f ? 1.0f / span : 0.0f;
        const int half = (kScopeLevels - 1) / 2;
        for (int i = 0; i < kScope; i++)
            want[2 + 2 * kDots + i] = std::min(kScopeLevels - 1, std::max(0, half + int(std::floor((z[i] - mid) * gain * half + 0.5f))));
        want[kalt - kSound] = playing ? std::min(kAltLevels - 1, std::max(0, (kAltLevels - 1) / 2 + int(std::floor((here - mid) * gain * ((kAltLevels - 1) / 2) + 0.5f))))
                                      : (kAltLevels - 1) / 2;
        // the map: Terrain A, B over A half clear, or B (with a little slack so it does not flicker at the edges)
        float mo = v->morphNow;
        if (mapState == 0 && mo > 0.27f) mapState = 1;
        if (mapState == 1 && mo < 0.23f) mapState = 0;
        if (mapState == 1 && mo > 0.77f) mapState = 2;
        if (mapState == 2 && mo < 0.73f) mapState = 1;
        if (mapState == 2 && mo < 0.23f) mapState = 0;
        if (mapState == 0 && mo > 0.77f) mapState = 2;
        want[kmapa - kSound] = mapState == 2 ? ctl.tb : ctl.ta;
        want[kmapb - kSound] = mapState == 1 ? ctl.tb + 1 : 0;
        auto scale = [](int j) {
            int id = kSound + j;
            return id == kmapa ? float(NT - 1) : id == kmapb ? float(NT) : id == kalt ? float(kAltLevels - 1)
                   : id >= ks01 ? float(kScopeLevels - 1) : 255.0f;
        };
        int sent = 0;
        auto send = [&](int j) {
            float value = want[j] / scale(j);
            if (want[j] == shown[j] && std::fabs(get(kSound + j) - value) < 1e-4f) return;    // also mends a value a touch changed
            shown[j] = want[j];
            set(kSound + j, value);
            notifyHostParameterChanged(kSound + j);
            sent++;
        };
        send(0); send(1);                                            // the walker first, the rest in turn
        for (int n = 2; n < kShow && sent < kPerLook; n++) {
            send(liveNext);
            if (++liveNext >= kShow) liveNext = 2;
        }
    }

  public:
    Contourz() : mpc::Plugin(infoForHost()) {
        tables();                                      // build the sine and Bessel tables now, not in process()
        for (int i = 0; i < MAXV; i++) { voice[i].index = i; voice[i].kill(); }
        bank();
        std::fill(shown, shown + kShow, -1);
    }
    bool formatValue(int index, float value, std::string& out) override {
        if (index >= kSound) { out.clear(); return true; }               // pictures: no text
        char b[24];
        if (index == koctave) {
            if (whole(value) == 0) out = "0"; else { std::snprintf(b, sizeof(b), "%+d", whole(value)); out = b; }
            return true;
        }
        if (index == kcutoff) {
            if (value >= 19000) out = "Open";
            else if (value >= 1000) { std::snprintf(b, sizeof(b), "%.1f kHz", value * 0.001f); out = b; }
            else { std::snprintf(b, sizeof(b), "%d Hz", whole(value)); out = b; }
            return true;
        }
        if (index == kstretch) {
            int v = whole(value);
            if (v == 0) out = "Round"; else { std::snprintf(b, sizeof(b), "%s %d", v > 0 ? "Wide" : "Tall", std::abs(v)); out = b; }
            return true;
        }
        if (index == kpetaldepth || index == kspinrate) {
            int v = whole(value);
            if (v == 0) out = "Off"; else { std::snprintf(b, sizeof(b), "%+d", v); out = b; }
            return true;
        }
        // the MPC shows only this text, never the unit beside it: so the unit goes in the text
        const std::string u = unitOf[index];
        if (u.empty()) return false;
        if (u == "ms" && value >= 999.5f) { std::snprintf(b, sizeof(b), value >= 9999.5f ? "%.1f s" : "%.2f s", value * 0.001); out = b; return true; }
        out = param(index).display(value) + " " + u;
        return true;
    }
    void prepare(double, int) override { reset(); }
    void reset() override { clear.store(true, std::memory_order_release); }

    void process(mpc::ProcessContext& ctx) override {
        if (ctx.numOutputs < 1) return;
        Patch p;
        for (int j = 0; j < Count; j++) {
            float x = get(j);
            p[j] = std::isfinite(x) ? x : param(j).def;
        }
        float rate = ctx.sampleRate >= 16000 && ctx.sampleRate <= 192000 ? float(ctx.sampleRate) : 44100;
        if (clear.exchange(false, std::memory_order_acq_rel) || sr != rate) {
            sr = rate;
            fx.sr = sr;
            fx.clear();
            lfo = FreeLfo{};
            for (auto& v : voice) v.kill();
            for (auto& k : ctrl) k = Controls{};
            stackN = 0; sequence = 0; lastPitch = -1; volume = 0;
            driftX = driftY = spinAcc = 0; walker = 0; mapState = 0; lfoNow = 0;
            std::fill(shown, shown + kShow, -1);
            liveQuiet = int(2 * sr); liveNext = 2;
        }
        derive(p, ctx);
        Fx::Set set = effects(p);
        float volumeTarget = set.volume;
        if (volume <= 0) volume = volumeTarget;
        int event = 0, done = 0;
        while (done < ctx.numFrames) {
            while (event < ctx.numMidiEvents && ctx.midi[event].sampleOffset <= done) midi(ctx.midi[event++]);
            int n = std::min(TICK, ctx.numFrames - done);
            if (event < ctx.numMidiEvents) n = std::min(n, std::max(1, ctx.midi[event].sampleOffset - done));
            // time passes: the LFO, the wind and the turning orbit
            // (the hard edges of Square, Saw and Steps are rounded over a few milliseconds, so they do not tick)
            lfoNow += (1.0f - std::exp(-float(n) / (0.004f * float(sr)))) * (lfo.step(lfoInc * n, lfoShape) - lfoNow);
            ctl.glfo = lfoNow;
            bool sounding = false;
            for (const auto& v : voice) sounding = sounding || v.sounding();
            if (sounding) {                                           // the wind only blows while something plays
                driftX = frac(driftX + driftSpeed * ctl.headC * n / sr);
                driftY = frac(driftY + driftSpeed * ctl.headS * n / sr);
                spinAcc = frac(spinAcc + ctl.spinHz * n / sr);
            }
            ctl.driftX = driftX; ctl.driftY = driftY; ctl.spinAcc = spinAcc;
            float l[TICK], r[TICK];
            for (int i = 0; i < n; i++) l[i] = r[i] = 0;
            for (int i = 0; i < MAXV; i++) {
                Voice& v = voice[i];
                if (!v.sounding()) continue;
                if (i >= ctl.limit && v.active() && !v.releasing) v.off(false);      // voices beyond a lowered limit let go
                v.render(ctl, ctrl[v.ch], l, r, n);
            }
            volume += (volumeTarget - volume) * std::min(1.0f, n / (0.01f * sr));
            set.volume = volume;
            fx.process(l, r, n, set);
            for (int i = 0; i < n; i++) {
                ctx.outputs[0][done + i] = l[i];
                if (ctx.numOutputs > 1) ctx.outputs[1][done + i] = r[i];
            }
            done += n;
        }
        while (event < ctx.numMidiEvents) midi(ctx.midi[event++]);
        show(ctx.numFrames);
    }
};
GC_PLUGIN_ENTRY(Contourz)
