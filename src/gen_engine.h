// gen_engine.h - GenLoss DSP: a stereo "tape machine in a box" modelled on the Chase Bliss Generation Loss MKII.
//
// SPDX-License-Identifier: MIT
//
// Header-only and free of the plugin framework so tests/dsp_test.cpp can drive it directly. Knob values are the
// pedal's MIDI values (0..127 floats), so a value here equals the CC value on the pedal. See docs/DESIGN.md.
//
// Signal path (MKII mode), per channel:
//
//   in -> [record] input gain + pre-emphasis + hysteresis saturation (SATURATE) + de-emphasis
//      -> tape ring (2^17 samples) -> [playback] one read head whose delay carries WOW + FLUTTER + snags + crinkle
//         jitter + the tape-stop offset (AUX STOP), Hermite-interpolated
//      -> flutter amplitude wobble -> + hiss, + crinkle/pop sound -> x drops x crumble (FAILURE)
//      -> tape model EQ (MODEL; AUX FILTER crossfades it out) -> + mechanical noise (hum / VCR) -> x VOLUME
//      -> + DRY (clean, or through saturation + model + drops with DRY TYPE)
//   NOISE GATE (0.3.0): hiss, hum / VCR and the crinkle sound are scaled by a gate that follows the input (-60 dBFS,
//   0.3 s hold, then a ~0.5 s fade), so a stopped MPC hears silence. Off = always-on noise, like the pedal.
//
// The read head sits at least 3 samples behind the write head, and only as far back as the modulation needs:
// with WOW and FLUTTER down there is no other latency (the pedal is "extremely low latency" too).
//
// CLASSIC mode (the original Generation Loss): MODEL = resonant low-pass, FAILURE = resonant high-pass,
// SATURATE = GEN (sample rate, sample-and-hold with no anti-alias filter), WOW speeds up as it deepens, FLUTTER moves
// pitch only, SPREAD pans with the wow, AUX FAIL crushes GEN, and AUX FAIL + DROP BYP + SNAG BYP is FREEZE.
//
// BENT page (0.2.0): circuit bends on the tape transport (CAPSTAN, PINCH, AZIMUTH, DEMAG, WHACK, HEAD SW, BATT). They
// live in their own block at the end of the Engine (bendControl / bendRead / bendPost), draw from their own random
// generator, and are skipped entirely while BEND is down, so the stock output never changes (tests/dsp_test.cpp).

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace gen {

constexpr float kPi = 3.14159265358979f;
constexpr int kRing = 131072;            // tape ring per channel (2.7 s at 48k): wow, flutter, snags and tape stop
constexpr int kRingMask = kRing - 1;
constexpr int kCtl = 32;                 // control-rate block (samples)
constexpr int kFrzMax = 60000;           // freeze window buffer (0.3 s up to 192 kHz)

// ----------------------------------------------------------------------------------------------------------------
// Tape models (MODEL knob). The CC value that selects each one is the pedal's (MIDI manual); the names and EQ
// curves are GenLoss's own: each model is an EQ profile only (wow, flutter, noise and failure are separate knobs).
// ----------------------------------------------------------------------------------------------------------------
constexpr int kNumModels = 13;
constexpr int kModelCC[kNumModels] = { 0, 15, 24, 33, 43, 53, 62, 72, 82, 91, 101, 111, 127 };
constexpr const char* kModelName[kNumModels] = { "Off", "VHS G1", "VHS G2", "VHS G3", "4-Track", "4-Trk Half",
                                                  "Camcorder", "Dicta Ext", "Dicta Int", "Toy", "Personal",
                                                  "Decayed", "Reel" };

struct ModelEq { float hp, hpQ, lp, lpQ, p1f, p1g, p1q, p2f, p2g, p2q; };
constexpr ModelEq kModels[kNumModels] = {
    //  HP      Q     LP       Q     peak 1 (Hz, dB, Q)     peak 2 (Hz, dB, Q)
    { 10.0f, 0.71f, 22000.0f, 0.71f, 200.0f, 0.0f, 0.7f, 3000.0f, 0.0f, 0.7f },   // Off: unfiltered
    { 60.0f, 0.80f, 9000.0f, 0.80f, 120.0f, 2.5f, 0.9f, 2500.0f, -1.5f, 0.8f },   // VHS, first generation
    { 80.0f, 0.80f, 6500.0f, 0.85f, 140.0f, 3.0f, 0.9f, 2200.0f, 1.0f, 0.7f },    // VHS, copy of a copy
    { 110.0f, 0.90f, 4500.0f, 0.90f, 160.0f, 3.5f, 0.9f, 1800.0f, 2.0f, 0.7f },   // VHS, copy of a copy of a copy
    { 35.0f, 0.70f, 12500.0f, 0.75f, 90.0f, 2.5f, 1.0f, 8000.0f, -1.5f, 0.7f },   // desktop 4-track cassette
    { 28.0f, 0.70f, 5200.0f, 0.80f, 55.0f, 3.5f, 1.0f, 1500.0f, 1.0f, 0.6f },     // the same, played at half speed
    { 260.0f, 0.80f, 7000.0f, 1.00f, 2200.0f, 4.0f, 0.8f, 520.0f, 2.0f, 1.2f },   // camcorder, built-in mic
    { 340.0f, 0.90f, 5200.0f, 1.10f, 1600.0f, 5.0f, 0.9f, 3200.0f, 2.0f, 2.0f },  // dictaphone, external mic
    { 450.0f, 1.00f, 3800.0f, 1.20f, 1200.0f, 6.0f, 0.9f, 2900.0f, 3.0f, 2.5f },  // dictaphone, internal mic
    { 620.0f, 1.20f, 3000.0f, 1.50f, 1000.0f, 7.0f, 1.0f, 2200.0f, 3.0f, 3.0f },  // toy recorder
    { 50.0f, 0.70f, 8200.0f, 0.80f, 100.0f, 2.5f, 0.9f, 4000.0f, -2.0f, 0.8f },   // personal cassette player
    { 180.0f, 0.90f, 2600.0f, 1.30f, 700.0f, 4.0f, 0.8f, 1500.0f, -4.0f, 2.0f },  // decayed tape, failing deck
    { 32.0f, 0.70f, 14500.0f, 0.80f, 70.0f, 3.0f, 1.1f, 6000.0f, -2.0f, 1.0f },   // reel-to-reel, brittle tape
};

inline int modelOf(float v)
{
    int best = 0;
    float bd = 1e9f;
    for (int k = 0; k < kNumModels; ++k)
    {
        const float d = std::fabs(v - (float)kModelCC[k]);
        if (d < bd) { bd = d; best = k; }
    }
    return best;
}

// ----------------------------------------------------------------------------------------------------------------
// Value maps (the manuals give no numbers beyond VOLUME; see docs/DESIGN.md "Interpretations")
// ----------------------------------------------------------------------------------------------------------------
inline float clamp127(float v) { return std::clamp(v, 0.0f, 127.0f); }
inline float classicLpHz(float v) { return 150.0f * std::pow(20000.0f / 150.0f, clamp127(v) / 127.0f); }
inline float classicHpHz(float v) { return 12.0f * std::pow(5000.0f / 12.0f, clamp127(v) / 127.0f); }
inline float classicGenHz(float v) { return 1200.0f * std::pow(48000.0f / 1200.0f, clamp127(v) / 127.0f); }   // 127 = pristine
inline float volumeGain(float v) { v = clamp127(v); return v <= 64.0f ? std::pow(v / 64.0f, 1.6f) : 1.0f + (v - 64.0f) / 63.0f; }
inline float onsetSec(float v) { return 0.005f * std::pow(1000.0f, clamp127(v) / 127.0f); }   // AUX onset: 5 ms .. 5 s
inline float stopSec(float v) { return 0.08f * std::pow(60.0f, clamp127(v) / 127.0f); }       // tape stop: 80 ms .. 4.8 s
inline float wowDepthSec(float v) { const float s = clamp127(v) / 127.0f; return 0.012f * s * s; }
inline float flutterDepthSec(float v) { const float s = clamp127(v) / 127.0f; return 0.00035f * std::pow(s, 1.6f); }
// BENT CAPSTAN: 64 = stock speed, down to -12 semitones at 0, up to +12 at 127 (a pitch pot on the motor).
inline float capstanSemis(float v)
{
    v = clamp127(v);
    if (std::fabs(v - 64.0f) < 0.5f) return 0.0f;
    return v < 64.0f ? (v - 64.0f) / 64.0f * 12.0f : (v - 64.0f) / 63.0f * 12.0f;
}
// MECHANICAL NOISE: noon = none, clockwise = hum, counter-clockwise = VCR transport noise. -1..1
inline float mechAmount(float v) { const float m = (clamp127(v) - 64.0f) / 63.0f; return std::fabs(m) < 0.02f ? 0.0f : std::clamp(m, -1.0f, 1.0f); }

constexpr float kDryGain[3] = { 0.0f, 0.35f, 1.0f };         // DRY: none / small / unity
constexpr float kInputDrive[3] = { 1.0f, 2.0f, 4.0f };       // INPUT GAIN: line / instrument / high gain
constexpr float kNoiseAmp[3] = { 0.0f, 0.0022f, 0.0173f };   // NOISE: none / mild (-58 dB rms) / heavy (-40 dB rms)

enum AuxMode { kAuxStop, kAuxFilter, kAuxFail };

// ----------------------------------------------------------------------------------------------------------------
// Small helpers
// ----------------------------------------------------------------------------------------------------------------
struct Rng
{
    uint32_t s = 0x9E3779B9u;
    explicit Rng(uint32_t seed = 0x9E3779B9u) : s(seed ? seed : 1u) {}
    float next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float)(s >> 8) * (1.0f / 8388608.0f) - 1.0f; }   // -1..1
    float uni() { return 0.5f * next() + 0.5f; }
};

