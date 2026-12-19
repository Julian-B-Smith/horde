/* fx-chain.js: the job demo's FX rack (GUI-78). One serial chain of horde's eight hosted modules, each playing its OWN
   reference DSP: the shipping C++ compiled to WebAssembly (Weir, Kiln EQ and Drive, Shriek, Mangle, Echo, Scape,
   Bulwark; docs/design/demo/build.py) and Sluice's JavaScript engine (its ratified reference, Sluice D-062). Nothing
   here is a module's DSP: each adapter only moves samples and keys across that module's own C surface.

   HOW IT RUNS. HORDE_FX is self-contained (no closure over the page) so the page can ship it into an AudioWorklet as
   HORDE_FX.toString(), as Sluice's lab does with its engine; Node runs the same function for the chain's check
   (fx_chain_check.mjs). The page compiles the wasm modules and passes them in processorOptions; the worklet
   instantiates them synchronously (an AudioWorklet cannot fetch or await while it starts).

   WHAT THE HOST ADDS, and only this: per-slot on/off and a wet/dry mix for modules that have no mix key of their own
   (Weir's FX filter and Bulwark; Weir's ROADMAP puts the mix in horde's adapter, and Bulwark's glass mixes in JS too),
   both ramped over 10 ms so a switch never clicks; and a non-finite guard that LATCHES and REPORTS (blind-spot armor:
   never clamp silently): a slot that emits NaN or Inf is reset, bypassed and named to the page. Nothing allocates in
   process().

   GRAPH ROUTING. chain.setGraph({ wires: [{ u, v, level }] }) routes the rack as a graph (u: 'in' or a slot id; v: a slot
   id or 'out'; level: linear gain >= 0, already blended by the page); setGraph(null) restores the serial chain, which is
   also the exact result of a serial graph at level 1. Slots run in rack order; a slot's input is the sum of level x
   source over its incoming wires, the source being the rack input or an earlier slot's output THIS block. A back edge
   (from a slot that runs later, or itself) reads that slot's output from the PREVIOUS block, a one-block delay: that is
   how feedback exists. A slot with no incoming wire hears silence; an OFF slot passes its input through. The rack output
   is the sum of the wires into 'out'. A non-finite summed input is replaced by 0 and LATCHES flags().fault (reset by
   the next setGraph), so feedback never blows up silently. */
