/* demo-host.js: the job demo's audio host (GUI-78). Loaded by the demo page after GUI 3's own scripts, so `dev` (the
   shell's device adapter) exists. It plays what the shell shows, without changing how the shell works:

   - THE SOUND. Every 30 ms it reads the value the shell shows for each row the wavetable engine owns (dev.shown, the
     morph-resolved value, in 0..1), converts it to the lab's units by the row's own law, and gives it to the engine
     as all four corners (HordeWT.setCorners). The shell owns the morph of values; the engine morphs the corner
     TABLES at the pad's position, so the timbre blends spectrally between corners as in the lab.
   - THE MORPH PAD. A preset may route an LFO to the morph position (the "Opening" preset does). The engine then
     moves the position, and this host moves the shell's puck to match, so the pad and every knob show the motion.
     A move of the user's own (the puck is not where the host last put it) becomes the new centre of that motion.
   - THE RACK. The FX rows (fx.<slot>.<key>) go to an AudioWorklet running the eight modules' own DSP, compiled to
     WebAssembly (fx-chain.js). Only changes are sent.
   - PRESETS. A bank preset writes its four corner values into the shell's four corners as one undo step, puts the
     puck where the preset puts it, and hands its tables, routes and LFO shapes to the engine.
   - PLAYING. The computer keyboard (when the Play keys switch is on), an on-screen keyboard, and Web MIDI where the
     browser allows it.

   Deterministic as the engines are: no Math.random here. */
