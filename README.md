# AISLING FX-1 for the M-VAVE FM-1

<img src="docs/card-fx1.png" width="240" height="240" alt="AISLING FX-1: a gold 8-bit harp on green, with FX beside it">

**[Download 2.0](https://github.com/stephencummins/fx1-aisling/releases/tag/v2.0)** · **[Manual](docs/FX1.md)** ·
**[The pedals](https://aisling.stephen8n.com/fx1/pedals/)** · **[AISLING](https://aisling.stephen8n.com/)**

By CU_STE · [www.stephen8n.com](https://www.stephen8n.com)

## What?

AISLING FX-1 turns an M-VAVE FM-1 into a box of eight effects pedals. The sound comes in over its USB socket: from a
microphone, a guitar or a pickup through a USB sound card, or from a computer that uses **AISLING FX-1** as its sound
output. It goes through one pedal, or a chain of up to four, and comes out of the FM-1's 3.5 mm socket. From a computer,
the same sound goes back up the cable too, so it can be recorded. It needs no driver: it is a standard USB audio
device, 44.1 kHz, 16-bit, stereo.

![The eight pedals: Undertoad, Snailmale, Man-Moth, Pygmalion, Newtral, L-ion, Mogpie and Pan](docs/img/fx1-pedals.png)

**The pedals are new in 2.0.** 1.2 had AISLING's filter, echo, reverb and key effects instead.

It is [AISLING](https://github.com/stephencummins/fm1-aisling) with its voices taken out: no harps, no drone, no flute,
only the sound that comes in. The same source builds both; `--fx` builds this one.

**No computer needed.** A microphone or an instrument can go in through a USB sound card: press GLO and
set Input to Card. The FM-1 gives the card no power, so it takes a USB-C charge splitter and a charger, or a powered hub.
How to: [the manual](docs/FX1.md#a-sound-card-instead-of-a-computer).

**Status.** The pedals have been played on one FM-1, with a harp and a clip-on microphone, and with an electric guitar. Pan, the presets, and adding and removing
pedals are newer: on that FM-1, and tested in the simulator. Not yet known: how hard a chain of four works the processor, the latency, a long session, and
other sound cards. The [manual](docs/FX1.md#8-what-has-been-tried) keeps the list.

**Saved settings.** It doesn't save by itself: hold GLO (or SAVE) for half a second. That keeps every pedal's knobs, the
chain and the settings. FX-1 is AISLING underneath and saves where AISLING does. NACHTFAHRT, DUB-1 and AMB-1 save in the same
place in the FM-1's memory, so a save in FX-1 replaces theirs, and theirs replaces FX-1's. Installing another firmware may
lose what FX-1 saved. FX-1 uses no samples.

**MIDI.** FX-1 sends none. Coming in, a program change (0 to 7) chooses a pedal, and CC 16 to 19 turn the four knobs of the
pedal on the screen.

## In short

| | |
|---|---|
| MASTER | The level at the 3.5 mm socket (the stream back to the computer doesn't follow it) |
| KNOBS 1 to 4 | The pedal's four knobs |
| White keys 1 to 8, or PRESETS | A pedal: Undertoad (reverb and wah), Snailmale (holds a chord), Man-Moth (chorus and other movement), Pygmalion (drive and fuzz), Newtral (tape echo), L-ion (synths that follow you), Mogpie (stutters and backwards bits), Pan (panpipes that circle your head) |
| Hold one white key, tap another | Chain them, up to four |
| White keys 9 to 14 | Six presets. Hold for a second to keep your own there, four seconds to bring the original back |
| White keys 15 and 16 | Snailmale lets go, or catches |
| GLO | The settings (Input, Screen, Lights, Save); again, the list of pedals. Held: save |
| GLO twice, then hold a pedal's key two seconds | Takes that pedal off, or brings it back. [More presets](https://aisling.stephen8n.com/fx1/pedals/shelf/) go on from a computer |
| HOME | The pedal |

The [manual](docs/FX1.md) has every pedal and knob.

## Installing

Install it from Chrome or Edge on [its install page](https://aisling.stephen8n.com/fx1/install/). Or download
`aislingfx-2.0.fwsc` from [the 2.0 release](https://github.com/stephencummins/fx1-aisling/releases/tag/v2.0)
and install it over AISLING, another firmware or the stock one with the command-line installer, which is in this
repository (Python 3 with mido and python-rtmidi; the FM-1 connected by USB):

```
git clone https://github.com/stephencummins/fx1-aisling
pip3 install mido python-rtmidi
python3 fx1-aisling/tools/fm1_install.py aislingfx-2.0.fwsc
```

Its identity is FM-1_391 and six digits (2.0 is FM-1_391020000), so The Firmware Hub and AISLING's web installer
don't take it for AISLING. To go back, install AISLING from its [web installer](https://aisling.stephen8n.com/install/),
or the stock firmware ([Back to stock](https://aisling.stephen8n.com/install/#stock)).

## Building and testing

The toolchain is AISLING's, NACHTFAHRT's and DUB-1's (see [BUILDING.md](BUILDING.md)):

```
tests/run_tests.sh      # the engine, the platform, the app in a simulator, FX-1's own tests
./build.sh --fx         # build/aislingfx-dev.fwsc (--release 2.0 --fx: build/aislingfx-2.0.fwsc)
./build.sh              # without --fx: AISLING, byte for byte
```

`build/host/amb_host_fx SCRIPT OUTDIR` (from `host/build_host.sh`) runs FX-1 on a computer from a script
(`tests/scenarios-fx/`), with audio and screenshots coming out; `AMB_FXSTATE` sets the stream's state.

## Credits

AISLING FX-1 is by CU_STE ([www.stephen8n.com](https://www.stephen8n.com)). It is AISLING's own code with a second
USB sound stream, the one coming in, and the voices left out; everything else is AISLING's, and comes from where
AISLING's does. AISLING is a fork of [NACHTFAHRT](https://github.com/FartyPants/fm1-nachtfahrt) by FartyPants
(GPL-3.0-only), a fork of [DUB-1](https://github.com/sbegueria/fm1-dub), a fork of
[AMB-1](https://github.com/charlesvestal/fm1-amb) by Charles Vestal (GPL-3.0-only): the echo chain, the plate, the
pieces system, the UI and the platform come from there. The reverb is Jon Dattorro's plate ("Effect Design, Part 1",
JAES 1997), as in [FoMni-1](https://github.com/charlesvestal/fm1-fomni); Shimmer's octave shifter follows OCT UP and
its SHIMMER in [Felucca](https://github.com/hugelton/Felucca)'s performance layer (Leo Kuroshita, Hügelton
Instruments; also in [Skiff](https://github.com/illuminus5/skiff)); the granular cloud (Freeze) follows the design of
CLOUD in [JIANT](https://github.com/juanjiant-bit/JIANT) (GPL-3.0). The platform (hardware layer, USB, update loader,
storage, installer) is [Felucca](https://github.com/hugelton/Felucca)'s
by Leo Kuroshita (Hügelton Instruments), by way of [X0X](https://github.com/charlesvestal/fm1-x0x), FoMni-1, AMB-1,
DUB-1 and NACHTFAHRT. The sleep timer is an idea from [ZEN-1](https://github.com/aceyprime/zen-1) (aceyprime) and
[Penumbra](https://github.com/MadMooneyham/Penumbra) (Lunar Eclipse Forge), and program change and MIDI CCs for the
knobs from Penumbra. AISLING's [README](https://github.com/stephencummins/fm1-aisling#credits) has its full credits,
for the voices this build leaves out. GPL-3.0-only; see [LICENSING.md](LICENSING.md).

M-VAVE and FM-1 are trademarks of their owners. AISLING FX-1 is not affiliated with M-VAVE, Hügelton Instruments or
NACHTFAHRT's author.
