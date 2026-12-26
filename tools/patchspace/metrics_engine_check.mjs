/*
 * metrics_engine_check.mjs — the rows of the patch-space metrics gate that run the composed engine
 * (through gauntlet.mjs measure() and space.mjs) or judge gauntlet.mjs's own classification.
 * WIRED: ./verify fast.
 *
 * GOES WITH h2/ (B761, ADR-437): its subjects are the retiring engine and gauntlet. The metrics
 * themselves are proven on constructed signals in metrics_check.mjs, which stays.
 *
 * ENGINE controls (docs/design/scalpel-horde-engine.js via gauntlet.mjs measure()):
 *   E1 must-read-zero: blades off, one member, sine base — a pure sine through the whole
 *      engine: aliasDb -120, roughness ~0, rootPresence 1, no clicks.
 *   E2 aliasing must-read-HIGHER: a hard sync saw blade at E5, band-limit off and no
 *      oversampling (aa 0, os 1) against the same patch clean (aa 1, os 2).
 *   E3 CPU must-read-HIGHER: nine members and two blades at 2x oversampling against one
 *      member, no blades, 1x — min of three timings each; the ratio is asserted (>= 2),
 *      never an absolute time (CPU is noisy; CI machines differ).
 * B360 ROWS (2026-09-29; the human: "I think noisy and rough should just label; some patches want
 * noisy or rough"), gauntlet.mjs's own classification (failures()/incoherence()/labels()) on
 * constructed records, not rendered patches:
 *   G1   a noisy-but-otherwise-clean record is healthy (failures and incoherence both empty) and
 *        carries the noisy label. G2 an aliased record still fails (aliasing was not moved).
 *        G1c CONTROL: a planted pre-B360 failures() that still gates noise DOES flag G1's record —
 *        the "healthy" assertion is not vacuous.
 * By hand: node tools/patchspace/metrics_engine_check.mjs (exit 1 on any red row).
 */
import * as M from './metrics.mjs';
import { measure, failures, incoherence, labels, THRESH } from './gauntlet.mjs';
import { loadSpace, render, SR as ESR } from './space.mjs';

let red = 0;
const row = (ok, id, text) => { console.log(`${ok ? 'PASS' : 'FAIL'}  ${id.padEnd(4)} ${text}`); if (!ok) red++; };
const f4 = x => (Number.isFinite(x) ? +x.toPrecision(4) : x);

/* ---- engine controls */
const D = loadSpace().defaults;
{
  const zero = Object.assign({}, D, { b1on: 0, b2on: 0, N: 1, base: 0, detune: 0, K: 0 });
  const m = measure(zero, 1);
  row(m.aliasDb === -120 && m.roughness < 1e-3 && m.rootPresence > 0.999 && m.clicks === 0 && m.nonFiniteA === 0, 'E1',
    `engine must-read-zero (blades off, N 1, sine): aliasDb ${m.aliasDb}, roughness ${f4(m.roughness)}, rootPresence ${f4(m.rootPresence)}, clicks ${m.clicks}`);
}
{
  const sync = Object.assign({}, D, { b1on: 1, w: 0.5, mode: 0, hot: 2, k: 7.3, hard: 0, depth: 1, N: 1, detune: 0, K: 0, b2on: 0 });
  const raw = measure(Object.assign({}, sync, { aa: 0, os: 1 }), 1).aliasDb, clean = measure(Object.assign({}, sync, { aa: 1, os: 2 }), 1).aliasDb;
  row(raw > clean + 6, 'E2', `engine aliasing: hard sync saw blade raw (aa 0, os 1) ${f4(raw)} dB vs clean (aa 1, os 2) ${f4(clean)} dB (raw must read >= 6 dB higher)`);
}
{
  const t = p => { let best = Infinity; for (let k = 0; k < 3; k++) best = Math.min(best, M.cpuFraction(render(p, { n: 12000, ev: [[0, 'on', 57, 0.8]] }, { seed: 1, timing: true, block: 512 }).timing, ESR)); return best; };
  const heavy = t(Object.assign({}, D, { N: 9, b2on: 1, os: 2, b1on: 1 })), light = t(Object.assign({}, D, { N: 1, b1on: 0, b2on: 0, os: 1 }));
  row(heavy / light >= 2, 'E3', `engine CPU: N 9 + two blades at 2x ${(100 * heavy).toFixed(1)}% vs N 1, no blades, 1x ${(100 * light).toFixed(1)}% of real time per voice — ratio ${f4(heavy / light)} (must be >= 2; min of 3 timings, noisy by nature)`);
}

/* ---- B360 (2026-09-29, human: "I think noisy and rough should just label; some patches want
   noisy or rough"): noiseDb and roughness LABEL a gauntlet.mjs record (labels()) and no longer
   push into failures() or incoherence(). aliasConvDb (failures()) and rootPresence (incoherence())
   are unmoved. Constructed records, not rendered patches: failures()/incoherence()/labels() are
   pure functions of the measured fields, so this tests gauntlet.mjs's own classification, not the
   DSP (that is E1-E3 above and metrics_check.mjs's X rows). */
{
  const clean = { nonFiniteA: 0, nonFiniteB: 0, nonFiniteC: 0, silent: false, cpuVoiceNorm: 0.01, aliasConvDb: -120,
    clicks: 0, dcRatio: 0, rootPresence: 0.9, noiseDb: -10, roughness: 0.01 };
  const g1fail = failures(clean), g1inco = incoherence(clean), g1lab = labels(clean);
  row(g1fail.length === 0 && g1inco.length === 0 && g1lab.length === 1 && g1lab[0] === 'noisy', 'G1',
    `gauntlet classification: a noisy-but-otherwise-clean record (noiseDb ${clean.noiseDb} > THRESH ${THRESH.noiseDb}) is healthy (failures ${JSON.stringify(g1fail)}, incoherence ${JSON.stringify(g1inco)}) and carries the noisy label (${JSON.stringify(g1lab)})`);
  const aliased = Object.assign({}, clean, { aliasConvDb: -10, noiseDb: -90 });
  const g2fail = failures(aliased);
  row(g2fail.length === 1 && g2fail[0] === 'alias', 'G2',
    `gauntlet classification: an aliased record (aliasConvDb ${aliased.aliasConvDb} > THRESH ${THRESH.aliasConvDb}) still fails (${JSON.stringify(g2fail)})`);
  /* CONTROL: a planted pre-B360 failures() (noise still gates) must flag this same noisy-but-clean
     record — proving G1's "healthy" assertion is not vacuous, and that a regression back to gating
     noise (redenning P4's yield again) would be caught here first. */
  const preB360Failures = r => failures(r).concat(r.noiseDb !== null && r.noiseDb !== undefined && r.noiseDb > THRESH.noiseDb ? ['noisy'] : []);
  const planted = preB360Failures(clean);
  row(planted.includes('noisy'), 'G1c',
    `CONTROL: a planted pre-B360 failures() that still pushes 'noisy' DOES flag the same noisy-but-clean record (${JSON.stringify(planted)}) — the G1 assertion discriminates, it does not pass vacuously`);
}
console.log(`metrics_engine_check: ${red ? red + ' RED' : 'GREEN'} — 3 engine controls + 3 B360 gauntlet-classification rows (noisy-but-clean is healthy and labelled, aliased still fails, a planted pre-B360 control)`);
process.exit(red ? 1 : 0);
