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
  const LAB = DATA.demo.lab_keys.filter(k => ROW[k]);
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
  const optOf = key => { const r = ROW[key]; return r.options ? r.options[ENG.lawX(r, dev.shown(key))] : null; };

  /* ---------- LAND WHERE I DRAG (GUI-78 A4, the human) ----------
     The shell writes an edit to ONE corner (the owner, or the pinned one), so with the morph on a blended setting's
     heard value moved only by that corner's share, and a drag trailed the pointer. In the demo, with no corner pinned,
     an edit to a blended setting moves all four corners by the same amount, so the heard value lands where you drag
     and the corners keep their differences. A corner at its end stops and the others take the rest. A locked corner
     is never written. What this leaves alone: a pinned corner (you are designing that corner), morph off, a device
     row, and a setting whose corners take turns rather than blend (structural, Quantum, Exempt): for those the heard
     value IS one corner's, so the shell's own write already lands. */
  function blended(key) {
    const r = ROW[key], m = dev.morph(), H = window.GUI3_DEMO_HOOK;
    return !!r && m.on && r.class !== 'D' && r.class !== 'S' && dev.mode(key) === 'follow' && H.pinned() === null;
  }
  // Move `key`'s heard value to `target` (0..1) across the writable corners; returns the heard value, or null if refused
  function landTo(key, target, label) {
    const H = window.GUI3_DEMO_HOOK, w = dev.morph().weights;
    const can = [0, 1, 2, 3].map(i => H.writable(key, i) !== false), c = [0, 1, 2, 3].map(i => dev.corner(key, i)), n = c.slice();
    const blend = a => a.reduce((s, x, i) => s + w[i] * x, 0);
    target = clamp01(target);
    for (let it = 0; it < 4; it++) {
      const d = target - blend(n); if (Math.abs(d) < 1e-9) break;
      let free = 0; for (let i = 0; i < 4; i++) if (can[i] && (d > 0 ? n[i] < 1 : n[i] > 0)) free += w[i];
      if (free < 1e-9) break;
      for (let i = 0; i < 4; i++) if (can[i] && (d > 0 ? n[i] < 1 : n[i] > 0)) n[i] = clamp01(n[i] + d / free);
    }
    if (n.every((x, i) => x === c[i])) return dev.shown(key);
    const own = !dev.inTx(); if (own) dev.begin(label || ROW[key].label);
    try { for (let i = 0; i < 4; i++) if (n[i] !== c[i]) dev.set(key, n[i], { corner: i, label }); }
    finally { if (own) dev.end(); }
    return dev.shown(key);
  }
  window.GUI3_DEMO_LAND = {
    // a control's drag: it moved the corner it shows from that corner's value to v, so the heard value moves as far
    by(key, v, corner, label) { if (!blended(key) || corner === null || corner === undefined) return dev.set(key, v, { corner, label });
      return landTo(key, dev.shown(key) + (ENG.snap(ROW[key], v) - dev.corner(key, corner)), label); },
    // a stepped write (pills, a toggle): the option picked is the option heard
    to(key, v, label, corner) { return blended(key) ? landTo(key, ENG.snap(ROW[key], v), label) : dev.set(key, v, { corner, label }); },
  };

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
      else if (m.type === 'patch') c.patch(m.id, m.p, m.glide);
      else if (m.type === 'tempo') c.tempo(m.bpm);
      else if (m.type === 'watch') { c.watch(m.ids); this.watched = m.ids.length; } };
  }
  process(inputs, outputs) {
    const i = inputs[0], o = outputs[0], n = o[0].length, L = this.L, R = this.R;
    if (i && i.length) { L.set(i[0].subarray(0, n)); R.set((i[1] || i[0]).subarray(0, n)); } else { L.fill(0); R.fill(0); }
    this.chain.process(L, R, n);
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
      fxNode.connect(ctx.destination);
      fxNode.port.onmessage = e => onFx(e.data);
      if (watched.length) fxNode.port.postMessage({ type: 'watch', ids: watched });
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
  let peakShown = 0, limitSaid = false;
  const taps = Object.create(null);
  let watched = [];
  function watch(ids) { watched = ids.slice(); for (const k in taps) if (watched.indexOf(k) < 0) delete taps[k];
    if (fxNode) fxNode.port.postMessage({ type: 'watch', ids: watched }); }

  /* ---------- a module's screen sees its slot through this (screens/host.js has the contract) ---------- */
  function screenHost(slot) {
    const byFx = Object.create(null);
    for (const r of DATA.params) if (r.target === 'rack' && r.fx_slot === slot) byFx[r.fx_key || '@' + r.fx_host] = r;
    const val = r => { const x = ENG.lawX(r, dev.shown(r.key)); return r.law === 'step' && r.fx_values ? r.fx_values[x] : x; };
    return {
      slot,
      keys: () => Object.keys(byFx),
      row: k => byFx[k] || null,
      value: k => byFx[k] ? val(byFx[k]) : undefined,
      on: () => byFx['@on'] ? dev.shown(byFx['@on'].key) >= 0.5 : true,
      set(k, x) {
        const r = byFx[k]; if (!r) return false;
        let v;
        if (r.law === 'step') { const i = r.fx_values ? r.fx_values.indexOf(x) : Math.round(x); if (i < 0 || i >= r.n) return false; v = r.n === 1 ? 0 : i / (r.n - 1); }
        else v = toV(r, x);
        if (blended(r.key)) landTo(r.key, v); else dev.set(r.key, v); return true;
      },
      begin: label => dev.begin(label || slot), end: () => dev.end(),
      tap: () => taps[slot] || null,
      sr: () => ctx ? ctx.sampleRate : 48000,
    };
  }
  function onFx(m) {
    if (m.type === 'peak') { peakShown = m.v; const el = $('dmMeter'); if (el) { const db = 20 * Math.log10(Math.max(m.v, 1e-6)); el.style.width = Math.max(0, Math.min(100, (db + 60) / 66 * 100)) + '%'; el.classList.toggle('hot', db > -0.5 || m.limited > 0); el.title = m.limited ? 'The safety limiter is acting: the rack is louder than full scale' : ''; }
      if (m.limited && !limitSaid) { limitSaid = true; setStatus('The safety limiter at the output is acting: something in the rack is louder than full scale. Turn a module down, or Undo.'); }
      if (!m.limited) limitSaid = false; }
    else if (m.type === 'taps') { const now = performance.now(); for (const t of m.taps) { t.t = now; taps[t.id] = t; } }
    else if (m.type === 'latched') setStatus(m.name + ' produced a non-finite sample and was switched out (switch it on again to reset it).');
    else if (m.type === 'refused') setStatus(m.id + ' refused ' + m.k);
  }

  /* ---------- the 30 ms host tick: values, morph, rack ---------- */
  const SRC = ['osc1', 'osc2'];
  let base = null, lastSet = null;
  function levelOf(o) {   // an oscillator that is off, muted, or not soloed while another is, is silent
    const solo = SRC.some(s => optOf(s + '.solo') === 'on');
    const on = optOf(o + '.on') === 'on' && optOf(o + '.mute') !== 'on' && (!solo || optOf(o + '.solo') === 'on');
    return on ? labX(ROW['mix.' + o], dev.shown('mix.' + o)) : -Infinity;
  }
  function tick() {
    if (!running) return;
    for (const k of LAB) {
      let x;
      if (k === 'mix.osc1' || k === 'mix.osc2') x = levelOf(k.slice(4));
      else x = labX(ROW[k], dev.shown(k));
      if (sent[k] !== x) { sent[k] = x; W.setCorners(k, [x, x, x, x]); }
    }
    W.setDevice('poly', Math.min(8, labX(ROW['voice.polyphony'], dev.shown('voice.polyphony')) + 1));
    W.setDevice('out', labX(ROW['out.level'], dev.shown('out.level')));
    // the morph: the pad's position (or the audible corner while morph is off) centres the engine's motion
    const m = dev.morph();
    if (!m.on) { base = { x: m.audible & 1, y: m.audible >> 1 }; lastSet = null; }
    else if (!lastSet || Math.abs(m.x - lastSet.x) > 1e-6 || Math.abs(m.y - lastSet.y) > 1e-6) base = { x: m.x, y: m.y };
    W.setMorph(base.x, base.y);
    W.tick();
    arpPump();
    if (m.on) {
      const hp = W.heard();
      if (Math.abs(hp.x - m.x) > 1e-4 || Math.abs(hp.y - m.y) > 1e-4) dev.setMorph({ x: hp.x, y: hp.y });
      const now = dev.morph(); lastSet = { x: now.x, y: now.y };
    }
    // the rack
    for (const k of FXK) {
      const v = dev.shown(k);
      if (fxSent[k] === v) continue;
      fxSent[k] = v;
      const r = ROW[k], id = r.fx_slot;
      if (r.fx_host === 'on') fxNode.port.postMessage({ type: 'on', id, on: v >= 0.5 });
      else if (r.fx_host === 'mix') fxNode.port.postMessage({ type: 'mix', id, v: ENG.lawX(r, v) });
      else if (r.fx_host === 'preset' || r.fx_host === 'dryWet') sluicePatch();
      else fxNode.port.postMessage({ type: 'set', id, k: r.fx_key, v: r.law === 'step' ? r.fx_values[ENG.lawX(r, v)] : ENG.lawX(r, v) });
    }
  }
  // Sluice's Dry/Wet is relative to the preset's own mix (Sluice D-178): heard = g + (m − ½)(3u − 4u³), u = min(g, 1 − g).
  let sluiceLast = -1;
  function sluicePatch() {
    const P = window.HORDE_SLUICE_PRESETS, i = ENG.lawX(ROW['fx.sluice.preset'], dev.shown('fx.sluice.preset'));
    const g = ENG.lawX(ROW['fx.sluice.dryWet'], dev.shown('fx.sluice.dryWet')), p = JSON.parse(JSON.stringify(P[i].patch));
    const mOwn = typeof p.mix === 'number' ? p.mix : 1, u = Math.min(g, 1 - g);
    p.mix = clamp01(g + (mOwn - 0.5) * (3 * u - 4 * u * u * u));
    fxNode.port.postMessage({ type: 'patch', id: 'sluice', p, glide: i === sluiceLast ? 30 : 0 });
    sluiceLast = i;
  }

  /* ---------- presets: four corners into the shell, the rest into the engine ---------- */
  // `still` (GUI-78 A2, the human: "Open with it still"): the routes that steer the morph start at depth 0, so the page
  // opens with the pad where the preset puts it. Raising Route 1 or 2 on the Mod page sets it moving as the preset
  // was voiced; choosing a preset from the menu loads it as authored.
  function loadPreset(id, opts) {
    const still = !!(opts && opts.still);
    const P = W.load(id);
    dev.setMorph({ on: true, x: P.puck[0], y: P.puck[1] });
    dev.begin('Preset: ' + P.name);
    try {
      for (const k in P.cv) {
        const r = ROW[k]; if (!r) continue;
        for (let c = 0; c < 4; c++) dev.set(k, toV(r, P.cv[k][c]), { corner: c, label: 'Preset: ' + P.name });
      }
      if (still) W.routes().forEach((rt, i) => { const k = `mod.r${i + 1}.depth`, r = ROW[k];
        if (r && /^morph\./.test(rt.dst)) for (let c = 0; c < 4; c++) dev.set(k, toV(r, 0), { corner: c, label: 'Preset: ' + P.name }); });
      for (const o of SRC) {
        for (let c = 0; c < 4; c++) dev.set(o + '.mute', 0, { corner: c });
        if (o === 'osc1') for (let c = 0; c < 4; c++) dev.set('osc1.on', 1, { corner: c });
      }
    } finally { dev.end(); }
    base = { x: P.puck[0], y: P.puck[1] }; lastSet = null;
    const d = W.bankList().find(b => b.id === id);
    $('dmDesc').textContent = (d ? d.desc : '') + (still && W.routes().some(rt => /^morph\./.test(rt.dst))
      ? ' The morph opens still: raise Route 1 and 2 on the Mod page to set it moving.' : '');
    showRoutes();
    for (const k in sent) delete sent[k];
  }
  function showRoutes() {
    const rs = W.routes(), el = $('dmRoutes'); if (!el) return;
    el.textContent = rs.length ? 'Routes: ' + rs.map((r, i) => `R${i + 1} ${r.srcName} → ${r.label}`).join(' · ') : 'No routes.';
  }

  /* ---------- notes ---------- */
  const KEYS = 'awsedftgyhujkolp;\''.split(''), held = new Map();
  let octave = 4, playKeys = false, vel = 0.85;
  // A key the player presses goes to the Arp while its module is on (the shell's Arp page, arp.enabled), else straight
  // to the voices.
  function noteOn(id, note, v) {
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
  const AR = window.HordeArp, ARB = 128, AHEAD = 0.06, arpRefs = new Set(), arpVoices = new Set();
  const arp = { core: null, host: null, sr: 0, t0: 0, next: 0, q: [], on: false };
  const ARP_KEYS = AR.ARP_PARAMS.params;
  function arpSettings() {
    const S = {};
    for (const p of ARP_KEYS) {
      const r = ROW['arp.' + p.key];
      if (!r) { S[p.key] = p.default; continue; }
      const v = dev.shown('arp.' + p.key);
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
  function arpFire(e) {
    const id = 'a' + e.ref.id;
    if (e.t === 'on') { arpVoices.add(id); W.noteOn(id, e.key, e.vel / 127); }
    else if (e.t === 'off') { arpVoices.delete(id); W.noteOff(id); }
    else if (e.t === 'panic') { for (const v of arpVoices) W.noteOff(v); arpVoices.clear(); }
  }
  function arpPump() {
    if (!running) return;
    const on = arpOn();
    if (!arp.core) { arp.sr = Math.round(ctx.sampleRate); arp.core = new AR.ArpCore(); arp.core.prepare(arp.sr, ARB);
      arp.host = AR.simHost({ sr: arp.sr, bpm: 120, playing: false }); arp.t0 = ctx.currentTime + 0.05; arp.next = 0; }
    if (!on && arp.on) {   // the module switched off: every note it holds ends now (the Arp's T4)
      for (const e of arp.core.reset()) arpFire(e);
      for (const v of arpVoices) W.noteOff(v); arpVoices.clear(); arpRefs.clear(); arp.q.length = 0;
    }
    arp.on = on;
    if (!on) { arp.t0 = ctx.currentTime + 0.05; arp.next = 0; return; }
    if (ctx.currentTime - (arp.t0 + arp.next / arp.sr) > 0.5) arp.t0 = ctx.currentTime - arp.next / arp.sr;   // a throttled tab skips ahead
    const S = arpSettings();
    let guard = 0;
    while (arp.t0 + arp.next / arp.sr < ctx.currentTime + AHEAD && guard++ < 64) {
      const at = arp.next, evs = arp.core.process({ n: ARB, transport: arp.host.at(at), settings: S, scale: { root: 0, mask: 0 }, in: arp.q.splice(0) });
      for (const e of evs) { const when = arp.t0 + (at + e.s) / arp.sr; setTimeout(() => arpFire(e), Math.max(0, (when - ctx.currentTime) * 1000)); }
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

  /* ---------- the wavetable picture (the shell calls this from its picture loop) ---------- */
  function drawWt(cv, v, pid, big) {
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
  function buildDock() {
    const bar = $('bar'); if (!bar) return;
    const dock = document.createElement('div'); dock.id = 'dmDock'; dock.className = 'dm-dock';
    dock.innerHTML = `
      <div class="dm-row">
        <button class="hd-btn hd-focus dm-go" id="dmStart" type="button">Start audio</button>
        <label class="dm-lab">Preset <select id="dmPreset" class="hd-focus"></select></label>
        <button class="hd-btn hd-focus" id="dmPlay" type="button" aria-pressed="false">Play keys: off</button>
        <span class="dm-lab">Octave <b id="dmOct">C3</b> <span class="hd-hint">(Z / X)</span></span>
        <button class="hd-btn hd-focus" id="dmMidi" type="button">MIDI</button>
        <span class="dm-meter" aria-hidden="true"><span id="dmMeter"></span></span>
        <button class="hd-btn hd-focus" id="dmAbout" type="button" aria-expanded="false">About this demo</button>
      </div>
      <div class="dm-keys" id="dmKeys" role="group" aria-label="On-screen keyboard"></div>
      <p class="dm-desc"><span id="dmDesc"></span> <span class="hd-hint" id="dmRoutes"></span></p>
      <p class="hd-msg dm-status" id="dmStatus" role="status">Building the factory wavetables…</p>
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
    $('dmAbout').addEventListener('click', () => { const b = $('dmAboutBox'), open = b.hidden; b.hidden = !open; $('dmAbout').setAttribute('aria-expanded', open); });
    $('dmAboutBox').innerHTML = window.HORDE_DEMO_ABOUT || '';
    buildKeys(); setOct();
  }

  window.GUI3_DEMO = { drawWt, start, loadPreset, tick, screenHost, watch, get running() { return running; }, get ctx() { return ctx; }, peak: () => peakShown };
  buildDock();
  W.build().then(() => {
    loadPreset('opening', { still: true });
    $('dmPreset').value = 'opening';
    setStatus('Ready. Press Start audio, then play the keys below, or switch Play keys on and use A to ’ on your keyboard.');
    setInterval(tick, 30);
    // ?page=<id> opens a page directly (a link to the FX page, say); an unknown id is ignored
    const pg = new URLSearchParams(location.search).get('page');
    if (pg && DATA.pages.some(p => p.id === pg)) window.GUI3_DEMO_HOOK.selectPage(pg);
  }).catch(e => setStatus('The wavetables did not build: ' + (e && e.message || e)));
})();
