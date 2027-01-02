/* GUI 3's no-audio engine stub (ROADMAP B584, ADR-316). horde, 2026-10-29.

   WHAT THIS IS. The engine's interface as SPEC-ENGINE section 7 states it, with no audio behind it: it
   keeps every parameter's normalised value v (IF-11), applies the laws of 5.1 for display, takes
   snapshots and restores them (RC-11.2), writes and reads the state document's members (IF-4, RC-9.3),
   passes parameter gestures back out unchanged (RC-11.3), and answers the observation view (IF-10)
   with what a silent engine has: the heard stepped values, zero counters, no voices.

   THE SEAM. GUI3Engine.METHODS is the engine's interface; the adapter (device.js) reaches it only
   through a transport (GUI3Engine.TRANSPORT, below), so it is mirror and confirm (ADR-319 item 3): the
   adapter shows what it sent at once, and a snapshot brings back only what the engine changed itself.
   SyncTransport refuses an engine that lacks a method, by name. The WebAssembly engine (SPEC-ENGINE
   IF-10, clean-room stage 8, ADR-280) plugs in behind an asynchronous transport with the same two
   methods; nothing above the transport changes. docs/design/gui3/README.md says what each owes.

   WHAT IS NOT THE ENGINE'S, and so is not here: the morph (its corners and position are the morph
   system's own state and reach the engine only as values, RC-11.1), the mod matrix and its routes
   (the device's, RC-4 deferred), and the undo history (the shell's, RC-11). device.js holds those.

   SHAPE ONLY. saveState's text is JSON carrying IF-4's members (version 1, every parameter's v, the
   two oscillators' ratios text); the exact text format is the suite's harness header's, not this
   file's. Version-0 documents (B.2) are refused: their translation is the engine's job.

   Deterministic: no clock, no random source; same calls, same answers. */
