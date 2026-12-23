// Contourz engine probe: runs the real plugin class with no host.   build/probe [--wav]
// Checks the pitch (also with Spin Rate turning the orbit), that a small orbit is a pure sine, that Size and Rough
// brighten the sound, how clean high notes are (power between the harmonics), Morph, Stereo, Twin, Sub, Feedback,
// the filter, that moving the orbit and changing the terrain under a held note do not click, every factory program
// (finite, bounded, audible, balanced left/right, ends after release), the live display's limits, played-again
// notes, a random-parameter stress run at three sample rates and block sizes from 1 to 512, and prints how fast it
// runs. Writes build/levels.txt for tools/bank.py --level.
#define GC_PLUGIN_ENTRY(X)
#include "../src/Contourz.cpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
using E = mpc::MidiEvent;
using Clock = std::chrono::steady_clock;

static void check(bool ok, const char* label) {
    if (!ok) { std::fprintf(stderr, "FAIL %s\n", label); std::exit(1); }
}
static Contourz* plugin;
static float L[512], R[512], *out[] = {L, R};
static double rate = 44100, spent = 0, bpm = 120, ppq = 0;
static bool playing = false;
static long rendered = 0;
static std::vector<float> tape;      // interleaved, when recording
static bool record = false;

static void block(int n, std::initializer_list<E> events = {}) {
    mpc::ProcessContext c;
    c.outputs = out; c.numOutputs = 2; c.numFrames = n;
    c.midi = events.begin(); c.numMidiEvents = int(events.size());
    c.sampleRate = rate;
    c.transport.valid = true; c.transport.tempoValid = true; c.transport.bpm = bpm;
    c.transport.playing = playing; c.transport.ppqValid = playing; c.transport.ppqPos = ppq;
    auto start = Clock::now();
    plugin->process(c);
    spent += std::chrono::duration<double>(Clock::now() - start).count();
    rendered += n;
    if (playing) ppq += n * bpm / (60.0 * rate);
    for (int j = 0; j < n; j++) {
        check(std::isfinite(L[j]) && std::isfinite(R[j]), "finite");
        check(std::fabs(L[j]) <= 1.0f && std::fabs(R[j]) <= 1.0f, "bounded");
        if (record) { tape.push_back(L[j]); tape.push_back(R[j]); }
    }
}
static void fresh(int program) {
    delete plugin;
    plugin = new Contourz();
    plugin->prepare(rate, 512);
    plugin->setProgram(program);
    plugin->reset();
    playing = false; ppq = 0;
}
static void setp(int id, float v) { plugin->set(id, v); }
static void wav(const char* path) {
    FILE* f = std::fopen(path, "wb");
    check(f, "wav file");
    uint32_t bytes = uint32_t(tape.size() * 2), sr = uint32_t(rate);
    auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 4, 1, f); u32(36 + bytes); std::fwrite("WAVEfmt ", 8, 1, f); u32(16); u16(1); u16(2);
    u32(sr); u32(sr * 4); u16(4); u16(16); std::fwrite("data", 4, 1, f); u32(bytes);
    for (float s : tape) { int16_t v = int16_t(std::lround(clampf(s, -1, 1) * 32767)); std::fwrite(&v, 2, 1, f); }
    std::fclose(f);
}
// One walker on one terrain and nothing else: no effects, no movement, no envelope on the orbit, a held note.
static void bare(int terrain = 1) {
    fresh(0);
    for (int id : {kchorus, krmix, kdmix, kdrift, kwander, ktwin, ksub, kfeedback, ksizekey, kesize, kerough, kemorph, kecut, kvellevel,
                   kvelsize, kpresssize, kwheelmorph, kvib, kwheelvib, kanalog, kstereo, kmorph, kstretch, kpetaldepth, kspinrate, kspin,
                   klsize, kltravel, klmorph, klcut, kkenv, kreso})
        setp(id, 0);
    setp(kvolume, -6); setp(kaatk, 1); setp(kasus, 100); setp(kterra, float(terrain)); setp(kterrb, float(terrain));
    setp(kcutoff, 20000); setp(kftype, 0); setp(kvoices, 4); setp(ksize, 40); setp(krough, 100); setp(kx, 31); setp(ky, 64);
    setp(kstart, 0); setp(kwidth, 100); setp(kdrive, 0);
}
static std::vector<double> capture(int N, bool right = false) {
    std::vector<double> x(N);
    for (int s = 0; s < N; s += 128) { block(128); for (int i = 0; i < 128; i++) x[s + i] = right ? R[i] : L[i]; }
    return x;
}
static double power(const std::vector<double>& x, double hz) {       // Blackman-Harris window, one DFT bin
    const double pi = 3.14159265358979323846;
    int N = int(x.size());
    double re = 0, im = 0, w = 2 * pi * hz / rate;
    for (int i = 0; i < N; i++) {
        double a = 2 * pi * i / N, v = x[i] * (0.35875 - 0.48829 * std::cos(a) + 0.14128 * std::cos(2 * a) - 0.01168 * std::cos(3 * a));
        re += v * std::cos(w * i); im -= v * std::sin(w * i);
    }
    return re * re + im * im;
}
static double hz(int note) { return 440.0 * std::pow(2.0, (note - 69) / 12.0); }
static std::vector<double> held(int note) {
    block(128, {E::noteOn(0, note, 100)});
    for (int i = 0; i < 80; i++) block(128);
    return capture(16384);
}
static double db(double p) { return 10 * std::log10(p + 1e-30); }
// power between the harmonics of f0, next to the power on them
static double between(const std::vector<double>& x, double f0) {
    const int N = int(x.size());
    double on = 0, off = 0;
    for (int bin = 8; bin < N / 2; bin++) {
        double f = bin * rate / N, nearest = std::round(f / f0) * f0;
        bool harmonic = std::fabs(f - nearest) < 8 * rate / N;
        if (!harmonic && (bin % 3)) continue;           // a third of the bins between harmonics is enough
        (harmonic ? on : off) += power(x, f) * (harmonic ? 1 : 3);
    }
    return db(off / on);
}
// how much of the power is above the fundamental, and where the middle of the spectrum is (in harmonics)
static void spectrum(const std::vector<double>& x, double f0, double& overtones, double& centre) {
    double all = 0, first = power(x, f0), sum = 0;
    for (int h = 1; h * f0 < 0.45 * rate; h++) { double p = power(x, h * f0); all += p; sum += h * p; }
    overtones = db((all - first) / all + 1e-12); centre = sum / (all + 1e-30);
}
static double rmsOf(const std::vector<double>& x) { double e = 0; for (double v : x) e += v * v; return std::sqrt(e / x.size()); }

