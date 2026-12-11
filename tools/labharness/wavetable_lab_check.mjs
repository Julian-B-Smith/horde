/*
 * wavetable_lab_check.mjs — the wavetable lab's Linear gain self-check, run headless.
 * WIRED: ./verify fast (beside filter_fidelity_check).
 *
 * WHY THIS EXISTS (B748, ADR-430; ADR-421 A1 ruling 13, the human 2026-12-04: "One gain for the
 * blend"). WT-16 binds: under Linear the blend at the frame position takes ONE loudness gain from
 * the K-weighted Gram matrix. The lab (docs/wavetable/lab/wavetable-lab.html) gave each published
 * frame its own gain and let the read interpolate between pre-gained frames, the rejected rule,
 * which reads low halfway between frames that thin each other. The human heard the demo's
 * interpolated wavetables come through "soft or muted" (ADR-430). The lab now reads between frames
 * at one gain (wtlib's linFrac); the page's linGainSelfCheck measures it. A self-check nobody opens
 * the page to run is not a gate, so this runs the SAME code headless.
 *
 * IT SLICES, IT DOES NOT REIMPLEMENT. Two spans of the lab are cut out by unique anchors and
 * evaluated with new Function (not node:vm: L0052, vm globals are slow): wtlib with the worker's
 * and the worklet's sources (built from it by toString) and the page's recipe section (the
 * factory generators, peak normalisation and linGainSelfCheck). Each anchor must occur exactly
 * once.
 *
 * WHAT IS ASSERTED — red on any of:
 *   1. THE CHECK PASSES on the lab as committed: at f = 1/4, 1/2, 3/4 of every adjacent frame pair,
 *      for the eight factory tables, a synthetic table with opposed odd harmonics between adjacent
 *      frames, a synthetic table where the peak limit engages, and two corner blends, the read's
 *      K-weighted loudness (measured by FFT of what was read) is WT-16's gain applied to the blend
 *      within 1e-3 relative (ruling 18: WT-F10's tolerance), and its peak is within 2.6. The
 *      expected gain, the cap and the limit are computed by the check (linExpect, linPeaks) from the
 *      tables' spectra and level sets, never by linFrac or from q: positions where the cap or limit
 *      engages are judged against the limited gain, not skipped (a skip decided by the code under
 *      test let an over-limiting linFrac read green: the review of 3bd61487). At least one position
 *      must engage, so the limited path is exercised.
 *   2. THE OLD RULE FAILS IT (the plant inside the check: each frame's own gain interpolated), and
 *      its dB miss (|dB| worst, signed mean halfway) is printed per case: the before/after numbers.
 *   3. THE CONTROL READS ZERO: at f = 0 and f = 1 of every pair, both rules read the same samples
 *      bit for bit, and those integer frames meet the expected gain (the measurement's calibration).
 *   4. PLANTED FAULTS ARE CAUGHT, by anchored substitution into scratch copies of the lab text:
 *      (a) linFrac back to the old rule (s = 1, ff' = f); (b) the cross-frame Gram term dropped
 *      from linBuild (X = 0, so E(f) misses the C_i·C_{i+1} term); (c) linFrac's quadratic takes
 *      frame i's energy E_i where frame i + 1's E_{i+1} belongs; (d) linFrac over-limits between
 *      frames (its peak bound doubled). Each must turn the check red (fails > 0) and the worklet leg
 *      (5) too; (e) rdF stops multiplying by s, which only the worklet leg can see; (f) the
 *      worklet's edge buffer never allocated (the B748 slip), so process() throws: the liveness
 *      check (6) must see it. A plant is caught only by its own assertion: an exception anywhere
 *      else in a plant's run is a MISS (a broken substitution must not pass as a caught plant).
 *      A plant whose anchor does not occur exactly once throws.
 *   5. THE WORKLET LEG: the real worker source builds the set and the real worklet source reads it
 *      (levelFor + rdF, both reads) halfway between every frame pair of two cases; same expected
 *      gain (linExpect) and tolerance, every position judged. Every plant (a) to (e) must also fail
 *      there.
 *   6. THE WORKLET PLAYS: process() runs 100 blocks of a held note on that set at frame 7.5; the
 *      output is finite and audible. A worklet that throws goes silent with no console error.
 * NOT SEEN HERE (stated): process()'s per-block plumbing around rdF (voices, crossfade timing, the
 * filter) and a browser's own AudioWorklet. Spectral log is not judged: ruling 13 is "under Linear".
 *
 * Usage: node tools/labharness/wavetable_lab_check.mjs [lab.html]   (exit 1 on any error)
 */