inline float softClip(float x)   // transparent below ~0.5, never above 1
{
    if (x > -0.25f && x < 0.25f) return x * (1.0f - 0.2963f * x * x);
    x = std::clamp(x, -3.0f, 3.0f);
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}

struct OnePole
{
    float a = 1.0f, z = 0.0f;
    void setHz(float hz, float fs) { a = 1.0f - std::exp(-2.0f * kPi * std::min(hz, 0.49f * fs) / fs); }
    float run(float x) { z += a * (x - z); return z; }
};

struct BqC { float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f; };
struct Bq
{
    float z1 = 0.0f, z2 = 0.0f;
    float run(float x, const BqC& c)
    {
        const float y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return y;
    }
    void clear() { z1 = z2 = 0.0f; }
};

// RBJ cookbook
inline BqC bqLowpass(float f, float q, float fs)
{
    f = std::clamp(f, 10.0f, 0.45f * fs);
    const float w = 2.0f * kPi * f / fs, c = std::cos(w), al = std::sin(w) / (2.0f * q), a0 = 1.0f + al;
    BqC r; r.b0 = 0.5f * (1.0f - c) / a0; r.b1 = (1.0f - c) / a0; r.b2 = r.b0; r.a1 = -2.0f * c / a0; r.a2 = (1.0f - al) / a0;
    return r;
}
inline BqC bqHighpass(float f, float q, float fs)
{
    f = std::clamp(f, 5.0f, 0.45f * fs);
    const float w = 2.0f * kPi * f / fs, c = std::cos(w), al = std::sin(w) / (2.0f * q), a0 = 1.0f + al;
    BqC r; r.b0 = 0.5f * (1.0f + c) / a0; r.b1 = -(1.0f + c) / a0; r.b2 = r.b0; r.a1 = -2.0f * c / a0; r.a2 = (1.0f - al) / a0;
    return r;
}
inline BqC bqPeak(float f, float gdb, float q, float fs)
{
    f = std::clamp(f, 10.0f, 0.45f * fs);
    const float A = std::pow(10.0f, gdb / 40.0f);
    const float w = 2.0f * kPi * f / fs, c = std::cos(w), al = std::sin(w) / (2.0f * q), a0 = 1.0f + al / A;
    BqC r; r.b0 = (1.0f + al * A) / a0; r.b1 = -2.0f * c / a0; r.b2 = (1.0f - al * A) / a0; r.a1 = r.b1; r.a2 = (1.0f - al / A) / a0;
    return r;
}

// Smooth random: cosine-free (smoothstep) glides between random points at random intervals. -1..1
struct SmoothRnd
{
    float a = 0.0f, b = 0.0f, ph = 1.0f, inc = 0.0f;
    float step(Rng& r, float lenMin, float lenMax, float fs)
    {
        ph += inc;
        if (ph >= 1.0f)
        {
            ph = std::min(ph - 1.0f, 0.999f);
            a = b; b = r.next();
            inc = 1.0f / (std::max(0.001f, lenMin + (lenMax - lenMin) * r.uni()) * fs);
        }
        const float t = ph;
        return a + (b - a) * t * t * (3.0f - 2.0f * t);
    }
    void reset() { a = b = 0.0f; ph = 1.0f; inc = 0.0f; }
};

// Grain window, ph 0..1: two grains half a period apart sum to exactly 1.
inline float hann(float ph)
{
    float t = ph < 0.5f ? 2.0f * ph : 2.0f - 2.0f * ph;
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    return t * t * (3.0f - 2.0f * t);
}

inline float hermite(const float* b, double pos)
{
    const double fl = std::floor(pos);
    const int64_t i = (int64_t)fl;
    const float f = (float)(pos - fl);
    const float xm1 = b[(i - 1) & kRingMask], x0 = b[i & kRingMask], x1 = b[(i + 1) & kRingMask], x2 = b[(i + 2) & kRingMask];
    const float c1 = 0.5f * (x1 - xm1);
    const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
    const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
    return ((c3 * f + c2) * f + c1) * f + x0;
}

// ----------------------------------------------------------------------------------------------------------------
// Settings for one block (host rate). Knobs are 0..127 pedal values, after ramping / expression.
// ----------------------------------------------------------------------------------------------------------------
struct Settings
{
    float wow = 38.0f, flutter = 28.0f, saturate = 50.0f, failure = 20.0f, model = 15.0f, volume = 64.0f;
    int auxMode = kAuxStop;
    bool aux = false;
    int dry = 0, noise = 1;
    bool engage = true;
    float auxOnset = 40.0f, hiss = 64.0f, mechNoise = 64.0f, crinkle = 64.0f;
    int inputGain = 0;
    bool dspBypass = false;
    bool classic = false, miso = false, spread = false, dryType = false, dropByp = false, snagByp = false, humByp = false;
    // NOISE GATE (0.3.0, plugin-only): hiss, hum / VCR and the crinkle sound follow the input, so the machine is silent
    // when nothing is playing. Off here = the stock machine (always-on noise); the plugin's parameter defaults to on.
    bool noiseGate = false;
    // BENT page (0.2.0): all of it is ignored while bend is false (the stock machine).
    bool bend = false;
    float bCapstan = 64.0f;                                               // 0..127, 64 = stock speed
    float bPinch = 0.0f, bAzimuth = 0.0f, bDemag = 0.0f, bWhack = 0.0f, bHeadSw = 0.0f;   // 0..127
    int bBatt = 0;                                                        // 0 = 9V (stock), 1 = 6V, 2 = 3V
};

// ----------------------------------------------------------------------------------------------------------------
// Record side: pre-emphasis, magnetic-hysteresis style saturation, de-emphasis, DC block.
// ----------------------------------------------------------------------------------------------------------------
struct SatC
{
    float g = 1.0f, hw = 0.0f, bias = 0.0f, cz = 0.0f, makeup = 1.0f, dirA = 0.1f;
};

