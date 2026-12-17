/*
 * wavetable_lab_alias_check.mjs — the wavetable lab's read goes silent above c, as WT-4 and the C++ member do.
 * WIRED: ./verify fast (beside wavetable_lab_check).
 *
 * WHY THIS EXISTS (B752; the anti-aliasing probe of 2026-12-16, the human's "yes, try the anti-aliasing proof"). WT-4: a level
 * serving read rates up to r has H·r ≤ c, c = min(20 kHz, 0.45·f_int); above c no level (not even H = 1) fits, so the member is
 * silent, and in the upper third of H = 1's range WT-5 fades it toward that silence (horde-wavetable core/api/pitch_member.h,
 * choose(): "H = 1's darker neighbour is silence"). The lab's levelFor (docs/wavetable/lab/wavetable-lab.html, the read the
 * job demo cuts at build) started its search at H = 1 and never went silent, so any read rate at or over sr/2 aliased: sync ×16,
 * the warp's slope (up to 1.9) or syncHz up to 12 kHz reach it at ordinary notes (C7 × 16 = 33.5 kHz). B752 fixed the lab; this
 * pins the fix where the lab cannot drift back unseen.
 *
 * IT SLICES, IT DOES NOT REIMPLEMENT: the worklet's own source (WORKLET_SRC, as the page builds it) and the worker's, cut by the
 * same anchors wavetable_lab_check.mjs uses, run with a stand-in AudioWorkletProcessor. The C++ rule it compares against is
 * restated here from pitch_member.h/.cpp (a7a826e), on purpose: the check must not take its expectation from the code under test.
 *
 * WHAT IS ASSERTED — red on any of:
 *   A. WT-4 ON EVERY READ RATE. Both spacings (ρ = 2, 2^½) at c of 44.1, 48 and 96 kHz, a 1-cent log grid from 0.5 Hz to 4·sr
 *      plus every level top c/H at ±1, ±4 and ±64 ulps: every level the read gives a nonzero weight satisfies H·rr ≤ c (within
 *      1e-12 relative: the lab tests H ≤ c/rr, which can differ from H·rr ≤ c by an ulp; the margin to Nyquist is 10/9). The
 *      level is identified by the read's own offset (mi[k] − G against the layout), not by the display fields mi[k+8..9].
 *   B. SILENCE ABOVE c, READ: on the real worker-built Linear set (factory Hard sync), rdF at 64 phases, 4- and 6-point reads,
 *      returns exactly 0 at every sampled rate over c.
 *   C. NO STEP AT c (the WT-5 crossfade, not a hard cut): H = 1's effective weight equals the C++'s 1 − ½(1 − cos πx) over
 *      (c/H₁, c] within 1e-12 (x: the rate's place in the upper third of H = 1's range, in log rate, clamped), and the weight
 *      just under c (c·(1 − 1e-6)) differs from the weight just over it by under 1e-9.
 *   D. PROCESS() GOES SILENT: the real worklet plays a held note on osc 1 alone (osc 2 off, filter off) for 100 blocks; after
 *      block 40 (the parameter smoothing has settled) every output sample is exactly 0 for C7 at sync ×16 and for syncHz 12 kHz
 *      with the warp at full slope (1.9), at 44.1 and 48 kHz; and C7 at sync ×16 at 2x oversampling too (OS 2), since
 *      levelFor's c comes from the base rate and the oversampled read must not escape it.
 * CONTROLS (must read as stated, or red):
 *   E. BELOW c NOTHING CHANGED: the pre-B752 levelFor (the plant text below) and the lab's agree bit for bit (mi[k..k+9] and the
 *      read scale) at every grid rate where the old one chose a level above H = 1, or H = 1 below its upper third, i.e. every
 *      rr ≤ c·H₁^(−1/3); the fake set (no frames) and the real Linear set at three frame positions both. At least 10,000 rates.
 *   F. THE READ PLAYS BELOW c: rdF is not all zero at sampled rates under that bound, and process() plays C4 at sync ×16
 *      (4.2 kHz, under c) with peak > 1e-3.
 * MUST-FAIL PLANTS (anchored substitution into scratch copies; each must turn its own assertion red):
 *   1. the pre-B752 levelFor (kk from 0, H = 1 always admitted, no fade): A, B and D must fail.
 *   2. a hard cut: silence above c but H = 1 never fades (the click at the boundary): C must fail.
 *   A plant anchor that does not occur exactly once throws (a plant that matched nothing would measure the unplanted code).
 *
 * NOT SEEN HERE (stated): the FM-aware estimate of rr (escape 7 of the probe: it underestimates for osc 2 and Self, and square
 * and S&H jumps), PM itself, sync's restart steps, interpolation images, and aliasing inside a 128-sample block whose rate the
 * level choice did not see. This pins WT-4's choice and the read's silence, not the output spectrum.
 *
 * Usage: node tools/labharness/wavetable_lab_alias_check.mjs [lab.html]   (exit 1 on any error)
 */