import './sandbox_guard.mjs';   // FIRST import: lab code runs under the permission model (B446 W3c)
import { readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { dirname, join } from 'node:path';

const root = join(dirname(fileURLToPath(import.meta.url)), '../..');
const file = process.argv[2] || join(root, 'docs/wavetable/lab/wavetable-lab.html');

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
  // wtlib, the worker's and the worklet's sources (template literals built from it) and the slot tables: pure declarations
  const lib = span(html, 'function wtlib(){', PAGE_BANNER);
  const page = span(html, 'const $ = id => document.getElementById(id);', '/* ---------------- the patch:');
  return new Function('"use strict";\n' + lib + '\n' + page + '\nreturn { L, linGainSelfCheck, linExpect, linPeaks, FACTORY, buildGen, WORKER_SRC, WORKLET_SRC, SLOT_NAMES, GLOB_NAMES, NPS, NR, NFP };')();
}
/* THE WORKLET LEG. The page's check emulates the member read; this runs the real one. The worker's source (WORKER_SRC, as the
   page builds it) runs in a function scope with its messaging faked, builds the Linear set for the factory Hard sync table alone
   and for Hard sync and Pulse at 0.25 per corner, and posts it; the worklet's source (WORKLET_SRC) runs with a stand-in
   AudioWorkletProcessor, takes the set through its own onSet, and levelFor + rdF read the top level at every grid phase (both the
   4- and 6-point reads) halfway between every frame pair. The cycle's K-weighted loudness must meet the page's linExpect (WT-16's
   gain from the corners' spectra and level sets, never from the set's q) within TOL, at every position. */
function workletLeg(M, TOL) {
  const sent = [], none = () => 0;
  const W = new Function('postMessage', 'setInterval', 'setTimeout', 'performance', 'onmessage',
    M.WORKER_SRC + '\nreturn { msg: m => onmessage({ data: m }), build };')(() => {}, none, none, { now: none });
  W.msg({ type: 'port', port: { postMessage: m => sent.push(m), onmessage: null } });
  const tabs = {}, tab = (gen, id) => { const t = M.buildGen({ v: 1, kind: 'gen', gen, genV: 1, set: {}, seed: 0, name: id }); tabs[id] = t; W.msg({ type: 'table', id, re: t.re.slice(), im: t.im.slice() }); };
  tab('factory/sync', 'sync'); tab('factory/pulse', 'pulse');
  let Cls = null;
  class AWP { constructor() { this.port = { postMessage() {}, onmessage: null }; } }
  const env = new Function('AudioWorkletProcessor', 'registerProcessor', 'sampleRate', 'currentTime', M.WORKLET_SRC + '\nreturn { rd4, rd6, L };')(AWP, (n, c) => { Cls = c; }, 48000, 0);
  const wk = new Cls({}), out = { judged: 0, fails: 0, worst: 0, rows: [] };
  for (const [name, ids] of [['Hard sync alone', ['sync', 'sync', 'sync', 'sync']], ['Hard sync and Pulse, 0.25 per corner', ['sync', 'pulse', 'sync', 'pulse']]]) {
    sent.length = 0;
    W.msg({ type: 'params', ids, w: [0.25, 0.25, 0.25, 0.25], law: 0, frame: 0, slmode: 0, spacing: 0 }); W.build();
    const m = sent.find(x => x.type === 'set');
    if (!m || !m.q) throw new Error(`the worker published no Linear set with its loudness terms for ${name}`);
    wk.pend[0] = null; wk.onSet(0, m); const set = wk.pend[0], L = env.L, lay = set.lay, N = lay.N[lay.H.length - 1], P = L.plan(N), mi = new Float64Array(30);
    const ts = ids.map(id => tabs[id]), ws = [0.25, 0.25, 0.25, 0.25], pks = M.linPeaks(ts.map(t => M.L.levelSetOf(t.re, t.im, lay)), ws, lay);
    let worst = 0;
    for (let i = 0; i < 15; i++) for (const RD of [env.rd4, env.rd6]) {
      wk.levelFor(set, 1, 20000, (i + 0.5)/15, mi, 0, 27);   // read rate 1 Hz: the top level, no darker mix
      if (mi[2] !== N) throw new Error('the worklet leg did not read the top level');
      for (let j = 0; j < N; j++) { P.re[j] = wk.rdF(RD, set.buf, null, mi, 0, j/N, 1); P.im[j] = 0; }
      L.fft(P, -1); let E = 0; for (let n = 1; n <= L.nK; n++) { const a = 2*P.re[n]/N, b = 2*P.im[n]/N; E += L.KW[n]*(a*a + b*b); }
      const x = M.linExpect(ts, ws, pks, i, 0.5), rr = E/L.Eref/x.r;
      const r = Math.abs(Math.sqrt(rr) - 1); out.judged++; if (r > TOL) out.fails++; worst = Math.max(worst, Math.abs(10*Math.log10(rr)));
    }
    out.rows.push(`${name}: worst |miss| ${worst.toExponential(1)} dB`); out.worst = Math.max(out.worst, worst);
  }
  /* LIVENESS: process() itself, on the last set at frame 7.5 (both oscillators, 3 members, a held note, 100 blocks). A lab whose
     worklet throws in process() goes silent with no console error in the page (found here: a B748 edit's comment swallowed an
     allocation), so the output must be finite and audible. */
  const o2 = new Float64Array(2*M.NPS), base = { ON: 1, LVL: 1, FRAME: 7.5/15, SYNCIN: 1, SYNC: 1, SYNCHZ: 880, UNI: 3, DET: 0.2, CPL: 0.3, WID: 0.8, SEED: 1234,
    FMTYPE: 1, FMSH: 5, FMR: 3, FMHZ: 700, FMMIX: 1 };
  M.SLOT_NAMES.forEach((n, i) => { o2[i] = base[n] || 0; o2[M.NPS + i] = base[n] || 0; });
  const gv = { A1: 0.004, D1: 0.4, S1: 0.85, R1: 0.28, R2: 0.3, D2: 0.4, A2: 0.001, OUT: 1, POLY: 8, INTERP: 4, XF: 128, OSX: 1, SFADE: 0.25 };
  wk.onSet(1, sent.find(x => x.type === 'set'));
  wk.port.onmessage({ data: { type: 'params', osc: o2, glob: new Float64Array(M.GLOB_NAMES.map(n => gv[n] || 0)), rs: new Int8Array(M.NR),
    rd: new Int16Array(M.NR).fill(-1), rk: new Float64Array(M.NR), filt: new Float64Array(M.NFP) } });
  wk.port.onmessage({ data: { type: 'on', id: 1, note: 60, vel: 0.85 } });
  const bl = new Float32Array(128), br = new Float32Array(128); let pk = 0, bad = 0;
  try { for (let b = 0; b < 100; b++) { wk.process([], [[bl, br]], {}); for (let j = 0; j < 128; j++) { if (!Number.isFinite(bl[j]) || !Number.isFinite(br[j])) bad++; pk = Math.max(pk, Math.abs(bl[j])); } } }
  catch (e) { out.procError = String(e && e.message || e); }
  out.procPeak = pk; out.procBad = bad; out.procOk = !out.procError && !bad && pk > 1e-3;
  return out;
}
/* Replace `anchor` with `repl`, asserting the anchor occurs EXACTLY once (L0032: a plant that
   silently matched nothing would "pass" by measuring the unplanted code). */