struct TapeSat
{
    OnePole pre, de;
    float dir = 0.0f, prev = 0.0f, dcx = 0.0f, dcy = 0.0f, dcR = 0.999f;
    void prepare(float fs) { pre.setHz(3000.0f, fs); de.setHz(3000.0f, fs); dcR = 1.0f - 2.0f * kPi * 8.0f / fs; }
    void clear() { pre.z = de.z = 0.0f; dir = prev = dcx = dcy = 0.0f; }
    float run(float x, const SatC& c)
    {
        const float e = x + (x - pre.run(x));                     // +6 dB above ~3 kHz (record pre-emphasis)
        const float d = e - prev;
        prev = e;
        dir += c.dirA * ((d > 0.0f ? 1.0f : (d < 0.0f ? -1.0f : 0.0f)) - dir);
        const float ge = c.g * e;
        const float u = ge + c.hw * dir * std::fabs(softClip(ge)) + c.bias;   // the loop: magnetisation lags the field
        float y = softClip(u);
        if (c.cz > 0.0f) y = y * std::fabs(y) / (std::fabs(y) + c.cz);      // mis-biased: crossover loss
        y *= c.makeup;
        // playback de-emphasis: the exact inverse of the pre-emphasis (y = d + (d - LP(d)) solved for d)
        y = (y + (1.0f - de.a) * de.z) / (2.0f - de.a);
        de.z += de.a * (y - de.z);
        const float o = y - dcx + dcR * dcy;                       // DC block (the bias is asymmetric)
        dcx = y; dcy = o;
        return o;
    }
};

// ----------------------------------------------------------------------------------------------------------------
// FAILURE: drops (volume), snags (pitch), crinkles (crumbling + the rustle/pop sound). One per channel with SPREAD.
// ----------------------------------------------------------------------------------------------------------------
struct FailOut { float gain = 1.0f, delay = 0.0f, sound = 0.0f; };

struct FailCh
{
    Rng rng;
    float dropGain = 1.0f, dropTarget = 1.0f;
    int dropLeft = 0;
    float snagPh = 1.0f, snagInc = 0.0f, snagAmp = 0.0f;
    SmoothRnd crn;
    float burst = 0.0f, prevN = 0.0f;

    explicit FailCh(uint32_t seed) : rng(seed) {}
    void clear() { dropGain = dropTarget = 1.0f; dropLeft = 0; snagPh = 1.0f; snagInc = 0.0f; snagAmp = 0.0f; crn.reset(); burst = prevN = 0.0f; }

    // f: failure 0..1. Rates are per sample (events / fs).
    FailOut run(float f, bool drops, bool snags, float fs, float aAtt, float aRel, float burstDecay, float soundLvl)
    {
        FailOut o;
        if (f <= 0.0f && dropGain > 0.9999f && snagPh >= 1.0f && burst < 1e-5f) return o;
        // drops: the head loses contact with the tape
        if (dropLeft > 0) { if (--dropLeft == 0) dropTarget = 1.0f; }
        else if (drops && f > 0.08f && rng.uni() < (0.15f + 2.2f * f * f) / fs)
        {
            dropTarget = 1.0f - std::min(1.0f, 0.35f + 0.8f * f * rng.uni());
            dropLeft = (int)(fs * (0.02f + 0.25f * rng.uni() * (0.3f + f)));
        }
        if (!drops) dropTarget = 1.0f;
        dropGain += (dropTarget < dropGain ? aAtt : aRel) * (dropTarget - dropGain);
        // snags: the tape catches for a moment (a pitch spike through the read head)
        float snag = 0.0f;
        if (snagPh < 1.0f)
        {
            snag = snagAmp * 4.0f * snagPh * (1.0f - snagPh);
            snagPh += snagInc;
        }
        else if (snags && f > 0.12f && rng.uni() < (0.1f + 1.6f * f * f) / fs)
        {
            snagPh = 0.0f;
            snagInc = 1.0f / (fs * (0.03f + 0.1f * rng.uni()));
            snagAmp = fs * (0.0003f + 0.003f * f) * (0.3f + 0.7f * rng.uni());
        }
        // crinkles: crumbling amplitude and micro pitch jitter (cannot be switched off), plus the audible rustle/pops
        const float c = f > 0.0f ? crn.step(rng, 0.004f, 0.025f, fs) : 0.0f;
        const float thr = 1.0f - 0.6f * f;
        const float crumble = std::max(0.0f, std::fabs(c) - thr) / std::max(0.05f, 1.0f - thr);
        if (f > 0.02f && rng.uni() < (2.0f + 90.0f * f * f) / fs)
        {
            const float a = rng.uni();
            burst = std::max(burst, a * a);
        }
        float sound = 0.0f;
        if (burst > 1e-5f)
        {
            const float n = rng.next();
            sound = burst * (n - prevN) * soundLvl;
            prevN = n;
            burst *= burstDecay;
        }
        o.gain = dropGain * (1.0f - 0.7f * f * crumble);
        o.delay = snag + fs * 0.00004f * f * c;
        o.sound = sound;
        return o;
    }
};

// ----------------------------------------------------------------------------------------------------------------
// Engine
// ----------------------------------------------------------------------------------------------------------------
class Engine
{
public:
    Engine() : fail_{ FailCh(0x1234567u), FailCh(0x89ABCDEu) }
    {
        ring_[0].assign(kRing, 0.0f);
        ring_[1].assign(kRing, 0.0f);
        frz_[0].assign(kFrzMax, 0.0f);
        frz_[1].assign(kFrzMax, 0.0f);
    }

    void prepare(float fs)
    {
        fs_ = fs > 1000.0f ? fs : 48000.0f;
        for (auto& s : sat_) s.prepare(fs_);
        hissLp_[0].setHz(7000.0f, fs_); hissLp_[1].setHz(7000.0f, fs_);
        rumble_.setHz(90.0f, fs_);
        slew_ = 1.0f - std::exp(-(float)kCtl / (0.08f * fs_));
        glide_ = 1.0f - std::exp(-(float)kCtl / (0.015f * fs_));
        dropAtt_ = 1.0f - std::exp(-1.0f / (0.003f * fs_));
        dropRel_ = 1.0f - std::exp(-1.0f / (0.015f * fs_));
        burstDecay_ = std::exp(-1.0f / (0.002f * fs_));
        buzzDecay_ = std::exp(-1.0f / (0.0008f * fs_));
        dirA_ = 1.0f - std::exp(-2.0f * kPi * 800.0f / fs_);
        frzLen_ = std::min(kFrzMax - 4, (int)(0.3f * fs_));
        spliceJ_ = 0.09 * fs_;
        xfInc_ = 1.0f / (0.025f * fs_);
        humRot_[0] = std::cos(2.0f * kPi * 60.0f / fs_); humRot_[1] = std::sin(2.0f * kPi * 60.0f / fs_);
        lowLp_[0].setHz(120.0f, fs_); lowLp_[1].setHz(120.0f, fs_);
        gateHoldN_ = (int)(kGateHoldSec * fs_);
        gateAtt_ = 1.0f - std::exp(-1.0f / (kGateAttSec * fs_));
        gateRel_ = 1.0f - std::exp(-1.0f / (kGateRelSec * fs_));
        reset();
    }

    void reset()
    {
        for (auto& r : ring_) std::fill(r.begin(), r.end(), 0.0f);
        w_ = 0;
        for (auto& s : sat_) s.clear();
        for (auto& f : fail_) f.clear();
        for (auto& e : eq_) for (auto& b : e) b.clear();
        for (auto& e : eqDry_) for (auto& b : e) b.clear();
        wowA_.reset(); wowB_.reset(); flA_.reset(); flB_.reset(); flC_.reset();
        dw_ = df_ = 0.0f;
        tapeD_ = 0.0; speed_ = 1.0f; stopHeld_ = false;
        envFilter_ = envFail_ = 0.0f;
        eng_ = s_.engage ? 1.0f : 0.0f;
        frozen_ = false; frzEnv_ = 0.0f; frzPh_ = 0.0f;
        holdPh_ = 1.0f; held_[0] = held_[1] = 0.0f;
        humPh_ = vcrPh_ = whinePh_ = 0.0f; buzz_ = 0.0f; rumble_.z = 0.0f;
        hissLp_[0].z = hissLp_[1].z = 0.0f;
        gateHold_ = 0; gateGain_ = s_.noiseGate ? 0.0f : 1.0f;
        eqInit_ = false;
        bendReset();
    }

