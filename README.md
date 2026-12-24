# WERPSLICE for Digitakt mk1

**For the Elektron Digitakt mk1 (OS 1.54).** A new SRC machine: WERP's time-stretch with the SLICE machine's
slice grid. Load a loop (a break, say) and set its length in BARS, as on WERP. It plays at the project's tempo
without changing pitch, and each trig can play any slice of it.

![the machine menu](docs/menu.png)

## Using it

Pick it like any machine: **FUNC + SRC** opens the machine menu, where it sits under SLICE. Set SAMP to
your loop, and set BARS to the loop's length in bars (1, 2, 4 or 8). The slices then stay in time at any
tempo.

A trig plays from the slice **SLIC** picks, **LEN** slices long, and stops. **GRID** cuts the whole loop
into 4, 8, 16, 32 or 64 even slices, as the SLICE machine's GRID does. Lock SLIC on each trig to rearrange
the loop.

![the page](docs/page.png)

| knob | | |
|---|---|---|
| TUNE | Tune | the pitch, without changing the timing (as WERP) |
| MODE | Segment Mode | how each little segment of a slice plays: forward, reverse, or looping (as WERP) |
| **SLIC** | Slice Select | the slice a trig starts on, 1-64, or NOTE (below). Above the GRID, it plays the last slice, as SLICE does |
| SAMP | Sample Slot | the loop |
| **LEN** | Slice Length | how many slices a trig plays, one after another: 1-64 |
| **GRID** | Slice Grid | how many even slices the loop is cut into: 4, 8, 16, 32 or 64 |
| BARS | Bars | the loop's length in bars: 1, 2, 4 or 8 (as WERP) |
| LEV | Level | |

WERP's PLAY, SEG and BR are not on the page. They are fixed at FORWARD, 1/16 and off.

**SLIC = NOTE.** Turn SLIC all the way down. The trig's note, or the key in chromatic mode, or an incoming
MIDI note, picks the slice instead, as on the SLICE machine (the same notes give the same slices). The slice
plays at its own pitch: the note doesn't transpose it.

**MIDI.** SLIC, LEN and GRID take MIDI CC 24, 25 and 26 on the track's channel. The other knobs keep the
stock CCs (16-23). An LFO can modulate SLIC, LEN and GRID too, so a random LFO on SLIC picks a random slice
for every trig.

**Good to know**
- It is WERP underneath, so it sounds like WERP. Each slice is played in small segments, each starting in
  time. Below the loop's own tempo you hear small gaps between segments, unless MODE loops them.
- A slice smaller than a segment (GRID 64 on a 1-bar loop) is played in smaller segments, so a
  slice never runs into the next one.
- The AMP envelope (HLD, DEC) still decides how long a trig is heard, as on WERP. For long LENs, give it a
  long hold.
- Sounds and kits with WERPSLICE tracks are saved in the machine-pages format. Without this mod, a track
  set to WERPSLICE loads as ONESHOT.

## Installing

Load `elemods/werpslice-dt-0.2-os1.54.elemod` with the others in [elekloader](https://github.com/irpina/elekloader).
It needs core 3.0 or newer and machine-pages 1.4 or newer, which draws its pages. It is machine number 42.

## How it works

WERP cuts each sample into 256 equal points (a table per sample slot, 0x402fa380). A position for each
track, 256 units across the loop, moves with the tempo. Each time a segment's time comes, a voice plays the
segment from the table: 1/32, 1/16 or 1/8 of a bar long, so BARS and SEG set how many units a segment is. A
trig puts the position back to the start of the loop.

WERPSLICE is a machine that plays as WERP (render 1) and takes SLICE's parameter bank, so it can have a
second page. It wraps two stock routines:

- **0x400ece8e** moves every WERP track's position once a block and says which tracks start a segment.
  WERPSLICE's tracks are taken out of the stock routine and moved by its own code. A trig starts at the
  slice SLIC picks, and the position steps a segment at a time through the slices LEN gives. At their end
  it stops.
- **0x40074ebe** gives a segment's start and end frames. For WERPSLICE's tracks a segment is never longer
  than a slice, and never runs past the last slice.

Stock WERP tracks are passed straight to the stock code. In the digiemu emulator, a WERP track gave the
same audio, sample for sample, with and without the mod.

Tested in digiemu with a test loop of 16 sixteenths, each a different pitch, at 98 BPM (the loop is 120
BPM): slices 1, 8, 2 and 16 locked on four trigs, LEN 4,
GRID 64 (one slice in four quarter segments), and NOTE. Every segment played at the expected pitch, at the
expected time.

## Licence

GPL-3.0-or-later.