function plant(src, anchor, repl) {
  const n = src.split(anchor).length - 1;
  if (n !== 1) throw new Error(`plant anchor found ${n}x (need exactly 1): ${JSON.stringify(anchor.slice(0, 60))}`);
  return src.replace(anchor, repl);
}
/* [what, anchor, replacement, where it must be caught: 'both' the page check and the worklet leg, 'worklet' the leg alone] */
const PLANTS = [
  ['linFrac back to each frame\'s own gain interpolated (the rule before B748)',
    'out[0] = s; out[1] = s > 0 ? rb/s : f; out[2] = g;', 'out[0] = 1; out[1] = f; out[2] = g;', 'both'],
  ['the cross-frame Gram term dropped (X = 0)',
    'E += ws[a]*ws[b]*K0[a][b][f]; X += ws[a]*ws[b]*K1[a][b][f];', 'E += ws[a]*ws[b]*K0[a][b][f];', 'both'],
  ['linFrac\'s quadratic takes E_i where E_{i+1} belongs',
    'E = a*a*q[j] + 2*f*a*q[j + 1] + f*f*q[j + 4]', 'E = a*a*q[j] + 2*f*a*q[j + 1] + f*f*q[j]', 'both'],
  // over-limiting between frames: a check whose skips are decided by linFrac's own counter turns itself down here (review of 3bd61487)
  ['linFrac over-limits between frames (its peak bound doubled)',
    'pk = a*q[j + 2] + f*q[j + 6];', 'pk = (f < 1 ? 2 : 1)*(a*q[j + 2] + f*q[j + 6]);', 'both'],
  // the worklet's wiring, which the page's emulated read cannot see: rdF stops multiplying the current set by its scale
  ['rdF drops the read scale s (the worklet\'s wiring)', 'y*=mi[k+27];', '', 'worklet'],
  // the liveness check must see a process() that throws: the B748 slip itself (a comment swallowed the edge buffer's allocation),
  // which only process() touches, so nothing before the liveness check can throw on it
  ['the worklet\'s edge buffer never allocated (process() throws)', 'this.edge=new Float64Array(MAXM);', '', 'process'],
];

const errors = [];
const html = readFileSync(file, 'utf8');
const quiet = { yieldNow: async () => {} };
const M = load(html);
const r = await M.linGainSelfCheck(quiet);
const f2 = x => x.toFixed(2), f4 = x => x.toFixed(4);
const wl = workletLeg(M, r.tol);