    void set(const Settings& s) { s_ = s; }
    const Settings& settings() const { return s_; }

    // test hooks
    float speed() const { return speed_; }
    bool frozen() const { return frozen_; }
    double tapeDelaySamples() const { return tapeD_; }
    float gateGain() const { return gateGain_; }   // NOISE GATE: 0 closed .. 1 open (tests)
    float bendSpeed() const { return sp_; }

    // In-place safe (out may alias in).
    void process(const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        int i = 0;
        while (i < n)
        {
            const int m = std::min(kCtl, n - i);
            control();
            if (s_.bend)
            {
                if (!bendWas_) bendReset();   // a fresh transport every time BEND goes up
                bendControl(m);
            }
            bendWas_ = s_.bend;
            run(inL + i, inR + i, outL + i, outR + i, m);
            i += m;
        }
    }

private:
    // ----- control rate -------------------------------------------------------------------------------------------
    void control()
    {
        const Settings& s = s_;
        const bool cl = s.classic;
        dw_ += (fs_ * wowDepthSec(s.wow) - dw_) * slew_;
        df_ += (fs_ * flutterDepthSec(s.flutter) - df_) * slew_;
        sf_ = s.flutter / 127.0f;
        wowRate_ = cl ? 0.6f + 3.0f * s.wow / 127.0f : 1.0f;      // CLASSIC: deeper is also faster

        // record side
        const float sat = s.saturate / 127.0f;
        const float gl = cl ? 0.8f : (0.5f + 9.5f * sat * sat);
        satC_.g = gl * kInputDrive[std::clamp(s.inputGain, 0, 2)];
        satC_.hw = cl ? 0.0f : 0.35f * std::pow(sat, 1.5f);
        const float over = cl ? 0.0f : std::max(0.0f, (sat - 0.7f) / 0.3f);
        satC_.bias = 0.5f * over;
        satC_.cz = 0.12f * std::pow(over, 1.5f);
        satC_.makeup = 0.3f / softClip(satC_.g * 0.3f);
        satC_.dirA = dirA_;

        // tape model EQ (glides, so stepping / ramping MODEL never clicks)
        ModelEq t;
        if (cl)
            t = { classicHpHz(s.failure), 2.0f, classicLpHz(s.model), 2.0f, 200.0f, 0.0f, 0.7f, 3000.0f, 0.0f, 0.7f };
        else
            t = kModels[modelOf(s.model)];
        if (!eqInit_) { eqCur_ = t; eqInit_ = true; designEq(); }
        else if (glideEq(t)) designEq();

        // failure (MKII)
        failBase_ = cl ? 0.0f : s.failure / 127.0f;

        // AUX envelopes / tape stop
        auxInc_ = 1.0f / (onsetSec(s.auxOnset) * fs_);
        stopInc_ = 1.0f / (stopSec(s.auxOnset) * fs_);
        frzInc_ = 1.0f / (std::clamp(onsetSec(s.auxOnset), 0.02f, 1.0f) * fs_);
        engInc_ = 1.0f / ((s.dspBypass ? 0.04f : 0.002f) * fs_);

        // noise
        const float na = kNoiseAmp[std::clamp(s.noise, 0, 2)];
        hissAmp_ = na * std::pow(s.hiss / 64.0f, 1.5f);
        const float mech = s.humByp ? 0.0f : mechAmount(s.mechNoise);
        humAmp_ = mech > 0.0f ? na * 2.5f * mech : 0.0f;
        vcrAmp_ = mech < 0.0f ? -na * mech : 0.0f;
        crinkleLvl_ = 0.35f * std::pow(s.crinkle / 127.0f, 1.5f);

        volume_ = volumeGain(s.volume);
        dryGain_ = kDryGain[std::clamp(s.dry, 0, 2)];
        genBase_ = s.saturate;
    }

    bool glideEq(const ModelEq& t)
    {
        bool moved = false;
        auto lg = [&](float& cur, float tgt) {
            const float d = std::log(tgt / cur);
            if (std::fabs(d) > 1e-4f) { cur *= std::exp(d * glide_); moved = true; }
            else cur = tgt;
        };
        auto ln = [&](float& cur, float tgt) {
            const float d = tgt - cur;
            if (std::fabs(d) > 1e-4f) { cur += d * glide_; moved = true; }
            else cur = tgt;
        };
        lg(eqCur_.hp, t.hp); ln(eqCur_.hpQ, t.hpQ); lg(eqCur_.lp, t.lp); ln(eqCur_.lpQ, t.lpQ);
        lg(eqCur_.p1f, t.p1f); ln(eqCur_.p1g, t.p1g); ln(eqCur_.p1q, t.p1q);
        lg(eqCur_.p2f, t.p2f); ln(eqCur_.p2g, t.p2g); ln(eqCur_.p2q, t.p2q);
        return moved;
    }

    void designEq()
    {
        eqC_[0] = bqHighpass(eqCur_.hp, eqCur_.hpQ, fs_);
        eqC_[1] = bqLowpass(eqCur_.lp, eqCur_.lpQ, fs_);
        eqC_[2] = bqPeak(eqCur_.p1f, eqCur_.p1g, eqCur_.p1q, fs_);
        eqC_[3] = bqPeak(eqCur_.p2f, eqCur_.p2g, eqCur_.p2q, fs_);
    }

    float eqRun(Bq (&st)[4], float x)
    {
        x += 1e-18f;   // keeps the filters out of denormals in silence
        for (int k = 0; k < 4; ++k) x = st[k].run(x, eqC_[k]);
        return x;
    }