(function (root) {
  'use strict';
  var METHODS = ['manifest', 'setParam', 'getParam', 'value', 'display', 'snapshot', 'restore',
    'saveState', 'loadState', 'gesture', 'events', 'observe', 'clearClip'];
  var MINUS = '−';

  function clamp01(v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
  function frac(v) { return v - Math.floor(v); }

  /* x(v) for a continuous row: 5.1's law table. A stepped row's value is its option index. */
  function lawX(row, v) {
    var lo = row.lo, hi = row.hi;
    switch (row.law) {
      case 'lin': return lo + (hi - lo) * v;
      case 'lin, wraps': return lo + (hi - lo) * frac(v);
      case 'log': return lo * Math.pow(hi / lo, v);
      case 'pow': return lo + (hi - lo) * v * v;
      case 'log, off zone': return v <= 0.01 ? 0 : 0.004 * Math.pow(hi / 0.004, (v - 0.01) / 0.99);
      case 'dB': return v === 0 ? -Infinity : lo + (hi - lo) * v;
      // A hosted module's I/O gain (RS-4.6, docs/proposals/module-io-gain.md): dB = 48·(v − ½); a limiter face's
      // output is cut-only (A1): 0 dB from v = ½ up, and its −∞ detent at v = 0.
      case 'io': return 48 * (v - 0.5);
      case 'io-cut': return v === 0 ? -Infinity : Math.min(0, 48 * (v - 0.5));
      case 'step': return Math.round(v * (row.n - 1));
    }
    throw new Error('unknown law ' + row.law);
  }
  function snap(row, v) {
    v = clamp01(v);
    return row.law === 'step' ? (row.n === 1 ? 0 : Math.round(v * (row.n - 1)) / (row.n - 1)) : v;
  }
  function signed(x, digits) { var s = Math.abs(x).toFixed(digits); return (x > 0 ? '+' : x < 0 && Number(s) !== 0 ? MINUS : '') + s; }
  function fixed(x, digits) { return (x < 0 && Number(Math.abs(x).toFixed(digits)) !== 0 ? MINUS : '') + Math.abs(x).toFixed(digits); }

  /* The display shows the unit (IF-11). Presentation only: what the host, morph and mod move is v. */
  function display(row, v) {
    var x = lawX(row, v), u = row.unit;
    if (row.law === 'step') return row.options ? row.options[x] : String(row.lo + x);
    if (row.law === 'dB' || row.law === 'io' || row.law === 'io-cut') return x === -Infinity ? MINUS + '∞ dB' : signed(x, 1) + ' dB';
    if (row.law === 'log, off zone' && x === 0) return 'off';
    var bip = row.lo < 0;
    switch (u) {
      case 's': return x < 1 ? fixed(x * 1000, x < 0.01 ? 2 : 1) + ' ms' : fixed(x, 2) + ' s';
      case 'ms': return fixed(x, 1) + ' ms';
      case 'Hz': return x >= 1000 ? fixed(x / 1000, 2) + ' kHz' : fixed(x, x < 10 ? 2 : 0) + ' Hz';
      case '%': return (row.hi > 1 ? (bip ? signed(x, 0) : fixed(x, 0)) : (bip ? signed(x * 100, 0) : fixed(x * 100, 0))) + ' %';
      case 'st': return signed(x, 2) + ' st';
      case 'cents': return signed(x, 1) + ' ct';
      case '°': return (bip ? signed(x, 0) : fixed(x, 0)) + '°';
      case '×': return '×' + fixed(x, 2);
      case '/s': return fixed(x, x < 10 ? 1 : 0) + ' /s';
      case 'rad': return signed(x, 2) + ' rad';
      case 'cycle': return fixed(x, 3) + ' cyc';
      case '±cycle': return signed(x, 2) + ' cyc';
      case '±Hz': return signed(x, 2) + ' Hz';
      case 'harmonics': return signed(x, 1) + ' harm';
      default: return (bip ? signed(x, 2) : fixed(x, 2)) + (u && u !== '±' ? ' ' + u : '');
    }
  }

  function Stub(params) {
    if (!(this instanceof Stub)) return new Stub(params);
    var E = this, rows = params.slice(), by = Object.create(null), v = Object.create(null);
    rows.forEach(function (r) { by[r.key] = r; v[r.key] = r.default_v; });
    var ratios = { osc1: '1, 5/4, 3/2', osc2: '1, 5/4, 3/2' };   // 5.3: oscillator state, not a host parameter
    var refused = 0, out = [], extra = [];                        // extra: a loaded state's unknown members, in the order read (RC-9.3)
    function host(key) { var r = by[key]; return r && !r.reserved ? r : null; }

    /* MOCK METERS (IF-6), for the Mix page's console (B589 Channel strip). There is no audio, so a source's meter reads
       its own level as if fed a full-scale test tone, through IF-6's gate (a source that is off or muted is silent;
       while any source is soloed every source that is not soloed is silent); the output reads the sum of the sounding
       sources' gains times `out.level`. The clip latch (IF-6: "a latching clip flag ... readable and clearable") is set
       when a meter reads over 0 dBFS and cleared only by clearClip. Labelled MOCK wherever it is drawn. */
    var SOURCES = ['osc1', 'osc2', 'sub', 'noise'], latch = Object.create(null);
    function dbOf(key) { var r = by[key]; if (!r) return -Infinity; var x = lawX(r, v[key]); return x; }
    function isOn(key) { var r = by[key]; return !!r && r.options && r.options[lawX(r, v[key])] === 'on'; }
    function meters() {
      var anySolo = SOURCES.some(function (s) { return isOn(s + '.solo'); }), m = {}, sum = 0;
      SOURCES.forEach(function (s) {
        var silent = !isOn(s + '.on') || isOn(s + '.mute') || (anySolo && !isOn(s + '.solo'));
        var db = silent ? -Infinity : dbOf('mix.' + s);
        m[s] = db; if (db > -Infinity) sum += Math.pow(10, db / 20);
      });
      var outDb = dbOf('out.level');
      m.out = sum > 0 && outDb > -Infinity ? 20 * Math.log10(sum) + outDb : -Infinity;
      return m;
    }
    /* MOCK SUMMED VIEWS (ADR-333), for the Mix page's summed oscilloscope and spectrum: the sounding sources' test
       tones summed at their meters' gains and the output's level. One window of 128 samples: osc 1 a saw over two
       cycles, osc 2 a saw over three, the sub a sine over one, the noise a seeded draw (mulberry32, fixed seed); and
       24 bands: each oscillator's harmonics falling 1/k from its band, the sub in band 2, the noise flat. Deterministic,
       read-only, labelled MOCK wherever drawn; with audio the engine publishes the real ones (IF-10, RC-8). */
    var NOISE = (function () { var a = 0x5eed, out = []; for (var i = 0; i < 128; i++) { a |= 0; a = a + 0x6D2B79F5 | 0; var t = Math.imul(a ^ a >>> 15, 1 | a); t = t + Math.imul(t ^ t >>> 7, 61 | t) ^ t; out.push(2 * (((t ^ t >>> 14) >>> 0) / 4294967296) - 1); } return out; })();
    function summed() {
      var m = meters(), g = function (id) { return m[id] > -Infinity ? Math.pow(10, m[id] / 20) : 0; };
      var og = m.out > -Infinity ? Math.pow(10, dbOf('out.level') / 20) : 0, scope = [], bands = [], i, b;
      for (i = 0; i < 128; i++) {
        var t = i / 128;
        var x = g('osc1') * (2 * ((2 * t) % 1) - 1) + g('osc2') * (2 * ((3 * t) % 1) - 1) + g('sub') * Math.sin(2 * Math.PI * t) + g('noise') * NOISE[i];
        scope.push(x * og);
      }
      for (b = 0; b < 24; b++) {
        var lin = 0;
        if (b >= 4) lin += g('osc1') / (b - 3);
        if (b >= 6) lin += g('osc2') / (b - 5);
        if (b === 2) lin += g('sub');
        lin += g('noise') * .35;
        var db = lin * og > 0 ? 20 * Math.log10(lin * og) : -Infinity;
        bands.push(db === -Infinity ? 0 : Math.max(0, Math.min(1, (db + 60) / 66)));
      }
      return { scope: scope, bands: bands, mock: true };
    }
    function relatch() {
      var m = meters();
      for (var id in m) if (m[id] > 0) latch[id] = { on: true, max: Math.max(m[id], latch[id] && latch[id].on ? latch[id].max : -Infinity) };
    }

    E.manifest = function () { return rows; };
    /* A Param for an unknown key, or for a reserved row's, is refused and counted (5.1, PA-7). */
    E.setParam = function (key, val) {
      var r = host(key);
      if (!r || typeof val !== 'number' || val !== val) { refused++; return null; }
      v[key] = snap(r, val); relatch(); return v[key];
    };
    /* IF-6: clear a clip latch (from another thread, in the plugin). Returns whether one was set. */
    E.clearClip = function (id) { var was = !!(latch[id] && latch[id].on); latch[id] = { on: false, max: -Infinity }; return was; };
    E.getParam = function (key) { return by[key] ? (by[key].reserved ? 0 : v[key]) : null; };
    E.value = function (key) { var r = by[key]; return r ? lawX(r, E.getParam(key)) : null; };
    E.display = function (key, val) { var r = by[key]; return r ? display(r, val === undefined ? E.getParam(key) : snap(r, val)) : ''; };
    /* RC-11.2: every parameter's v and the ratios text; restore applies them as one set of changes (RC-11.4). */
    E.snapshot = function () { return { v: rows.map(function (r) { return v[r.key]; }), ratios: { osc1: ratios.osc1, osc2: ratios.osc2 } }; };
    E.restore = function (s) {
      if (!s || !s.v || s.v.length !== rows.length) return false;
      rows.forEach(function (r, i) { v[r.key] = s.v[i]; }); ratios = { osc1: s.ratios.osc1, osc2: s.ratios.osc2 }; relatch(); return true;
    };
    /* IF-4's members as JSON (SHAPE ONLY, see the header). Known keys in manifest order, then the unknown ones kept. */
    E.saveState = function () {
      var p = {}, top = {};
      rows.forEach(function (r) { p[r.key] = v[r.key]; });
      extra.forEach(function (e) { if (e.where === 'params') p[e.key] = e.value; });
      var doc = { version: 1, params: p, ratios: { osc1: ratios.osc1, osc2: ratios.osc2 } };
      extra.forEach(function (e) { if (e.where === 'top') top[e.key] = e.value; });
      for (var k in top) doc[k] = top[k];
      return JSON.stringify(doc);
    };
    E.loadState = function (text) {
      var d;
      try { d = JSON.parse(text); } catch (err) { return { ok: false, why: 'not JSON' }; }
      if (!d || d.version === undefined) return { ok: false, why: 'a version-0 document (B.2): its translation is the engine’s, not the stub’s' };
      if (d.version !== 1) return { ok: false, why: 'version ' + d.version + ' is newer than this build' };
      var keep = [];
      for (var k in d.params) {
        if (by[k]) v[k] = by[k].reserved ? d.params[k] : snap(by[k], d.params[k]);   // a reserved row's v is kept as read (5.1)
        else keep.push({ where: 'params', key: k, value: d.params[k] });
      }
      if (d.ratios) ratios = { osc1: String(d.ratios.osc1), osc2: String(d.ratios.osc2) };
      for (var t in d) if (t !== 'version' && t !== 'params' && t !== 'ratios') keep.push({ where: 'top', key: t, value: d[t] });
      extra = keep; relatch();
      return { ok: true };
    };
    /* RC-11.3: accepted and reported back unchanged; they change nothing in the sound. */
    E.gesture = function (key, phase) { if (phase !== 'begin' && phase !== 'end') return false; out.push({ type: 'gesture', key: key, phase: phase }); return true; };
    E.events = function () { var e = out; out = []; return e; };
    /* IF-10: read without changing anything. A silent engine has no voices; its counters (IF-9) stay 0.
       The heard value of every stepped key (IF-4) is the one thing it can report, and it does. */
    E.observe = function () {
      var heard = {};
      rows.forEach(function (r) { if (r.law === 'step' && !r.reserved) heard[r.key] = display(r, v[r.key]); });
      var m = meters(), mt = {};
      for (var id in m) mt[id] = { peak: m[id], clip: { on: !!(latch[id] && latch[id].on), max: latch[id] && latch[id].on ? latch[id].max : null } };
      return { source: 'stub', audio: false, voices: [], heard: heard, refused: refused, meters: mt, metersMock: true, sum: summed(),
        counters: { memberSamples: 0, edgesCorrected: 0, edgesLeftOver: 0, envelopeSteps: 0, voicesSounding: 0 } };
    };
  }

  /* THE TWO OTHER STUBS BEHIND THE SEAM (ADR-330). Not everything the shell edits is the engine's:
     - the morph's settings (Appendix D.2) and position are the morph RESOLVER's inputs (IF-12's calls), and
       "the morph's parameters reach the resolver, never the engine" (IF-11);
     - a hosted FX module's parameters are the RACK's (RC-5, IF-7: `fx/N` sets go to the rack, never to the
       engine), and Arp's are the device's MIDI module's.
     Each stub holds what it is sent, refuses (and counts) a key it does not own, and answers a read-only view. */
  function ResolverStub(rows) {
    var R = this, own = Object.create(null), settings = Object.create(null), pos = { x: 0.5, y: 0.5 }, refused = 0, keyModes = {}, keyCounts = {};
    rows.forEach(function (r) { own[r.key] = r; settings[r.key] = r.default_v; });
    R.settings = function (vals) { for (var k in vals) { if (own[k] && typeof vals[k] === 'number' && vals[k] === vals[k]) settings[k] = snap(own[k], vals[k]); else refused++; } };
    R.position = function (x, y) { pos = { x: x, y: y }; };
    R.modes = function (m, c) { keyModes = m; keyCounts = c; };   // MO-11: held for the real resolver; this stub flips nothing itself, and the device's stand-in plays them
    R.get = function (key) { return own[key] ? settings[key] : null; };
    R.observe = function () { var s = {}; for (var k in settings) s[k] = settings[k]; return { settings: s, position: { x: pos.x, y: pos.y }, modes: keyModes, counts: keyCounts, refused: refused }; };
  }
  function DeviceSideStub(rows) {
    var X = this, own = Object.create(null), vals = Object.create(null), refused = 0;
    rows.forEach(function (r) { own[r.key] = r; vals[r.key] = r.default_v; });
    /* `side` is 'rack' (a hosted module's key) or 'midi' (Arp's); a key sent to the wrong side is refused. */
    X.set = function (side, values) { for (var k in values) { var r = own[k]; if (r && r.target === side && !r.reserved && typeof values[k] === 'number' && values[k] === values[k]) vals[k] = snap(r, values[k]); else refused++; } };
    X.get = function (key) { return own[key] && !own[key].reserved ? vals[key] : null; };
    X.observe = function () { var o = {}; for (var k in vals) if (!own[k].reserved) o[k] = vals[k]; return { values: o, refused: refused }; };
  }

  /* THE TRANSPORT (ADR-319 item 3, B588). The adapter never calls an engine: it sends messages and hears
     snapshots, through any object with TRANSPORT (`send(msg)` and `onSnapshot(fn)`), so the way the sides
     talk can be swapped without touching the shell or the adapter. Messages:
       { type: 'set', seq, values: { key: v, ... } }     engine parameter values (one message for many keys)
       { type: 'gesture', seq, key, phase }              RC-11.3's begin and end
       { type: 'morph', seq, settings: { key: v } }      the morph's settings, to the resolver (IF-12)
       { type: 'position', seq, x, y }                   the morph position, to the resolver (IF-12)
       { type: 'modes', seq, modes, counts }             each key's mode and count (MO-11), to the resolver (IF-12)
       { type: 'rack', seq, values }                     a hosted module's values, to the rack (RC-5, IF-7)
       { type: 'midi', seq, values }                     Arp's values, to the device's MIDI module
       { type: 'clear', seq, id }                        clear a meter's clip latch (IF-6)
     A snapshot is { ack, params: { key: v }, events, observe, state, resolver, device }: `params` holds the
     engine's and the device side's values (namespaced keys, so they cannot collide); `ack` is the seq of the
     last message applied, so the adapter can tell a snapshot that has not yet seen its latest send (stale)
     from a change made on that side itself (host automation, a load, a clamp).
     This one is SYNCHRONOUS: send applies the message and publishes a snapshot before it returns. The two
     to come are written up in gui3/README.md: the AudioWorklet's postMessage (asynchronous, the engine
     publishes RC-8's snapshot on its own clock) and shared memory (B588: a SharedArrayBuffer double
     buffer, which needs cross-origin isolation). `publish()` is the stub's stand-in for a side publishing
     on its own; the seam check uses it to play host automation. */
  var TRANSPORT = ['send', 'onSnapshot'];
  function SyncTransport(engine, resolver, device) {
    var missing = METHODS.filter(function (m) { return !engine || typeof engine[m] !== 'function'; });
    if (missing.length) throw new Error('the engine lacks the seam’s methods: ' + missing.join(', '));
    var subs = [], ack = 0, rows = engine.manifest();
    function snapshot() {
      var p = {};
      rows.forEach(function (r) { if (!r.reserved) p[r.key] = engine.getParam(r.key); });
      var dv = device ? device.observe() : { values: {}, refused: 0 };
      for (var k in dv.values) p[k] = dv.values[k];
      return { ack: ack, params: p, events: engine.events(), observe: engine.observe(), state: engine.saveState(),
        resolver: resolver ? resolver.observe() : null, device: dv };
    }
    function publish() { var s = snapshot(); subs.forEach(function (fn) { fn(s); }); }
    return {
      send: function (m) {
        if (m.type === 'set') { for (var k in m.values) engine.setParam(k, m.values[k]); }
        else if (m.type === 'gesture') engine.gesture(m.key, m.phase);
        else if (m.type === 'morph' && resolver) resolver.settings(m.settings);
        else if (m.type === 'position' && resolver) resolver.position(m.x, m.y);
        else if (m.type === 'modes' && resolver) resolver.modes(m.modes, m.counts);
        else if ((m.type === 'rack' || m.type === 'midi') && device) device.set(m.type, m.values);
        else if (m.type === 'clear') engine.clearClip(m.id);
        else if (m.type === 'want' || m.type === 'preset') { /* the plug-in's (B628): the stub has no pictures to send, no bank and no Voices, so it acknowledges them and does nothing */ }
        else throw new Error('unknown message ' + m.type + (m.type === 'morph' || m.type === 'position' ? ' (no resolver behind this transport)' : m.type === 'rack' || m.type === 'midi' ? ' (no device side behind this transport)' : ''));
        ack = m.seq; publish();
      },
      onSnapshot: function (fn) { subs.push(fn); fn(snapshot()); },
      publish: publish,
      sides: { engine: true, resolver: !!resolver, device: !!device }
    };
  }

  /* THE PLUG-IN'S BRIDGE (docs/proposals/gui-on-engine.md section 3, B628). The page talks to the clean-room engine inside the
     test plug-in through the same two methods. What crosses is pinned there; what follows is the page's side of it.
       out: window.hordeNativeSend(JSON text) for every message, the stub's eight plus `want`, `preset` and `plugin`.
       in:  window.hordeNativeSnapshot(obj), called by the bridge. Every frame (1/30 s) carries `ack` and `observe`; `params`,
            `events`, `presets` and `plugin` ride only when they changed, and `state` only after a load or a save. A frame
            leaves out what didn't change, so the transport keeps the last of each and hands the adapter whole snapshots.
     The plug-in hosts the morph and plays the clean room's resolver (B636, B639), so `sides.resolver` is true and `morphHost`
     tells the adapter to send corners rather than resolved values (GUI-59). It has no device side (rack, MIDI module): `sides`
     says so, and the page draws those controls as not in this engine yet. The bridge acknowledges every seq, applied or held.
     `decode` is the one place the wire's shape becomes the page's, so the replay below runs exactly the plug-in's path. */
  var BRIDGE_SIDES = { engine: true, resolver: true, device: false };
  /* The schema both sides signed (section 3): each message type and the fields it carries. checkMessage answers null for a
     well-formed message, or why not. A `set` names engine rows only (rule 2: the page sends the others as their own types),
     and with `rows` given, only keys among them that aren't reserved (rule 1's "never sent blind", on the page's side too). */
  var MESSAGES = { set: ['values'], gesture: ['key', 'phase'], morph: ['settings'], position: ['x', 'y'], modes: ['modes', 'counts'],
    rack: ['values'], midi: ['values'], clear: ['id'], want: ['osc', 'members', 'cycles'], preset: ['index'],
    // GUI-59, the plug-in's morph (B636, B639): a corner's values, MO-25's save, MO-21's waypoints and their law, MO-24's lock
    // ADR-439, the 1.0 page: a mapping, an LFO's drawn shape, the user's own presets, and the plug-in's undo
    route: ['op', 'source', 'target'], shape: ['lfo', 'points'], library: ['op'], undo: [], redo: [],
    corner: ['index', 'values'], save: ['index'], waypoints: ['key', 'points'], waypointLaw: ['law', 'clamp'], lock: ['key', 'offsets'],
    hello: ['manifest_hash'] };   // hello: once at load, so the bridge answers with everything (presets, plugin, params) and compares the hash
  function checkMessage(m, rows) {
    if (!m || typeof m !== 'object') return 'not a message';
    if (typeof m.seq !== 'number') return (m.type || 'a message') + ' without a seq';
    var need = MESSAGES[m.type]; if (!need) return 'an unknown message type: ' + m.type;
    for (var i = 0; i < need.length; i++) if (!(need[i] in m)) return m.type + ' without ' + need[i];
    if (m.type === 'gesture' && m.phase !== 'begin' && m.phase !== 'end') return 'a gesture phase ' + m.phase;
    if ((m.type === 'corner' || m.type === 'save') && !(m.index === 0 || m.index === 1 || m.index === 2 || m.index === 3)) return m.type + ' for a corner ' + m.index + ', not 0 to 3';
    if (m.type === 'set' || m.type === 'corner') {   // a corner names engine rows by the same rules as a set (the bridge's `corner` case)
      var ok = rows ? rows.reduce(function (o, r) { if (!r.reserved) o[r.key] = 1; return o; }, {}) : null;
      for (var k in m.values) {
        // B711, GUI-74: a set may also name the test plug-in's preview keys (`preview.*`, published in hello.preview); the bridge
        // lists one it doesn't know in refused.unknown. A corner never may: those keys are never morphed.
        if (ok && !ok[k] && !(m.type === 'set' && k.lastIndexOf('preview.', 0) === 0)) return 'a ' + m.type + ' naming ' + k + ', not one of the engine\u2019s rows';
        if (typeof m.values[k] !== 'number' || m.values[k] !== m.values[k]) return 'a ' + m.type + ' with a value for ' + k + ' that isn\u2019t a number';
      }
    }
    return null;
  }
  function guard(m, rows) { var why = checkMessage(m, rows); if (why) throw new Error('the bridge refuses ' + why); }
  function dB(p) { return p > 0 ? 20 * Math.log10(p) : -Infinity; }
  function floats(a) { return a ? Float32Array.from(a) : null; }
  /* RC-8's frame as the page reads it. Meter peaks cross as linear amplitude and the clip latch as a boolean; the page's
     meters read dBFS and { on, max } (the stub's shape), so they're converted here and nowhere else. */
  function decode(o) {
    if (!o) return null;
    var mt = {}, m = o.meters || {};
    for (var id in m) mt[id] = { peak: dB(+m[id].peak || 0), clip: { on: !!m[id].clip, max: null } };
    return { source: 'engine', audio: true, sounding: !!o.sounding, heard: o.heard || {}, refused: 0, meters: mt, sum: null,
      latches: o.latches || { clip: false, nonFinite: false }, counters: o.counters || {},
      voices: (o.voices || []).map(function (v) {
        return { level: +v.level || 0, env: v.env || [], notes: v.notes || null,
          // `osc` is always [Osc 1, Osc 2, Osc 3], null where `want` didn't ask; phases are θ in cycles (SPEC-ENGINE's table), a blade's pos and width too
          osc: [0, 1, 2].map(function (k) { var c = (v.osc || [])[k]; return c ? { R: +c.R || 0, psi: +c.psi || 0, frame: +c.frame || 0, phases: floats(c.phases), levels: floats(c.levels), blades: c.blades || [] } : null; }) };
      }) };
  }
  /* Keeps the last of each part a frame may leave out. */
  function Merger() {
    var last = { ack: 0, params: {}, events: [], observe: null, state: null, presets: null, plugin: null, hello: null, mismatch: null, refused: null, load: null, resolver: null, device: null, morph: null,
      mod: null, modLive: null, modRefused: null, library: null, replies: null, history: null };
    return function (f) {
      // hello: the bridge's answer to ours, { build, manifest_hash }; mismatch: { expected, got, keys } or null, so null is kept as said
      last = { ack: f.ack === undefined ? last.ack : f.ack, params: f.params || {}, events: f.events || [], observe: f.observe ? decode(f.observe) : last.observe,
        state: f.state === undefined ? last.state : f.state, presets: f.presets || last.presets, plugin: f.plugin || last.plugin,
        hello: f.hello || last.hello, mismatch: 'mismatch' in f ? f.mismatch : last.mismatch, refused: f.refused || last.refused, load: f.load || last.load, resolver: null, device: null,   // load: what the last project the host opened could not have here
        // ADR-439: `mod` and `replies` are each frame's own, applied once; the rest are kept until said again. `library` may say `current` alone: the lists stay
        mod: f.mod || null, replies: f.replies || null, modLive: f.modLive || last.modLive, modRefused: f.modRefused || last.modRefused, library: f.library ? Object.assign({}, last.library, f.library) : last.library, history: 'history' in f ? f.history : last.history,
        morph: f.morph || null };   // GUI-59: a frame's morph member is mostly changes, so it isn't kept: the adapter applies each one
      return last;
    };
  }
  function NativeTransport(w, rows) {
    w = w || root;
    var subs = [], merge = Merger(), cur = merge({});
    w.hordeNativeSnapshot = function (f) { cur = merge(f || {}); subs.forEach(function (fn) { fn(cur); }); };
    return {
      sides: BRIDGE_SIDES, native: true, morphHost: true,
      send: function (m) { guard(m, rows); w.hordeNativeSend(JSON.stringify(m)); },
      onSnapshot: function (fn) { subs.push(fn); fn(cur); }
    };
  }
  /* RECORDED FRAMES, for testing the page with no plug-in (section 7). `frames` are what the bridge handed
     hordeNativeSnapshot, in order. Every send is acknowledged at once, as the bridge does, and never refused; `sent` keeps
     them for a test to read. `tick(now)` plays one frame per 1/30 s of the page's own clock and loops; `frozen` holds the
     first frame, the must-fail control for "the pictures move". No clock of its own: the page's frame time drives it. */
  function ReplayTransport(frames, opts) {
    opts = opts || {};
    var subs = [], merge = Merger(), i = 0, at = null, ack = 0, sent = [], cur = merge(frames[0] || {});
    function publish(f) { var g = {}; for (var k in f) g[k] = f[k]; g.ack = ack; cur = merge(g); subs.forEach(function (fn) { fn(cur); }); }
    return {
      sides: BRIDGE_SIDES, replay: true, morphHost: true, sent: sent,
      // a frame as if the bridge sent it now, with its own ack (so a test can send a stale one): the replay's frames carry no morph member
      push: function (f) { cur = merge(f); subs.forEach(function (fn) { fn(cur); }); },
      send: function (m) { guard(m, opts.rows); sent.push(m); if (!opts.noAck) ack = m.seq; publish({}); },   // noAck: the seam check's plant
      onSnapshot: function (fn) { subs.push(fn); fn(cur); },
      tick: function (now) {
        if (opts.frozen || !frames.length || now === undefined) return;
        if (at === null) at = now;
        var n = Math.floor((now - at) / (1000 / 30));
        if (n === i) return; i = n; publish(frames[i % frames.length]);
      }
    };
  }

  root.GUI3Engine = { METHODS: METHODS, TRANSPORT: TRANSPORT, Stub: Stub, ResolverStub: ResolverStub, DeviceSideStub: DeviceSideStub,
    SyncTransport: SyncTransport, NativeTransport: NativeTransport, ReplayTransport: ReplayTransport, decode: decode, checkMessage: checkMessage, MESSAGES: MESSAGES,
    lawX: lawX, snap: snap, display: display };
})(typeof window !== 'undefined' ? window : globalThis);