static void pitch() {
    bare();
    block(128, {E::noteOn(0, 69, 100)});
    for (int i = 0; i < 40; i++) block(128);
    auto tone = capture(131072);
    double f = 0, most = 0;
    for (double q = 439.5; q <= 440.5; q += 0.002) { double pw = power(tone, q); if (pw > most) { most = pw; f = q; } }
    std::printf("pitch: A4 = %.3f Hz\n", f);
    check(std::fabs(f - 440.0) < 0.01, "A4 is 440 Hz");
    // Spin Rate turns a stretched orbit; the note must stay where it is
    bare(); setp(kstretch, 20); setp(kspinrate, 100); setp(ksize, 30);
    block(128, {E::noteOn(0, 57, 100)});
    for (int i = 0; i < 40; i++) block(128);
    auto x = capture(65536);
    double best = 0, at = 0;
    for (double q = 216; q <= 224; q += 0.05) { double p = power(x, q); if (p > best) { best = p; at = q; } }
    std::printf("pitch with Spin Rate 100: A3 = %.2f Hz\n", at);
    check(std::fabs(at - 220.0) < 0.3, "Spin Rate does not detune");
}

static void orbitAndLand() {
    // a small orbit is a pure sine, and is still heard
    double over, centre;
    for (int t = 0; t < NT; t++) {
        bare(t); setp(ksize, 10);
        auto x = held(57);
        spectrum(x, 220, over, centre);
        double level = db(rmsOf(x) * rmsOf(x));
        std::printf("small orbit on terrain %d: overtones %.1f dB, level %.1f dB\n", t, over, level);
        if (t == 1) check(over < -18, "a small orbit is nearly a sine");
        check(level > -45, "a small orbit is audible");
    }
    // Size brightens, Rough brightens
    double last = 0;
    for (int size : {10, 30, 50, 70, 90}) {
        bare(2); setp(ksize, float(size));
        auto x = held(45);
        spectrum(x, 110, over, centre);
        std::printf("Ridge, Size %d: middle of the spectrum at harmonic %.1f, level %.1f dB\n", size, centre, db(rmsOf(x) * rmsOf(x)));
        check(centre > last, "Size brightens");
        last = centre;
    }
    last = 0;
    for (int rough : {0, 35, 70, 100}) {
        bare(7); setp(ksize, 60); setp(krough, float(rough));
        auto x = held(45);
        spectrum(x, 110, over, centre);
        std::printf("Badlands, Rough %d: middle of the spectrum at harmonic %.1f, level %.1f dB\n", rough, centre, db(rmsOf(x) * rmsOf(x)));
        check(centre > last - 0.05, "Rough brightens");
        last = centre;
    }
    // high notes stay clean: every terrain, a wide orbit, full detail
    double worst = -200;
    for (int t = 0; t < NT; t++)
        for (int note : {72, 84, 96, 103}) {
            bare(t); setp(ksize, 90); setp(kpetaldepth, t & 1 ? 60.0f : 0.0f);
            double b = between(held(note), hz(note));
            worst = std::max(worst, b);
        }
    std::printf("clean: worst power between the harmonics, C5 to G7, wide orbit, every terrain: %.1f dB\n", worst);
    check(worst < -50, "high notes do not alias");
    // Morph: at 0 it is A, at 100 it is B, in between neither
    bare(0); setp(kterrb, 6); auto a = held(57);
    bare(6); auto b = held(57);
    bare(0); setp(kterrb, 6); setp(kmorph, 100); auto m1 = held(57);
    bare(0); setp(kterrb, 6); setp(kmorph, 50); auto m5 = held(57);
    double dA = 0, dB = 0, dM = 0;
    for (int h = 1; h < 20; h++) {
        double pa = db(power(a, 220.0 * h) + 1e-9), pb = db(power(b, 220.0 * h) + 1e-9);
        dB += std::fabs(db(power(m1, 220.0 * h) + 1e-9) - pb); dA += std::fabs(pa - pb);
        dM += std::fabs(db(power(m5, 220.0 * h) + 1e-9) - pa);
    }
    std::printf("morph: A and B differ by %.0f dB over 19 harmonics, Morph 100 is %.1f dB from B, Morph 50 is %.0f dB from A\n", dA, dB, dM);
    check(dA > 20 && dB < 1.0 && dM > 5, "Morph blends A into B");
}