    // ----- audio rate ---------------------------------------------------------------------------------------------
    void run(const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        const Settings& s = s_;
        const bool cl = s.classic;
        const bool stopOn = s.aux && s.auxMode == kAuxStop;
        const bool filterOn = s.aux && s.auxMode == kAuxFilter;
        const bool freezeOn = cl && s.aux && s.auxMode == kAuxFail && s.dropByp && s.snagByp;
        const bool failOn = s.aux && s.auxMode == kAuxFail && !freezeOn;
        const bool spreadFail = !cl && s.spread;
        const float rm = wowRate_;

        for (int i = 0; i < n; ++i)
        {
            float xl = inL[i];
            float xr = s.miso ? inL[i] : inR[i];

            // bypass (BYPASS footswitch). True bypass switches in 2 ms, DSP bypass crossfades in 40 ms.
            eng_ = s.engage ? std::min(1.0f, eng_ + engInc_) : std::max(0.0f, eng_ - engInc_);
            if (eng_ <= 0.0f)
            {
                ring_[0][w_ & kRingMask] = xl; ring_[1][w_ & kRingMask] = xr; ++w_;
                if (!bypassed_) bypassReset();
                outL[i] = xl; outR[i] = xr;
                continue;
            }
            bypassed_ = false;

            // NOISE GATE: the noise floor opens on any input above -60 dBFS (or a freeze playing), holds 0.3 s after
            // the input stops, then fades out over about half a second. Gate off: always open (the stock machine).
            if (!s.noiseGate || std::fabs(xl) > kGateThr || std::fabs(xr) > kGateThr || frozen_) gateHold_ = gateHoldN_;
            else if (gateHold_ > 0) --gateHold_;
            {
                const float tgt = gateHold_ > 0 ? 1.0f : 0.0f;
                gateGain_ += (tgt - gateGain_) * (gateHold_ > 0 ? gateAtt_ : gateRel_);
                if (std::fabs(tgt - gateGain_) < 1e-5f) gateGain_ = tgt;   // land exactly: open = the stock machine
            }

            // AUX envelopes
            envFilter_ = filterOn ? std::min(1.0f, envFilter_ + auxInc_) : std::max(0.0f, envFilter_ - auxInc_);
            envFail_ = failOn ? std::min(1.0f, envFail_ + auxInc_) : std::max(0.0f, envFail_ - auxInc_);

            // record: saturation, onto the tape
            const float sl = sat_[0].run(xl, satC_);
            const float sr = sat_[1].run(xr, satC_);
            ring_[0][w_ & kRingMask] = sl;
            ring_[1][w_ & kRingMask] = sr;
            ++w_;

            // freeze capture (CLASSIC hidden 4th AUX function)
            if (freezeOn && !frozen_)
            {
                for (int c = 0; c < 2; ++c)
                    for (int k = 0; k < frzLen_; ++k) frz_[c][(size_t)k] = ring_[c][(size_t)((w_ - frzLen_ + k) & kRingMask)];
                frozen_ = true; frzPh_ = 0.0f;
            }
            frzEnv_ = freezeOn ? std::min(1.0f, frzEnv_ + frzInc_) : std::max(0.0f, frzEnv_ - frzInc_);
            if (!freezeOn && frzEnv_ <= 0.0f) frozen_ = false;

            // tape transport: AUX STOP slows the tape to a halt; release spins it back up and catches up
            float pgain = 1.0f;
            if (stopOn)
            {
                speed_ = std::max(0.0f, speed_ - stopInc_);
                stopHeld_ = true;
            }
            else
            {
                if (stopHeld_ && speed_ < 0.02f) tapeD_ = 0.0;     // silent at a full stop: jump back to the live tape
                stopHeld_ = false;
                if (speed_ < 1.0f) speed_ = std::min(1.0f, speed_ + 1.5f * stopInc_);
                else speed_ = 1.0f + (float)std::min(0.12, tapeD_ / (0.25 * fs_));   // a rubbery catch-up
            }
            tapeD_ = std::clamp(tapeD_ + 1.0 - (double)speed_, 0.0, (double)(kRing - 2048));
            if (speed_ < 1.0f) pgain = std::sqrt(speed_);          // playback level falls with tape speed

            // wow + flutter (shared by both channels)
            const float mw = 0.7f * wowA_.step(rng_, 0.5f / rm, 1.8f / rm, fs_) + 0.3f * wowB_.step(rng_, 0.18f / rm, 0.6f / rm, fs_);
            const float mf = 0.55f * flA_.step(rng_, 0.04f, 0.10f, fs_) + 0.45f * flB_.step(rng_, 0.09f, 0.16f, fs_);
            const float fam = cl ? 0.0f : flC_.step(rng_, 0.03f, 0.09f, fs_);
            const double baseD = 3.0 + tapeD_ + (double)(dw_ * (1.0f + mw) + df_ * (1.0f + mf));

            // failure
            const float f = failBase_ + (1.0f - failBase_) * (cl ? 0.0f : envFail_);
            const FailOut f0 = fail_[0].run(f, !s.dropByp, !s.snagByp, fs_, dropAtt_, dropRel_, burstDecay_, crinkleLvl_);
            const FailOut f1 = spreadFail ? fail_[1].run(f, !s.dropByp, !s.snagByp, fs_, dropAtt_, dropRel_, burstDecay_, crinkleLvl_) : f0;

            // playback
            const double maxD = (double)(kRing - 8);
            float yl, yr;
            if (!s.bend)
            {
                yl = hermite(ring_[0].data(), (double)w_ - 1.0 - std::min(maxD, baseD + (double)f0.delay));
                yr = hermite(ring_[1].data(), (double)w_ - 1.0 - std::min(maxD, baseD + (double)f1.delay));
            }
            else bendRead(baseD, f0.delay, f1.delay, xl, xr, yl, yr);   // BENT: varispeed transport, shocks, skew
            if (frozen_)
            {
                float fl = 0.0f, fr = 0.0f;
                const float off = dw_ * (1.0f + mw) + df_ * (1.0f + mf);
                for (int g = 0; g < 2; ++g)
                {
                    float p = frzPh_ + 0.5f * (float)g;
                    if (p >= 1.0f) p -= 1.0f;
                    float pos = p * (float)frzLen_ - off;
                    while (pos < 0.0f) pos += (float)frzLen_;
                    const int i0 = (int)pos % frzLen_;
                    const int i1 = (i0 + 1) % frzLen_;
                    const float fr0 = pos - std::floor(pos);
                    const float wgt = hann(p);
                    fl += wgt * (frz_[0][(size_t)i0] + fr0 * (frz_[0][(size_t)i1] - frz_[0][(size_t)i0]));
                    fr += wgt * (frz_[1][(size_t)i0] + fr0 * (frz_[1][(size_t)i1] - frz_[1][(size_t)i0]));
                }
                frzPh_ += 1.0f / (float)frzLen_;
                if (frzPh_ >= 1.0f) frzPh_ -= 1.0f;
                yl += (fl - yl) * frzEnv_;
                yr += (fr - yr) * frzEnv_;
            }
            yl *= pgain; yr *= pgain;
            if (!cl) { const float am = 1.0f + 0.2f * sf_ * fam; yl *= am; yr *= am; }   // flutter wobbles the level too

            // CLASSIC: GEN (sample rate, no anti-alias filter); AUX FAIL crushes it
            if (cl)
            {
                const float gv = genBase_ * (1.0f - envFail_);
                const float rate = classicGenHz(gv);
                if (rate < 0.97f * fs_)
                {
                    holdPh_ += rate / fs_;
                    if (holdPh_ >= 1.0f) { holdPh_ -= std::floor(holdPh_); held_[0] = yl; held_[1] = yr; }
                    yl = held_[0]; yr = held_[1];
                }
                else { held_[0] = yl; held_[1] = yr; }
            }

            // tape noise: hiss + crinkle/pop sound sit on the tape, so the drops and the model shape them
            if (hissAmp_ > 0.0f)
            {
                const float nl = rng_.next(), nr = rng_.next();
                const float ha = hissAmp_ * gateGain_;
                yl += ha * (nl + 0.6f * hissLp_[0].run(nl));
                yr += ha * (nr + 0.6f * hissLp_[1].run(nr));
            }
            yl += gateGain_ * f0.sound; yr += gateGain_ * f1.sound;
            yl *= f0.gain; yr *= f1.gain;

            // tape model (AUX FILTER bypasses it)
            float el = eqRun(eq_[0], yl), er = eqRun(eq_[1], yr);
            el += (yl - el) * envFilter_;
            er += (yr - er) * envFilter_;

            // mechanical noise: hum (clockwise) or VCR transport (counter-clockwise), from the machine, not the tape
            const float mech = gateGain_ * mechNoise(mw);
            el += mech; er += mech;
            if (s.bend) bendPost(el, er);   // BENT: VCR head-switching buzz and tracking noise

            // CLASSIC SPREAD: the wet pans with the wow
            if (cl && s.spread)
            {
                const float p = 0.8f * mw;
                el *= std::min(1.0f, 1.0f - p);
                er *= std::min(1.0f, 1.0f + p);
            }

            float wl = el * volume_, wr = er * volume_;
            if (dryGain_ > 0.0f)
            {
                if (s.dryType)   // saturated blend: dry also gets saturation, the model and the drops (not wow / flutter)
                {
                    float dl = sl * f0.gain, dr = sr * f1.gain;
                    float ql = eqRun(eqDry_[0], dl), qr = eqRun(eqDry_[1], dr);
                    ql += (dl - ql) * envFilter_; qr += (dr - qr) * envFilter_;
                    wl += dryGain_ * ql; wr += dryGain_ * qr;
                }
                else { wl += dryGain_ * xl; wr += dryGain_ * xr; }
            }

            outL[i] = limit(eng_ * wl + (1.0f - eng_) * xl);
            outR[i] = limit(eng_ * wr + (1.0f - eng_) * xr);
        }
    }

