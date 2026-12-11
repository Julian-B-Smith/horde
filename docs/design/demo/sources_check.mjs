#!/usr/bin/env node
// sources_check.mjs: the job demo's Sub and Noise, driven headless (GUI-78). Evals the voice worklet string the build wrote
// (wt-engine.js, patched by wt_sources.py) with a shimmed AudioWorkletProcessor, no Weir, a plain sine table, and checks:
//   - the CONTROL first: with the sub and the noise off, the output is bit-identical to the UNPATCHED engine (the same
//     build with wt_sources.patch skipped, made in a scratch folder), and that output is not silent;
//   - the sub at octave -1 puts its fundamental at f0/2 (a DFT bin, on the sub alone: oscillators off);
//   - the noise is non-zero, and two runs are bit-identical (the determinism invariant);
//   - every sub and noise row the pages draw changes the output when moved (a row that changes nothing is a dead control),
//     each judged where it is live (the page's own live-when);
//   - all output is finite, with everything on.
// UNWIRED: it needs the built wt-engine.js (build.py cuts it from the wavetable lab and runs python3), the same reason
//   fx_chain_check.mjs is not in ./verify; build.py's users run it after a build.
// Exit 0 when all pass. Run after build.py:  node docs/design/demo/sources_check.mjs
import { homedir, tmpdir } from 'node:os';
import { readFileSync, mkdtempSync, rmSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { execFileSync } from 'node:child_process';

const here = dirname(fileURLToPath(import.meta.url));
const build = process.argv[2] || process.env.HORDE_DEMO_OUT || join(homedir(), '.cache', 'horde-demo');
const SR = 48000, BS = 128;

// the processor string: WORKLET_SRC is a template literal inside the built file; pull its source and evaluate it as JS
function workletOf(engineText) {
  const a = engineText.indexOf('const WORKLET_SRC = `') + 'const WORKLET_SRC = '.length;
  const b = engineText.indexOf('registerProcessor("horde-wt",WT);`;') + 'registerProcessor("horde-wt",WT);`'.length;
  const lit = engineText.slice(a, b);
  // its interpolations name the lab's own constants (NR, SLOT_NAMES, ...), so the literal is evaluated after the lab's code
  // above it (the engine file is an IIFE; its first lines up to the literal are that code)
  return { pre: engineText.slice(engineText.indexOf('window.HordeWT = (function () {') + 'window.HordeWT = (function () {'.length, a - 'const WORKLET_SRC = '.length), lit };
}
function makeEngine(engineText) {
  const { pre, lit } = workletOf(engineText);
  const maker = new Function('window', 'document', 'performance', 'Worker', 'MessageChannel', 'URL', 'Blob',
    pre + `\nconst SRCTEXT = ${lit};\nreturn { SRCTEXT, NP: NPS, NG: GLOB_NAMES.length, NR, NFP, SLOT, GLOB_NAMES, SLOT_NAMES };`);
  const stub = new Proxy(function () {}, { get: () => stub, apply: () => stub, construct: () => stub });
  return maker({}, stub, { now: () => 0 }, function () {}, function () {}, { createObjectURL: () => '' }, function () {});
}

function instantiate(info) {
  let Cls = null;
  const globals = {
    AudioWorkletProcessor: class { constructor() { this.port = { postMessage() {}, onmessage: null }; } },
    registerProcessor: (n, c) => { Cls = c; }, sampleRate: SR, currentTime: 0,
  };
  new Function(...Object.keys(globals), info.SRCTEXT)(...Object.values(globals));
  return Cls;
}

const eng = readFileSync(join(build, 'wt-engine.js'), 'utf8');
// the unpatched build: the same engine with the patch skipped, written to a scratch folder
const scratch = mkdtempSync(join(tmpdir(), 'sources-check-'));
execFileSync('python3', ['-I', '-c',
  'import sys, os; sys.path.insert(0, sys.argv[1]); import build, wt_sources; wt_sources.patch = lambda t: t; build.OUT = build.Path(sys.argv[2]); build.extract_wt()',
  here, scratch], { env: { ...process.env, HORDE_DEMO_OUT: scratch }, stdio: ['ignore', 'ignore', 'inherit'] });
const engOld = readFileSync(join(scratch, 'wt-engine.js'), 'utf8');
rmSync(scratch, { recursive: true });

const INFO = makeEngine(eng), INFO_OLD = makeEngine(engOld);
if (INFO.SRCTEXT === INFO_OLD.SRCTEXT) { console.error('FAIL: the built worklet equals the unpatched one: the patch is not applied'); process.exit(1); }

// The source values in wt_sources.py's SOURCE_KEYS order: [gain, wave, octave, width, softness, hA, aA, pA, hB, aB, pB, pan, env,
//   gain, type, density, rate, length, lfsrKT, colour, pitch, pan, env, then the sub's order, semitones, coarse, fine, startPhase,
//   keytrack, erode, drive, crunch, character, tone and the noise's resonator, feedback, whisper, vowel, wind, gust, filter, cutoff,
//   resonance, keytrack, spread]; stepped ones are option indices
const KEYS = ['mix.sub', 'sub.wave', 'sub.octave', 'sub.pulseWidth', 'sub.softness', 'sub.bumpHarmonic', 'sub.bumpAmount', 'sub.bumpPhase',
  'sub.bump2Harmonic', 'sub.bump2Amount', 'sub.bump2Phase', 'sub.pan', 'sub.env', 'mix.noise', 'noise.type', 'noise.density', 'noise.rate',
  'noise.length', 'noise.lfsrKeytrack', 'noise.colour', 'noise.pitch', 'noise.pan', 'noise.env',
  'sub.order', 'sub.semitones', 'sub.pitch', 'sub.fine', 'sub.startPhase', 'sub.keytrack', 'sub.erode', 'sub.drive', 'sub.crunch',
  'sub.character', 'sub.tone', 'noise.resonator', 'noise.feedback', 'noise.whisper', 'noise.vowel', 'noise.wind', 'noise.gust',
  'noise.filter', 'noise.cutoff', 'noise.resonance', 'noise.keytrack', 'noise.spread'];
const BASE = { 'mix.sub': 0, 'sub.wave': 0, 'sub.octave': 2, 'sub.pulseWidth': 0.5, 'sub.softness': 0.5, 'sub.bumpHarmonic': 1, 'sub.bumpAmount': 0.35,
  'sub.bumpPhase': -0.25, 'sub.bump2Harmonic': 3, 'sub.bump2Amount': 0.2, 'sub.bump2Phase': 0, 'sub.pan': 0, 'sub.env': 0, 'mix.noise': 0,
  'noise.type': 0, 'noise.density': 200, 'noise.rate': 4000, 'noise.length': 3, 'noise.lfsrKeytrack': 0, 'noise.colour': 1, 'noise.pitch': 0,
  'noise.pan': 0, 'noise.env': 0,
  // the new rows at their defaults (semitones is an option index: 12 is 0; keytrack 0 is on; tone 20 000 is the top of its range)
  'sub.order': 0, 'sub.semitones': 12, 'sub.pitch': 0, 'sub.fine': 0, 'sub.startPhase': 0, 'sub.keytrack': 0, 'sub.erode': 0, 'sub.drive': 0,
  'sub.crunch': 0, 'sub.character': 0, 'sub.tone': 20000, 'noise.resonator': 0, 'noise.feedback': 0.9, 'noise.whisper': 0, 'noise.vowel': 0,
  'noise.wind': 0, 'noise.gust': 0.4, 'noise.filter': 0, 'noise.cutoff': 8000, 'noise.resonance': 0.2, 'noise.keytrack': 0, 'noise.spread': 0 };
const vals = o => KEYS.map(k => o[k]);

// Run one second: a held note (MIDI 57, 220 Hz), the oscillators as given, the sources as given; returns the two channels
function render(info, { osc = true, src = BASE, note = 57, seconds = 1 } = {}) {
  const Cls = instantiate(info), p = new Cls({ processorOptions: {} });
  const { NP, NG, NR, NFP, SLOT, GLOB_NAMES } = info;
  const osca = new Float64Array(2 * NP), glob = new Float64Array(NG), G = n => GLOB_NAMES.indexOf(n);
  for (let o = 0; o < 2; o++) { const b = o * NP; osca[b + SLOT.LVL] = 1; osca[b + SLOT.UNI] = 1; osca[b + SLOT.SYNC] = 1; osca[b + SLOT.FMR] = 1; osca[b + SLOT.FMHZ] = 100; osca[b + SLOT.SEED] = 7; }
  osca[SLOT.ON] = osc ? 1 : 0;
  Object.entries({ A1: 0.002, D1: 0.3, S1: 0.8, R1: 0.2, A2: 0.01, D2: 0.3, S2: 0.5, R2: 0.3, OUT: 1, POLY: 8, XF: 64, OSX: 1 }).forEach(([n, v]) => { glob[G(n)] = v; });
  const msg = d => p.port.onmessage({ data: d });
  msg({ type: 'params', osc: osca, glob, rs: new Array(NR).fill(0), rd: new Array(NR).fill(-1), rk: new Array(NR).fill(0), filt: new Array(NFP).fill(0) });
  // one sine table for oscillator 1: every mip level holds one sine cycle (guards wrapped), so the oscillator sounds
  const lay = layoutOf(info);
  const buf = new Float32Array(lay.stride);
  for (let k = 0; k < lay.N.length; k++) for (let i = -lay.G; i < lay.N[k] + lay.G; i++) buf[lay.off[k] + lay.G + i] = Math.sin(2 * Math.PI * i / lay.N[k]);
  p.onSet(0, { type: 'set', buf, nF: 1, sp: 0 });
  msg({ type: 'src', v: vals(src) });
  msg({ type: 'on', id: 1, note, vel: 1 });
  const n = Math.round(seconds * SR / BS) * BS, L2 = new Float32Array(n), R2 = new Float32Array(n);
  const out = [new Float32Array(BS), new Float32Array(BS)];
  for (let i = 0; i < n; i += BS) { p.process([], [out]); L2.set(out[0], i); R2.set(out[1], i); }
  return { L: L2, R: R2 };
}
// the table layout the worklet reads: re-derived from the worklet's own makeLayout by evaluating a probe of its source
function layoutOf(info) {
  if (!layoutOf.cache) {
    const probe = info.SRCTEXT.replace('class WT extends AudioWorkletProcessor{', 'globalThis.__LAY=LAY[0];globalThis.__G=L.G;class WT extends AudioWorkletProcessor{');
    const g = { AudioWorkletProcessor: class {}, registerProcessor() {}, sampleRate: SR, currentTime: 0 };
    new Function(...Object.keys(g), probe)(...Object.values(g));
    layoutOf.cache = { ...globalThis.__LAY, G: globalThis.__G };
  }
  return layoutOf.cache;
}

const same = (a, b) => a.length === b.length && a.every((x, i) => Object.is(x, b[i]));
const rms = a => Math.sqrt(a.reduce((s, x) => s + x * x, 0) / a.length);
const diffRms = (a, b) => rms(a.map((x, i) => x - b[i]));
const finite = a => a.every(Number.isFinite);
let fails = 0;
const check = (name, ok, detail = '') => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${name}${detail ? '  (' + detail + ')' : ''}`); if (!ok) fails++; };

// 1. control: sources off == the unpatched engine, bit for bit, and the engine is not silent
const old = render(INFO_OLD), neu = render(INFO);
check('control: sources off is bit-identical to the unpatched engine', same(old.L, neu.L) && same(old.R, neu.R));
check('control: the oscillator sounds (the control can read non-zero)', rms(old.L) > 0.01, 'rms ' + rms(old.L).toFixed(4));

// 2. the sub at octave -1 sounds at f0/2 (oscillators off; MIDI 57 = 220 Hz, so 110 Hz): the DFT bin at 110 Hz beats 220 Hz
const dft = (a, f) => { let re = 0, im = 0; const w = 2 * Math.PI * f / SR; for (let i = 0; i < a.length; i++) { re += a[i] * Math.cos(w * i); im += a[i] * Math.sin(w * i); } return Math.hypot(re, im) / a.length; };
const sub = render(INFO, { osc: false, src: { ...BASE, 'mix.sub': 1, 'sub.wave': 0 } });
const seg = sub.L.subarray(SR / 2, SR / 2 + 24000);   // after the attack, a whole number of cycles of 110 Hz
check('sub, octave -1, sine: the fundamental is f0/2', dft(seg, 110) > 20 * dft(seg, 220) && dft(seg, 110) > 0.01, `110 Hz ${dft(seg, 110).toFixed(4)}, 220 Hz ${dft(seg, 220).toFixed(5)}`);
const zc = a => { let c = 0; for (let i = 1; i < a.length; i++) if (a[i - 1] < 0 && a[i] >= 0) c++; return c; };
check('sub: zero crossings agree (110 per second)', Math.abs(zc(seg) / 0.5 - 110) < 3, 'rising crossings/s ' + (zc(seg) / 0.5).toFixed(1));
const sub0 = render(INFO, { osc: false, src: { ...BASE, 'mix.sub': 1, 'sub.wave': 0, 'sub.octave': 3 } });
const seg0 = sub0.L.subarray(SR / 2, SR / 2 + 24000);
check('sub, octave 0: the fundamental is f0', dft(seg0, 220) > 20 * dft(seg0, 110), `220 Hz ${dft(seg0, 220).toFixed(4)}`);

// 3. the noise sounds, and two runs are bit-identical
const nz = { ...BASE, 'mix.noise': 1 };
const n1 = render(INFO, { osc: false, src: nz }), n2 = render(INFO, { osc: false, src: nz });
check('noise: non-zero', rms(n1.L) > 0.01, 'rms ' + rms(n1.L).toFixed(4));
check('noise: two runs are bit-identical', same(n1.L, n2.L) && same(n1.R, n2.R));

// 4. every row moves the output where it is live
const SUBON = { ...BASE, 'mix.sub': 1 }, NZON = { ...BASE, 'mix.noise': 1 };
const rows = [
  // [key, base, moved-to, extra setup]
  ['mix.sub', SUBON, { 'mix.sub': 0.3 }], ['sub.wave', SUBON, { 'sub.wave': 3 }], ['sub.octave', SUBON, { 'sub.octave': 1 }],
  ['sub.pulseWidth', { ...SUBON, 'sub.wave': 4 }, { 'sub.pulseWidth': 0.2 }], ['sub.softness', { ...SUBON, 'sub.wave': 6 }, { 'sub.softness': 0.9 }],
  ['sub.bumpHarmonic', { ...SUBON, 'sub.wave': 5 }, { 'sub.bumpHarmonic': 4 }], ['sub.bumpAmount', { ...SUBON, 'sub.wave': 5 }, { 'sub.bumpAmount': 0.55 }],
  ['sub.bumpPhase', { ...SUBON, 'sub.wave': 5 }, { 'sub.bumpPhase': 1 }], ['sub.bump2Harmonic', { ...SUBON, 'sub.wave': 5 }, { 'sub.bump2Harmonic': 6 }],
  ['sub.bump2Amount', { ...SUBON, 'sub.wave': 5 }, { 'sub.bump2Amount': 0.5 }], ['sub.bump2Phase', { ...SUBON, 'sub.wave': 5 }, { 'sub.bump2Phase': 1.5 }],
  ['sub.pan', SUBON, { 'sub.pan': 1 }], ['sub.env', SUBON, { 'sub.env': 1 }],
  ['mix.noise', NZON, { 'mix.noise': 0.3 }], ['noise.type', NZON, { 'noise.type': 3 }],
  ['noise.density', { ...NZON, 'noise.type': 1 }, { 'noise.density': 1500 }], ['noise.rate', { ...NZON, 'noise.type': 2 }, { 'noise.rate': 500 }],
  ['noise.length', { ...NZON, 'noise.type': 3 }, { 'noise.length': 0 }], ['noise.lfsrKeytrack', { ...NZON, 'noise.type': 3 }, { 'noise.lfsrKeytrack': 1 }],
  ['noise.colour', NZON, { 'noise.colour': -0.5 }], ['noise.pitch', { ...NZON, 'noise.type': 3 }, { 'noise.pitch': 12 }],
  ['noise.pan', NZON, { 'noise.pan': -1 }], ['noise.env', NZON, { 'noise.env': 1 }],
  // the rows added with SN-1, SN-3, SN-5, SN-9, SN-10, SN-12 and SN-14, each judged where the shell's live-when table says it is live
  ['sub.semitones', SUBON, { 'sub.semitones': 19 }], ['sub.pitch', SUBON, { 'sub.pitch': 7 }], ['sub.fine', SUBON, { 'sub.fine': 60 }],
  ['sub.startPhase', { ...SUBON, 'sub.wave': 3 }, { 'sub.startPhase': 0.5 }], ['sub.keytrack', SUBON, { 'sub.keytrack': 1 }],
  ['sub.tone', { ...SUBON, 'sub.wave': 3 }, { 'sub.tone': 200 }],
  ['sub.drive', { ...SUBON, 'sub.wave': 3 }, { 'sub.drive': 0.6 }], ['sub.crunch', { ...SUBON, 'sub.wave': 3 }, { 'sub.crunch': 0.8 }],
  ['sub.character', { ...SUBON, 'sub.wave': 3, 'sub.drive': 0.6 }, { 'sub.character': 1 }],
  ['sub.order', { ...SUBON, 'sub.wave': 3, 'sub.drive': 0.6, 'sub.tone': 400 }, { 'sub.order': 1 }],
  ['sub.erode', { ...SUBON, 'sub.wave': 3 }, { 'sub.erode': 0.7 }],
  ['noise.resonator', NZON, { 'noise.resonator': 1 }], ['noise.feedback', { ...NZON, 'noise.resonator': 1 }, { 'noise.feedback': 0.3 }],
  ['noise.whisper', NZON, { 'noise.whisper': 1 }], ['noise.vowel', { ...NZON, 'noise.whisper': 1 }, { 'noise.vowel': 0.75 }],
  ['noise.wind', NZON, { 'noise.wind': 1 }], ['noise.gust', { ...NZON, 'noise.wind': 1 }, { 'noise.gust': 1 }],
  ['noise.filter', NZON, { 'noise.filter': 1 }], ['noise.cutoff', { ...NZON, 'noise.filter': 1 }, { 'noise.cutoff': 500 }],
  ['noise.resonance', { ...NZON, 'noise.filter': 2 }, { 'noise.resonance': 0.9 }], ['noise.keytrack', { ...NZON, 'noise.filter': 1 }, { 'noise.keytrack': 1 }],
  ['noise.spread', NZON, { 'noise.spread': 1 }],
];
for (const [k, base, move] of rows) {
  const a = render(INFO, { osc: false, src: base, seconds: 0.5 }), b = render(INFO, { osc: false, src: { ...base, ...move }, seconds: 0.5 });
  const d = Math.max(diffRms(a.L, b.L), diffRms(a.R, b.R));
  check(`row ${k} changes the output`, d > 1e-4 * Math.max(rms(a.L), 1e-3), 'diff rms ' + d.toExponential(2));
}
// a row that must read zero: the sub's pulse width on a SINE changes nothing (the control for the checks above)
{ const a = render(INFO, { osc: false, src: SUBON, seconds: 0.5 }), b = render(INFO, { osc: false, src: { ...SUBON, 'sub.pulseWidth': 0.2 }, seconds: 0.5 });
  check('control: pulse width on a sine reads zero', same(a.L, b.L)); }

// 5. everything on, every shape: finite
let allFinite = true;
for (let w = 0; w < 7; w++) for (let t = 0; t < 4; t++) {
  const r = render(INFO, { src: { ...BASE, 'mix.sub': 1, 'mix.noise': 1, 'sub.wave': w, 'noise.type': t, 'noise.colour': t === 2 ? -1 : 0.2 }, seconds: 0.25, note: 100 });
  allFinite = allFinite && finite(r.L) && finite(r.R);
}
check('all output is finite (7 shapes x 4 noise types, osc on, high note)', allFinite);
process.exit(fails ? 1 : 0);
