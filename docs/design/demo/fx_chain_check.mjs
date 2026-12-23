#!/usr/bin/env node
// fx_chain_check.mjs: the job demo's FX chain, driven headless (GUI-78). Runs the same HORDE_FX the worklet runs, on
// the binaries build.py wrote, and checks, per slot:
//   - the CONTROL first: every slot off passes the input through bit for bit (a check that can read zero);
//   - each slot alone, switched on with a setting that must be heard, changes the signal (RMS of the difference
//     above -60 dB re the input) and stays finite and below +12 dBFS peak;
//   - every key the demo's pages write is one the module accepts (set() returns true), so a renamed key goes red here
//     instead of silently doing nothing in the page.
//   - FADE (GUI-94): each self-mixing slot takes the host's fade: none sent equals 1 bit for bit (control), 0 is dry, 0.25 is a
//     quarter of the way to wet, so GUI-82's Blend fade reaches Shriek, Mangle, Kiln Drive, Kiln EQ, Echo and Scape;
//   - GRAPH ROUTING (setGraph): a serial graph at level 1 equals setGraph(null) bit for bit (control first); two parallel
//     slots equal the sum of each alone; a level of 0.5 halves a path; a back edge runs, stays finite over 2 s and its first
//     block equals the graph without it; a non-finite feedback latches flags().fault; process() allocates no buffer.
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
// GRAPH ROUTING. Slots in rack order: shriek, mangle, drive, filter, eq, comp, echo, sluice, scape.
{
  const ORDER = FX.SLOTS.map(s => s.id), W = (u, v, level = 1) => ({ u, v, level });
  const serial = []; ORDER.forEach((id, i) => serial.push(W(i ? ORDER[i - 1] : 'in', id))); serial.push(W(ORDER[ORDER.length - 1], 'out'));
  const SERIAL_SETUP = chain => { for (const id of ['drive', 'filter', 'comp', 'echo']) { for (const [k, v] of Object.entries(SETUPS[id])) chain.set(id, k, v); chain.on(id, true); } };
  const go = (graph, extra = () => {}, secs = 1) => { let ch; const r = run(c => { ch = c; SERIAL_SETUP(c); extra(c); c.setGraph(graph); }); return { ...r, ch }; };
  const same = (a, b) => { for (let i = 0; i < N; i++) if (a.L[i] !== b.L[i] || a.R[i] !== b.R[i]) return false; return true; };
  const maxd = (a, b) => { let m = 0; for (let i = 0; i < N; i++) m = Math.max(m, Math.abs(a.L[i] - b.L[i]), Math.abs(a.R[i] - b.R[i])); return m; };
  const rec = (name, ok, extra = '') => (ok ? lines : fails).push('graph      ' + name + ' ' + (ok ? 'holds' : 'FAILS') + extra);

  const plain = go(null), ser = go({ wires: serial });
  rec('serial graph at level 1 is bit-identical to setGraph(null)', same(plain, ser));
  // Control that can read nonzero: a graph that drops a slot differs from the serial one
  rec('control: dropping a slot from the graph changes the output', !same(plain, go({ wires: serial.filter(w => w.u !== 'filter' && w.v !== 'filter').concat(W('drive', 'eq')) })));

  // Parallel: in -> A, in -> B, A -> out, B -> out, with only A and B on, against each alone (the others off in all three).
  const only = ids => c => { for (const id of ['drive', 'filter', 'comp', 'echo']) if (!ids.includes(id)) c.on(id, false); };
  const solo = id => go({ wires: [W('in', id), W(id, 'out')] }, only([id]));
  const A = solo('drive'), Bm = solo('filter');
  const par = go({ wires: [W('in', 'drive'), W('in', 'filter'), W('drive', 'out'), W('filter', 'out')] }, only(['drive', 'filter']));
  const sum = { L: new Float32Array(N), R: new Float32Array(N) };
  for (let i = 0; i < N; i++) { sum.L[i] = Math.fround(A.L[i] + Bm.L[i]); sum.R[i] = Math.fround(A.R[i] + Bm.R[i]); }
  rec('parallel pair equals A(in) + B(in)', maxd(par, sum) < 1e-5, ` (max diff ${maxd(par, sum).toExponential(1)}, A != B ${maxd(A, Bm) > 1e-3})`);

  const half = go({ wires: [W('in', 'drive', 0.5), W('drive', 'out')] }, only(['drive']));
  const h = { L: new Float32Array(N), R: new Float32Array(N) };
  for (let i = 0; i < N; i++) { h.L[i] = 0.5 * A.L[i]; h.R[i] = 0.5 * A.R[i]; }
  // The drive module is nonlinear, so 0.5 on the INPUT is not half the output; the half-level path is checked on the OUTPUT wire.
  const half2 = go({ wires: [W('in', 'drive'), W('drive', 'out', 0.5)] }, only(['drive']));
  rec('level 0.5 on a path halves it', maxd(half2, h) < 1e-6 && maxd(half2, A) > 1e-3, ` (max diff ${maxd(half2, h).toExponential(1)}; input-side 0.5 differs from full ${maxd(half, A) > 1e-3})`);

  // Back edge: echo -> filter feeds back one block late; the filter comes before the echo in rack order.
  const fwd = [W('in', 'filter'), W('filter', 'echo'), W('echo', 'out')], back = fwd.concat([W('echo', 'filter', 0.5)]);
  const g0 = go({ wires: fwd }, only(['filter', 'echo'])), g1 = go({ wires: back }, only(['filter', 'echo']));
  let first = true, fin = true;
  for (let i = 0; i < FX.B; i++) if (g0.L[i] !== g1.L[i] || g0.R[i] !== g1.R[i]) first = false;
  const long = new Float32Array(2 * SR); { let a = 0; for (let i = 0; i < long.length; i++) { a = (a + 110 / SR) % 1; long[i] = 0.35 * (2 * a - 1) * Math.exp(-((i % (SR / 4)) / SR) * 12); } }
  { const c = FX.makeChain(mods, ENGINE_FACTORY, SR, () => {}); SERIAL_SETUP(c); c.on('drive', false); c.on('comp', false); c.setGraph({ wires: back });
    const bl = new Float32Array(FX.B), br = new Float32Array(FX.B); let pk = 0;
    for (let o = 0; o + FX.B <= long.length; o += FX.B) { bl.set(long.subarray(o, o + FX.B)); br.set(bl); c.process(bl, br, FX.B);
      for (let i = 0; i < FX.B; i++) { if (!isFinite(bl[i]) || !isFinite(br[i])) fin = false; pk = Math.max(pk, Math.abs(bl[i])); } }
    rec('back edge runs: first block equals the graph without it', first && maxd(g0, g1) > 1e-4, ` (later blocks differ ${maxd(g0, g1) > 1e-4})`);
    rec('back edge stays finite over 2 s', fin && !c.flags().fault, ` (peak ${db(pk).toFixed(1)} dBFS)`); }

  // Safety: a gain-8 loop through Weir/Echo is allowed to grow, but a NaN source must latch, not pass.
  { const c = FX.makeChain(mods, ENGINE_FACTORY, SR, () => {}); const bl = new Float32Array(FX.B).fill(0.1), br = new Float32Array(FX.B).fill(0.1);
    c.setGraph({ wires: [W('in', 'drive', Infinity), W('drive', 'out')] });   // level is sanitised to 0, so no fault
    c.process(bl, br, FX.B); const sane = !c.flags().fault;
    bl.fill(NaN); c.setGraph({ wires: [W('in', 'drive'), W('drive', 'out')] }); c.process(bl, br, FX.B);
    rec('non-finite input latches flags().fault and is zeroed', sane && c.flags().fault && bl.every(Number.isFinite)); }

  // No allocation in process(): the preallocated buffers keep their identity, and no Float32Array is constructed.
  { const c = FX.makeChain(mods, ENGINE_FACTORY, SR, () => {}); SERIAL_SETUP(c); c.watch(['drive']); c.setGraph({ wires: back });
    const before = c.graphBuffers(), bl = new Float32Array(FX.B), br = new Float32Array(FX.B), RealF32 = globalThis.Float32Array; let made = 0;
    globalThis.Float32Array = new Proxy(RealF32, { construct(t, a, nt) { made++; return Reflect.construct(t, a, nt); } });
    try { for (let k = 0; k < 200; k++) { bl.fill(0.2); br.fill(0.2); c.process(bl, br, FX.B); } } finally { globalThis.Float32Array = RealF32; }
    const after = c.graphBuffers();
    rec('process() allocates nothing', made === 0 && before.length === after.length && before.every((b, i) => b === after[i]), ` (${made} Float32Arrays made)`); }
}
// GUI-94: a module that mixes itself (ownMix) takes the host's fade (GUI-82 under Blend), so it fades in from 0 by the
// on-corners' weight instead of switching in at full wet. Control first: no fade sent equals fade 1 bit for bit.
{ const rec = (name, ok, extra = '') => (ok ? lines : fails).push('fade       ' + name + ' ' + (ok ? 'holds' : 'FAILS') + extra);
  const play = (id, f) => { const c = FX.makeChain(mods, ENGINE_FACTORY, SR, () => {}); c.tempo(120); c.on(id, true); if (f !== undefined) c.fade(id, f);
    const L = inL.slice(), R = inR.slice(), bl = new Float32Array(FX.B), br = new Float32Array(FX.B);
    for (let o = 0; o + FX.B <= N; o += FX.B) { bl.set(L.subarray(o, o + FX.B)); br.set(R.subarray(o, o + FX.B)); c.process(bl, br, FX.B);
      L.set(bl, o); R.set(br, o); }
    return { L, R }; };
  const from = Math.round(0.02 * SR);   // past the 10 ms on and mix ramps
  for (const s of FX.SLOTS.filter(s => s.ownMix && s.id !== 'sluice')) {
    const none = play(s.id), one = play(s.id, 1), zero = play(s.id, 0), q = play(s.id, 0.25);
    let same = true, e0 = 0, eq = 0, wet = 0;
    for (let i = 0; i < N - (N % FX.B); i++) { if (none.L[i] !== one.L[i] || none.R[i] !== one.R[i]) same = false;
      if (i < from) continue;
      e0 = Math.max(e0, Math.abs(zero.L[i] - inL[i]), Math.abs(zero.R[i] - inR[i]));
      eq = Math.max(eq, Math.abs(q.L[i] - (inL[i] + 0.25 * (one.L[i] - inL[i]))), Math.abs(q.R[i] - (inR[i] + 0.25 * (one.R[i] - inR[i]))));
      wet = Math.max(wet, Math.abs(one.L[i] - inL[i])); }
    rec(s.name + ': no fade equals fade 1 bit for bit (control)', same);
    rec(s.name + ': fade 0 is the dry signal, fade 0.25 a quarter of the way to wet', wet > 1e-3 && e0 < 1e-6 && eq < 1e-5,
      ` (wet differs by ${wet.toExponential(1)}; fade 0 off by ${e0.toExponential(1)}; 0.25 off by ${eq.toExponential(1)})`); } }
for (const l of lines) console.log('ok   ' + l);
for (const l of fails) console.log('FAIL ' + l);
console.log(fails.length ? `fx_chain_check: ${fails.length} failed` : `fx_chain_check: all ${lines.length} passed`);
process.exit(fails.length ? 1 : 0);