static void voices() {
    // Stereo: off = the same left and right, on = different
    bare(8); block(128, {E::noteOn(0, 57, 100)});
    for (int i = 0; i < 40; i++) block(128);
    double diff = 0, sum = 0;
    for (int k = 0; k < 40; k++) { block(128); for (int i = 0; i < 128; i++) { diff += std::fabs(L[i] - R[i]); sum += std::fabs(L[i]) + std::fabs(R[i]); } }
    check(diff < 1e-6 * sum + 1e-9, "Stereo 0 is mono");
    bare(8); setp(kstereo, 100); block(128, {E::noteOn(0, 57, 100)});
    for (int i = 0; i < 40; i++) block(128);
    diff = sum = 0; double eL = 0, eR = 0;
    for (int k = 0; k < 80; k++) { block(128); for (int i = 0; i < 128; i++) { diff += std::fabs(L[i] - R[i]); sum += std::fabs(L[i]) + std::fabs(R[i]); eL += L[i] * L[i]; eR += R[i] * R[i]; } }
    std::printf("stereo: left - right is %.0f %% of the signal, balance %+.2f dB\n", 200 * diff / sum, db(eL / eR));
    check(diff > 0.05 * sum, "Stereo spreads");
    check(std::fabs(db(eL / eR)) < 2.5, "Stereo stays balanced");
    // Twin: beats
    bare(1); setp(ktwin, 50); block(128, {E::noteOn(0, 57, 100)});
    for (int i = 0; i < 40; i++) block(128);
    float lo = 9, hi = 0;
    for (int k = 0; k < 600; k++) { block(128); float e = 0; for (int i = 0; i < 128; i++) e += L[i] * L[i] + R[i] * R[i]; lo = std::min(lo, e); hi = std::max(hi, e); }
    std::printf("twin: loudness moves by %.1f dB\n", db(hi / (lo + 1e-12)));
    check(hi > 1.3f * lo, "Twin beats");
    // Sub: an octave down
    bare(1); setp(ksub, 100);
    auto sb = held(69);
    std::printf("sub: 220 Hz is %.1f dB next to 440 Hz\n", db(power(sb, 220) / power(sb, 440)));
    check(power(sb, 220) > 0.05 * power(sb, 440), "Sub is an octave down");
    // Feedback: more overtones on rough ground, and never noise
    double o0, o1, c0, c1 = 0;
    std::printf("feedback 0 to 100 %%, middle of the spectrum:");
    bool brighter = false, note = true;
    for (int t : {1, 2, 4, 6, 7, 9}) {
        bare(t); setp(ksize, 40); spectrum(held(45), 110, o0, c0);
        bare(t); setp(ksize, 40); setp(kfeedback, 100); spectrum(held(45), 110, o1, c1);
        std::printf(" terrain %d: %.1f to %.1f,", t, c0, c1);
        if (c1 > 1.3 * c0) brighter = true;
        if (c1 > 3 * c0 + 2) note = false;
    }
    std::printf("\n");
    check(brighter, "Feedback brightens");
    check(note, "Feedback stays a note");
    // Filter: a low-pass at 500 Hz takes the top off, a high-pass takes the bottom off
    bare(2); setp(ksize, 70); auto open = held(45);
    bare(2); setp(ksize, 70); setp(kcutoff, 500); auto lp = held(45);
    bare(2); setp(ksize, 70); setp(kcutoff, 500); setp(kftype, 1); auto lp4 = held(45);
    bare(2); setp(ksize, 70); setp(kcutoff, 2000); setp(kftype, 3); auto hp = held(45);
    double top = db(power(lp, 2200) / power(open, 2200)), top4 = db(power(lp4, 2200) / power(open, 2200)), low = db(power(hp, 110) / power(open, 110));
    std::printf("filter: 2.2 kHz through Low 12 at 500 Hz %.1f dB, Low 24 %.1f dB; 110 Hz through High at 2 kHz %.1f dB\n", top, top4, low);
    check(top < -18 && top > -32 && top4 < -40 && low < -40, "the filter filters");
}

