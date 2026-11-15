# VoltaSeq Studio 3.0

An original implementation combining Density's compact workspace hierarchy with Cutoff AudioUI's audio-control principles. The standalone reference is `index.html` in this folder. Reusable assets are `tokens.css`, `components.css` and `controls.js`; see `README.md` for integration. The VoltaSeq app uses its own integrated `../studio.css` and does not expose this gallery.

## Implementation boundary

This version builds on the original VoltaSeq at commit `fec31bf0caf9c13eb514703a4af509b00881c37b`. The original sequencer and five instrument modules are retained. No Density or Cutoff source code or packages are bundled. VoltaSeq's MIT licence is retained. Actual package adoption would require separately selecting the appropriate licences and adapting the current vanilla JavaScript application to those APIs.

References: https://www.densityui.com/docs/ and https://github.com/cutoff/audio-ui

## Foundations

- Canvas `#111315`, panels `#1A1D20`, controls `#25292D`, dividers `#343A40`.
- Primary text `#E6E9EC`, secondary text `#9CA5AD`.
- Active/play `#B7ED82`, mute/hold `#E9BB6C`, record/delete `#F17E88`.
- Track palette: lime, cyan, lavender, amber, rose, blue, mint, peach. Track colours identify musical material; they do not replace status labels.
- UI: IBM Plex Sans with system fallback. Values: IBM Plex Mono with Consolas fallback. Existing remote font loading is optional for rendering.
- Space scale: 2, 4, 6, 8, 12, 16px. Borders 1px; small controls 4px radius; no decorative panel shadows.
- Emphasis: primary, standard, selected, quiet, danger, disabled.

## Workspace

Project header → persistent transport → tracks | editor | contextual inspector → status bar. The editor receives the largest area. Inspector yields below 950px; focus mode hides it at any width. Timeline supports zoom out, fit, and zoom in. The track list retains its existing collapse control.

Compact fields are 28px, track rows 72px, toolbar 42px. Comfortable fields are 32px, track rows 84px, toolbar at least 48px. Preference persists locally. Scrolling remains available for crowded inspectors and specialised hardware editors.

## Interaction

- Note velocity and preview gain: vertical drag, Shift precision, keyboard arrows, wheel, double-click reset; min/max and current value exposed with ARIA slider semantics.
- Velocity has a numeric entry counterpart. Preview gain controls the existing Web Audio master gain; it does not change MIDI device volume.
- Each track has a note miniature, mute state and keyboard selection. Notes, playing, selection and keyboard focus remain distinct.
- Reorder tracks by dragging their grip; a line marks insertion, with automatic list scrolling near the edges. Alt + Up/Down on a grip is the keyboard equivalent. Escape cancels a drag. Reordering preserves selection and routing, is undoable, and is saved in the project order.
- Musical operations, undo/redo, project ZIP format, MIDI routing and instrument-specific editors use the original application engine.
- Demo session is opt-in using Load demo session, or `?demo=1`. Replacing tracks is undoable through the original history.

## Run and build

Serve this directory with any static HTTP server. Chrome or Edge is required for Web MIDI. `node build.mjs` validates JavaScript syntax and prepares `dist/` without dependencies.

Web MIDI access requires browser permission; SysEx still follows the original explicit instrument connection flow. Hardware sends and receives require physical-device verification. Saving/loading ZIP projects uses the original JSZip CDN dependency and therefore requires that asset to load. Audio playback requires a user gesture.
