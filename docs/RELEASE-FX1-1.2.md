# AISLING FX-1 1.2

A microphone with no computer, and AISLING's new look. AISLING FX-1 makes the M-VAVE FM-1 an effects box: sound goes in over
USB, through AISLING's filter, echo, plate reverb and the effects on its keys, and comes out of the 3.5 mm socket.

## New

- **A sound card instead of a computer.** Plug a microphone or an instrument into a USB sound card and the card into the
  FM-1. Press GLO and turn KNOB 1, **Input**, to **Card**: the screen says PLAYING with the card's name. The FM-1 gives the
  card no power, so it needs a USB-C charge splitter and a charger, or a powered hub. The card must be an ordinary USB audio
  (class 1) input, 16-bit, 44.1 or 48 kHz. While Input is Card, the FM-1 is not on USB to a computer; it starts on
  Mac/PC every time.
- **The look.** Green, white and orange with dark blue, large type, and the knobs as torcs (twisted rings). A knob's value shows
  large on a dial while you turn it. The screen is dark to start; the light one is still on the Journey page.
- **Gnomes.** Left alone for 20 seconds with sound coming in, the screen becomes a quilt of gnomes. Touch anything to go back.

## Changed

- The code under it is AISLING 1.13's (1.1 was on 1.4's). The effects work as they did.
- **Saves are in a newer format.** 1.2 reads what FX-1 1.1 saved. An FX-1 before 1.2, or an AISLING before 1.11, can't read
  what 1.2 saves and starts on its own recipes. Back up first if you may go back (`tools/fm1_link.py backup DIR`).

## Tried, and not yet

- This package, on one FM-1 (the first flash chip): a Mac's sound played through it for 12 seconds with no dropout.
- A test build of the same code, on another FM-1 (the second flash chip): the same, a microphone through one USB sound card
  works, and its settings carried over.
- In the simulator: the full test suite passes.
- Not yet: other sound cards, the delay on a microphone, a long session, other computers, and the install page with FX-1.

## Installing

Download `aislingfx-1.2.fwsc` below and use the command-line installer (see the
[README](https://github.com/stephencummins/fx1-aisling#installing)), or use Chrome or Edge on
[its install page](https://aisling.stephen8n.com/fx1/install/): check that the page says 1.2, as it may be updated a little after this release. It goes on over
AISLING, another firmware or the stock one. Its identity is FM-1_391010200. The
[manual](https://github.com/stephencummins/fx1-aisling/blob/main/docs/FX1.md) has every control.

Built with `./build.sh --release 1.2 --fx`. sha256 of the package:
`4c3f37d8466f15b4edbe3d97094270cd3ef2807ae686dfaa22251a951a3eabd3`. By CU_STE ([www.stephen8n.com](https://www.stephen8n.com)).
GPL-3.0-only. Installing is at your own risk.
