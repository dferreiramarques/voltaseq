# Copied from Kerf

These files come from the Kerf repository (`handheld/src` and `core/src`), commit `ab7143a`, and
are kept **unchanged**, so that a fix in one project can be copied to the other as a whole file:

| File | What it does |
|--|--|
| `canvas.*`, `png_writer.*`, `utf8.h`, `path_util.h` | The 640x480 software drawing surface, its 8x8 font, PNG screenshots |
| `input.*` | The logical buttons (`Btn`), `Pad` and `PadTracker` (edges, auto-repeat) |
| `sdl_input.*` | SDL events (keyboard, game controllers, raw joysticks) to `PadTracker` |
| `midi.h` | `MidiMessage`, `MidiParser`, `MidiInbox` |
| `midi_io.*`, `usb_midi.h`, `usb_midi_io.h`, `usb_os.h`, `usb_sysfs.h` | MIDI in and out: raw MIDI nodes, and USB MIDI devices without a kernel driver (muOS) through usbfs |

Two files are **not** Kerf's: `app.h` and `config.h` stand in for Kerf's own, which `sdl_input.h`
includes; they hold only the types it uses (`InputDebug`, `Config`'s pad settings).

Kerf's tests of the USB MIDI code are in `../tests/kerf/`, also unchanged.
