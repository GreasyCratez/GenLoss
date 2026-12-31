# GenLoss

GenLoss is a stereo tape-machine effect for standalone Akai MPCs. It adds wow, flutter, tape saturation, the tone of
twelve tape machines, tape failures, hiss and hum. It is a Generation Loss MKII-style pedal effect.

![GenLoss PEDAL page](docs/screenshots/genloss.png)

Not affiliated with or endorsed by the makers of the original hardware.

## Requirements

- MPC OS 3.10.1 or later.
- On the MPC, open **Preferences > Enhancements (Beta)**. Turn on **Enable Enhancements** and
  **External Plugin Support**. Then restart the MPC.

## Install

**With the OpenMPC Plugin Manager.** The [OpenMPC catalog](https://open-mpc.github.io/) lists GenLoss with the id
`genloss`.

1. Install the Plugin Manager on the MPC. Follow [Install the Plugin Manager](https://open-mpc.github.io/install.html).
2. Open the Plugin Manager and select GenLoss.
3. Push **Apply**. The MPC restarts once.

**By hand.**

1. Download `GenLoss-<version>-mpc-sdk.zip` from the [Releases](../../releases) page.
2. Unzip it.
3. Copy the folder `GreasyCratez - VST - GenLoss` into a folder named `VST2 Plugins` at the root of an MPC drive.
4. Restart the MPC.

To use it, add an insert effect: **External VST Plugins > GreasyCratez > GenLoss**.

## MPC Sample (Knob FX)

GenLoss runs on the MPC Sample as Knob FX.

1. Use MPC Sample firmware 1.4.0 or later.
2. Open **MIDI Config > Dev Enhancements (Beta)** and turn on **Custom Plug-In Support**.
3. Copy the plugin folder to the microSD card in SD Card Access mode.

| Knob | Normal | SHIFT |
|---|---|---|
| 1 | Wow | Flutter |
| 2 | Saturate | Failure |
| 3 | Volume | Model |

The MPC Sample shows only these six knobs. The skin and the other parameters are not shown there (Knob FX has no
screen for plugins). From 0.3.0 the Noise Gate is on by default, so GenLoss is silent on the MPC Sample when no audio
comes in.

## Pages and Q-Links

The PEDAL and HIDDEN pages use Q-Link columns. Each column is one bank, read from top to bottom. The DIPS, MIDI and
BENT pages use Q-Link rows, read from left to right.

**PEDAL**: the pedal face. The hidden panel is on the right of the same screen.

| Bank 1 | Bank 2 | Bank 3 |
|---|---|---|
| Wow | Volume | Model |
| Flutter | Saturate | Failure |
| Aux Mode | Dry | Noise |
| Aux | Preset | Bypass |

**HIDDEN**: the same screen. The Q-Links control the hidden panel.

| Bank 1 | Bank 2 | Bank 3 |
|---|---|---|
| Aux Onset | Ramp Speed | Bypass Type |
| Hiss Level | Mech Noise | Crinkle |
| Ramping | Input Gain | Noise Gate |
| - | Expression | Exp Active |

**DIPS**: the 16 dip switches.

| Row | Q-Links |
|---|---|
| 1 | Ramp Wow, Ramp Flutter, Ramp Sat Gen, Ramp Fail HP |
| 2 | Ramp Model LP, Bounce, Random, Sweep |
| 3 | Polarity, Classic, Miso, Spread |
| 4 | Dry Type, Drop Byp, Snag Byp, Hum Byp |

**MIDI**: expression, ramp speed, MIDI channel, ramping, preset save and the CC chart.

| Row | Q-Links |
|---|---|
| 1 | Expression, Ramp Speed, MIDI Ch, Ramping |

**BENT**: circuit bends on the tape transport. All bends are off while Bend is down.

| Row | Q-Links |
|---|---|
| 1 | Capstan, Pinch, Azimuth, Demag |
| 2 | Whack, Head Sw, Batt, Bend |

The full manual is [docs/MANUAL.md](docs/MANUAL.md). The MIDI CC map is [docs/CC-MAP.md](docs/CC-MAP.md).

| | |
|---|---|
| ![HIDDEN](docs/skin-preview/GenLoss%20-%20HIDDEN.png) | ![DIPS](docs/skin-preview/GenLoss%20-%20DIPS.png) |
| ![MIDI](docs/skin-preview/GenLoss%20-%20MIDI.png) | ![BENT](docs/skin-preview/GenLoss%20-%20BENT.png) |

## Tested on

From [tested.json](tested.json):

| Version | Device | MPC OS | Date |
|---|---|---|---|
| 0.2.1 | MPC Key 61 | 3.10.1.12 | 2026-12-05 |
| 0.3.2 | MPC Key 61 | 3.11.0.12 | 2026-12-20 |
| 0.4.0 | MPC Key 61 | 3.11.0.12 | 2026-12-22 |

The Key 61 ran this same build under the version number 0.3.1, before the bump to 0.3.2 (0.3.2 changes only the BENT page's logo).
Not tested on a 64-bit MPC or on the MPC Sample.

## Build from source

Put this repo in `plugins/GenLoss` of Akai's MPC Plugin SDK, or set `MPC_SDK` to the SDK folder. Then run
`python tools/build_all.py` with a Python that has Pillow. Release steps: [docs/RELEASING.md](docs/RELEASING.md).

## Contact

Found a bug? Open an issue here with the plugin version, your MPC model and MPC OS version.
Anything else: [support@greasy.wtf](mailto:support@greasy.wtf). New releases and announcements:
[Discord](https://greasy.wtf/discord). Made something with it? We love being tagged:
[X @GreasyCratez](https://x.com/GreasyCratez) · [Instagram @greasy.wtf](https://instagram.com/greasy.wtf),
or post it in #show-and-tell on [Discord](https://greasy.wtf/discord).
All GreasyCratez plugins: [greasy.wtf/cratez](https://greasy.wtf/cratez) and [mpcplug.com](https://mpcplug.com).
The plugins are free. [Leave a tip](https://ko-fi.com/greazy).

## Licence

MIT ([LICENSE](LICENSE)). All DSP is original. Fonts: Barlow Semi Condensed and Sedgwick Ave, SIL Open Font License
([tools/fonts/](tools/fonts/)). Built with Akai's MPC Plugin SDK. Generation Loss is a trademark of its owner.

## Changes

- **0.4.0** (2026-12-22) The PEDAL and HIDDEN pages in 3D: the tape machine and its hidden-options panel on a wooden desk, bigger print, glass value windows. Sound, parameters, Q-Links unchanged.
- **0.3.2** (2026-12-20) BENT page: the Greasy.wtf mark replaces the old crate logo. Sound, parameters, Q-Links unchanged.
- **0.3.1** (2026-12-12) Picking a preset in the MPC's PRESET menu now moves the knobs on the screen to the preset's values. Before, the sound changed but the knobs kept showing the old settings. Sound and parameters unchanged.
- **0.3.0** Noise Gate on the HIDDEN page (a new parameter, appended; saved projects open with it
  on). On: hiss, hum and the crinkle sound play only while audio comes in, then fade out (0.3 s hold, about
  0.5 s fade). Off: always-on noise, as in 0.2.1. Asked for in issue #1 (noise heard on the MPC Sample when stopped).
- **0.2.1** First release.