// the largest jump between two samples, next to the largest sample
static float jumpy(int blocks, const std::function<void(int)>& every) {
    float worst = 0, prev = L[127], peak = 1e-9f;
    for (int k = 0; k < blocks; k++) {
        every(k);
        block(128);
        for (int i = 0; i < 128; i++) { worst = std::max(worst, std::fabs(L[i] - prev)); peak = std::max(peak, std::fabs(L[i])); prev = L[i]; }
    }
    return worst / peak;
}
static void smooth() {
    // a held low note: its own largest step is small, and moving things must not add a click
    auto base = [&] { bare(8); setp(ksize, 35); block(128, {E::noteOn(0, 45, 100)}); for (int i = 0; i < 60; i++) block(128); };
    base(); float still = jumpy(300, [](int) {});
    uint32_t r = 7;
    auto rnd = [&] { r = r * 1664525u + 1013904223u; return (r >> 8) * (1.0f / 16777216.0f); };
    base(); float moved = jumpy(300, [&](int k) { if (k % 7 == 0) { setp(kx, 100 * rnd()); setp(ky, 100 * rnd()); } });
    base(); float land = jumpy(300, [&](int k) { if (k % 9 == 0) { setp(kterra, float(int(rnd() * NT))); } });
    base(); float sized = jumpy(300, [&](int k) { if (k % 5 == 0) { setp(ksize, 5 + 60 * rnd()); setp(kspin, 360 * rnd()); setp(kstretch, 200 * rnd() - 100); } });
    base(); setp(kdrift, 100); float wind = jumpy(300, [](int) {});
    std::printf("smooth: largest step / peak: still %.3f, X and Y jumping %.3f, terrain switching %.3f, size / spin / stretch jumping %.3f, full Drift %.3f\n",
                still, moved, land, sized, wind);
    check(moved < still * 2.5f + 0.05f && land < still * 2.5f + 0.08f && sized < still * 3.0f + 0.08f && wind < still * 2.5f + 0.05f, "moving the orbit does not click");
}

