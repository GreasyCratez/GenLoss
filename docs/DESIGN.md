# GenLoss engineering notes

Engineering notes: signal flow, algorithms, limits. The user manual is [MANUAL.md](MANUAL.md).

Sources: the manuals of the original pedal and of its first version (which CLASSIC recreates), its MIDI manual and
quick guide, a dip-switch guide, and photos of the panel. The manuals give almost no numbers (only VOLUME: noon unity,
max about 2x). Every time, depth and EQ value here is set by ear; see "Interpretations". All DSP is original and
MIT-licensed. No code was copied.

## Files

* `src/gen_engine.h` the DSP (no framework): record (saturation), tape ring + read head, failures, models, noise.
* `src/gen_params.h` the frozen parameter order and the CC map.
* `src/GenLoss.cpp` parameters, ramping / expression, the preset hold, deferred reset, value text.
* `tools/make_skin.py` the whole skin from code (one layout table for TUI.json and the previews).
* `tools/bent_board.py` (the shared BENT page renderer) and `tools/bent_spec.py` (this board).
* `tests/dsp_test.cpp`, `tests/plugin_e2e.cpp`.

## Engine

* **Record.** Input gain (LINE x1, INST x2, HIGH x4) into +6 dB pre-emphasis above 3 kHz, a saturator whose
  transfer curve shifts with the direction the signal moves (a small hysteresis loop that widens with SATURATE),
  then the exact inverse de-emphasis and a DC blocker. Make-up gain keeps the level steady across the knob. The top
  30 % adds bias offset and crossover loss: the "mis-biased, gnarly" end.
* **Tape.** The record output goes onto a 2^17-sample ring per channel; one Hermite-interpolated read head plays it
  back. Its delay is 3 samples plus WOW, FLUTTER, snags, crinkle jitter and the tape-stop offset, so with WOW and
  FLUTTER down the latency is 3 samples. With DRY at UNITY the moving delay against the dry gives the chorus.
