// GenLoss.cpp - GenLoss: a tape-machine-in-a-box insert effect for standalone MPCs, modelled on the Chase Bliss
// Generation Loss MKII, with every control on the pedal's own MIDI CC values.
//
// SPDX-License-Identifier: MIT
//
// The DSP lives in src/gen_engine.h, the parameter list and CC map in src/gen_params.h (both shared with the
// tests). 0.2.0 adds the BENT page: eight circuit-bend parameters appended at the end (b_*), inert while Bend is down. This file feeds the engine, runs ramping / expression, handles the two preset slots of the preset toggle,
// and formats the values for the screen.
//
// Threads: built the MoodRing 0.1.3 way. GenLoss never calls the host (the exception: a short report after a preset pick, see gc_preset_report.h), never writes its own parameters and starts no
// threads:
//   * LEDs are drawn by the skin straight from the AUX and BYPASS parameters.
//   * SAVE L/R act on any change of their parameter (each touch flips it), so nothing has to reset them.
//   * The preset toggle works like the pedal's: recalling a slot changes the sound, not the knobs. Each stored value
//     plays until its control is moved, then the control takes over (updatePresetHold, audio thread only).
//   * prepare()/reset() can arrive on the UI thread while process() runs (host contract), so they only raise a flag
//     and the engine is reset at the start of the next block, on the audio thread.
//
// MIDI: the MPC gives effects no MIDI and drops plugin MIDI output (SDK host contract), so there is no MIDI code. The
// parameter values are the pedal's CC values; docs/CC-MAP.md shows how to drive the real pedal from an MPC MIDI track.

#include "mpc_plugin.h"
#include "gc_preset_report.h"   // the MPC's knobs follow a preset pick
#include "gen_engine.h"
#include "gen_params.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>   // std::this_thread::yield only: GenLoss starts no threads
#include <vector>

using namespace genp;

class GenLoss : public mpc::Plugin
{
public:
    GenLoss() : mpc::Plugin(makeInfo())
    {
        using namespace mpc;
        auto knob = [&](const char* id, const char* name, float def) { addParam(floatParam(id, name, 0.0f, 127.0f, def, "", 0)); };
        auto tri = [&](const char* id, const char* name, std::vector<std::string> c, int def) { addParam(choiceParam(id, name, std::move(c), def)); };
        // pedal face
        knob("wow", "Wow", 38);
        knob("flutter", "Flutter", 28);
        tri("auxmode", "Aux Mode", { "Stop", "Filter", "Fail" }, 0);
        addParam(boolParam("aux", "Aux", false));
        knob("volume", "Volume", 64);
        knob("saturate", "Saturate", 50);
        tri("dry", "Dry", { "None", "Small", "Unity" }, 0);
        tri("preset", "Preset", { "Left", "Live", "Right" }, 1);
        knob("model", "Model", 15);
        knob("failure", "Failure", 20);
        tri("noise", "Noise", { "None", "Mild", "Heavy" }, 1);
        addParam(boolParam("engage", "Engage", true));
        // hidden options
        knob("auxonset", "Aux Onset", 40);
        knob("hiss", "Hiss Level", 64);
        knob("rampspeed", "Ramp Speed", 64);
        knob("mechnoise", "Mech Noise", 50);
        tri("inputgain", "Input Gain", { "Line", "Inst", "High" }, 0);
        knob("bypasstype", "Bypass Type", 32);
        knob("crinkle", "Crinkle", 64);
        // dip switches
        addParam(boolParam("dip_wow", "Ramp Wow", false));
        addParam(boolParam("dip_flutter", "Ramp Flutter", false));
        addParam(boolParam("dip_sat", "Ramp Sat Gen", false));
        addParam(boolParam("dip_failure", "Ramp Fail HP", false));
        addParam(boolParam("dip_model", "Ramp Model LP", false));
        addParam(boolParam("dip_bounce", "Bounce", false));
        addParam(boolParam("dip_random", "Random", false));
        tri("dip_sweep", "Sweep", { "Bottom", "Top" }, 0);
        tri("dip_polarity", "Polarity", { "Fwd", "Rev" }, 0);
        addParam(boolParam("dip_classic", "Classic", false));
        addParam(boolParam("dip_miso", "Miso", false));
        addParam(boolParam("dip_spread", "Spread", false));
        addParam(boolParam("dip_drytype", "Dry Type", false));
        addParam(boolParam("dip_dropbyp", "Drop Byp", false));
        addParam(boolParam("dip_snagbyp", "Snag Byp", false));
        addParam(boolParam("dip_humbyp", "Hum Byp", false));
        // MIDI / misc
        tri("ramping", "Ramping", { "Stop", "Run" }, 1);
        knob("expr", "Expression", 0);
        addParam(boolParam("expactive", "Exp Active", false));
        addParam(intParam("midich", "MIDI Ch", 1, 16, 2));
        { Param p = boolParam("savel", "Save Left", false); p.automatable = false; addParam(p); }
        { Param p = boolParam("saver", "Save Right", false); p.automatable = false; addParam(p); }
        // BENT page (0.2.0): circuit bends on the tape transport. Plugin-only (no pedal CC); every one is inert while
        // Bend is down (the stock machine, bit for bit).
        knob("b_capstan", "Capstan", 64);   // pitch pot on the motor: 64 = stock, +-12 semitones
        knob("b_pinch", "Pinch", 0);        // finger on the tape: drags that sag, overshoot and darken
        knob("b_azimuth", "Azimuth", 0);    // tilted head: right channel skewed up to 1 ms, dull highs
        knob("b_demag", "Demag", 0);        // demagnetiser wand: hum swells, highs erased
        knob("b_whack", "Whack", 0);        // hit the deck: wow/flutter scramble, drop-out, thump
        knob("b_headsw", "Head Sw", 0);     // VCR head switching: 59.94 Hz buzz, tracking bursts, micro drop-outs
        tri("b_batt", "Batt", { "9V", "6V", "3V" }, 0);   // starved motor: sag on loud hits, stalls at 3V
        addParam(boolParam("b_bend", "Bend", false));     // the master toggle: down = stock
        // 0.3.0 (appended): NOISE GATE on the HIDDEN tab. On (default): hiss, hum / VCR and crinkle only play while
        // audio comes in (-60 dBFS, 0.3 s hold, ~0.5 s fade), so a stopped MPC is silent. Off: always-on, like the pedal.
        // A setting of the machine, not of a preset slot (see inPreset).
        addParam(boolParam("noisegate", "Noise Gate", true));
        if (numParams() != kNumParams) mpc::log("GenLoss: parameter count mismatch");

        addPrograms();
        for (int i = 0; i < kNumParams; ++i) { eff_[i].store(getNormalised(i)); held_[i].store(false); }
        for (auto& sl : slots_) { sl.valid.store(false); for (auto& v : sl.v) v.store(0.0f); }
    }

