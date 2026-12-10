/* Scape's screen in the job demo (GUI-78): Scape's own CAD glass, drawn by Scape's own drawing code (the page's GLASS block,
   lifted by scape_build.py), against the demo's host instead of the lab server's engine. Names it uses (G, M, byAddr, values,
   lastWrite, ringT, clock, latch, frame, TAP, BANDS, paint, onMeters, dbOf, unitE, bandsOf, mulberry32, S, wireInput's parts)
   come from the lifted segments in the same IIFE. Replaces the page's init, engine, tap and chassis.

   LIVE: every value on the glass is host.value (and a drag, a dial, a foot knob writes host.set inside one host.begin/end);
   the IN/OUT meters, their peak-hold and clip latch are host.tap().meters (Scape's own scape_meter block, since the last read);
   the pictures' level, tone, brightness, octave bands, spectral decay, tail ridge and RT60-by-octave are measured from the
   tap's mono 1024-sample in/out rings, the way the page measures them from its analysers (readTap below is that port).
   The knob-drawn marks (early reflections, lines, diffusion, spin, mod) are the page's own design drawings from the values.
   NOT IN THE DEMO, drawn idle and labelled so: PING (the soft key reads PING OFF; a press says so on the command line) and
   CLEAR TAIL (no counterpart in the chain); the first-400-ms onset trace (the engine's `onset` message); the stereo pictures
   (image by octave says NO STEREO TAP: the tap is a mono mix, so width, balance, goniometer and correlation cannot be measured);
   the corner balloons and modulation phantoms (MOCK in the page itself; no corners or modulation here); sources and the
   engine start (the demo already plays Scape); keyboard mode and the chassis knobs, list and lab (the demo has its own).
   The octave bands come from a 1024-point FFT of the tap (the page uses 4096), so the two lowest octaves share their bins. */
const rand = mulberry32(SEED);            // the page's one Math.random (a ripple's birth time), seeded from the module name
const fresh = mulberry32(SEED ^ 0x9e3779b9);
const freshSeed = () => ((fresh() * 4294967296) >>> 0) || 1;   // the logos' generation seeds: the page drew these from crypto
const still = matchMedia('(prefers-reduced-motion: reduce)');
const GALLERY = [];                       // the page's logo gallery is a lab bench, not in the demo; gallery() is never called
const kbOn = () => false;                 // keyboard mode is the chassis's opt-in switch, not in the demo
const syncKnobs = () => {};               // the chassis knobs are the shell's own
const STEREO_TAP = false;                 // the demo's tap is a mono mix (fx-chain.js tapPush)
let cv = null, g = null, K = 4, host = null, engine = false, gesture = false, lastTapT = -1, synced = false;
let dprNow = 0, lastPaintT = -1e9, dirty = true;
const PAINT_MS = 28;   // the glass draws at most ~30 times a second: the tap arrives at 30 Hz, so a faster redraw shows nothing new

for (const p of M.params) { values[p.address] = p.default; }
byAddr = new Map(M.params.map(p => [p.address, p]));

// The head's logotype (ripples across the word) costs about four times the rest of the glass, and moves slowly: it is drawn
// into an offscreen canvas at LOGO_FPS and blitted every frame (the build patches head()'s logo call to this). The same
// borrow of `g` the page's own gallery() makes. Everything else on the glass is drawn every frame.
const LOGO_FPS = 12;
let logoCv = null, logoG = null, logoAt = -1e9;
function logoCached(t) {
  if (!logoCv || logoCv.width !== 32 * K) { logoCv = document.createElement('canvas'); logoCv.width = 32 * K; logoCv.height = 12 * K; logoG = logoCv.getContext('2d'); logoAt = -1e9; }
  if (clock - logoAt >= 1 / LOGO_FPS) {
    const main = g; g = logoG; g.setTransform(1, 0, 0, 1, 0, 0); g.clearRect(0, 0, logoCv.width, logoCv.height);
    g.setTransform(K, 0, 0, K, 0, 0); g.lineCap = 'round'; g.lineJoin = 'round';
    logo(logoKind, t, 3, 3); g = main; logoAt = clock;
  }
  g.setTransform(1, 0, 0, 1, 0, 0); g.drawImage(logoCv, 0, 0); g.setTransform(K, 0, 0, K, 0, 0);
}

