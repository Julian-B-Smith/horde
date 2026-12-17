#!/usr/bin/env node
// voice_check.mjs: the job demo's voicing and glide (GUI-92, wt_voice.py), driven headless with no sound. Evals the voice
// worklet string the build wrote (wt-engine.js) with sources_check.mjs's shim (no Weir, a plain sine table) and reads each
// voice's pitch (vNote, what the oscillators play) and state block by block. Checks:
//   - the CONTROL first: poly with the glide off is bit-identical to the engine built WITHOUT wt_voice.patch (a scratch
//     build), on a phrase of overlapping notes, and that output is not silent;
//   - mono and legato play one voice; releasing the sounding key returns to the key still held; mono restarts the envelope
//     on every note and legato does not while a key is held; releasing the last key releases the voice;
//   - each law's trajectory against glide_core.h's own numbers: constant rate at 24 st/s, constant time arriving in 120 ms
//     whatever the interval, lag at 63 % after one time constant, the spring overshooting the target and settling on it, and
//     the spring at damping 1 NOT overshooting (the must-read-zero control);
//   - quantize: chromatic emits whole semitones only; scale (C major) emits only scale notes plus the target's own class;
//   - glide from: held glides only while another key is down; ringing while a note still sounds and not after silence;
//     always after silence too;
//   - poly glide: each voice of a new chord starts at the nearest note of the chord before;
//   - two runs are bit-identical, and all output is finite.
// UNWIRED: it needs the built wt-engine.js (build.py cuts it from the wavetable lab), as sources_check.mjs does; build.py's
//   users run it after a build.  Run:  node docs/design/demo/voice_check.mjs [build folder]
import { homedir, tmpdir } from 'node:os';
import { readFileSync, mkdtempSync, rmSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { execFileSync } from 'node:child_process';

const here = dirname(fileURLToPath(import.meta.url));
const build = process.argv[2] || process.env.HORDE_DEMO_OUT || join(homedir(), '.cache', 'horde-demo');
const SR = 48000, BS = 128;

// the shim and the table: sources_check.mjs's, unchanged in substance
function workletOf(engineText) {
  const a = engineText.indexOf('const WORKLET_SRC = `') + 'const WORKLET_SRC = '.length;
  const b = engineText.indexOf('registerProcessor("horde-wt",WT);`;') + 'registerProcessor("horde-wt",WT);`'.length;
  return { pre: engineText.slice(engineText.indexOf('window.HordeWT = (function () {') + 'window.HordeWT = (function () {'.length, a - 'const WORKLET_SRC = '.length), lit: engineText.slice(a, b) };
}
function makeEngine(engineText) {
  const { pre, lit } = workletOf(engineText);
  const maker = new Function('window', 'document', 'performance', 'Worker', 'MessageChannel', 'URL', 'Blob',
    pre + `\nconst SRCTEXT = ${lit};\nreturn { SRCTEXT, NP: NPS, NG: GLOB_NAMES.length, NR, NFP, SLOT, GLOB_NAMES };`);
  const stub = new Proxy(function () {}, { get: () => stub, apply: () => stub, construct: () => stub });
  return maker({}, stub, { now: () => 0 }, function () {}, function () {}, { createObjectURL: () => '' }, function () {});
}
function instantiate(info) {
  let Cls = null;
  const g = { AudioWorkletProcessor: class { constructor() { this.port = { postMessage() {}, onmessage: null }; } },
    registerProcessor: (n, c) => { Cls = c; }, sampleRate: SR, currentTime: 0 };
  new Function(...Object.keys(g), info.SRCTEXT)(...Object.values(g));
  return Cls;
}
function layoutOf(info) {
  if (!layoutOf.cache) {
    const probe = info.SRCTEXT.replace('class WT extends AudioWorkletProcessor{', 'globalThis.__LAY=LAY[0];globalThis.__G=L.G;class WT extends AudioWorkletProcessor{');
    const g = { AudioWorkletProcessor: class {}, registerProcessor() {}, sampleRate: SR, currentTime: 0 };
    new Function(...Object.keys(g), probe)(...Object.values(g));
    layoutOf.cache = { ...globalThis.__LAY, G: globalThis.__G };
  }
  return layoutOf.cache;
}

const eng = readFileSync(join(build, 'wt-engine.js'), 'utf8');
const scratch = mkdtempSync(join(tmpdir(), 'voice-check-'));
execFileSync('python3', ['-I', '-c',
  'import sys; sys.path.insert(0, sys.argv[1]); import build, wt_voice; wt_voice.patch = lambda t: t; build.OUT = build.Path(sys.argv[2]); build.extract_wt()',
  here, scratch], { env: { ...process.env, HORDE_DEMO_OUT: scratch }, stdio: ['ignore', 'ignore', 'inherit'] });
const engOld = readFileSync(join(scratch, 'wt-engine.js'), 'utf8');
rmSync(scratch, { recursive: true });
const INFO = makeEngine(eng), INFO_OLD = makeEngine(engOld);
if (INFO.SRCTEXT === INFO_OLD.SRCTEXT) { console.error('FAIL: the built worklet equals the one without wt_voice: the patch is not applied'); process.exit(1); }

// GLIDE_KEYS' order (wt_voice.py): mode, law, time, rate, lag, spring, damping, distance, from, quantize, hysteresis, stepTime, root
const G0 = { mode: 0, law: 0, time: 120, rate: 24, lag: 60, spring: 4, damping: 0.6, distance: 1, from: 2, quantize: 0, hyst: 8, step: 0, root: 0 };
const MAJOR = [1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1];
const gv = g => [g.mode, g.law, g.time, g.rate, g.lag, g.spring, g.damping, g.distance, g.from, g.quantize, g.hyst, g.step, g.root];

// A voice processor with one sine table on oscillator 1; `glide` null sends no glide message (the unpatched engine has none)
function voice(info, glide) {
  const Cls = instantiate(info), p = new Cls({ processorOptions: {} });
  const { NP, NG, NR, NFP, SLOT, GLOB_NAMES } = info;
  const osca = new Float64Array(2 * NP), glob = new Float64Array(NG), G = n => GLOB_NAMES.indexOf(n);
  for (let o = 0; o < 2; o++) { const b = o * NP; osca[b + SLOT.LVL] = 1; osca[b + SLOT.UNI] = 1; osca[b + SLOT.SYNC] = 1; osca[b + SLOT.FMR] = 1; osca[b + SLOT.FMHZ] = 100; osca[b + SLOT.SEED] = 7; }
  osca[SLOT.ON] = 1;
  Object.entries({ A1: 0.002, D1: 0.3, S1: 0.8, R1: 0.2, A2: 0.01, D2: 0.3, S2: 0.5, R2: 0.3, OUT: 1, POLY: 8, XF: 64, OSX: 1 }).forEach(([n, v]) => { glob[G(n)] = v; });
  const msg = d => p.port.onmessage({ data: d });
  msg({ type: 'params', osc: osca, glob, rs: new Array(NR).fill(0), rd: new Array(NR).fill(-1), rk: new Array(NR).fill(0), filt: new Array(NFP).fill(0) });
  const lay = layoutOf(info), buf = new Float32Array(lay.stride);
  for (let k = 0; k < lay.N.length; k++) for (let i = -lay.G; i < lay.N[k] + lay.G; i++) buf[lay.off[k] + lay.G + i] = Math.sin(2 * Math.PI * i / lay.N[k]);
  p.onSet(0, { type: 'set', buf, nF: 1, sp: 0 });
  if (glide) msg({ type: 'glide', v: gv(glide), mask: glide.mask || MAJOR });
  const out = [new Float32Array(BS), new Float32Array(BS)], L = [], R = [];
  return {
    p, on: (id, note) => msg({ type: 'on', id, note, vel: 1 }), off: id => msg({ type: 'off', id }),
    // run `sec` seconds; f(block index) is called after each block (read pitches there)
    run(sec, f) { const nb = Math.round(sec * SR / BS); for (let i = 0; i < nb; i++) { p.process([], [out]); L.push(...out[0]); R.push(...out[1]); if (f) f(i); } },
    L, R, active: () => [...p.vAct].reduce((a, b) => a + b, 0),
  };
}

let fails = 0;
const check = (name, ok, detail = '') => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${name}${detail ? '  (' + detail + ')' : ''}`); if (!ok) fails++; };
const same = (a, b) => a.length === b.length && a.every((x, i) => Object.is(x, b[i]));
const rms = a => Math.sqrt(a.reduce((s, x) => s + x * x, 0) / a.length);
const T = sec => Math.round(sec * SR / BS);   // blocks

// 1. control: poly, glide off, bit-identical to the engine without wt_voice on a phrase of overlapping notes
function phrase(v) { v.on(1, 60); v.run(0.1); v.on(2, 64); v.run(0.1); v.off(1); v.on(3, 67); v.run(0.2); v.off(2); v.off(3); v.run(0.3); }
const a = voice(INFO_OLD, null), b = voice(INFO, G0); phrase(a); phrase(b);
check('control: poly with glide off is bit-identical to the engine without wt_voice', same(a.L, b.L) && same(a.R, b.R));
check('control: the phrase sounds (the control can read non-zero)', rms(a.L) > 0.01, 'rms ' + rms(a.L).toFixed(4));

// 2. mono and legato
{ const v = voice(INFO, { ...G0, mode: 1 }); v.on(1, 60); v.run(0.1); v.on(2, 67); v.run(0.05);
  check('mono: two keys held play one voice, at the newer key', v.active() === 1 && v.p.vNote[0] === 67, `active ${v.active()}, pitch ${v.p.vNote[0]}`);
  v.off(2); v.run(0.05);
  check('mono: releasing the sounding key returns to the key still held', v.p.vNote[0] === 60 && v.p.vGate[0] === 1, `pitch ${v.p.vNote[0]}`);
  v.off(1); v.run(0.02);
  check('mono: releasing the last key releases the voice', v.p.vGate[0] === 0); }
{ // the envelope (attack 2 ms to 1, decay to sustain 0.8): settled at sustain, a second note while the first is held. Mono
  // restarts the attack from where it is, so the level rises above the sustain again; legato leaves it at the sustain.
  const peak = mode => { const v = voice(INFO, { ...G0, mode }); v.on(1, 60); v.run(1.5); const s0 = v.p.vEnv[0]; let mx = 0;
    v.on(2, 64); v.run(0.05, () => { mx = Math.max(mx, v.p.vEnv[0]); }); return [s0, mx]; };
  const m = peak(1), l = peak(2);
  check('mono restarts the envelope on a held-over note; legato does not', m[1] > m[0] + 0.1 && l[1] <= l[0] + 1e-9,
    `level before, peak after: mono ${m.map(x => x.toFixed(3))}, legato ${l.map(x => x.toFixed(3))}`); }

// 3. the laws, in mono, gliding from 60 to 72 ("always"), the pitch read after each block
function traj(g, from = 60, to = 72, sec = 1.5) {
  const v = voice(INFO, { ...G0, mode: 1, from: 2, ...g }), pts = [];
  v.on(1, from); v.run(0.2); v.off(1); v.on(2, to); v.run(sec, i => pts.push(v.p.vNote[0])); return pts;
}
const at = (pts, sec) => pts[Math.max(0, T(sec) - 1)];
const arrive = (pts, to, tol = 0.01) => { for (let i = 0; i < pts.length; i++) if (Math.abs(pts[i] - to) < tol && pts.slice(i).every(p => Math.abs(p - to) < tol)) return (i + 1) * BS / SR; return Infinity; };
{ const p = traj({ law: 2 }); check('constant rate: 24 st/s (half way, 6 st, at 0.25 s; there at 0.5 s)', Math.abs(at(p, 0.25) - 66) < 0.15 && Math.abs(arrive(p, 72) - 0.5) < 0.02, `0.25 s: ${at(p, 0.25).toFixed(3)}, arrives ${arrive(p, 72).toFixed(3)} s`); }
{ const p12 = traj({ law: 1 }), p2 = traj({ law: 1 }, 60, 62);
  check('constant time: 120 ms for 12 semitones and for 2', Math.abs(arrive(p12, 72) - 0.12) < 0.01 && Math.abs(arrive(p2, 62) - 0.12) < 0.01, `${arrive(p12, 72).toFixed(3)} s, ${arrive(p2, 62).toFixed(3)} s`); }
{ const p = traj({ law: 3 }); const x = at(p, 0.06); check('lag: 63 % of the way after one time constant (60 ms)', Math.abs((x - 60) / 12 - 0.632) < 0.03, `${((x - 60) / 12 * 100).toFixed(1)} %`); }
{ const p = traj({ law: 4 }), mx = Math.max(...p);
  check('spring: overshoots the target', mx > 72.5, 'peak ' + mx.toFixed(3));
  check('spring: settles on the target', Math.abs(p[p.length - 1] - 72) < 0.01, 'at 1.5 s ' + p[p.length - 1].toFixed(4));
  const c = traj({ law: 4, damping: 1 }); check('control: spring at damping 1 does not overshoot', Math.max(...c) <= 72 + 1e-9, 'peak ' + Math.max(...c).toFixed(4)); }

// 4. quantize
{ const p = traj({ law: 2, quantize: 1 }); check('quantize chromatic: whole semitones only, and every one of them passed', p.every(Number.isInteger) && new Set(p).size >= 12, 'distinct ' + [...new Set(p)].join(' ')); }
{ const p = traj({ law: 2, quantize: 2 }, 60, 73);
  const cls = [...new Set(p.map(x => ((x % 12) + 12) % 12))].sort((x, y) => x - y);
  check('quantize scale (C major): scale notes plus the target (C♯) only', cls.every(c => MAJOR[c] || c === 1) && cls.includes(1) && cls.includes(2), 'classes ' + cls.join(' ')); }
{ const p = traj({ law: 4, damping: 0.3, quantize: 1 }); check('spring + quantize: the overshoot lands on the grid', p.every(Number.isInteger) && Math.max(...p) > 72, 'peak ' + Math.max(...p)); }

// 5. glide from, in poly: the second voice's pitch one block after its note-on
function second(from, gap, holdFirst) {
  const v = voice(INFO, { ...G0, law: 2, from }); v.on(1, 60); v.run(0.3); if (!holdFirst) v.off(1); v.run(gap);
  v.on(2, 72); v.run(BS / SR); const i = [...v.p.vId].indexOf(2); return v.p.vNote[i];
}
check('from held: glides while another key is down', second(0, 0, true) < 72, second(0, 0, true).toFixed(3));
check('from held: no glide once the key is up', second(0, 0.01, false) === 72);
check('from ringing: glides while the last note rings (10 ms into its release)', second(1, 0.01, false) < 72, second(1, 0.01, false).toFixed(3));
check('from ringing: no glide after silence (2 s)', second(1, 2, false) === 72);
check('from always: glides after silence too', second(2, 2, false) < 72, second(2, 2, false).toFixed(3));

// 6. poly glide: a chord's voices start at the nearest note of the chord before (60 64 67, then 61 65 69: from 60, 64, 67)
{ const v = voice(INFO, { ...G0, law: 2, from: 2, rate: 0.5 }); [60, 64, 67].forEach((n, i) => v.on(i + 1, n)); v.run(0.3); [1, 2, 3].forEach(id => v.off(id));
  v.run(0.05); [61, 65, 69].forEach((n, i) => v.on(i + 11, n)); v.run(BS / SR);
  const got = [11, 12, 13].map(id => v.p.vNote[[...v.p.vId].indexOf(id)]);
  check('poly glide: each voice from its nearest predecessor', got.every((x, i) => Math.abs(x - [60, 64, 67][i]) < 0.01), got.map(x => x.toFixed(3)).join(' ')); }

// 7. determinism and finiteness
{ const r = () => { const v = voice(INFO, { ...G0, mode: 1, law: 4, quantize: 2, step: 40 }); v.on(1, 48); v.run(0.2); v.on(2, 79); v.run(0.5); v.off(2); v.run(0.4); return v; };
  const x = r(), y = r(); check('two runs are bit-identical (spring, scale, step time, mono)', same(x.L, y.L) && same(x.R, y.R));
  check('all output is finite', x.L.every(Number.isFinite) && x.R.every(Number.isFinite)); }
process.exit(fails ? 1 : 0);
