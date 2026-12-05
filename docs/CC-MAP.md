# GenLoss MIDI CC map

Every GenLoss parameter holds the value the original pedal reads on its MIDI CC. An MPC MIDI track (channel 2 by
default, the pedal's default) can send the same numbers to the pedal. GenLoss itself receives no MIDI, because the
MPC gives effects none. Source: the pedal's MIDI manual.

| CC | Parameter | Values |
|---|---|---|
| 14 | WOW | 0-127 |
| 15 | VOLUME | 0-127 (64 = unity, 127 = about 2x) |
| 16 | MODEL / LP | 0 Off, 15, 24, 33, 43, 53, 62, 72, 82, 91, 101, 111, 127 (the twelve models) |
| 17 | FLUTTER | 0-127 |
| 18 | SATURATE / GEN | 0-127 |
| 19 | FAILURE / HP | 0-127 |
| 20 | RAMP SPEED | 0-127 |
| 21 | AUX toggle | 1 Stop, 2 Filter, 3 Fail |
| 22 | DRY toggle | 1 None, 2 Small, 3 Unity |
| 23 | NOISE toggle | 1 None, 2 Mild, 3 Heavy |
| 24 | AUX ONSET (hidden) | 0-127 |
| 26 | BYPASS TYPE (hidden) | below 64 true, above 64 DSP |
| 27 | HISS LEVEL (hidden) | 0-127 |
| 28 | MECHANICAL NOISE (hidden) | 0-127, 64 = none, up = hum, down = VCR noise |
| 29 | CRINKLE / POP LEVEL (hidden) | 0-127 |
| 32 | INPUT GAIN (hidden) | 1 Line, 2 Instrument, 3 High gain |
| 52 | RAMPING | 0 stop, 1+ run |
| 61-68 | CONTROL dips | WOW, FLUTTER, SAT GEN, FAILURE HP, MODEL LP, BOUNCE, RANDOM, SWEEP (0 off / B, 1+ on / T) |
| 71-78 | CUSTOMIZE dips | POLARITY, CLASSIC, MISO, SPREAD, DRY TYPE, DROP BYP, SNAG BYP, HUM BYP (0 off, 1+ on) |
| 100 | EXPRESSION (EOM) | 0-127 |
| 102 | BYPASS footswitch | 0 off, 1+ on |
| 103 | AUX footswitch | 0 off, 1+ on |
| PC | presets | 0 live, 1 = right slot, 2 = left slot |

Plugin only (no pedal CC): the preset toggle, EXP ON, MIDI CH, SAVE L / SAVE R and the eight BENT parameters.
