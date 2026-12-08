// gen_params.h - GenLoss parameter list and its map onto the Generation Loss MKII's MIDI CCs.
//
// SPDX-License-Identifier: MIT
//
// PARAMETER ORDER IS FROZEN (saved projects, the skin and Q-Links depend on it). Only ever append.
//
// Every knob parameter holds the pedal's own MIDI value (0..127) and every switch the pedal's step, so a plugin value
// is the CC value the real pedal wants (Generation Loss MKII MIDI manual). kCC below is that map; it is also printed
// in docs/CC-MAP.md and drawn on the skin's MIDI tab. Default MIDI channel 2 (the pedal's default).

#pragma once

namespace genp {

enum P
{
    // --- pedal face: one column per vertical strip (the Q-Link banks of the PEDAL tab) -----------------------
    kWow, kFlutter, kAuxMode, kAux,            // left strip:   WOW, FLUTTER, AUX toggle (STOP/FILTER/FAIL), AUX footswitch
    kVolume, kSaturate, kDry, kPreset,         // centre strip: VOLUME (RAMP), SATURATE/GEN, DRY toggle, preset toggle
    kModel, kFailure, kNoise, kEngage,         // right strip:  MODEL/LP, FAILURE/HP, NOISE toggle, BYPASS footswitch
    // --- hidden options (HIDDEN tab): each sits where it lives on the pedal (hold both footswitches) ----------
    kAuxOnset, kHiss,                          // under WOW, FLUTTER
    kRampSpeed, kMechNoise, kInputGain,        // under VOLUME (ramp speed), SATURATE, DRY toggle
    kBypassType, kCrinkle,                     // under MODEL, FAILURE
    // --- dip switches: left bank CONTROL (CC 61-68), right bank CUSTOMIZE (CC 71-78), left to right --------------
    kDipWow, kDipFlutter, kDipSat, kDipFailure, kDipModel, kDipBounce, kDipRandom, kDipSweep,
    kDipPolarity, kDipClassic, kDipMiso, kDipSpread, kDipDryType, kDipDropByp, kDipSnagByp, kDipHumByp,
    // --- MIDI / misc --------------------------------------------------------------------------------------------
    kRamping, kExpression, kExpActive, kMidiCh, kSaveL, kSaveR,
    // --- BENT page (0.2.0, appended): circuit bends on the transport, all inert while Bend is down --------------------
    kBCapstan, kBPinch, kBAzimuth, kBDemag, kBWhack, kBHeadSw, kBBatt, kBend,
    // --- 0.3.0, appended: HIDDEN tab, right column under the NOISE toggle --------------------------------------------
    kNoiseGate,                                // hiss / hum / crinkle follow the input (on) or run always (off)
    kNumParams
};

// CC number per parameter (-1 = plugin only, no pedal CC).
constexpr int kCC[kNumParams] = {
    14, 17, 21, 103,
    15, 18, 22, -1,
    16, 19, 23, 102,
    24, 27,
    20, 28, 32,
    26, 29,
    61, 62, 63, 64, 65, 66, 67, 68,
    71, 72, 73, 74, 75, 76, 77, 78,
    52, 100, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1,
    -1,
};

// Three-way toggles send 1 / 2 / 3 (left / centre / right) on the pedal (MIDI manual).
constexpr int kTriOut[3] = { 1, 2, 3 };
inline int triFromCC(int v) { return v <= 1 ? 0 : (v == 2 ? 1 : 2); }

}  // namespace genp
