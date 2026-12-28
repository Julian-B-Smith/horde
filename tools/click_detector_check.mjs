/*
 * click_detector_check.mjs — the oracle for tools/click_detector.mjs (ROADMAP B490; ADR-225
 * item 12: the detector is the acceptance-test author's first deliverable, its method ratified,
 * its numbers proposed here with must-fire and must-not-fire controls, and ratified by the human: ADR-227).
 *
 * WIRED: ./verify fast (--synthetic)
 *
 * NO ENGINE HERE. Every signal is built in this file; it judges the DETECTOR, not a synth. The half
 * that ran the detector on the old engine went with that engine (B761), and with it the evidence
 * for the analysis band and the first difference, so no row here holds those two stages now.
 *
 * THE DETECTOR'S NUMBERS are its DEFAULTS, read from the module, never written here: a ruling that
 * changes one changes it in one place, and every row below re-judges it.
 *
 * WHAT A PLANT IS. At a seeded position (mulberry32 from kSeed), on the left channel:
 *   step    every sample from the position on is raised by s (the brief's "step").
 *   spike   one sample raised by s.
 *   corner  a slope discontinuity: the rise s spread linearly over kCornerLen samples, so two
 *           corners (at the start and the end of the ramp) and no step.
 * s is a fraction of the render's own peak (0.02, 0.05, 0.1, 0.2), so the plant is level-relative
 * like the detector. A plant is CAUGHT when the planted signal reads an event within kCatch samples
 * of it (for a corner, of either corner) AND the same excerpt without the plant reads none there
 * (a patch's own event at that spot is not a catch). Each plant is judged on its own excerpt: from
 * warmup + kLead before the plant to kTail after it, which holds everything the detector's
 * decision at the plant reads (its predictors look back at most warmup samples; its local level
 * and analysis band look ahead less than kTail).
 *
 * THE SYNTHETIC HALF (fast).
 *   MUSTNOT (judged)  smooth signals read no event: a sine at C4, band-limited saws (every harmonic
 *                     below Nyquist, the harshest case for the pitch stage) at C1, C2, C4, C6 and
 *                     C7, an FM tone (carrier 220 Hz, ratio 1.41, index 3), seeded white noise
 *                     and seeded one-pole low-passed noise.
 *   MUSTFIRE (judged) a 0.05 step on the sine C4 and the saws C2 and C6: caught at every one of
 *                     kSynPlants positions. Spikes and corners printed.
 *   LIMIT (printed)   a chord of band-limited saws and three detuned saws at C3: what each scores
 *                     by itself and what a 0.05 and a 0.2 step score on it (the pitch predictor
 *                     follows one period; click_detector.mjs, WHAT IT CANNOT TELL APART).
 *   STAGE (judged)    the pitch stage is load-bearing: with it off (ltp false) the clean saw at
 *                     C2 must read events (its resets). A stage that could be removed with nothing
 *                     turning red would be a claim with no evidence.
 *   LEVEL (judged)    the saw at C2 with three plants (0.02, 0.05, 0.2), at gains 0.01, 1 and 4:
 *                     the same event samples, scores equal within kLevelTol relative.
 *   NONFINITE (judged) a NaN in the input throws.
 *   OLD (printed)     the isolated-jump detector of B461 (isolatedJumps below) on the
 *                     same 0.05 step plants of the saws at C2 and C6, at peak 1.
 *
 * THE LAST LINE IS THE VERDICT: `click_detector_check: GREEN (...)` or `RED (...)`.
 * Exit 0 green, 1 red, 2 the run broke.
 *   node tools/click_detector_check.mjs --synthetic
 * Deterministic: no clock; positions and noise from seeded mulberry32 streams.
 */
import { realpathSync } from 'node:fs';
import { pathToFileURL } from 'node:url';
import { DEFAULTS, detectClicks, scores, eventsOf, warmup } from './click_detector.mjs';

const SR = 48000;
const kSeed = 0x0C11C4;
const kCornerLen = 48;          // samples (1 ms at 48 kHz)
const kCatch = 8;               // samples either side of a plant
const kLead = Math.round(0.02 * SR), kTail = Math.round(0.05 * SR);
const kSynSeconds = 1.5, kSynPlants = 6;
// The residual is a cancellation of terms up to about 1e7 times larger than itself (a saw's
// prediction), so scaling by a gain that is not a power of two moves a score by up to about 1e-7
// relative (measured up to 5.8e-7, on an old-engine render, 2026-10-16). An event whose score sits
// that close to k could flip; none of the judged ones does.
const kLevelTol = 1e-6;
const kGains = [0.01, 1, 4];
const CHORD = [60, 64, 67, 71];
const mtof = n => 440 * Math.pow(2, (n - 69) / 12);
const K = DEFAULTS.k;