    void prepare(double sampleRate, int /*maxBlockSize*/) override
    {
        pendingFs_.store(sampleRate > 1000.0 ? sampleRate : 48000.0, std::memory_order_release);
        resetPending_.store(true, std::memory_order_release);
    }

    void reset() override { resetPending_.store(true, std::memory_order_release); }

    void process(mpc::ProcessContext& ctx) override
    {
        const double newFs = pendingFs_.exchange(0.0, std::memory_order_acq_rel);
        if (newFs > 0.0) { fs_ = newFs; engine_.prepare((float)fs_); resetPending_.store(true); }
        if (resetPending_.exchange(false, std::memory_order_acq_rel)) audioReset();
        int ready = kStageReady;
        if (stage_.compare_exchange_strong(ready, kStageReading, std::memory_order_acq_rel))
        {
            applyStaged();
            stage_.store(kStageIdle, std::memory_order_release);
        }
        updatePresetHold();

        const int n = ctx.numFrames;
        const double dt = (double)n / fs_;
        gen::Settings s;
        s.auxMode = effInt(kAuxMode); s.aux = getBool(kAux);
        s.dry = effInt(kDry); s.noise = effInt(kNoise); s.engage = getBool(kEngage);
        s.auxOnset = eff(kAuxOnset); s.hiss = eff(kHiss); s.mechNoise = eff(kMechNoise); s.crinkle = eff(kCrinkle);
        s.inputGain = effInt(kInputGain); s.dspBypass = eff(kBypassType) >= 64.0f;
        s.classic = effBool(kDipClassic); s.miso = effBool(kDipMiso); s.spread = effBool(kDipSpread);
        s.dryType = effBool(kDipDryType); s.dropByp = effBool(kDipDropByp); s.snagByp = effBool(kDipSnagByp);
        s.humByp = effBool(kDipHumByp);
        s.noiseGate = effBool(kNoiseGate);
        s.bend = effBool(kBend);
        s.bCapstan = eff(kBCapstan); s.bPinch = eff(kBPinch); s.bAzimuth = eff(kBAzimuth); s.bDemag = eff(kBDemag);
        s.bWhack = eff(kBWhack); s.bHeadSw = eff(kBHeadSw); s.bBatt = effInt(kBBatt);

        // --- ramping / expression on the knobs whose CONTROL dips are on ---
        float wow = eff(kWow), flutter = eff(kFlutter), sat = eff(kSaturate), fail = eff(kFailure), model = eff(kModel);
        float volume = eff(kVolume);
        const bool bounce = effBool(kDipBounce);
        if (s.engage && !prevEngage_ && !bounce) ramper_.trigger();   // RAMP: one movement when the pedal is engaged
        prevEngage_ = s.engage;
        const bool targets = effBool(kDipWow) || effBool(kDipFlutter) || effBool(kDipSat) || effBool(kDipFailure) || effBool(kDipModel);
        const bool rev = effInt(kDipPolarity) == 1;
        const bool top = effInt(kDipSweep) == 1;
        if (effBool(kExpActive))
        {
            float w = eff(kExpression) / 127.0f;
            if (rev) w = 1.0f - w;
            if (targets) applyTargets(w, top, wow, flutter, sat, fail, model);
            else volume = gen::Ramper::apply(volume, w, top);   // no targets: expression is a volume pedal
        }
        else if (targets)
        {
            float w = ramper_.advance(dt, eff(kRampSpeed), bounce, effBool(kDipRandom), effInt(kRamping) == 1);
            if (rev) w = 1.0f - w;
            applyTargets(w, top, wow, flutter, sat, fail, model);
        }
        s.wow = wow; s.flutter = flutter; s.saturate = sat; s.failure = fail; s.model = model; s.volume = volume;

        engine_.set(s);
        const float* inL = ctx.inputs[0];
        const float* inR = ctx.numInputs > 1 ? ctx.inputs[1] : ctx.inputs[0];
        float* outL = ctx.outputs[0];
        float* outR = ctx.numOutputs > 1 ? ctx.outputs[1] : ctx.outputs[0];
        engine_.process(inL, inR, outL, outR, n);
    }

