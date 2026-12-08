// DSP tests for src/gen_engine.h (no plugin framework). Build: python tools/run_tests.py (or tools/build_all.py).
#include "gen_engine.h"
#include "gen_params.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <vector>

using namespace gen;
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { ++fails; std::printf("FAIL line %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static const float FS = 48000.0f;
static const int B = 128;

// A clean machine: everything that colours the sound down.
static Settings clean()
{
    Settings s;
    s.wow = 0; s.flutter = 0; s.saturate = 0; s.failure = 0; s.model = 0; s.volume = 64; s.noise = 0; s.mechNoise = 64;
    return s;
}

struct Run
{
    Engine e;
    std::vector<float> L, R;
    explicit Run(const Settings& s) { e.set(s); e.prepare(FS); }
    void feed(int n, const std::function<float(int)>& f, const Settings& s, const std::function<float(int)>& fr = nullptr)
    {
        L.assign((size_t)n, 0.0f); R.assign((size_t)n, 0.0f);
        std::vector<float> a(B), b(B);
        for (int i = 0; i < n; i += B)
        {
            const int m = std::min(B, n - i);
            for (int k = 0; k < m; ++k) { a[k] = f(i + k); b[k] = fr ? fr(i + k) : a[k]; }
            e.set(s);
            e.process(a.data(), b.data(), a.data(), b.data(), m);
            for (int k = 0; k < m; ++k) { L[i + k] = a[k]; R[i + k] = b[k]; }
        }
    }
    float rms(int from, int to, int ch = 2) const
    {
        double s = 0; int c = 0;
        for (int i = from; i < to; ++i)
        {
            if (ch != 1) { s += (double)L[i] * L[i]; ++c; }
            if (ch != 0) { s += (double)R[i] * R[i]; ++c; }
        }
        return (float)std::sqrt(s / std::max(1, c));
    }
    bool finite() const
    {
        for (size_t i = 0; i < L.size(); ++i) if (!std::isfinite(L[i]) || !std::isfinite(R[i]) || std::fabs(L[i]) > 1.0001f || std::fabs(R[i]) > 1.0001f) return false;
        return true;
    }
};

static float db(float a, float b) { return 20.0f * std::log10(std::max(a, 1e-9f) / std::max(b, 1e-9f)); }
static std::function<float(int)> sine(float hz, float amp = 0.25f) { return [=](int i) { return amp * std::sin(2.0f * kPi * hz * (float)i / FS); }; }

// Gain of the engine for a sine at hz (after settling).
static float gainAt(Settings s, float hz)
{
    Run r(s);
    r.feed(24000, sine(hz), s);
    return db(r.rms(12000, 24000), 0.25f / std::sqrt(2.0f));
}

static int zeroCrossings(const std::vector<float>& x, int from, int to)
{
    int z = 0;
    for (int i = from + 1; i < to; ++i) z += (x[(size_t)i - 1] < 0.0f) != (x[(size_t)i] < 0.0f);
    return z;
}

// BENT page (0.2.0): with Bend down every bend knob is ignored (bit-identical to stock); Bend up with every bend at rest
// is still the stock machine; each bend changes the sound; all of them at once stay finite and bounded everywhere.
static void testBend()
{
    Settings s; s.wow = 40; s.flutter = 30; s.failure = 30; s.noise = 1;
    Settings b = s; b.bCapstan = 10; b.bPinch = 127; b.bAzimuth = 127; b.bDemag = 127; b.bWhack = 127; b.bHeadSw = 127; b.bBatt = 2;
    auto same = [](const Run& x, const Run& y) {
        for (size_t i = 0; i < x.L.size(); ++i) if (x.L[i] != y.L[i] || x.R[i] != y.R[i]) return false;
        return true;
    };
    {
        Run r0(s), r1(b);
        r0.feed(96000, sine(220.0f), s);
        r1.feed(96000, sine(220.0f), b);
        CHECK(same(r0, r1), "bend knobs change the sound while Bend is down");
        Settings rest = s; rest.bend = true;
        Run r2(rest);
        r2.feed(96000, sine(220.0f), rest);
        CHECK(same(r0, r2), "Bend up with every bend at rest is not the stock machine");
    }
    // each bend on its own changes the sound
    struct K { const char* name; std::function<void(Settings&)> set; };
    const K ks[] = { { "capstan", [](Settings& x) { x.bCapstan = 20; } }, { "pinch", [](Settings& x) { x.bPinch = 127; } },
                     { "azimuth", [](Settings& x) { x.bAzimuth = 127; } }, { "demag", [](Settings& x) { x.bDemag = 127; } },
                     { "whack", [](Settings& x) { x.bWhack = 127; } }, { "head sw", [](Settings& x) { x.bHeadSw = 127; } },
                     { "batt 6V", [](Settings& x) { x.bBatt = 1; } }, { "batt 3V", [](Settings& x) { x.bBatt = 2; } } };
    Settings c = clean(); c.bend = true;
    Run ref(c);
    ref.feed(240000, sine(220.0f, 0.5f), c);
    for (const K& k : ks)
    {
        Settings x = c; k.set(x);
        Run r(x);
        r.feed(240000, sine(220.0f, 0.5f), x);
        double d = 0;
        for (size_t i = 0; i < r.L.size(); ++i) d += std::fabs(r.L[i] - ref.L[i]) + std::fabs(r.R[i] - ref.R[i]);
        CHECK(d / (double)r.L.size() > 1e-3 && r.finite(), "%s does nothing (mean diff %.6f)", k.name, d / (double)r.L.size());
    }
    // CAPSTAN is varispeed: +12 st doubles the pitch, -12 st halves it (once the motor has spun up / down)
    {
        Settings x = clean(); x.bend = true; x.bCapstan = 127;
        Run up(x);
        up.feed(96000, sine(500.0f), x);
        x.bCapstan = 0;
        Run dn(x);
        dn.feed(96000, sine(500.0f), x);
        const int zu = zeroCrossings(up.L, 48000, 96000), zd = zeroCrossings(dn.L, 48000, 96000);
        CHECK(zu > 1800 && zu < 2200, "capstan +12 st: %d zero crossings in 1 s, want ~2000", zu);
        CHECK(zd > 420 && zd < 580, "capstan -12 st: %d zero crossings in 1 s, want ~500", zd);
        CHECK(std::fabs(up.e.bendSpeed() - 2.0f) < 0.01f && std::fabs(dn.e.bendSpeed() - 0.5f) < 0.01f, "motor speed %.3f / %.3f",
              up.e.bendSpeed(), dn.e.bendSpeed());
        // back to stock: the motor glides home and the head catches up (latency back to the stock 3 samples)
        x.bCapstan = 64;
        dn.feed(480000, sine(500.0f), x);
        double err = 0;
        for (int i = 470000; i < 480000; ++i) err += std::fabs(dn.L[(size_t)i] - sine(500.0f)(i - 3));
        CHECK(err / 10000 < 0.01, "capstan back at stock does not catch up (err %.4f)", err / 10000);
    }
    // BATT 3V stalls: the motor sometimes nearly stops
    {
        Settings x = clean(); x.bend = true; x.bBatt = 2;
        Run r(x);
        float lo = 2.0f;
        for (int k = 0; k < 200; ++k) { r.feed(2400, sine(220.0f, 0.8f), x); lo = std::min(lo, r.e.bendSpeed()); }
        CHECK(lo < 0.3f, "3V never stalls (slowest %.2f)", lo);
    }
    // everything at once, in every mode, both ends of the capstan: finite and bounded
    bool ok = true;
    for (int cl = 0; cl < 2; ++cl)
        for (int am = 0; am < 3; ++am)
            for (int cap : { 0, 127 })
            {
                Settings x = b; x.bend = true; x.classic = cl; x.auxMode = am; x.aux = true; x.auxOnset = 0; x.bCapstan = (float)cap;
                x.wow = x.flutter = x.failure = 127; x.saturate = 127; x.inputGain = 2; x.spread = true; x.dry = 2; x.noise = 2;
                x.mechNoise = 0; x.crinkle = 127;
                Run r(x);
                r.feed(48000, sine(220.0f, 0.9f), x);
                x.aux = false;
                r.feed(96000, sine(220.0f, 0.9f), x);
                ok = ok && r.finite();
            }
    CHECK(ok, "bent: non-finite or unbounded output somewhere");
}

int main()
{
    // --- clean machine: unity, 3 samples behind ---
    {
        Settings s = clean();
        Run r(s);
        r.feed(9600, sine(440.0f), s);
        const float g = db(r.rms(4800, 9600), 0.25f / std::sqrt(2.0f));
        CHECK(std::fabs(g) < 0.5f, "clean machine gain %.2f dB", g);
        double err = 0;
        for (int i = 4800; i < 9600; ++i) err += std::fabs(r.L[i] - sine(440.0f)(i - 3));
        CHECK(err / 4800 < 0.01, "clean machine is not the input 3 samples late (err %.4f)", err / 4800);
    }
    // --- volume: noon unity, max about 2x, min silent ---
    {
        Settings s = clean(); s.volume = 127;
        const float g = gainAt(s, 440.0f);
        CHECK(std::fabs(g - 6.0f) < 0.6f, "volume max %.2f dB, want ~ +6", g);
        s.volume = 0;
        CHECK(gainAt(s, 440.0f) < -80.0f, "volume 0 not silent");
    }
    // --- dry: unity dry adds the clean signal ---
    {
        Settings s = clean(); s.dry = 2; s.volume = 0;
        CHECK(std::fabs(gainAt(s, 440.0f)) < 0.3f, "dry unity alone is not unity");
        s.dry = 1;
        CHECK(gainAt(s, 440.0f) < -6.0f, "dry small is too loud");
    }
    // --- bypass is exact ---
    {
        Settings s; s.engage = false; s.wow = 127; s.failure = 127; s.noise = 2;
        Run r(s);
        r.feed(4800, sine(300.0f), s);
        double err = 0;
        for (int i = 0; i < 4800; ++i) err += std::fabs(r.L[i] - sine(300.0f)(i));
        CHECK(err < 1e-3, "bypass is not the input (err %.6f)", err);
    }
    // --- models: Off is flat; the toy recorder has no lows, the third VHS generation no highs ---
    {
        Settings s = clean();
        for (float hz : { 60.0f, 1000.0f, 8000.0f }) CHECK(std::fabs(gainAt(s, hz)) < 1.0f, "model Off not flat at %.0f Hz", hz);
        s.model = 91;   // Toy
        CHECK(gainAt(s, 100.0f) < -15.0f, "toy keeps lows (%.1f dB at 100 Hz)", gainAt(s, 100.0f));
        CHECK(gainAt(s, 1000.0f) > 0.0f, "toy has no mid honk");
        s.model = 33;   // VHS G3
        CHECK(gainAt(s, 10000.0f) < -12.0f, "VHS G3 keeps highs (%.1f dB at 10 kHz)", gainAt(s, 10000.0f));
        s.model = 15; const float g1 = gainAt(s, 7000.0f);
        s.model = 24; const float g2 = gainAt(s, 7000.0f);
        s.model = 33; const float g3 = gainAt(s, 7000.0f);
        CHECK(g1 > g2 && g2 > g3, "VHS generations do not get duller: %.1f %.1f %.1f", g1, g2, g3);
        CHECK(modelOf(0) == 0 && modelOf(15) == 1 && modelOf(53) == 5 && modelOf(127) == 12 && modelOf(105) == 10, "model steps");
        // AUX FILTER bypasses the model
        s.model = 91; s.aux = true; s.auxMode = kAuxFilter; s.auxOnset = 0;
        CHECK(std::fabs(gainAt(s, 100.0f)) < 1.0f, "AUX FILTER does not bypass the model");
    }
    // --- wow / flutter move the pitch; nothing at 0 ---
    {
        Settings s = clean(); s.wow = 127;
        Run r(s);
        r.feed(96000, sine(1000.0f), s);
        double diff = 0;
        for (int i = 48000; i < 96000; ++i) diff += std::fabs(r.L[i] - sine(1000.0f)(i - 3));
        CHECK(diff / 48000 > 0.05, "wow 127 hardly changes the signal (%.4f)", diff / 48000);
        // zero-crossing rate wanders (pitch moves)
        int minZ = 1 << 30, maxZ = 0;
        for (int b = 2; b < 20; ++b)
        {
            int z = 0;
            for (int i = b * 4800; i < (b + 1) * 4800; ++i) z += (r.L[i - 1] < 0.0f) != (r.L[i] < 0.0f);
            minZ = std::min(minZ, z); maxZ = std::max(maxZ, z);
        }
        CHECK(maxZ - minZ >= 2, "wow does not move the pitch (zero crossings %d..%d)", minZ, maxZ);
        s.wow = 0; s.flutter = 127;
        Run f(s);
        f.feed(48000, sine(1000.0f), s);
        CHECK(f.finite(), "flutter output not finite");
    }
    // --- AUX STOP: the tape slows to a halt, then comes back ---
    {
        Settings s = clean(); s.aux = true; s.auxMode = kAuxStop; s.auxOnset = 0;
        Run r(s);
        r.feed(48000, sine(440.0f), s);
        CHECK(r.rms(24000, 48000) < 0.01f, "tape stop still plays (%.4f)", r.rms(24000, 48000));
        CHECK(r.e.speed() < 0.01f, "tape speed %.3f after stop", r.e.speed());
        s.aux = false;
        r.feed(96000, sine(440.0f), s);
        CHECK(std::fabs(db(r.rms(72000, 96000), 0.25f / std::sqrt(2.0f))) < 1.0f, "tape does not come back after stop");
        CHECK(r.e.tapeDelaySamples() < 50.0, "tape stop never caught up (%.0f samples behind)", r.e.tapeDelaySamples());
    }
    // --- FAILURE: drops at the top of the knob, none with DROP BYP ---
    {
        Settings s = clean(); s.failure = 127; s.crinkle = 0; s.snagByp = true;
        Run r(s);
        r.feed(480000, sine(440.0f), s);
        int deep = 0;
        for (int b = 0; b < 1000; ++b) if (r.rms(b * 480, b * 480 + 480) < 0.05f) ++deep;
        CHECK(deep > 5, "failure 127 makes no drops (%d deep windows)", deep);
        s.dropByp = true;
        Run q(s);
        q.feed(480000, sine(440.0f), s);
        int deepq = 0;
        for (int b = 0; b < 1000; ++b) if (q.rms(b * 480, b * 480 + 480) < 0.05f) ++deepq;
        CHECK(deepq == 0, "DROP BYP still drops (%d)", deepq);
        // SPREAD: the two channels fail differently
        s.dropByp = false; s.spread = true;
        Run sp(s);
        sp.feed(480000, sine(440.0f), s);
        double d = 0; for (size_t i = 0; i < sp.L.size(); ++i) d += std::fabs(sp.L[i] - sp.R[i]);
        CHECK(d / (double)sp.L.size() > 0.005, "SPREAD: L and R fail together");
        // the crinkle/pop sound is heard with no input
        s = clean(); s.failure = 100; s.crinkle = 127;
        Run c(s);
        c.feed(96000, [](int) { return 0.0f; }, s);
        CHECK(c.rms(0, 96000) > 1e-4f, "no crinkle sound in silence");
    }
    // --- noise: none / mild / heavy, hum, HUM BYP ---
    {
        Settings s = clean();
        auto lvl = [&](const Settings& t) { Run r(t); r.feed(48000, [](int) { return 0.0f; }, t); return 20.0f * std::log10(std::max(1e-9f, r.rms(24000, 48000))); };
        CHECK(lvl(s) < -150.0f, "NOISE none is not silent (%.1f dB)", lvl(s));
        s.noise = 1; const float mild = lvl(s);
        s.noise = 2; const float heavy = lvl(s);
        CHECK(mild > -65.0f && mild < -50.0f, "mild hiss %.1f dB", mild);
        CHECK(heavy > -46.0f && heavy < -34.0f, "heavy hiss %.1f dB", heavy);
        s.hiss = 0; s.mechNoise = 127; const float hum = lvl(s);
        CHECK(hum > -50.0f, "no hum (%.1f dB)", hum);
        s.humByp = true;
        CHECK(lvl(s) < -150.0f, "HUM BYP leaves noise");
        s.humByp = false; s.mechNoise = 0;
        CHECK(lvl(s) > -60.0f, "no VCR noise");
    }
    // --- NOISE GATE (0.3.0): silent with no input, noise back with input, gone again ~1 s after it stops ---
    {
        Settings s = clean(); s.noise = 2; s.mechNoise = 127; s.failure = 100; s.crinkle = 127;
        const float ref = [&] { Run r(s); r.feed(48000, [](int) { return 0.0f; }, s); return r.rms(24000, 48000); }();
        s.noiseGate = true;
        Run g(s);
        g.feed(48000, [](int) { return 0.0f; }, s);
        CHECK(g.rms(0, 48000) < 1e-7f, "gate on: noise in silence (%.2e)", g.rms(0, 48000));
        // 1 s of a quiet sine, then 2 s of silence: the hiss rides on the sine, then fades out
        Settings q = clean(); q.noise = 2; q.noiseGate = true;
        Settings q0 = q; q0.noiseGate = false;
        auto burst = [](int i) { return i < 48000 ? 0.01f * std::sin(2.0f * kPi * 440.0f * (float)i / FS) : 0.0f; };
        Run on(q), off(q0);
        on.feed(144000, burst, q); off.feed(144000, burst, q0);
        // while audio plays the gate sits at exactly 1. The outputs still differ by float rounding: the first 3 ms (gate
        // opening) leave the model EQ's 10 Hz high-pass on another rounding path, about -90 dB. Allow -80 dB.
        float d = 0; for (int i = 24000; i < 44000; ++i) d = std::max(d, std::fabs(on.L[i] - off.L[i]));
        {
            Engine e; e.set(q); e.prepare(FS);
            float a[32], b[32], mn = 2.0f;
            for (int i = 0; i < 48000; i += 32)
            {
                for (int k = 0; k < 32; ++k) a[k] = b[k] = burst(i + k);
                e.set(q); e.process(a, b, a, b, 32);
                if (i > 4800) mn = std::min(mn, e.gateGain());
            }
            CHECK(mn == 1.0f, "gate dips while audio plays (min %.6f)", mn);
        }
        CHECK(d < 1e-4f, "gate changes the sound while audio plays (max diff %.2e)", d);
        // hold 0.3 s + fade: by 1 s after the input stops the noise is below -100 dBFS
        CHECK(on.rms(96000, 144000) < 1e-5f, "gate never closes after the input stops (%.2e)", on.rms(96000, 144000));
        CHECK(off.rms(96000, 144000) > 1e-3f && ref > 1e-3f, "gate off is not the always-on machine");
        CHECK(on.finite() && g.finite(), "gate output not finite");
    }
    // --- saturation: more drive, more harmonics; level roughly kept ---
    {
        Settings s = clean(); s.saturate = 127; s.inputGain = 2;
        Run r(s);
        r.feed(48000, sine(200.0f, 0.5f), s);
        CHECK(r.finite(), "saturation output not finite");
        const float g = db(r.rms(24000, 48000), 0.5f / std::sqrt(2.0f));
        CHECK(g > -12.0f && g < 6.0f, "saturated level %.1f dB", g);
        // distortion: compare against the best-fit sine
        double ss = 0, sc = 0;
        for (int i = 24000; i < 48000; ++i) { ss += r.L[i] * std::sin(2 * kPi * 200 * i / FS); sc += r.L[i] * std::cos(2 * kPi * 200 * i / FS); }
        const double a = 2 * ss / 24000, b = 2 * sc / 24000;
        double res = 0;
        for (int i = 24000; i < 48000; ++i) { const double e = r.L[i] - a * std::sin(2 * kPi * 200 * i / FS) - b * std::cos(2 * kPi * 200 * i / FS); res += e * e; }
        CHECK(std::sqrt(res / 24000) > 0.03, "saturate 127 adds no distortion");
    }
    // --- CLASSIC: LP / HP / GEN, freeze ---
    {
        Settings s = clean(); s.classic = true; s.model = 127; s.failure = 0; s.saturate = 127;
        CHECK(std::fabs(gainAt(s, 1000.0f)) < 2.0f, "classic open filters not flat (%.1f)", gainAt(s, 1000.0f));
        s.model = 30;   // LP low
        CHECK(gainAt(s, 6000.0f) < -20.0f, "classic LP does not cut highs");
        s.model = 127; s.failure = 90;   // HP high
        CHECK(gainAt(s, 100.0f) < -20.0f, "classic HP does not cut lows");
        s.failure = 0; s.saturate = 0;   // GEN 1.2 kHz: aliasing, the 3 kHz tone folds down
        Run g(s);
        g.feed(24000, sine(3000.0f), s);
        CHECK(g.finite() && g.rms(12000, 24000) > 0.01f, "GEN low silent or broken");
        // freeze: AUX FAIL + DROP BYP + SNAG BYP holds the sound after the input stops
        Settings z = clean(); z.classic = true; z.model = 127; z.saturate = 127; z.auxMode = kAuxFail; z.dropByp = true; z.snagByp = true;
        z.auxOnset = 0;
        Run fz(z);
        fz.feed(24000, sine(330.0f), z);
        z.aux = true;
        fz.feed(4800, sine(330.0f), z);
        CHECK(fz.e.frozen(), "freeze did not engage");
        fz.feed(48000, [](int) { return 0.0f; }, z);
        CHECK(fz.rms(24000, 48000) > 0.05f, "freeze lets go of the sound (%.4f)", fz.rms(24000, 48000));
        z.aux = false;
        fz.feed(24000, [](int) { return 0.0f; }, z);
        CHECK(fz.rms(12000, 24000) < 1e-3f, "freeze does not release");
    }
    // --- MISO: mono in, stereo out ---
    {
        Settings s = clean(); s.miso = true;
        Run r(s);
        r.feed(9600, sine(500.0f), s, [](int) { return 0.0f; });
        CHECK(r.rms(4800, 9600, 1) > 0.1f, "MISO: right is silent");
    }
    // --- DRY TYPE: the dry goes through the model too ---
    {
        Settings s = clean(); s.dry = 2; s.volume = 0; s.dryType = true; s.model = 91;
        CHECK(gainAt(s, 100.0f) < -15.0f, "DRY TYPE dry skips the model");
    }
    // --- ramper ---
    {
        Ramper rp; rp.reset();
        float lo = 1, hi = 0;
        for (int k = 0; k < 2000; ++k) { const float w = rp.advance(0.01, 64, true, false, true); lo = std::min(lo, w); hi = std::max(hi, w); }
        CHECK(lo < 0.05f && hi > 0.95f, "bounce triangle range %.2f..%.2f", lo, hi);
        rp.trigger();
        float w = 0; for (int k = 0; k < 1000; ++k) w = rp.advance(0.01, 127, false, false, true);
        CHECK(w > 0.999f, "one-shot ramp does not finish");
        CHECK(Ramper::apply(100, 1.0f, false) == 100.0f && Ramper::apply(100, 0.0f, true) == 127.0f, "sweep apply");
    }
    // --- everything at once, every mode, at both ends: finite and bounded ---
    {
        bool ok = true;
        for (int cl = 0; cl < 2; ++cl)
            for (int am = 0; am < 3; ++am)
                for (int v : { 0, 127 })
                {
                    Settings s;
                    s.classic = cl; s.auxMode = am; s.aux = true; s.wow = s.flutter = s.saturate = s.failure = s.model = s.volume = (float)v;
                    s.noise = 2; s.mechNoise = (float)v; s.crinkle = 127; s.hiss = 127; s.inputGain = 2; s.spread = true; s.dry = 2;
                    s.dryType = true; s.auxOnset = 0;
                    Run r(s);
                    r.feed(48000, sine(220.0f, 0.9f), s);
                    s.aux = false;
                    r.feed(48000, sine(220.0f, 0.9f), s);
                    ok = ok && r.finite();
                }
        CHECK(ok, "non-finite or unbounded output somewhere");
    }
    // --- CPU ---
    {
        Settings s; s.wow = 90; s.flutter = 90; s.saturate = 100; s.failure = 100; s.model = 62; s.noise = 2; s.mechNoise = 0;
        s.spread = true; s.dry = 2; s.dryType = true;
        Run r(s);
        const int n = 48000 * 10;
        const auto t0 = std::chrono::steady_clock::now();
        r.feed(n, sine(220.0f), s);
        const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::printf("  CPU (everything on, 10 s at 48k, stereo): %.2f %% of one core\n", 100.0 * sec / 10.0);
    }
    testBend();
    // --- CPU with every bend up ---
    {
        Settings s; s.wow = 90; s.flutter = 90; s.saturate = 100; s.failure = 100; s.model = 62; s.noise = 2; s.mechNoise = 0;
        s.spread = true; s.dry = 2; s.dryType = true;
        s.bend = true; s.bCapstan = 30; s.bPinch = 127; s.bAzimuth = 127; s.bDemag = 127; s.bWhack = 127; s.bHeadSw = 127; s.bBatt = 2;
        Run r(s);
        const int n = 48000 * 10;
        const auto t0 = std::chrono::steady_clock::now();
        r.feed(n, sine(220.0f), s);
        const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::printf("  CPU (everything on + every bend, 10 s at 48k, stereo): %.2f %% of one core\n", 100.0 * sec / 10.0);
    }

    if (fails) { std::printf("dsp_test: %d FAILED\n", fails); return 1; }
    std::printf("dsp_test: all passed\n");
    return 0;
}
