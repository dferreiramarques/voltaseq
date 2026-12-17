// VoltaSeq · Compose panel: Schillinger procedures that write notes into a track.
// Needs compose/schillinger.js (window.Schillinger) and the sequencer (window.seq).
(function () {
  'use strict';
  const S = window.Schillinger;
  const NOTE_NAMES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];
  const nn = n => NOTE_NAMES[((n % 12) + 12) % 12] + (Math.floor(n / 12) - 1);
  const BAR = 4;

  // Settings shared by every mode, kept per session
  const st = {
    mode: 'rhythm', root: 0, scale: 'major', octave: 4, grid: 0.25,
    a: 4, b: 3, c: 0, rotate: 0, expand: 1, fill: true,
    rhythmOut: 'drums', noteA: 36, noteB: 42, noteR: 37, noteMono: 60,
    forms: 'O R I RI', k: 1, melRhythm: 'theme', rotateRhythm: true, extend: true,
    cycle: '-C5', start: 5, count: 4, size: 3, chordLen: 'bars2', bass: true,
    newTrack: false,
  };
  try { Object.assign(st, JSON.parse(localStorage.getItem('voltaseq-compose') || '{}')); } catch (e) {}
  const save = () => { try { localStorage.setItem('voltaseq-compose', JSON.stringify(st)); } catch (e) {} };

  const MODES = { rhythm: 'Rhythm', melody: 'Develop theme', harmony: 'Harmony' };
  const FORM_SEQ = { 'O R I RI': ['original', 'retrograde', 'inversion', 'retroInversion'], 'O I': ['original', 'inversion'],
    'O R': ['original', 'retrograde'], 'O RI': ['original', 'retroInversion'], 'O I R RI': ['original', 'inversion', 'retrograde', 'retroInversion'] };
  const ROMAN = ['I', 'II', 'III', 'IV', 'V', 'VI', 'VII'];

  // ── panel markup ──────────────────────────────────────────────────────
  const css = document.createElement('style');
  css.textContent = `
    #composeBtn[aria-pressed="true"] { background: var(--on); color: #fff; }
    .cp-body { flex: 1; overflow-y: auto; padding: var(--space-3) var(--space-4); display: flex; flex-direction: column; gap: var(--space-2); }
    .cp-sec { font: 600 var(--text-label)/1 var(--font-ui); color: var(--text-secondary); text-transform: uppercase; letter-spacing: .06em; margin-top: var(--space-3); }
    .cp-body .sc-param input[type=number] { width: 100%; }
    .cp-body .sc-param select, .cp-body .sc-param input[type=number] { grid-column: 2 / 4; }
    .cp-body .sc-param.with-out select, .cp-body .sc-param.with-out input[type=number] { grid-column: 2 / 3; }
    .cp-check { display: flex; align-items: center; gap: var(--space-3); font-size: var(--text-label); color: var(--text-secondary); min-height: var(--control-h-lg); cursor: pointer; }
    .cp-preview { font: 400 var(--text-label)/1.5 var(--font-mono); color: var(--text-primary); background: var(--bg-main); border: 1px solid var(--border); border-radius: 4px; padding: var(--space-3); white-space: pre-wrap; word-break: break-word; margin-top: var(--space-3); }
    .cp-steps { display: flex; gap: 2px; flex-wrap: wrap; margin-top: 4px; }
    .cp-steps i { width: 8px; height: 14px; background: var(--border); border-radius: 1px; }
    .cp-steps i.on { background: var(--on); }
  `;
  document.head.appendChild(css);

  const panel = document.createElement('aside');
  panel.className = 'script-panel'; panel.id = 'composePanel'; panel.hidden = true;
  panel.setAttribute('aria-label', 'Compose');
  panel.innerHTML = `
    <div class="sc-head">
      <span class="sc-title">Compose</span>
      <select id="cpMode" title="What to write">${Object.entries(MODES).map(([k, v]) => `<option value="${k}">${v}</option>`).join('')}</select>
      <button class="sc-close" id="cpClose" title="Close" aria-label="Close compose panel"><svg class="g chev" viewBox="0 0 10 10" aria-hidden="true"><path d="M2.5 2.5l5 5M7.5 2.5l-5 5"/></svg></button>
    </div>
    <div class="cp-body" id="cpBody"></div>
    <div class="sc-msg" id="cpMsg" role="status" aria-live="polite"></div>
    <div class="sc-foot">
      <label class="cp-check" style="margin-right:auto"><input type="checkbox" id="cpNew"> New track</label>
      <button id="cpApply" title="Write the result into the track (Ctrl+Z undoes it)">Apply</button>
    </div>`;
  document.querySelector('.edit-body').appendChild(panel);

  const btn = document.createElement('button');
  btn.id = 'composeBtn'; btn.textContent = 'Compose'; btn.setAttribute('aria-pressed', 'false');
  btn.setAttribute('aria-controls', 'composePanel');
  btn.title = 'Compose with Schillinger procedures: interference rhythms, theme development, harmonic cycles';
  const scriptBtn = document.getElementById('scriptBtn');
  scriptBtn.parentNode.insertBefore(btn, scriptBtn);

  const $ = id => document.getElementById(id);
  const body = $('cpBody');

  // ── controls ──────────────────────────────────────────────────────────
  function row(label, html, out) {
    return `<div class="sc-param${out ? ' with-out' : ''}"><label>${label}</label>${html}${out ? `<output data-out="${out}"></output>` : ''}</div>`;
  }
  const num = (key, min, max, step = 1) => `<input type="number" data-k="${key}" min="${min}" max="${max}" step="${step}" value="${st[key]}">`;
  const sel = (key, opts) => `<select data-k="${key}">${opts.map(([v, l]) => `<option value="${v}"${String(st[key]) === String(v) ? ' selected' : ''}>${l}</option>`).join('')}</select>`;
  const chk = (key, label) => `<label class="cp-check"><input type="checkbox" data-k="${key}"${st[key] ? ' checked' : ''}> ${label}</label>`;
  const noteSel = key => num(key, 0, 127);

  const KEY_ROWS = () =>
    row('Key', sel('root', NOTE_NAMES.map((n, i) => [i, n]))) +
    row('Scale', sel('scale', Object.keys(S.SCALES).map(s => [s, s]))) ;
  const GRID_ROW = () => row('Unit', sel('grid', [[0.25, '1/16'], [0.5, '1/8'], [1, '1/4'], [1 / 3, '1/8 triplet']]));
  const GEN_ROWS = (third) =>
    row('Generator a', num('a', 1, 32)) + row('Generator b', num('b', 1, 32)) + (third ? row('Generator c', num('c', 0, 32), 'cOff') : '');

  function render() {
    $('cpMode').value = st.mode;
    $('cpNew').checked = !!st.newTrack;
    let h = '';
    if (st.mode === 'rhythm') {
      h += GEN_ROWS(true) + GRID_ROW();
      h += `<div class="cp-sec">Transform</div>` + row('Rotate', num('rotate', -32, 32)) + row('Expand ×', num('expand', 1, 8));
      h += `<div class="cp-sec">Output</div>` + row('Write', sel('rhythmOut', [['drums', 'Drum layers (a, b, resultant)'], ['mono', 'Resultant on one note']]));
      h += st.rhythmOut === 'drums'
        ? row('a note', noteSel('noteA'), 'noteA') + row('b note', noteSel('noteB'), 'noteB') + row('Result note', noteSel('noteR'), 'noteR')
        : row('Note', noteSel('noteMono'), 'noteMono');
      h += chk('fill', 'Repeat to fill the loop');
    } else if (st.mode === 'melody') {
      h += `<div class="sc-msg" style="padding:0">The theme is this track's notes (or the selection).</div>`;
      h += KEY_ROWS() + GRID_ROW();
      h += `<div class="cp-sec">Development</div>`;
      h += row('Forms', sel('forms', Object.keys(FORM_SEQ).map(k => [k, k])));
      h += row('Intervals ×', sel('k', [[0.5, '½'], [1, '1'], [1.5, '1½'], [2, '2'], [3, '3']]));
      h += row('Rhythm', sel('melRhythm', [['theme', "Theme's own"], ['resultant', 'Resultant a÷b']]));
      if (st.melRhythm === 'resultant') h += GEN_ROWS(false);
      h += chk('rotateRhythm', 'Rotate the rhythm in each section');
      h += chk('extend', 'Lengthen the loop to fit');
    } else {
      h += KEY_ROWS() + row('Octave', num('octave', 1, 7));
      h += `<div class="cp-sec">Cycle</div>`;
      h += row('Cycle', sel('cycle', [['C3', 'C3 · up a third'], ['C5', 'C5 · up a fifth'], ['C7', 'C7 · up a seventh'], ['-C3', '−C3 · down a third'], ['-C5', '−C5 · down a fifth'], ['-C7', '−C7 · down a seventh']]));
      h += row('Start on', sel('start', ROMAN.map((r, i) => [i, r])));
      h += row('Chords', num('count', 1, 16)) + row('Size', sel('size', [[3, 'Triads'], [4, 'Sevenths']]));
      h += row('Lengths', sel('chordLen', [['bars1', '1 bar each'], ['bars2', '2 bars each'], ['beats2', '2 beats each'], ['resultant', 'Resultant a÷b (beats)']]));
      if (st.chordLen === 'resultant') h += GEN_ROWS(false);
      h += chk('bass', 'Add the root an octave below');
      h += chk('extend', 'Lengthen the loop to fit');
    }
    h += `<div class="cp-preview" id="cpPreview"></div>`;
    body.innerHTML = h;
    body.querySelectorAll('[data-k]').forEach(inp => {
      const k = inp.dataset.k;
      const set = () => {
        const v = inp.type === 'checkbox' ? inp.checked : (inp.type === 'number' || ['root', 'grid', 'k', 'start', 'size'].includes(k)) ? parseFloat(inp.value) : inp.value;
        if (inp.type === 'number' && !Number.isFinite(v)) return;
        st[k] = v; save();
        if (['rhythmOut', 'melRhythm', 'chordLen'].includes(k)) render(); else preview();
      };
      inp.addEventListener(inp.tagName === 'SELECT' || inp.type === 'checkbox' ? 'change' : 'input', set);
    });
    preview();
  }

  // ── computing notes ───────────────────────────────────────────────────
  const loopBeats = () => seq.loopBeats();
  const rootNote = () => 12 * (st.octave + 1) + st.root;
  function rhythmDurs() {
    const gens = [st.a, st.b, st.c].filter(g => g > 0);
    let d = S.resultant(...gens);
    if (st.rotate) d = S.rotate(d, st.rotate);
    if (st.expand > 1) d = S.expand(d, st.expand);
    return d;
  }
  // Notes as { note, velocity, startBeat, durBeats }; meta for the preview text
  function compute() {
    const trk = seq.active, vel = trk ? trk.velocity : 100, L = loopBeats();
    if (st.mode === 'rhythm') {
      const gens = [st.a, st.b, st.c].filter(g => g > 0);
      if (gens.length < 2) return { error: 'Use at least two generators.' };
      const ex = st.expand > 1 ? st.expand : 1, period = S.lcm(...gens) * ex, g = st.grid;
      const layers = [];
      const r = rhythmDurs();
      if (st.rhythmOut === 'drums') {
        layers.push({ durs: S.rotate(S.layer(st.a * ex, period), 0), note: st.noteA, vel: Math.min(127, vel + 10) });
        layers.push({ durs: S.layer(st.b * ex, period), note: st.noteB, vel: Math.round(vel * 0.75) });
        if (st.c > 0) layers.push({ durs: S.layer(st.c * ex, period), note: st.noteR, vel: Math.round(vel * 0.6) });
        layers.push({ durs: r, note: st.noteR, vel });
      } else layers.push({ durs: r, note: st.noteMono, vel });
      const notes = [];
      const end = st.fill ? L : period * g;
      for (const ly of layers) {
        let t = 0, i = 0;
        while (t < end - 1e-9 && i < 4096) { const d = ly.durs[i % ly.durs.length] * g; notes.push({ note: ly.note, velocity: ly.vel, startBeat: t, durBeats: Math.min(g, d) }); t += d; i++; }
      }
      const name = 'r(' + gens.join('÷') + ')';
      return { notes, beats: end, text: `${name} = ${S.resultant(...gens).join(' ')}\nperiod ${S.lcm(...gens)} units${ex > 1 ? ' × ' + ex : ''} = ${+(period * g).toFixed(3)} beats`, steps: S.toSteps(r) };
    }
    if (st.mode === 'melody') {
      if (!trk) return { error: 'No track.' };
      const src = seq.selected.size ? [...seq.selected] : trk.notes;
      if (src.length < 2) return { error: 'Draw or record a theme of 2 or more notes on this track first.' };
      const phrase = S.analyze(src.map(n => ({ note: n.note, start: n.startBeat, dur: n.durBeats, vel: n.velocity })), { grid: st.grid, root: st.root, scale: st.scale });
      const theme = { steps: phrase.steps, durs: phrase.durs };
      const dev = S.develop(theme, { forms: FORM_SEQ[st.forms], expand: st.k, rhythm: st.melRhythm === 'resultant' ? [st.a, st.b] : null, rotateRhythm: st.rotateRhythm });
      const notes = dev.events.map((e, i) => ({ note: S.toMidi(e.step, st.scale, phrase.rootNote), velocity: phrase.vel[i % phrase.vel.length] || vel, startBeat: e.start * st.grid, durBeats: e.dur * st.grid }));
      const lines = dev.sections.map(s => `${s.name.padEnd(15)} ${s.events.map(e => nn(S.toMidi(e.step, st.scale, phrase.rootNote))).join(' ')}`);
      return { notes, beats: dev.length * st.grid, text: `theme steps ${theme.steps.join(' ')} · rhythm ${theme.durs.join(' ')}\n` + lines.join('\n') };
    }
    // harmony
    const roots = S.cycle(st.start, st.cycle, st.count);
    let lens;
    if (st.chordLen === 'resultant') lens = S.resultant(st.a, st.b);
    else lens = [st.chordLen === 'bars1' ? BAR : st.chordLen === 'bars2' ? BAR * 2 : 2];
    const notes = []; let t = 0;
    roots.forEach((r, i) => {
      const d = lens[i % lens.length];
      for (const step of S.chord(r, st.size)) notes.push({ note: S.toMidi(step, st.scale, rootNote()), velocity: vel, startBeat: t, durBeats: d });
      if (st.bass) notes.push({ note: S.toMidi(r, st.scale, rootNote() - 12), velocity: vel, startBeat: t, durBeats: d });
      t += d;
    });
    const names = roots.map(r => S.chordName(r, st.scale) + (st.size === 4 ? '7' : ''));
    return { notes, beats: t, text: `${st.cycle} from ${ROMAN[st.start]}: ${names.join(' → ')}\n${roots.map((r, i) => names[i] + ' ' + lens[i % lens.length] + 'b').join(' · ')}` };
  }

  function preview() {
    body.querySelectorAll('output[data-out]').forEach(o => {
      const k = o.dataset.out; o.textContent = k === 'cOff' ? (st.c ? '' : 'off') : nn(st[k]);
    });
    const res = compute(), pv = $('cpPreview'), trk = seq.active;
    const canWrite = trk && seq.scriptCanApply(trk);
    $('cpApply').disabled = !!res.error || (!canWrite && !st.newTrack);
    if (res.error) { pv.textContent = res.error; return; }
    pv.textContent = res.text + `\n${res.notes.length} notes · ${+res.beats.toFixed(2)} beats (${+(res.beats / BAR).toFixed(2)} bars)`;
    if (res.steps) { const s = document.createElement('div'); s.className = 'cp-steps'; s.innerHTML = res.steps.slice(0, 96).map(x => `<i class="${x ? 'on' : ''}"></i>`).join(''); pv.appendChild(s); }
    msg(!canWrite && !st.newTrack ? 'This instrument writes its own notes. Tick New track to write into a MIDI track.' : '');
  }
  function msg(t, err) { const m = $('cpMsg'); m.textContent = t || ''; m.classList.toggle('err', !!err); }

  async function apply() {
    const res = compute(); if (res.error) { msg(res.error, true); return; }
    if (st.newTrack) await seq.addTrack('midi');
    else seq.pushUndo();
    const trk = seq.active; if (!trk) return;
    const needBars = Math.ceil(res.beats / BAR - 1e-9);
    if ((st.mode !== 'rhythm' && st.extend) && needBars > seq.loopBars) seq.setLoopBars(Math.min(64, needBars));
    const L = seq.loopBeats();
    const fromSel = st.mode === 'melody' && seq.selected.size && !st.newTrack;
    const keep = fromSel ? trk.notes.filter(n => !seq.selected.has(n)) : [];
    const written = res.notes.filter(n => n.startBeat < L - 1e-9).map(n => ({
      _id: seq.newNoteId(), note: Math.max(0, Math.min(127, Math.round(n.note))), velocity: Math.max(1, Math.min(127, Math.round(n.velocity))),
      startBeat: Math.round(n.startBeat * 1e6) / 1e6, durBeats: Math.max(1 / 64, Math.min(n.durBeats, L - n.startBeat)) }));
    trk.notes = keep.concat(written);
    seq.selected.clear();
    seq.renderRoll(); seq.renderTracks(); seq.updateStatus();
    const lost = res.notes.length - written.length;
    msg(`Wrote ${written.length} notes${lost ? ` · ${lost} past the loop end were left out` : ''}. Ctrl+Z undoes it.`);
  }

  // ── open / close ──────────────────────────────────────────────────────
  let open = false;
  function setOpen(v) {
    open = v; panel.hidden = !v; btn.setAttribute('aria-pressed', v);
    if (v && seq.scriptOpen) seq.setScriptOpen(false);
    try { localStorage.setItem('voltaseq-compose-open', v ? '1' : '0'); } catch (e) {}
    if (v) render();
  }
  btn.onclick = () => setOpen(!open);
  scriptBtn.addEventListener('click', () => { if (seq.scriptOpen && open) setOpen(false); });
  $('cpClose').onclick = () => { setOpen(false); btn.focus(); };
  $('cpMode').onchange = e => { st.mode = e.target.value; save(); render(); };
  $('cpNew').onchange = e => { st.newTrack = e.target.checked; save(); preview(); };
  $('cpApply').onclick = apply;
  // keep the preview in step with the track and the selection
  const refresh = () => { if (open) preview(); };
  for (const m of ['selectTrack', 'renderRoll']) {
    const orig = seq[m].bind(seq);
    seq[m] = function (...args) { const r = orig(...args); refresh(); return r; };
  }
  try { if (localStorage.getItem('voltaseq-compose-open') === '1' && !seq.scriptOpen) setOpen(true); } catch (e) {}
})();
