# Volta UI — reusable design system

A standalone, dependency-free kit for dense professional interfaces. Copy this directory into another web project. It does not depend on VoltaSeq, React, MIDI, Web Audio, external fonts or a build tool.

## Files

- `tokens.css`: colours, type, spacing, density and shape variables.
- `components.css`: scoped buttons, fields, focus states and rotary visuals; imports tokens automatically.
- `controls.js`: accessible rotary control with pointer, keyboard, wheel and reset interactions.
- `index.html`: interactive reference gallery. Open directly in a browser or serve this folder.
- `DESIGN-SYSTEM.md`: design rationale and VoltaSeq integration notes.
- `LICENSE`: MIT licence for this original implementation.

## Use in another app

```html
<link rel="stylesheet" href="design-system/components.css">
<section class="volta-ui">
  <button class="primary">Play</button>
  <div id="gain"></div>
</section>
<script src="design-system/controls.js"></script>
<script>
  const control = VoltaUI.createRotary(document.getElementById('gain'), {
    label: 'Gain', min: 0, max: 100, value: 35, defaultValue: 35,
    step: 1, format: value => value + '%',
    onChange: value => console.log('Connect this value to your app:', value)
  });
  // control.setValue(50);                // update silently from app state
  // control.setValue(50, {emit: true});  // also call onChange
  // control.getValue();
  // control.destroy();                  // remove listeners and element
</script>
```

Wrap components in `.volta-ui`. Colours are CSS custom properties; override them in your app stylesheet after the kit. For example `.my-app { --accent: #7dc9dd; --accent-dark: #203b43; }`. Set `data-density="comfortable"` on a wrapper for taller controls.

The rotary emits parameter values only. Your application owns units, persistence, audio mappings, undo history and MIDI sends. Use `step` to choose numeric precision and `format` for human-readable units; add a numeric input alongside the knob when direct entry matters.

The VoltaSeq app keeps its own integrated styles. This folder is repository documentation and reusable source; `build.mjs` validates it but does not copy it to the deployed app.

## Provenance

Original implementation inspired by [Density](https://www.densityui.com/) and [Cutoff AudioUI](https://github.com/cutoff/audio-ui). Their packages and source are not bundled. This kit's MIT licence does not apply to either upstream product.