// THE WRITER (the page's write()): clamp as the page does, then through the shell, so knobs, undo and audio follow
function write(a, v) {
  const p = byAddr.get(a); if (!p || !host) return;
  v = p.values ? Math.round(Math.min(p.values.length - 1, Math.max(0, v))) : Math.min(p.max, Math.max(p.min, v));
  if (values[a] === v) return;
  if (!gesture) { host.begin('Scape'); gesture = true; }
  values[a] = v; lastWrite = a; ringT = clock; dirty = true;
  const row = host.row(a);
  host.set(a, p.values && row && row.fx_values ? row.fx_values[v] : v);
}
function endGesture() { if (gesture) { gesture = false; host.end(); } }
// The page's actions. Only the clip latch has a counterpart (it is page state); the others say so on the command line.
const ACTS = {
  clearClipLatch() { latch = { in: false, out: false }; lastWrite = 'CLEAR CLIP'; },
  clearTail() { lastWrite = 'CLEAR TAIL: NOT IN THE DEMO'; },
  ping() { lastWrite = 'PING: NOT IN THE DEMO'; },
};

// ---- the tap (the page's readTap, ported to the host's mono rings) ----
const FN = 1024, FWIN = new Float32Array(FN), FRE = new Float64Array(FN), FIM = new Float64Array(FN);
for (let i = 0; i < FN; i++) FWIN[i] = 0.42 - 0.5 * Math.cos(2 * Math.PI * i / FN) + 0.08 * Math.cos(4 * Math.PI * i / FN);   // Blackman, as an AnalyserNode
const FSM = new Float32Array(FN / 2), FSD = new Float32Array(FN / 2);
function specDb(x, spec) {   // magnitude over N in dB, like AnalyserNode.getFloatFrequencyData; an in-place radix-2 FFT
  for (let i = 0; i < FN; i++) { FRE[i] = x[i] * FWIN[i]; FIM[i] = 0; }
  for (let i = 1, j = 0; i < FN; i++) { let bit = FN >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) { const t = FRE[i]; FRE[i] = FRE[j]; FRE[j] = t; } }
  for (let len = 2; len <= FN; len <<= 1) {
    const ang = -2 * Math.PI / len, wr = Math.cos(ang), wi = Math.sin(ang);
    for (let i = 0; i < FN; i += len) {
      let cr = 1, ci = 0;
      for (let k = 0; k < len / 2; k++) {
        const a = i + k, b = a + len / 2, tr = FRE[b] * cr - FIM[b] * ci, ti = FRE[b] * ci + FIM[b] * cr;
        FRE[b] = FRE[a] - tr; FIM[b] = FIM[a] - ti; FRE[a] += tr; FIM[a] += ti;
        const n = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = n;
      }
    }
  }
  for (let k = 0; k < FN / 2; k++) spec[k] = 20 * Math.log10(Math.hypot(FRE[k], FIM[k]) / FN + 1e-12);
}
function readTap(t) {
  const out = t.out, inn = t.in;
  let so = 0, si = 0; for (let i = 0; i < FN; i++) { so += out[i] * out[i]; si += inn[i] * inn[i]; }
  const outDb = dbOf(so / FN), inDb = dbOf(si / FN), binHz = host.sr() / FN;
  TAP.live = outDb > -90; TAP.e = unitE(outDb); TAP.d = unitE(inDb);
  specDb(out, FSM); specDb(inn, FSD);
  const b = bandsOf(FSM, binHz), pw = xs => dbOf(xs.reduce((a, x) => a + 10 ** (x / 10), 0) / xs.length);
  TAP.inBands = bandsOf(FSD, binHz);
  const hi = pw(b.slice(7)), lo = pw(b.slice(1, 4)), dHi = pw(TAP.inBands.slice(7)), dLo = pw(TAP.inBands.slice(1, 4));
  const sounding = [hi, lo, dHi, dLo].every(v => v > -150);
  if (TAP.live && TAP.d > 0.1 && TAP.e > 0.2 && sounding) TAP.tilt += (Math.max(-30, Math.min(30, (hi - lo) - (dHi - dLo))) - TAP.tilt) * 0.15; else if (!TAP.live) TAP.tilt = 0;
  const tot = b.reduce((x, q) => x + 10 ** (q / 10), 0), hiPw = b.slice(7).reduce((x, q) => x + 10 ** (q / 10), 0);
  const cen = (spec, hz) => { let a = 0, p0 = 0; for (let i = 1; i < spec.length; i++) { const p = 10 ** (spec[i] / 10); a += p * i * hz; p0 += p; } return p0 > 1e-15 ? Math.log2(a / p0) : null; };
  TAP.hist.push({ t: clock, out: outDb, inn: inDb, hi: outDb + dbOf(hiPw / (tot + 1e-20)), corr: 0, cen: TAP.live ? cen(FSM, binHz) : null, dcen: TAP.d > 0.06 ? cen(FSD, binHz) : null });
  while (TAP.hist.length && TAP.hist[0].t < clock - 10) TAP.hist.shift();
  TAP.water.push(b); if (TAP.water.length > 24) TAP.water.shift();
  for (let q = 0; q < BANDS.length; q++) TAP.bLev[q] = b[q];
  // the tail by octave and RT60 per band: the page's own measurement, unchanged (a quiet input for 120 ms, then a fit)
  TAP.bh.push({ t: clock, b }); while (TAP.bh.length && TAP.bh[0].t < clock - 8) TAP.bh.shift();
  if (TAP.d < 0.06) { if (TAP.quietT === null) TAP.quietT = clock; } else TAP.quietT = null;
  const from = TAP.quietT === null ? null : Math.max(TAP.quietT, TAP.pingT) + 0.12;
  if (from !== null && clock - from > 0.35 && ++lastFit % 2 === 0) {
    const win = TAP.bh.filter(q => q.t >= Math.max(from, clock - 0.8)), fresh = TAP.rtFrom !== from;
    for (let q = 0; q < BANDS.length; q++) {
      const top = Math.max(...win.map(e => e.b[q])), pts = win.filter(e => e.b[q] > -120 && e.b[q] > top - 45);
      if (pts.length < 8 || pts[pts.length - 1].t - pts[0].t < 0.25) continue;
      const mt = pts.reduce((a, e) => a + e.t, 0) / pts.length, md = pts.reduce((a, e) => a + e.b[q], 0) / pts.length;
      const slope = pts.reduce((a, e) => a + (e.t - mt) * (e.b[q] - md), 0) / pts.reduce((a, e) => a + (e.t - mt) ** 2, 0);
      if (!(slope < -2)) continue;
      const rt = Math.min(40, Math.max(0.05, -60 / slope));
      TAP.rt[q] = fresh || TAP.rt[q] === null ? rt : TAP.rt[q] + (rt - TAP.rt[q]) * 0.3; TAP.rtAt = clock;
    }
    if (fresh && TAP.rtAt === clock) TAP.rtFrom = from;
  }
}
let lastFit = 0;
function noFeed() { frame = null; engine = false; TAP.live = false; TAP.e = 0; TAP.d = 0; TAP.tilt = 0; }

