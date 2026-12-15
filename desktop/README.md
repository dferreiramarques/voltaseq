# VoltaSeq for Windows

The web studio as a Windows program that works without internet: every instrument, Web MIDI and
SysEx, scripts, projects. It is the same `voltaseq.html`, in an Electron window, with its fonts
and JSZip included instead of loaded from Google Fonts and cdnjs.

## Differences from the browser

- **MIDI and SysEx are allowed** without asking.
- **One copy at a time.** On Windows a MIDI port can be open in only one program, so close the
  studio in the browser (and other MIDI programs using the same synth) before opening this one.
- **Saving asks where**, starting in `Documents\VoltaSeq`. TD-3 backups, written on every live
  write, go straight to `Documents\VoltaSeq\Backups` without asking. **File › Show Saved Files**
  opens that folder.
- **File › New Session** and **File › Open Demo**; **View** has zoom and full screen (F11).
- Settings, the theme and sound libraries are kept in the app's own storage
  (`%APPDATA%\VoltaSeq`), separate from the browser's.

## Building

Needs Node.js 20 or later.

```
cd desktop
npm install
npm start          # run it
npm run dist       # release/VoltaSeq-Setup-<version>.exe and release/VoltaSeq-<version>-portable.exe
```

`npm start` and `npm run dist` first run `prepare-web.mjs`, which copies the studio from the
repository root into `web/` and replaces its internet links with the local copies. The web files
themselves are not changed. The script stops if a link it expects has changed or if anything is
still loaded from the internet.

The icon is drawn in `build/icon.svg` (the VoltaSeq mark, as in the web favicon). After changing
it, run `npm run icon` to regenerate `build/icon.png` and `build/icon.ico` (16 to 256 px).

The executables are not code-signed, so Windows SmartScreen warns the first time they run
(More info › Run anyway).

## Third-party

Electron (MIT), JSZip 3.10.1 (MIT or GPLv3) and the IBM Plex Sans, IBM Plex Mono, Inter, JetBrains
Mono and VT323 fonts (SIL Open Font License 1.1, through Fontsource). Their licenses are copied to
`web/vendor/licenses/` in the app.