    float mechNoise(float mw)
    {
        float m = 0.0f;
        if (humAmp_ > 0.0f)
        {
            humPh_ += 60.0f / fs_;
            if (humPh_ >= 1.0f) humPh_ -= 1.0f;
            const float sn = std::sin(2.0f * kPi * humPh_);
            m += humAmp_ * (sn + 0.35f * sn * sn * sn + 0.5f * (std::fabs(sn) - 0.637f));
        }
        if (vcrAmp_ > 0.0f)
        {
            vcrPh_ += 29.97f / fs_;                              // head switching
            if (vcrPh_ >= 1.0f) { vcrPh_ -= 1.0f; buzz_ = 1.0f; }
            const float nz = rng_.next();
            whinePh_ += 1850.0f * (1.0f + 0.004f * mw) / fs_;   // capstan motor whine
            if (whinePh_ >= 1.0f) whinePh_ -= 1.0f;
            m += vcrAmp_ * (1.0f * buzz_ * nz + 0.25f * std::sin(2.0f * kPi * whinePh_) + 6.0f * rumble_.run(nz));
            buzz_ *= buzzDecay_;
        }
        return m;
    }

    static float limit(float y)   // transparent below 0.9, never above 1
    {
        const float a = std::fabs(y);
        if (a <= 0.9f) return y;
        const float o = 0.9f + 0.1f * softClip((a - 0.9f) * 3.33f);
        return y < 0.0f ? -o : o;
    }

    void bypassReset()
    {
        bypassed_ = true;
        tapeD_ = 0.0; speed_ = 1.0f; stopHeld_ = false;
        envFilter_ = envFail_ = 0.0f;
        frozen_ = false; frzEnv_ = 0.0f;
        for (auto& f : fail_) f.clear();
    }

    // ===== BENT page (0.2.0) =====================================================================================
    // Everything below runs only while BEND is up, uses its own random generator (brng_) and never writes stock
    // state, so BEND down is bit-identical to the stock machine.
    //
    //   CAPSTAN  a pitch pot on the motor: true varispeed, +-1 octave. The read head runs at the motor's speed; when it
    //            drifts a splice (90 ms) away it jumps back with a 25 ms crossfade (two taps only during the splice).
    //            The motor has inertia: a damped spring (2.4 Hz, a little overshoot) glides it to the knob.
    //   PINCH    a finger on the tape: random drags slow it (the spring adds the catch-up overshoot on release) and
    //            darken it (a low-pass that closes with the drag).
    //   AZIMUTH  a tilted head: the right channel reads up to 1 ms late (slowly wandering) and the highs dull; in mono
    //            the two channels comb.
    //   DEMAG    a demagnetiser wand waved near the head: a slow random approach; as it nears, a 60 Hz hum with
    //            harmonics swells, the highs are erased (low-pass down to ~600 Hz) and the level sags. All glides.
    //   WHACK    hitting the deck: random shocks, each a burst of scrambled wow/flutter, a drop-out and a low thump.
    //   HEAD SW  VCR head switching: a 59.94 Hz buzzy click layer, tracking-noise bursts with rolling bars, and
    //            micro drop-outs (more of them during a burst).
    //   BATT     a starved motor: 9V = stock; 6V = the speed sags on loud input (pitch dips on hits); 3V = deeper sag,
    //            a slightly slow motor, stalls (tape-stop dips that spin back up) and a thinner low end.
    void bendReset()
    {
        sp_ = 1.0f; spV_ = 0.0f; bR_ = 1.0; bRInc_ = 0.0; catch_ = 0.0;
        dB_ = 0.0; dB2_ = 0.0; xf_ = 1.0f;
        bG_ = 1.0f; bGInc_ = 0.0f;
        pk_ = 0.0f; envB_ = 0.0f; stallLeft_ = 0;
        pd_ = 0.0f; pTgt_ = 0.0f; pTimer_ = 0; pAtt_ = 0.1f;
        az_ = 0.0f; azInc_ = 0.0f; azRnd_.reset();
        demRnd_.reset(); demEff_ = 0.0f; humAmp2_ = 0.0f; humInc_ = 0.0f; hum_[0] = 1.0f; hum_[1] = 0.0f;
        tone_ = false; toneA_ = 1.0f; for (auto& t : toneZ_) t = 0.0f;
        lowCut_ = false; lowLp_[0].z = lowLp_[1].z = 0.0f;
        wE_ = 0.0f; wG_ = 1.0f; wDrop_ = 0.0f; wDropLeft_ = 0; scr_ = 0.0f; scrInc_ = 0.0f; scrRnd_.reset();
        thY1_ = thY2_ = 0.0f; thA1_ = 0.0f; thA2_ = 0.0f;
        hsAmp_ = 0.0f; hsPh_ = 0.0f; hsBuzz_ = 0.0f; hsPrev_ = 0.0f; trkLeft_ = 0; trkAmp_ = 0.0f; trkEnv_ = 0.0f; trkPh_ = 0.0f;
        hdLeft_ = 0; hdG_ = 1.0f;
    }