static void programs(bool wavs) {
    FILE* levels = std::fopen("build/levels.txt", "w");
    check(levels, "build/levels.txt");
    int count = plugin->numPrograms();
    for (int index = 0; index < count; index++) {
        fresh(index);
        std::string name = plugin->programName(index);
        bool mono = plugin->get(kvoices) < 1.5f;
        double eL = 0, eR = 0, tail = 0; float peak = 0;
        const int hold = int(3.0 * rate), total = int(5.0 * rate);
        record = wavs; tape.clear();
        std::vector<double> mid;
        for (int s = 0; s < total; s += 128) {
            if (s == 0 && mono) block(128, {E::noteOn(0, 36, 100)});
            else if (s == 0) block(128, {E::noteOn(0, 48, 100), E::noteOn(0, 55, 100), E::noteOn(0, 60, 100), E::noteOn(0, 64, 100)});
            else if (mono && s / 128 == hold / 256) block(128, {E::noteOn(0, 41, 100), E::noteOff(0, 36)});
            else if (s / 128 == hold / 128) block(128, {E::noteOff(0, 41), E::noteOff(0, 36), E::noteOff(0, 48), E::noteOff(0, 55), E::noteOff(0, 60), E::noteOff(0, 64)});
            else block(128);
            if (s < hold)
                for (int i = 0; i < 128; i++) {
                    eL += L[i] * L[i]; eR += R[i] * R[i];
                    peak = std::max(peak, std::max(std::fabs(L[i]), std::fabs(R[i])));
                    if (s >= int(0.5 * rate) && mid.size() < 32768) mid.push_back(0.5 * (L[i] + R[i]));
                }
        }
        if (wavs) { wav(("build/demo/" + name + ".wav").c_str()); }
        record = false;
        for (int s = 0; s < int(40 * rate); s += 512) block(512);
        for (int i = 0; i < 512; i++) tail = std::max(tail, double(std::fabs(L[i]) + std::fabs(R[i])));
        // where the weight of the sound is, in Hz (a rough brightness figure, for the bank's author)
        double num = 0, den = 0;
        for (double f = 40; f < 16000; f *= 1.0293) { double p = power(mid, f) * f; num += p * f; den += p; }
        double rms = 10 * std::log10((eL + eR) / (2.0 * hold) + 1e-20), bal = 10 * std::log10((eL + 1e-20) / (eR + 1e-20));
        std::printf("%-18s RMS %6.1f dB  peak %5.2f  L-R %+4.1f dB  centre %5.0f Hz  rest %.1e\n", name.c_str(), rms, peak, bal, num / (den + 1e-30), tail);
        std::fprintf(levels, "LEVEL\t%s\t%.2f\t%.3f\t%.2f\n", name.c_str(), rms, peak, bal);
        check(rms > -45, "audible");
        check(peak < 0.98f, "under full scale");
        check(std::fabs(bal) < 3.0, "balanced left and right");
        check(tail < 2e-3, "silent 40 s after release");
    }
    std::fclose(levels);
}

