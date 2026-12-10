#!/usr/bin/env node
// fx_chain_check.mjs: the job demo's FX chain, driven headless (GUI-78). Runs the same HORDE_FX the worklet runs, on
// the binaries build.py wrote, and checks, per slot:
//   - the CONTROL first: every slot off passes the input through bit for bit (a check that can read zero);
//   - each slot alone, switched on with a setting that must be heard, changes the signal (RMS of the difference
//     above -60 dB re the input) and stays finite and below +12 dBFS peak;
//   - every key the demo's pages write is one the module accepts (set() returns true), so a renamed key goes red here
//     instead of silently doing nothing in the page.
// UNWIRED: it needs the binaries build.py compiles from the siblings' trees (em++ and their sources), which stay
//   out of horde's tree (GUI-78 ruling 4), so ./verify cannot run it; build.py's users run it after a build.
// Exit 0 when all pass. Run after build.py:  node docs/design/demo/fx_chain_check.mjs
import { homedir } from 'node:os';
import { readFileSync, readdirSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { createRequire } from 'node:module';

const here = dirname(fileURLToPath(import.meta.url));
const require = createRequire(import.meta.url);
const HORDE_FX = require(join(here, 'fx-chain.js'));
const build = process.argv[2] || process.env.HORDE_DEMO_OUT || join(homedir(), '.cache', 'horde-demo');
const mods = {};
for (const f of readdirSync(join(build, 'wasm'))) mods[f.replace('.wasm', '')] = new WebAssembly.Module(readFileSync(join(build, 'wasm', f)));
const ENGINE_FACTORY = new Function(readFileSync(join(build, 'sluice-engine.js'), 'utf8') + '\nreturn ENGINE_FACTORY;')();
const sluicePresets = JSON.parse(readFileSync(join(build, 'sluice-presets.json'), 'utf8'));

const SR = 48000, N = SR, FX = HORDE_FX();
// A bright, moving test signal: two detuned saws and a decaying pluck every quarter second, so a dynamics or time
// module has something to grab.
function source() {
  const L = new Float32Array(N), R = new Float32Array(N);
  let a = 0, b = 0;
  for (let i = 0; i < N; i++) {
    a = (a + 110 / SR) % 1; b = (b + 110.7 / SR) % 1;
    const env = Math.exp(-((i % (SR / 4)) / SR) * 12);
    L[i] = 0.35 * env * (2 * a - 1); R[i] = 0.35 * env * (2 * b - 1);
  }
  return [L, R];
}
const [inL, inR] = source();
function run(setup) {
  const chain = FX.makeChain(mods, ENGINE_FACTORY, SR, m => fails.push('latched: ' + JSON.stringify(m)));
  const bad = setup(chain) || [];
  const L = inL.slice(), R = inR.slice(), bl = new Float32Array(FX.B), br = new Float32Array(FX.B);
  for (let o = 0; o < N; o += FX.B) {
    const n = Math.min(FX.B, N - o);
    bl.set(L.subarray(o, o + n)); br.set(R.subarray(o, o + n));
    chain.process(bl, br, n);
    L.set(bl.subarray(0, n), o); R.set(br.subarray(0, n), o);
  }
  return { L, R, bad };
}
const db = x => 20 * Math.log10(Math.max(x, 1e-12));
const rms = a => Math.sqrt(a.reduce((s, x) => s + x * x, 0) / a.length);
const fails = [], lines = [];

// The CONTROL: all off.
{ const r = run(() => []); let same = true; for (let i = 0; i < N; i++) if (r.L[i] !== inL[i] || r.R[i] !== inR[i]) { same = false; break; }
  (same ? lines : fails).push('all slots off: output ' + (same ? 'is' : 'is NOT') + ' the input bit for bit'); }

// Each slot alone, with settings that must be audible. These are the demo pages' keys too.
const SETUPS = {
  shriek: { 's1.on': 1, 's1.drive': 24, wet: 1 },
  mangle: { 'mangle.mode': 4, 'mangle.poverty': 0.9, 'mangle.character': 0.75, 'mangle.mix': 1 },
  drive: { 'drive.curve': 1, 'drive.amount': 18, 'drive.mix': 1 },
  filter: { mode: 0, cutoff: 400, resonance: 0.6, morph: 0 },
  eq: { 'eq.b3.on': 1, 'eq.b3.type': 2, 'eq.b3.freq': 2000, 'eq.b3.gain': 12, 'eq.b3.q': 1 },
  comp: { 'comp.thr': -36, 'comp.ratio': 8, 'comp.makeup': 0 },
  echo: { mix: 50, 'time.mode': 0, 'time.ms': 125, 'fb.amount': 50 },
  sluice: null,
  scape: { 'verb.mix': 0.5, 'verb.decay': 3 },
};
const rin = rms(inL);
for (const id of Object.keys(SETUPS)) {
  const r = run(chain => {
    const bad = [];
    if (id === 'sluice') chain.patch('sluice', sluicePresets[0].patch);
    else for (const [k, v] of Object.entries(SETUPS[id])) if (!chain.set(id, k, v)) bad.push(k);
    chain.on(id, true);
    return bad;
  });
  const d = new Float32Array(N); let peak = 0, finite = true;
  for (let i = 0; i < N; i++) { d[i] = r.L[i] - inL[i]; peak = Math.max(peak, Math.abs(r.L[i]), Math.abs(r.R[i])); if (!isFinite(r.L[i]) || !isFinite(r.R[i])) finite = false; }
  const diff = db(rms(d) / rin), name = FX.SLOTS.find(s => s.id === id).name;
  const ok = finite && diff > -60 && db(peak) < 12 && !r.bad.length;
  const line = `${name.padEnd(11)} change ${diff.toFixed(1).padStart(6)} dB re input, peak ${db(peak).toFixed(1).padStart(5)} dBFS` +
    (finite ? '' : ', NON-FINITE') + (r.bad.length ? ', refused keys: ' + r.bad.join(' ') : '') +
    (id === 'sluice' ? ` (preset "${sluicePresets[0].name}")` : '');
  (ok ? lines : fails).push(line);
}
// THE TAP (GUI-78 A3), for the modules' screens: watching never changes the audio, the rings hold the last 1024 samples in time
// order (mono, ½(L+R)), the peaks restart after each read, an off slot passes its input through, and an unwatched slot has no tap.
{
  const setup = chain => { chain.set('comp', 'comp.thr', -30); chain.on('comp', true); };
  const plain = run(chain => { setup(chain); });
  let taps = null;
  const watched = run(chain => { setup(chain); chain.watch(['comp', 'scape']); taps = chain; });
  let same = true; for (let i = 0; i < N; i++) if (plain.L[i] !== watched.L[i] || plain.R[i] !== watched.R[i]) { same = false; break; }
  const t = taps.taps(), comp = t.find(x => x.id === 'comp'), scape = t.find(x => x.id === 'scape');
  const mono = (L, R, i) => Math.fround(0.5 * (L[i] + R[i]));
  let inOrder = true, outOrder = true;
  for (let j = 0; j < 1024; j++) { const i = N - 1024 + j;
    if (Math.abs(comp.in[j] - mono(inL, inR, i)) > 1e-6) inOrder = false;
    if (Math.abs(comp.out[j] - mono(watched.L, watched.R, i)) > 1e-6) outOrder = false; }
  let pass = true; for (let j = 0; j < 1024; j++) if (scape.in[j] !== scape.out[j]) pass = false;
  const again = taps.taps(), restart = again.every(x => x.inPeak === 0 && x.outPeak === 0);
  const ok = same && inOrder && outOrder && pass && restart && t.length === 2 && !t.some(x => x.id === 'shriek') &&
    comp.inPeak > 0 && comp.meters && typeof comp.meters.gr === 'number' && scape.meters && typeof scape.meters.inPeak === 'number' && !scape.on;
  (ok ? lines : fails).push(`tap        audio unchanged ${same}, rings in time order ${inOrder && outOrder}, off slot passes through ${pass}, ` +
    `peaks restart ${restart}, ${t.length} watched, Bulwark gr ${comp.meters ? comp.meters.gr.toFixed(2) : '?'} dB`);
}
for (const l of lines) console.log('ok   ' + l);
for (const l of fails) console.log('FAIL ' + l);
console.log(fails.length ? `fx_chain_check: ${fails.length} failed` : `fx_chain_check: all ${lines.length} passed`);
process.exit(fails.length ? 1 : 0);
