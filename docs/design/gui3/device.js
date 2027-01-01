/* GUI 3's device layer: the ONE adapter the shell talks to (ROADMAP B584, ADR-316, ADR-319). horde, 2026-10-29.

   The shell never reaches the engine. It calls this, which holds what the spec says is NOT the engine's,
   and sends the result to the engine as parameter values through a swappable transport:
     - the morph: four corners per morphing parameter, the position, morph on or off, the corner audible
       while it is off, and each corner's name and saved preset (RC-11.1: the morph system's own state).
       Morphable rows blend; Structural rows flip to their owner corner (IF-4); Device rows stay out of
       the morph and hold one value.
       MORPH OFF (ADR-319 item 1): only the audible corner (A by default, chosen on the Morph page) sounds
       and takes writes; B to D (the other three) are silent and frozen: a write addressed to one of them
       is refused, and their values come back unchanged when morph turns on again.
     - the mod routes: the device's matrix (RC-4: the matrix and every route are deferred from the
       engine). A route is refused unless its destination is a continuous host parameter of the
       manifest (RC-4's must-not) and its source is one IF-3 says the engine publishes.
     - the history: undo and redo over device snapshots (RC-11: the stack lives in the shell, not the
       engine). One gesture is one step (RC-11.3's begin and end go to the engine as they come); a
       write outside a gesture is a step of its own; a write that changes nothing is no step. Turning
       morph on or off is a step (ADR-319 item 2); the morph position is performance and is not.
   MIRROR AND CONFIRM (ADR-319 item 3). Every value is shown the moment it is sent (`shown` reads the
   adapter's own state). A snapshot from the engine changes the display only where the engine changed a
   value itself: it is skipped for a key whose latest send the snapshot has not yet seen (its `ack` is
   older: stale) and for the key being dragged, and otherwise a value that differs from what was sent is
   engine-originated and shown until the user writes that key again.
   The transport is any object with GUI3Engine.TRANSPORT (`send`, `onSnapshot`): GUI3Engine.SyncTransport
   over the stub today; the AudioWorklet and shared-memory transports later (gui3/README.md).

   OWNERSHIP IS THE SPEC'S PICK (GUI-97; the human, 2026-12-17: "Port the spec's pick"). A key's owner under
   Quantum is SPEC-ENGINE's MO-6 draw and MO-7 pick, and only a Structural key latches, by MO-8's margin
   (a band of 0.1 on an edge with equal draw terms). Until GUI-97 this was a stand-in, the weight plus a
   seeded offset, latched for EVERY key by an absolute 0.1 of weight: Morphable keys then read different
   corners at one pad point depending on the side they came from, over a band up to 0.2 wide (the human's
   report, 2026-12-17). A region lock is MO-24's: offsets on the log weights, so one score serves both.

   Deterministic: mulberry32 streams seeded per key (no clock, no Math.random). */