// the shell's values onto the page's model, once a frame: a change from outside (a knob, undo, a preset) lights the page's
// "hot" marks for that key exactly as one of its own writes does
function syncValues() {
  for (const p of M.params) {
    const a = p.address; let x = host.value(a);
    if (x === undefined || x === null) continue;
    if (p.values && typeof x !== 'number') x = p.values.indexOf(String(x).toLowerCase());
    if (typeof x !== 'number' || !(x >= 0) || !isFinite(x)) continue;
    if (values[a] !== x) {
      if (synced && Math.abs(values[a] - x) > 1e-9 * ((p.max - p.min) || 1)) { lastWrite = a; ringT = clock; }
      values[a] = x; dirty = true;
    }
  }
  synced = true;
}
function sizeCanvas() {
  const d = window.devicePixelRatio || 1; if (d === dprNow && cv.width) return; dprNow = d;
  K = Math.max(1, Math.round(S * d)); cv.width = 160 * K; cv.height = 144 * K;   // the glass's whole-number scale; the box's CSS fits it, pixelated
}

HORDE_SCREENS.add('Scape', { mount(el, h) {
  host = h; cv = document.createElement('canvas'); cv.style.touchAction = 'none'; cv.setAttribute('aria-label', "Scape's glass");
  el.append(cv); g = cv.getContext('2d'); sizeCanvas(); wireInput();
  return {
    frame(t) {
      clock = t / 1000; syncValues();
      const tp = host.tap();
      if (!tp || !tp.on || !tp.meters) noFeed();
      else if (tp.t !== lastTapT) { lastTapT = tp.t; engine = true; onMeters(tp.meters); readTap(tp); }
      // a value change (the shell's or the glass's own) or a pointer on the glass paints at once; otherwise at the 30 Hz rate
      if (!dirty && t - lastPaintT < PAINT_MS) return;
      lastPaintT = t; dirty = false; sizeCanvas();
      paint(still.matches ? 0 : clock);
    },
    destroy() { endGesture(); host = null; },
  };
} });