function HORDE_FX() {
  'use strict';
  const B = 128;   // the render quantum; every adapter's fixed io buffers are this size
  // Two of the binaries (Scape, Bulwark) import WASI's environ calls from libc's startup; nothing reads them, so every
  // import answers 0 (Scape's own engine_wasm.mjs does the same with a Proxy).
  const IMPORTS = { wasi_snapshot_preview1: new Proxy({}, { get: () => () => 0 }) };
  function instance(mod) { const x = new WebAssembly.Instance(mod, IMPORTS).exports; if (x._initialize) x._initialize(); return x; }
  function putKey(x, ptr, s) { const b = new Uint8Array(x.memory.buffer, ptr, 96); let i = 0; for (; i < s.length && i < 95; i++) b[i] = s.charCodeAt(i); b[i] = 0; }
  function getStr(x, ptr) { const b = new Uint8Array(x.memory.buffer); let s = ''; for (let i = ptr; b[i]; i++) s += String.fromCharCode(b[i]); return s; }

  // ---- adapters: {set(key, v) → bool, proc(L, R, n) in place on Float32Arrays, reset()} ----
  // horde's own flat surface (abi/*.cpp): fx_io = inL, inR, outL, outR of B doubles each; keys through fx_key.
  function fxAbi(x, slot, sr) {
    if (!x.fx_init(slot, sr)) throw new Error('fx_init refused slot ' + slot);
    const io = new Float64Array(x.memory.buffer, x.fx_io(), 4 * B), key = x.fx_key();
    return {
      set(k, v) { putKey(x, key, k); return !!x.fx_set(slot, v); },
      proc(L, R, n) { io.set(L.subarray(0, n), 0); io.set(R.subarray(0, n), B); x.fx_proc(slot, n);
        for (let i = 0; i < n; i++) { L[i] = io[2 * B + i]; R[i] = io[3 * B + i]; } },
      reset() { x.fx_reset(slot); },
      tempo(b) { if (x.fx_tempo) x.fx_tempo(b); },
    };
  }
  // Shriek's bench surface (mawcore/wasm/engine.cpp): io() = 4 x 128, keys through nameBuf(), setp(v).
  function shriek(x, sr) {
    x.init(sr);
    const io = new Float64Array(x.memory.buffer, x.io(), 4 * B), key = x.nameBuf();
    return {
      set(k, v) { putKey(x, key, k); return !!x.setp(v); },
      proc(L, R, n) { io.set(L.subarray(0, n), 0); io.set(R.subarray(0, n), B); x.proc(n);
        for (let i = 0; i < n; i++) { L[i] = io[2 * B + i]; R[i] = io[3 * B + i]; } },
      reset() { x.rst(); },
    };
  }
  // Weir's lab surface (lab/weir_abi.cpp): one SVF 12 (kind 0), in place on its own L/R buffers. weir_set takes every
  // value at once, so the adapter keeps them. The FX module's manifest (docs/fx/manifest-fxfilter.json) numbers its
  // modes 0..4 = LP, BP, HP, NOTCH, PEAK, which is the library's mode − 1 (its 0 is bypass).
  function weir(x, sr) {
    const h = x.weir_create(0);
    x.weir_prepare(h, sr, B, 0.005);
    const Lb = new Float64Array(x.memory.buffer, x.weir_left(h), B), Rb = new Float64Array(x.memory.buffer, x.weir_right(h), B);
    const p = { cutoff: 1000, resonance: 0, morph: 0, mode: 0 };
    const push = () => x.weir_set(h, p.cutoff, 0, p.resonance, 0, p.morph, Math.round(p.mode) + 1);
    push();
    return {
      set(k, v) { if (!(k in p)) return false; p[k] = v; push(); return true; },
      proc(L, R, n) { Lb.set(L.subarray(0, n)); Rb.set(R.subarray(0, n)); x.weir_process(h, n, 0);
        for (let i = 0; i < n; i++) { L[i] = Lb[i]; R[i] = Rb[i]; } },
      reset() { x.weir_reset(h); },
    };
  }
  // Scape's bench surface (tools/engine-lab/live/wasm_api.cpp): parameters by index, named by scape_address(k);
  // in and out must not alias (fx_module.h), so planar in, planar out.
  function scape(x, sr) {
    if (!x.scape_create(sr)) throw new Error('scape_create refused');
    const idx = {}; for (let k = 0; k < x.scape_param_count(); k++) idx[getStr(x, x.scape_address(k))] = k;
    const mem = () => x.memory.buffer;
    const iL = new Float64Array(mem(), x.scape_in(0), B), iR = new Float64Array(mem(), x.scape_in(1), B);
    const oL = new Float64Array(mem(), x.scape_out(0), B), oR = new Float64Array(mem(), x.scape_out(1), B);
    return {
      keys: idx,
      set(k, v) { if (!(k in idx)) return false; x.scape_set(idx[k], v); return true; },
      proc(L, R, n) { iL.set(L.subarray(0, n)); iR.set(R.subarray(0, n)); x.scape_process(n);
        for (let i = 0; i < n; i++) { L[i] = oL[i]; R[i] = oR[i]; } },
      reset() { x.scape_reset(); },
      // Its own meters since the last read (scape_meter 0..4), cleared after each read as horde's rack does at 30 fps
      meters() { const m = { inPeak: x.scape_meter(0), outPeak: x.scape_meter(1), inClip: x.scape_meter(2), outClip: x.scape_meter(3), nonFinite: x.scape_meter(4) };
        x.scape_clear_meters(); return m; },
    };
  }
  // Bulwark's glass surface (tools/wasm/bulwark_wasm.cpp): the Compressor face, keys through the bw_keybuf global.
  function bulwark(x, sr) {
    x.bw_init(sr);
    const key = typeof x.bw_keybuf === 'object' ? x.bw_keybuf.value : x.bw_keybuf;
    const m = () => x.memory.buffer;
    const iL = new Float64Array(m(), x.bw_in_l(), B), iR = new Float64Array(m(), x.bw_in_r(), B);
    const oL = new Float64Array(m(), x.bw_out_l(), B), oR = new Float64Array(m(), x.bw_out_r(), B);
    return {
      set(k, v) { putKey(x, key, k); return !!x.bw_set(v); },
      proc(L, R, n) { iL.set(L.subarray(0, n)); iR.set(R.subarray(0, n)); x.bw_process(n);
        for (let i = 0; i < n; i++) { L[i] = oL[i]; R[i] = oR[i]; } },
      reset() { x.bw_init(sr); },
      gr() { x.bw_read_meters(); return x.bw_m_gr(); },
      // Its own meter block (bw_read_meters fills it), for the glass: linear peaks and gain reduction in dB
      meters() { x.bw_read_meters(); return { in: x.bw_m_in(), out: x.bw_m_out(), gr: x.bw_m_gr(), boost: x.bw_m_boost(), det: x.bw_m_det() }; },
    };
  }
  // Sluice's engine (ENGINE_FACTORY, cut whole from its lab by build.py): a patch object, ticked per sample.
  function sluice(factory, sr) {
    const ENG = factory(), eng = ENG.makeEngine(sr), out2 = [0, 0];
    return {
      set() { return false; },
      patch(p, glideMs) { if (glideMs && eng.glideTo) eng.glideTo(p, glideMs); else eng.applyPatch(p); },
      proc(L, R, n) { for (let i = 0; i < n; i++) { eng.tickStereo(L[i], R[i], out2); L[i] = out2[0]; R[i] = out2[1]; } },
      reset() { eng.clear(); },
      tempo(b) { if (eng.setTempo) eng.setTempo(b); },
    };
  }

  /* The rack, in its default order: colour first, then tone, then dynamics, then time. Each slot's `ownMix` says the
     module mixes itself (its own mix key), so the host's mix stays at 1 for it. */
  const SLOTS = [
    { id: 'shriek', name: 'Shriek', kind: 'Saturator', ownMix: true },
    { id: 'mangle', name: 'Mangle', kind: 'Crush', ownMix: true },
    { id: 'drive', name: 'Kiln Drive', kind: 'Drive', ownMix: true },
    { id: 'filter', name: 'Weir', kind: 'Filter', ownMix: false },
    { id: 'eq', name: 'Kiln EQ', kind: 'EQ', ownMix: true },
    { id: 'comp', name: 'Bulwark', kind: 'Dynamics', ownMix: false },
    { id: 'echo', name: 'Echo', kind: 'Delay', ownMix: true },
    { id: 'sluice', name: 'Sluice', kind: 'FX network', ownMix: true },
    { id: 'scape', name: 'Scape', kind: 'Reverb', ownMix: true },
  ];

  function makeChain(mods, sluiceFactory, sr, report) {
    const kilnX = instance(mods.kiln);
    const make = {
      shriek: () => shriek(instance(mods.shriek), sr),
      mangle: () => fxAbi(instance(mods.mangle), 0, sr),
      drive: () => fxAbi(kilnX, 1, sr),
      filter: () => weir(instance(mods.weir), sr),
      eq: () => fxAbi(kilnX, 0, sr),
      comp: () => bulwark(instance(mods.bulwark), sr),
      echo: () => fxAbi(instance(mods.echo), 0, sr),
      sluice: () => sluice(sluiceFactory, sr),
      scape: () => scape(instance(mods.scape), sr),
    };
    const RAMP = 1 / Math.max(1, Math.round(0.010 * sr));   // 10 ms
    const slots = SLOTS.map(s => Object.assign({}, s, { fx: make[s.id](), on: false, g: 0, mix: 1, fade: 1, m: 1, latched: false }));
    const byId = Object.fromEntries(slots.map(s => [s.id, s]));
    let order = slots.slice();
    const dL = new Float32Array(B), dR = new Float32Array(B);
    /* THE TAP (GUI-78 A3), for the modules' own screens: a slot the page watches keeps the last TAPN samples of its input
       and output (mono), their peaks since the last read, and its module's own meters, if it has any. Rings are made when
       a slot is first watched (on the message thread's call, never in process), so process() still allocates nothing. */
    const TAPN = 1024;
    function tapPush(t, ring, L, R, n) { let w = t.w, pk = 0; for (let i = 0; i < n; i++) { const v = 0.5 * (L[i] + R[i]); ring[w] = v; w = (w + 1) % TAPN;
      const a = Math.abs(L[i]) > Math.abs(R[i]) ? Math.abs(L[i]) : Math.abs(R[i]); if (a > pk) pk = a; } return pk; }
    /* GRAPH STATE. Every buffer is made here or in setGraph (message thread), never in process(). `gr` is swapped in
       whole, so the audio thread sees the old graph or the new one. oL/oR hold each slot's output of the latest block it
       ran: read before that slot runs this block, they are the previous block's (the back-edge rule falls out of order). */
    const inL = new Float32Array(B), inR = new Float32Array(B), wL = new Float32Array(B), wR = new Float32Array(B);
    for (const s of slots) { s.oL = new Float32Array(B); s.oR = new Float32Array(B); }
    let gr = null, fault = false;
    const lvl = x => (isFinite(+x) && +x > 0 ? +x : 0);
    function setGraph(g) {
      fault = false;
      if (!g || !g.wires) { gr = null; return; }
      const into = new Map(), out = [];
      for (const s of slots) into.set(s, []);
      for (const w of g.wires) {
        const src = w.u === 'in' ? 'in' : byId[w.u];
        if (!src || (w.v !== 'out' && !byId[w.v])) continue;   // an unknown id is dropped, not guessed at
        const e = { src: src === 'in' ? null : src, level: lvl(w.level) };
        (w.v === 'out' ? out : into.get(byId[w.v])).push(e);
      }
      gr = { into, out };
    }
    // dst = sum of level x source over wires (null source = the rack input); a non-finite sum becomes 0 and latches.
    function sumInto(dL, dR, wires, n) {
      dL.fill(0, 0, n); dR.fill(0, 0, n);
      for (let k = 0; k < wires.length; k++) { const e = wires[k], a = e.level, sL = e.src ? e.src.oL : inL, sR = e.src ? e.src.oR : inR;
        for (let i = 0; i < n; i++) { dL[i] += a * sL[i]; dR[i] += a * sR[i]; } }
      for (let i = 0; i < n; i++) {
        if (!isFinite(dL[i])) { dL[i] = 0; fault = true; }
        if (!isFinite(dR[i])) { dR[i] = 0; fault = true; }
      }
    }
    function processGraph(L, R, n) {
      inL.set(L.subarray(0, n)); inR.set(R.subarray(0, n));
      for (let k = 0; k < order.length; k++) {
        const s = order[k], t = s.tap;
        sumInto(wL, wR, gr.into.get(s), n);
        if (t) { const w0 = t.w, pk = tapPush(t, t.inR, wL, wR, n); if (pk > t.inPk) t.inPk = pk; t.w = w0; }
        run(s, wL, wR, n);
        if (t) { const pk = tapPush(t, t.outR, wL, wR, n); if (pk > t.outPk) t.outPk = pk; t.w = (t.w + n) % TAPN; }
        s.oL.set(wL.subarray(0, n)); s.oR.set(wR.subarray(0, n));
      }
      sumInto(L, R, gr.out, n);
    }
    const chain = {
      slots, byId, setGraph,
      flags() { return { fault }; },
      // The preallocated graph buffers, for the check to prove process() leaves them in place
      graphBuffers() { return [inL, inR, wL, wR].concat(slots.map(s => s.oL), slots.map(s => s.oR)); },
      set(id, k, v) { const s = byId[id]; return s ? s.fx.set(k, v) : false; },
      // Switching on from silence resets the module, so a delay or reverb never replays a tail from before it was off.
      on(id, on) { const s = byId[id]; if (!s) return; if (on && (s.latched || (!s.on && s.g === 0))) { s.latched = false; s.fx.reset(); } s.on = !!on; },
      mix(id, v) { const s = byId[id]; if (s) s.mix = Math.max(0, Math.min(1, +v)); },
      // GUI-94: the host's fade for a module that mixes itself (ownMix), whose wet otherwise stays at 1. Under Blend a module on at
      // some corners and off at others fades in from 0 by the on-corners' weight (GUI-82); the host's mix carries that for the rest.
      fade(id, v) { const s = byId[id]; if (s) s.fade = Math.max(0, Math.min(1, +v)); },
      order(ids) { const o = ids.map(i => byId[i]).filter(Boolean); if (o.length === slots.length) order = o; },
      patch(id, p, glide) { const s = byId[id]; if (s && s.fx.patch) s.fx.patch(p, glide); },
      tempo(b) { for (const s of slots) if (s.fx.tempo) s.fx.tempo(b); },
      reset() { for (const s of slots) s.fx.reset(); },
      watch(ids) { for (const s of slots) { const w = ids.indexOf(s.id) >= 0;
        if (w && !s.tap) s.tap = { w: 0, inR: new Float32Array(TAPN), outR: new Float32Array(TAPN), inPk: 0, outPk: 0 };
        else if (!w) s.tap = null; } },
      // A read: the rings in time order, oldest first, and the peaks since the last read (which restart)
      taps() { return slots.filter(s => s.tap).map(s => { const t = s.tap;
        const ord = r => { const o = new Float32Array(TAPN); o.set(r.subarray(t.w), 0); o.set(r.subarray(0, t.w), TAPN - t.w); return o; };
        const m = { id: s.id, on: s.on && !s.latched, latched: s.latched, inPeak: t.inPk, outPeak: t.outPk, in: ord(t.inR), out: ord(t.outR),
          meters: s.fx.meters ? s.fx.meters() : null };
        t.inPk = 0; t.outPk = 0; return m; }); },
      process(L, R, n) {
        if (gr) { processGraph(L, R, n); return; }
        for (const s of order) {
          const t = s.tap;
          if (t) { const w0 = t.w, pk = tapPush(t, t.inR, L, R, n); if (pk > t.inPk) t.inPk = pk; t.w = w0; }
          run(s, L, R, n);
          if (t) { const pk = tapPush(t, t.outR, L, R, n); if (pk > t.outPk) t.outPk = pk; t.w = (t.w + n) % TAPN; }
        }
      },
    };
    // One slot's turn in the chain: its module, its 10 ms on/mix ramps and the non-finite latch.
    function run(s, L, R, n) {
      const tgt = s.on && !s.latched ? 1 : 0;
      if (tgt === 0 && s.g === 0) return;
      const wet = s.ownMix ? s.fade : s.mix;
      const steady = s.g === tgt && wet === 1 && s.m === 1;
      if (!steady) { dL.set(L.subarray(0, n)); dR.set(R.subarray(0, n)); }
      s.fx.proc(L, R, n);
      let bad = false;
      for (let i = 0; i < n; i++) if (!isFinite(L[i]) || !isFinite(R[i])) { bad = true; break; }
      if (bad) {   // latch and report: this slot is reset and bypassed until it is switched on again
        s.latched = true; s.g = 0; s.fx.reset(); L.set(dL.subarray(0, n)); R.set(dR.subarray(0, n));
        if (report) report({ type: 'latched', id: s.id, name: s.name });
        return;
      }
      if (steady) return;
      for (let i = 0; i < n; i++) {
        s.g += s.g < tgt ? Math.min(RAMP, tgt - s.g) : -Math.min(RAMP, s.g - tgt);
        s.m += s.m < wet ? Math.min(RAMP, wet - s.m) : -Math.min(RAMP, s.m - wet);
        const w = s.g * s.m;
        L[i] = dL[i] + (L[i] - dL[i]) * w; R[i] = dR[i] + (R[i] - dR[i]) * w;
      }
    }
    return chain;
  }
  return { SLOTS, makeChain, B };
}
if (typeof module !== 'undefined') module.exports = HORDE_FX;