    // Control rate: called before each run() of m samples while BEND is up.
    void bendControl(int m)
    {
        const Settings& s = s_;
        const float blk = (float)m / fs_;
        const float bfs = fs_ / (float)m;   // control-rate "sample rate" for the smooth randoms
        const float p = clamp127(s.bPinch) / 127.0f, az = clamp127(s.bAzimuth) / 127.0f;
        const float dm = clamp127(s.bDemag) / 127.0f, wk = clamp127(s.bWhack) / 127.0f, hs = clamp127(s.bHeadSw) / 127.0f;
        const int batt = std::clamp(s.bBatt, 0, 2);

        // input level for the starved motor
        envB_ += (pk_ > envB_ ? 0.35f : 0.012f) * (pk_ - envB_);
        pk_ = 0.0f;

        // PINCH: drag events (attack 30-120 ms, held 60-560 ms, let go in ~25 ms)
        if (p > 0.0f)
        {
            if (pTimer_ > 0) { pTimer_ -= m; if (pTimer_ <= 0) pTgt_ = 0.0f; }
            else if (pd_ < 0.003f && brng_.uni() < (0.08f + 1.4f * p * p) * blk)
            {
                pTgt_ = (0.04f + 0.32f * p) * (0.4f + 0.6f * brng_.uni());
                pTimer_ = (int)((0.06f + 0.5f * brng_.uni()) * fs_);
                pAtt_ = 1.0f - std::exp(-blk / (0.03f + 0.09f * brng_.uni()));
            }
        }
        else { pTgt_ = 0.0f; pTimer_ = 0; }
        pd_ += (pTgt_ > pd_ ? pAtt_ : 1.0f - std::exp(-blk / 0.025f)) * (pTgt_ - pd_);

        // BATT: sag under load, stalls at 3V
        float battF = 1.0f;
        const float load = std::min(1.0f, envB_ * 1.8f);
        if (batt == 1) battF = 1.0f - 0.09f * load;
        else if (batt == 2)
        {
            battF = 0.985f - 0.2f * load;
            if (stallLeft_ > 0) { stallLeft_ -= m; battF *= 0.04f; }
            else if (brng_.uni() < (0.08f + 0.6f * load) * blk) stallLeft_ = (int)((0.06f + 0.2f * brng_.uni()) * fs_);
        }
        if (batt != 2) stallLeft_ = 0;
        lowCut_ = batt == 2;

        // the motor: a damped spring towards the commanded speed (inertia, a rubbery overshoot)
        const float tgt = std::exp2(capstanSemis(s.bCapstan) / 12.0f) * (1.0f - pd_) * battF;
        const float w = 2.0f * kPi * 2.4f, z = 0.45f;
        spV_ += (w * w * (tgt - sp_) - 2.0f * z * w * spV_) * blk;
        sp_ = std::clamp(sp_ + spV_ * blk, 0.02f, 2.6f);
        if (std::fabs(tgt - sp_) < 1e-5f && std::fabs(spV_) < 1e-4f) { sp_ = tgt; spV_ = 0.0f; }
        bRInc_ = ((double)sp_ - bR_) / (double)m;
        // back at stock speed with the head still behind: a gentle catch-up (at most +2 %)
        catch_ = (std::fabs(tgt - 1.0f) < 0.003f && std::fabs(sp_ - 1.0f) < 0.003f) ? std::min(0.02, dB_ / (0.4 * fs_)) : 0.0;

        // AZIMUTH: a wandering right-channel skew up to 1 ms
        const float azT = az > 0.0f ? az * fs_ * 0.001f * (0.55f + 0.45f * azRnd_.step(brng_, 1.0f, 3.0f, bfs)) : 0.0f;
        azInc_ = (azT - az_) / (float)m;

        // DEMAG: the wand's slow random approach
        float prox = 0.0f;
        if (dm > 0.0f)
        {
            const float r = 0.5f + 0.5f * demRnd_.step(brng_, 1.2f, 4.0f, bfs);
            prox = r * r * (3.0f - 2.0f * r);
        }
        demEff_ += (dm * prox - demEff_) * std::min(1.0f, 4.0f * blk);
        const float humT = 0.06f * std::pow(demEff_, 1.5f);
        humInc_ = (humT - humAmp2_) / (float)m;
        {   // keep the hum phasor on the unit circle
            const float g = 1.5f - 0.5f * (hum_[0] * hum_[0] + hum_[1] * hum_[1]);
            hum_[0] *= g; hum_[1] *= g;
        }

        // tone: the darkest of pinch, azimuth, demag
        tone_ = p > 0.0f || az > 0.0f || dm > 0.0f;
        if (tone_)
        {
            float fc = 20000.0f;
            fc = std::min(fc, 20000.0f * std::pow(0.06f, std::min(1.0f, pd_ / 0.25f)));
            fc = std::min(fc, 20000.0f * std::pow(0.3f, az));
            fc = std::min(fc, 18000.0f * std::pow(0.035f, demEff_));
            toneA_ = 1.0f - std::exp(-2.0f * kPi * std::min(fc, 0.45f * fs_) / fs_);
        }

        // WHACK: shocks
        if (wk > 0.0f && brng_.uni() < (0.04f + 1.0f * wk * wk) * blk)
        {
            const float e = (0.5f + 0.5f * brng_.uni()) * (0.5f + 0.5f * wk);
            wE_ = std::max(wE_, e);
            wDrop_ = std::min(1.0f, e * (0.6f + 0.4f * brng_.uni()));
            wDropLeft_ = (int)((0.02f + 0.1f * brng_.uni()) * fs_);
            const float f = 50.0f + 40.0f * brng_.uni(), rr = std::exp(-1.0f / (0.06f * fs_));
            const float th = 2.0f * kPi * f / fs_;
            thA1_ = 2.0f * rr * std::cos(th); thA2_ = rr * rr;
            thY1_ += 0.3f * e * wk * std::sin(th);
        }
        wE_ *= std::exp(-blk / 0.3f);
        if (wE_ < 1e-4f) wE_ = 0.0f;
        if (wDropLeft_ > 0) wDropLeft_ -= m;
        wG_ += ((wDropLeft_ > 0 ? 1.0f - wDrop_ : 1.0f) - wG_) * 0.5f;
        const float scrT = wE_ > 0.0f ? wE_ * wk * fs_ * 0.005f * (1.0f + scrRnd_.step(brng_, 0.006f, 0.03f, bfs)) : 0.0f;
        scrInc_ = (scrT - scr_) / (float)m;

        // HEAD SW: click layer, tracking bursts, micro drop-outs
        hsAmp_ = hs > 0.0f ? 0.03f * std::pow(hs, 1.3f) : 0.0f;
        if (trkLeft_ > 0) trkLeft_ -= m;
        else if (hs > 0.0f && brng_.uni() < (0.06f + 0.7f * hs * hs) * blk)
        {
            trkLeft_ = (int)((0.08f + 0.4f * brng_.uni()) * fs_);
            trkAmp_ = (0.02f + 0.06f * hs) * (0.5f + 0.5f * brng_.uni());
        }
        trkEnv_ += ((trkLeft_ > 0 ? trkAmp_ : 0.0f) - trkEnv_) * 0.15f;
        if (trkEnv_ < 1e-6f) trkEnv_ = 0.0f;
        if (hdLeft_ > 0) hdLeft_ -= m;
        else if (hs > 0.0f && brng_.uni() < (0.2f + 3.0f * hs * hs + (trkLeft_ > 0 ? 25.0f * hs : 0.0f)) * blk)
            hdLeft_ = (int)((0.002f + 0.012f * brng_.uni()) * fs_);
        hdG_ += ((hdLeft_ > 0 ? 0.15f : 1.0f) - hdG_) * 0.6f;

        // playback level: tape speed (below half speed), shocks, the wand, head drop-outs
        const float speedG = sp_ < 0.5f ? std::sqrt(2.0f * sp_) : 1.0f;
        const float g = speedG * wG_ * (1.0f - 0.4f * demEff_) * hdG_;
        bGInc_ = (g - bG_) / (float)m;
    }

    // Audio rate: the bent transport's read (replaces the stock read while BEND is up).
    void bendRead(double baseD, float d0, float d1, float xl, float xr, float& yl, float& yr)
    {
        pk_ = std::max(pk_, 0.5f * (std::fabs(xl) + std::fabs(xr)));
        bR_ += bRInc_; bG_ += bGInc_; az_ += azInc_; scr_ += scrInc_; humAmp2_ += humInc_;
        const double r = bR_ + catch_;
        // varispeed: the head drifts at (1 - speed) samples per sample; a splice away, it jumps back (crossfaded)
        if (xf_ >= 1.0f)
        {
            if (r > 1.0001 && dB_ < (double)(1.0f / xfInc_) * (r - 1.0)) { dB2_ = dB_ + spliceJ_; xf_ = 0.0f; }
            else if (r < 0.9999 && dB_ > spliceJ_) { dB2_ = dB_ - spliceJ_; xf_ = 0.0f; }
        }
        const double maxD = (double)(kRing - 8);
        const double b0 = baseD + (double)d0 + (double)scr_;
        const double b1 = baseD + (double)d1 + (double)scr_ + (double)az_;
        auto rd = [&](int c, double base, double off) {
            return hermite(ring_[c].data(), (double)w_ - 1.0 - std::min(maxD, base + off));
        };
        if (dB_ == 0.0 && b0 == baseD + (double)d0 && b1 == baseD + (double)d1 && xf_ >= 1.0f)
        {   // the transport at rest: exactly the stock read
            yl = hermite(ring_[0].data(), (double)w_ - 1.0 - std::min(maxD, baseD + (double)d0));
            yr = hermite(ring_[1].data(), (double)w_ - 1.0 - std::min(maxD, baseD + (double)d1));
        }
        else
        {
            yl = rd(0, b0, dB_); yr = rd(1, b1, dB_);
            if (xf_ < 1.0f)
            {
                const float t = xf_ * xf_ * (3.0f - 2.0f * xf_);
                yl += (rd(0, b0, dB2_) - yl) * t;
                yr += (rd(1, b1, dB2_) - yr) * t;
            }
        }
        dB_ = std::max(0.0, dB_ + 1.0 - r);
        if (xf_ < 1.0f)
        {
            dB2_ = std::max(0.0, dB2_ + 1.0 - r);
            xf_ += xfInc_;
            if (xf_ >= 1.0f) { xf_ = 1.0f; dB_ = dB2_; }
        }
        if (bG_ != 1.0f) { yl *= bG_; yr *= bG_; }
        if (tone_)
        {
            toneZ_[0] += toneA_ * (yl - toneZ_[0]); toneZ_[1] += toneA_ * (toneZ_[0] - toneZ_[1]); yl = toneZ_[1];
            toneZ_[2] += toneA_ * (yr - toneZ_[2]); toneZ_[3] += toneA_ * (toneZ_[2] - toneZ_[3]); yr = toneZ_[3];
        }
        if (lowCut_) { yl -= 0.6f * lowLp_[0].run(yl); yr -= 0.6f * lowLp_[1].run(yr); }
        if (humAmp2_ > 1e-6f)
        {   // DEMAG hum: a 60 Hz phasor and its 2nd / 3rd harmonics, induced in the playback head
            const float c = hum_[0] * humRot_[0] - hum_[1] * humRot_[1];
            const float sn = hum_[0] * humRot_[1] + hum_[1] * humRot_[0];
            hum_[0] = c; hum_[1] = sn;
            const float h = sn + 0.45f * (2.0f * sn * c) + 0.3f * (3.0f * sn - 4.0f * sn * sn * sn);
            yl += humAmp2_ * h; yr += humAmp2_ * h;
        }
        if (thA1_ != 0.0f)
        {   // WHACK thump: a decaying low resonance
            const float t = thA1_ * thY1_ - thA2_ * thY2_ + 1e-20f;
            thY2_ = thY1_; thY1_ = t;
            yl += t; yr += t;
            if (std::fabs(t) < 1e-6f && std::fabs(thY2_) < 1e-6f) { thA1_ = 0.0f; thY1_ = thY2_ = 0.0f; }
        }
    }

