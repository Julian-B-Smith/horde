/* The demo's adapter for Bulwark's nixie glass (GUI-78 A3). It is spliced after Bulwark's own renderer by
   bulwark_build.py, inside one IIFE, so KEYS, LAYOUT, LW, drawPage, LOGOS, NEON, clamp, norm, denorm, labelIndex and
   labelValue are Bulwark's own and in scope. The page logic below follows docs/glass/live.template.html (its `tick`, `onMeters`,
   `readSpectrum`, pointer and soft-key code) with host in place of the page's own state and audio.

   LIVE from host: every comp value (host.value), the meters (host.tap().meters, dB, the same block the template's
   onMeters reads), the spectrum (FFTs of tap.in and tap.out), the curve (bw_curve_gr of the demo's own bulwark wasm).
   LIVE too, Bulwark's preset system (PRESETS, inlined by bulwark_build.py from presets/bulwark-module-presets.json): the
   preset strip (arrows step, the name opens the PRESETS page), a load (internal_defaults, then each slot's bind at its
   home, then Mix 100 %, A22) as ONE undo step, the macro bars (drag, double-click for home, Alt+wheel) writing through the
   slot binds, and Alt+wheel on a row. The selected preset and the slot positions are this adapter's own state: Undo
   puts the values back, not the strip's name or the bars.
   The strip's * is set when you move a row, a macro or the wheel after a load (the template compares the whole state with
   what the load set; here the morph can hold a value other than the one written, so the adapter marks the edit instead,
   and it starts set because the rack was not loaded from a preset).
   IDLE: the four round macro knobs (a hardware control of the template's chassis; the demo has the bars).
   NOT WIRED: the template's Amount preview (not a core key) and its Mix slider (the rack's own @mix row is the demo's). */
const BW_S = 4;                 // canvas pixels per glass unit: an integer, so the box's CSS scaling stays crisp
const BW_COLS = 25;             // the spectrum's lamp columns, as the template's readSpectrum
const BW_FFT = 1024;            // tap.in / tap.out length

// The radix-2 FFT of a real block, kept allocation-free: tables and scratch are built once.
const bwWin = new Float64Array(BW_FFT), bwRe = new Float64Array(BW_FFT), bwIm = new Float64Array(BW_FFT);
const bwCos = new Float64Array(BW_FFT / 2), bwSin = new Float64Array(BW_FFT / 2), bwRev = new Uint16Array(BW_FFT);
for (let i = 0; i < BW_FFT; i++) {
  // Blackman, the window AnalyserNode applies, so the picture reads as the lab's does
  bwWin[i] = 0.42 - 0.5 * Math.cos(2 * Math.PI * i / BW_FFT) + 0.08 * Math.cos(4 * Math.PI * i / BW_FFT);
  let r = 0; for (let b = 0, n = i; b < 10; b++, n >>= 1) r = (r << 1) | (n & 1); bwRev[i] = r;
}
for (let i = 0; i < BW_FFT / 2; i++) { bwCos[i] = Math.cos(2 * Math.PI * i / BW_FFT); bwSin[i] = -Math.sin(2 * Math.PI * i / BW_FFT); }
function bwMagnitudes(x, mag) {   // mag[k] = |X[k]| / N for k < N/2, like AnalyserNode's unsmoothed spectrum
  for (let i = 0; i < BW_FFT; i++) { bwRe[bwRev[i]] = x[i] * bwWin[i]; bwIm[bwRev[i]] = 0; }
  for (let len = 2; len <= BW_FFT; len <<= 1) {
    const half = len >> 1, step = BW_FFT / len;
    for (let s = 0; s < BW_FFT; s += len) for (let j = 0; j < half; j++) {
      const a = s + j, b = a + half, c = bwCos[j * step], d = bwSin[j * step];
      const tr = bwRe[b] * c - bwIm[b] * d, ti = bwRe[b] * d + bwIm[b] * c;
      bwRe[b] = bwRe[a] - tr; bwIm[b] = bwIm[a] - ti; bwRe[a] += tr; bwIm[a] += ti;
    }
  }
  for (let k = 0; k < BW_FFT / 2; k++) mag[k] = Math.hypot(bwRe[k], bwIm[k]) / BW_FFT;
}

