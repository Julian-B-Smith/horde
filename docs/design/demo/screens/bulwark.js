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
   ALSO LIVE (A23): the four round macro knobs (drag up or down, double-click for home, arrow keys), bound to the same slot
   binds as the bars; a fixed row under them with MIX (the rack's own @mix row, so there is one Mix, 0..100 %) and AMOUNT
   (the template's preview, modes A threshold push / B gain-change scale). Input and Output are glass rows (io.inGain,
   io.outGain). Amount is not a core key: like the template's `effective`, the adapter holds the BASE of each threshold and
   ratio and writes the pushed value through host.set; the glass rows show the base, the curve the pushed value. An
   external change to those keys (Undo, a preset load) retires the Amount, leaving the values as they are. */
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
    // ---- Amount preview (template: effective, resendAmount). base[k] = what the user set, while an Amount is held ----
    const amt = { mode: 'A', A: 0, B: 1 }, base = {};
    const BANDS = ['lo', 'mid', 'hi'];
    const THR_KEYS = new Set(['comp.thr', ...BANDS.flatMap(b => ['comp.mb.' + b + '.dnThr', 'comp.mb.' + b + '.upThr'])]);
    const RATIO_KEYS = new Set(['comp.ratio', ...BANDS.flatMap(b => ['comp.mb.' + b + '.dnRatio', 'comp.mb.' + b + '.upRatio'])]);
    const AFFECT = [...THR_KEYS, ...RATIO_KEYS, 'comp.mb.upCap'].filter(k => k in KEYS);
    const amtActive = () => amt.mode === 'A' ? amt.A !== 0 : amt.B !== 1;
    function effective(k, v) {
      if (amt.mode === 'A' && amt.A !== 0 && THR_KEYS.has(k)) return clamp(v - amt.A, KEYS[k][2], KEYS[k][3]);
      if (amt.mode === 'B' && amt.B !== 1) {
        if (RATIO_KEYS.has(k)) return clamp(1 / (1 - amt.B * (1 - 1 / v)), KEYS[k][2], KEYS[k][3]);
        if (k === 'comp.mb.upCap') return v * amt.B;
      }
      return v;
    }
    let lastWrite = 0;   // performance.now() of the adapter's last write: the host's value follows a write by a tick or two
    const cur = k => (amtActive() && k in base) ? base[k] : state[k];   // what the user set (the glass rows show this)
    function wr(k, v) {   // every adapter write goes through here so an active Amount stays on top of the base
      lastWrite = performance.now();
      if (amtActive() && AFFECT.includes(k)) { base[k] = v; return host.set(k, effective(k, v)); }
      return host.set(k, v);
    }
    function resendAmount() {   // call inside a begin/end; snapshot the bases when an Amount first takes hold, restore them when it goes
      lastWrite = performance.now();
      if (amtActive()) { for (const k of AFFECT) { if (!(k in base)) base[k] = state[k]; host.set(k, effective(k, base[k])); } }
      else { for (const k of AFFECT) if (k in base) host.set(k, base[k]); for (const k in base) delete base[k]; }
    }
    function retireAmount() { amt.A = 0; amt.B = 1; for (const k in base) delete base[k]; }
    const put = (k, v) => { if (!wr(k, v)) refused.push(k); };   // a row the demo lacks (or a step value it cannot hold) is named, not skipped silently
    function applySlot(i) { const s = slotOf(i); if (s) for (const [k, b] of Object.entries(s.bind)) put(k, evalBind(b, slots[i])); }
    function loadPreset(p) {
      refused.length = 0;
      host.begin('Bulwark preset: ' + p.label);   // one undo step for the whole load
      try {
        amt.A = 0; amt.B = 1; resendAmount();   // a load starts from the preset's values, not a pushed copy of the last one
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
      dirty = true; wr(h.key, h.cells ? labelValue(h.key, clamp(Math.floor(u * h.cells), 0, h.cells - 1)) : denorm(h.key, u));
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
      if (h.cells) wr(h.key, labelValue(h.key, clamp(labelIndex(h.key, cur(h.key)) + dir, 0, h.cells - 1)));
      else wr(h.key, denorm(h.key, norm(h.key, cur(h.key)) + dir * 0.01));
      host.end();
    }, { passive: false });
    canvas.addEventListener('pointerup', endDrag);
    canvas.addEventListener('pointercancel', endDrag);

    // ---- the chassis under the glass: four macro knobs, then MIX and AMOUNT (template: knobs, fixedSlider) ----
    const bar = document.createElement('div');
    bar.style.cssText = 'max-width:960px;margin:6px auto 0;padding:8px 10px;border:2px solid var(--ink);border-radius:6px;background:#2a211b;color:#efe3d4;font:12px/1.3 system-ui,sans-serif;box-sizing:border-box';
    el.append(bar);
    const knobs = [];
    const krow = document.createElement('div'); krow.style.cssText = 'display:flex;justify-content:space-around;gap:8px'; bar.append(krow);
    for (let j = 0; j < 4; j++) {
      const col = document.createElement('div'); col.style.cssText = 'text-align:center;min-width:72px';
      const k = document.createElement('canvas'); k.width = 128; k.height = 128; k.tabIndex = 0; k.setAttribute('role', 'slider');
      k.style.cssText = 'width:64px;height:64px;touch-action:none;cursor:ns-resize;image-rendering:auto;border:0';
      const num = document.createElement('div'); col.append(k, num); krow.append(col);
      let y0 = 0, v0 = 0, on = false;
      k.addEventListener('pointerdown', ev => {
        if (!slotOf(j)) return; on = true; y0 = ev.clientY; v0 = slots[j]; host.begin('Bulwark macro: ' + slotOf(j).label);
        try { k.setPointerCapture(ev.pointerId); } catch (e) { /* synthetic pointer */ }
      });
      k.addEventListener('pointermove', ev => { if (on) setSlot(j, v0 + (y0 - ev.clientY) / 180); });
      const up = () => { if (on) { on = false; host.end(); } };
      k.addEventListener('pointerup', up); k.addEventListener('pointercancel', up);
      k.addEventListener('dblclick', () => { if (!slotOf(j)) return; host.begin('Bulwark macro: ' + slotOf(j).label); setSlot(j, slotOf(j).home ?? 0); host.end(); });
      k.addEventListener('keydown', ev => {
        const d = { ArrowUp: 0.01, ArrowRight: 0.01, ArrowDown: -0.01, ArrowLeft: -0.01 }[ev.key]; if (!d || !slotOf(j)) return;
        ev.preventDefault(); host.begin('Bulwark macro: ' + slotOf(j).label); setSlot(j, slots[j] + d); host.end();
      });
      knobs.push({ k, num, shown: '' });
    }
    function drawKnobs() {   // only when a value or a label changed
      knobs.forEach((o, j) => {
        const label = slotOf(j)?.label ?? '', v = slots[j], sig = label + '|' + v; if (sig === o.shown) return; o.shown = sig;
        const c = o.k.getContext('2d'), a0 = Math.PI * 0.75, a1 = a0 + v * Math.PI * 1.5;
        c.clearRect(0, 0, 128, 128); c.lineWidth = 10; c.lineCap = 'round';
        c.strokeStyle = '#3b3029'; c.beginPath(); c.arc(64, 64, 50, a0, a0 + Math.PI * 1.5); c.stroke();
        c.strokeStyle = '#ff8a2e'; c.beginPath(); c.arc(64, 64, 50, a0, a1); c.stroke();
        c.fillStyle = '#1b1511'; c.beginPath(); c.arc(64, 64, 34, 0, 7); c.fill();
        c.strokeStyle = '#efe3d4'; c.lineWidth = 6; c.beginPath(); c.moveTo(64 + Math.cos(a1) * 14, 64 + Math.sin(a1) * 14); c.lineTo(64 + Math.cos(a1) * 30, 64 + Math.sin(a1) * 30); c.stroke();
        o.k.setAttribute('aria-label', label); o.k.setAttribute('aria-valuenow', Math.round(v * 100));
        o.num.textContent = label ? label + ' ' + Math.round(v * 100) + '%' : '';
      });
    }
    const fixed = document.createElement('div'); fixed.style.cssText = 'display:flex;flex-wrap:wrap;gap:6px 16px;margin-top:8px;align-items:center'; bar.append(fixed);
    const sliders = {};
    function fixedSlider(id, label, min, max, step, get, put, fmt, home, undoLabel) {
      const d = document.createElement('div'); d.style.cssText = 'flex:1 1 220px;display:flex;gap:8px;align-items:center';
      const l = document.createElement('label'), i = document.createElement('i'), r = document.createElement('input');
      r.type = 'range'; r.min = min; r.max = max; r.step = step; r.style.cssText = 'flex:1;min-width:80px;accent-color:#ff8a2e'; r.id = 'bw-fx-' + id; l.htmlFor = r.id;
      l.style.cssText = 'min-width:120px'; i.style.cssText = 'font-style:normal;color:#e8b04a'; l.append(label + ' ', i); d.append(l, r); fixed.append(d);
      let held = false;
      const show = () => { if (!held) r.value = get(); i.textContent = fmt(+r.value); };
      r.addEventListener('pointerdown', () => { held = true; host.begin(undoLabel); });
      const release = () => { if (held) { held = false; host.end(); } };
      r.addEventListener('pointerup', release); r.addEventListener('pointercancel', release);
      r.addEventListener('input', () => { if (held) put(+r.value); else { host.begin(undoLabel); put(+r.value); host.end(); } i.textContent = fmt(+r.value); });   // keyboard: one step per press
      r.addEventListener('dblclick', () => { host.begin(undoLabel); put(home()); host.end(); held = false; r.value = home(); show(); });
      sliders[id] = { r, l, show, set: (a, b, c) => { r.min = a; r.max = b; r.step = c; } };
    }
    // MIX is the rack's own @mix row (0..1): there is one Mix, not two
    fixedSlider('mix', 'MIX', 0, 100, 1, () => Math.round((host.value('@mix') ?? 1) * 100), v => { dirty = true; lastWrite = performance.now(); host.set('@mix', v / 100); }, v => v + ' %', () => 100, 'Bulwark Mix');
    const dbf = v => (v > 0 ? '+' : v < 0 ? '−' : '') + Math.abs(v).toFixed(1) + ' dB';
    fixedSlider('amt', 'AMOUNT', -12, 24, 0.5, () => amt.mode === 'A' ? amt.A : Math.round(amt.B * 100),
      v => { if (amt.mode === 'A') amt.A = v; else amt.B = v / 100; resendAmount(); },
      v => amt.mode === 'A' ? (v > 0 ? 'push ' : v < 0 ? 'back ' : '') + dbf(v) : v + ' %', () => amt.mode === 'A' ? 0 : 100, 'Bulwark Amount');
    const modes = document.createElement('div'); modes.style.cssText = 'display:flex;gap:6px;flex:1 1 100%'; fixed.append(modes);
    const modeBtns = ['A', 'B'].map(m => {
      const b = document.createElement('button'); b.type = 'button'; b.textContent = m === 'A' ? 'A · Threshold push' : 'B · Gain-change scale';
      b.style.cssText = 'font:inherit;padding:2px 8px;border:1px solid #6b5a4a;border-radius:4px;background:#1b1511;color:#efe3d4;cursor:pointer';
      b.addEventListener('click', () => {
        host.begin('Bulwark Amount mode'); amt.mode = m; resendAmount(); host.end();
        sliders.amt.r.value = m === 'A' ? amt.A : Math.round(amt.B * 100);
      });
      modes.append(b); return b;
    });
    const amtNote = document.createElement('span'); amtNote.style.cssText = 'flex:1 1 100%;color:#b9a994'; fixed.append(amtNote);
    const AMT_NOTE = {
      A: 'Amount A: every threshold (single band, and each band\'s down and up threshold) moves down by Amount; the multiband floor stays put. The curve shows the pushed threshold.',
      B: 'Amount B: 100 % is the preset, 0 % no gain change (ratios scaled toward 1:1, the upward cap too). Makeup is not scaled. Exact above the knee.',
    };
    function syncFixed() {
      const a = sliders.amt, m = amt.mode;
      if (+a.r.max !== (m === 'A' ? 24 : 100)) { if (m === 'A') a.set(-12, 24, 0.5); else a.set(0, 100, 1); a.r.value = m === 'A' ? amt.A : Math.round(amt.B * 100); }
      modeBtns.forEach((b, i) => { const on = ['A', 'B'][i] === m; b.setAttribute('aria-pressed', String(on)); b.style.background = on ? '#ff8a2e' : '#1b1511'; b.style.color = on ? '#1b1511' : '#efe3d4'; });
      amtNote.textContent = AMT_NOTE[m]; sliders.mix.show(); a.show();
    }
    syncFixed();

    return {
      frame(t) {
        if (!core) return;
        const dt = lastT ? Math.min(0.1, (t - lastT) / 1000) : 1 / 60; lastT = t;
        for (const k of keyList) { const v = host.value(k); if (v !== undefined) state[k] = v; }
        if (amtActive() && performance.now() - lastWrite > 400 &&
            AFFECT.some(k => k in base && Math.abs(state[k] - effective(k, base[k])) > 1e-3 + 1e-3 * Math.abs(state[k]))) retireAmount();  // Undo / a load moved them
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
        const shown = amtActive() ? { ...state, ...base } : state;   // rows show what the user set; the curve the pushed value
        view.hits = drawPage(g, mode, view.gi, view.pi, shown, macros, D,
          { curve, curveState: state, corners: false, logo: (g2, slot, kind) => LOGOS[0].draw(g2, slot, kind, lt),
            preset: { name: preset.label, dirty },
            presetPage: view.presets ? { list: PRESETS.map(q => ({ name: q.label, bands: q.internal_defaults['comp.bands'] ?? KEYS['comp.bands'][4] })), cur: PRESETS.indexOf(preset) } : null });
        drawKnobs(); syncFixed();
      },
      destroy() { endDrag(); dead = true; },
    };
  },
});