function mulberry32(a) {
  return () => {
    a |= 0; a = (a + 0x6D2B79F5) | 0;
    let t = Math.imul(a ^ (a >>> 15), 1 | a);
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}
const peakOf = x => { let m = 0; for (const v of x) m = Math.max(m, Math.abs(v)); return m; };

/* ---------------------------------------------------------------- plants */
function plant(x, at, kind, s) {
  const y = Float64Array.from(x);
  if (kind === 'step') for (let i = at; i < y.length; i++) y[i] += s;
  else if (kind === 'spike') y[at] += s;
  else for (let i = at; i < y.length; i++) y[i] += s * Math.min(i - at, kCornerLen) / kCornerLen;
  return y;
}
/* positions: uniform over the judged span of the whole render, at least one excerpt from either end */
function positions(n, count, seed) {
  const r = mulberry32(seed), lo = warmup(SR) + kLead + 1, hi = n - kTail - 1, out = [];
  for (let i = 0; i < count; i++) out.push(lo + Math.floor(r() * (hi - lo)));
  return out;
}
/* one plant judged on its excerpt (header): { score, cleanScore } = the largest score in the catch
   window with and without the plant; caught at k when score > k and cleanScore <= k */
function plantReading(x, at, kind, s, params) {
  const from = at - warmup(SR, params) - kLead, to = Math.min(x.length, at + kTail);
  const ex = x.subarray(from, to), a = at - from;
  const win = [a - kCatch, a + (kind === 'corner' ? kCornerLen : 0) + kCatch];
  const top = sc => { let m = 0; for (let i = win[0]; i <= win[1]; i++) m = Math.max(m, sc[i]); return m; };
  return { score: top(scores(plant(ex, a, kind, s), SR, params).score), cleanScore: top(scores(ex, SR, params).score) };
}
const caughtAt = (rd, k) => rd.filter(q => q.score > k && q.cleanScore <= k).length;
function plantSet(x, kind, s, count, seed, params) {
  const pk = peakOf(x);
  return positions(x.length, count, seed).map(at => plantReading(x, at, kind, s * pk, params));
}

/* ---------------------------------------------------------------- synthetic signals */
function sines(parts, n) {
  const x = new Float64Array(n);
  for (const [f, a, ph] of parts) { const w = 2 * Math.PI * f / SR; for (let i = 0; i < n; i++) x[i] += a * Math.sin(w * i + ph); }
  return x;
}
const blsaw = (f, n, a = 1) => { const p = []; for (let h = 1; h * f < SR / 2; h++) p.push([h * f, a * (2 / Math.PI) * (h % 2 ? 1 : -1) / h, 0]); return sines(p, n); };
/* seeded Gaussian noise (Box-Muller on mulberry32), through a one-pole low-pass of the given pole (0: white) */
function noise(n, seed, pole) {
  const r = mulberry32(seed), x = new Float64Array(n);
  let y = 0;
  for (let i = 0; i < n; i++) {
    const g = Math.sqrt(-2 * Math.log(Math.max(r(), 1e-300))) * Math.cos(2 * Math.PI * r());
    y = pole * y + g; x[i] = y;
  }
  return x;
}
function fm(n) {
  const x = new Float64Array(n), wc = 2 * Math.PI * 220 / SR, wm = wc * 1.41;
  for (let i = 0; i < n; i++) x[i] = Math.sin(wc * i + 3 * Math.sin(wm * i));
  return x;
}

/* ---------------------------------------------------------------- shared rows */
function levelRow(row, tag, name, x) {
  const ref = detectClicks(x, SR);
  let ok = ref.length > 0, worst = 0, detail = '';
  for (const g of kGains) {
    const ev = detectClicks(x.map(v => v * g), SR);
    if (ev.length !== ref.length || ev.some((e, i) => e.sample !== ref[i].sample)) { ok = false; detail = `gain ${g}: ${ev.length} events at ${ev.map(e => e.sample).join(',')} against ${ref.map(e => e.sample).join(',')}`; break; }
    for (let i = 0; i < ev.length; i++) worst = Math.max(worst, Math.abs(ev[i].score - ref[i].score) / ref[i].score);
  }
  row(ok && worst <= kLevelTol, tag, `${name}: ${ref.length} event(s) at ${ref.map(e => e.sample).join(', ')}; at gains ${kGains.join(', ')} the same samples, largest relative score difference ${worst.toExponential(2)} (tolerance ${kLevelTol})${detail ? '; ' + detail : ''}`);
}
// THE OLD DETECTOR (B461), printed beside the new one for comparison: a step over
// kStepFloor AND over kRatio x the 99th percentile of the steps in its 100 ms window and kFlank samples either side.
const kStepFloor = 0.02, kRatio = 3, kPercentile = 0.99;
const kWindow = Math.round(0.1 * SR), kFlank = kWindow / 2, kMerge = 480;
/* isolated jumps in one channel -> [{ at, step, ratio }], merged within kMerge samples */
function isolatedJumps(x) {
  const n = x.length, d = new Float64Array(n);
  for (let i = 1; i < n; i++) d[i] = Math.abs(x[i] - x[i - 1]);
  const hits = [];
  for (let a = 0; a < n; a += kWindow) {
    const lo = Math.max(1, a - kFlank), hi = Math.min(n, a + kWindow + kFlank);
    const s = Float64Array.from(d.subarray(lo, hi)).sort();
    const p = s[Math.min(s.length - 1, Math.floor(kPercentile * s.length))];
    for (let i = Math.max(1, a); i < Math.min(n, a + kWindow); i++)
      if (d[i] > kStepFloor && d[i] > kRatio * p) hits.push({ at: i, step: d[i], ratio: d[i] / p });
  }
  const out = [];
  for (const h of hits) {
    const l = out[out.length - 1];
    if (l && h.at - l.last <= kMerge) { l.last = h.at; if (h.step > l.step) { l.at = h.at; l.step = h.step; l.ratio = h.ratio; } }
    else out.push({ ...h, last: h.at });
  }
  return out;
}
const oldCatches = (x, ats, s) => ats.filter(at => isolatedJumps(plant(x, at, 'step', s)).some(e => Math.abs(e.at - at) <= kCatch)).length;
const fmtSc = rd => rd.map(q => q.score.toFixed(1)).join(' ');

/* ---------------------------------------------------------------- the synthetic half */
function synthetic(row, note) {
  const n = Math.round(kSynSeconds * SR);
  const sum = xs => xs.reduce((a, b) => a.map((v, i) => v + b[i]));
  const SMOOTH = [
    ['sine C4', sines([[mtof(60), 0.5, 0]], n)], ...[24, 36, 60, 84, 96].map(m => [`band-limited saw C${m / 12 - 1}`, blsaw(mtof(m), n, 0.5)]),
    ['FM tone 220 Hz ratio 1.41 index 3', fm(n)], ['white noise', noise(n, kSeed, 0)], ['low-passed noise (pole 0.95)', noise(n, kSeed + 1, 0.95)],
  ];
  const LIMIT = [
    ['band-limited saw chord C4 E4 G4 B4', sum(CHORD.map(m => blsaw(mtof(m), n, 0.2)))],
    ['three band-limited saws at C3, -8 / 0 / +8 cents', sum([-8, 0, 8].map(c => blsaw(mtof(48 + c / 100), n, 0.25)))],
  ];
  const sig = name => [...SMOOTH, ...LIMIT].find(s => s[0] === name)[1];
  const top = x => scores(x, SR).score.reduce((m, v) => Math.max(m, v), 0);
  console.log(`synthetic signals: ${kSynSeconds} s at ${SR} Hz; detector DEFAULTS ${JSON.stringify(DEFAULTS)} (RATIFIED, ADR-227; ADR-225 item 12); first judged sample ${warmup(SR)}`);
  let smoothMax = 0;
  for (const [name, x] of SMOOTH) {
    const res = scores(x, SR), ev = eventsOf(res, SR);
    const mx = res.score.reduce((m, v) => Math.max(m, v), 0); smoothMax = Math.max(smoothMax, mx);
    row(ev.length === 0, 'MUSTNOT', `${name}: ${ev.length} event(s)${ev.length ? ' at ' + ev.slice(0, 5).map(q => `${q.sample} (${q.score.toFixed(1)})`).join(', ') : ''}; largest score ${mx.toFixed(2)} (k ${K})`);
  }
  note('MUSTNOT', `largest score over the smooth synthetic set ${smoothMax.toFixed(2)} (k ${K})`);
  ['sine C4', 'band-limited saw C2', 'band-limited saw C6'].forEach((name, i) => {
    const x = sig(name), st = plantSet(x, 'step', 0.05, kSynPlants, kSeed + 10 + i);
    row(caughtAt(st, K) === kSynPlants, 'MUSTFIRE', `${name}: 0.05 x peak steps caught ${caughtAt(st, K)} of ${kSynPlants} (scores ${fmtSc(st)})`);
    const sp = plantSet(x, 'spike', 0.05, kSynPlants, kSeed + 20 + i), co = plantSet(x, 'corner', 0.05, kSynPlants, kSeed + 30 + i);
    note('PLANT', `${name}: 0.05 spike caught ${caughtAt(sp, K)} of ${kSynPlants} (${fmtSc(sp)}); 0.05 corner (over ${kCornerLen} samples) caught ${caughtAt(co, K)} of ${kSynPlants} (${fmtSc(co)})`);
  });
  LIMIT.forEach(([name, x], i) => {
    const st = plantSet(x, 'step', 0.05, kSynPlants, kSeed + 50 + i), st2 = plantSet(x, 'step', 0.2, kSynPlants, kSeed + 60 + i);
    note('LIMIT', `${name} (NOT judged; header): by itself scores up to ${top(x).toFixed(1)}; 0.05 steps caught ${caughtAt(st, K)} of ${kSynPlants} (scores ${fmtSc(st)}), 0.2 steps ${caughtAt(st2, K)} of ${kSynPlants}`);
  });
  const c2 = sig('band-limited saw C2');
  for (const [what, p] of [['the pitch stage off (ltp false)', { ltp: false }]]) {
    const ev = detectClicks(c2, SR, p);
    row(ev.length > 0, 'STAGE', `band-limited saw C2, clean, with ${what}: ${ev.length} event(s) — must read at least 1 (the stage is load-bearing)`);
  }
  const pk = peakOf(c2), ats = positions(n, 3, kSeed + 40);
  let lv = c2; [0.02, 0.05, 0.2].forEach((s, i) => { lv = plant(lv, ats[i], 'step', s * pk); });
  levelRow(row, 'LEVEL', 'band-limited saw C2 with steps of 0.02, 0.05 and 0.2 x peak', lv);
  let threw = false;
  try { const bad = Float64Array.from(c2); bad[40000] = NaN; detectClicks(bad, SR); } catch { threw = true; }
  row(threw, 'NONFINITE', 'a NaN in the input throws (a NaN render must never read as clean)');
  for (const [name, i] of [['band-limited saw C2', 1], ['band-limited saw C6', 2]]) {
    const x = sig(name), px = peakOf(x), unit = x.map(v => v / px), oats = positions(n, kSynPlants, kSeed + 10 + i);
    note('OLD', `the isolated-jump detector (B461) on the ${name} at peak 1, the same 0.05 steps as MUSTFIRE: caught ${oldCatches(unit, oats, 0.05)} of ${kSynPlants}`);
  }
}

export async function main(argv) {
  let red = 0;
  const row = (ok, tag, text) => { console.log(`${ok ? 'PASS' : 'FAIL'}  ${tag.padEnd(9)} ${text}`); if (!ok) red++; };
  const note = (tag, text) => console.log(`NOTE  ${tag.padEnd(9)} ${text}`);
  if (argv.includes('--synthetic')) synthetic(row, note);
  else throw new Error('usage: --synthetic');
  console.log(`click_detector_check: ${red ? 'RED' : 'GREEN'} (${red} row(s) failed; built signals only, no engine; k ${K} and every number RATIFIED (ADR-227), ADR-225 item 12)`);
  return red ? 1 : 0;
}

if (process.argv[1] && import.meta.url === pathToFileURL(realpathSync(process.argv[1])).href) {
  main(process.argv.slice(2)).then(c => { process.exitCode = c; }, e => {
    console.error(String(e && e.stack || e));
    console.log(`click_detector_check: RED (the run broke: ${String(e && e.message || e).split('\n')[0]})`);
    process.exitCode = 2;
  });
}