HORDE_SCREENS.add('Bulwark', {
  mount(el, host) {
    const canvas = document.createElement('canvas');
    canvas.width = 160 * BW_S; canvas.height = 144 * BW_S;
    canvas.style.cssText = 'display:block;width:100%;height:auto;image-rendering:pixelated;touch-action:none';
    el.append(canvas);
    const g = canvas.getContext('2d');
    const keyList = Object.keys(KEYS), state = {};
    for (const k of keyList) state[k] = KEYS[k][4];

    // bw_curve_gr: Bulwark's own core, compiled on the main thread (the template does the same for its matrix picture)
    let core = null, dead = false;
    const bytes = Uint8Array.from(atob(window.HORDE_DEMO_WASM.bulwark), c => c.charCodeAt(0));
    WebAssembly.compile(bytes)
      .then(mod => WebAssembly.instantiate(mod, { wasi_snapshot_preview1: new Proxy({}, { get: () => () => 0 }) }))
      .then(inst => { if (inst.exports._initialize) inst.exports._initialize(); core = inst.exports; })
      .catch(e => { dead = true; console.error('Bulwark curve', e); });
    const curve = (x, T, R, W, rho) => core.bw_curve_gr(x, T, R, W, rho);

    // meters: the template's M (peaks since the last frame) and D (what is drawn)
    const M = { inPeak: -120, outPeak: -120, gr: 0, boost: 0, det: -120, ptDet: -120, ptGr: 0 };
    const D = { inPeak: -120, outPeak: -120, gr: 0, boost: 0, det: -120, ptDet: -120, ptGr: 0, spec: null };
    const grWin = [];
    const magIn = new Float64Array(BW_FFT / 2), magOut = new Float64Array(BW_FFT / 2), smIn = new Float64Array(BW_FFT / 2), smOut = new Float64Array(BW_FFT / 2);
    const view = { gi: 0, pi: 0, f: 0, hits: [], presets: false };

    // ---- the preset system (template: evalBind, applySlot, loadPreset, stepPreset) ----
    let preset = PRESETS[0], slots = [0, 1, 2, 3].map(i => preset.slots[String(i + 1)]?.home ?? 0), dirty = true;
    // SPEC-MODULE-MACROS: lin lo + (hi - lo)v; log lo (hi/lo)^v; exp lo + (hi - lo)v^2; exact endpoints
    function evalBind([lo, hi, curveName], v) {
      if (v <= 0) return lo; if (v >= 1) return hi;
      if (curveName === 'log') return lo * Math.pow(hi / lo, v);
      if (curveName === 'exp') return lo + (hi - lo) * v * v;
      return lo + (hi - lo) * v;
    }
    const slotOf = i => preset.slots[String(i + 1)];
    const refused = [];
    const put = (k, v) => { if (!host.set(k, v)) refused.push(k); };   // a row the demo lacks (or a step value it cannot hold) is named, not skipped silently
    function applySlot(i) { const s = slotOf(i); if (s) for (const [k, b] of Object.entries(s.bind)) put(k, evalBind(b, slots[i])); }
    function loadPreset(p) {
      refused.length = 0;
      host.begin('Bulwark preset: ' + p.label);   // one undo step for the whole load
      try {
        preset = p;
        for (const [k, v] of Object.entries(p.internal_defaults)) put(k, v);
        slots = [0, 1, 2, 3].map(i => p.slots[String(i + 1)]?.home ?? 0);
        for (let i = 0; i < 4; i++) applySlot(i);
        put('@mix', 1);   // Mix is a preset key (A22 item 1); no factory preset sets it, so each loads at 100 %
      } finally { host.end(); }
      if (refused.length) console.warn('Bulwark preset ' + p.id + ': the demo refused ' + refused.join(', '));
      dirty = false; view.gi = 0; view.pi = 0; view.presets = false;
    }
    const stepPreset = d => loadPreset(PRESETS[(PRESETS.indexOf(preset) + d + PRESETS.length) % PRESETS.length]);
    function setSlot(j, v) { slots[j] = clamp(v, 0, 1); dirty = true; applySlot(j); }
    // the foot's macro bars drag like the rows: left and right across a 32-unit bar
    const F0 = LAYOUT.foot, MBAR_W = 32;
    function macroAt([x, y]) {
      if (y < F0.knob_legend_y - 1 || y >= F0.soft_key[0]) return -1;
      const j = Math.floor((x - F0.x0) / F0.pitch); return j >= 0 && j < 4 && slotOf(j) ? j : -1;
    }
    const slotFromX = (j, x) => (x - (F0.x0 + j * F0.pitch)) / MBAR_W;
    let lastTap = -1, lastT = 0, playing = false, lastBands = state['comp.bands'], hasSpec = false;
    const reduced = (() => { try { return matchMedia('(prefers-reduced-motion: reduce)').matches; } catch (e) { return false; } })();
    const modeOf = () => LAYOUT.modes.find(m => m.bands === String(state['comp.bands']));

    function onMeters(m) {   // template onMeters; the chain's block names its peaks in/out
      M.inPeak = Math.max(M.inPeak, m.in); M.outPeak = Math.max(M.outPeak, m.out);
      M.gr = Math.max(M.gr, m.gr); M.boost = Math.max(M.boost, m.boost);
      if (m.det > -119) { M.det = m.det; M.ptDet = m.det; M.ptGr = m.gr; } else M.det = Math.max(M.det - 0.5, -120);
    }
    function readSpectrum(tap) {   // the template's readSpectrum, over a 1024-sample tap instead of the analyser's 4096
      bwMagnitudes(tap.in, magIn); bwMagnitudes(tap.out, magOut);
      for (let k = 0; k < magIn.length; k++) { smIn[k] = 0.5 * smIn[k] + 0.5 * magIn[k]; smOut[k] = 0.5 * smOut[k] + 0.5 * magOut[k]; }  // smoothingTimeConstant 0.5
      const binHz = host.sr() / BW_FFT, prev = D.spec, out = { inp: [], out: [] };
      for (let c = 0; c < BW_COLS; c++) {
        const f0 = 30 * Math.pow(16000 / 30, (c - 0.5) / (BW_COLS - 1)), f1 = 30 * Math.pow(16000 / 30, (c + 0.5) / (BW_COLS - 1));
        let a = 0, b = 0;
        for (let k = Math.max(1, Math.floor(f0 / binHz)); k <= Math.ceil(f1 / binHz) && k < smIn.length; k++) { a = Math.max(a, smIn[k]); b = Math.max(b, smOut[k]); }
        const da = a > 1e-7 ? 20 * Math.log10(a) : -140, db = b > 1e-7 ? 20 * Math.log10(b) : -140;
        out.inp.push(Math.max(da, (prev ? prev.inp[c] : -140) - 0.5)); out.out.push(Math.max(db, (prev ? prev.out[c] : -140) - 0.5));
      }
      return out;
    }

    function press(j) {
      const n = modeOf().groups[j].pages.length;
      if (view.presets) { view.presets = false; view.gi = j; view.pi = 0; } else if (view.gi === j) view.pi = (view.pi + 1) % n; else { view.gi = j; view.pi = 0; }
    }
    const toGlass = ev => { const r = canvas.getBoundingClientRect(); return [(ev.clientX - r.left) / r.width * 160, (ev.clientY - r.top) / r.height * 144]; };
    const hitAt = ([x, y]) => view.hits.find(h => h.band && x >= h.band[0] && x <= h.band[0] + h.band[2] && y >= h.band[1] && y <= h.band[1] + h.band[3]);
    const inR = (p, [rx, ry, rw, rh]) => p[0] >= rx && p[0] <= rx + rw && p[1] >= ry && p[1] <= ry + rh;
    function setFromX(h, x) {
      const [tx, , tw] = h.track, u = (x - tx) / tw;
      dirty = true; host.set(h.key, h.cells ? labelValue(h.key, clamp(Math.floor(u * h.cells), 0, h.cells - 1)) : denorm(h.key, u));
    }
    let drag = null;
    const endDrag = () => { if (drag) { drag = null; host.end(); } };
    canvas.addEventListener('pointerdown', ev => {
      const p = toGlass(ev), H = LAYOUT.head;
      const home = !view.presets && modeOf().groups[view.gi].pages[view.pi].home;
      // the logo (title slot) and the icon take you home, from any page
      if (inR(p, H.other.icon_slot) || inR(p, H.home.icon_slot) || (home && inR(p, H.home.title_slot))) { view.gi = 0; view.pi = 0; view.presets = false; return; }
      // the preset strip: < and > step the list, the name opens (or closes) the PRESETS page
      const S = home ? H.home.preset_strip : H.other.preset_strip;
      if (inR(p, S)) { const u = p[0] - S[0]; if (u < 8) stepPreset(-1); else if (u > S[2] - 8) stepPreset(1); else view.presets = !view.presets; return; }
      const h = hitAt(p);
      if (h && h.preset !== undefined) { loadPreset(PRESETS[h.preset]); return; }
      const mj = h ? -1 : macroAt(p);
      if (mj >= 0) {
        host.begin('Bulwark macro: ' + slotOf(mj).label); drag = { macro: mj }; try { canvas.setPointerCapture(ev.pointerId); } catch (e) { /* synthetic pointer */ } setSlot(mj, slotFromX(mj, p[0])); return;
      }
      if (h) {
        host.begin('Bulwark ' + KEYS[h.key][0]); drag = h; try { canvas.setPointerCapture(ev.pointerId); } catch (e) { /* a synthetic pointer has no capture; the drag still works */ } setFromX(h, p[0]); return;
      }
      const F = LAYOUT.foot;   // a click on a soft-key box presses it
      if (p[1] >= F.soft_key[0]) { const j = Math.floor((p[0] - F.x0) / F.pitch); if (j >= 0 && j < 4) press(j); }
    });
    canvas.addEventListener('pointermove', ev => {
      if (!drag) return; const x = toGlass(ev)[0];
      if (drag.macro !== undefined) setSlot(drag.macro, slotFromX(drag.macro, x)); else if (!drag.cells) setFromX(drag, x);
    });
    canvas.addEventListener('dblclick', ev => {   // a macro bar's double-click returns it to its home
      const j = macroAt(toGlass(ev)); if (j < 0) return;
      host.begin('Bulwark macro: ' + slotOf(j).label); setSlot(j, slotOf(j).home ?? 0); host.end();
    });
    canvas.addEventListener('wheel', ev => {   // G5: a plain wheel never moves a value; Option + wheel nudges one
      if (!ev.altKey) return;
      const p = toGlass(ev), mj = macroAt(p), dir = ev.deltaY < 0 ? 1 : -1;
      if (mj >= 0) { ev.preventDefault(); host.begin('Bulwark macro: ' + slotOf(mj).label); setSlot(mj, slots[mj] + dir * 0.01); host.end(); return; }
      const h = hitAt(p); if (!h || h.preset !== undefined) return; ev.preventDefault();
      host.begin('Bulwark ' + KEYS[h.key][0]); dirty = true;
      if (h.cells) host.set(h.key, labelValue(h.key, clamp(labelIndex(h.key, state[h.key]) + dir, 0, h.cells - 1)));
      else host.set(h.key, denorm(h.key, norm(h.key, state[h.key]) + dir * 0.01));
      host.end();
    }, { passive: false });
    canvas.addEventListener('pointerup', endDrag);
    canvas.addEventListener('pointercancel', endDrag);

    return {
      frame(t) {
        if (!core) return;
        const dt = lastT ? Math.min(0.1, (t - lastT) / 1000) : 1 / 60; lastT = t;
        for (const k of keyList) { const v = host.value(k); if (v !== undefined) state[k] = v; }
        const tap = host.tap();
        playing = !!(tap && tap.on && !tap.latched && performance.now() - tap.t < 400);
        if (tap && tap.t !== lastTap) {
          lastTap = tap.t;
          if (playing && tap.meters) onMeters(tap.meters);
          if (playing && hasSpec) D.spec = readSpectrum(tap);
        }
        if (!playing) D.spec = null;
        view.f++;
        // the template's tick: bars fall at 20 dB/s, the GR tubes show the largest GR of ~100 ms
        for (const k of ['inPeak', 'outPeak']) { D[k] = Math.max(M[k], D[k] - 20 * dt); M[k] = -120; }
        D.boost = Math.max(M.boost, D.boost - 20 * dt); D.det = M.det; D.ptDet = M.ptDet; D.ptGr = M.ptGr;
        grWin.push(M.gr); if (grWin.length > 6) grWin.shift(); D.gr = Math.max(...grWin); M.gr = 0; M.boost = 0;
        if (!playing) { D.inPeak = Math.max(D.inPeak - 1, -120); D.outPeak = Math.max(D.outPeak - 1, -120); D.det = -120; D.ptDet = -120; }
        if (state['comp.bands'] !== lastBands) { lastBands = state['comp.bands']; view.gi = 0; view.pi = 0; }  // the groups follow bands (G16)
        const mode = modeOf();
        hasSpec = !view.presets && mode.groups[view.gi].pages[view.pi].pictures.some(p => p.id === 'spectrum');
        const lt = { f: view.f, gr: D.gr, lvl: Math.max(0, (D.inPeak + 40) / 40), still: reduced };
        g.setTransform(BW_S, 0, 0, BW_S, 0, 0);
        const macros = [0, 1, 2, 3].map(i => [slotOf(i)?.label ?? '', slots[i]]);
        view.hits = drawPage(g, mode, view.gi, view.pi, state, macros, D,
          { curve, curveState: state, corners: false, logo: (g2, slot, kind) => LOGOS[0].draw(g2, slot, kind, lt),
            preset: { name: preset.label, dirty },
            presetPage: view.presets ? { list: PRESETS.map(q => ({ name: q.label, bands: q.internal_defaults['comp.bands'] ?? KEYS['comp.bands'][4] })), cur: PRESETS.indexOf(preset) } : null });
      },
      destroy() { endDrag(); dead = true; },
    };
  },
});