import './sandbox_guard.mjs';   // FIRST import: lab code runs under the permission model (B446 W3c)
import { readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { dirname, join } from 'node:path';

const root = join(dirname(fileURLToPath(import.meta.url)), '../..');
const file = process.argv[2] || join(root, 'docs/wavetable/lab/wavetable-lab.html');

/* the same slicing as wavetable_lab_check.mjs (each anchor exactly once) */
function span(html, a, b) {
  for (const s of [a, b]) {
    const n = html.split(s).length - 1;
    if (n !== 1) throw new Error(`slice anchor found ${n}x (need exactly 1): ${JSON.stringify(s.slice(0, 60))}`);
  }
  const i = html.indexOf(a), j = html.indexOf(b);
  if (j <= i) throw new Error(`slice anchors out of order: ${JSON.stringify(a.slice(0, 40))}`);
  return html.slice(i, j);
}
const PAGE_BANNER = '/* =====================================================================================================\n   Page: recipes';
function load(html) {
  const lib = span(html, 'function wtlib(){', PAGE_BANNER);
  const page = span(html, 'const $ = id => document.getElementById(id);', '/* ---------------- the patch:');
  return new Function('"use strict";\n' + lib + '\n' + page + '\nreturn { L, buildGen, WORKER_SRC, WORKLET_SRC, SLOT_NAMES, GLOB_NAMES, NPS, NR, NFP };')();
}
function plant(src, anchor, repl) {
  const n = src.split(anchor).length - 1;
  if (n !== 1) throw new Error(`plant anchor found ${n}x (need exactly 1): ${JSON.stringify(anchor.slice(0, 60))}`);
  return src.replace(anchor, repl);
}

/* The lab's worklet at sample rate sr, its class instantiated, and (once per lab text) the worker's Linear set for Hard sync. */
function worklet(M, sr) {
  let Cls = null;
  class AWP { constructor() { this.port = { postMessage() {}, onmessage: null }; } }
  const env = new Function('AudioWorkletProcessor', 'registerProcessor', 'sampleRate', 'currentTime', M.WORKLET_SRC + '\nreturn { rd4, rd6, L };')(AWP, (n, c) => { Cls = c; }, sr, 0);
  return { env, wk: new Cls({}) };
}
function linearSet(M) {
  const sent = [], none = () => 0;
  const W = new Function('postMessage', 'setInterval', 'setTimeout', 'performance', 'onmessage',
    M.WORKER_SRC + '\nreturn { msg: m => onmessage({ data: m }), build };')(() => {}, none, none, { now: none });
  W.msg({ type: 'port', port: { postMessage: m => sent.push(m), onmessage: null } });
  const t = M.buildGen({ v: 1, kind: 'gen', gen: 'factory/sync', genV: 1, set: {}, seed: 0, name: 'sync' });
  W.msg({ type: 'table', id: 'sync', re: t.re.slice(), im: t.im.slice() });
  W.msg({ type: 'params', ids: ['sync', 'sync', 'sync', 'sync'], w: [0.25, 0.25, 0.25, 0.25], law: 0, frame: 0, slmode: 0, spacing: 0 }); W.build();
  const m = sent.find(x => x.type === 'set');
  if (!m || !m.q) throw new Error('the worker published no Linear set');
  return m;
}

const RATES = [44100, 48000, 96000];
const cOf = sr => Math.min(20000, 0.45 * sr);
function grid(sr, c, H) {
  const g = [];
  for (let rr = 0.5; rr < 4 * sr; rr *= Math.pow(2, 1 / 1200)) g.push(rr);
  const ulp = x => { const b = new Float64Array([x]), u = new BigInt64Array(b.buffer); u[0] += 1n; return b[0] - x; };
  for (const h of H) { const top = c / h; for (const d of [1, 4, 64]) g.push(top - d * ulp(top), top + d * ulp(top)); g.push(top); }
  return g;
}
/* the levels the read weighs, by the read's own offsets: [[H, weight], ...] (weights nonzero only) */
function weighed(lay, mi, G) {
  const kk = lay.off.indexOf(mi[0] - G), kb = lay.off.indexOf(mi[3] - G);
  if (kk < 0 || kb < 0) throw new Error(`levelFor wrote an offset that is no level's (${mi[0]}, ${mi[3]})`);
  const out = [], s = mi[27], mix = mi[6];
  if ((1 - mix) * s !== 0) out.push([lay.H[kk], (1 - mix) * s]);
  if (mix * s !== 0) out.push([lay.H[kb], mix * s]);
  return out;
}
/* The C++'s weight on H = 1 (pitch_member.h choose(); ranges pitch_member.cpp prepare()), restated: k = 0 serves rates up to c,
   its range's bottom is c/H₁, the upper third starts a third of the way down in log rate, wBright = 1 − ½(1 − cos πx). */
function cppW1(rr, c, H1) {
  if (rr > c) return 0;
  const lnTop = Math.log(c), lnLo = lnTop - (lnTop - Math.log(c / H1)) / 3;
  let x = (Math.log(rr) - lnLo) / (lnTop - lnLo); x = x < 0 ? 0 : x > 1 ? 1 : x;
  return 1 - 0.5 * (1 - Math.cos(Math.PI * x));
}

/* One run of every assertion on one lab text. `old` is the pre-B752 lab's worklet for the bit-identity control (E). */
function run(html, old) {
  const M = load(html), r = { A: 0, Aj: 0, Aworst: 0, B: 0, Bj: 0, C: 0, Cj: 0, Cjump: 0, D: [], E: 0, Ej: 0, Eout: 0, F: 0, Fj: 0, Fproc: [] };
  const { env, wk } = worklet(M, 48000), G = env.L.G, mi = new Float64Array(30), mo = new Float64Array(30);
  const O = old ? worklet(old, 48000).wk : null;
  const lset = linearSet(M);
  wk.pend[0] = null; wk.onSet(0, lset); const real = wk.pend[0];
  let realOld = null; if (O) { O.pend[0] = null; O.onSet(0, linearSet(old)); realOld = O.pend[0]; }
  for (const sp of [0, 1]) for (const sr of RATES) {
    const c = cOf(sr), lay = env.L.makeLayout(sp), H = lay.H, fake = { lay, nF: 64 }, bound = c * Math.pow(H[1], -1 / 3);
    for (const rr of grid(sr, c, H)) {
      wk.levelFor(fake, rr, c, 0, mi, 0, 27);
      const w = weighed(lay, mi, G);
      r.Aj++; for (const [h] of w) { const over = h * rr / c - 1; if (over > 1e-12) { r.A++; r.Aworst = Math.max(r.Aworst, h * rr / (sr / 2)); } }
      // C: H = 1's effective weight against the C++'s, over (c/H₁, ∞)
      if (rr > c / H[1]) { r.Cj++; const w1 = w.filter(([h]) => h === 1).reduce((a, [, x]) => a + x, 0); if (Math.abs(w1 - cppW1(rr, c, H[1])) > 1e-12) r.C++; }
      // E: bit for bit against the old levelFor wherever the old chose H > 1, or H = 1 below its upper third
      if (O && rr <= bound) {
        O.levelFor(fake, rr, c, 0, mo, 0, 27); r.Ej++;
        for (const j of [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 27]) if (!Object.is(mi[j], mo[j])) { r.E++; break; }
      }
    }
    const wUnder = cppProbe(wk, fake, c * (1 - 1e-6), c, mi, lay, G), wOver = cppProbe(wk, fake, c * (1 + 1e-6), c, mi, lay, G);
    r.Cjump = Math.max(r.Cjump, Math.abs(wUnder - wOver));
    // B and F on the real Linear set (ρ = 2 only: the worker built it at spacing 0), and E on it at three frame positions
    if (sp === 0) for (const rr of grid(sr, c, H).filter((_, i) => i % 97 === 0)) {
      const pi = 0.53;
      wk.levelFor(real, rr, c, pi, mi, 0, 27);
      let any = false;
      for (const RD of [env.rd4, env.rd6]) for (let j = 0; j < 64; j++) if (wk.rdF(RD, real.buf, null, mi, 0, j / 64, 1) !== 0) any = true;
      if (rr > c) { r.Bj++; if (any) r.B++; } else if (rr <= bound) { r.Fj++; if (!any) r.F++; }
      if (O && rr <= bound) for (const p of [0.1, 0.53, 0.97]) {
        wk.levelFor(real, rr, c, p, mi, 0, 27); O.levelFor(realOld, rr, c, p, mo, 0, 27); r.Ej++;
        for (const j of [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 27]) if (!Object.is(mi[j], mo[j])) { r.E++; break; }
      }
    }
  }
  // D and F: process() on osc 1 alone, a held note, 100 blocks; judged after block 40
  const cases = [
    { name: 'C7 sync x16 (33.5 kHz)', note: 96, p: { SYNCIN: 1, SYNC: 16 }, silent: true },
    { name: 'C7 syncHz 12 kHz, warp slope 1.9 (22.8 kHz)', note: 96, p: { SYNCIN: 2, SYNCHZ: 12000, ASYM: 1 }, silent: true },
    { name: 'C4 sync x16 (4.2 kHz, control)', note: 60, p: { SYNCIN: 1, SYNC: 16 }, silent: false },
    // levelFor's c comes from the base rate, not the oversampled one, so OS 2 must be silent above c too; one case pins it
    { name: 'C7 sync x16 (33.5 kHz), OS 2', note: 96, p: { SYNCIN: 1, SYNC: 16 }, silent: true, osx: 2 },
  ];
  for (const sr of [44100, 48000]) for (const cs of cases) {
    const { wk: w2 } = worklet(M, sr);
    w2.onSet(0, linearSet(M));
    const o2 = new Float64Array(2 * M.NPS), base = Object.assign({ ON: 1, LVL: 1, FRAME: 0.5, UNI: 1, SEED: 1234 }, cs.p);
    M.SLOT_NAMES.forEach((n, i) => { o2[i] = base[n] || 0; });
    const gv = { A1: 0.004, D1: 0.4, S1: 0.85, R1: 0.28, R2: 0.3, D2: 0.4, A2: 0.001, OUT: 1, POLY: 8, INTERP: 6, XF: 128, OSX: cs.osx || 1, SFADE: 0.25 };
    w2.port.onmessage({ data: { type: 'params', osc: o2, glob: new Float64Array(M.GLOB_NAMES.map(n => gv[n] || 0)), rs: new Int8Array(M.NR),
      rd: new Int16Array(M.NR).fill(-1), rk: new Float64Array(M.NR), filt: new Float64Array(M.NFP) } });
    w2.port.onmessage({ data: { type: 'on', id: 1, note: cs.note, vel: 0.85 } });
    const bl = new Float32Array(128), br = new Float32Array(128); let pk = 0, err = null;
    try { for (let b = 0; b < 100; b++) { w2.process([], [[bl, br]], {}); if (b >= 40) for (let j = 0; j < 128; j++) pk = Math.max(pk, Math.abs(bl[j]), Math.abs(br[j]), Number.isFinite(bl[j]) ? 0 : Infinity); } }
    catch (e) { err = String(e && e.message || e); }
    const row = { name: `${cs.name} at ${sr / 1000} kHz`, pk, err, ok: !err && (cs.silent ? pk === 0 : pk > 1e-3) };
    (cs.silent ? r.D : r.Fproc).push(row);
  }
  return r;
}
function cppProbe(wk, set, rr, c, mi, lay, G) {
  wk.levelFor(set, rr, c, 0, mi, 0, 27);
  return weighed(lay, mi, G).filter(([h]) => h === 1).reduce((a, [, x]) => a + x, 0);
}

/* the plants: anchors on the lab's B752 lines */
const NEW_CHOICE = '   let kb=kk,mix=0,sil=0;if(H[kk]<=hmax){sil=1;const hiH=kk+1<nL?H[kk+1]:H[kk]*2;const lo=c/hiH,hi=c/H[kk];const t=Math.log(rr/lo)/Math.log(hi/lo);\n     if(t>2/3){const x=Math.min(1,(t-2/3)*3),m=0.5-0.5*Math.cos(Math.PI*x);if(kk>0){mix=m;kb=kk-1;}else sil=1-m;}}\n';
const OLD_CHOICE = '   let kb=kk,mix=0;if(kk>0&&H[kk]<=hmax){const hiH=kk+1<nL?H[kk+1]:H[kk]*2;const lo=c/hiH,hi=c/H[kk];const t=Math.log(rr/lo)/Math.log(hi/lo);\n     if(t>2/3){const x=Math.min(1,(t-2/3)*3);mix=0.5-0.5*Math.cos(Math.PI*x);kb=kk-1;}}\n';
const NEW_WRITE = 'mi[k+8]=sil>0?H[kk]:0;mi[k+9]=H[kb];mi[ks]=sc*sil;}';
const OLD_WRITE = 'mi[k+8]=H[kk];mi[k+9]=H[kb];mi[ks]=sc;}';
const preB752 = h => plant(plant(h, NEW_CHOICE, OLD_CHOICE), NEW_WRITE, OLD_WRITE);
const hardCut = h => plant(h, 'if(kk>0){mix=m;kb=kk-1;}else sil=1-m;', 'if(kk>0){mix=m;kb=kk-1;}');

const html = readFileSync(file, 'utf8'), errors = [];
const oldM = load(preB752(html));
const r = run(html, oldM);
const fx = x => x.toExponential(1);
console.log(`wavetable lab, silence above c (WT-4, B752): ${r.Aj} levelFor calls (ρ = 2 and 2^½, c at ${RATES.map(x => x / 1000).join(', ')} kHz, 1-cent grid 0.5 Hz to 4·sr plus every level top ±ulps)`);
console.log(`  A  a weighed level with H·rr > c: ${r.A} (must be 0)`);
console.log(`  B  rates over c where the real read (rdF, 64 phases, 4- and 6-point) is not exactly 0: ${r.B} of ${r.Bj} (must be 0)`);
console.log(`  C  H = 1's weight off the C++'s raised cosine by > 1e-12: ${r.C} of ${r.Cj}; step across c (c·(1 ∓ 1e-6)): ${fx(r.Cjump)} (must be < 1e-9)`);
for (const d of r.D) console.log(`  D  process() ${d.name}: peak after block 40 ${d.pk === 0 ? '0 (silent)' : d.pk.toExponential(3)}${d.err ? ', threw: ' + d.err : ''}`);
console.log(`  E  control, bit for bit against the pre-B752 levelFor at rr ≤ c·H₁^(−1/3): ${r.Ej - r.E} of ${r.Ej} identical (must be all, and ≥ 10,000)`);
console.log(`  F  control, the read plays below c: ${r.Fj - r.F} of ${r.Fj} rates audible; ${r.Fproc.map(d => `process() ${d.name} peak ${d.pk.toFixed(3)}`).join('; ')}`);
if (r.A) errors.push(`A: ${r.A} reads weigh a level with H·rr > c`);
if (!r.Bj || r.B) errors.push(`B: ${r.B} of ${r.Bj} reads over c are not silent`);
if (!r.Cj || r.C) errors.push(`C: ${r.C} of ${r.Cj} H = 1 weights off the C++'s crossfade`);
if (!(r.Cjump < 1e-9)) errors.push(`C: a step of ${r.Cjump} in H = 1's weight across c (a hard cut clicks)`);
for (const d of r.D) if (!d.ok) errors.push(`D: process() ${d.name} is not silent (peak ${d.pk}${d.err ? ', threw ' + d.err : ''})`);
if (r.E || r.Ej < 10000) errors.push(`E: ${r.E} of ${r.Ej} reads below c differ from the pre-B752 levelFor`);
if (!r.Fj || r.F) errors.push(`F: ${r.F} of ${r.Fj} reads below c are silent`);
for (const d of r.Fproc) if (!d.ok) errors.push(`F: process() ${d.name} does not play (peak ${d.pk}${d.err ? ', threw ' + d.err : ''})`);

/* the plants: each must turn its own assertion red */
const PLANTS = [
  ['the pre-B752 levelFor (H = 1 always admitted, never silent)', preB752, p => p.A > 0 && p.B > 0 && p.D.every(d => !d.ok),
    p => `A ${p.A} reads over c, B ${p.B} of ${p.Bj} not silent, D ${p.D.map(d => d.pk.toExponential(2)).join(' / ')} peak`],
  ['a hard cut at c (silence, but H = 1 never fades)', hardCut, p => p.C > 0 && !(p.Cjump < 1e-9),
    p => `C ${p.C} of ${p.Cj} off the crossfade, step across c ${p.Cjump.toFixed(3)}`],
];
for (const [what, make, caughtBy, note] of PLANTS) {
  const text = make(html);   // outside the try: a missing or repeated anchor is a harness error, not a miss
  let caught = false, msg = '';
  try { const p = run(text, null); caught = caughtBy(p); msg = note(p); }
  catch (e) { caught = false; msg = `threw outside its assertion: ${e.message}`; }
  console.log(`  plant ${caught ? 'caught' : 'MISSED'}: ${what} (${msg})`);
  if (!caught) errors.push(`PLANT MISSED: ${what}`);
}
try { plant(html, 'no such anchor in the lab, B752', ''); errors.push('the plant mechanism accepted a missing anchor'); } catch { /* must throw */ }

if (errors.length) {
  for (const e of errors) console.error(`wavetable_lab_alias_check: ${e}`);
  console.log('wavetable_lab_alias_check: FAILED');
  process.exit(1);
}
console.log(`wavetable_lab_alias_check: GREEN (0 reads over c, ${r.Bj} silent reads, ${r.D.length} silent renders, ${r.Ej} below-c reads identical to pre-B752, ${PLANTS.length} plants caught)`);
