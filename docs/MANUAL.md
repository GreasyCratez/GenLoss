# GenLoss manual

GenLoss is a stereo tape-machine effect for standalone Akai MPCs. The signal goes onto a modelled tape and plays back
from a moving head. GenLoss adds wow, flutter, tape saturation, the tone of a tape machine, tape failures, hiss and
hum. The layout and the MIDI CC values follow a Generation Loss MKII-style pedal.

Not affiliated with or endorsed by the makers of the original hardware.

## Signal flow

1. Input Gain sets the level into the tape.
2. Saturate adds magnetic saturation.
3. The signal goes onto the tape. Wow, Flutter and the failures move the read head.
4. Model sets the tone of the playback machine.
5. Noise adds hiss and mechanical noise. With Noise Gate on, the noise plays only while audio comes in.
6. Volume sets the wet level. Dry adds the clean input.

## PEDAL page

| Control | Range | What it does |
|---|---|---|
| Wow | 0 to 127 | Adds slow, random pitch drift. |
| Volume | Off to +6 dB (0 dB at 64) | Sets the output level of the wet signal. |
| Model | Off, VHS G1, VHS G2, VHS G3, 4-Track, 4-Trk Half, Camcorder, Dicta Ext, Dicta Int, Toy, Personal, Decayed, Reel | Selects the tone of a tape machine. With Classic on: a resonant low-pass filter, 150 Hz to 20 kHz. |
| Flutter | 0 to 127 | Adds fast pitch and level movement. |
| Saturate | 0 to 127 | Adds magnetic saturation. The top 30 % is mis-biased and rough. With Classic on: a sample-rate reducer, 1.2 kHz to Pristine. |
| Failure | 0 to 127 | Adds drops, snags, crinkles and pops. With Classic on: a resonant high-pass filter, 12 Hz to 5 kHz. |
| Aux Mode | Stop, Filter, Fail | Selects what AUX does. |
| Dry | None, Small, Unity | Adds the clean input to the output. |
| Noise | None, Mild, Heavy | Adds tape hiss and mechanical noise. |
| Aux | Off, On | Starts the AUX action. Touch to latch. |
| Preset | Left, Live, Right | Live plays the controls. Left and Right recall a saved slot. |
| Bypass | Off, On | Turns the effect on or off. |

**AUX actions.**

| Aux Mode | What happens |
|---|---|
| Stop | The tape slows down to a stop in the Aux Onset time. Turn AUX off and the tape spins up again. |
| Filter | The model tone fades out in the Aux Onset time. |
| Fail | Failure rises to maximum in the Aux Onset time. |

**Preset slots.** Save L and Save R (MIDI page) store the current settings. Set Preset to Left or Right to hear a
slot. The controls on the screen do not move. When you move a control, that control takes over from the slot. The
slots save with the project.

## HIDDEN page

| Control | Range | What it does |
|---|---|---|
| Aux Onset | 80 ms to 4.8 s (Stop); 5 ms to 5 s (Filter, Fail) | Sets the time of the AUX action. |
| Hiss Level | 0 to 127 (64 = nominal) | Sets the level of the tape hiss. |
| Ramping | Stop, Run | Stop holds the ramp where it is. |
| Ramp Speed | 30 s to 0.1 s | Sets the time of one ramp cycle. |
| Mech Noise | VCR 100 to Off (64) to Hum 100 | Left of centre: VCR transport noise. Right of centre: 60 Hz hum. |
| Input Gain | Line, Inst, High | Sets the level into the tape (x1, x2, x4). |
| Expression | 0 to 127 | The expression pedal value. Active only with Exp Active on. |
| Bypass Type | True, DSP | True: the bypass switches in 2 ms. DSP: the bypass fades in 40 ms. |
| Crinkle | 0 to 127 | Sets the level of the crinkle and pop sound. |
| Noise Gate | Off, On (default On) | On: hiss, hum, VCR noise and the crinkle sound play only while the input is above -60 dBFS. They stop 0.3 s after the input stops and fade out in about 0.5 s. Off: the noise plays all the time, like the pedal. Not saved in the L and R preset slots. |
| Exp Active | Off, On | Expression moves the knobs that the dips select. With no dip on, it is a volume pedal. |

## DIPS page

**Left bank: CONTROL.**

| Dip | What it does |
|---|---|
| Ramp Wow, Ramp Flutter, Ramp Sat Gen, Ramp Fail HP, Ramp Model LP | That knob follows the ramp or the expression pedal. |
| Bounce | On: the ramp moves all the time. Off: one ramp each time you turn the effect on. |
| Random | The ramp jumps to random levels in place of a triangle. |
| Sweep | Bottom: the knob sets the top of the range. Top: the knob sets the bottom. |

**Right bank: CUSTOMIZE.**

| Dip | What it does |
|---|---|
| Polarity | Fwd or Rev: the direction of the ramp and the expression. |
| Classic | The first version of the pedal: Model = low-pass, Failure = high-pass, Saturate = sample-rate reducer. |
| Miso | Mono in, stereo out. |
| Spread | The failures are different on the left and the right. With Classic on, the wet signal pans with the wow. |
| Dry Type | The dry signal also gets saturation, the model and the drops. |
| Drop Byp | Failure makes no drops. |
| Snag Byp | Failure makes no snags. |
| Hum Byp | No mechanical noise. Only hiss. |

