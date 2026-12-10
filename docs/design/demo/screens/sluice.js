/* screens/sluice.js: the job demo's adapter for Sluice's own screen (GUI-78 A3). Not a bundle by itself:
   sluice_build.py wraps it with the glass page (GLASS_HTML, Sluice's plugin window) in one IIFE as screens/Sluice.js.

   WHAT THE SCREEN IS. Sluice's plugin window is a page ("the glass", a 160x144 GBC screen) that asks its host for
   everything through global functions: slGet (the frame state, polled every animation frame), slSet / slGesture (host
   parameters), slCommand (library and rack commands, JSON in and out). In the plugin C++ answers them. Here the page runs
   unchanged in a same-origin srcdoc iframe and THIS FILE answers them, from what the demo really has:
     the preset        host.value('@preset'), the index into HORDE_SLUICE_PRESETS (Sluice's lab presets, as shipped)
     the Dry/Wet knob  host.value('@dryWet'), with the same law demo-host.js sluicePatch() hears it by (Sluice D-178)
     on / off          host.on()
     the live feed     host.tap(): the output (and input) the module's own worklet produced
   The demo's shell carries only those three rows (+ the preset's own patch), so every other control on the glass shows
   the preset as authored and REFUSES an edit, visibly (the page's status line and the strip under it). Nothing is
   pretended: a refused edit never reaches the engine and the page's held value falls back to the frame's.

   WHAT IT IS NOT. No Sluice code is re-implemented: the glass is Sluice's, the engine is Sluice's lab engine. This file
   only builds the frame JSON (shape: sluice_clap.cpp guiStateJson) and the library view (library_session.h view()). */
const NAME = 'Sluice';
const REFUSAL = 'the demo carries only Sluice’s preset, Dry/Wet and On';   // the page upper-cases / rewrites it itself
const clamp01 = x => x < 0 ? 0 : x > 1 ? 1 : x;
const PRESETS = () => window.HORDE_SLUICE_PRESETS || [];

// host param ids (glass_facade.js FXID, sluice_clap.cpp kPanelIds): the frame lists these, in this order
const ID = { preset: 1, dryWet: 2, width: 3, time: 4, tune: 5, sync: 6, input: 8, output: 9, macro0: 11, x: 19, y: 20, mixOverride: 21, dotted: 23, triplet: 24 };
const PARAM_NAMES = [[ID.preset, 'Preset'], [ID.x, 'X'], [ID.y, 'Y'], [ID.dryWet, 'Dry/Wet'], [ID.width, 'Width'], [ID.time, 'Time'], [ID.tune, 'Tune'],
  [ID.mixOverride, 'Mix override'], [ID.sync, 'Sync'], [ID.dotted, 'Dotted'], [ID.triplet, 'Triplet'],
  ...[0, 1, 2, 3, 4, 5, 6, 7].map(i => [ID.macro0 + i, 'Macro ' + (i + 1)]), [ID.input, 'Input'], [ID.output, 'Output']];

// Sluice D-178 (fz.h fzMixCurve): a fixed knob at g, over a sound's home h in the knob's own domain; the ends stay pinned and the
// centre is the home. The same law demo-host.js sluicePatch() sends the engine, so the frame's "heard" is what plays.
const mixCurve = (g, h) => { const u = Math.min(g, 1 - g); return clamp01(g + (h - 0.5) * (3 * u - 4 * u * u * u)); };

// a preset's patch as the plugin's patchToJson writes it: module ids are the reader's positional ones (m1.., p1..)
function patchOf(i) {
  const p = JSON.parse(JSON.stringify((PRESETS()[i] || { patch: { chain: [] } }).patch));
  (p.chain || []).forEach((m, k) => { if (!m.id) m.id = 'm' + (k + 1); });
  (p.post || []).forEach((m, k) => { if (!m.id) m.id = 'p' + (k + 1); });
  return p;
}

