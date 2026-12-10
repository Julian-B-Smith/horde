/* The demo's adapter for Bulwark's nixie glass (GUI-78 A3). It is spliced after Bulwark's own renderer by
   bulwark_build.py, inside one IIFE, so KEYS, LAYOUT, LW, drawPage, LOGOS, NEON, clamp, norm, denorm, labelIndex and
   labelValue are Bulwark's own and in scope. The page logic below follows docs/glass/live.template.html (its `tick`, `onMeters`,
   `readSpectrum`, pointer and soft-key code) with host in place of the page's own state and audio.

   LIVE from host: every comp value (host.value), the meters (host.tap().meters, dB, the same block the template's
   onMeters reads), the spectrum (FFTs of tap.in and tap.out), the curve (bw_curve_gr of the demo's own bulwark wasm).
   IDLE: the four macro knobs and the preset strip. They are Bulwark's preset system, which the demo does not carry, so
   the macros draw with no label at 0 and no strip is drawn (the template draws these from a loaded preset).
   NOT WIRED: macro bars, the preset strip and PRESETS page, Alt+wheel nudging. */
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
    const grWin = [], idleMacros = [['', 0], ['', 0], ['', 0], ['', 0]];
    const magIn = new Float64Array(BW_FFT / 2), magOut = new Float64Array(BW_FFT / 2), smIn = new Float64Array(BW_FFT / 2), smOut = new Float64Array(BW_FFT / 2);
    const view = { gi: 0, pi: 0, f: 0, hits: [] };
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
      if (view.gi === j) view.pi = (view.pi + 1) % n; else { view.gi = j; view.pi = 0; }
    }
    const toGlass = ev => { const r = canvas.getBoundingClientRect(); return [(ev.clientX - r.left) / r.width * 160, (ev.clientY - r.top) / r.height * 144]; };
    const hitAt = ([x, y]) => view.hits.find(h => h.band && x >= h.band[0] && x <= h.band[0] + h.band[2] && y >= h.band[1] && y <= h.band[1] + h.band[3]);
    const inR = (p, [rx, ry, rw, rh]) => p[0] >= rx && p[0] <= rx + rw && p[1] >= ry && p[1] <= ry + rh;
    function setFromX(h, x) {
      const [tx, , tw] = h.track, u = (x - tx) / tw;
      host.set(h.key, h.cells ? labelValue(h.key, clamp(Math.floor(u * h.cells), 0, h.cells - 1)) : denorm(h.key, u));
    }
    let drag = null;
    const endDrag = () => { if (drag) { drag = null; host.end(); } };
    canvas.addEventListener('pointerdown', ev => {
      const p = toGlass(ev), H = LAYOUT.head;
      const home = modeOf().groups[view.gi].pages[view.pi].home;
      // the logo (title slot) and the icon take you home, from any page
      if (inR(p, H.other.icon_slot) || inR(p, H.home.icon_slot) || (home && inR(p, H.home.title_slot))) { view.gi = 0; view.pi = 0; return; }
      const h = hitAt(p);
      if (h) {
        host.begin('Bulwark ' + KEYS[h.key][0]); drag = h; try { canvas.setPointerCapture(ev.pointerId); } catch (e) { /* a synthetic pointer has no capture; the drag still works */ } setFromX(h, p[0]); return;
      }
      const F = LAYOUT.foot;   // a click on a soft-key box presses it
      if (p[1] >= F.soft_key[0]) { const j = Math.floor((p[0] - F.x0) / F.pitch); if (j >= 0 && j < 4) press(j); }
    });
    canvas.addEventListener('pointermove', ev => { if (drag && !drag.cells) setFromX(drag, toGlass(ev)[0]); });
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
        hasSpec = mode.groups[view.gi].pages[view.pi].pictures.some(p => p.id === 'spectrum');
        const lt = { f: view.f, gr: D.gr, lvl: Math.max(0, (D.inPeak + 40) / 40), still: reduced };
        g.setTransform(BW_S, 0, 0, BW_S, 0, 0);
        view.hits = drawPage(g, mode, view.gi, view.pi, state, idleMacros, D,
          { curve, curveState: state, corners: false, logo: (g2, slot, kind) => LOGOS[0].draw(g2, slot, kind, lt) });
      },
      destroy() { endDrag(); dead = true; },
    };
  },
});