**Freeze.** With Classic on, set Aux Mode to Fail, and turn on Drop Byp and Snag Byp. Then AUX loops the last 0.3 s.

## MIDI page

| Control | Range | What it does |
|---|---|---|
| Expression | 0 to 127 | Same as on the HIDDEN page. |
| Ramp Speed | 30 s to 0.1 s | Same as on the HIDDEN page. |
| MIDI Ch | 1 to 16 | The channel for the CC chart. The plugin sends and receives no MIDI. |
| Ramping | Stop, Run | Same as on the HIDDEN page. |
| Exp On | Off, On | Same as Exp Active. |
| Save L, Save R | touch | Store the current settings in a preset slot. |

The page also shows the CC chart. See [CC-MAP.md](CC-MAP.md).

## BENT page

Plugin-only circuit bends on the tape transport. While Bend is down, the bends do nothing and the output is the same
as the stock effect.

| Control | Range | What it does |
|---|---|---|
| Capstan | -12 st to Stock to +12 st | Changes the tape speed. The speed glides to the knob with a small overshoot. |
| Pinch | Off to 100 % | Random drags slow the tape, then it catches up. The sound gets darker while it drags. |
| Azimuth | Off to 100 % | The right channel reads up to 1 ms late, and the treble decreases. In mono it combs. |
| Demag | Off to 100 % | A 60 Hz hum grows, the treble goes away and the level drops, slowly. |
| Whack | Off to 100 % | Random shocks: wow and flutter bursts, a drop-out and a low thump. |
| Head Sw | Off to 100 % | VCR head-switching clicks, tracking noise and short drop-outs. |
| Batt | 9V, 6V, 3V | 9V is stock. 6V: the pitch dips on loud input. 3V: deeper dips, slower tape, stalls, less bass. |
| Bend | Off, On | Turns all bends on or off. |

## Program-mode Q-Links

| Q-Link | 1 | 2 | 3 | 4 |
|---|---|---|---|---|
| 1-4 | Aux Mode | Dry | Noise | Aux |
| 5-8 | Mech Noise | Crinkle | Ramp Speed | Expression |
| 9-12 | Model | Volume | Aux Onset | Hiss Level |
| 13-16 | Wow | Flutter | Saturate | Failure |

## MPC Sample (Knob FX)

| Knob | Normal | SHIFT |
|---|---|---|
| 1 | Wow | Flutter |
| 2 | Saturate | Failure |
| 3 | Volume | Model |

## Programs

| Program | What it shows |
|---|---|
| Init | The default settings. |
| Clean Machine | All effects off. |
| Rental Tape | A worn VHS tape. |
| Third Dub | A tape copied three times. |
| Tape Chorus | Wow with the dry signal at unity. |
| Toy Recorder | The toy model with high wow and flutter. |
| Melted | Very high wow, with Dry Type on. |
| Maintenance Phase | The ramp moves Failure at random. |
| Tape Hopper | The ramp moves Model at random. |
| Stereo Splitter | Different failures on the left and the right. |
| Tape Stop | AUX stops the tape. |
| Classic Filter Sweep | Classic mode with the ramp on the low-pass. |
| Classic Freeze | Classic mode set up for Freeze. |
| Bent: Dying Player | Low battery and pinch. |
| Bent: Tracking Error | Head switching and azimuth. |
| Bent: Wand Waver | Demagnetiser and pinch. |
| Bent: Half Speed Slap | Capstan an octave down and whack. |

## Procedures

**Stop the tape**

1. Set Aux Mode to Stop.
2. Set Aux Onset on the HIDDEN page.
3. Touch AUX. The tape slows down to a stop.
4. Touch AUX again. The tape spins up.

**Make a chorus**

1. Set Dry to Unity.
2. Set Wow to about 45.
3. Set Failure to 0.

**Use the expression pedal on a knob**

1. On the DIPS page, turn on the dip for the knob (for example Ramp Wow).
2. Turn on Exp Active.
3. Move Expression with a Q-Link.

**Save a preset slot**

1. Set the controls.
2. On the MIDI page, touch Save L.
3. Set Preset to Left to recall it.

## Limits

- With Noise Gate off, GenLoss outputs hiss when the input is silent. Turn Noise Gate on (the default), or set Noise to
  None, for silence.
- The Noise Gate listens to the input only. A very quiet tail under -60 dBFS plays without hiss.
- Volume stays Volume while ramping. Ramp Speed is a separate control.
- AUX latches. It has no hold-for-momentary mode.
- The MPC has no expression input. Expression is a parameter, active only with Exp Active on.
- Not modelled: the analog bypass relay, the external AUX switch, the pedal's 122 MIDI preset slots.
- The manuals of the original pedal give almost no numbers. Rates, depths and the twelve tone curves are set by ear.

## CPU

On a desktop PC, the DSP test measures 0.9 % of one core with every stock feature on, and 1.0 % with every bend on
too. The CPU load on the MPC is not measured.