// ---- the live feed (glass: THE LIVE FEED, vizTap): the module's own output, from host.tap() ----
// The page reads a ring of 22.05 kHz picture frames and a scope window. A tap is 1024 frames about 30 times a second, so the
// feed has a gap of ~12 ms between reads: it is the real output, not a continuous recording (the plugin's tap is continuous).
// What the demo does not have: the engine's envelope follower and gate traces (tap.meters is null for Sluice): sent empty.
const PIC_SR = 22050, PIC_N = Math.round(3.4 * PIC_SR), SCOPE_N = 4096;
function b64f32(a) { const u = new Uint8Array(a.buffer, a.byteOffset, a.byteLength); let s = ''; for (let i = 0; i < u.length; i += 8192) s += String.fromCharCode.apply(null, u.subarray(i, i + 8192)); return btoa(s); }

function mount(el, host) {
  const frame = document.createElement('iframe');
  frame.title = 'Sluice screen'; frame.setAttribute('scrolling', 'no');
  frame.style.cssText = 'display:block;width:100%;border:0;aspect-ratio:160/144;background:#000';
  const note = document.createElement('span'); note.className = 'hd-hint';
  const NOTE = 'Sluice’s own screen. Live here: the preset, Dry/Wet, on/off. Scope: live spectrum. Everything else shows the preset as authored; edits are refused. Offline renders (impulse response, VIZ) need the plugin.';
  note.textContent = NOTE;
  el.append(frame, note);

  const row = k => host.row(k);
  const presetIndex = () => { const v = host.value('@preset'); const n = PRESETS().length; return Math.max(0, Math.min(n - 1, Math.round(+v || 0))); };
  const dryWetRow = row('@dryWet');
  const dryWet = () => clamp01(+host.value('@dryWet'));
  let refusedAt = 0, scheme = '', vizMode = '';
  // the picture ring and the scope window, filled from each new tap while the page is subscribed
  const ring = new Float32Array(PIC_N); let ringCount = 0, subbed = false, lastTap = 0, lastOut = null;
  function takeTap() {
    const tp = host.tap(); if (!tp || tp.t === lastTap) return; lastTap = tp.t; lastOut = tp.out;
    const step = host.sr() / PIC_SR, n = Math.floor(tp.out.length / step);
    for (let j = 0; j < n; j++) {   // a box average over the source frames each picture frame covers
      const a = Math.floor(j * step), b = Math.max(a + 1, Math.floor((j + 1) * step)); let acc = 0;
      for (let k = a; k < b; k++) acc += tp.out[k];
      ring[ringCount++ % PIC_N] = acc / (b - a);
    }
  }
  const scopeWindow = () => { const w = new Float32Array(SCOPE_N), o = lastOut; if (o) w.set(o.subarray(Math.max(0, o.length - SCOPE_N)), SCOPE_N - Math.min(o.length, SCOPE_N)); return w; };
  function vizTap(q) {
    const ready = !!host.tap();
    if (typeof q.sub === 'boolean') { subbed = q.sub; if (subbed) { lastTap = 0; takeTap(); } return { ok: true, ready, gen: 1, count: ringCount, mcount: 0 }; }
    if (!ready) return { ok: true, ready: false, gen: 1 };
    if (q.scope) { const w = b64f32(scopeWindow()); return { ok: true, rate: host.sr(), l: w, r: w }; }
    const since = q.gen === 1 ? Math.max(+q.since || 0, ringCount - PIC_N) : ringCount, n = ringCount - since, fr = new Float32Array(n);
    for (let k = 0; k < n; k++) fr[k] = ring[(since + k) % PIC_N];
    const b = b64f32(fr);
    return { ok: true, ready: true, gen: 1, rate: PIC_SR, count: ringCount, from: since, lost: q.gen === 1 ? Math.max(0, ringCount - PIC_N - (+q.since || 0)) : 0, l: b, r: b,
      mcount: 0, env: b64f32(new Float32Array(0)), gate: b64f32(new Float32Array(0)) };
  }
  const refuse = what => {
    refusedAt = performance.now(); note.textContent = (what ? what + ': ' : '') + 'not available in the demo, which carries only Sluice’s preset, Dry/Wet and On.';
    return { ok: false, error: REFUSAL };
  };

  // ---- the frame (slGet): rebuilt only when what it is made of changes ----
  let frameKey = '', frameText = '', wpRev = 0, lastPreset = -1;
  const entryOf = (i, cur) => { const p = PRESETS()[i];
    return { id: i + 1, name: p.name, factory: true, copy: false, tags: (p.tags || []).slice(), sig: '', open: i === cur, openPreset: 1,
      pad: [0, 0, 0, 0], drafts: [false, false, false, false], draftFrom: [null, null, null, null],
      snaps: [{ id: 1, name: p.name, user: false, editable: false }], presets: [{ id: 1, name: 'as shipped', editable: false }] }; };
  function viewJson() {
    const cur = presetIndex(), patch = patchOf(cur), n = PRESETS().length, ents = [];
    for (let i = 0; i < n; i++) ents.push(entryOf(i, cur));
    const homes = [patch.mix === undefined ? 1 : patch.mix, 1, 1, 0], hp = [homes[0], 0.5, 0.5, 0.5];
    const tags = [...new Set(PRESETS().flatMap(p => p.tags || []))].sort();
    return { ok: true, current: cur + 1, pending: false, pendingSounds: 0, askName: null, askCopyOf: PRESETS()[cur].name, askNumbered: PRESETS()[cur].name + ' 1', hasDrafts: false,
      askRestructured: null, defaultSnapName: null, locks: null, canRevert: [false, false, false, false], entries: ents, tags,
      cornerHomes: [homes, null, null, null], cornerHomePos: [hp, null, null, null], cornerFilters: [null, null, null, null],
      cornerSounds: [patch, null, null, null], tailLive: false, padReady: false, types: [], exclude: 0, four: 1, maxLoop: 6, diceLfo: true, diceEnv: false,
      r: 0.5, preset: cur, applies: 0, rev: cur + 1 };
  }
  function frameJson() {
    const cur = presetIndex(), g = dryWet(), key = cur + '|' + g + '|' + scheme + '|' + vizMode;
    if (key === frameKey) return frameText;
    frameKey = key;
    if (cur !== lastPreset) { lastPreset = cur; wpRev++; }
    const patch = patchOf(cur), mOwn = typeof patch.mix === 'number' ? patch.mix : 1, macros = patch.macros || [];
    const val = { [ID.preset]: cur, [ID.x]: 0, [ID.y]: 0, [ID.dryWet]: g, [ID.width]: 0.5, [ID.time]: 0.5, [ID.tune]: 0.5, [ID.mixOverride]: 0,
      [ID.sync]: 0, [ID.dotted]: 0, [ID.triplet]: 0, [ID.input]: 0.5, [ID.output]: 0.5 };
    for (let i = 0; i < 8; i++) val[ID.macro0 + i] = i < macros.length ? clamp01(+macros[i].value || 0) : 0;
    const text = id => id === ID.dryWet ? Math.round(mixCurve(g, mOwn) * 100) + '%' : id === ID.preset ? PRESETS()[cur].name : String(Math.round(val[id] * 100) / 100);
    const homes = [mOwn, 1, 1, 0];
    const curve = (i) => { const out = []; for (let k = 0; k <= 50; k++) out.push(i === 0 ? mixCurve(k / 50, mOwn) : k / 50); return out; };
    const gate = patch.gate;
    const f = { presets: PRESETS().map(p => p.name), p: PARAM_NAMES.map(([id, nm]) => [id, val[id], text(id), nm]),
      rev: cur + 1, histRev: 0, histXY: false, wpRev, tailLive: false, sel: 0, corners: false, homes,
      homePos: [mOwn, 0.5, 0.5, 0.5], curves: [curve(0), curve(1), curve(2), curve(3)], heard: [mixCurve(g, mOwn), 1, 1, 0],
      filters: Object.assign({ inLo: 20, inHi: 20000, wetLo: 20, wetHi: 20000 }, patch.filters || {}), sr: host.sr(), os: 1, modFade: false, duckRoute: 0,
      scheme, tempo: 120, vizMode, wrapper: 'clap', duckActs: false, osSetting: 1, macros: macros.map(m => m.label || ''),
      tail: !gate ? 'inf' : gate.release >= 20000 ? '20' : gate.release === 4000 ? '4' : 'custom' };
    return (frameText = JSON.stringify(f));
  }

  // ---- the seam the page calls ----
  const seam = {
    slGet: () => frameJson(),
    slSet(id, v) {
      if (id === ID.dryWet && dryWetRow) { host.set('@dryWet', dryWetRow.lo + clamp01(+v) * (dryWetRow.hi - dryWetRow.lo)); return null; }
      if (id === ID.preset) { host.set('@preset', Math.max(0, Math.min(PRESETS().length - 1, Math.round(+v)))); return null; }
      const nm = (PARAM_NAMES.find(q => q[0] === id) || [0, 'This control'])[1];
      refuse(nm); return null;
    },
    // one drag = one undo step in the shell (host.begin / end), for the one parameter that is the demo's own
    slGesture(id, begin) { if (id === ID.dryWet) { if (begin) host.begin('Sluice Dry/Wet'); else host.end(); } return null; },
    slPreview() { refuse('The pad'); return null; },
    slReleaseFocus() { return null; },
    slOpenFile() { setTimeout(() => { const w = frame.contentWindow; if (w && w.slFileOpened) w.slFileOpened('', 'the demo has no files', ''); }, 0); return null; },
    slSaveFile() { setTimeout(() => { const w = frame.contentWindow; if (w && w.slFileSaved) w.slFileSaved(false, 'the demo has no files'); }, 0); return null; },
    slCommand(js) {
      let q; try { q = JSON.parse(js); } catch (e) { return JSON.stringify({ ok: false, error: 'not JSON' }); }
      const reply = r => JSON.stringify(r);
      switch (q.op) {
        case 'view': return reply({ ok: true, busy: false, view: viewJson() });
        case 'working': frameJson(); return reply({ ok: true, wp: patchOf(presetIndex()), wpRev });
        case 'history': return reply({ ok: true, rows: [], rowsAll: [], size: 0, cap: { nodes: 200 } });
        case 'mark': case 'restore': case 'undo': case 'redo': case 'setHistXY': return reply({ ok: true });
        case 'setScheme': scheme = String(q.scheme || ''); return reply({ ok: true });
        case 'setViz': vizMode = String(q.mode || ''); return reply({ ok: true });
        case 'vizTap': return reply(vizTap(q));
        // the plugin renders these on its own render thread; the demo has none. Quiet, since the page asks by itself
        case 'vizRender': case 'vizPoll': return reply({ ok: false, error: 'the demo has no render thread' });
        case 'loadPreset': {
          const i = (+q.entry || 1) - 1;
          if (!(i >= 0 && i < PRESETS().length)) return reply({ ok: false, error: 'no such sound' });
          host.begin('Sluice preset'); host.set('@preset', i); host.end();
          return reply({ ok: true, status: 'loaded ' + PRESETS()[i].name, view: viewJson() });
        }
        default: return reply(Object.assign(refuse(q.op), { view: viewJson() }));
      }
    },
  };
  frame.__sluiceSeam = seam;
  frame.srcdoc = GLASS_HTML;

  return {
    frame(t) {
      // the strip's refusal line goes back to the standing one after a few seconds
      if (refusedAt && t - refusedAt > 6000) { refusedAt = 0; note.textContent = NOTE; }
      frame.style.opacity = host.on() ? '1' : '0.45';
      if (subbed) takeTap();
    },
    destroy() { frame.srcdoc = ''; frame.__sluiceSeam = null; },
  };
}
HORDE_SCREENS.add(NAME, { mount });
