/* wt-api.js: the job demo's wavetable engine, headless (GUI-78). build.py wraps this file together with the engine
   half of horde's wavetable lab (docs/wavetable/lab/wavetable-lab.html: the table library, the two table workers,
   the voice worklet with Weir's SVF 12, the factory tables, the rows, the preset bank and the corner resolver), cut
   from the lab whole at build time so the lab stays the one source of that code. This file adds only what the lab's
   page did with its DOM: starting audio into a node the demo chooses, building the factory tables, loading a bank
   preset, and a small surface the GUI 3 shell drives.

   WHO OWNS WHAT. The shell (GUI 3's device) owns every value and the morph: each tick the demo hands this engine all
   four corner values of every row (setCorners) and the pad's position (setMorph), and this engine's own resolver,
   unchanged, blends them, so the tables morph spectrally between the four corners as the lab plays them. No preset moves
   the morph (ADR-425 R2, B737; the human, 2026-12-11: "presets should not move the morph from within the device"): the
   pad moves only by hand, and load() runs the lab's guard. What the shell does not have (the corner
   tables, the routes' sources and destinations, the drawn LFO shapes) comes with the preset and stays here.

   Runs inside the IIFE build.py writes, after the lab's code, so every name below (ST, PDEF, BANK, RES, ...) is the
   lab's own. Deterministic as the lab is: no Math.random, seeded streams, the audio clock. */

// What the cut-out lab code still names from its page, answered quietly.
let vizDirty = false, stackDirty = false;
let srcKey = '';   // the last Sub/Noise values posted (setSources)
let glideKey = '';   // GUI-92: the last voicing and glide values posted (setGlide)
function showWarn(id, t) { API.warnings.push(t); console.warn('[horde demo]', t); }
function changed() {}
// The lab's generic-controls section (not cut: it builds sliders) holds these two laws the resolver reads.
function toPos(d, v) { const { lo, hi } = d;
  switch (d.law) { case 'log': return Math.log(v / lo) / Math.log(hi / lo); case 'pow': return Math.sqrt(Math.max(0, (v - lo) / (hi - lo)));
    case 'db': return v === -Infinity ? 0 : 0.02 + 0.98 * (v - lo) / (hi - lo); default: return (v - lo) / (hi - lo); } }
function fromPos(d, s) { const { lo, hi } = d;
  switch (d.law) { case 'log': return lo * Math.pow(hi / lo, s); case 'pow': return lo + (hi - lo) * s * s;
    case 'db': return s < 0.01 ? -Infinity : lo + (hi - lo) * Math.max(0, (s - 0.02) / 0.98);
    case 'int': return Math.round(lo + (hi - lo) * s); default: return lo + (hi - lo) * s; } }
// The old shared-frame mode's picture (lab-only, slFrames 2) is never selected here.
function modulated(key) { return RES[key]; }

async function ensureAudio() { return !!node; }
// The lab's (outside the cut, beside its loadPreset): a preset's table spec, a factory name or a capture recipe, to its id.
function tableIdOf(spec) { if (typeof spec === 'string') return genIdOf(spec);
  const c = spec.cap, recipe = { v: 1, kind: 'cap', src: c.src.map(tableIdOf), x: c.x, y: c.y, frame: c.frame, law: c.law, lawV: 1, name: c.name };
  const id = recipeId(recipe); if (!DICT.has(id)) buildRecipe(recipe); return id; }