(function () {
  'use strict';
  const ENG = window.GUI3Engine, DATA = window.GUI3_DATA, W = window.HordeWT, dev = window.GUI3_DEMO_HOOK.dev;
  const ROW = Object.fromEntries(DATA.params.map(r => [r.key, r]));
  const ARP_SWITCHES = ['arp.enabled', 'arp.arp_enabled', 'arp.chord_enabled', 'arp.chord_heard'];   // GUI-78 A6: Exempt at every preset load (GUI-90 adds Chord sound)
  const LAB = DATA.demo.lab_keys.filter(k => ROW[k]);
  const HOOK = window.GUI3_DEMO_HOOK;
  let libRecent = [];   // GUI-91: preset ids loaded this session, newest first (the corner library lists them first)
  const FXK = DATA.params.filter(r => r.target === 'rack' && r.fx_slot).map(r => r.key);
  const $ = id => document.getElementById(id);
  const clamp01 = v => v < 0 ? 0 : v > 1 ? 1 : v;

  // A row's value in its owner's units: the lab's (an integer range starts at wt_lo) or a module's (fx_values).
  function labX(r, v) {
    const x = ENG.lawX(r, v);
    if (r.law === 'step') return r.wt_lo !== undefined ? r.wt_lo + x : x;
    return x;
  }
  function toV(r, x) {
    switch (r.law) {
      case 'step': { const i = r.wt_lo !== undefined ? x - r.wt_lo : x; return r.n === 1 ? 0 : clamp01(i / (r.n - 1)); }
      case 'log': return clamp01(Math.log(x / r.lo) / Math.log(r.hi / r.lo));
      case 'pow': return clamp01(Math.sqrt(Math.max(0, (x - r.lo) / (r.hi - r.lo))));
      case 'dB': return x === -Infinity ? 0 : clamp01((x - r.lo) / (r.hi - r.lo));
      default: return clamp01((x - r.lo) / (r.hi - r.lo));
    }
  }
  /* GUI-78 A7 (the human: "a lot of things still blend for some reason when morph is set to quantum"). The device's own
     heard value is the browser stand-in's blend: it blends every Follow key whatever the law is, and in the plug-in the
     resolver applies the law instead (device.js heard, GUI-59). The demo has no resolver for the rows it sends, so under
     the Quantum law each Follow key is read at the corner that owns it, as MO-11's Quantum keys already are. Every value
     the demo sends to the sound goes through heard(); the knobs still draw the stand-in's blend (asked, not changed). */
  const lawName = () => { const r = ROW['morph.law']; return r && r.options ? r.options[ENG.lawX(r, dev.shown('morph.law'))] : 'Blend'; };
  const quantumNow = () => dev.morph().on && lawName() === 'Quantum';
  /* GUI-82 (the human, 2026-12-11): "when an FX module (or oscillator) is on one corner but not another and blend is on, it
     should fade the volume or dry/wet from 0 with the settings of the 'on' corner instead of just flipping on". Under the
     Blend law with the morph on, a module or source whose power switch (its gate) differs across the corners is ON while any
     on-corner has weight. Its morphing settings blend over the on-corners only (renormalised), and its dry/wet (an FX module)
     or level (an oscillator, the sub, the noise) is scaled by the on-corners' total weight, so it fades in from 0. Quantum
     still flips: it plays one corner. */
  const FX_ON = {}; DATA.params.forEach(r => { if (r.target === 'rack' && r.fx_host === 'on') FX_ON[r.fx_slot] = r.key; });
  const GATE = Object.create(null);
  DATA.params.forEach(r => {
    if (r.target === 'rack' && r.fx_slot && FX_ON[r.fx_slot]) GATE[r.key] = FX_ON[r.fx_slot];
    const m = /^(osc1|osc2|sub|noise)\./.exec(r.key) || /^mix\.(osc1|osc2|sub|noise)$/.exec(r.key);
    if (m && ROW[m[1] + '.on']) GATE[r.key] = m[1] + '.on';
  });
  const isOn = (g, v) => { const r = ROW[g]; return r.options ? /^on$/i.test(r.options[ENG.lawX(r, v)]) : v >= 0.5; };
  function fadeOf(g) {   // { w: the on-corners' total weight, on: their indices, mixed: some on and some off with weight }
    const m = dev.morph(); if (!m.on || quantumNow()) return null;
    const on = [0, 1, 2, 3].filter(c => isOn(g, dev.corner(g, c))); if (!on.length || on.length === 4) return null;
    const w = on.reduce((a, c) => a + (+m.weights[c] || 0), 0);
    return w > 1e-9 && w < 1 - 1e-9 ? { w, on, wt: m.weights } : null;
  }
  const fadeW = key => { const g = GATE[key], f = g && fadeOf(g); return f ? f.w : 1; };
  // GUI-94: the modules whose fade has no host mix or dry/wet row to ride on (Shriek, Mangle, Kiln Drive, Kiln EQ, Echo, Scape)
  const FADE_ONLY = Object.keys(FX_ON).filter(id => !DATA.params.some(r => r.fx_slot === id && (r.fx_host === 'mix' || r.fx_host === 'dryWet')));
  function heard(key) {
    const r = ROW[key], g = GATE[key], f = g && r ? fadeOf(g) : null;
    if (f) {
      if (key === g) return dev.corner(g, f.on[0]);   // the switch reads on while an on-corner has weight
      if (r.class === 'M' && dev.mode(key) === 'follow') { let v = 0; for (const c of f.on) v += f.wt[c] * dev.corner(key, c); return v / f.w; }
    }
    if (r && r.class === 'M' && quantumNow() && dev.mode(key) === 'follow') { const o = dev.owner(key); if (o !== null && o !== undefined) return dev.corner(key, o); }
    return dev.shown(key);
  }
  const optOf = key => { const r = ROW[key]; return r.options ? r.options[ENG.lawX(r, heard(key))] : null; };

  /* ---------- the owner-corner rule (GUI-78 A7; GUI-79 withdrawn by the human) ----------
     A screen's or the ring's edit writes the corner that owns the setting while the morph is on (the colour that
     dominates its knob), or the pinned corner when one is pinned, as GUI 3's own knobs do. To move what you hear
     further, go to that corner or add a node on the Morph page. */
  function screenWrite(key, v) {
    const p = window.GUI3_DEMO_HOOK.pinned(); return dev.set(key, v, p === null ? undefined : { corner: p });
  }

  /* ---------- audio ---------- */
  let ctx = null, fxNode = null, running = false, starting = null;
  const sent = Object.create(null), fxSent = Object.create(null);
  const wasm = name => { const b = atob(window.HORDE_DEMO_WASM[name]), u = new Uint8Array(b.length); for (let i = 0; i < b.length; i++) u[i] = b.charCodeAt(i); return WebAssembly.compile(u); };
  // The FX worklet: fx-chain.js's HORDE_FX and Sluice's engine factory, shipped as text into one module.
  const FX_WORKLET = () => `${window.HORDE_FX.toString()}
${window.HORDE_SLUICE_SRC}
const FX = HORDE_FX();
class HordeFxProc extends AudioWorkletProcessor {
  constructor(o) {
    super();
    const p = o.processorOptions;
    this.chain = FX.makeChain(p.mods, ENGINE_FACTORY, sampleRate, m => this.port.postMessage(m));
    this.chain.tempo(120);
    this.L = new Float32Array(FX.B); this.R = new Float32Array(FX.B); this.peak = 0; this.n = 0; this.tn = 0; this.watched = 0;
    this.port.onmessage = e => { const m = e.data, c = this.chain;
      if (m.type === 'set') { if (!c.set(m.id, m.k, m.v)) this.port.postMessage({ type: 'refused', id: m.id, k: m.k }); }
      else if (m.type === 'on') c.on(m.id, m.on);
      else if (m.type === 'mix') c.mix(m.id, m.v);
      else if (m.type === 'fade') c.fade(m.id, m.v);
      else if (m.type === 'patch') c.patch(m.id, m.p, m.glide);
      else if (m.type === 'tempo') c.tempo(m.bpm);
      else if (m.type === 'watch') { c.watch(m.ids); this.watched = m.ids.length; }
      else if (m.type === 'graph') c.setGraph(m.g);
      else if (m.type === 'trim') this.tg = m.g;
      else if (m.type === 'meas') { if (m.on) { this.ms = [0, 0]; this.mn = 0; this.kz = [0, 0, 0, 0, 0, 0, 0, 0]; this.meas = true; }
        else { this.meas = false; this.port.postMessage({ type: 'meas', ms: this.ms, n: this.mn }); } } };
    // GUI-88 (ADR-430): ITU-R BS.1770-4's K-weighting at this sample rate (the standard's two biquads, their analogue
    // prototypes as libebur128 derives them), so the meter reads at 44.1 kHz what it would at 48 kHz.
    const fs = sampleRate; let K = Math.tan(Math.PI * 1681.974450955533 / fs), Q = 0.7071752369554196, Vh = Math.pow(10, 3.999843853973347 / 20), Vb = Math.pow(Vh, 0.4996667741545416), a0 = 1 + K / Q + K * K;
    this.k1 = [(Vh + Vb * K / Q + K * K) / a0, 2 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0];
    K = Math.tan(Math.PI * 38.13547087602444 / fs); Q = 0.5003270373238773; a0 = 1 + K / Q + K * K;
    this.k2 = [1, -2, 1, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0];
    this.tg = 1; this.tc = 1; this.meas = false;
  }
  process(inputs, outputs) {
    const i = inputs[0], o = outputs[0], n = o[0].length, L = this.L, R = this.R;
    if (i && i.length) { L.set(i[0].subarray(0, n)); R.set((i[1] || i[0]).subarray(0, n)); } else { L.fill(0); R.fill(0); }
    this.chain.process(L, R, n);
    // GUI-88 (ADR-430): the meter reads the rack's output BEFORE the corner trim, so Match corners measures what it trims;
    // the sum of each channel's K-weighted mean square, ungated, as OU-2 measures (loudness = -0.691 + 10 log10(sum)).
    if (this.meas) { const a = this.k1, b = this.k2, z = this.kz;
      for (let ch = 0; ch < 2; ch++) { const X = ch ? R : L, o = ch * 4; let s1 = z[o], s2 = z[o + 1], t1 = z[o + 2], t2 = z[o + 3], acc = 0;
        for (let k = 0; k < n; k++) { const x = X[k], y = a[0] * x + s1; s1 = a[1] * x - a[3] * y + s2; s2 = a[2] * x - a[4] * y;
          const w = y + t1; t1 = -2 * y - b[3] * w + t2; t2 = y - b[4] * w; acc += w * w; }
        z[o] = s1; z[o + 1] = s2; z[o + 2] = t1; z[o + 3] = t2; this.ms[ch] += acc; }
      this.mn += n; }
    // the corner trim, a gain after the rack, glided over about 20 ms so a morph or a Match never clicks
    { const r = 1 - Math.exp(-1 / (0.02 * sampleRate)); let g = this.tc; const t = this.tg;
      if (g !== t || t !== 1) for (let k = 0; k < n; k++) { g += (t - g) * r; L[k] *= g; R[k] *= g; }
      this.tc = Math.abs(g - t) < 1e-6 ? t : g; }
    // Ear safety, last in the chain: an instant-attack peak limiter at -1 dBFS with a 150 ms release. A random draw can
    // switch on a feedback stage; this keeps that bearable. It reports every block it acts in (shown under the keys), so it
    // never reshapes the sound silently.
    const ceil = 0.891, rel = Math.exp(-1 / (0.15 * sampleRate));
    let g = this.g === undefined ? 1 : this.g, cut = 0;
    let pk = this.peak; for (let k = 0; k < n; k++) { const a = Math.max(Math.abs(L[k]), Math.abs(R[k]));
      const want = a * g > ceil ? ceil / a : 1;
      g = want < g ? want : want - (want - g) * rel;
      if (g < 0.999) cut++;
      L[k] *= g; R[k] *= g; const y = a * g; if (y > pk) pk = y; }
    this.g = g; if (cut) this.cut = (this.cut || 0) + 1;
    o[0].set(L.subarray(0, n)); if (o[1]) o[1].set(R.subarray(0, n));
    // the modules' screens (screens/host.js): the watched slots' taps, about 30 times a second
    if (this.watched && ++this.tn >= Math.round(sampleRate / 128 / 30)) { this.tn = 0; const t = this.chain.taps();
      this.port.postMessage({ type: 'taps', taps: t }, t.flatMap(x => [x.in.buffer, x.out.buffer])); }
    this.peak = pk; if (++this.n >= 30) { this.port.postMessage({ type: 'peak', v: pk, limited: this.cut || 0 }); this.peak = 0; this.n = 0; this.cut = 0; }
    return true;
  }
}
registerProcessor('horde-fx', HordeFxProc);`;

  async function start() {
    if (running) return true;
    if (starting) return starting;
    starting = (async () => {
      setStatus('Starting audio…');
      ctx = new AudioContext({ latencyHint: 'interactive' });
      await ctx.resume();
      const names = ['weir', 'kiln', 'shriek', 'mangle', 'echo', 'scape', 'bulwark'], mods = {};
      for (const n of names) mods[n] = await wasm(n);
      // A blob: module first; a page whose script policy refuses blob: worklets gets the same code as a data: URL
      await ctx.audioWorklet.addModule(URL.createObjectURL(new Blob([FX_WORKLET()], { type: 'application/javascript' })))
        .catch(() => ctx.audioWorklet.addModule('data:application/javascript;charset=utf-8,' + encodeURIComponent(FX_WORKLET())));
      fxNode = new AudioWorkletNode(ctx, 'horde-fx', { numberOfInputs: 1, numberOfOutputs: 1, outputChannelCount: [2],
        channelCount: 2, channelCountMode: 'explicit', processorOptions: { mods } });
      master = ctx.createGain(); master.gain.value = Math.pow(10, volDb / 20); fxNode.connect(master); master.connect(ctx.destination);   // GUI-78 A13
      fxNode.port.onmessage = e => onFx(e.data);
      if (watched.length) fxNode.port.postMessage({ type: 'watch', ids: watched });
      graphSent = ''; setInterval(routeGraph, 50);
      await W.start(ctx, fxNode, mods.weir);
      running = true;
      for (const k in sent) delete sent[k];
      for (const k in fxSent) delete fxSent[k];
      tick();
      setStatus(W.warnings.length ? W.warnings.join(' · ') : 'Audio on. Play with the keys below, your computer keyboard (Play keys) or MIDI.');
      $('dmStart').textContent = 'Audio on'; $('dmStart').disabled = true;
      return true;
    })().catch(e => { setStatus('Audio did not start: ' + (e && e.message || e)); starting = null; return false; });
    return starting;
  }
  /* ---------- the FX routing graph plays (GUI-78 A5, the human: "add the routing diagrams") ----------
     The shell's routing card draws one wire model (fxModel, gui3.html fxGraph, patched by page.py to the demo's nine slots).
     Every 50 ms the wires as heard at the pad, with Prevent feedback's back edges held at 0, become the rack's graph
     (fx-chain.js setGraph). The sources and the filter are inside the voices here, one signal, so every wire leaving
     a per-voice box leaves 'in', and two into one module count once, at the higher level. */
  let graphSent = '';
  function routeGraph() {
    const M = window.GUI3_DEMO_HOOK.fxModel(); if (!M || !fxNode) return;   // the shell's own model (page.py's hook)
    /* GUI-80: the wires as the FX board hears them under the morph law (fx-board.js heard: Blend's weighted sum, with a cross-corner
       loop wire following the quantum pick; Quantum's one corner), so the sound follows what the board draws. The shell's own
       Heard (dominant corner, Prevent feedback's back edges held) only stands in where the board script is absent. */
    const HB = window.HordeFxBoard, W = dev.morph().weights;
    const items = HB ? HB.heard(M, W, quantumNow()) : M.shown(4, W, true), best = Object.create(null);   // 4: Heard (FxWires.HEARD)
    for (const it of items) { if (it.held || !(it.L > 0)) continue;
      const u = M.perVoice(it.w.u) ? 'in' : it.w.u, v = it.w.v; if (M.perVoice(v)) continue;   // into a source or filter: inside the voices
      const k = u + '>' + v; best[k] = Math.max(best[k] || 0, it.L); }
    const wires = Object.keys(best).map(k => { const [u, v] = k.split('>'); return { u, v, level: best[k] }; });
    const key = JSON.stringify(wires); if (key === graphSent) return; graphSent = key;
    fxNode.port.postMessage({ type: 'graph', g: { wires } });
  }
  let peakShown = 0, limitSaid = false;
  const taps = Object.create(null);
  let watched = [];
  function watch(ids) { watched = ids.slice(); for (const k in taps) if (watched.indexOf(k) < 0) delete taps[k];
    if (fxNode) fxNode.port.postMessage({ type: 'watch', ids: watched }); }

  /* ---------- a module's screen sees its slot through this (screens/host.js has the contract) ---------- */
  function screenHost(slot) {
    const byFx = Object.create(null);
    for (const r of DATA.params) if (r.target === 'rack' && r.fx_slot === slot) byFx[r.fx_key || '@' + r.fx_host] = r;
    const val = r => { const x = ENG.lawX(r, heard(r.key)); return r.law === 'step' && r.fx_values ? r.fx_values[x] : x; };
    return {
      slot,
      keys: () => Object.keys(byFx),
      row: k => byFx[k] || null,
      value: k => byFx[k] ? val(byFx[k]) : undefined,
      on: () => byFx['@on'] ? heard(byFx['@on'].key) >= 0.5 : true,
      set(k, x) {
        const r = byFx[k]; if (!r) return false;
        let v;
        if (r.law === 'step') { const i = r.fx_values ? r.fx_values.indexOf(x) : Math.round(x); if (i < 0 || i >= r.n) return false; v = r.n === 1 ? 0 : i / (r.n - 1); }
        else v = toV(r, x);
        screenWrite(r.key, v); return true;
      },
      begin: label => dev.begin(label || slot), end: () => dev.end(),
      tap: () => taps[slot] || null,
      sr: () => ctx ? ctx.sampleRate : 48000,
    };
  }
  function onFx(m) {
    if (m.type === 'meas') { if (measResolve) { const r = measResolve; measResolve = null; r(m); } return; }
    if (m.type === 'peak') { peakShown = m.v; const el = $('dmMeter'); if (el) { const db = 20 * Math.log10(Math.max(m.v, 1e-6)); el.style.width = Math.max(0, Math.min(100, (db + 60) / 66 * 100)) + '%'; el.classList.toggle('hot', db > -0.5 || m.limited > 0); el.title = m.limited ? 'The safety limiter is acting: the rack is louder than full scale' : ''; }
      if (m.limited && !limitSaid) { limitSaid = true; setStatus('The safety limiter at the output is acting: something in the rack is louder than full scale. Turn a module down, or Undo.'); }
      if (!m.limited) limitSaid = false; }
    else if (m.type === 'taps') { const now = performance.now(); for (const t of m.taps) { t.t = now; taps[t.id] = t; } }
    else if (m.type === 'latched') setStatus(m.name + ' produced a non-finite sample and was switched out (switch it on again to reset it).');
    else if (m.type === 'refused') setStatus(m.id + ' refused ' + m.k);
  }

  /* ---------- the 30 ms host tick: values, morph, rack ---------- */
  const SRC = ['osc1', 'osc2', 'sub', 'noise'];
  let base = null, lastSet = null;
  function levelOf(o) {   // a source (oscillator, sub or noise) that is off, muted, or not soloed while another is, is silent
    const solo = SRC.some(s => optOf(s + '.solo') === 'on');
    const on = optOf(o + '.on') === 'on' && optOf(o + '.mute') !== 'on' && (!solo || optOf(o + '.solo') === 'on');
    const w = fadeW(o + '.on');
    return on ? labX(ROW['mix.' + o], heard('mix.' + o)) + (w < 1 ? 20 * Math.log10(w) : 0) : -Infinity;
  }
  function tick() {
    if (pendingWires) applyWires();
    if (!running) return;
    for (const k of LAB) {
      let x;
      if (k === 'mix.osc1' || k === 'mix.osc2') x = levelOf(k.slice(4));
      else x = labX(ROW[k], heard(k));
      if (sent[k] !== x) { sent[k] = x; W.setCorners(k, [x, x, x, x]); }
    }
    // the Sub and the Noise (wt_sources.py's SOURCE_KEYS order); a level is a dB value, -Infinity (off, muted) is 0
    W.setSources(['mix.sub', 'sub.wave', 'sub.octave', 'sub.pulseWidth', 'sub.softness', 'sub.bumpHarmonic', 'sub.bumpAmount',
      'sub.bumpPhase', 'sub.bump2Harmonic', 'sub.bump2Amount', 'sub.bump2Phase', 'sub.pan', 'sub.env', 'mix.noise',
      'noise.type', 'noise.density', 'noise.rate', 'noise.length', 'noise.lfsrKeytrack', 'noise.colour', 'noise.pitch',
      'noise.pan', 'noise.env', 'sub.order', 'sub.semitones', 'sub.pitch', 'sub.fine', 'sub.startPhase', 'sub.keytrack',
      'sub.erode', 'sub.drive', 'sub.crunch', 'sub.character', 'sub.tone', 'noise.resonator', 'noise.feedback', 'noise.whisper',
      'noise.vowel', 'noise.wind', 'noise.gust', 'noise.filter', 'noise.cutoff', 'noise.resonance', 'noise.keytrack',
      'noise.spread'].map(k => k === 'mix.sub' || k === 'mix.noise' ? Math.pow(10, levelOf(k.slice(4)) / 20)
        : labX(ROW[k], heard(k))));
    W.setDevice('poly', Math.min(8, labX(ROW['voice.polyphony'], heard('voice.polyphony')) + 1));
    // GUI-92: the voicing and the glide, in wt_voice.py's GLIDE_KEYS order (steps go as their index), and the scale's mask
    const sc = Math.round(labX(ROW['glide.scale'], heard('glide.scale'))), mk = ROW['glide.scale'].masks[sc] || [];
    W.setGlide(['voice.mode', 'glide.law', 'glide.time', 'glide.rate', 'glide.lag', 'glide.spring', 'glide.damping',
      'glide.distance', 'glide.from', 'glide.quantize', 'glide.hysteresis', 'glide.stepTime', 'glide.root']
      .map(k => labX(ROW[k], heard(k))), Array.from({ length: 12 }, (_, i) => mk.includes(i) ? 1 : 0));
    W.setDevice('out', labX(ROW['out.level'], heard('out.level')));
    // GUI-88: the corner trim after the rack (out.trim, dB), blended by the morph like any level
    { const g = Math.pow(10, labX(ROW['out.trim'], heard('out.trim')) / 20); if (sent['out.trim'] !== g) { sent['out.trim'] = g; fxNode.port.postMessage({ type: 'trim', g }); } }
    // the morph: the pad's position (or the audible corner while morph is off) centres the engine's motion
    const m = dev.morph();
    if (!m.on) { base = { x: m.audible & 1, y: m.audible >> 1 }; lastSet = null; }
    else if (!lastSet || Math.abs(m.x - lastSet.x) > 1e-6 || Math.abs(m.y - lastSet.y) > 1e-6) base = { x: m.x, y: m.y };
    W.setMorph(base.x, base.y, quantumNow() ? 1 : 0);   // GUI-78 A7: the corner tables obey the law too (the engine's 1 = Quantum)
    W.tick();
    arpPump();
    if (m.on) {
      const hp = W.heard();
      if (Math.abs(hp.x - m.x) > 1e-4 || Math.abs(hp.y - m.y) > 1e-4) dev.setMorph({ x: hp.x, y: hp.y });
      const now = dev.morph(); lastSet = { x: now.x, y: now.y };
    }
    // the rack
    for (const k of FXK) {
      const v = heard(k), r = ROW[k], fw = r.fx_host === 'mix' || r.fx_host === 'dryWet' ? fadeW(k) : 1, sv = fw < 1 ? v + ':' + fw.toFixed(4) : v;
      if (fxSent[k] === sv) continue;
      fxSent[k] = sv;
      const id = r.fx_slot;
      if (r.fx_host === 'on') fxNode.port.postMessage({ type: 'on', id, on: v >= 0.5 });
      else if (r.fx_host === 'mix') fxNode.port.postMessage({ type: 'mix', id, v: ENG.lawX(r, v) * fw });   // GUI-82: fades in under Blend
      else if (r.fx_host === 'preset' || r.fx_host === 'dryWet') sluicePatch();
      else fxNode.port.postMessage({ type: 'set', id, k: r.fx_key, v: r.law === 'step' ? r.fx_values[ENG.lawX(r, v)] : ENG.lawX(r, v) });
    }
    // GUI-94 (the lead's probe of GUI-82): a module that mixes itself has no host mix row, so its fade goes on its own.
    for (const id of FADE_ONLY) { const w = fadeW(FX_ON[id]), sv = w.toFixed(4); if (fxSent['fade:' + id] === sv) continue;
      fxSent['fade:' + id] = sv; fxNode.port.postMessage({ type: 'fade', id, v: w }); }
  }
  // Sluice's Dry/Wet is relative to the preset's own mix (Sluice D-178): heard = g + (m − ½)(3u − 4u³), u = min(g, 1 − g).
  let sluiceLast = -1;
  function sluicePatch() {
    const P = window.HORDE_SLUICE_PRESETS, i = ENG.lawX(ROW['fx.sluice.preset'], heard('fx.sluice.preset'));
    const g = ENG.lawX(ROW['fx.sluice.dryWet'], heard('fx.sluice.dryWet')) * fadeW('fx.sluice.dryWet'), p = JSON.parse(JSON.stringify(P[i].patch));   // GUI-82
    const mOwn = typeof p.mix === 'number' ? p.mix : 1, u = Math.min(g, 1 - g);
    p.mix = clamp01(g + (mOwn - 0.5) * (3 * u - 4 * u * u * u));
    fxNode.port.postMessage({ type: 'patch', id: 'sluice', p, glide: i === sluiceLast ? 30 : 0 });
    sluiceLast = i;
  }

  /* ---------- presets: four corners into the shell, the rest into the engine ---------- */
  /* ---------- what a preset holds beyond the lab's corner values (GUI-87, demo-presets.js) ----------
     The lab's presets only write the lab's rows. The Sub, the Noise, the FX rack and the FX wires are the shell's, so a preset
     that uses them says so (`x`), and EVERY preset load first puts those back to their defaults (the rack's own: Scape on, the
     rest off, the default chain), so one preset's FX never leaks into the next. */
  const SHELL_KEYS = DATA.params.filter(r => /^(sub|noise)\./.test(r.key) || r.key === 'mix.sub' || r.key === 'mix.noise' || (r.target === 'rack' && r.fx_slot)).map(r => r.key);
  function resetShell() {
    for (const k of SHELL_KEYS) { const r = ROW[k]; if (!r || r.class === 'D' || r.default_v === undefined) continue;
      for (let c = 0; c < 4; c++) if (Math.abs(dev.corner(k, c) - r.default_v) > 1e-9) dev.set(k, r.default_v, { corner: c }); }
    pendingWires = { reset: true, wires: null };
    applyWires();
  }
  let pendingWires = null;
  function rowV(r, x) {
    if (typeof x === 'string') { const i = (r.options || []).findIndex(o => String(o).toLowerCase() === x.toLowerCase()); if (i < 0) throw new Error('preset: no option ' + x + ' on ' + r.key); return toV(r, i); }
    return toV(r, x);
  }
  function applyExtras(X, name) {
    if (!X) return;
    for (const k in X.rows || {}) { const r = ROW[k]; if (!r) { console.warn('[horde demo] preset row missing: ' + k); continue; }
      const vals = Array.isArray(X.rows[k]) ? X.rows[k] : [0, 1, 2, 3].map(() => X.rows[k]);
      for (let c = 0; c < 4; c++) dev.set(k, rowV(r, vals[c]), { corner: c, label: 'Preset: ' + name }); }
    // GUI-93: with no wires of its own the preset still gets the default chain again, now that its module switches are set,
    // so the chain runs through the modules it turns on and benches the rest
    pendingWires = { reset: true, wires: X.wires || null }; applyWires();
  }
  // The routing model is the shell's (made with the FX page); set a preset's wires as soon as it exists. The default chain: every source
  // to Filter 1, Filter 1 to Filter 2, Filter 2 through the modules in order to Out, 100 % at every corner. GUI-93 (the human: "bench
  // all the FX modules that aren't in use in any corner instead of leaving the full bypassed progression"): only the modules whose
  // power row is on at one corner or more join the chain; the others get no wires, so the board shows them in its bank (GUI-80). FX_ON is the module's power row (above).
  const inUse = id => !FX_ON[id] || [0, 1, 2, 3].some(c => dev.corner(FX_ON[id], c) > 0.5);
  function applyWires() {
    const M = window.GUI3_DEMO_HOOK.fxModel(), p = pendingWires; if (!M || !p) return; pendingWires = null;
    M.wires.slice().forEach(w => { for (let c = 0; c < 4; c++) M.setLevel(w.u, w.v, c, null); });
    const put = (u, v, lv) => { for (let c = 0; c < 4; c++) M.setLevel(u, v, c, lv[c] > 0 ? lv[c] : null); };
    const src = M.nodes.filter(n => n.kind === 'in').map(n => n.id), mods = M.nodes.filter(n => n.kind === 'mod' && !n.voice).map(n => n.id), all = [1, 1, 1, 1];
    src.forEach(u => put(u, 'f1', all)); put('f1', 'f2', all);
    if (p.wires) p.wires.forEach(([u, v, lv]) => put(u, v, lv));
    else { const chain = ['f2'].concat(mods.filter(inUse), ['out']); chain.slice(0, -1).forEach((u, i) => put(u, chain[i + 1], all)); }
  }

  // GUI-78 A17: no preset moves the morph (ADR-425 R2, B737), so A2's "open still" handling is gone; the pad moves by hand.
  function loadPreset(id) {
    const P = W.load(id);
    dev.setMorph({ on: true, x: P.puck[0], y: P.puck[1] });
    dev.begin('Preset: ' + P.name);
    try {
      for (const k in P.cv) {
        const r = ROW[k]; if (!r) continue;
        for (let c = 0; c < 4; c++) dev.set(k, toV(r, P.cv[k][c]), { corner: c, label: 'Preset: ' + P.name });
      }
      resetShell(); applyExtras(W.extras(id), P.name);   // GUI-87: the Sub, Noise, FX rows and FX wires a preset holds
      for (const o of SRC) {
        for (let c = 0; c < 4; c++) dev.set(o + '.mute', 0, { corner: c });
        if (o === 'osc1') for (let c = 0; c < 4; c++) dev.set('osc1.on', 1, { corner: c });
      }
      // GUI-78 A6 (the human: "Arp isn't actually functioning"): the Arp's three power switches are Structural rows, which
      // follow the pad's owner corner, so a click wrote one corner while the morph heard another and the Arp stayed off.
      // A module's switch should not morph: each is made Exempt (MO-12), one value at every corner, in the preset's step.
      for (const k of ARP_SWITCHES) if (ROW[k] && dev.mode(k) !== 'exempt') dev.setMode(k, 'exempt');
      // GUI-78 A16 (the human: "blend mode (linear/spectral log) should probably be a global setting instead of per-corner"):
      // each oscillator's Blend (oscN.wt.law) is made Exempt the same way, one value at every corner (corner A's, MO-12).
      for (const k of ['osc1.wt.law', 'osc2.wt.law']) if (ROW[k] && dev.mode(k) !== 'exempt') dev.setMode(k, 'exempt');
      // GUI-91: the four corners are named "<preset> · A" to D and become the saved baseline (Revert, the edited mark), in the load's step
      if (!dev.saveAll(P.name).ok) dev.saveAll(P.name.slice(0, 20));
    } finally { dev.end(); }
    base = { x: P.puck[0], y: P.puck[1] }; lastSet = null;
    libRecent = [id].concat(libRecent.filter(x => x !== id));
    const d = W.bankList().find(b => b.id === id);
    $('dmDesc').textContent = (d ? d.desc : '');
    showRoutes();
    for (const k in sent) delete sent[k];
  }
  function showRoutes() {
    const rs = W.routes(), el = $('dmRoutes'); if (!el) return;
    el.textContent = rs.length ? 'Routes: ' + rs.map((r, i) => `R${i + 1} ${r.srcName} → ${r.label}`).join(' · ') : 'No routes.';
  }

  /* ---------- GUI-91: the morph corner library ----------
     The human, 2026-12-15: "each time a preset enters the system, I want all four of its corners to enter the morph corner
     library, so you can load corners from different presets independently". Every preset in the bank is in the library as
     four corners, read with HordeWT.peek (no load); the presets you have loaded come first. Click a corner's name in the
     morph panel, then a preset's A B C D, to load that one corner into it. A library corner is what the preset defines at
     that corner: the lab's rows, the Sub, the Noise and the rack's rows (defaults overlaid with the preset's own), its corner
     tables and its FX wires at that corner. The values are one undo step; the tables and wires are engine and routing state,
     not on Undo (as a table pick and a wire edit are today). Exempt rows (one value at every corner) and a locked corner are
     left alone. The preset's mod routes and drawn LFO shapes belong to the whole patch, not a corner, so they do not come. */
  function libCorners(id) {
    const P = W.peek(id), X = W.extras(P.id) || {}, out = [];
    for (let c = 0; c < 4; c++) {
      const rows = {};
      for (const k of SHELL_KEYS) { const r = ROW[k]; if (r && r.class !== 'D' && r.default_v !== undefined) rows[k] = r.default_v; }
      for (const k in P.cv) { const r = ROW[k]; if (r && r.class !== 'D') rows[k] = toV(r, P.cv[k][c]); }
      for (const k in X.rows || {}) { const r = ROW[k]; if (!r || r.class === 'D') continue;
        const vals = Array.isArray(X.rows[k]) ? X.rows[k] : [0, 1, 2, 3].map(() => X.rows[k]); rows[k] = rowV(r, vals[c]); }
      for (const o of SRC) if (ROW[o + '.mute']) rows[o + '.mute'] = 0;   // as loadPreset: every source unmuted, Osc 1 on
      if (ROW['osc1.on']) rows['osc1.on'] = 1;
      out.push({ pid: P.id, preset: P.name, c, rows, tables: P.tables ? P.tables.map(row => row[c]) : null,
        wires: X.wires ? X.wires.map(([u, v, lv]) => [u, v, lv[c]]) : null });
    }
    return out;
  }
  // one corner's FX wires, as applyWires lays a whole preset's: sources to Filter 1, Filter 1 to Filter 2, then the preset's own
  // wires, else the default chain through every module to Out
  function putCornerWires(t, wires) {
    const M = HOOK.fxModel(); if (!M) return false;
    M.wires.slice().forEach(w => M.setLevel(w.u, w.v, t, null));
    const src = M.nodes.filter(n => n.kind === 'in').map(n => n.id), mods = M.nodes.filter(n => n.kind === 'mod' && !n.voice).map(n => n.id);
    src.forEach(u => M.setLevel(u, 'f1', t, 1)); M.setLevel('f1', 'f2', t, 1);
    if (wires) wires.forEach(([u, v, L]) => { if (L > 0) M.setLevel(u, v, t, L); });
    else { const chain = ['f2'].concat(mods, ['out']); chain.slice(0, -1).forEach((u, i) => M.setLevel(u, chain[i + 1], t, 1)); }
    return true;
  }
  function loadCorner(id, c, t) {
    const L = 'ABCD', locks = HOOK.locks() || [];
    if (locks[t]) { setStatus('Corner ' + L[t] + ' is locked: nothing loaded.'); return null; }
    const e = libCorners(id)[c], name = e.preset + ' · ' + L[c];
    let n = 0, kept = 0;
    dev.begin('Corner ' + L[t] + ': ' + name);
    try { for (const k in e.rows) { if (dev.mode(k) === 'exempt') { kept++; continue; } dev.set(k, e.rows[k], { corner: t }); n++; }
      if (!dev.savePreset(t, name).ok) dev.savePreset(t, name.slice(-24));   // names the corner and makes it its saved baseline, in this step
    } finally { dev.end(); }
    if (e.tables) e.tables.forEach((tid, o) => { if (tid) W.setTable(o, t, tid); });
    putCornerWires(t, e.wires);
    setStatus('Corner ' + L[t] + ' is now ' + name + ': ' + n + ' values (one undo step' + (kept ? '; ' + kept + ' global rows kept' : '') + '), its tables and its FX wires.');
    return { n, kept };
  }
  let libPop = null;
  function closeLib() { if (libPop) { libPop.remove(); libPop = null; document.removeEventListener('pointerdown', libOutside, true); document.removeEventListener('keydown', libKey, true); } }
  function libOutside(e) { if (libPop && !libPop.contains(e.target)) closeLib(); }
  function libKey(e) { if (e.key === 'Escape') { e.stopPropagation(); closeLib(); } }
  function openLib(t, anchor) {
    closeLib();
    const all = W.bankList(), order = libRecent.map(id => all.find(b => b.id === id)).filter(Boolean).concat(all.filter(b => !libRecent.includes(b.id)));
    const pop = libPop = document.createElement('div'); pop.className = 'dm-lib'; pop.setAttribute('role', 'dialog'); pop.setAttribute('aria-label', 'Corner library: load into corner ' + 'ABCD'[t]);
    pop.innerHTML = '<p class="dm-lib-h">Load into corner <b>' + 'ABCD'[t] + '</b> <span>' + all.length * 4 + ' corners from ' + all.length + ' presets</span></p>'
      + '<input type="search" class="dm-lib-q" placeholder="Search presets" aria-label="Search presets"><div class="dm-lib-list"></div>';
    const list = pop.querySelector('.dm-lib-list'), q = pop.querySelector('.dm-lib-q');
    function fill() { const f = q.value.trim().toLowerCase(); list.textContent = '';
      order.filter(b => !f || b.name.toLowerCase().includes(f)).forEach(b => { const r = document.createElement('div'); r.className = 'dm-lib-row';
        const nm = document.createElement('span'); nm.textContent = b.name + (libRecent.includes(b.id) ? ' ·  loaded' : ''); r.appendChild(nm);
        for (let c = 0; c < 4; c++) { const k = document.createElement('button'); k.type = 'button'; k.textContent = 'ABCD'[c]; k.dataset.pid = b.id; k.dataset.c = c;
          k.title = 'Load ' + b.name + ', corner ' + 'ABCD'[c] + ', into corner ' + 'ABCD'[t]; r.appendChild(k); }
        list.appendChild(r); }); }
    q.addEventListener('input', fill); fill();
    list.addEventListener('click', e => { const k = e.target.closest('button[data-pid]'); if (!k) return; loadCorner(k.dataset.pid, +k.dataset.c, t); closeLib(); });
    document.body.appendChild(pop);
    const a = anchor.getBoundingClientRect(); pop.style.left = Math.max(8, Math.min(innerWidth - pop.offsetWidth - 8, a.left)) + 'px';
    pop.style.top = Math.max(8, Math.min(innerHeight - pop.offsetHeight - 8, a.bottom + 4)) + 'px';
    q.focus();
    document.addEventListener('pointerdown', libOutside, true); document.addEventListener('keydown', libKey, true);
  }
  { const host = $('cornersHost');
    if (host) host.addEventListener('click', e => { const nm = e.target.closest('.cname'); if (!nm) return; const row = nm.closest('.hd-crow');
      const t = [...host.querySelectorAll('.hd-crow')].indexOf(row); if (t >= 0) openLib(t, nm); });
    const titles = () => host && host.querySelectorAll('.hd-crow .cname').forEach((nm, i) => { if (!nm.dataset.lib) { nm.dataset.lib = '1'; nm.setAttribute('role', 'button'); nm.tabIndex = 0;
      nm.addEventListener('keydown', e => { if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); openLib(i, nm); } }); }
      nm.title = (nm.textContent || 'Empty') + ' · click to load a corner from the library'; });
    titles(); setInterval(titles, 1000); }
  window.GUI3_CORNER_LIB = { open: openLib, load: loadCorner, corners: libCorners, size: () => W.bankList().length * 4 };

  /* ---------- gain staging (GUI-88; ADR-430, B748) ----------
     MATCH CORNERS (ruling 1, the lead's readings R1 to R5): each corner is played alone (the pad on it) through the rack
     on OU-2's chord (C4 E4 G4 B4, velocity 0.85, 3 s held), with the output muted, and measured at the rack's output
     before the trim: BS.1770-4 K-weighted, stereo, ungated (the FX worklet's meter). The target is the median of the
     corners that sound (the mean of the middle two); a corner below -70 LUFS (BS.1770's own absolute gate) is silent,
     gets no trim and is left out of the median, so the button never makes a silent corner loud. Each unlocked sounding
     corner's out.trim is written once, as one undo step; nothing follows the signal afterwards (R3), so a corner turned
     down after a press stays down until the next press. A locked corner is measured, not trimmed, and named.
     It runs live rather than offline: the engine is one worklet with its own table workers, so the measure borrows it,
     about 3.5 s a corner, and puts the pad, the volume and the notes back after. */
  const SILENT = -70, CHORD = [60, 64, 67, 71];
  let measuring = false, lastMatch = null, measResolve = null;
  const sleep = ms => new Promise(r => setTimeout(r, ms));
  function lufsOf(m) { const t = m.n ? (m.ms[0] + m.ms[1]) / m.n : 0; return t > 0 ? -0.691 + 10 * Math.log10(t) : -Infinity; }
  function median(xs) { const a = xs.slice().sort((p, q) => p - q), n = a.length; return n % 2 ? a[(n - 1) / 2] : (a[n / 2 - 1] + a[n / 2]) / 2; }
  async function measureCorner(c) {
    dev.setMorph({ x: c & 1, y: c >> 1 }); await sleep(120);                 // two ticks: the rows and the tables reach the sound
    fxNode.port.postMessage({ type: 'meas', on: true });
    CHORD.forEach((k, i) => W.noteOn('gm' + i, k, 0.85));
    await sleep(3000);
    const got = new Promise(r => { measResolve = r; }); fxNode.port.postMessage({ type: 'meas', on: false });
    const m = await got; CHORD.forEach((k, i) => W.noteOff('gm' + i));
    for (let t = 0; t < 40 && peakShown > 1e-4; t++) await sleep(60);       // the tail dies before the next corner (2.4 s at most)
    return lufsOf(m);
  }
  async function matchCorners() {
    if (measuring) return;
    if (!running && !(await start())) return;
    const m0 = dev.morph(); if (!m0.on) { setStatus('Match corners needs morph on: each corner is played alone, with the pad on it'); return; }
    measuring = true; paintGain();
    const pos = { x: m0.x, y: m0.y }, vol = volDb; if (master) master.gain.setTargetAtTime(0, ctx.currentTime, 0.01);
    panicAll(); await sleep(200);
    const lu = [];
    try { for (let c = 0; c < 4; c++) { setStatus('Match corners: measuring corner ' + 'ABCD'[c] + ' (output muted)…'); lu.push(await measureCorner(c)); } }
    finally { dev.setMorph({ x: pos.x, y: pos.y }); setVol(vol); measuring = false; }
    const sound = [0, 1, 2, 3].filter(c => lu[c] > SILENT), locks = (window.GUI3_DEMO_HOOK.locks && window.GUI3_DEMO_HOOK.locks()) || [];
    const pre = lu;   // the meter reads before the trim, so these are the corners untrimmed and the new trim replaces the old
    if (!sound.length) { lastMatch = { lu: pre, target: null, trims: [null, null, null, null] }; paintGain(); setStatus('Match corners: every corner is silent at the rack’s output; nothing written'); return; }
    const target = median(sound.map(c => pre[c])), r = ROW['out.trim'], trims = [null, null, null, null], skipped = [];
    dev.begin('Match corners');
    for (const c of sound) { const d = Math.max(r.lo, Math.min(r.hi, target - pre[c])); if (locks[c]) { skipped.push(c); continue; } trims[c] = d; dev.set('out.trim', toV(r, d), { corner: c }); }
    dev.end();
    lastMatch = { lu: pre, target, trims }; paintGain();
    setStatus('Match corners: target ' + target.toFixed(1) + ' LUFS (the median corner); trims written as one undo step'
      + (skipped.length ? ' · locked, not trimmed: ' + skipped.map(c => 'ABCD'[c]).join(', ') : '')
      + ([0, 1, 2, 3].some(c => !(lu[c] > SILENT)) ? ' · silent, left alone: ' + [0, 1, 2, 3].filter(c => !(lu[c] > SILENT)).map(c => 'ABCD'[c]).join(', ') : ''));
  }
  // what the gain panel shows: each corner's measured loudness after the rack and its trim now, and WT-16's counters
  function paintGain() {
    const el = $('dmGain'), b = $('dmMatch'); if (!el) return;
    if (b) { b.disabled = measuring; b.textContent = measuring ? 'Measuring…' : 'Match corners'; }
    const r = ROW['out.trim'], f = x => (x > 0 ? '+' : '') + x.toFixed(1);
    const cells = [0, 1, 2, 3].map(c => { const lu = lastMatch && lastMatch.lu[c], t = labX(r, dev.corner('out.trim', c));
      return '<b style="color:var(--c' + 'ABCD'[c] + ')">' + 'ABCD'[c] + '</b> ' + (lu === undefined || lu === null ? '—' : lu > SILENT ? lu.toFixed(1) + ' LUFS' : 'silent') + ' · trim ' + f(t) + ' dB'; });
    const wt = [0, 1].map(o => { const k = W.wt16 && W.wt16(o); return k ? 'Osc ' + (o + 1) + ' ' + k.lim + ' limited, ' + k.cap + ' capped' + (k.mode === 'lin' ? ' (between frames ' + k.limB + ', ' + k.capB + ')' : '') : ''; }).filter(Boolean);
    el.innerHTML = cells.join(' &nbsp; ') + (lastMatch && lastMatch.target !== null ? ' &nbsp;→ target ' + lastMatch.target.toFixed(1) + ' LUFS' : '')
      + (wt.length ? '<br><span class="hd-hint">WT-16 (each oscillator’s loudness levelling, last table set): ' + wt.join(' · ') + '</span>' : '');
  }
  setInterval(() => { if (!measuring) paintGain(); }, 500);
  // before a measure: every key, every arp voice and every timed event let go (the Arp waits while measuring, below)
  function panicAll() { for (const [k, n] of held) noteOff('k' + k, n); held.clear(); W.clearTimed(); for (const v of arpVoices) W.noteOff(v); arpVoices.clear(); }

  /* ---------- notes ---------- */
  const KEYS = 'awsedftgyhujkolp;\''.split(''), held = new Map();
  let octave = 4, playKeys = false, vel = 0.85;
  // A key the player presses goes to the Arp while its module is on (the shell's Arp page, arp.enabled), else straight
  // to the voices.
  function noteOn(id, note, v) {
    if (measuring) return;   // GUI-88: Match corners has the voices
    if (!running) { start().then(ok => ok && noteOn(id, note, v)); return; }
    keyLit(note, true);
    if (arpOn()) arpIn({ t: 'on', s: 0, ref: id, key: note, vel: Math.max(1, Math.round((v || vel) * 127)), ch: 0 });
    else W.noteOn(id, note, v || vel);
  }
  function noteOff(id, note) {
    if (note !== undefined) keyLit(note, false);
    if (arpRefs.has(id)) { arpRefs.delete(id); arpIn({ t: 'off', s: 0, ref: id }); } else W.noteOff(id);
  }

  /* ---------- the Arp: its own core (the Arp lab's ArpCore, cut at build time), driven ahead of the audio clock as the
     Arp lab drives it: 128-sample blocks up to 60 ms ahead, each event played at its own time on the wavetable engine.
     Its settings are the Arp page's rows, read as the shell shows them (so they morph with everything else). */
  const AR = window.HordeArp, ARB = 128, AHEAD = 0.12, arpRefs = new Set(), arpVoices = new Set();
  const arp = { core: null, host: null, sr: 0, t0: 0, next: 0, q: [], on: false };
  const ARP_KEYS = AR.ARP_PARAMS.params;
  function arpSettings() {
    const S = {};
    for (const p of ARP_KEYS) {
      const r = ROW['arp.' + p.key];
      if (!r) { S[p.key] = p.default; continue; }
      const v = heard('arp.' + p.key);
      if (r.law === 'step') {
        const i = ENG.lawX(r, v);
        S[p.key] = p.type === 'bool' ? r.options[i] === 'on' : p.type === 'enum' ? (p.values ? p.values[i] : r.options[i]) :   // pattern and rate take values_from the bank; the shell's options are those ids
           (r.lo !== undefined ? r.lo : 0) + i;
      } else S[p.key] = Math.round(ENG.lawX(r, v));
    }
    return S;
  }
  const arpOn = () => !!(ROW['arp.enabled'] && optOf('arp.enabled') === 'on');
  function arpIn(ev) { if (ev.t === 'on') arpRefs.add(ev.ref); arp.q.push(ev); if (arp.q.length > 512) arp.q.splice(0, 256); }
  /* GUI-90: Chord sound at "arp only" drops the chord stage's own notes (the core tags them stream "chord") at this door;
     the arp still reads the chord set inside the core. A dropped note's id is remembered so its off is dropped too; a
     switch flipped while chord notes sound lets those end normally (their ids are in arpVoices, not chordMuted). */
  const chordMuted = new Set();
  const chordHeard = () => !(ROW['arp.chord_heard'] && optOf('arp.chord_heard') === 'arp only');
  function arpFire(e, when) {   // GUI-78 A14: `when` (audio-clock seconds) goes to the worklet's queue; without it, now
    const id = 'a' + e.ref.id;
    if (e.t === 'on' && e.stream === 'chord' && !chordHeard()) { chordMuted.add(id); return; }
    if (e.t === 'off' && chordMuted.delete(id)) return;
    if (e.t === 'panic') chordMuted.clear();
    if (e.t === 'on') { arpVoices.add(id); when === undefined ? W.noteOn(id, e.key, e.vel / 127) : W.noteAt(id, e.key, e.vel / 127, when); }
    else if (e.t === 'off') { arpVoices.delete(id); when === undefined ? W.noteOff(id) : W.noteOffAt(id, when); }
    else if (e.t === 'panic') { W.clearTimed(); for (const v of arpVoices) W.noteOff(v); arpVoices.clear(); }
  }
  function arpPump() {
    if (!running || measuring) return;   // GUI-88: the Arp waits while Match corners measures
    const on = arpOn();
    if (!arp.core) { arp.sr = Math.round(ctx.sampleRate); arp.core = new AR.ArpCore(); arp.core.prepare(arp.sr, ARB);
      arp.host = AR.simHost({ sr: arp.sr, bpm: 120, playing: false }); arp.t0 = ctx.currentTime + 0.05; arp.next = 0; }
    if (!on && arp.on) {   // the module switched off: every note it holds ends now (the Arp's T4)
      W.clearTimed(); for (const e of arp.core.reset()) arpFire(e);
      for (const v of arpVoices) W.noteOff(v); arpVoices.clear(); arpRefs.clear(); arp.q.length = 0; chordMuted.clear();
    }
    arp.on = on;
    if (!on) { arp.t0 = ctx.currentTime + 0.05; arp.next = 0; return; }
    if (ctx.currentTime - (arp.t0 + arp.next / arp.sr) > 0.5) arp.t0 = ctx.currentTime - arp.next / arp.sr;   // a throttled tab skips ahead
    const S = arpSettings();
    let guard = 0;
    while (arp.t0 + arp.next / arp.sr < ctx.currentTime + AHEAD && guard++ < 64) {
      const at = arp.next, evs = arp.core.process({ n: ARB, transport: arp.host.at(at), settings: S, scale: { root: 0, mask: 0 }, in: arp.q.splice(0) });
      for (const e of evs) arpFire(e, arp.t0 + (at + e.s) / arp.sr);
      arp.next += ARB;
    }
  }
  document.addEventListener('keydown', e => {
    if (!playKeys || e.metaKey || e.ctrlKey || e.altKey || e.repeat) return;
    const t = e.target; if (t && (t.tagName === 'INPUT' || t.tagName === 'SELECT' || t.tagName === 'TEXTAREA' || t.isContentEditable)) return;
    const k = e.key.toLowerCase();
    if (k === 'z') { octave = Math.max(1, octave - 1); setOct(); e.preventDefault(); return; }
    if (k === 'x') { octave = Math.min(7, octave + 1); setOct(); e.preventDefault(); return; }
    const i = KEYS.indexOf(k); if (i < 0) return;
    e.preventDefault(); e.stopPropagation();
    if (held.has(k)) return;
    const note = 12 * octave + i; held.set(k, note); noteOn('k' + k, note);
  }, true);
  document.addEventListener('keyup', e => { const k = e.key.toLowerCase(); if (!held.has(k)) return; noteOff('k' + k, held.get(k)); held.delete(k); }, true);
  window.addEventListener('blur', () => { for (const [k, n] of held) noteOff('k' + k, n); held.clear(); });
  function setOct() { const el = $('dmOct'); if (el) el.textContent = 'C' + (octave - 1); buildKeys(); }
  async function midi() {
    if (!navigator.requestMIDIAccess) return setStatus('This browser has no Web MIDI.');
    try {
      const acc = await navigator.requestMIDIAccess();
      const bind = () => { let n = 0; acc.inputs.forEach(inp => { n++; inp.onmidimessage = ev => { const [s, d1, d2] = ev.data, t = s & 0xf0;
        if (t === 0x90 && d2 > 0) noteOn('m' + d1, d1, d2 / 127); else if (t === 0x80 || (t === 0x90 && d2 === 0)) noteOff('m' + d1, d1); }; });
        setStatus(n ? `MIDI: listening to ${n} input${n > 1 ? 's' : ''}.` : 'MIDI is allowed, but no input is connected.'); };
      acc.onstatechange = bind; bind();
    } catch (e) { setStatus('MIDI is not available on this page (' + (e && e.message || e) + '). The keyboard still plays.'); }
  }

  /* ---------- the voices, for the Specimen and the phase rings (GUI-78 A5, the human: "The specimen ripples aren't
     hooked up to the notes") ----------
     The shell's Specimen strikes from dev.feed(), which reads window.GUI3_FEED before the engine's frame (device.js,
     GUI-34): { t: 'vz', peak, act, env, gates, r }. The stub plays no notes, so on main it stays still. Here the frame
     comes from the wavetable engine's own voice report (wt-api.js voices(), the lab's stats poll), polled at most once a
     frame. A value the shell's self-check assigns still wins until it assigns null. */
  let feedSet, feedAt = -1, feedNow = null;
  function feed() {
    if (feedSet !== undefined && feedSet !== null) return feedSet;
    if (!running) return null;
    const f = performance.now(); if (f - feedAt < 12) return feedNow; feedAt = f;   // one read per frame, however often it is asked
    W.poll(); const vs = W.voices(); if (!vs.length) return (feedNow = null);
    let env = 0, r = 0; const gates = [];
    for (const v of vs) { if (v.gate) gates.push(Math.round(v.note)); if (v.env > env) { env = v.env; r = v.R1; } }
    return (feedNow = { t: 'vz', peak: W.peak(), act: vs.length, env, gates, r });
  }
  Object.defineProperty(window, 'GUI3_FEED', { configurable: true, get: feed, set: v => { feedSet = v; } });

  /* ---------- each Osc page's phase ring and corner tables (GUI-78 A5, the human: "there needs to be a kuramoto circle
     diagram with XY linked to detune/coupling on each osc. And I can't select wavetables.") ----------
     The ring is the bundle's own (RingXY over Viz.kuramoto, ADR-156: the oscillator's direct control): X is Detune and Y
     is Coupling, each at its knob's travel, so the ring and the knobs are one value. A drag is one undo step and writes
     the owner corner, as a knob does. It draws the swarm of the loudest held voice as the engine reports it
     (wt-api.js voices(): each member's phase); with no voice it runs a SAMPLE swarm at the settings and says so. GUI 3's
     own ring (oscRing) also drives Cross-mod, a row the wavetable engine does not have, so the demo mounts this one.
     Under it, one table per corner, A to D, from the factory set: the engine's corner tables (wt-api.js setTable), which
     a preset load replaces. They are the engine's state, not the shell's: no undo, not saved. */
  const HZ = window.Horde, RINGS = Object.create(null), KMAX = 4, SPREAD = 1.4;
  function ringWrite(key, v) {
    return screenWrite(key, v);   // the owner-corner rule, as above
  }
  function ringFrame(cv, v, pid) {
    const o = v.osc, src = 'osc' + (o + 1), kd = v.keys.detune, kc = v.keys.coupling, ku = v.keys.unison;
    // GUI-96: one ring, viewer and corner tables per PLACE (the Osc page and Main's deck tab both draw an oscillator's picture).
    // Keyed by the oscillator alone, whichever drew first kept them, and the Osc page fell back to its plain picture.
    const rk = src + '@' + pid;
    let R = RINGS[rk];
    if (!R || !R.cv.isConnected) {
      const well = cv.closest('.vz-well') || cv.parentElement; if (!well || !well.parentElement) return;
      const box = document.createElement('div'); box.className = 'dm-ring';
      const rc = document.createElement('canvas'); rc.className = 'vz-cv'; rc.setAttribute('role', 'slider'); rc.setAttribute('aria-label', 'Phase ring: Detune × Coupling');
      const cap = document.createElement('span'); cap.className = 'hd-hint';
      const wt = window.GUI3_WT && window.GUI3_WT.mount ? window.GUI3_WT.mount(src, pid) : null;   // GUI-86: GUI 3's own viewer and corner tables, bound to the engine
      box.append(rc, cap); well.parentElement.insertBefore(box, well.nextSibling);
      if (wt) { well.parentElement.insertBefore(wt.el, well); well.hidden = true; }
      R = RINGS[rk] = { cv: rc, cap, st: { x: 0, y: 0, sx: 0 }, live: { drag: false, hover: false }, held: false, sw: null, n: 0, last: null };
      HZ.RingXY(rc, R.st, (s, info) => {
        R.live = info;
        if (info.drag && !R.held) { R.held = true; dev.begin('Osc ' + (o + 1) + ' · ring (drag)'); }
        if (info.drag) { ringWrite(kd, clamp01(s.x)); ringWrite(kc, clamp01(s.y)); }
        if (!info.drag && R.held) { R.held = false; dev.end(); }
      });
    }
    if (!R.live.drag) { R.st.x = dev.shown(kd); R.st.y = dev.shown(kc); }
    // the engine's swarm: the loudest held voice's members (phases relative to the swarm's own, so the ring turns with it)
    let vs = null; if (running) { const all = W.voices().filter(x => x.gate); for (const x of all) if (!vs || x.env > vs.env) vs = x; }
    let phase, tag;
    if (vs && (o === 0 ? vs.U1 : vs.U2) > 0) {
      const U = (o === 0 ? vs.U1 : vs.U2) | 0, ph = o === 0 ? vs.ph1 : vs.ph2; phase = Array.from(ph.subarray(0, U)); R.last = phase; tag = 'engine, note ' + Math.round(vs.note);
    } else {
      const m = Math.max(1, Math.round(ENG.lawX(ROW[ku], dev.shown(ku))) || 1);
      if (!R.sw || R.n !== m) { R.n = m; R.sw = HZ.Synth.ring(7, m); }
      if (!S_reduce()) R.sw.step(1 / 60, (R.st.y - .5) * 2 * KMAX, R.st.x * SPREAD);
      phase = R.sw.phase; tag = 'SAMPLE swarm (no note held)';
    }
    if (!R.cv.clientWidth) return;
    const coh = HZ.Viz.kuramoto(R.cv, { phase, xy: R.st, drag: R.live.drag });
    const d = k => ENG.display(ROW[k], dev.shown(k));
    const t = R.live.drag ? 'DRAG · ↔ Detune ' + d(kd) + ' · ↕ Coupling ' + d(kc) : 'Detune ' + d(kd) + ' · Coupling ' + d(kc) + ' · ' + tag;
    if (R.cap.textContent !== t) R.cap.textContent = t;
    R.cv.setAttribute('aria-valuetext', 'Detune ' + d(kd) + ', Coupling ' + d(kc) + ', Coherence ' + (+coh || 0).toFixed(2));
  }
  /* ---------- the wavetable viewer and corner tables (GUI-86): GUI 3's own (GUI-84, the master's WtViewer and CornerTables),
     bound to this engine through GUI3_WT.bind, in place of the demo's own row of tiles and menu (GUI-78 A8), which the
     master's CornerTables was drawn from. The tables are the engine's (the factory set plus any a preset built), each as
     its 16 display frames; a pick writes the engine's corner table (wt-api.js setTable): engine state, not the shell's, so
     a preset load replaces it, there is no undo and it is not saved, as before. Frame, Sync ratio and Bend are the device's
     own rows (oscN.wt.frame, .sync, .bend), each a 0..1 position, written by the owner-corner rule as a knob is. ---------- */
  const NFR = 16, NPT = 128, FRAMES = new Map();
  function framesOf(id) {
    let f = FRAMES.get(id); if (f) return f; const t = W.table(id); if (!t) return null;
    f = []; for (let i = 0; i < NFR; i++) f.push(t.disp.subarray(i * NPT, (i + 1) * NPT)); FRAMES.set(id, f); return f;
  }
  let wtList = null, wtKey = '';
  function wtTables() {   // the factory set, then any corner's own table (a preset's capture), each once
    const fact = W.tables(), ids = fact.map(t => t.id).concat(W.cornerTables(0), W.cornerTables(1)), key = ids.join();
    if (key === wtKey) return wtList; wtKey = key; const seen = new Set(); wtList = [];
    for (const id of ids) { if (seen.has(id)) continue; seen.add(id); const t = W.table(id), fr = framesOf(id); if (t && fr) wtList.push({ id, name: t.name, frames: fr }); }
    return wtList;
  }
  const wtKeyOf = (o, k) => 'osc' + (o + 1) + '.wt.' + k;
  if (window.GUI3_WT) window.GUI3_WT.bind({
    name: 'The engine’s tables · a pick is not saved',
    tables: wtTables,
    corners: o => W.cornerTables(o),
    onTable: (o, c, id) => { if (W.setTable(o, c, id)) setStatus('Osc ' + (o + 1) + ', corner ' + 'ABCD'[c] + ': ' + ((W.table(id) || {}).name || id)); },
    read: (o, k) => dev.shown(wtKeyOf(o, k)),
    onParam: (o, k, x) => screenWrite(wtKeyOf(o, k), clamp01(x)),
    modulated: o => W.ready ? W.frameOf(o) : dev.shown(wtKeyOf(o, 'frame')),
    weights: o => W.weights(o),
    begin: l => dev.begin(l), end: () => dev.end(),
  });
  const S_reduce = () => !!(window.matchMedia && matchMedia('(prefers-reduced-motion: reduce)').matches);

  /* ---------- the wavetable picture (the shell calls this from its picture loop) ---------- */
  function drawWt(cv, v, pid, big) {
    if (big) ringFrame(cv, v, pid);   // GUI-78 A5: the page's phase ring and corner tables ride the main picture's frame
    const o = v.osc, w = cv.clientWidth, hgt = cv.clientHeight; if (!w || !hgt || !W.ready) return;
    const dpr = window.devicePixelRatio || 1;
    if (cv.width !== Math.round(w * dpr) || cv.height !== Math.round(hgt * dpr)) { cv.width = Math.round(w * dpr); cv.height = Math.round(hgt * dpr); }
    const g = cv.getContext('2d'); g.setTransform(dpr, 0, 0, dpr, 0, 0); g.clearRect(0, 0, w, hgt);
    const cs = getComputedStyle(cv), ink = cs.getPropertyValue('--ink').trim() || '#888', hot = cs.getPropertyValue('--value').trim() || '#f5169c';
    const ids = W.cornerTables(o), tw = W.weights(o), tabs = ids.map(id => W.table(id));
    if (tabs.some(t => !t)) return;
    const NF = 16, NP = 128, frame = clamp01(dev ? ENG.lawX(ROW[v.keys.frame], dev.shown(v.keys.frame)) : 0) * (NF - 1);
    const cyc = f => { const out = new Float32Array(NP); for (let c = 0; c < 4; c++) { const wc = tw[c]; if (!(wc > 0)) continue; const d = tabs[c].disp;
      for (let k = 0; k < NP; k++) out[k] += wc * d[f * NP + k]; } return out; };
    const depth = big ? 0.42 : 0.3, dx = w * 0.18 / NF * (big ? 1 : 0.6), dy = hgt * depth / NF, amp = hgt * (big ? 0.2 : 0.24);
    const x0 = 6, cw = w - 12 - dx * (NF - 1), yBase = hgt - 10 - amp;
    const off = optOf(v.keys.on) === 'off';
    for (let f = NF - 1; f >= 0; f--) {
      const c = cyc(f), ox = x0 + dx * f, oy = yBase - dy * f, cur = Math.abs(f - frame) < 0.5;
      g.beginPath();
      for (let k = 0; k < NP; k++) { const X = ox + cw * k / (NP - 1), Y = oy - c[k] * amp; k ? g.lineTo(X, Y) : g.moveTo(X, Y); }
      g.strokeStyle = cur ? hot : ink; g.globalAlpha = off ? 0.15 : cur ? 1 : 0.12 + 0.18 * (1 - f / NF); g.lineWidth = cur ? 2 : 1; g.stroke();
    }
    // the read position, between frames, as the engine plays it
    const f0 = Math.floor(frame), f1 = Math.min(NF - 1, f0 + 1), t = frame - f0, a = cyc(f0), b = cyc(f1), ox = x0 + dx * frame, oy = yBase - dy * frame;
    g.beginPath(); for (let k = 0; k < NP; k++) { const X = ox + cw * k / (NP - 1), Y = oy - (a[k] + (b[k] - a[k]) * t) * amp; k ? g.lineTo(X, Y) : g.moveTo(X, Y); }
    g.globalAlpha = off ? 0.25 : 1; g.strokeStyle = hot; g.lineWidth = 2.5; g.stroke(); g.globalAlpha = 1;
    g.fillStyle = ink; g.font = '600 11px ' + (cs.getPropertyValue('--font-mono').trim() || 'ui-monospace, monospace');
    g.fillText('frame ' + (frame + 1).toFixed(1) + ' / 16', 8, 14);
    if (big) { const names = ids.map(id => (W.table(id) || {}).name || '?'); g.fillStyle = ink; g.globalAlpha = 0.7;
      g.fillText('A ' + names[0] + ' · B ' + names[1], 8, 28); g.fillText('C ' + names[2] + ' · D ' + names[3], 8, 42); g.globalAlpha = 1; }
  }

  /* ---------- the dock ---------- */
  function setStatus(t) { const el = $('dmStatus'); if (el) el.textContent = t; }
  const KB_LO = () => 12 * octave, KB_N = 25;
  function buildKeys() {
    const kb = $('dmKeys'); if (!kb) return; kb.textContent = '';
    for (let i = 0; i < KB_N; i++) {
      const note = KB_LO() + i, black = [1, 3, 6, 8, 10].includes(note % 12);
      const k = document.createElement('button'); k.type = 'button'; k.className = 'dm-key' + (black ? ' blk' : ''); k.dataset.note = note;
      k.setAttribute('aria-label', 'Note ' + note); k.tabIndex = -1;
      const up = () => { if (k.dataset.on) { delete k.dataset.on; noteOff('p' + note, note); } };
      k.addEventListener('pointerdown', e => { e.preventDefault(); k.setPointerCapture(e.pointerId); k.dataset.on = '1'; noteOn('p' + note, note); });
      k.addEventListener('pointerup', up); k.addEventListener('pointercancel', up); k.addEventListener('lostpointercapture', up);
      kb.append(k);
    }
  }
  function keyLit(note, on) { const k = document.querySelector(`.dm-key[data-note="${note}"]`); if (k) k.classList.toggle('lit', on); }
  /* GUI-78 A13 (the human, 2026-12-11: "a master volume knob next to the preset selector at the top at all times"; asked, "Global
     volume"): a gain after the rack, outside the sound. No preset sets it, the morph never moves it, undo never touches it;
     the browser remembers it (localStorage). Drag up or down, arrow keys step 1 dB, double-click is 0 dB. -60 dB reads as
     off. The meter reads the rack before it. */
  let master = null, volDb = (() => { try { const v = parseFloat(localStorage.getItem('horde-demo-volume')); return isFinite(v) ? Math.max(-60, Math.min(6, v)) : 0; } catch (e) { return 0; } })();
  function setVol(db) {
    volDb = Math.max(-60, Math.min(6, Math.round(db * 2) / 2)); try { localStorage.setItem('horde-demo-volume', String(volDb)); } catch (e) { /* private mode */ }
    if (master) master.gain.setTargetAtTime(volDb <= -60 ? 0 : Math.pow(10, volDb / 20), ctx.currentTime, 0.02);
    const k = $('dmVol'), t = $('dmVolV'); if (!k) return; const u = (volDb + 60) / 66, txt = volDb <= -60 ? 'off' : (volDb > 0 ? '+' : '') + volDb.toFixed(1) + ' dB';
    k.style.setProperty('--u', u.toFixed(3)); k.setAttribute('aria-valuenow', String(volDb)); k.setAttribute('aria-valuetext', txt); t.textContent = txt;
  }
  function wireVol() {
    const k = $('dmVol'); if (!k) return; setVol(volDb); let y0 = null, d0 = 0;
    k.addEventListener('pointerdown', e => { y0 = e.clientY; d0 = volDb; try { k.setPointerCapture(e.pointerId); } catch (x) { /* synthetic */ } e.preventDefault(); });
    k.addEventListener('pointermove', e => { if (y0 !== null) setVol(d0 + (y0 - e.clientY) * (e.shiftKey ? 0.1 : 0.4)); });
    const up = () => { y0 = null; }; k.addEventListener('pointerup', up); k.addEventListener('pointercancel', up);
    k.addEventListener('dblclick', () => setVol(0));
    k.addEventListener('keydown', e => { const s = { ArrowUp: 1, ArrowRight: 1, ArrowDown: -1, ArrowLeft: -1 }[e.key]; if (s) { setVol(volDb + s); e.preventDefault(); } });
  }
  /* GUI-78 A12 (the human, 2026-12-11: "there needs to be a shortcut for 'send FX to corner x' so I don't have to copy all the
     settings for each corner"): each FX card's title bar gets "Send ▾": corner A, B, C, D or all four. It writes every one of
     that module's rows (its switch, its mix, every setting) as heard now into the chosen corners, as one undo step. A locked
     corner is skipped and named (the human's Edit All rule 4); an Exempt row holds one value for every corner, so it is left. */
  const SLOT_IDS = [null, 'shriek', 'mangle', 'drive', 'filter', 'eq', 'comp', 'echo', 'sluice', 'scape'];
  let smenu = null; const closeSend = () => { if (smenu) { smenu.remove(); smenu = null; } };
  document.addEventListener('pointerdown', e => { if (smenu && !smenu.contains(e.target) && !e.target.closest('.dm-send')) closeSend(); }, true);
  function sendTo(id, name, cs) {
    const locks = (window.GUI3_DEMO_HOOK.locks && window.GUI3_DEMO_HOOK.locks()) || [], go = cs.filter(c => !locks[c]), held = cs.filter(c => locks[c]);
    const keys = FXK.filter(k => ROW[k].fx_slot === id && dev.mode(k) !== 'exempt'); if (!go.length) { setStatus('Corner ' + held.map(c => 'ABCD'[c]).join(', ') + ' is locked: nothing sent'); return; }
    const vals = keys.map(k => heard(k));
    dev.begin(name + ' → corner ' + (go.length === 4 ? 'all' : go.map(c => 'ABCD'[c]).join(', ')));
    keys.forEach((k, i) => go.forEach(c => dev.set(k, vals[i], { corner: c })));
    dev.end();
    setStatus(name + ': ' + keys.length + ' settings sent to corner ' + go.map(c => 'ABCD'[c]).join(', ') + (held.length ? ' (locked, skipped: ' + held.map(c => 'ABCD'[c]).join(', ') + ')' : ''));
  }
  function sendButtons() {
    document.querySelectorAll('#page-fx .hd-fold > .fd-head').forEach(hd => {
      if (hd.querySelector('.dm-send')) return; const m = /SLOT (\d)/.exec(hd.textContent), id = m && SLOT_IDS[+m[1]]; if (!id) return;
      const name = { shriek: 'Shriek', mangle: 'Mangle', drive: 'Kiln Drive', filter: 'Weir', eq: 'Kiln EQ', comp: 'Bulwark', echo: 'Echo', sluice: 'Sluice', scape: 'Scape' }[id];
      const b = document.createElement('button'); b.type = 'button'; b.className = 'hd-btn hd-focus dm-send'; b.textContent = 'Send ▾';
      b.title = 'Send this module’s settings, as you hear them now, to a corner'; b.setAttribute('aria-haspopup', 'menu');
      b.addEventListener('click', e => { e.stopPropagation(); if (smenu) { closeSend(); return; }
        const mm = smenu = document.createElement('div'); mm.className = 'dm-smenu'; mm.setAttribute('role', 'menu');
        [[0], [1], [2], [3], [0, 1, 2, 3]].forEach(cs => { const it = document.createElement('button'); it.type = 'button'; it.setAttribute('role', 'menuitem');
          it.innerHTML = cs.length === 4 ? 'All four corners' : '<b style="color:var(--c' + 'ABCD'[cs[0]] + ')">' + 'ABCD'[cs[0]] + '</b> Corner ' + 'ABCD'[cs[0]];
          it.addEventListener('click', ev => { ev.stopPropagation(); closeSend(); sendTo(id, name.trim(), cs); }); mm.append(it); });
        document.body.append(mm); const r = b.getBoundingClientRect(); mm.style.left = Math.min(innerWidth - 170, r.left) + 'px'; mm.style.top = (r.bottom + 4) + 'px'; mm.firstChild.focus(); });
      hd.append(b);
    });
  }
  setInterval(sendButtons, 500);
  /* GUI-89: the FX board's switch lamps and mix bars (fx-board.js ctlFace) read and write the module's own rows here. `cs` is the corners
     the board shows (A to D, or all four); null is the Heard view, which writes where the module card's switch writes: the pinned corner,
     else the owner, and with morph off the audible corner (ADR-319). A locked corner is skipped and named (GUI-81's rule 4). Each click is
     one undo step; a mix drag is one step from press to release (begin/end). */
  // the host's mix (Weir, Bulwark) or Sluice's dry/wet where the rack has one, else the module's own Mix row; Kiln EQ has neither
  const FX_MIX = { shriek: 'fx.shriek.wet', mangle: 'fx.mangle.mangle.mix', drive: 'fx.drive.drive.mix', echo: 'fx.echo.mix', scape: 'fx.scape.verb.mix' };
  DATA.params.forEach(r => { if (r.target === 'rack' && r.fx_slot && (r.fx_host === 'mix' || r.fx_host === 'dryWet')) FX_MIX[r.fx_slot] = r.key; });
  for (const id in FX_MIX) if (!ROW[FX_MIX[id]]) delete FX_MIX[id];
  window.GUI3_FXCTL = {
    has: id => !!FX_ON[id],
    read(id, c) {
      const val = k => c === null || c === undefined ? heard(k) : dev.corner(k, c), mk = FX_MIX[id];
      return { on: val(FX_ON[id]) >= 0.5, mix: mk ? val(mk) : null, mixText: mk ? Math.round(val(mk) * 100) + ' %' : '' };
    },
    begin: label => dev.begin(label), end: () => dev.end(),
    write(id, what, v, cs, label) {
      const k = what === 'on' ? FX_ON[id] : FX_MIX[id]; if (!k) return null;
      const m = dev.morph(), p = window.GUI3_DEMO_HOOK.pinned(), locks = (window.GUI3_DEMO_HOOK.locks && window.GUI3_DEMO_HOOK.locks()) || [];
      const want = !m.on ? [m.audible] : cs || [p !== null ? p : dev.owner(k)], go = want.filter(c => !locks[c]), held = want.filter(c => locks[c]);
      if (!go.length) return 'Corner ' + held.map(c => 'ABCD'[c]).join(', ') + ' is locked: nothing changed';
      const own = !dev.inTx(); if (own) dev.begin(label || k);
      go.forEach(c => dev.set(k, v, { corner: c }));
      if (own) dev.end();
      const name = ROW[k].label, where = 'corner ' + go.map(c => 'ABCD'[c]).join(', ');
      return (what === 'on' ? (v ? 'On' : 'Off') + ' at ' + where : name + ' ' + Math.round(v * 100) + ' % at ' + where)
        + (held.length ? ' (locked, skipped: ' + held.map(c => 'ABCD'[c]).join(', ') + ')' : '') + (!m.on ? ' (morph is off: the audible corner)' : '');
    }
  };
  /* GUI-90: Randomize never draws the Arp's switches or Latch. The human's never-ending corner (2026-12-15) was a draw of
     Chord on with Latch on: latched chord notes get no key-up, so they sound until the Arp is switched off. The shell's
     own skip list matches the key's last part (gui3.html RAND_NEVER), so the demo names these rows here (page.py patch). */
  window.GUI3_RAND_SKIP = r => ARP_SWITCHES.includes(r.key) || r.key === 'arp.latch';

  /* GUI-81 (the human's Edit All rulings, 2026-12-10, and ADR-431's poll, 2026-12-15): one edit lands on all four corners
     as the same value, collapsing the corners on that parameter; the parameter stays morphable, so the corners can be
     spread apart again later. Three ways in, all the same write:
     - the ALL chip beside the corner chips latches it, for every edit until it is clicked off;
     - holding ⌘ (Ctrl on Windows) while you drag, scroll or type. NOT Option, the poll's example: on GUI 3's knobs Option
       already drives a mapping's depth, cycles its focus and makes the wheel edit (Knob README), so it is taken;
     - the ALL button on a knob (hover it) and "Set all corners to this value" in its right-click menu: all four corners take
       the value you hear now.
     A locked corner is skipped and named (rule 4), never refusing the whole edit. Exempt rows already hold one value
     (MO-12) and Device rows have no corners, so both take their ordinary write. With morph off only the audible corner
     takes edits (ADR-319 item 1), so ALL waits for morph on. The shell's write funnel (gui3.html write, writeStep,
     S.writable and the menu's reset) calls window.GUI3_EDIT_ALL, patched in by page.py; each edit is one undo step. */
  let allLatched = false, allHeld = false;
  const say = t => setStatus(t);
  const eligible = r => !!r && r.class !== 'D' && dev.mode(r.key) !== 'exempt';
  const locksNow = () => (window.GUI3_DEMO_HOOK.locks && window.GUI3_DEMO_HOOK.locks()) || [];
  function collapse(r, v, label) {
    const locks = locksNow(), go = [0, 1, 2, 3].filter(c => !locks[c]), held = [0, 1, 2, 3].filter(c => locks[c]);
    if (!go.length) { say('Every corner is locked: nothing written'); return null; }
    const own = !dev.inTx(); if (own) dev.begin(label || (r.label + ' → all corners'));
    let out = null; for (const c of go) { const x = dev.set(r.key, v, { corner: c }); if (out === null) out = x; }
    if (own) dev.end();
    if (held.length) say(r.label + ': written to corner ' + go.map(c => 'ABCD'[c]).join(', ') + ' (locked, skipped: ' + held.map(c => 'ABCD'[c]).join(', ') + ')');
    return out;
  }
  window.GUI3_EDIT_ALL = {
    on: r => (allLatched || allHeld) && dev.morph().on && eligible(r),
    write: (r, v) => collapse(r, v),
    writable: () => locksNow().filter(Boolean).length < 4,
    collapseHeard: key => { const r = ROW[key]; if (!eligible(r)) return null; if (!dev.morph().on) { say('Morph is off: only the audible corner takes edits (ADR-319)'); return null; }
      const v = dev.shown(key), out = collapse(r, v, r.label + ' → all corners'); if (out !== null) say(r.label + ': all corners set to the value you hear'); return out; },
    latched: () => allLatched, held: () => allHeld
  };
  let chip = null;
  function paintChip() {
    if (!chip) return; const live = allLatched || allHeld;
    chip.setAttribute('aria-pressed', String(allLatched)); chip.classList.toggle('dm-all-on', live); chip.classList.toggle('dm-all-held', allHeld && !allLatched);
    chip.title = 'Edit all corners at once: every edit lands on all four corners as one value (hold ⌘ / Ctrl for one edit). '
      + (dev.morph().on ? 'A locked corner is skipped.' : 'Waits for morph on: with morph off only the audible corner takes edits.');
  }
  function mountChip() {
    const host = $('cornersHost'); if (!host || (chip && chip.isConnected)) return;
    chip = document.createElement('button'); chip.type = 'button'; chip.className = 'hd-btn hd-focus dm-all'; chip.textContent = 'ALL corners';
    chip.addEventListener('click', () => { allLatched = !allLatched; paintChip(); say(allLatched ? 'ALL: every edit lands on all four corners' : 'ALL off: edits land on the editing corner'); });
    host.append(chip); paintChip();
  }
  const heldKey = e => e.metaKey || (e.ctrlKey && !/Mac/.test(navigator.platform));
  const track = e => { const h = heldKey(e); if (h !== allHeld) { allHeld = h; paintChip(); } };
  addEventListener('keydown', track, true); addEventListener('keyup', track, true);
  addEventListener('pointerdown', track, true); addEventListener('wheel', track, { capture: true, passive: true });
  addEventListener('blur', () => { if (allHeld) { allHeld = false; paintChip(); } });
  // the ALL button on each knob that has corners: shown on hover or focus, it collapses the corners to what you hear
  function knobButtons() {
    document.querySelectorAll('[data-key]').forEach(cell => {
      if (cell.querySelector(':scope > .dm-kall') || !cell.querySelector('.mk-face')) return;
      const k = cell.dataset.key; if (!eligible(ROW[k])) return;
      const b = document.createElement('button'); b.type = 'button'; b.className = 'dm-kall'; b.textContent = 'ALL';
      b.title = 'Set all four corners to the value you hear now'; b.setAttribute('aria-label', 'Set all corners of ' + ROW[k].label + ' to the value you hear');
      b.addEventListener('pointerdown', e => e.stopPropagation()); b.addEventListener('click', e => { e.stopPropagation(); window.GUI3_EDIT_ALL.collapseHeard(k); });
      if (getComputedStyle(cell).position === 'static') cell.style.position = 'relative';
      cell.append(b);
    });
    mountChip(); paintChip();
  }
  setInterval(knobButtons, 500);

  /* GUI-95: MAKE BLENDABLE (ADR-432, the human's four rulings by poll, 2026-12-16). A button in the morph panel opens a review
     sheet over the corners as they stand. Its three groups follow the rulings:
     1. ALREADY FADES (ruling 1): a source or FX module on at some corners and off at others. Listed so the user can see it is
        handled, and left alone: GUI-82 (MO-26, MO-29, RC-5.2) already fades it in from silence or from dry.
     2. TURN ON AT 0 (ruling 2): a switch inside a source or module that differs across the corners and has a silent partner in
        SILENT_PARTNERS. Applying it turns the switch on at its off corners with the partner at its silent value there, so
        the stage blends in as the partner morphs up. A row is TICKED only when its entry is proven exactly silent by the
        engine's bit-identity check; every other entry is offered unticked, the user's call.
        The knobs that become audible take the blend of the on corners (ruling 3, the lead's reading R1): a knob their
        average, a menu their most common value, a tie going to the lowest corner (MO-7).
     3. COULDN'T BE MADE BLENDABLE: every other stepped (Structural) row that differs across the corners, with how many and
        which, each with Normalise to corner A, B, C or D. Normalise copies that corner's value into the others; a row whose
        normalise would change a locked corner is refused whole and the lock is named (ruling 4, as SET ALL FOUR, ADR-320 r4).
     An Apply is one undo step, and each Normalise is one. Nothing runs at load or by default (ADR-432, State).
     READINGS OF MINE (GUI-95, open to overrule):
     - a row is listed only if someone can hear it somewhere: its source or module (or the Arp) is on at one corner or more
       and its live-when condition holds at one corner or more. A difference nobody can hear has nothing to blend;
     - "the knobs that become audible" are the rows whose live-when names the switch (the Resonator's Pitch and Feedback),
       filled only at a corner where they were not live before, so a corner already using them sounds exactly as it did;
     - an Apply writes only the corners where the switch would be heard (its source or module on there); a corner where the
       source is off keeps its switch as it was, so turning the source on there later brings back what was stored;
     - an Apply that would write a locked corner is refused for that row and names the lock, the same as Normalise. */
  // ADR-432 (b), A1: the silent-partner table is the lead's (specs/silent-partners.json, PA-9, GN-69), data the GUI reads and
  // never a guess the GUI makes. The build embeds it (demo_data.py); until it reaches main the demo falls back to a mirror of
  // its one entry the demo has (the noise's Resonator, SN-9; the 2-D random's bias is not in the demo). A row is ticked only
  // on status "proven", which the lead's run of item 42 on a clean export writes; every entry ships "not run".
  // A switch with more than one entry (xy.bias: Corners, Edges, Centre) asks which option to turn on, a choice the sheet
  // does not make yet, so it is skipped; the demo has no such switch.
  const SP_FILE = DATA.silentPartners;
  const SILENT_PARTNERS = (SP_FILE ? SP_FILE.entries
      : [{ switch: 'noise.resonator', option: 'on', partner: 'noise.feedback', silent_v: 0, silent_x: 0, status: 'not run' }])
    .map(e => ({ sw: e.switch, option: e.option, partner: e.partner, silent: e.silent_x, status: e.status, proven: e.status === 'proven',
      cite: SP_FILE ? SP_FILE.source : 'PA-9 (mirror)' }))
    .filter((e, i, all) => all.filter(x => x.sw === e.sw).length === 1 && /^on$/i.test(e.option));
  // PA-9: the partner's heard value must be exactly its silent value at that corner. In the demo only a mod route can move
  // it (routes are the whole patch's, so one moves it at every corner); the demo has no macros, intent offsets or Control.
  const partnerMoved = p => W.routes().some(R => R.dst === p.partner);
  const LIVE = Object.create(null);   // a control's live-when, by key, from the pages
  (function walk(o) { if (!o || typeof o !== 'object') return; if (o.key && o.live && !LIVE[o.key]) LIVE[o.key] = o.live; for (const k in o) walk(o[k]); })(DATA.pages);
  const mentions = (c, key) => !!c && (c.key === key || (c.all || c.any || []).some(x => mentions(x, key)));
  const optAt = (r, v) => r.options ? String(r.options[ENG.lawX(r, v)]) : '';
  function liveAt(c, k) {   // GUI 3's live() (gui3.html, BLOCK C) read at one corner instead of at what you hear
    if (!c) return true; if (c.all) return c.all.every(x => liveAt(x, k)); if (c.any) return c.any.some(x => liveAt(x, k));
    const r = ROW[c.key]; if (!r) return true; const v = dev.corner(c.key, k);
    if (c.gt !== undefined) return ENG.lawX(r, v) > c.gt; if (c.ne !== undefined) return ENG.lawX(r, v) !== c.ne;
    const o = optAt(r, v); return c.is ? c.is.includes(o) : !c.not.includes(o);
  }
  const C4 = [0, 1, 2, 3], L4 = c => 'ABCD'[c];
  const gateOf = key => GATE[key] || (/^arp\./.test(key) && key !== 'arp.enabled' && ROW['arp.enabled'] ? 'arp.enabled' : null);
  const onAt = (g, c) => isOn(g, dev.corner(g, c));
  // PA-8 (SPEC-ENGINE's live-when table): every noise row but spread, pan, mute, solo and env is also heard where the noise
  // is off but the sub is on with Erode above 0 (SN-14 reads the noise before its envelope, level and pan). The demo plays
  // Erode (wt_sources.py), so such a corner counts as heard.
  const ERODE_READS = k => /^noise\./.test(k) && !/^noise\.(spread|pan|mute|solo|env|on)$/.test(k);
  const heardAt = (key, c) => { const g = gateOf(key); if (!g || onAt(g, c)) return true;
    return g === 'noise.on' && ERODE_READS(key) && ROW['sub.on'] && ROW['sub.erode'] && onAt('sub.on', c) && dev.corner('sub.erode', c) > 0; };
  // the retired blade rows (ADR-387; removed before the first release, ADR-424 Q4) are still Structural in params.json; the
  // demo plays no blades, so a blade row that differs across corners is nothing to make blendable
  // ADR-432 A1 Q4 (the human, 2026-12-16, by poll, as the lead relayed it: "Offer them"): a row whose corners differ only where
  // it is inert by PA-8 is offered in its own group, and filling those corners with the heard corners' value is silent there.
  // Inert by PA-8 at a corner: its live-when fails there, or its source (an oscillator, the Sub or the Noise) is off there and
  // not read through Erode. An FX module's or the Arp's off corner is not PA-8's, so a row differing there is not offered.
  const SRC_GATES = new Set(['osc1.on', 'osc2.on', 'sub.on', 'noise.on']);
  const inertAt = (key, c) => !liveAt(LIVE[key], c) || (SRC_GATES.has(gateOf(key)) && !heardAt(key, c));
  const RETIRED = k => /^osc[12]\.(blade[12]\.|baseWave$|quantize$|stacking$)/.test(k);
  const nameOf = key => { const r = ROW[key], b = (r && r.block) || key.split('.')[0];
    const blk = { osc1: 'Osc 1', osc2: 'Osc 2', sub: 'Sub', noise: 'Noise', arp: 'Arp', glide: 'Glide' }[b]
      || (/^fx\./.test(b) ? ({ shriek: 'Shriek', mangle: 'Mangle', drive: 'Kiln Drive', filter: 'Weir', eq: 'Kiln EQ', bulwark: 'Bulwark', echo: 'Echo', sluice: 'Sluice', scape: 'Scape' }[b.split('.')[1]] || b) : b);
    return { blk, label: (r && r.label) || key }; };
  function analyse() {
    const gates = new Set(Object.values(GATE)), fades = [], offer = [], cant = [], inert = [];
    for (const g of gates) { const on = C4.filter(c => onAt(g, c)); if (on.length && on.length < 4) fades.push({ key: g, on }); }
    for (const r of DATA.params) {
      if (r.class !== 'S' || !r.options || gates.has(r.key) || RETIRED(r.key) || dev.mode(r.key) === 'exempt') continue;
      // only the corners where it can be heard count: its source or module (or the Arp) on there, its live-when holding
      const hc = C4.filter(c => heardAt(r.key, c) && liveAt(LIVE[r.key], c)); if (!hc.length) continue;
      const vs = C4.map(c => dev.corner(r.key, c)), same = c => Math.abs(vs[c] - vs[hc[0]]) < 1e-9;
      if (hc.every(same)) {   // heard alike everywhere it is heard: any difference sits at corners nobody hears
        const diff = C4.filter(c => !same(c));
        if (diff.length && diff.every(c => inertAt(r.key, c))) inert.push({ r, v: vs[hc[0]], at: diff, heard: hc });
        continue;
      }
      const p = SILENT_PARTNERS.find(e => e.sw === r.key && ROW[e.partner] && !partnerMoved(e));
      if (p) offer.push({ r, p, off: hc.filter(c => !isOn(r.key, vs[c])), on: hc.filter(c => isOn(r.key, vs[c])) });
      else cant.push({ r, vs });
    }
    return { fades, offer, cant, inert };
  }
  // Ruling 3: the blend of the on corners. A knob is their mean (in the row's own 0..1 travel, as the morph blends it); a menu
  // their most common value, a tie going to the lowest corner (MO-7's tie-break).
  function blendOf(key, on) {
    const r = ROW[key], vs = on.map(c => dev.corner(key, c));
    if (r.class !== 'S' && r.law !== 'step') return vs.reduce((a, v) => a + v, 0) / vs.length;
    let best = vs[0], n0 = 0; for (const v of vs) { const n = vs.filter(x => Math.abs(x - v) < 1e-9).length; if (n > n0) { n0 = n; best = v; } }
    return best;
  }
  function applyRows(rows, fills) {
    const locks = locksNow(), done = [], refused = [];
    const plan = rows.map(({ r, p, off, on }) => {
      const held = off.filter(c => locks[c]); if (held.length) { refused.push(r.label + ' (corner ' + held.map(L4).join(', ') + ' locked)'); return null; }
      const deps = Object.keys(LIVE).filter(k => k !== p.partner && k !== r.key && mentions(LIVE[k], r.key) && ROW[k] && dev.mode(k) !== 'exempt');
      const writes = [];   // [key, corner, v], worked out before any write so every fill reads the corners as they stood
      for (const c of off) {
        writes.push([r.key, c, toV(r, ROW[r.key].options.findIndex(o => /^on$/i.test(o)))]);
        writes.push([p.partner, c, rowV(ROW[p.partner], p.silent)]);
        for (const k of deps) if (!liveAt(LIVE[k], c)) writes.push([k, c, blendOf(k, on)]);
      }
      return { r, writes };
    }).filter(Boolean);
    // A1 Q4: the ticked inert rows ride in the same step (ruling 6: an Apply is one undo step)
    const fl = fillInert(fills || []); fl.refused.forEach(x => refused.push(x));
    for (const x of fl.go) plan.push({ r: x.r, writes: x.at.map(c => [x.r.key, c, x.v]) });
    if (plan.length) {
      dev.begin('Make blendable: ' + plan.map(x => x.r.label).join(', '));
      try { for (const x of plan) { for (const [k, c, v] of x.writes) dev.set(k, v, { corner: c }); done.push(x.r.label); } } finally { dev.end(); }
    }
    say((done.length ? 'Made blendable: ' + done.join(', ') : 'Nothing made blendable') + (refused.length ? '. Refused: ' + refused.join('; ') : ''));
    return { done, refused };
  }
  // A1 Q4: which ticked inert rows may be filled (their inert corners take the heard corners' value, written by applyRows in
  // its one step); a row that would write a locked corner is refused and named (R4)
  function fillInert(rows) {
    const locks = locksNow(), refused = [], go = [];
    for (const x of rows) { const held = x.at.filter(c => locks[c]);
      if (held.length) refused.push(x.r.label + ' (corner ' + held.map(L4).join(', ') + ' locked)'); else go.push(x); }
    return { go, refused };
  }
  function normalise(key, c0) {
    const r = ROW[key], v = dev.corner(key, c0), locks = locksNow(), nm = nameOf(key), lab = nm.blk + ' · ' + nm.label;
    const go = C4.filter(c => c !== c0 && Math.abs(dev.corner(key, c) - v) > 1e-9), held = go.filter(c => locks[c]);
    if (held.length) { say(lab + ': not normalised, corner ' + held.map(L4).join(', ') + ' is locked'); return held; }
    dev.begin(lab + ' → corner ' + L4(c0) + '’s value'); try { for (const c of go) dev.set(key, v, { corner: c }); } finally { dev.end(); }
    say(lab + ': every corner now ' + optAt(r, v) + ' (corner ' + L4(c0) + '’s)'); return [];
  }
  let sheet = null;
  function closeSheet() { if (sheet) { sheet.remove(); sheet = null; } }
  function openSheet() {
    closeSheet();
    const A = analyse(), locks = locksNow(), esc = s => String(s).replace(/[&<>"]/g, ch => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[ch]));
    const chips = cs => cs.map(c => '<b class="mb-c" style="color:var(--c' + L4(c) + ')">' + L4(c) + '</b>').join('');
    const s = sheet = document.createElement('div'); s.className = 'mb-sheet'; s.setAttribute('role', 'dialog'); s.setAttribute('aria-label', 'Make blendable');
    const nOff = A.offer.length, nCant = A.cant.length, nIn = A.inert.length;
    s.innerHTML = '<div class="mb-card">'
      + '<div class="mb-hd"><b>Make blendable</b><span>Prepares the corners so more of the patch blends as you morph. Nothing changes until you Apply.'
      + (C4.some(c => locks[c]) ? ' Locked: ' + chips(C4.filter(c => locks[c])) + '(a change there is refused).' : '') + '</span>'
      + '<button type="button" class="hd-btn hd-focus mb-x" aria-label="Close">✕</button></div>'
      + '<section><h4>Already fade · ' + A.fades.length + '</h4><p class="mb-note">On at some corners, off at others: these fade in from silence or from dry as you morph (GUI-82). Left as they are.</p>'
      + (A.fades.length ? '<ul>' + A.fades.map(f => { const n = nameOf(f.key); return '<li><span>' + esc(n.blk) + '</span><span class="mb-on">on at ' + chips(f.on) + '</span></li>'; }).join('') + '</ul>' : '<p class="mb-none">None.</p>') + '</section>'
      + '<section><h4>Turn on at 0 · ' + nOff + '</h4><p class="mb-note">A switch inside a source or module, turned on at its off corners with its partner at silence there, so it blends in. Ticked only when proven exactly silent; the rest are your call.</p>'
      + (nOff ? '<ul>' + A.offer.map((o, i) => { const n = nameOf(o.r.key), pl = ROW[o.p.partner].label, lk = o.off.filter(c => locks[c]);
          return '<li><label><input type="checkbox" class="hd-focus" data-i="' + i + '"' + (o.p.proven && !lk.length ? ' checked' : '') + (lk.length ? ' disabled' : '') + '> <span>' + esc(n.blk) + ' · ' + esc(n.label) + '</span></label>'
            + '<span class="mb-on">off at ' + chips(o.off) + ' → on, ' + esc(pl) + ' ' + esc(o.p.silent) + '</span>'
            + '<span class="mb-st ' + (o.p.proven ? 'ok' : 'wait') + '">' + (lk.length ? 'corner ' + lk.map(L4).join(', ') + ' locked' : o.p.proven ? 'proven silent' : 'not yet proven silent (' + esc(o.p.status) + ')') + '</span></li>'; }).join('') + '</ul>' : '<p class="mb-none">None.</p>') + '</section>'
      + '<section><h4>Differ only where unheard · ' + nIn + '</h4><p class="mb-note">Alike at every corner where they can be heard, different where they can’t (their source off, or their own condition unmet). They still flip partway through the morph. Filling those corners with the heard value is silent there; turning the source on there later brings the heard value.</p>'
      + (nIn ? '<ul>' + A.inert.map((x, i) => { const n = nameOf(x.r.key), lk = x.at.filter(c => locks[c]);
          return '<li><label><input type="checkbox" class="hd-focus" data-n="' + i + '"' + (lk.length ? ' disabled' : ' checked') + '> <span>' + esc(n.blk) + ' · ' + esc(n.label) + '</span></label>'
            + '<span class="mb-on">' + chips(x.at) + ' → ' + esc(optAt(x.r, x.v)) + '</span>'
            + '<span class="mb-st ' + (lk.length ? 'wait' : 'ok') + '">' + (lk.length ? 'corner ' + lk.map(L4).join(', ') + ' locked' : 'silent there (PA-8)') + '</span></li>'; }).join('') + '</ul>' : '<p class="mb-none">None.</p>') + '</section>'
      + '<section><h4>Couldn’t be made blendable · ' + nCant + '</h4><p class="mb-note">These settings can’t blend, so they flip between corners. Normalise copies one corner’s value into the others. A locked corner refuses it.</p>'
      + (nCant ? '<ul class="mb-cant">' + A.cant.map(x => { const n = nameOf(x.r.key);
          return '<li data-k="' + esc(x.r.key) + '"><span>' + esc(n.blk) + ' · ' + esc(n.label) + '</span><span class="mb-vals">' + C4.map(c => '<i style="color:var(--c' + L4(c) + ')">' + esc(optAt(x.r, x.vs[c])) + '</i>').join('') + '</span>'
            + '<span class="mb-norm">' + C4.map(c => '<button type="button" class="hd-btn hd-focus" data-c="' + c + '" title="Normalise to corner ' + L4(c) + ': every corner takes ' + esc(optAt(x.r, x.vs[c])) + '">' + L4(c) + '</button>').join('') + '</span></li>'; }).join('') + '</ul>' : '<p class="mb-none">None.</p>') + '</section>'
      + '<div class="mb-ft"><span class="mb-msg" role="status"></span><button type="button" class="hd-btn hd-focus mb-cancel">Close</button><button type="button" class="hd-btn hd-focus mb-apply">Apply</button></div></div>';
    document.body.append(s);
    const msg = s.querySelector('.mb-msg'), apply = s.querySelector('.mb-apply');
    const ticked = () => [...s.querySelectorAll('input[data-i]')].filter(i => i.checked).map(i => A.offer[+i.dataset.i]);
    const tickedIn = () => [...s.querySelectorAll('input[data-n]')].filter(i => i.checked).map(i => A.inert[+i.dataset.n]);
    const paint = () => { const n = ticked().length + tickedIn().length; apply.disabled = !n; apply.textContent = n ? 'Apply (' + n + ')' : 'Apply'; };
    s.addEventListener('change', paint); paint();
    s.querySelector('.mb-x').addEventListener('click', closeSheet); s.querySelector('.mb-cancel').addEventListener('click', closeSheet);
    s.addEventListener('pointerdown', e => { if (e.target === s) closeSheet(); });
    s.addEventListener('keydown', e => { if (e.key === 'Escape') closeSheet(); });
    apply.addEventListener('click', () => { const out = applyRows(ticked(), tickedIn()); openSheet(); if (sheet) sheet.querySelector('.mb-msg').textContent = out.done.length ? 'Applied: ' + out.done.join(', ') + (out.refused.length ? '. Refused: ' + out.refused.join('; ') : '') : 'Refused: ' + out.refused.join('; '); });
    s.querySelectorAll('.mb-cant li').forEach(li => li.querySelectorAll('button[data-c]').forEach(b => b.addEventListener('click', () => {
      const held = normalise(li.dataset.k, +b.dataset.c), nm = nameOf(li.dataset.k), lab = nm.blk + ' · ' + nm.label;
      if (!held.length) { openSheet(); if (sheet) sheet.querySelector('.mb-msg').textContent = lab + ': normalised to corner ' + L4(+b.dataset.c); }
      else msg.textContent = lab + ': refused, corner ' + held.map(L4).join(', ') + ' is locked and would change';
    })));
    (s.querySelector('input:not([disabled])') || s.querySelector('.mb-x')).focus();
  }
  window.GUI3_MAKE_BLENDABLE = { analyse, applyRows, fillInert, normalise, open: openSheet, close: closeSheet, partners: SILENT_PARTNERS };
  let mbBtn = null;
  function mountMakeBlendable() {
    const host = $('cornersHost'); if (!host || (mbBtn && mbBtn.isConnected)) return;
    mbBtn = document.createElement('button'); mbBtn.type = 'button'; mbBtn.className = 'hd-btn hd-focus dm-mb'; mbBtn.textContent = 'Make blendable';
    mbBtn.title = 'Review which settings flip between corners and prepare them to blend (ADR-432)';
    mbBtn.addEventListener('click', openSheet); host.append(mbBtn);
  }
  setInterval(mountMakeBlendable, 500);
  function buildDock() {
    const bar = $('bar'); if (!bar) return;
    const dock = document.createElement('div'); dock.id = 'dmDock'; dock.className = 'dm-dock';
    dock.innerHTML = `
      <div class="dm-row">
        <button class="hd-btn hd-focus dm-go" id="dmStart" type="button">Start audio</button>
        <label class="dm-lab">Preset <select id="dmPreset" class="hd-focus"></select></label>
        <span class="dm-lab dm-vol">Volume <span id="dmVol" class="dm-vknob hd-focus" role="slider" tabindex="0" aria-label="Master volume" aria-valuemin="-60" aria-valuemax="6"></span> <b id="dmVolV"></b></span>
        <button class="hd-btn hd-focus" id="dmPlay" type="button" aria-pressed="false">Play keys: off</button>
        <span class="dm-lab">Octave <b id="dmOct">C3</b> <span class="hd-hint">(Z / X)</span></span>
        <button class="hd-btn hd-focus" id="dmMidi" type="button">MIDI</button>
        <span class="dm-meter" aria-hidden="true"><span id="dmMeter"></span></span>
        <button class="hd-btn hd-focus" id="dmAbout" type="button" aria-expanded="false">About this demo</button>
      </div>
      <div class="dm-keys" id="dmKeys" role="group" aria-label="On-screen keyboard"></div>
      <p class="dm-desc"><span id="dmDesc"></span> <span class="hd-hint" id="dmRoutes"></span></p>
      <p class="hd-msg dm-status" id="dmStatus" role="status">Building the factory wavetables…</p>
      <p class="dm-gainrow"><button class="hd-btn hd-focus" id="dmMatch" type="button" title="Play each corner alone through the FX (output muted, about 15 s), then trim every corner to the median corner's loudness. One undo step.">Match corners</button> <span id="dmGain" class="dm-gain"></span></p>
      <div class="dm-about" id="dmAboutBox" hidden></div>`;
    bar.after(dock);
    const sel = $('dmPreset'); let grp = null, og = null;
    for (const b of W.bankList()) {
      const gname = b.group.replace(/^SCALPEL's jitter, on the wavetable$/, 'Jitter');
      if (gname !== grp) { grp = gname; og = document.createElement('optgroup'); og.label = gname; sel.append(og); }
      const op = document.createElement('option'); op.value = b.id; op.textContent = b.name.replace(/ · horde morph$/, ''); og.append(op);
    }
    sel.addEventListener('change', () => { loadPreset(sel.value); start(); });
    $('dmStart').addEventListener('click', () => start());
    $('dmPlay').addEventListener('click', () => { playKeys = !playKeys; $('dmPlay').setAttribute('aria-pressed', playKeys); $('dmPlay').textContent = 'Play keys: ' + (playKeys ? 'on' : 'off'); if (playKeys) start(); });
    $('dmMidi').addEventListener('click', () => { start(); midi(); });
    $('dmMatch').addEventListener('click', () => matchCorners());   // GUI-88
    $('dmAbout').addEventListener('click', () => { const b = $('dmAboutBox'), open = b.hidden; b.hidden = !open; $('dmAbout').setAttribute('aria-expanded', open); });
    $('dmAboutBox').innerHTML = window.HORDE_DEMO_ABOUT || '';
    buildKeys(); setOct();
  }

  window.GUI3_DEMO = { drawWt, start, loadPreset, tick, screenHost, watch, quantum: quantumNow, get running() { return running; }, get ctx() { return ctx; }, peak: () => peakShown };
  buildDock(); wireVol();
  W.build().then(() => {
    loadPreset('opening');
    $('dmPreset').value = 'opening';
    setStatus('Ready. Press Start audio, then play the keys below, or switch Play keys on and use A to ’ on your keyboard.');
    setInterval(tick, 30);
    // ?page=<id> opens a page directly (a link to the FX page, say); an unknown id is ignored
    const pg = new URLSearchParams(location.search).get('page');
    if (pg && DATA.pages.some(p => p.id === pg)) window.GUI3_DEMO_HOOK.selectPage(pg);
  }).catch(e => setStatus('The wavetables did not build: ' + (e && e.message || e)));
})();