static void display() {
    fresh(0);
    float last[Count];
    auto snap = [&] { for (int j = kSound; j < Count; j++) last[j] = plugin->get(j); };
    auto changed = [&] { int n = 0; for (int j = kSound; j < Count; j++) n += plugin->get(j) != last[j]; return n; };
    auto onFrames = [&] {
        for (int j = kSound; j < Count; j++) {
            float steps = j == kmapa ? NT - 1.0f : j == kmapb ? float(NT) : j == kalt ? kAltLevels - 1.0f : j >= ks01 ? kScopeLevels - 1.0f : 255.0f;
            float f = plugin->get(j) * steps;
            check(std::fabs(f - std::round(f)) < 1e-3f, "display values sit on film-strip frames");
        }
    };
    snap();
    block(128, {E::noteOn(0, 60, 100), E::noteOn(0, 67, 100)});
    for (int s = 0; s < int(1.9 * rate); s += 128) block(128);
    check(changed() == 0, "display quiet for 2 s after a load");
    int most = 0, total = 0;
    for (int s = 0; s < int(4 * rate); s += 128) {
        if (s / 128 == 300) block(128, {E::noteOn(0, 72, 110)});
        snap(); block(128); int n = changed(); most = std::max(most, n); total += n;
    }
    onFrames();
    std::printf("display: %d reports in 4 s of playing, at most %d in a block\n", total, most);
    check(total >= 60, "display moves while notes play");
    check(most <= 8 && total <= 4 * 30 * 8, "display stays inside its budget");
    // the walker goes round: its place changes over a lap
    float x0 = plugin->get(khx), y0 = plugin->get(khy), walked = 0;
    for (int s = 0; s < int(3 * rate); s += 128) { block(128); walked = std::max(walked, std::fabs(plugin->get(khx) - x0) + std::fabs(plugin->get(khy) - y0)); }
    check(walked > 0.05f, "the walker walks");
    // a value a finger changed on a display pad is put back
    setp(kd01x, 0.123f);
    for (int s = 0; s < int(1.0 * rate); s += 128) block(128);
    onFrames();
    block(128, {E::noteOff(0, 60), E::noteOff(0, 67), E::noteOff(0, 72)});
    for (int s = 0; s < int(30 * rate); s += 512) block(512);
    // in silence nothing moves, and turning a knob moves the dots
    snap();
    for (int s = 0; s < int(1.0 * rate); s += 512) block(512);
    check(changed() == 0, "the display rests in silence");
    setp(ksize, 80); setp(kterra, 5); setp(kmorph, 0);
    for (int s = 0; s < int(1.0 * rate); s += 512) block(512);
    check(changed() > 6, "the display follows the knobs in silence");
    check(std::fabs(plugin->get(kmapa) * (NT - 1) - 5) < 1e-3f, "the map shows Terrain A");
    onFrames();
}