(function (root) {
  'use strict';
  var NAME_MAX = 40;
  /* IF-3's published per-voice sources, plus IF-1's velocity, aftertouch and the four MPE expressions.
     The LFOs are the device's and aren't in the engine yet (RC-4 deferred): they're listed MOCK, so the Mod page's editor has something to edit (GUI-37). The macros and the XY's axes
     aren't in the engine either (B89): they're here, MOCK, so routes can carry them until the intent bus does (GUI-9). The
     axes are bipolar because they rest at the pad's centre, so a new mapping offsets nothing until the puck moves. */
  var DEFAULT_SOURCES = [
    { id: 'env1', name: 'ENV 1', kind: 'env' }, { id: 'env2', name: 'ENV 2', kind: 'env' },
    { id: 'env3', name: 'ENV 3', kind: 'env' }, { id: 'env4', name: 'ENV 4', kind: 'env' },
    { id: 'lfo1', name: 'LFO 1', kind: 'lfo', pol: 'bi' }, { id: 'lfo2', name: 'LFO 2', kind: 'lfo', pol: 'bi' },
    { id: 'lfo3', name: 'LFO 3', kind: 'lfo', pol: 'bi' }, { id: 'lfo4', name: 'LFO 4', kind: 'lfo', pol: 'bi' },
    { id: 'velocity', name: 'Velocity', kind: 'engine' }, { id: 'aftertouch', name: 'Aftertouch', kind: 'engine' },
    { id: 'osc1R', name: 'Osc 1 R', kind: 'engine' }, { id: 'osc1Psi', name: 'Osc 1 ψ', kind: 'engine' },
    { id: 'osc2R', name: 'Osc 2 R', kind: 'engine' }, { id: 'osc2Psi', name: 'Osc 2 ψ', kind: 'engine' },
    { id: 'onset', name: 'Onset burst', kind: 'engine' }, { id: 'gravity', name: 'Gravity offset', kind: 'engine' },
    { id: 'vibrato', name: 'Vibrato', kind: 'engine' }, { id: 'expression', name: 'Expression', kind: 'engine' },
    { id: 'brightness', name: 'Brightness', kind: 'engine' }, { id: 'pressure', name: 'Pressure', kind: 'engine' },
    { id: 'macro1', name: 'Tone', kind: 'macro' }, { id: 'macro2', name: 'Space', kind: 'macro' },
    { id: 'macro3', name: 'Time', kind: 'macro' }, { id: 'macro4', name: 'Motion', kind: 'macro' },
    { id: 'macro5', name: 'Macro 5', kind: 'macro' }, { id: 'macro6', name: 'Macro 6', kind: 'macro' },
    { id: 'macro7', name: 'Macro 7', kind: 'macro' }, { id: 'macro8', name: 'Macro 8', kind: 'macro' },
    { id: 'xyx', name: 'XY X', kind: 'macro', pol: 'bi' }, { id: 'xyy', name: 'XY Y', kind: 'macro', pol: 'bi' }
  ];
  var POLS = ['uni', 'bi', 'inv', 'ctl'], CORNER_IDS = ['A', 'B', 'C', 'D'];

  function mulberry32(a) { return function () { a |= 0; a = a + 0x6D2B79F5 | 0; var t = Math.imul(a ^ a >>> 15, 1 | a); t = t + Math.imul(t ^ t >>> 7, 61 | t) ^ t; return ((t ^ t >>> 14) >>> 0) / 4294967296; }; }
  function hash32(s) { var x = 2166136261; for (var i = 0; i < s.length; i++) { x ^= s.charCodeAt(i); x = Math.imul(x, 16777619); } return x >>> 0; }
  function clamp01(v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

  /* ---- The quantum pick, exactly as SPEC-ENGINE Appendix D states it (GUI-97). Pure: no device state. ----
     One score serves an unlocked key and a locked one: s[c] = ℓ[c] + b[c], ℓ[c] = ln w[c] (−10¹² where w[c] ≤ 10⁻⁹).
     Unlocked, b = T·o with o = (1 − h)·g_k + h·g* (MO-7's score times T, which keeps the argmax and turns MO-8's
     margin ln(0.55/0.45)/T into ln(0.55/0.45)); locked, b is MO-24's δ. b[A] is 0 in both, so "lock as is" is b itself. */
  var LATCH = Math.log(0.55 / 0.45), LOCK_MAX = 1e6;
  // MO-6: FNV-1a over the purpose's UTF-8 bytes THEN the seed's four bytes, least significant first (§34.3's must-fail:
  // the seed hashed first), seeding the mulberry32 above; Math.imul and >>> keep every step modulo 2³² and unsigned.
  function streamOf(purpose, S) {
    var b = unescape(encodeURIComponent(purpose)), h = 0x811C9DC5, i;   // one char per UTF-8 byte
    for (i = 0; i < b.length; i++) h = Math.imul(h ^ b.charCodeAt(i), 0x01000193);
    for (i = 0; i < 4; i++) h = Math.imul(h ^ ((S >>> (8 * i)) & 255), 0x01000193);
    return { state: h >>> 0, next: mulberry32(h >>> 0) };
  }
  function gumbel4(purpose, S) {
    var g = streamOf(purpose, S).next;
    return [0, 1, 2, 3].map(function () { var u = Math.min(1 - 1e-9, Math.max(1e-9, g())); return -Math.log(-Math.log(u)); });
  }
  function ell(w) { return w.map(function (x) { return x > 1e-9 ? Math.log(x) : -1e12; }); }
  // A key's unlocked offsets at temperature T (MO-7 clamps it to 0.02), cohesion h and integer seed S.
  function drawOffsets(key, T, h, S) {
    var gk = gumbel4('morph/key/' + key, S), gs = gumbel4('morph/shared', S), t = Math.max(0.02, T);
    var o = gk.map(function (g, c) { return t * ((1 - h) * g + h * gs[c]); });
    return o.map(function (x) { return x - o[0]; });
  }
  function scoresOf(w, b) { var l = ell(w); return l.map(function (x, c) { return x + b[c]; }); }
  function argmax(s) { var best = 0; for (var c = 1; c < 4; c++) if (s[c] > s[best]) best = c; return best; }   // the lowest corner on a tie
  function bilinear(x, y) { return [(1 - x) * (1 - y), x * (1 - y), (1 - x) * y, x * y]; }
  var QUANTUM = { LATCH: LATCH, streamOf: streamOf, gumbel4: gumbel4, drawOffsets: drawOffsets, scoresOf: scoresOf, argmax: argmax, bilinear: bilinear };
  function copy(o) { var c = {}; for (var k in o) c[k] = o[k]; return c; }

  function create(data, transport, opts) {
    opts = opts || {};
    if (!root.GUI3Engine) throw new Error('GUI3Engine (engine-stub.js) is not loaded: the seam has no interface to check against');
    var missing = root.GUI3Engine.TRANSPORT.filter(function (m) { return !transport || typeof transport[m] !== 'function'; });
    if (missing.length) throw new Error('the transport lacks the seam’s methods: ' + missing.join(', '));
    var seed = opts.seed === undefined ? 1 : opts.seed >>> 0;
    var SOURCES = data.modSources || DEFAULT_SOURCES;   // the plug-in's own ids where it has the modulation (ADR-439)
    var rows = data.params.filter(function (r) { return !r.reserved; }), by = Object.create(null);
    rows.forEach(function (r) { by[r.key] = r; });
    var morphing = rows.filter(function (r) { return r.class !== 'D'; });
    var drawn = Object.create(null), drawnAt = null, wasOn = false;   // a key's unlocked offsets, kept while D.2's Temperature, Cohesion and seed stay put

    // st is everything undo restores. The morph position (pos) is deliberately outside it (ADR-319 item 2).
    var st = { corners: [{}, {}, {}, {}], dev: {}, routes: [], nextRoute: 1, morphOn: false, audible: 0,
      names: [null, null, null, null], saved: [null, null, null, null], regions: {},   // regions: a row's own locked region offsets (B269), so undo restores them
      pins: {}, blend: { law: 'tps', clamp: true },
      modes: {}, counts: {} };   // MO-11: a key's mode and count, where they differ from the defaults. Per patch, never morphed
      // a row's waypoints (B235) and the patch's waypoint law (B272). Held, drawn and undone; the stub's blend doesn't hear them
    morphing.forEach(function (r) { for (var i = 0; i < 4; i++) st.corners[i][r.key] = r.default_v; });
    rows.forEach(function (r) { if (r.class === 'D') st.dev[r.key] = r.default_v; });
    var pos = { x: 0.5, y: 0.5 }, owners = Object.create(null);
    /* The undo tree (ADR-160, B119; was a flat stack): a node per gesture, holding the state before and after it. Going back and editing branches, so nothing you
       pass through is lost. Capped at 200, and eviction takes the oldest node OFF the path to where you stand, so a base you keep branching from outlives an abandoned run. */
    var HIST_CAP = 200, nodes = [], cur = null, nextNode = 0, tx = null, rev = 0;
    function newRoot() { nodes = [{ i: nextNode++, parent: -1, tick: 0, label: 'Start', before: null, after: null, last: null }]; cur = nodes[0]; }
    newRoot();
    function nodeOf(i) { for (var k = 0; k < nodes.length; k++) if (nodes[k].i === i) return nodes[k]; return null; }
    function childrenOf(n) { return nodes.filter(function (c) { return c.parent === n.i; }); }
    function pathOf(n) { var out = []; for (var q = n, g = 0; q && g <= HIST_CAP + 1; q = q.parent < 0 ? null : nodeOf(q.parent), g++) out.unshift(q); return out; }
    /* Redo goes back the way you came, else to the newest branch. */
    function redoChild(n) { var l = n.last !== null ? nodeOf(n.last) : null, c = childrenOf(n); return l && l.parent === n.i ? l : c.length ? c[c.length - 1] : null; }
    function evict() {
      while (nodes.length > HIST_CAP) {
        var on = {}; pathOf(cur).forEach(function (q) { on[q.i] = true; });
        var gone = nodes.filter(function (q) { return !on[q.i]; })[0] || nodes[0];
        nodes.splice(nodes.indexOf(gone), 1);
        nodes.forEach(function (q) { if (q.parent === gone.i) q.parent = -1; });   // its children become roots of their own
      }
    }
    var seq = 0, sentSeq = Object.create(null), sentV = Object.create(null), fromEngine = Object.create(null);
    var previewV = Object.create(null), previewSeq = Object.create(null), previewDrag = null;   // GUI-74: the test plug-in's preview keys (D.preview)
    var lastSnap = null, events = [];
    /* THE MORPH BEHIND A BRIDGE (GUI-59; B636, B639). When the transport hosts the morph (`morphHost`: the test plug-in, or a
       replay of it), the plug-in's resolver is the only source of every key it resolves (IF-12), and it refuses and counts a
       `set` of one. So while morph is on no resolved value goes as a set; each corner's values go as `corner` messages instead,
       diffed against what that corner last sent, whatever wrote them (an edit, revert, Scatter, a reset, MO-12's Exempt, undo).
       Waypoints and their law go as their own messages, and Save current sound is a `save`, read back from the next frames.
       The plug-in's state comes back in each frame's `morph` member and is adopted where it differs from what was sent, never
       as an undo step, skipping what a frame hasn't yet seen of our sends (the params' rule). Region locks stay in the page:
       their offsets are the ownership stand-in's, and the bridge can't yet read the offsets a lock "as is" should take. */
    var HOST = !!transport.morphHost;
    var sentCorner = [{}, {}, {}, {}], cornerSeq = [{}, {}, {}, {}], sentPins = {}, sentLaw = null, pinsSeq = 0, modesSeq = 0, posSeq = 0;
    var mo = { dropped: 0, unknown: 0, levels: null, counters: null, heard: {} }, saving = null, posTimer = null, posDue = null;
    var loaded = !opts.adopt;   // on a bridge nothing about the corners goes until hello's answer: the page's defaults would overwrite what the plug-in restored
    var LAW_WIRE = { tps: 'tps', tind: 'tin' }, LAW_PAGE = { tps: 'tps', tin: 'tind' };   // the page's TIN·Δ is MO-21's "tin"
    var pending = [];                                // sources activated with the bank's + and not yet mapped (B556): never saved, never undone
    var D = {};

    function snap(r, v) { return root.GUI3Engine.snap(r, v); }
    function weights() {
      if (!st.morphOn) { var w = [0, 0, 0, 0]; w[st.audible] = 1; return w; }
      var x = pos.x, y = pos.y; return [(1 - x) * (1 - y), x * (1 - y), (1 - x) * y, x * y];
    }
    /* A row's four region offsets, the ones the pad paints: its own lock (MO-24's δ), else its draw at D.2's Temperature, Cohesion and
       seed (MO-6, MO-7). One function, so the pad, the grid and the knobs can't disagree about who owns a row (ADR-110). */
    function dx(k, d) { var r = by[k]; return r ? root.GUI3Engine.lawX(r, k in st.dev ? st.dev[k] : r.default_v) : d; }
    function offsets(key) {
      if (st.regions[key]) return st.regions[key];
      var T = dx('morph.temperature', 1), h = dx('morph.cohesion', 0.3), S = dx('morph.seed', 1024) >>> 0, at = T + '|' + h + '|' + S;
      if (drawnAt !== at) { drawnAt = at; drawn = Object.create(null); }
      return drawn[key] || (drawn[key] = drawOffsets(key, T, h, S));
    }
    function scoresAt(key, x, y) { return scoresOf(bilinear(x, y), offsets(key)); }
    /* MO-7's pick, and MO-8's latch for a Structural key alone: a Morphable key follows its pick at every crossing, so it reads one
       corner at a pad point whichever side it came from. A key takes its pick, unlatched, at the first resolution with morph on. */
    function reown() {
      var w = weights();
      morphing.forEach(function (r) {
        if (!st.morphOn) { owners[r.key] = st.audible; return; }
        var s = scoresOf(w, offsets(r.key)), best = argmax(s), cur = owners[r.key];
        owners[r.key] = r.class === 'S' && wasOn && cur !== undefined && !(s[best] - s[cur] > LATCH) ? cur : best;
      });
      wasOn = st.morphOn;
    }
    /* The pad's region edits, on MO-24's offsets (the bundle's own are for its weight-plus-offset stand-in). A boundary drag puts (x, y)
       on the k|m line keeping the pair's sum; the share solver moves each offset by the log of the share it lacks, damped, 28 fixed
       steps from `from`, so one target gives one answer. Both keep δ[A] = 0 and every |δ| within MO-24's 10⁶. */
    function settle(L) { var a = L[0]; for (var q = 0; q < 4; q++) L[q] = Math.max(-LOCK_MAX, Math.min(LOCK_MAX, L[q] - a)); }
    function dragBoundary(key, k, m, x, y) {
      var L = st.regions[key]; if (!L) return;
      x = Math.min(.998, Math.max(.002, x)); y = Math.min(.998, Math.max(.002, y));
      var l = ell(bilinear(x, y)), d = l[m] - l[k], s = L[k] + L[m];
      L[k] = (s + d) / 2; L[m] = (s - d) / 2; settle(L);
    }
    function shares(key, G) {
      G = G || 48; var b = offsets(key), n = [0, 0, 0, 0];
      for (var gy = 0; gy < G; gy++) for (var gx = 0; gx < G; gx++) n[argmax(scoresOf(bilinear((gx + .5) / G, (gy + .5) / G), b))]++;
      return n.map(function (c) { return c / (G * G); });
    }
    function solveShares(key, target, from) {
      var L = st.regions[key], q; if (!L) return;
      for (q = 0; q < 4; q++) L[q] = from[q];
      for (var it = 0; it < 28; it++) {
        var s = shares(key, 48), lr = .9 * (1 - it / 40);
        for (q = 0; q < 4; q++) L[q] += lr * (Math.log(Math.max(target[q], 1e-3)) - Math.log(Math.max(s[q], 1e-3)));
        settle(L);
      }
    }
    /* morph.on and morph.audible are D.2 rows (ADR-330) and also the adapter's own morph state (ADR-319): one value,
       read from the state, so the chrome's switch, the Morph page's control and the resolver never disagree. */
    function heard(key) {
      var r = by[key]; if (!r) return null;
      if (key === 'morph.on') return st.morphOn ? 1 : 0;
      if (key === 'morph.audible') return st.audible / 3;
      if (r.class === 'D') return st.dev[key];
      if (HOST && st.morphOn && key in mo.heard) return mo.heard[key];   // GUI-59: what the plug-in's resolver plays, not the stand-in's blend
      if (st.modes[key] === 'exempt') return st.corners[0][key];   // MO-12: corner A's value, at every position
      if (r.class === 'S' || st.modes[key] === 'quantum') return st.corners[owners[key]][key];   // MO-11: flips at its boundaries, whatever the law is
      var w = weights(), b = 0; for (var i = 0; i < 4; i++) b += w[i] * st.corners[i][key]; return b;
    }
    /* Send the heard values of `keys` (all by default) as one message. A value the adapter sends replaces an
       engine-originated one for that key, so a key the engine had changed is always re-sent, even when our
       own value did not move (else the engine would keep its value while the display showed ours). */
    /* Each value goes to the side that owns it (ADR-330): the engine's to the engine (IF-11), the morph's settings to
       the resolver (IF-12: "the morph's parameters reach the resolver, never the engine"), a hosted module's to the
       rack (RC-5, IF-7) and Arp's to the device's MIDI module. One message per side. */
    var MSG = { engine: 'set', resolver: 'morph', rack: 'rack', midi: 'midi' };
    function send(keys) {
      var by_t = {}, n = 0;
      (keys || rows.map(function (r) { return r.key; })).forEach(function (k) {
        if (by[k].gone) return;   // a row this engine hasn't got (play.js): the plug-in would list it as refused
        if (HOST && st.morphOn && by[k].class !== 'D' && (by[k].target || 'engine') === 'engine') return;   // the resolver's alone (IF-12): its corners go instead
        var v = heard(k), had = k in fromEngine; delete fromEngine[k];
        if (!had && sentV[k] === v) return;
        var t = MSG[by[k].target || 'engine'];
        (by_t[t] = by_t[t] || {})[k] = v; n++;
      });
      // On a bridge the morph's settings go first, so the sets that morph off allows arrive after it is off, not while it's on
      if (n) (HOST ? ['morph', 'set', 'rack', 'midi'] : ['set', 'morph', 'rack', 'midi']).forEach(function (t) {
        var vals = by_t[t]; if (!vals) return;
        var s = ++seq;
        for (var k in vals) { sentV[k] = vals[k]; sentSeq[k] = s; }
        say(t === 'morph' ? { type: t, seq: s, settings: vals } : { type: t, seq: s, values: vals });
      });
      if (HOST && loaded) { syncCorners(); syncPins(); }
    }
    /* GUI-59: each corner's engine rows that differ from what that corner last sent, as one `corner` message per corner. The
       audible corner while morph is off goes too: the bridge writes it into that corner, and the set above into the engine. */
    function syncCorners() {
      for (var c = 0; c < 4; c++) {
        var vals = {}, n = 0;
        morphing.forEach(function (r) {
          if (r.gone || (r.target || 'engine') !== 'engine') return;
          var v = st.corners[c][r.key]; if (sentCorner[c][r.key] !== v) { vals[r.key] = v; n++; }
        });
        if (!n) continue;
        var s = ++seq;
        for (var k in vals) { sentCorner[c][k] = vals[k]; cornerSeq[c][k] = s; }
        say({ type: 'corner', seq: s, index: c, values: vals });
      }
    }
    /* MO-21's waypoints, a key's whole list when it changed (an empty list clears it), and the patch's waypoint law and clamp. */
    function syncPins() {
      var keys = {}, k;
      for (k in st.pins) keys[k] = 1;
      for (k in sentPins) keys[k] = 1;
      for (k in keys) {
        var now = JSON.stringify(st.pins[k] || []); if (sentPins[k] === now) continue;
        sentPins[k] = now; pinsSeq = ++seq;
        transport.send({ type: 'waypoints', seq: pinsSeq, key: k, points: (st.pins[k] || []).map(function (p) { return { x: p[0], y: p[1], v: p[2] }; }) });
      }
      var law = st.blend.law + '|' + st.blend.clamp;
      if (law !== sentLaw) { sentLaw = law; pinsSeq = ++seq; transport.send({ type: 'waypointLaw', seq: pinsSeq, law: LAW_WIRE[st.blend.law] || 'tps', clamp: !!st.blend.clamp }); }
    }
    /* B639: the position, at most one a frame while the puck is dragged; the last one always goes. */
    function sendPosition() {
      posDue = { x: pos.x, y: pos.y };
      if (posTimer !== null) return;
      flushPosition();
      posTimer = setTimeout(function () { posTimer = null; flushPosition(); }, 1000 / 60);
    }
    function flushPosition() { var p = posDue; posDue = null; if (!p) return; posSeq = ++seq; transport.send({ type: 'position', seq: posSeq, x: p.x, y: p.y }); }
    /* GUI-59: a frame's `morph` member (bridge_core.cpp, morph_json). The counts, the levels and the counters every frame; the
       rest only where the plug-in's state differs from what it last told this page. */
    function adoptMorph(m, ack) {
      var moved = false, k, c, r, v;
      mo.dropped = +m.dropped || 0; mo.unknown = +m.unknown || 0;
      if (m.levels) mo.levels = m.levels;
      if (m.counters) mo.counters = m.counters;
      if (m.heard) for (k in m.heard) mo.heard[k] = m.heard[k];
      // host automation of morph.x and morph.y moves the pad, unless our own position hasn't reached the plug-in yet
      if (typeof m.x === 'number' && typeof m.y === 'number' && ack >= posSeq && posDue === null && (m.x !== pos.x || m.y !== pos.y)) { pos = { x: m.x, y: m.y }; moved = true; }
      if (m.settings) for (k in m.settings) {
        r = by[k]; if (!r || (sentSeq[k] !== undefined && ack < sentSeq[k])) continue;
        v = m.settings[k]; sentV[k] = v;
        if (k === 'morph.on') { if ((v >= 0.5) !== st.morphOn) { st.morphOn = v >= 0.5; moved = true; } }
        else if (k === 'morph.audible') { if (Math.round(v * 3) !== st.audible) { st.audible = Math.round(v * 3); moved = true; } }
        else if (r.class === 'D' && st.dev[k] !== v) { st.dev[k] = v; moved = true; }
      }
      if (m.modes && ack >= modesSeq) {
        var counts = m.counts || {};
        if (JSON.stringify(m.modes) !== JSON.stringify(st.modes) || JSON.stringify(counts) !== JSON.stringify(st.counts)) { st.modes = copy(m.modes); st.counts = copy(counts); moved = true; }
      }
      if (m.corners) for (c = 0; c < 4; c++) for (k in m.corners[c] || {}) {
        r = by[k]; if (!r || r.class === 'D' || (cornerSeq[c][k] !== undefined && ack < cornerSeq[c][k])) continue;
        v = m.corners[c][k]; sentCorner[c][k] = v;
        if (st.corners[c][k] !== v) { st.corners[c][k] = v; moved = true; }
      }
      if (m.waypoints && ack >= pinsSeq) {
        var pins = {}; for (k in m.waypoints) if (by[k]) pins[k] = m.waypoints[k].map(function (p) { return p.slice(); });
        if (JSON.stringify(pins) !== JSON.stringify(st.pins)) { st.pins = pins; moved = true; }
        var was = sentPins; sentPins = {}; for (k in was) sentPins[k] = '[]'; for (k in pins) sentPins[k] = JSON.stringify(pins[k]);
      }
      if (m.waypointLaw && ack >= pinsSeq) {
        var lw = LAW_PAGE[m.waypointLaw.law] || 'tps', cl = !!m.waypointLaw.clamp;
        if (lw !== st.blend.law || cl !== st.blend.clamp) { st.blend = { law: lw, clamp: cl }; moved = true; }
        sentLaw = lw + '|' + cl;
      }
      // MO-25: the saved corner comes back as that corner's changed rows. It becomes the corner's saved preset, and the save's
      // undo step learns it, so redo brings it back. A save that changed nothing is settled after about a second of frames.
      if (saving && ack >= saving.seq) {
        saving.wait++;
        var back = m.corners && m.corners[saving.index] && Object.keys(m.corners[saving.index]).length;
        if (back || saving.wait > 30) {
          st.saved[saving.index] = copy(st.corners[saving.index]);
          if (saving.node !== null && cur.i === saving.node) cur.after = snapshot();
          saving = null; moved = true;
        }
      }
      if (moved) { reown(); rev++; }
    }
    /* B628: on the plug-in's bridge the engine already holds a sound (the preset the plug-in loaded), so the adapter takes the
       engine's values instead of pushing its own. The bridge answers `hello` and a `preset` load with every engine row in the frame
       that acknowledges it, and that frame is a LOAD: the values become every corner's (and a Device row's), the history starts
       fresh, and nothing is sent back. Host automation still arrives as ordinary engine-originated values (mirror and confirm). */
    /* THE PLUG-IN'S MODULATION (ADR-439). It owns the routes and the LFOs' shapes; the page holds one depth a route, as MAP edits it,
       and an edit moves all four corners' depths by as much, so a difference between them survives (GUI-100). `routeBase` is what the plug-in
       last said, and every edit until it speaks again is measured from there. A frame's `mod` replaces the page's routes once it has seen our last
       one. A route whose target isn't a row here (another route's depth) stays in the plug-in, untouched and unlisted. */
    var MODHOST = HOST && !!data.modSources, sentRoutes = {}, routeBase = {}, routeSeq = 0, shapeSeq = 0, shapes = null, shapesRev = 0, presetSaid = [];
    var POL_WIRE = { uni: 'unipolar', bi: 'bipolar', inv: 'inverse', ctl: 'control' }, POL_PAGE = { unipolar: 'uni', bipolar: 'bi', inverse: 'inv', control: 'ctl' };
    function wireOf(r) { return { depth: r.depth, polarity: POL_WIRE[r.pol] || 'unipolar', curve: 'linear', lo: r.lo === undefined ? 0 : r.lo, hi: r.hi === undefined ? 1 : r.hi }; }
    var WIRE_KEYS = ['depth', 'polarity', 'curve', 'lo', 'hi'];
    function signed(w) { return w.polarity === 'inverse' ? -w.depth : w.depth; }
    function sign(p) { return p === 'unipolar' || p === 'inverse'; }
    /* The four corners an edit makes, from the base's four and the page's one value before (b.one) and after (w). A depth dragged through
       0 turns unipolar into inverse, so those two shift as one signed amount; picking another polarity sets it at every corner. */
    function cornersOf(b, w) {
      return b.four.map(function (c) {
        var o = { depth: c.depth, polarity: c.polarity, curve: c.curve || 'linear', lo: c.lo, hi: c.hi }, flip = w.polarity !== b.one.polarity;
        if (sign(w.polarity) && sign(b.one.polarity) && sign(c.polarity) && Math.abs(w.depth - b.one.depth) > 1e-9) {
          var s = Math.max(-1, Math.min(1, signed(c) + signed(w) - signed(b.one))); o.depth = Math.abs(s); if (s !== 0) o.polarity = s < 0 ? 'inverse' : 'unipolar'; else o.polarity = w.polarity;
        } else { if (flip) o.polarity = w.polarity; o.depth = clamp01(c.depth + w.depth - b.one.depth); }
        o.lo = clamp01((c.lo === undefined ? 0 : c.lo) + w.lo - b.one.lo); o.hi = clamp01((c.hi === undefined ? 1 : c.hi) + w.hi - b.one.hi);
        if (flip && w.polarity === 'control') { o.lo = w.lo; o.hi = w.hi; }
        return o;
      });
    }
    function same(four) { var j = JSON.stringify(four[0]); return four.every(function (c) { return JSON.stringify(c) === j; }); }
    function sendMod() {
      if (!MODHOST || !loaded) return;
      var now = {}, k;
      st.routes.forEach(function (r) { now[r.src + '\n' + r.param] = wireOf(r); });
      for (k in sentRoutes) if (!(k in now)) { delete sentRoutes[k]; delete routeBase[k]; routeSeq = ++seq; say({ type: 'route', seq: seq, op: 'remove', source: k.split('\n')[0], target: k.split('\n')[1] }); }
      for (k in now) {
        var j = JSON.stringify(now[k]); if (sentRoutes[k] === j) continue;
        sentRoutes[k] = j; routeSeq = ++seq;
        var to = { type: 'route', op: 'set', source: k.split('\n')[0], target: k.split('\n')[1] }, four = routeBase[k] && cornersOf(routeBase[k], now[k]);
        if (!four || same(four)) { say(Object.assign({}, to, { seq: seq }, four ? four[0] : now[k])); continue; }
        var name = 'Edit route ' + to.source + ' → ' + by[to.target].label + (++txCount % 2 ? ' ' : '');   // four messages, one undo step
        four.forEach(function (c, i) { if (i) routeSeq = ++seq; say(Object.assign({}, to, { seq: seq, corner: i }, tx ? {} : { step: name }, c)); });   // inside a transaction the step is its own
      }
    }
    /* An edit inside an open transaction with no key of its own (a ring drag, a draw, MAP's depth) carries the step's name, so the plug-in's
       undo takes it back whole. Two in a row may share a name, so every other one ends in a space. */
    var txCount = 0;
    function say(m) { if (MODHOST && tx && !tx.key) m.step = tx.label + (txCount % 2 ? ' ' : ''); transport.send(m); }
    function unlaw(r, x) {   // a row's own value back to travel
      if (r.law === 'step') { var i = r.options ? r.options.map(function (t) { return t.toLowerCase(); }).indexOf(String(x).toLowerCase()) : Math.round(+x) - r.lo; return i < 0 ? null : i / (r.n - 1); }
      return typeof x !== 'number' ? null : clamp01(r.law === 'log' ? Math.log(x / r.lo) / Math.log(r.hi / r.lo) : (x - r.lo) / (r.hi - r.lo));
    }
    function adoptMod(m, ack) {
      if (!MODHOST) return;
      if (m.routes && ack >= routeSeq && !tx) {
        var ids = {}, next = [];
        st.routes.forEach(function (r) { ids[r.src + '\n' + r.param] = r.id; });
        sentRoutes = {}; routeBase = {};
        m.routes.forEach(function (r) {
          var c = r.corners || {}, one = c[CORNER_IDS[st.audible]] || c.A || c.B || c.C || c.D; if (!one || !by[r.target]) return;
          var k = r.source + '\n' + r.target, o = { id: ids[k] || 'r' + st.nextRoute++, src: r.source, param: r.target, pol: POL_PAGE[one.polarity] || 'uni', depth: +one.depth || 0 };
          if (o.pol === 'ctl') { o.lo = one.lo; o.hi = one.hi; }
          next.push(o); sentRoutes[k] = JSON.stringify(wireOf(o));
          routeBase[k] = { one: wireOf(o), four: CORNER_IDS.map(function (id) { var q = c[id] || one, x = {}; WIRE_KEYS.forEach(function (n) { if (q[n] !== undefined) x[n] = q[n]; }); return x; }) };
        });
        st.routes = next;
      }
      (m.lfo || []).forEach(function (l, n) {
        for (var name in l) {
          var key = 'lfo' + (n + 1) + '.' + name, r = by[key]; if (!r || !Array.isArray(l[name])) continue;
          for (var c = 0; c < 4; c++) {
            var v = unlaw(r, l[name][c]);
            if (v === null || (cornerSeq[c][key] !== undefined && ack < cornerSeq[c][key]) || Math.abs(v - st.corners[c][key]) < 1e-6) continue;
            st.corners[c][key] = v; sentCorner[c][key] = v;
          }
        }
      });
      if (m.lfo && ack >= shapeSeq) { shapes = m.lfo.map(function (l) { return l.points || []; }); shapesRev++; }
      reown(); rev++;
    }
    var loadAt = null;   // the seq of a hello or preset whose answer is still to come
    function adopt(params, ack) {
      for (var k in params) {
        var r = by[k]; if (!r || (r.target || 'engine') !== 'engine' || r.reserved) continue;
        var v = params[k];
        if (r.class === 'D') st.dev[k] = v; else for (var c = 0; c < 4; c++) { st.corners[c][k] = v; sentCorner[c][k] = v; }   // a load puts the preset in all four (the bridge does too)
        sentV[k] = v; sentSeq[k] = ack; delete fromEngine[k];
      }
      newRoot(); reown(); rev++;
      loaded = true; sentLaw = st.blend.law + '|' + st.blend.clamp;   // the plug-in's own law arrives with the morph member, so the page's isn't pushed over it
      if (HOST && lastSnap && lastSnap.morph) adoptMorph(lastSnap.morph, ack);   // the corners a host's state restored, after the preset that seeded them
      if (lastSnap && lastSnap.mod) adoptMod(lastSnap.mod, ack);   // the LFO rows' own corners, and the routes, over the rows a preset put in all four
    }
    function everyRow(params) { return rows.every(function (r) { return r.optional || (r.target || 'engine') !== 'engine' || r.reserved || r.key in params; }); }
    function onSnapshot(s) {
      lastSnap = s;
      // GUI-74: the test plug-in's preview keys, before a load's early return (the frame answering hello carries them all)
      if (s.params) for (var pk in s.params) if (pk.lastIndexOf('preview.', 0) === 0 && pk !== previewDrag && !(previewSeq[pk] !== undefined && s.ack < previewSeq[pk])) previewV[pk] = s.params[pk];
      if (s.replies) s.replies.forEach(function (r) { presetSaid.push(r); if (r.seq === loadAt && !r.ok) loadAt = null; });   // a refused load has no answer to wait for
      if (s.mod && loadAt === null) adoptMod(s.mod, s.ack);
      if (loadAt !== null && s.ack >= loadAt && s.params && everyRow(s.params)) { loadAt = null; adopt(s.params, s.ack); return; }
      if (HOST && s.morph) adoptMorph(s.morph, s.ack);
      if (s.events && s.events.length) events = events.concat(s.events);
      var g = tx && tx.key, moved = false;
      for (var k in s.params) {
        if (!by[k]) continue;
        if (sentSeq[k] !== undefined && s.ack < sentSeq[k]) continue;   // stale: it has not seen our latest send
        if (k === g) continue;                                             // never under a drag
        var v = s.params[k];
        if (v === sentV[k]) { if (k in fromEngine) { delete fromEngine[k]; moved = true; } continue; }
        if (fromEngine[k] !== v) { fromEngine[k] = v; moved = true; }    // engine-originated
      }
      if (moved) rev++;
    }
    function snapshot() { return JSON.stringify(st); }
    function sendModes() { modesSeq = ++seq; transport.send({ type: 'modes', seq: modesSeq, modes: st.modes, counts: st.counts }); }   // IF-12: to the resolver, never the engine
    function apply(s) { st = JSON.parse(s); reown(); send(); sendModes(); sendMod(); rev++; }
    function changed() { sendMod(); rev++; }

    /* A transaction: begin/end bracket one undo step. Nested begins join the outer one. `gestureKey` is a knob's own key, or for a drag
       that writes several rows (GUI-100 A2) a list: each is one touch to the host, from the press if the list names it, else from the
       first time it moves, and all of them end with the drag. */
    D.begin = function (label, gestureKey) {
      var list = Array.isArray(gestureKey) ? gestureKey : null;
      if (tx) { tx.depth++; if (list) { tx.held = tx.held || []; list.forEach(touch); } return; }
      txCount++; tx = { label: label || 'Edit', before: snapshot(), depth: 1, key: list ? null : gestureKey || null, held: list && [] };
      if (list) list.forEach(touch);
      if (tx.key) transport.send({ type: 'gesture', seq: ++seq, key: tx.key, phase: 'begin' });
    };
    D.end = function () {
      if (!tx) return false;
      if (--tx.depth > 0) return false;
      (tx.held || []).forEach(function (k) { say({ type: 'gesture', seq: ++seq, key: k, phase: 'end' }); });
      var t = tx; tx = null;
      if (t.key) transport.send({ type: 'gesture', seq: ++seq, key: t.key, phase: 'end' });
      var after = snapshot();
      if (after === t.before) return false;
      if (cur.after === null) cur.after = t.before;   // the root learns its state from the first edit, so a state prepared before then is the start
      var n = { i: nextNode++, parent: cur.i, tick: cur.tick + 1, label: t.label, before: t.before === cur.after ? cur.after : t.before, after: after, last: null };   // the same string, not a copy, when nothing moved between gestures
      nodes.forEach(function (q) { if (q.tick >= n.tick) n.tick = q.tick + 1; });   // ticks only go up, so newest first holds across branches
      nodes.push(n); cur = n; evict(); return true;
    };
    function touch(key) {
      if (!tx || !tx.held || tx.key === key || tx.held.indexOf(key) >= 0) return;
      tx.held.push(key); say({ type: 'gesture', seq: ++seq, key: key, phase: 'begin' });
    }
    /* The Morph pad's touch: both axes, from the press to the release. Apart from begin/end, since the position is no undo step. */
    var padHeld = false;
    D.padTouch = function (on) {
      if (!HOST || on === padHeld || (on && !st.morphOn)) return;
      padHeld = on; if (!on) flushPosition();   // the last position first, or the host would get it after the touch ended
      ['morph.x', 'morph.y'].forEach(function (k) { transport.send({ type: 'gesture', seq: ++seq, key: k, phase: on ? 'begin' : 'end' }); });
    };
    D.inTx = function () { return !!tx; };
    D.gestureKey = function () { return tx && tx.key; };
    function step(label, fn) { var own = !tx; if (own) D.begin(label); try { return fn(); } finally { if (own) D.end(); } }

    D.params = function () { return rows; };
    D.row = function (key) { return by[key] || null; };
    D.rev = function () { return rev; };
    D.weights = weights;
    D.heard = heard;
    /* What the display shows: the engine's own change where it made one, else what we hold and sent. */
    D.shown = function (key) { return key in fromEngine ? fromEngine[key] : heard(key); };
    D.fromEngine = function () { return Object.keys(fromEngine); };
    D.offsets = offsets;
    D.scoresAt = scoresAt; D.shares = shares; D.dragBoundary = dragBoundary; D.solveShares = solveShares;
    D.ownerFn = function (key) { var b = offsets(key).slice(); return function (x, y) { return argmax(scoresOf(bilinear(x, y), b)); }; };
    /* D.2's settings as the morph layer's views read them, so the shell needs no key of its own (its controls come from shell-data.js). */
    var lawX = function (k) { return root.GUI3Engine.lawX(by[k], D.shown(k)); };
    D.morphSettings = function () { return { law: Math.round(D.shown('morph.law') * 2), cohesion: D.shown('morph.cohesion'), seed: D.shown('morph.seed'), temperature: lawX('morph.temperature'), rate: lawX('morph.stepRate'), glide: lawX('morph.glide') }; };
    D.pins = function (key) { return (st.pins[key] || []).map(function (p) { return p.slice(); }); };
    D.setPins = function (key, pins, label) { if (JSON.stringify(st.pins[key] || []) === JSON.stringify(pins)) return false; step(label || 'Waypoints', function () { if (pins.length) st.pins[key] = pins.map(function (p) { return p.slice(); }); else delete st.pins[key]; }); if (HOST && loaded) syncPins(); changed(); return true; };
    D.blendSettings = function () { return { law: st.blend.law, clamp: st.blend.clamp }; };
    D.setBlendSettings = function (law, clamp) { if (law === st.blend.law && clamp === st.blend.clamp) return false; step('Waypoint law', function () { st.blend = { law: law, clamp: clamp }; }); if (HOST && loaded) syncPins(); changed(); return true; };
    D.setMorphLaw = function (i, label) { return D.set('morph.law', i / 2, { label: label }); };
    D.regions = function () { return st.regions; };
    D.reown = function () { reown(); send(morphing.map(function (r) { return r.key; })); changed(); };
    D.owner = function (key) { var r = by[key]; return !r || r.class === 'D' ? null : owners[key]; };
    D.corner = function (key, i) { var r = by[key]; if (!r) return null; return r.class === 'D' ? st.dev[key] : st.corners[i][key]; };
    /* Write v to one corner: the requested one, else the owner while morph is on; while it is off, only the
       audible corner takes writes, and a write addressed to a frozen corner is refused (null). */
    D.set = function (key, v, o) {
      var r = by[key]; if (!r || typeof v !== 'number' || v !== v) return null;
      v = snap(r, v);
      if (key === 'morph.on') { D.setMorph({ on: v >= 0.5 }); return v; }
      if (key === 'morph.audible') { D.setAudible(Math.round(v * 3)); return v; }
      touch(key);
      // An Exempt key has one value, whichever corner a face addresses, so the four never part (MO-12). Morph off's freeze has no corner to protect here.
      if (st.modes[key] === 'exempt') {
        if (st.corners[0][key] === v) { if (key in fromEngine && fromEngine[key] !== v) { send([key]); changed(); } return v; }
        step((o && o.label) || r.label, function () { for (var c = 0; c < 4; c++) st.corners[c][key] = v; });
        send([key]); changed(); return v;
      }
      var want = o && o.corner !== undefined && o.corner !== null ? o.corner : null, i;
      if (r.class === 'D') i = null;
      else if (!st.morphOn) { if (want !== null && want !== st.audible) return null; i = st.audible; }
      else i = want !== null ? want : owners[key];
      var cur = i === null ? st.dev[key] : st.corners[i][key];
      if (cur === v) {   // what we hold already; but a host may have moved the key since, and then the edit takes it back (no undo step: our state doesn't change)
        if (key in fromEngine && fromEngine[key] !== v) { send([key]); changed(); }
        return v;
      }
      step((o && o.label) || r.label, function () { if (i === null) st.dev[key] = v; else st.corners[i][key] = v; });
      if (key === 'morph.law' || key === 'morph.cohesion' || key === 'morph.seed' || key === 'morph.temperature') { reown(); send(morphing.map(function (x) { return x.key; })); }   // what's heard and who owns it depend on these
      send([key]); changed(); return v;
    };
    D.morph = function () { return { on: st.morphOn, x: pos.x, y: pos.y, audible: st.audible, weights: weights() }; };
    /* Position: performance, never a step. On/off: one undo step (ADR-319 item 2). */
    D.setMorph = function (m) {
      var x = m.x === undefined ? pos.x : clamp01(m.x), y = m.y === undefined ? pos.y : clamp01(m.y);
      var on = m.on === undefined ? st.morphOn : !!m.on;
      if (x === pos.x && y === pos.y && on === st.morphOn) return;
      var moved = x !== pos.x || y !== pos.y;
      pos = { x: x, y: y };
      if (moved && HOST) sendPosition();
      else if (moved) transport.send({ type: 'position', seq: ++seq, x: x, y: y });   // IF-12: the position, to the resolver
      if (on !== st.morphOn) step(on ? 'Morph on' : 'Morph off', function () { st.morphOn = on; });
      reown(); send(morphing.map(function (r) { return r.key; }).concat(by['morph.on'] ? ['morph.on'] : [])); changed();
    };
    D.setAudible = function (i) {
      if (!(i >= 0 && i < 4) || i === st.audible) return false;
      step('Audible with morph off: corner ' + CORNER_IDS[i], function () { st.audible = i; });
      reown(); send(morphing.map(function (r) { return r.key; }).concat(by['morph.audible'] ? ['morph.audible'] : [])); changed(); return true;
    };
    /* Corners: names (a preset's name, never product copy; null reads "Empty"), saved presets, revert. */
    function okName(n) { return typeof n === 'string' && n.trim().length > 0 && n.trim().length <= NAME_MAX; }
    D.names = function () { return st.names.slice(); };
    /* MO-11 to MO-13: a key's mode and count. One pick is one undo step, and re-picking makes none. Making a key Exempt writes what's heard now into all four
       corners, so nothing jumps; going back leaves them equal, so nothing jumps then either. Only the mode changes what the stub plays: the count is held and sent. */
    D.mode = function (key) { return st.modes[key] || 'follow'; };
    D.count = function (key) { return st.counts[key] || 0; };
    D.modes = function () { return copy(st.modes); };
    D.setMode = function (key, mode) {
      var r = by[key]; if (!r || r.class === 'D' || ['follow', 'quantum', 'exempt'].indexOf(mode) < 0 || D.mode(key) === mode) return false;
      step('Morph mode: ' + r.label + ', ' + mode, function () {
        if (mode === 'exempt') { var held = heard(key); for (var c = 0; c < 4; c++) st.corners[c][key] = held; }
        if (mode === 'follow') delete st.modes[key]; else st.modes[key] = mode;
      });
      reown(); send([key]); sendModes(); changed(); return true;
    };
    D.setCount = function (key, n) {
      var r = by[key]; if (!r || r.class === 'D' || [0, 2, 4].indexOf(n) < 0 || D.count(key) === n) return false;
      step('Morph count: ' + r.label + ', ' + (n || 'as the morph'), function () { if (n) st.counts[key] = n; else delete st.counts[key]; });
      sendModes(); changed(); return true;
    };
    /* "Save current sound to snapshot" (ADR-319 item 1): what is heard now becomes corner i, named, and saved. */
    D.saveSoundTo = function (i, name) {
      if (!(i >= 0 && i < 4) || !okName(name)) return { ok: false, why: 'a corner A to D and a name of 1 to ' + NAME_MAX + ' characters' };
      if (HOST) {   // GUI-59: MO-25 reads the resolver itself; the corner comes back in the frames (adoptMorph)
        var at = cur.i;
        step('Save the current sound to ' + CORNER_IDS[i] + ' as ' + name.trim(), function () { st.names[i] = name.trim(); st.saved[i] = null; });
        saving = { index: i, seq: ++seq, node: cur.i !== at ? cur.i : null, wait: 0 };
        transport.send({ type: 'save', seq: saving.seq, index: i }); changed(); return { ok: true, pending: true };
      }
      step('Save the current sound to ' + CORNER_IDS[i] + ' as ' + name.trim(), function () {
        morphing.forEach(function (r) { st.corners[i][r.key] = heard(r.key); });
        st.names[i] = name.trim(); st.saved[i] = copy(st.corners[i]);
      });
      reown(); send(morphing.map(function (r) { return r.key; })); changed(); return { ok: true };
    };
    /* ADR-320 r4: all four as one set, named together. Each corner's own values, like Save preset. */
    D.saveAll = function (name) {
      if (!okName(name) || name.trim().length > NAME_MAX - 4) return { ok: false, why: 'a name of 1 to ' + (NAME_MAX - 4) + ' characters' };
      step('Save all four corners as ' + name.trim(), function () { for (var i = 0; i < 4; i++) { st.names[i] = name.trim() + ' · ' + CORNER_IDS[i]; st.saved[i] = copy(st.corners[i]); } });
      changed(); return { ok: true };
    };
    /* ADR-320 r4: delete a saved snapshot. The corner keeps its values and goes back to Empty, with nothing to revert to. */
    D.forget = function (i) {
      if (!(i >= 0 && i < 4) || !st.saved[i]) return false;
      step('Delete ' + st.names[i] + ' from corner ' + CORNER_IDS[i], function () { st.names[i] = null; st.saved[i] = null; });
      changed(); return true;
    };
    /* "Save preset to [corner]": corner i's own values become its saved preset, under a name. */
    D.savePreset = function (i, name) {
      if (!(i >= 0 && i < 4) || !okName(name)) return { ok: false, why: 'a corner A to D and a name of 1 to ' + NAME_MAX + ' characters' };
      step('Save corner ' + CORNER_IDS[i] + ' as ' + name.trim(), function () { st.names[i] = name.trim(); st.saved[i] = copy(st.corners[i]); });
      changed(); return { ok: true };
    };
    D.edited = function (i) {
      var s = st.saved[i]; if (!s) return false;
      return morphing.some(function (r) { return st.modes[r.key] !== 'exempt' && st.corners[i][r.key] !== s[r.key]; });
    };
    D.revert = function (i) {
      if (!st.saved[i] || !D.edited(i)) return false;
      step('Revert corner ' + CORNER_IDS[i] + ' to ' + st.names[i], function () { var was = st.corners[i]; st.corners[i] = copy(st.saved[i]); for (var k in st.modes) if (st.modes[k] === 'exempt') st.corners[i][k] = was[k]; });   // an Exempt key keeps its one value
      send(morphing.map(function (r) { return r.key; })); changed(); return true;
    };
    D.sources = function () { return SOURCES; };
    /* A route's depth at each corner when they differ, or null: [A, B, C, D], as an edit has left them. */
    D.routeDepths = function (src, param) {
      var k = src + '\n' + param, b = routeBase[k], r = b && st.routes.filter(function (x) { return x.src === src && x.param === param; })[0]; if (!r) return null;
      var four = cornersOf(b, wireOf(r)); return four.every(function (c) { return c.depth === four[0].depth && c.polarity === four[0].polarity; }) ? null : four.map(signed);
    };
    D.routes = function () { return st.routes.map(function (r) { return routeOf(r.id, r); }); };
    /* Why a route cannot exist, or null. A destination is a continuous parameter of a manifest (RC-4): an engine row that
       takes per-voice modulation, or a hosted module's or Arp's continuous row. The morph's settings are the resolver's
       inputs (IF-12), not modulation destinations in any ruling, so they are refused. */
    function routeFault(rt) {
      var r = by[rt && rt.param];
      if (!r || r.law === 'step' || (r.target === 'resolver') || ((r.target || 'engine') === 'engine' && !r.pv)) return (rt && rt.param) + ' is not a continuous parameter a route can reach (RC-4)';
      if (!SOURCES.some(function (s) { return s.id === rt.src; })) return rt.src + ' is not a source the engine publishes (IF-3)';
      var pol = rt.pol || 'uni', depth = rt.depth === undefined ? 0.25 : rt.depth;
      if (POLS.indexOf(pol) < 0 || typeof depth !== 'number' || !(depth >= 0 && depth <= 1)) return 'depth is in the destination’s normalised range, 0 to 1 (RC-4)';
      return null;
    }
    /* A route as stored. A Control (the bundle's `ctl` polarity) also carries the band it sweeps; no other polarity does. */
    function routeOf(id, rt) {
      var o = { id: id, src: rt.src, param: rt.param, pol: rt.pol || 'uni', depth: rt.depth === undefined ? 0.25 : rt.depth };
      if (o.pol === 'ctl' && typeof rt.lo === 'number' && typeof rt.hi === 'number') { o.lo = rt.lo; o.hi = rt.hi; }
      return o;
    }
    D.addRoute = function (rt) {
      var why = routeFault(rt); if (why) return { ok: false, why: why };
      var id = 'r' + st.nextRoute;
      step('Route ' + rt.src + ' → ' + by[rt.param].label, function () { st.routes.push(routeOf(id, rt)); st.nextRoute++; });
      changed(); return { ok: true, id: id };
    };
    /* MAP MODE (ADR-261, the Map Mode spec). The design system's session edits a working list of mappings in place
       (create on click or drag, depth by drag, polarity by P, remove by Backspace); this writes that list into the
       device's matrix. An item with an `id` is an existing route (edited when it differs), one without is a new route,
       and a route absent from the list is removed. The whole difference is ONE history step (the gesture), and a new
       item the matrix refuses (RC-4) is reported by its index and not made. Returns { ids, refused }: ids[i] is item
       i's route id, or null for a refused new item. */
    D.syncRoutes = function (list) {
      var ids = [], refused = [], next = [], dirty = false, label = null, fresh = 0;
      list.forEach(function (rt, i) {
        var old = rt.id ? st.routes.filter(function (x) { return x.id === rt.id; })[0] : null, why = routeFault(rt);
        if (why) { refused.push({ index: i, why: why }); ids.push(old ? old.id : null); if (old) next.push(old); return; }
        if (!old) {
          var id = 'r' + (st.nextRoute + fresh++);
          next.push(routeOf(id, rt)); ids.push(id); dirty = true; label = label || 'Map ' + rt.src + ' → ' + by[rt.param].label; return;
        }
        var n = routeOf(old.id, rt);
        if (JSON.stringify(n) !== JSON.stringify(old)) { dirty = true; label = label || 'Edit route ' + rt.src + ' → ' + by[rt.param].label; }
        next.push(n); ids.push(old.id);
      });
      var kept = next.map(function (x) { return x.id; });
      if (st.routes.some(function (x) { return kept.indexOf(x.id) < 0; })) { dirty = true; label = label || 'Remove route'; }
      if (dirty) { step(label, function () { st.routes = next; st.nextRoute += fresh; }); changed(); }
      return { ids: ids, refused: refused };
    };
    D.removeRoute = function (id) {
      var k = st.routes.findIndex(function (x) { return x.id === id; }); if (k < 0) return false;
      step('Remove route', function () { st.routes.splice(k, 1); }); changed(); return true;
    };
    D.clearRoutes = function () { if (!st.routes.length) return false; step('Clear routes', function () { st.routes = []; }); changed(); return true; };
    /* THE BANK'S + (ADR-322 item 3, B556). A modulator activated with + is PENDING: shown in the bank, routed
       nowhere, and outside the patch (not in st, so no undo step and nothing saved). Mapping it (a route from it)
       makes it an ordinary routed modulator; closing the interface or ending the session with it still unmapped
       discards it (close()). A source that already has a route is active already and is not activated again. */
    function routed(src) { return st.routes.some(function (r) { return r.src === src; }); }
    D.pending = function () { return pending.filter(function (id) { return !routed(id); }); };
    D.activate = function (src) {
      if (!SOURCES.some(function (s) { return s.id === src; })) return { ok: false, why: src + ' is not a source the engine publishes (IF-3)' };
      if (routed(src) || pending.indexOf(src) >= 0) return { ok: false, why: src + ' is active already' };
      pending.push(src); changed(); return { ok: true };
    };
    /* REMOVAL, M-R2 (ADR-338 r9). A modulator and EVERY route it drives leave as ONE undo step (the host owns the stack, the
       design master's UndoLine offers the inverse). A pending modulator is outside the history, so dropping it is no step;
       the pending entry is spliced whether or not the source also has routes, else removing the routes would let a stale
       `pending` entry show it again as pending. The engine's sources stay in the engine: only the routes and the
       activation go, and + brings it back. Returns the routes that went (for the removal line's text). */
    D.removeModulator = function (src) {
      var s = SOURCES.filter(function (x) { return x.id === src; })[0];
      if (!s) return { ok: false, why: src + ' is not a source the engine publishes (IF-3)' };
      var gone = st.routes.filter(function (r) { return r.src === src; }).map(function (r) { return routeOf(r.id, r); });
      var k = pending.indexOf(src);
      if (!gone.length && k < 0) return { ok: false, why: s.name + ' is not active: no routes and not pending' };
      if (k >= 0) pending.splice(k, 1);
      if (gone.length) step('Remove ' + s.name + ' and its ' + gone.length + (gone.length === 1 ? ' route' : ' routes'), function () {
        st.routes = st.routes.filter(function (r) { return r.src !== src; });
      });
      changed(); return { ok: true, routes: gone, step: gone.length > 0 };
    };
    /* A map handle dropped on a parameter: a route through addRoute, which refuses what RC-4 refuses. A refused
       drop leaves a pending source pending; an accepted one maps it. */
    D.canRoute = function (key) { return !routeFault({ src: SOURCES[0].id, param: key }); };
    D.drop = function (src, key) {
      var so = SOURCES.filter(function (x) { return x.id === src; })[0];
      var res = D.addRoute({ src: src, param: key, pol: (so && so.pol) || 'uni', depth: 0.25 });
      if (res.ok) { var k = pending.indexOf(src); if (k >= 0) pending.splice(k, 1); changed(); }
      return res;
    };
    /* The interface closes (or the session ends): unmapped activations are dropped. Returns what was dropped. */
    D.close = function () {
      var dropped = D.pending();
      pending = [];
      if (dropped.length) changed();
      return dropped;
    };
    /* Seeded spread of B to D around A for the morphable rows, so the pad has something to move. Refused
       while morph is off: B to D are frozen then. */
    D.scatter = function (s) {
      if (!st.morphOn) return false;
      s = s >>> 0;
      step('Scatter corners (seed ' + s + ')', function () {
        morphing.forEach(function (r) {
          if (r.class !== 'M' || r.baked || st.modes[r.key] === 'exempt') return;
          var g = mulberry32(hash32(r.key) ^ (s * 2654435761 >>> 0));
          for (var i = 1; i < 4; i++) st.corners[i][r.key] = clamp01(st.corners[0][r.key] + (g() - 0.5) * 0.6);
        });
      });
      send(); changed(); return true;
    };
    D.reset = function () {
      step('Reset to the init patch', function () {
        morphing.forEach(function (r) { for (var i = 0; i < 4; i++) st.corners[i][r.key] = r.default_v; });
        rows.forEach(function (r) { if (r.class === 'D') st.dev[r.key] = r.default_v; });
        st.routes = []; st.names = [null, null, null, null]; st.saved = [null, null, null, null]; st.modes = {}; st.counts = {};
      });
      reown(); send(); sendModes(); changed();
    };
    /* past: the labels from the start to where you stand. future: the redo chain, the next one last. */
    D.history = function () {
      var fut = []; for (var q = redoChild(cur), g = 0; q && g <= HIST_CAP; q = redoChild(q), g++) fut.unshift(q.label);
      return { past: pathOf(cur).filter(function (q) { return q.before !== null; }).map(function (q) { return q.label; }), future: fut };
    };
    D.tree = function () { return { cur: cur.i, cap: HIST_CAP, nodes: nodes.map(function (q) { return { i: q.i, parent: q.parent, tick: q.tick, label: q.label }; }) }; };
    D.clearRedo = function () {   // the shell's self-checks undo their own probe and leave no redo behind
      var drop = {}, grow = function (n) { childrenOf(n).forEach(function (c) { drop[c.i] = true; grow(c); }); }; grow(cur);
      nodes = nodes.filter(function (q) { return !drop[q.i]; }); cur.last = null;
    };
    D.clearHistory = function () { newRoot(); };   // a review link opens on a prepared state with nothing to undo
    D.undo = function () { var p = cur.parent < 0 ? null : nodeOf(cur.parent); if (tx || !p || cur.before === null) return false; p.last = cur.i; var b = cur.before; cur = p; apply(b); return true; };
    D.redo = function () { var c = redoChild(cur); if (tx || !c) return false; cur = c; apply(c.after); return true; };
    /* Go to any state in the tree (ADR-160: the next edit branches from it). Redo still leads back along the way you came. */
    D.restore = function (i) {
      var n = nodeOf(i); if (tx || !n || n.after === null) return false;
      pathOf(cur).reduce(function (a, b) { if (a) a.last = b.i; return b; }, null);
      cur = n; apply(n.after); return true;
    };
    /* What the engine said last: its state document (IF-4) and its observation view (IF-10), from the latest snapshot. */
    D.patch = function () { return { shell: JSON.parse(snapshot()), morph: D.morph(), engine: lastSnap ? lastSnap.state : null }; };
    D.observe = function () { return { engine: lastSnap ? lastSnap.observe : null, resolver: lastSnap ? lastSnap.resolver : null,
      device: lastSnap ? lastSnap.device : null, morph: D.morph(), routes: st.routes.length }; };
    D.engineEvents = function () { var e = events; events = []; return e; };
    /* The meters and clip latches the engine publishes (IF-6), read from the latest snapshot (MOCK in the stub), and the
       latch's clear, which goes to the engine like any other message (the latch lives on the audio side). */
    D.meters = function () { return lastSnap && lastSnap.observe && lastSnap.observe.meters || {}; };
    D.clearClip = function (id) { transport.send({ type: 'clear', seq: ++seq, id: id }); rev++; };
    /* The summed oscilloscope and spectrum the Mix page draws (ADR-333): read from the engine's observation view
       (IF-10; MOCK in the stub), never computed here. */
    /* GUI-34: what the voices are doing, once per frame: { t: 'vz', peak, act, env, gates, r }, or null with no voices to read. The Specimen strikes from it (AUD.feed).
       The stub plays no notes, so it's null unless a test build hands one in. The engine's snapshot answers this at stage 8 (RC-8, GN-47). */
    D.feed = function () { return window.GUI3_FEED || feedOf(lastSnap && lastSnap.observe); };
    /* B628: the engine's frame (RC-8, as the transport decodes it) as the Specimen's feed. A gated note is a gate, the loudest
       voice's level is the envelope, and R is the first oscillator's of the loudest voice. Null from the stub, and where nothing is reported. */
    function feedOf(o) {
      if (!o || o.source !== 'engine') return null;   // the stub's meters are MOCK: a feed from them would wake every picture with nothing playing
      var gates = [], env = 0, act = 0, r = 0;
      o.voices.forEach(function (v) {
        if (v.notes && v.notes.gate) gates.push(v.notes.key);
        if (v.level > 0 || (v.notes && v.notes.gate)) act++;
        if (v.level > env) { env = v.level; r = v.osc && v.osc[0] ? v.osc[0].R : r; }
      });
      var out = o.meters && o.meters.out, peak = out && out.peak > -Infinity ? Math.pow(10, out.peak / 20) : 0;
      return { t: 'vz', peak: peak, act: act, env: env, gates: gates, r: r };
    }
    /* B628, the plug-in's own messages: which parts of RC-8 to send (`want`) and its preset bank (`preset`). (Its Voices, the
       `plugin` message, is gone: Polyphony is the one voice control, GUI-46 A2; `plugin {build}` still arrives in snapshots.) None is a step in the history: a preset load replaces the engine, and the bridge's state answers for it. */
    // ADR-439: the plug-in's modulation as it plays, and the drawn LFO shapes ({id, t, y, u}, y in 0..1, each member one number or four)
    D.modHosted = function () { return MODHOST; };
    D.modLive = function () { return lastSnap && lastSnap.modLive || null; };
    D.modRefused = function () { return lastSnap && lastSnap.modRefused || null; };
    D.shapes = function () { return { rev: shapesRev, lfo: shapes }; };
    D.sendShape = function (n, points) { shapeSeq = ++seq; say({ type: 'shape', seq: seq, lfo: n, points: points }); };
    // The user's presets (out/presets/MESSAGES.md). A load, an undo and a redo come back as a whole restore, taken as a load is.
    D.library = function () { return lastSnap && lastSnap.library || null; };
    D.libraryDo = function (op, o) { var m = Object.assign({ type: 'library', seq: ++seq, op: op }, o || {}); if (op === 'load') loadAt = seq; transport.send(m); return m.seq; };
    D.libraryReplies = function () { var r = presetSaid; presetSaid = []; return r; };
    /* The plug-in owns the undo once it says so (`history`); the page's own stack then stands aside, or both would record. */
    if (MODHOST) {
      var pageUndo = D.undo, pageRedo = D.redo, pageHistory = D.history, theirs = function () { return lastSnap && lastSnap.history || null; };
      var ask = function (type, has) { if (tx || !has) return false; loadAt = ++seq; transport.send({ type: type, seq: seq }); return true; };
      D.undo = function () { var q = theirs(); return q ? ask('undo', q.undo) : pageUndo(); };
      D.redo = function () { var q = theirs(); return q ? ask('redo', q.redo) : pageRedo(); };
      // a step is { kind, key, label }; a label that is only a row's key reads as the row's own name
      function named(e) { return e ? [by[e.label] ? by[e.label].label : e.label || (by[e.key] ? by[e.key].label : e.kind)] : []; }
      D.history = function () { var q = theirs(); return q ? { past: named(q.undo), future: named(q.redo) } : pageHistory(); };
    }
    D.sides = function () { return transport.sides || { engine: true, resolver: true, device: true }; };
    D.want = function (w) { transport.send({ type: 'want', seq: ++seq, osc: w.osc || [], members: !!w.members, cycles: !!w.cycles, morph: !!w.morph }); };
    /* GUI-59: whether the morph runs behind the transport, and what its resolver reported: refused edits (`dropped`), events this
       build doesn't know (`unknown`), each source's heard morph level [osc1, osc2, sub, noise] (null where the engine has none) and
       the resolver's counters. Null on the stub. */
    D.hosted = function () { return HOST; };
    D.morphReport = function () { return HOST ? { dropped: mo.dropped, unknown: mo.unknown, levels: mo.levels, counters: mo.counters, saving: !!saving } : null; };
    D.presets = function () { return lastSnap && lastSnap.presets || null; };
    D.loadPreset = function (i) { loadAt = ++seq; transport.send({ type: 'preset', seq: seq, index: i }); rev++; };
    D.plugin = function () { return lastSnap && lastSnap.plugin || null; };
    D.hello = function (hash) { loadAt = ++seq; transport.send({ type: 'hello', seq: seq, manifest_hash: hash }); };
    /* GUI-74 (B711): the test plug-in's own filter and Scape, which the bridge publishes as `preview.*` keys, each described in
       hello.preview.rows. They are NOT rows: never morphed, never in undo, history or snapshots; the host saves them as host
       parameters (and the plug-in's state chunk carries them). v travels in 0..1 as an engine row's does (host = min + v·(max − min));
       the descriptor's min, max, unit and labels are for display. One seq counter with everything else, so acks stay ordered. */
    D.preview = function () { var hl = lastSnap && lastSnap.hello, p = hl && hl.preview; return p && Array.isArray(p.rows) ? p.rows : []; };
    D.previewValue = function (k) { return k in previewV ? previewV[k] : null; };
    D.previewSet = function (k, v) { v = v < 0 ? 0 : v > 1 ? 1 : v; previewV[k] = v; previewSeq[k] = ++seq; var vals = {}; vals[k] = v; transport.send({ type: 'set', seq: seq, values: vals }); };
    D.previewGesture = function (k, phase) { if (phase === 'end' && previewDrag !== k) return; previewDrag = phase === 'begin' ? k : null; transport.send({ type: 'gesture', seq: ++seq, key: k, phase: phase }); };
    D.bridge = function () { return lastSnap ? { hello: lastSnap.hello || null, mismatch: lastSnap.mismatch || null, refused: lastSnap.refused || null, load: lastSnap.load || null } : { hello: null, mismatch: null, refused: null, load: null }; };
    /* GUI-33: is any voice sounding? The pictures rest while none is. A voice alive, or a peak at or over B365's -90 dBFS, so a release tail counts (GN-45). */
    D.sounding = function () { var f = D.feed(); return !!f && (f.act > 0 || f.peak >= 3.2e-5); };
    D.summed = function () { return lastSnap && lastSnap.observe && lastSnap.observe.sum || null; };
    /* The envelope a source follows (RC-6.5, ADR-333): the generated `follow` names the source's selector row and one
       block per option; the block the selector holds now is the one shown and edited, and its rows are the shared keys
       (the Mod page's and Main's own), never a copy. */
    D.followed = function (f) {
      var r = by[f && f.selector]; if (!r || !r.options) return null;
      return f.options[r.options[Math.round(heard(f.selector) * (r.n - 1))]] || null;
    };

    reown();
    transport.onSnapshot(onSnapshot);
    if (!opts.adopt) send();   // on a bridge the engine's values come first (adopt, above): pushing the defaults would overwrite its preset
    return D;
  }

  root.GUI3Device = { create: create, SOURCES: DEFAULT_SOURCES, QUANTUM: QUANTUM };
})(typeof window !== 'undefined' ? window : globalThis);