    bool formatValue(int index, float v, std::string& out) override
    {
        char buf[32];
        const int iv = (int)std::lround(v);
        const bool classic = getBool(kDipClassic);
        auto hz = [&](float f) {
            if (f < 1000.0f) std::snprintf(buf, sizeof buf, "%.0f Hz", (double)f);
            else std::snprintf(buf, sizeof buf, "%.1fk", (double)f * 0.001);
            return std::string(buf);
        };
        auto secs = [&](float t) {
            if (t < 1.0f) std::snprintf(buf, sizeof buf, "%.0f ms", (double)t * 1000.0);
            else std::snprintf(buf, sizeof buf, "%.1f s", (double)t);
            return std::string(buf);
        };
        switch (index)
        {
            case kModel:
                out = classic ? "LP " + hz(gen::classicLpHz(v)) : gen::kModelName[gen::modelOf(v)];
                return true;
            case kFailure:
                if (classic) { out = "HP " + hz(gen::classicHpHz(v)); return true; }
                break;
            case kSaturate:
                if (classic)
                {
                    const float r = gen::classicGenHz(v);
                    out = r >= 0.97f * 48000.0f ? "Pristine" : "GEN " + hz(r);
                    return true;
                }
                break;
            case kVolume:
            {
                const float g = gen::volumeGain(v);
                if (g <= 0.0f) { out = "Off"; return true; }
                std::snprintf(buf, sizeof buf, "%+.1f dB", 20.0 * std::log10((double)g));
                out = buf; return true;
            }
            case kAuxOnset:
                out = secs(getInt(kAuxMode) == gen::kAuxStop ? gen::stopSec(v) : gen::onsetSec(v));
                return true;
            case kRampSpeed:
            {
                const double p = gen::Ramper::periodSec(v);
                std::snprintf(buf, sizeof buf, p < 1.0 ? "%.2f s" : "%.1f s", p);
                out = buf; return true;
            }
            case kMechNoise:
            {
                const float m = gen::mechAmount(v);
                if (m == 0.0f) out = "Off";
                else { std::snprintf(buf, sizeof buf, m > 0.0f ? "Hum %d" : "VCR %d", (int)std::lround(std::fabs(m) * 100.0f)); out = buf; }
                return true;
            }
            case kBypassType: out = iv < 64 ? "True" : "DSP"; return true;
            case kBCapstan:
            {
                const float st = gen::capstanSemis(v);
                if (st == 0.0f) out = "Stock";
                else { std::snprintf(buf, sizeof buf, "%+.1f st", (double)st); out = buf; }
                return true;
            }
            case kBPinch: case kBAzimuth: case kBDemag: case kBWhack: case kBHeadSw:
                if (iv <= 0) { out = "Off"; return true; }
                std::snprintf(buf, sizeof buf, "%d %%", (int)std::lround(v / 127.0f * 100.0f));
                out = buf; return true;
            case kSaveL: case kSaveR: out = ""; return true;
            default: break;
        }
        if (index < kNumParams && param(index).kind == mpc::Param::Kind::Float)
        {
            std::snprintf(buf, sizeof buf, "%d", iv);
            out = buf; return true;
        }
        return false;
    }