static void stress() {
    uint32_t r = 22222;
    auto rnd = [&] { r = r * 1664525u + 1013904223u; return (r >> 8) * (1.0f / 16777216.0f); };
    for (double sr : {44100.0, 48000.0, 96000.0}) {
        rate = sr;
        fresh(0);
        int held[8] = {0};
        for (long s = 0; s < long(12 * sr);) {
            int n = 1 + int(rnd() * rnd() * 511);
            for (int k = 0; k < 6; k++) {
                int j = int(rnd() * kSound);
                const auto& d = plugin->param(j);
                setp(j, d.min + rnd() * (d.max - d.min));
            }
            if (rnd() < 0.02f) plugin->setProgram(int(rnd() * plugin->numPrograms()));
            if (rnd() < 0.004f) plugin->reset();
            if (rnd() < 0.01f) { playing = !playing; ppq = rnd() * 64; }
            if (rnd() < 0.01f) bpm = 30 + rnd() * 300;
            int slot = int(rnd() * 8), note = 12 + int(rnd() * 108);
            if (rnd() < 0.5f) {
                if (held[slot]) block(n, {E::noteOff(0, held[slot])});
                else block(n, {E::noteOn(0, note, 1 + int(rnd() * 126), int(rnd() * n)), E::cc(0, 1, int(rnd() * 127)), E::cc(0, 64, rnd() < 0.3f ? 127 : 0)});
                held[slot] = held[slot] ? 0 : note;
            } else block(n);
            s += n;
        }
    }
    rate = 44100; bpm = 120; playing = false;
    std::printf("stress: random parameters, programs, resets, tempo, transport and notes at 44.1 / 48 / 96 kHz passed\n");
}

static void retrigger() {
    fresh(0);
    float worst = 0, prev = 0, peak = 0;
    for (int hit = 0; hit < 12; hit++) {
        block(128, {E::noteOn(0, 57, 120)});
        for (int k = 0; k < 20; k++) {
            if (k) block(128);
            for (int i = 0; i < 128; i++) { worst = std::max(worst, std::fabs(L[i] - prev)); peak = std::max(peak, std::fabs(L[i])); prev = L[i]; }
        }
    }
    std::printf("played again: largest step %.4f against a peak of %.3f\n", worst, peak);
    check(worst < 0.5f * peak + 0.02f, "notes played again do not pop");
}

static void speed() {
    struct Case { const char* what; int voices; bool all; int a, b; };
    for (const Case& c : {Case{"4 voices, one terrain", 2, false, 7, 10}, Case{"4 voices, Greasy (24 waves)", 2, false, 12, 10}, Case{"8 voices, two terrains half blended, Twin, Petals, Feedback, Sub, Low 24", 4, true, 7, 10},
                          Case{"the same, Greasy blended with Fjord", 4, true, 12, 10}}) {
        bare(c.a);
        setp(kvoices, float(c.voices)); setp(kstereo, 45);
        if (c.all) {
            setp(kterrb, float(c.b)); setp(kmorph, 50); setp(ktwin, 50); setp(kpetaldepth, 40); setp(kfeedback, 30); setp(ksub, 50);
            setp(kftype, 1); setp(kcutoff, 6000); setp(kdrift, 30); setp(kchorus, 30); setp(krmix, 30); setp(kdmix, 20);
        }
        block(128);
        std::vector<E> on;
        for (int i = 0; i < 8; i++) on.push_back(E::noteOn(0, 36 + 5 * i, 100));
        mpc::ProcessContext cx;
        cx.outputs = out; cx.numOutputs = 2; cx.numFrames = 128; cx.midi = on.data(); cx.numMidiEvents = 8; cx.sampleRate = rate;
        plugin->process(cx);
        spent = 0; rendered = 0;
        for (int s = 0; s < int(8 * rate); s += 128) block(128);
        std::printf("speed: %s: %.2f %% of one core of this computer (%.0f x real time)\n", c.what,
                    100 * spent / (rendered / rate), rendered / rate / spent);
    }
}

int main(int argc, char** argv) {
    bool wavs = argc > 1 && !std::strcmp(argv[1], "--wav");
    plugin = new Contourz();
    if (argc > 1 && !std::strcmp(argv[1], "--voices")) { voices(); return 0; }      // a quick look while tuning
    pitch();
    orbitAndLand();
    voices();
    smooth();
    programs(wavs);
    display();
    retrigger();
    stress();
    speed();
    std::printf("probe: all checks passed\n");
    return 0;
}
