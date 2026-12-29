# AISLING FX-1 2.0

Eight effects pedals in one M-VAVE FM-1. Sound goes in over USB, from a sound card or a computer, through one pedal or a chain of
up to four, and comes out of the 3.5 mm socket.

## New

- **Eight pedals**, each with its own screen, on white keys 1 to 8 and the PRESETS knob:
  Undertoad (a sinking reverb and a wah), Snailmale (catches a chord and holds it), Man-Moth (chorus, flange, phase, tremolo,
  vibrato, warble, lo-fi), Pygmalion (drive and fuzz), Newtral (a worn tape echo), L-ion (synths that follow your strings), Mogpie
  (stutters and backwards bits) and Pan (panpipes that circle your head).
- **Chains.** Hold one pedal's white key and tap another's, up to four at once.
- **Presets.** Six ready-made chains on white keys 9 to 14. Hold a key for a second to keep your own there.
- **Add and remove.** Take off the pedals you don't use, and put more presets on from
  [the web page](https://aisling.stephen8n.com/fx1/pedals/shelf/) (it may go up a little after this release).
- **Input is saved.** The FM-1 can start on Card. With no sound card in 20 seconds it goes back to Mac/PC.
- **A knob fills the screen** while you turn it.

## Changed

- **The pedals replace 1.2's controls**: AISLING's filter, echo, reverb and the effects on the keys are gone. If you use those,
  stay on [1.2](https://github.com/stephencummins/fx1-aisling/releases/tag/v1.2).
- It doesn't save by itself: hold GLO for half a second.
- Program changes 0 to 7 choose a pedal, and CC 16 to 19 turn its knobs.

## Tried, and not yet

- The pedals have been played on one FM-1 (the second flash chip), with a harp and a clip-on microphone, and with an electric guitar.
- The release package is on that FM-1: it starts, kept its saved settings, and showed no dropouts in a short check.
- In the simulator: the full test suite passes.
- Not yet: how hard a chain of four works the processor, the web page with a real FM-1, a stick-on pickup, other sound cards, the
  latency, a long session, and the install page with FX-1.

## Installing

Download `aislingfx-2.0.fwsc` below and use the command-line installer (see the
[README](https://github.com/stephencummins/fx1-aisling#installing)), or use Chrome or Edge on
[its install page](https://aisling.stephen8n.com/fx1/install/): check that the page says 2.0, as it may be updated a little after
this release. It goes on over AISLING, another firmware or the stock one. Its identity is FM-1_391020000. The
[manual](https://github.com/stephencummins/fx1-aisling/blob/v2.0/docs/FX1.md) has every control.

Built with `./build.sh --release 2.0 --fx`. sha256 of the package:
`17db516f34595d3cd9ed27c83502ea060424b23881b5ff6030c13f5c924be2e9`. By CU_STE ([www.stephen8n.com](https://www.stephen8n.com)).
GPL-3.0-only. Installing is at your own risk.