    // ----- preset slots: saved with the project ---------------------------------------------------------------
    // "NGS1" | u32 nParams | slot L {u8 valid, f32 x n} | slot R {...} | held {u8 x n} | held values {f32 x n}
    void saveExtraState(std::vector<uint8_t>& out) override
    {
        out.clear();
        auto put = [&](const void* p, size_t n) { const uint8_t* b = (const uint8_t*)p; out.insert(out.end(), b, b + n); };
        const uint32_t magic = kMagic, np = kNumParams;
        put(&magic, 4); put(&np, 4);
        for (const SlotA& sl : slots_)
        {
            const uint8_t valid = sl.valid.load() ? 1 : 0;
            put(&valid, 1);
            for (const auto& v : sl.v) { const float f = v.load(); put(&f, 4); }
        }
        for (const auto& h : held_) { const uint8_t b = h.load() ? 1 : 0; put(&b, 1); }
        for (const auto& e : eff_) { const float f = e.load(); put(&f, 4); }
    }

    void loadExtraState(const uint8_t* data, size_t size) override
    {
        uint32_t magic = 0, np = 0;
        if (data == nullptr || size < 8) return;
        std::memcpy(&magic, data, 4); std::memcpy(&np, data + 4, 4);
        // 0.2.0 appended the BENT parameters: a state from 0.1.x holds fewer, the rest keep their current values.
        if (magic != kMagic || np == 0 || np > (uint32_t)kNumParams) return;
        const size_t slotBytes = 1 + sizeof(float) * np;
        if (size < 8 + 2 * slotBytes + np * (1 + sizeof(float))) return;
        // Take the staging buffer: wait (UI thread, microseconds) while the audio thread is reading a previous one.
        for (;;)
        {
            int st = stage_.load(std::memory_order_acquire);
            if (st != kStageReading && stage_.compare_exchange_weak(st, kStageWriting, std::memory_order_acq_rel)) break;
            std::this_thread::yield();
        }
        size_t pos = 8;
        for (int k = 0; k < 2; ++k)
        {
            staged_.valid[k] = data[pos] != 0; pos += 1;
            for (int i = (int)np; i < kNumParams; ++i) staged_.v[k][i] = getNormalised(i);
            std::memcpy(staged_.v[k], data + pos, sizeof(float) * np); pos += sizeof(float) * np;
        }
        for (int i = 0; i < kNumParams; ++i) staged_.held[i] = i < (int)np && data[pos + i] != 0;
        pos += np;
        for (int i = (int)np; i < kNumParams; ++i) staged_.heldV[i] = getNormalised(i);
        std::memcpy(staged_.heldV, data + pos, sizeof(float) * np);
        stage_.store(kStageReady, std::memory_order_release);   // taken over by the audio thread (applyStaged)
    }

private:
    static constexpr uint32_t kMagic = 0x3153474E;   // "NGS1"
    struct SlotA { std::atomic<bool> valid; std::atomic<float> v[kNumParams]; };
    struct Staged { bool valid[2]; float v[2][kNumParams]; bool held[kNumParams]; float heldV[kNumParams]; };

    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "GenLoss";
        i.vendor = "GreasyCratez";
        i.uniqueId = MPC_FOURCC('N', 't', 'G', 'n');   // == "uid" in plugin.json
        i.version = 3020;
        i.isInstrument = false;
        i.numInputs = 2;
        i.numOutputs = 2;
        i.sendsMidi = false;   // the MPC drops plugin MIDI output and gives effects no MIDI (host contract)
        i.wantsMidi = false;
        i.tailSamples = 0;
        return i;
    }

    void applyTargets(float w, bool top, float& wow, float& flutter, float& sat, float& fail, float& model)
    {
        if (effBool(kDipWow)) wow = gen::Ramper::apply(wow, w, top);
        if (effBool(kDipFlutter)) flutter = gen::Ramper::apply(flutter, w, top);
        if (effBool(kDipSat)) sat = gen::Ramper::apply(sat, w, top);
        if (effBool(kDipFailure)) fail = gen::Ramper::apply(fail, w, top);
        if (effBool(kDipModel)) model = gen::Ramper::apply(model, w, top);
    }

    // Parameters that a preset slot stores: everything that shapes the sound, not the footswitches (AUX, BYPASS),
    // the toggle itself, the save buttons or the MIDI channel.
    static bool inPreset(int i)
    {
        return i != kAux && i != kEngage && i != kPreset && i != kMidiCh && i != kSaveL && i != kSaveR && i != kNoiseGate;
    }

    // ----- effective values: the parameters, except where a recalled preset slot still holds them -------------
    float eff(int i) const { return param(i).toPlain(eff_[i].load(std::memory_order_relaxed)); }
    int effInt(int i) const { return (int)std::lround(eff(i)); }
    bool effBool(int i) const { return eff(i) >= 0.5f; }

    // Audio thread only. The preset toggle, the pedal's way: moving it to L or R plays that slot's values without
    // moving any control; each held value is released as soon as its own control is touched. LIVE releases them all.
    void updatePresetHold()
    {
        for (int k = 0; k < 2; ++k)
        {
            const int p = k == 0 ? kSaveL : kSaveR;
            const float sv = getNormalised(p);
            if (sv == lastSave_[k]) continue;
            lastSave_[k] = sv;
            for (int i = 0; i < kNumParams; ++i) slots_[k].v[i].store(inPreset(i) ? eff_[i].load() : 0.0f);
            slots_[k].valid.store(true);
        }
        const int pr = getInt(kPreset);
        if (pr != lastPreset_)
        {
            lastPreset_ = pr;
            const bool recall = pr != 1 && slots_[pr == 0 ? 0 : 1].valid.load();
            for (int i = 0; i < kNumParams; ++i)
            {
                const bool hold = recall && inPreset(i);
                held_[i].store(hold);
                if (hold) { eff_[i].store(slots_[pr == 0 ? 0 : 1].v[i].load()); heldAt_[i] = getNormalised(i); }
            }
        }
        for (int i = 0; i < kNumParams; ++i)
        {
            const float cur = getNormalised(i);
            if (held_[i].load(std::memory_order_relaxed))
            {
                if (cur == heldAt_[i]) continue;          // control untouched: the slot keeps playing
                held_[i].store(false, std::memory_order_relaxed);
            }
            eff_[i].store(cur, std::memory_order_relaxed);
        }
    }

    void audioReset()
    {
        engine_.reset();
        ramper_.reset();
        prevEngage_ = getBool(kEngage);
        lastSave_[0] = getNormalised(kSaveL); lastSave_[1] = getNormalised(kSaveR);
        lastPreset_ = getInt(kPreset);           // a loaded or restored toggle position recalls nothing by itself
        for (int i = 0; i < kNumParams; ++i) { held_[i].store(false); eff_[i].store(getNormalised(i)); }
    }

    void applyStaged()
    {
        for (int k = 0; k < 2; ++k)
        {
            for (int i = 0; i < kNumParams; ++i) slots_[k].v[i].store(staged_.v[k][i]);
            slots_[k].valid.store(staged_.valid[k]);
        }
        for (int i = 0; i < kNumParams; ++i)
        {
            const bool hold = staged_.held[i] && inPreset(i);
            held_[i].store(hold);
            if (hold) { eff_[i].store(staged_.heldV[i]); heldAt_[i] = getNormalised(i); }
        }
    }

    // ----- factory programs ------------------------------------------------------------------------------------
    void addPrograms()
    {
        std::vector<float> def((size_t)numParams());
        for (int i = 0; i < numParams(); ++i) def[(size_t)i] = param(i).def;
        struct KV { int p; float v; };
        auto prog = [&](const char* name, std::initializer_list<KV> kv) {
            std::vector<float> v = def;
            for (const KV& x : kv) v[(size_t)x.p] = x.v;
            addProgram(name, v);
        };
        prog("Init", {});
        prog("Clean Machine", { { kWow, 0 }, { kFlutter, 0 }, { kSaturate, 0 }, { kFailure, 0 }, { kModel, 0 }, { kNoise, 0 } });
        prog("Rental Tape", { { kWow, 40 }, { kFlutter, 30 }, { kModel, 24 }, { kFailure, 35 }, { kNoise, 1 } });
        prog("Third Dub", { { kWow, 52 }, { kFlutter, 40 }, { kModel, 33 }, { kSaturate, 70 }, { kFailure, 55 }, { kNoise, 2 } });
        prog("Tape Chorus", { { kWow, 46 }, { kFlutter, 20 }, { kFailure, 0 }, { kModel, 0 }, { kDry, 2 }, { kNoise, 0 } });
        prog("Toy Recorder", { { kModel, 91 }, { kWow, 60 }, { kFlutter, 60 }, { kSaturate, 80 }, { kFailure, 40 } });
        prog("Melted", { { kWow, 118 }, { kFlutter, 70 }, { kModel, 53 }, { kFailure, 50 }, { kDipDryType, 1 } });
        prog("Maintenance Phase", { { kFailure, 110 }, { kDipFailure, 1 }, { kDipBounce, 1 }, { kDipRandom, 1 }, { kRampSpeed, 50 } });
        prog("Tape Hopper", { { kModel, 127 }, { kDipModel, 1 }, { kDipBounce, 1 }, { kDipRandom, 1 }, { kRampSpeed, 70 } });
        prog("Stereo Splitter", { { kWow, 0 }, { kFlutter, 0 }, { kSaturate, 0 }, { kModel, 0 }, { kFailure, 90 }, { kDipSnagByp, 1 },
                                  { kDipSpread, 1 }, { kDipMiso, 1 }, { kNoise, 0 } });
        prog("Tape Stop", { { kAuxMode, 0 }, { kAuxOnset, 60 } });
        prog("Classic Filter Sweep", { { kDipClassic, 1 }, { kModel, 70 }, { kDipModel, 1 }, { kDipBounce, 1 }, { kDipSweep, 1 }, { kRampSpeed, 40 } });
        prog("Classic Freeze", { { kDipClassic, 1 }, { kAuxMode, 2 }, { kDipDropByp, 1 }, { kDipSnagByp, 1 }, { kModel, 110 }, { kSaturate, 127 } });
        // 0.2.0: the BENT page
        prog("Bent: Dying Player", { { kModel, 101 }, { kWow, 50 }, { kFlutter, 45 }, { kBend, 1 }, { kBBatt, 2 }, { kBPinch, 40 },
                                      { kBCapstan, 58 } });
        prog("Bent: Tracking Error", { { kModel, 24 }, { kNoise, 2 }, { kMechNoise, 20 }, { kBend, 1 }, { kBHeadSw, 90 }, { kBAzimuth, 70 },
                                       { kBWhack, 30 } });
        prog("Bent: Wand Waver", { { kModel, 43 }, { kWow, 30 }, { kBend, 1 }, { kBDemag, 100 }, { kBPinch, 30 } });
        prog("Bent: Half Speed Slap", { { kModel, 53 }, { kSaturate, 80 }, { kBend, 1 }, { kBCapstan, 0 }, { kBWhack, 70 }, { kBBatt, 1 } });
    }

    gen::Engine engine_;
    gen::Ramper ramper_;
    double fs_ = 48000.0;
    bool prevEngage_ = true;
    // deferred prepare / reset (set from any thread, done on the audio thread)
    std::atomic<double> pendingFs_{ 0.0 };
    std::atomic<bool> resetPending_{ true };
    // preset slots: written by the audio thread, read by saveExtraState (UI thread)
    SlotA slots_[2];
    std::atomic<float> eff_[kNumParams];
    std::atomic<bool> held_[kNumParams];
    float heldAt_[kNumParams] = {};
    float lastSave_[2] = { 0.0f, 0.0f };
    int lastPreset_ = 1;
    // a loaded state, handed from loadExtraState (UI thread) to the audio thread
    enum { kStageIdle, kStageWriting, kStageReady, kStageReading };
    Staged staged_{};
    std::atomic<int> stage_{ kStageIdle };
};

GC_PLUGIN_ENTRY(GenLoss)