const API = {
  warnings: [],
  ready: false,
  PDEF, BANK, DESTS, NR,
  bankList: () => BANK.map(b => ({ id: b.id, group: b.group, name: b.name, desc: (b.filt && b.fdesc) || b.desc })),
  // GUI-87: what a demo preset holds beyond the lab's corner values (Sub, Noise, FX rows, FX wires), or null
  extras: id => DEMO_X[id] || null,
  tables: () => FACTORY.map((f, i) => ({ id: FACT_IDS[i], gen: f.gen, name: f.name })),
  table: id => DICT.get(id),
  /* The factory tables (WT-40): built once, a few hundred ms, yielding between tables so the page keeps drawing. */
  async build(progress) {
    makeWorkers();
    for (let i = 0; i < FACTORY.length; i++) {
      if (progress) progress(i, FACTORY.length, FACTORY[i].name);
      await sleep0();
      const F = FACTORY[i], t = buildRecipe({ v: 1, kind: 'gen', gen: F.gen, genV: 1, set: {}, seed: 0, name: F.name });
      FACT_IDS.push(t.id);
      if (!t.gate.ok) showWarn('table', 'factory table refused: ' + F.name + ' (' + t.gate.msgs.join('; ') + ')');
    }
    API.load('opening');
    API.ready = true;
  },
  /* The voices into `dest` (the demo's FX chain). The lab's ensureAudio did this into ctx.destination; the steps and
     their order are the lab's (worklet module, Weir's module handed over compiled, the two MessageChannels to the
     workers, every corner table sent, then the first params). */
  async start(audioCtx, dest, weirModule) {
    if (node) return true;
    ctx = audioCtx;
    const ph = [lfoPhase(0), lfoPhase(1)];
    LF.forEach((l, n) => { l.ph0 = ph[n]; l.t0 = ctx.currentTime; }); lastClock = null;
    // A blob: module first; a page whose script policy refuses blob: worklets gets the same code as a data: URL
    await ctx.audioWorklet.addModule(URL.createObjectURL(new Blob([WORKLET_SRC], { type: 'application/javascript' })))
      .catch(() => ctx.audioWorklet.addModule('data:application/javascript;charset=utf-8,' + encodeURIComponent(WORKLET_SRC)));
    WEIR.module = weirModule || null;
    if (weirModule) {
      const x = (await WebAssembly.instantiate(weirModule, WEIR_IMPORTS)).exports; if (x._initialize) x._initialize();
      const reg = JSON.parse(cstr(x, x.weir_registry_json())); WEIR.build = reg.build; WEIR.kind = reg.kinds.findIndex(k => k.id === 'svf12');
      WEIR.h = x.weir_create(WEIR.kind); WEIR.x = x; WEIR.ok = WEIR.kind >= 0; weirPrepare(ctx.sampleRate);
    }
    node = new AudioWorkletNode(ctx, 'horde-wt', { numberOfInputs: 0, outputChannelCount: [2], processorOptions: { weir: WEIR.module, weirKind: WEIR.kind } });
    node.connect(dest);
    node.port.onmessage = e => { if (e.data.type === 'weir' && WEIR.module && !e.data.ok) showWarn('weir', 'Weir failed in the audio thread: ' + e.data.err);
      if (e.data.type === 'stats') { VSTAT.buf = e.data.buf; VSTAT.out.set(e.data.buf); VSTAT.at++; } };
    const ch = [new MessageChannel(), new MessageChannel()];
    node.port.postMessage({ type: 'ports', p1: ch[0].port1, p2: ch[1].port1 }, [ch[0].port1, ch[1].port1]);
    for (let o = 0; o < 2; o++) workers[o].postMessage({ type: 'port', port: ch[o].port2 }, [ch[o].port2]);
    for (let o = 0; o < 2; o++) ST.osc[o].corners.forEach(id => sendTable(o, id));
    srcKey = ''; glideKey = ''; lastParamKey = ''; lfoKey = ['', '']; lastWorkerKey = ['', ''];
    API.tick();
    return true;
  },
  /* A bank preset: its tables, routes, LFO shapes and seeds go into the engine (as the lab's loadPreset), and its four
     corner values come back for the shell to hold, with the puck. Returns { cv, puck }. */
  load(id) {
    const B = bankOf(id), P = PRESET(B.id, false);
    ST.cv = P.cv; ST.routes = P.routes; ST.lfo = P.lfo; ST.osc.forEach((s, o) => s.seed = P.osc[o].seed); ST.preset = B.id;
    if (P.tables) P.tables.forEach((row, o) => { ST.osc[o].corners = row.map(tableIdOf); ST.osc[o].corners.forEach(i => sendTable(o, i)); });
    if (P.puck) { ST.morph.x = P.puck[0]; ST.morph.y = P.puck[1]; }
    for (const k in GLIDE) delete GLIDE[k]; for (const k in LATCH) delete LATCH[k]; LGL.forEach(m => m.clear());
    assertNoMorphRoute('demo preset ' + B.id);   // the lab's guard (B737): a route to morph.x or morph.y is refused and repaired
    stepMotion(); resolve(0);
    const cv = {}; for (const k in P.cv) cv[k] = P.cv[k].slice();
    return { cv, puck: P.puck ? P.puck.slice() : [ST.morph.x, ST.morph.y], name: B.name };
  },
  /* GUI-91: a bank preset read without loading it (PRESET is a pure builder): its four corner values and, per oscillator, its
     four corner tables (null when the preset leaves the tables as they are). The corner library is built from these. */
  peek(id) {
    const B = bankOf(id), P = PRESET(B.id, false), cv = {};
    for (const k in P.cv) cv[k] = P.cv[k].slice();
    return { id: B.id, name: B.name, cv, tables: P.tables ? P.tables.map(row => row.map(tableIdOf)) : null };
  },
  /* Four corner values, in the row's own units (the lab's), A B C D. */
  setCorners(key, four) { const cv = ST.cv[key]; if (!cv) return false; for (let c = 0; c < 4; c++) cv[c] = four[c]; return true; },
  corners: key => ST.cv[key] ? ST.cv[key].slice() : null,
  setTable(o, c, id) { if (!DICT.has(id)) return false; ST.osc[o].corners[c] = id; sendTable(o, id); return true; },
  cornerTables: o => ST.osc[o].corners.slice(),
  setMorph(x, y, law) { ST.morph.x = x; ST.morph.y = y; if (law === 0 || law === 1) ST.morph.law = law; },
  heard: () => ({ x: heard.x, y: heard.y }),
  weights: o => TW[o].slice(),
  /* The Sub's and Noise's values (wt_sources.py's SOURCE_KEYS order), posted to the worklet when they change. */
  setSources(values) { const key = values.join(','); if (!node || key === srcKey) return; srcKey = key; node.port.postMessage({ type: 'src', v: values }); },
  /* GUI-92: the voicing and the glide (wt_voice.py's GLIDE_KEYS order) and the scale's 12-entry mask, posted when they change. */
  setGlide(values, mask) { const key = values.join(',') + '|' + mask.join(''); if (!node || key === glideKey) return; glideKey = key;
    node.port.postMessage({ type: 'glide', v: values, mask }); },
  setDevice(k, v) { if (k === 'poly') ST.poly = Math.max(1, Math.min(8, Math.round(v))); else if (k === 'out') ST.out.level = v; else if (k === 'vel') ST.vel = v; },
  routes: () => ST.routes.map((R, r) => ({ src: R.src, dst: R.dst, label: (destOf(R.dst) || {}).label || R.dst, srcName: SRC_NAMES[R.src] })),
  resolved: key => RES[key],
  frameOf: o => clamp01(RES[`osc${o + 1}.wt.frame`]),
  noteOn(key, note, vel) { if (!node) return; noteOn(key, note, vel); },
  noteOff(key) { noteOff(key); },
  // GUI-78 A14: a note at an audio-clock time, queued in the worklet (the Arp's events), so a busy page cannot smear the rhythm
  noteAt(key, note, vel, at) { if (!node) return; if (!noteIds.has(key)) noteIds.set(key, noteSeq++); node.port.postMessage({ type: 'ton', id: noteIds.get(key), note, vel: vel || 0.85, at }); },
  noteOffAt(key, at) { if (!node || !noteIds.has(key)) return; node.port.postMessage({ type: 'toff', id: noteIds.get(key), at }); noteIds.delete(key); },
  clearTimed() { if (node) node.port.postMessage({ type: 'tclear' }); },
  /* The lab's tick: the position, the resolver at it, then the worklet's values, the LFO shapes and the workers. */
  tick() { const m = stepMotion(); resolve(m.dt); pushParams(); pushLfos(); pushWorkers(); },
  lfoValue,
  /* The voices as the worklet last reported them (the lab's own stats poll and field layout, its voices()): note, env,
     gate, age, and per oscillator the Kuramoto order R, the unison count U and each member's phase relative to the
     swarm's (ph, cycles). For the Specimen's notes and the Osc pages' phase rings (GUI-78 A5). One poll in flight at a
     time; the buffer goes back and forth by transfer, so nothing is allocated per poll. */
  poll() { if (!node || !VSTAT.buf) return; const b = VSTAT.buf; VSTAT.buf = null; node.port.postMessage({ type: 'poll', buf: b }, [b.buffer]); },
  voices() { const s = VSTAT.out, out = [];
    for (let v = 0; v < 8; v++) { const o = 16 + v * 48; if (s[o] > 0) out.push({ v, note: s[o + 1], env: s[o + 2], R1: s[o + 7], R2: s[o + 30],
      ph1: s.subarray(o + 10, o + 19), U1: s[o + 19], ph2: s.subarray(o + 20, o + 29), U2: s[o + 29], age: s[o + 31], gate: s[o + 32] > 0 }); }
    return out.sort((a, b) => a.age - b.age); },
  peak: () => VSTAT.out[3],
  // GUI-88 (ADR-430): WT-16's counters from the lab's own worker report for the oscillator's last table set: frames peak-limited
  // and capped at +24 dB, and under Linear the frame pairs whose one gain meets either somewhere between them (sampled at eighths)
  wt16: o => { const w = workerInfo[o]; return w ? { lim: w.lim, cap: w.cap, limB: w.limB, capB: w.capB, mode: w.mode, frames: w.frames } : null; },
  polls: () => VSTAT.at,
};
const VSTAT = { buf: new Float32Array(STATS_LEN), out: new Float32Array(STATS_LEN), at: 0 };
return API;
