# VoltaSeq for handhelds

A first version of VoltaSeq for 640x480 Linux handhelds with buttons (Anbernic RG35XX H on muOS,
through PortMaster). It also builds for Linux and Windows desktops for trying it out.

It is the web studio's piano roll, for MIDI tracks only: no scripts, no audio. Each track plays a
MIDI output (a USB synth plugged into the handheld, directly or through a hub) on a channel. It
opens the `.zip` projects the web app saves, and the web app opens the ones saved here.

![The piano roll](portmaster/screenshot.png)

## Buttons

| | |
|--|--|
| D-pad | move the cursor: a grid step left/right, a semitone up/down |
| Y + D-pad | a bar left/right, an octave up/down |
| A | add a note at the cursor, or delete the note under it |
| X + left/right | the note under the cursor shorter/longer (no note there: the length of new notes) |
| X + up/down | the note's velocity |
| L1 / R1 | previous / next track |
| L2 / R2 | coarser / finer grid (1/4 ... 1/32) |
| B | undo; Y + B redo |
| START | play / stop |
| SELECT | the menu: tempo, loop length, add or copy bars, MIDI clock, the track's output, channel, mute, new and deleted tracks, save, open |
| SELECT + START (1 s) | quit |

A MIDI keyboard plays the active track's output. While stopped, each key also writes a note at
the cursor and moves it on (step input).

On a desktop keyboard: arrows, Enter = A, Esc = B, 1 = X, 2 = Y, Tab = START, 3 = SELECT,
PgUp/PgDn = L1/R1, right Ctrl/Shift = L2/R2, F11 full screen.

## Projects

Projects are kept in `projects/` next to the program. To bring one from the web app, save it there
and copy the `.zip` to that folder. What is open when the program ends is kept in
`projects/.autosave.zip` (and every minute while it changes) and is back at the next start.

The web app's zips are stored without compression, which is all this version reads. A zip that was
compressed afterwards (by an archive tool) is refused with a message that says so.

Each track's output is kept by name (`handheldOutput` in `project.json`), so a synth that is
plugged in again is found again. The web app keeps its own fields and ignores this one; this
version keeps the web app's fields it does not use (scripts, instruments) and saves them back
unchanged.

## MIDI on muOS

The RG35XX H's kernel has no USB MIDI driver. The MIDI code comes from Kerf, which talks to USB
MIDI devices itself through usbfs (see `kerf/README.md`): no setup is needed, a device is found
within a second of being plugged in.

## Building

Tests and the screenshot tool need only a C++20 compiler and CMake:

```
cmake -S handheld -B build/handheld
cmake --build build/handheld
ctest --test-dir build/handheld
build/handheld/voltaseq_shots shots      # renders the screens to PNG files
```

The program itself (`voltaseq`) also needs SDL2; CMake skips it when SDL2 is not found. The
PortMaster package is built with `tools/build-release.sh` (Zig and the SDL2 headers; see the top of
the script).

## Files

| | |
|--|--|
| `src/json.*`, `src/zip.*` | JSON and stored zip, enough for the project format |
| `src/project.*` | the web app's project (`project.json`, version 2), read and written |
| `src/sequencer.*` | the notes as timed MIDI: loop, note ends, retriggers, MIDI clock |
| `src/player.*` | the sequencer on a clock thread, sending to a `MidiSink` |
| `src/studio*` | the screen and its buttons (no SDL: testable, and drawn by `voltaseq_shots`) |
| `src/main.cpp` | the SDL program: window, pads, MIDI, autosave |
| `kerf/` | copied unchanged from Kerf: drawing, input, MIDI in and out |
| `portmaster/`, `tools/` | the PortMaster package |