* **WOW.** Two layered smooth-random curves (0.5-1.8 s and 0.18-0.6 s segments), depth up to 12 ms
  (`0.012 * s^2`, about 5 cents at 10 o'clock). CLASSIC also speeds it up as it deepens (0.6x to 3.6x).
* **FLUTTER.** Two fast smooth-random curves (40-160 ms segments), depth up to 0.35 ms, plus a level wobble up to
  +/-20 % (not in CLASSIC, which is pitch only, as the manual says).
* **Models.** Four biquads (high-pass, resonant low-pass, two peaks) per model. Parameters glide in 15 ms, so
  stepping or ramping MODEL ("Tape Hopper") morphs instead of clicking. Off is flat.
* **FAILURE.** Drops (0.15-2.4 per second, 20-350 ms, up to full silence), snags (a parabolic delay bump of
  30-130 ms, up to about 2 semitones), crinkle crumbling (sparse level dips + micro jitter, always on), and the
  crinkle/pop sound (sparse differentiated noise bursts, level from the hidden knob). SPREAD runs a second, separate
  failure stream for the right channel. Hiss and the crinkle sound are put on the tape, so drops and the model
  shape them; mechanical noise comes from the machine, after the model.
* **NOISE.** MILD -58 dB rms, HEAVY -40 dB rms of slightly pinked hiss, scaled by HISS LEVEL (64 = nominal).
  MECHANICAL NOISE: clockwise a 60 Hz hum with harmonics, counter-clockwise VCR transport noise (29.97 Hz head
  switching buzz, capstan whine, rumble). HUM BYP removes it.
* **AUX.** STOP: tape speed falls linearly to 0 in 80 ms .. 4.8 s (AUX ONSET), playback level with the square root
  of the speed. Release: spins back up 1.5x faster, then catches up at up to +12 % speed (a rubbery catch); if the
  tape had fully stopped it first jumps back to the live tape while silent. FILTER: crossfades the model out over
  the onset time. FAIL: FAILURE rises to maximum over the onset time.
* **CLASSIC.** MODEL = resonant low-pass 150 Hz-20 kHz, FAILURE = resonant high-pass 12 Hz-5 kHz (Q 2), SATURATE =
  GEN: sample-and-hold from 1.2 kHz to pristine with no anti-alias filter. Saturation is a fixed light soft clip.
  SPREAD pans the wet with the wow. AUX FAIL crushes GEN down to 1.2 kHz. AUX FAIL + DROP BYP + SNAG BYP is FREEZE:
  the last 0.3 s is copied and looped by two crossfading grains (still wobbled by WOW / FLUTTER).
* **Output.** VOLUME on the wet (`(v/64)^1.6` below noon, linear to 2x above). DRY adds the clean input (none /
  -9 dB / unity), or with DRY TYPE the saturated input through the model and the drops. A soft limiter above -1 dB.
* **Bypass.** BYPASS off passes the input untouched (MISO: right = left). True bypass switches in 2 ms, DSP bypass
  crossfades in 40 ms. Bypassing clears tape stop, freeze and failures.

## Ramping and expression

The CONTROL dips choose knobs. BOUNCE: triangle between the knob and 0 (SWEEP B) or 127 (SWEEP T); RANDOM: a new
random level every half cycle, smoothed over 20 ms. Off: one ramp when the pedal is engaged. POLARITY reverses
the movement. RAMP SPEED: 30 s per cycle at 0 down to 0.1 s at 127. EXP ON: EXPRESSION replaces the ramp; with no
target dips it is a volume pedal (the manual's behaviour).

## Interpretations (the manuals do not say)

* Every rate, depth and range above; the twelve EQ curves (the manual only names the machines).
* The model names: GenLoss uses generic names of its own (VHS G1-G3, 4-Track, 4-Trk Half, Camcorder, Dicta Ext /
  Int, Toy, Personal, Decayed, Reel) for the same twelve positions and CC values.
* CLASSIC AUX FAIL = GEN crush; AUX STOP and FILTER also work in CLASSIC.
* RANDOM = stepped random (the manual likens "Tape Hopper" to sample and hold).

## Where the plugin differs from the pedal

* **VOLUME stays VOLUME while ramping**; RAMP SPEED is its own knob (HIDDEN tab, under VOLUME, and the MIDI tab).
  On the pedal the VOLUME knob turns into ramp speed and you hold AUX to set the volume.
* **AUX is a switch** (touch to latch); there is no hold-for-momentary on a touch screen.
* **BYPASS defaults to on** (engaged), so the plugin does something when you insert it.
* **Expression:** the MPC has no expression input; EXPRESSION (CC100) takes over when EXP ON is set (a plugin-only
  switch standing for "a pedal is plugged in").
* **Not modelled:** the analog bypass relay, the external AUX switch (CC105-107), CC104 ALT, CC111 preset save,
  the 122 MIDI preset slots (two toggle slots only, as on the panel).

## CPU

On a desktop PC (x86, 48 kHz), with every stock feature on (wow, flutter, saturation, failure with SPREAD, model,
heavy noise, VCR noise, DRY TYPE), the DSP test measures 0.9 % of one core. With every bend on too, it measures 1.0 %.
The CPU load on the MPC is not measured. The plugin starts no threads and makes no host calls.

## BENT page

Eight parameters follow Save Right (`b_capstan`, `b_pinch`, `b_azimuth`, `b_demag`, `b_whack`, `b_headsw`, `b_batt`,
`b_bend`; no pedal CC). The engine's bend block (end of `Engine` in `gen_engine.h`) runs only while Bend is up. It has
its own random generator and never writes stock state, so Bend down is bit-identical to the stock path. With every
bend at rest, the bent read path also falls back to the exact stock read.

* Control rate (every 32 samples), `bendControl()`: motor spring 2.4 Hz with damping 0.45, pinch drags, battery sag
  and stalls, the demagnetiser approach, shocks, head-switch events, the tone coefficient.
* Audio rate, `bendRead()`: replaces the stock read. Varispeed with a 90 ms splice and a 25 ms crossfade, whack
  scramble and azimuth skew on the read delay, playback gain, a 2-pole tone low-pass, the 3V low cut, a 60 Hz hum
  phasor and a thump resonator.
* `bendPost()` adds the head-switch layer after the model EQ.
* `loadExtraState` accepts the shorter parameter count of states saved without the BENT parameters.
* Four "Bent: ..." programs come last.

Background for the bends: capstan-motor pitch mods from circuit bending, tape azimuth and demagnetiser artefacts, and
VCR servo and head-switching noise.

## Limits

* Not verified on hardware: the CPU load on the MPC.
* With NOISE at MILD (the default), the plugin outputs hiss when the input is silent. Set NOISE to NONE for silence.

## 3D face (0.4.0, 2026-12-22)

Skin only; `skins/Q-Links.json` is byte-identical to 0.3.2's. PEDAL and HIDDEN are one baked page: `tools/face3d.py` holds the
artwork and the flat positions, `tools/stomp3d/` is the family kit (its README has the loop), `tools/chassis/` the checked-in
results. Re-bake with `python tools/stomp3d/bake.py` (Blender 5.1); `build_all.py` never needs Blender. The wordmark spans all
three strips, so the outer Q-Link frames pass between its letters; each letter is registered with the gate on its own.