console.log(`wavetable lab, Linear's one gain (ruling 13): ${r.judged} positions judged at f = ${r.positions.join(', ')} within ${r.tol} relative of the gain the check computes; ${r.engaged} of them with the cap or limit engaged (judged at the limited gain); ${r.peakFails} past the 2.6 peak`);
console.log('  case: worst |miss| now · old rule: worst |miss| and signed mean (negative = under) halfway between frames, dB · fails now / old');
for (const c of r.cases) {
  console.log(`  ${c.name}: now ${c.worstNew.toExponential(1)} dB · old ${f2(c.worstOld)} dB worst, ${f2(c.meanOldMid)} dB mean at mid-frame · ${c.fails} / ${c.plantFails}`
    + (c.engaged ? ` · ${c.engaged} engaged` : '') + (c.intCapped || c.intLimited ? ` · integer frames capped ${c.intCapped}, limited ${c.intLimited}` : ''));
}
console.log(`  control: ${r.controlReads} integer-frame reads, max |new - old| = ${r.controlMaxDiff} (must be 0); ${r.controlFails} off the expected gain or past the peak (must be 0; ${r.intEngaged} of them capped or limited, judged at the limited gain)`);

console.log(`  worklet leg (the real worker and worklet sources, 4- and 6-point reads, mid-frame): ${wl.judged} reads judged, ${wl.fails} fail; ${wl.rows.join('; ')}`);
if (wl.fails || !wl.judged) errors.push(`the worklet leg: ${wl.fails} of ${wl.judged} mid-frame reads miss WT-16's target`);
console.log(`  worklet process(): ${wl.procOk ? 'plays' : 'DEAD'} (peak ${wl.procPeak.toFixed(3)}, ${wl.procBad} non-finite${wl.procError ? ', threw: ' + wl.procError : ''})`);
if (!wl.procOk) errors.push(`the worklet's process() does not play: ${wl.procError || (wl.procBad ? wl.procBad + ' non-finite samples' : 'silent')}`);
if (r.fails) errors.push(`${r.fails} of ${r.judged} positions miss WT-16's target by more than ${r.tol} relative under the one gain`);
if (!r.judged) errors.push('no position was judged (a vacuous green)');
if (r.peakFails) errors.push(`${r.peakFails} reads exceed WT-16's 2.6 peak limit`);
if (!r.engaged) errors.push('no judged position engaged the cap or limit: the limited path went unexercised');
if (!r.plantFails) errors.push('PLANT BLIND: the old rule (each frame\'s own gain interpolated) passed every position');
if (r.controlMaxDiff !== 0) errors.push(`CONTROL: integer frames read differently under the two rules (max ${r.controlMaxDiff})`);
if (r.controlFails) errors.push(`CONTROL: ${r.controlFails} integer-frame reads miss the target (the measurement is miscalibrated)`);

for (const [what, anchor, repl, where] of PLANTS) {
  let caught = false, note = '';
  const planted = plant(html, anchor, repl);   // outside the try: a missing or repeated anchor is a harness error, not a miss
  try {
    // caught ONLY by the plant's own assertion. An exception anywhere else (a slice that no longer parses, a throw before
    // process() runs) is a MISS: counting any throw as caught let plant (e) "pass" by throwing in levelFor, never reaching the
    // liveness check it claimed to prove (review of 3bd61487). process()'s own throw is caught inside workletLeg, as procError.
    const PM = load(planted), p = await PM.linGainSelfCheck(quiet), pw = workletLeg(PM, r.tol);
    caught = where === 'process' ? !!pw.procError : (where === 'worklet' || p.fails > 0) && pw.fails > 0; note = where === 'process' ? `process(): ${pw.procError ? 'threw: ' + pw.procError : 'plays'}` : `${p.fails} of ${p.judged} positions fail; worklet leg ${pw.fails} of ${pw.judged}`;
  } catch (e) {
    caught = false; note = `threw outside its assertion: ${e.message}`;
  }
  console.log(`  plant ${caught ? 'caught' : 'MISSED'}: ${what} (${note})`);
  if (!caught) errors.push(`PLANT MISSED: ${what}`);
}
try { plant(html, 'no such anchor in the lab, B748', ''); errors.push('the plant mechanism accepted a missing anchor'); } catch { /* must throw */ }

if (errors.length) {
  for (const e of errors) console.error(`wavetable_lab_check: ${e}`);
  console.log('wavetable_lab_check: FAILED');
  process.exit(1);
}
console.log(`wavetable_lab_check: GREEN (${r.judged} positions within ${r.tol}, the old rule fails ${r.plantFails}, control 0, ${PLANTS.length} plants caught)`);