    // Audio rate, after the model EQ: HEAD SW (from the machine, not the tape).
    void bendPost(float& el, float& er)
    {
        if (hsAmp_ <= 0.0f && trkEnv_ <= 0.0f) return;
        hsPh_ += 59.94f / fs_;
        if (hsPh_ >= 1.0f) { hsPh_ -= 1.0f; hsBuzz_ = 1.0f; }
        trkPh_ += 61.7f / fs_;   // the noise bars roll against the field rate
        if (trkPh_ >= 1.0f) trkPh_ -= 1.0f;
        const float n = brng_.next();
        const float hp = n - hsPrev_;
        hsPrev_ = n;
        const float v = hsAmp_ * hsBuzz_ * (n + 0.7f) + trkEnv_ * (trkPh_ < 0.3f ? 1.0f : 0.25f) * hp;
        hsBuzz_ *= buzzDecay_;
        el += v; er += 0.9f * v;
    }

    Rng brng_{ 0xB3D7A11Eu };
    bool bendWas_ = false;
    float sp_ = 1.0f, spV_ = 0.0f;
    double bR_ = 1.0, bRInc_ = 0.0, catch_ = 0.0, dB_ = 0.0, dB2_ = 0.0, spliceJ_ = 4320.0;
    float xf_ = 1.0f, xfInc_ = 0.001f, bG_ = 1.0f, bGInc_ = 0.0f;
    float pk_ = 0.0f, envB_ = 0.0f;
    int stallLeft_ = 0;
    float pd_ = 0.0f, pTgt_ = 0.0f, pAtt_ = 0.1f;
    int pTimer_ = 0;
    float az_ = 0.0f, azInc_ = 0.0f;
    SmoothRnd azRnd_, demRnd_, scrRnd_;
    float demEff_ = 0.0f, humAmp2_ = 0.0f, humInc_ = 0.0f, hum_[2] = { 1.0f, 0.0f }, humRot_[2] = { 1.0f, 0.0f };
    bool tone_ = false, lowCut_ = false;
    float toneA_ = 1.0f, toneZ_[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    OnePole lowLp_[2];
    float wE_ = 0.0f, wG_ = 1.0f, wDrop_ = 0.0f, scr_ = 0.0f, scrInc_ = 0.0f;
    int wDropLeft_ = 0;
    float thY1_ = 0.0f, thY2_ = 0.0f, thA1_ = 0.0f, thA2_ = 0.0f;
    float hsAmp_ = 0.0f, hsPh_ = 0.0f, hsBuzz_ = 0.0f, hsPrev_ = 0.0f, trkAmp_ = 0.0f, trkEnv_ = 0.0f, trkPh_ = 0.0f, hdG_ = 1.0f;
    int trkLeft_ = 0, hdLeft_ = 0;

    Settings s_;
    float fs_ = 48000.0f;
    std::vector<float> ring_[2], frz_[2];
    int64_t w_ = 0;
    TapeSat sat_[2];
    SatC satC_;
    FailCh fail_[2];
    Bq eq_[2][4], eqDry_[2][4];
    BqC eqC_[4];
    ModelEq eqCur_{};
    bool eqInit_ = false;
    Rng rng_{ 0x2468ACEu };
    SmoothRnd wowA_, wowB_, flA_, flB_, flC_;
    OnePole hissLp_[2], rumble_;
    float slew_ = 0.01f, glide_ = 0.1f, dropAtt_ = 0.01f, dropRel_ = 0.001f, burstDecay_ = 0.99f, buzzDecay_ = 0.97f, dirA_ = 0.1f;
    float dw_ = 0.0f, df_ = 0.0f, sf_ = 0.0f, wowRate_ = 1.0f;
    float failBase_ = 0.0f, envFilter_ = 0.0f, envFail_ = 0.0f, auxInc_ = 0.001f, stopInc_ = 0.001f, frzInc_ = 0.001f;
    float eng_ = 1.0f, engInc_ = 0.01f;
    bool bypassed_ = false;
    double tapeD_ = 0.0;
    float speed_ = 1.0f;
    bool stopHeld_ = false;
    bool frozen_ = false;
    float frzEnv_ = 0.0f, frzPh_ = 0.0f;
    int frzLen_ = 14400;
    float holdPh_ = 1.0f, held_[2] = { 0.0f, 0.0f }, genBase_ = 127.0f;
    float hissAmp_ = 0.0f, humAmp_ = 0.0f, vcrAmp_ = 0.0f, crinkleLvl_ = 0.0f;
    static constexpr float kGateThr = 0.001f;   // -60 dBFS
    static constexpr float kGateHoldSec = 0.3f, kGateAttSec = 0.003f, kGateRelSec = 0.07f;
    int gateHold_ = 0, gateHoldN_ = 14400;
    float gateGain_ = 1.0f, gateAtt_ = 0.007f, gateRel_ = 0.00014f;
    float humPh_ = 0.0f, vcrPh_ = 0.0f, whinePh_ = 0.0f, buzz_ = 0.0f;
    float volume_ = 1.0f, dryGain_ = 0.0f;
};

// ----------------------------------------------------------------------------------------------------------------
// Ramping (BOUNCE / RAMP) and expression: moves the knobs whose CONTROL dip switches are on.
// ----------------------------------------------------------------------------------------------------------------
class Ramper
{
public:
    // RAMP SPEED (CC20): 0 = one cycle in 30 s, 127 = ten cycles a second.
    static double periodSec(float speed) { return 30.0 * std::pow(1.0 / 300.0, std::clamp(speed, 0.0f, 127.0f) / 127.0); }

    void trigger() { rampPos_ = 0.0; }    // RAMP (bounce off): one movement when the pedal is engaged
    void reset() { phase_ = 0.0; rampPos_ = 1.0; held_ = rng_.uni(); cur_ = held_; lastHalf_ = 0; }

    // Advances by dt seconds and returns the modulation position 0..1.
    float advance(double dt, float speed, bool bounce, bool random, bool running)
    {
        const double P = periodSec(speed);
        if (!bounce)
        {
            if (running && rampPos_ < 1.0) rampPos_ = std::min(1.0, rampPos_ + dt / (0.5 * P));
            return (float)rampPos_;
        }
        if (running)
        {
            phase_ += dt / P;
            while (phase_ >= 1.0) phase_ -= 1.0;
            const int half = phase_ < 0.5 ? 0 : 1;
            if (half != lastHalf_) { lastHalf_ = half; held_ = rng_.uni(); }   // RANDOM: a new level every half cycle
        }
        if (random)
        {
            cur_ += (held_ - cur_) * (float)std::min(1.0, dt / 0.02);
            return cur_;
        }
        const float ph = (float)phase_;
        return ph < 0.5f ? 2.0f * ph : 2.0f - 2.0f * ph;   // triangle
    }

    // Where a knob sits for modulation position w: SWEEP B = the knob sets the top of the range (0..knob),
    // SWEEP T = the knob sets the bottom (knob..127).
    static float apply(float knob, float w, bool sweepTop)
    {
        return sweepTop ? knob + (127.0f - knob) * (1.0f - w) : knob * w;
    }

private:
    double phase_ = 0.0, rampPos_ = 1.0;
    float held_ = 0.5f, cur_ = 0.5f;
    int lastHalf_ = 0;
    Rng rng_{ 0x51ED270Bu };
};

}  // namespace gen
