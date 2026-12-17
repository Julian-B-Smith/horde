/* fx-board.js: the FX routing as a board (GUI-80), for the job demo. Origin: the human, 2026-12-10 ("I think the new FX routing is pretty
   much ready to wire in and test out"); the ruling is GUI-80 and A1, A2 in DECISIONS.md, and the code is docs/design/fx-board-lab.html
   (GB46) made reusable: the lab's board, bank, wire drags, loop refusal, way-out rule, Lanes, node faces and self-check, over the bundle's
   FxWires (arp-face/bundle.js), unchanged.

   WHAT DIFFERS FROM THE LAB, and why:
     - it edits the shell's LIVE model in place (o.model), so the demo's rack hears every edit (demo-host.js routeGraph);
     - the pad and the law come from the demo's morph (o.pad() -> { weights, quantum }); the lab's mini pad, its Blend/Quantum
       switch, its patch picker and the Columns/Lanes switch are gone (Lanes only; Columns stays in the lab as the record);
     - the nodes, and each module's name and glass, come from the live model, not a list of its own;
     - HordeFxBoard.heard(model, weights, quantum) is the wires as heard under the law, with no DOM, so routeGraph asks the same
       function the board draws with: the sound follows the board, including a cross-corner loop's quantum flip (GUI-80 A2).
   WHAT IS PAGE STATE. Each module's lane and the "dropped from the bank, not wired yet" set live in the board, never in a patch
   (GUI-80 State). MOCK, as in the lab: every level, and the source and filter boxes (ADR-414: measured first).
   HOUSE RULES. No Math.random (the quantum draw is mulberry32, seeded). No wall-clock reads: the tween steps per frame and stops
   when settled. No wheel listener (B301). */
(function () {
  'use strict';
  var H = window.Horde, SVGNS = 'http://www.w3.org/2000/svg', LET = ['A', 'B', 'C', 'D'], HEARD = 4;
  var W_ = 980, NW = 112, NH = 40, X_SRC = 62, X_FIL = 196, X_M0 = 330, X_M1 = 790, X_OUT = 918;
  function el(t, a, p) { var e = document.createElementNS(SVGNS, t); for (var k in a) e.setAttribute(k, a[k]); if (p) p.appendChild(e); return e; }
  function wts(x, y) { return H && H.FxWires ? H.FxWires.weights(x, y) : [(1 - x) * (1 - y), x * (1 - y), (1 - x) * y, x * y]; }
  var SOURCE_IDS = ['osc1', 'osc2', 'sub', 'noise'], FILTER_IDS = ['f1', 'f2'];
  var SRC_Y = { osc1: 80, osc2: 170, sub: 300, noise: 400 }, FIL_Y = { f1: 150, f2: 320 };   // at the lab's 470 px height; scaled by the board's
  /* each module's glass by its style: the vendored fxs-<style> tokens, a type treatment in the glass's spirit, and `sub` only where the name
     doesn't say what the device is (the human, 2026-12-10). A logo face needs its image (window.HORDE_FX_LOGOS[style], page.py), else it is
     drawn as a plain glass name. */
  var FACES = { shriek: { face: 'pixel', sub: 'saturator' }, drive: { face: 'crt' }, filter: { face: 'lcd', sub: 'filter' }, eq: { face: 'crt' },
    bulwark: { face: 'crt', sub: 'compressor' }, echo: { face: 'print' }, sluice: { face: 'logo' }, scape: { face: 'glass', sub: 'reverb' } };
  var FACE = { pixel: "'Press Start 2P', Silkscreen, ui-monospace, monospace", crt: 'var(--font-mono)', lcd: 'var(--font-mono)', print: 'Georgia, "Times New Roman", serif', glass: 'var(--font-sans)' };

  /* ---- PURE, MODEL ONLY: the quantum pick, loop wires, the heard edges ---- */
  /* THE QUANTUM PICK (MOCK of the engine's draw, ADR-104/ADR-325; one pick for each corner's whole wire set, ADR-411 Q20 (a)): a seeded threshold
     against the cumulative corner weights picks ONE corner, and the heard routing is that corner's whole wire set. */
  function mulberry32(a) { return function () { a |= 0; a = a + 0x6D2B79F5 | 0; var t = Math.imul(a ^ a >>> 15, 1 | a); t = t + Math.imul(t ^ t >>> 7, 61 | t) ^ t; return ((t ^ t >>> 14) >>> 0) / 4294967296; }; }
  var RNG = mulberry32(0x46584244), QU = RNG();
  function pick(Wt, u) { var cum = 0; for (var k = 0; k < 4; k++) { cum += Wt[k]; if (u < cum) return k; } return 3; }
  /* A LOOP WIRE (GUI-80 A2) is one on a cycle of the union of every corner's wires: its ends share a strongly connected component. Under Blend a
     loop wire doesn't fade, it follows the quantum pick, so the heard graph never loops. */
  function loopSet(model) { var ids = model.nodes.map(function (n) { return n.id; }), adj = {}, idx = {}, low = {}, on = {}, st = [], comp = {}, k = 0, ls = {};
    ids.forEach(function (i) { adj[i] = []; });
    model.wires.forEach(function (w) { if (w.lv.some(function (x) { return x !== null; })) adj[w.u].push(w.v); });
    function sc(v) { idx[v] = low[v] = k++; st.push(v); on[v] = 1;
      adj[v].forEach(function (u) { if (idx[u] === undefined) { sc(u); low[v] = Math.min(low[v], low[u]); } else if (on[u]) low[v] = Math.min(low[v], idx[u]); });
      if (low[v] === idx[v]) { var x; do { x = st.pop(); on[x] = 0; comp[x] = v; } while (x !== v); } }
    ids.forEach(function (i) { if (idx[i] === undefined) sc(i); });
    model.wires.forEach(function (w) { if (w.u !== w.v && comp[w.u] === comp[w.v]) ls[w.u + '>' + w.v] = 1; });
    return ls; }
  function isLoop(ls, w) { return !!ls[w.u + '>' + w.v]; }
  function heardL(model, w, Wt, motion, ls) {
    if (motion === 'snap' || (motion === 'glide' && ls && isLoop(ls, w))) return w.lv[pick(Wt, QU)];
    var s = 0; for (var c = 0; c < 4; c++) if (w.lv[c] !== null) s += Wt[c] * w.lv[c];
    return s > 0.004 ? s : null; }
  /* edges shown: [{ w, L }] at corner c, or heard */
  function edges(model, c, Wt, motion, blendLoops) { var out = [], ls = c === HEARD && !blendLoops ? loopSet(model) : null;
    model.wires.forEach(function (w) { var L = c === HEARD ? heardL(model, w, Wt, motion, ls) : w.lv[c]; if (L !== null) out.push({ w: w, L: L }); });
    return out; }
  function wiredAt(model, id, c) { return model.wires.some(function (w) { return (w.u === id || w.v === id) && w.lv[c] !== null; }); }
  function wiredAny(model, id) { for (var c = 0; c < 4; c++) if (wiredAt(model, id, c)) return true; return false; }
  /* THE WAY-OUT RULE (GUI-80 readings): at every corner a fed filter or module always has a way out that isn't a loop wire (a loop wire can flip
     away under the pick while its input still glides in). Safety by construction: a first input also wires the box to Out, and the last way out
     can't be removed. */
  function fedAt(model, n, c) { return model.wires.some(function (w) { return w.v === n && w.lv[c] !== null; }); }
  function outsAt(model, n, c, ls) { ls = ls || loopSet(model); return model.wires.filter(function (w) { return w.u === n && w.lv[c] !== null && !isLoop(ls, w); }).length; }
  function deadEnds(model, c) { var ls = loopSet(model); return model.nodes.filter(function (n) { return n.kind === 'mod' && fedAt(model, n.id, c) && !outsAt(model, n.id, c, ls); }).map(function (n) { return n.id; }); }
  function heal(model, c) { var fixed = deadEnds(model, c); fixed.forEach(function (n) { model.setLevel(n, 'out', c, 1); }); return fixed; }
  function healAll(model) { var all = []; for (var c = 0; c < 4; c++) heal(model, c).forEach(function (n) { if (all.indexOf(n) < 0) all.push(n); }); return all; }
  function lastWayOut(model, u, v, c) { var ls = loopSet(model), w = model.find(u, v);
    return model.node(u).kind === 'mod' && fedAt(model, u, c) && !!w && w.lv[c] !== null && !isLoop(ls, w) && outsAt(model, u, c, ls) === 1; }
  /* THE LOOP RULE, every node, through ANY corner's wires (Blend sounds every corner's wires at once): '' or why not. */
  function loopWhy(model, u, v) {
    var seen = {}, todo = [v]; seen[v] = 1;
    while (todo.length) { var n = todo.pop(); if (n === u) return 'it would make a loop: ' + model.node(v).name + ' already feeds ' + model.node(u).name + ' at some corner';
      model.wires.forEach(function (w) { if (w.u !== n || seen[w.v]) return; if (w.lv.some(function (x) { return x !== null; })) { seen[w.v] = 1; todo.push(w.v); } }); }
    return ''; }
  function why(model, u, v) { return model.can(u, v) || loopWhy(model, u, v); }

  var CSS = '.fb { display: flex; flex-direction: column; gap: 8px; min-width: 0 }'
    + '.fb-bar { display: flex; flex-wrap: wrap; gap: 6px 14px; align-items: center }'
    + '.fb-bar b { font: 700 11px/1 var(--font-sans); color: var(--t2); text-transform: uppercase; letter-spacing: .04em }'
    + '.fb-seg { display: inline-flex; border: 1px solid var(--div); border-radius: 6px; overflow: hidden }'
    + '.fb-seg button { font: 600 12px/1 var(--font-sans); padding: 6px 10px; border: 0; background: var(--panel); color: var(--t2); cursor: pointer }'
    + '.fb-seg button + button { border-left: 1px solid var(--div) }'
    + '.fb-seg button[aria-pressed="true"] { background: var(--ink); color: var(--panel) }'
    /* GUI-78 A15 (the human): each corner tab in its corner's colour; All edits the four at once */
    + '.fb-seg button[data-v="0"] { color: var(--cA) } .fb-seg button[data-v="1"] { color: var(--cB) } .fb-seg button[data-v="2"] { color: var(--cC) } .fb-seg button[data-v="3"] { color: var(--cD) }'
    + '.fb-seg button[data-v="0"][aria-pressed="true"] { background: var(--cA); color: #000 } .fb-seg button[data-v="1"][aria-pressed="true"] { background: var(--cB); color: #000 }'
    + '.fb-seg button[data-v="2"][aria-pressed="true"] { background: var(--cC); color: #000 } .fb-seg button[data-v="3"][aria-pressed="true"] { background: var(--cD); color: #000 }'
    + '.fb-seg button[data-shown="true"] { box-shadow: inset 0 -3px 0 currentColor }'
    + '.fb-law { font: 12px/1.4 var(--font-sans); color: var(--t2) }'
    + '.fb-board { display: block; width: 100%; max-width: 980px; height: auto; background: var(--well); border: 1px solid var(--div); border-radius: 8px; touch-action: none; user-select: none }'
    + '.fb-bank { display: flex; flex-wrap: wrap; gap: 8px; align-items: center; min-height: 44px; padding: 6px 10px; border: 1px dashed var(--div); border-radius: 8px; background: var(--well-alt); max-width: 958px }'
    + '.fb-bank .lbl { font: 700 11px/1 var(--font-sans); color: var(--t2); text-transform: uppercase; letter-spacing: .04em; margin-right: 6px }'
    + '.fb-bank .chip { font: 700 12px/1 var(--font-sans); padding: 7px 10px; border-radius: 6px; background: var(--panel); border: 1px solid var(--div); border-left: 5px solid var(--c); cursor: grab; touch-action: none }'
    + '.fb-bank .chip small { display: block; font: 600 9px/1.2 var(--font-sans); opacity: .75; margin-top: 3px; pointer-events: none }'
    + '.fb-bank .empty { color: var(--hint); font-size: 12px }'
    + '.fb-bank.drop { outline: 2px solid var(--ink) }'
    + '.fb-status { font: 12px/1.4 var(--font-sans); color: var(--t2); min-height: 18px }'
    + '.fb-status.no { color: var(--alarm) }'
    + '.fb-board .node text { font: 700 12px/1 var(--font-sans); pointer-events: none }'
    + '.fb-board .node { cursor: grab } .fb-board .port { cursor: crosshair } .fb-board .wire { cursor: ns-resize }'
    + '.fb-board .chipL { font: 700 10px/1 var(--font-mono) }'
    + '.fb-ghost { position: fixed; pointer-events: none; font: 700 12px/1 var(--font-sans); padding: 8px 12px; border-radius: 6px; background: var(--panel); border: 1px solid var(--ink); display: none; z-index: 70 }'
    + '.fb-mx .fr-wires { display: none }';

  /* ---- THE BOARD ---- o: { model (the live FxWires, edited in place), pad() -> { weights, quantum }, onChange(label), say(text), keys() }.
     With no host there is no view: the pure laws and selfCheck only. */
  function make(o, host) {
    var model0 = o.model, NODES = model0.nodes.slice();
    var MODULES = NODES.filter(function (n) { return n.kind === 'mod' && !n.voice; }).map(function (n) { var f = FACES[n.style] || { face: 'glass' }, lg = window.HORDE_FX_LOGOS && window.HORDE_FX_LOGOS[n.style];
      return { id: n.id, name: n.name, style: n.style, sub: f.sub, face: f.face === 'logo' && !lg ? 'glass' : f.face, logo: lg }; });
    var isModule = {}; MODULES.forEach(function (m) { isModule[m.id] = m; });
    /* the board is as tall as its lanes need: 55 px a lane, and the lab's 470 for eight or fewer */
    var H_ = Math.max(470, 80 + 55 * (MODULES.length - 1)), YS = H_ / 470, Y_MID = H_ / 2;
    var S = { show: HEARD, placed: {}, sel: null, model: model0, lane: {}, disp: {}, layout: 'lanes' };
    MODULES.forEach(function (m, i) { S.lane[m.id] = i; });
    function pad() { var p = o.pad ? o.pad() : null; return p && p.weights ? p : { weights: [1, 0, 0, 0], quantum: false }; }
    function Wt() { return pad().weights; }
    function motion() { return pad().quantum ? 'snap' : 'glide'; }

    function onBoard(id) { return !isModule[id] || wiredAny(S.model, id) || !!S.placed[id]; }

    /* LAYOUT of one edge set: a module's column is its longest path from the pinned nodes; its row is its lane. */
    function depthOf(es) { var d = {}, ids = {}; es.forEach(function (e) { if (isModule[e.w.u]) ids[e.w.u] = 1; if (isModule[e.w.v]) ids[e.w.v] = 1; });
      Object.keys(ids).forEach(function (k) { d[k] = 0; });
      for (var it = 0; it < MODULES.length + 1; it++) es.forEach(function (e) { if (isModule[e.w.u] && isModule[e.w.v] && d[e.w.v] < d[e.w.u] + 1) d[e.w.v] = Math.min(MODULES.length - 1, d[e.w.u] + 1); });
      return d; }
    function colX(d, maxD) { return maxD <= 0 ? (X_M0 + X_M1) / 2 : X_M0 + d * (X_M1 - X_M0) / maxD; }
    function laneY(k) { return 40 + k * (H_ - 80) / Math.max(1, MODULES.length - 1); }
    function place(es, layout, maxD, lane) { var d = depthOf(es), pos = {}, byCol = {};
      Object.keys(d).forEach(function (id) { (byCol[d[id]] = byCol[d[id]] || []).push(id); });
      Object.keys(d).forEach(function (id) { var x = colX(d[id], maxD), y;
        if (layout === 'lanes') y = laneY(lane[id]);
        else { var col = byCol[d[id]].slice().sort(function (a, b) { return lane[a] - lane[b]; }), k = col.indexOf(id), gap = 64; y = Y_MID + (k - (col.length - 1) / 2) * gap; }
        pos[id] = { x: x, y: y }; });
      return pos; }
    function maxDepth(model) { var m = 0; for (var c = 0; c < 4; c++) { var d = depthOf(edges(model, c)); for (var k in d) if (d[k] > m) m = d[k]; } return Math.max(1, m); }
    function park(id, layout, lane) { return { x: X_M0 - 4, y: laneY(lane[id]) }; }
    function withA(p, a) { return { x: p.x, y: p.y, a: a }; }
    /* SEPARATION: modules never sit on each other; overlapping pairs are pushed apart vertically (continuous, so Blend stays smooth). */
    function separate(T, lane) { var ids = MODULES.map(function (m) { return m.id; }).filter(function (id) { return T[id]; });
      for (var pass = 0; pass < 8; pass++) for (var i = 0; i < ids.length; i++) for (var j = i + 1; j < ids.length; j++) { var a = T[ids[i]], b = T[ids[j]];
        var ox = NW + 6 - Math.abs(a.x - b.x), oy = NH + 10 - Math.abs(a.y - b.y); if (ox <= 0 || oy <= 0) continue;
        var up = lane[ids[i]] < lane[ids[j]] ? a : b, dn = up === a ? b : a, push = Math.min(oy, ox) / 2;
        up.y -= push; dn.y += push; }
      ids.forEach(function (id) { T[id].y = Math.max(NH / 2 + 4, Math.min(H_ - NH / 2 - 14, T[id].y)); }); }
    /* TARGETS for the whole board at (c, Wt): { id: {x, y, a} }, a = presence in [0, 1] (1 heard, low = grey). Pure. */
    function targets(model, c, Wp, op) { var maxD = maxDepth(model), T = {};
      SOURCE_IDS.forEach(function (s) { if (model.node(s)) T[s] = { x: X_SRC, y: SRC_Y[s] * YS, a: 1 }; });
      FILTER_IDS.forEach(function (f) { if (!model.node(f)) return; var a; if (c !== HEARD) a = wiredAt(model, f, c) ? 1 : .28;
        else if (op.motion === 'snap') a = edges(model, HEARD, Wp, 'snap').some(function (e) { return e.w.u === f || e.w.v === f; }) ? 1 : .28;
        else { var sw = 0; for (var k = 0; k < 4; k++) if (wiredAt(model, f, k)) sw += Wp[k]; a = .28 + .72 * Math.min(1, 3 * sw); }
        T[f] = { x: X_FIL, y: FIL_Y[f] * YS, a: a }; });
      T.out = { x: X_OUT, y: Y_MID, a: 1 };
      var cornerPos = [0, 1, 2, 3].map(function (k) { return place(edges(model, k), op.layout, maxD, op.lane); });
      var mods = MODULES.filter(function (m) { return op.onBoard(m.id); });
      if (c !== HEARD) { var p = cornerPos[c];
        mods.forEach(function (m) { T[m.id] = p[m.id] ? { x: p[m.id].x, y: p[m.id].y, a: 1 } : withA(op.prev && op.prev[m.id] || park(m.id, op.layout, op.lane), .28); }); separate(T, op.lane); }
      else if (op.motion === 'snap') { var hp = place(edges(model, HEARD, Wp, 'snap'), op.layout, maxD, op.lane);
        mods.forEach(function (m) { if (hp[m.id]) T[m.id] = { x: hp[m.id].x, y: hp[m.id].y, a: 1 };
          else { var best = -1, bw = -1; for (var k = 0; k < 4; k++) if (cornerPos[k][m.id] && Wp[k] > bw) { bw = Wp[k]; best = k; }
            T[m.id] = withA(best >= 0 ? cornerPos[best][m.id] : park(m.id, op.layout, op.lane), .28); } }); separate(T, op.lane); }
      /* BLEND: the weighted mean of the module's place at each corner that wires it, pulled toward its HOME (the plain mean of those places) as its
         corners' weight falls, so the position is continuous everywhere and exact at a corner. Presence rises 3x faster than the weight. */
      else mods.forEach(function (m) { var sx = 0, sy = 0, sw = 0, hx = 0, hy = 0, hn = 0;
        for (var k = 0; k < 4; k++) if (cornerPos[k][m.id]) { var q = cornerPos[k][m.id]; sx += Wp[k] * q.x; sy += Wp[k] * q.y; sw += Wp[k]; hx += q.x; hy += q.y; hn++; }
        if (!hn) { T[m.id] = withA(park(m.id, op.layout, op.lane), .28); return; }
        var h = .15 * (1 - sw); T[m.id] = { x: (sx + h * hx / hn) / (sw + h), y: (sy + h * hy / hn) / (sw + h), a: .28 + .72 * Math.min(1, 3 * sw) }; });
      separate(T, op.lane);
      return T; }

    /* ---- SELF-CHECK: the laws over THIS node set, each with a control that must read the other way. A fresh model, never the live one. ---- */
    function selfCheck() { var bad = [], ok = [];
      function chk(name, pass, detail) { (pass ? ok : bad).push((pass ? 'ok   ' : 'FAIL ') + name + (detail ? ' (' + detail + ')' : '')); }
      var ids = MODULES.map(function (x) { return x.id; });
      chk('the model is the bundle’s FxWires', !!H && typeof H.FxWires === 'function' && model0 instanceof H.FxWires);
      chk('the node set has sources, two filters, Out and six or more modules to test with', ids.length >= 6 && SOURCE_IDS.concat(FILTER_IDS, ['out']).every(function (i) { return !!model0.node(i); }), ids.length + ' modules');
      if (bad.length) return { bad: bad, ok: ok };
      var a = ids[0], b = ids[1], c = ids[2], d = ids[3], e = ids[4], f = ids[5], one = [1, 1, 1, 1];
      function mk(list) { return new H.FxWires({ nodes: NODES, wires: list }); }
      function corners(spec) { var map = {};
        spec.forEach(function (list, k) { list.forEach(function (t) { var key = t[0] + '>' + t[1]; if (!map[key]) map[key] = { u: t[0], v: t[1], lv: [null, null, null, null] }; map[key].lv[k] = t[2]; }); });
        return Object.keys(map).map(function (k) { return map[k]; }); }
      /* the lab's morph demo, over this node set: modules differ per corner, and a and b are wired in opposite directions at A and D (a cross-corner loop) */
      var demo = corners([
        [['osc1', 'f1', 1], ['osc2', 'f1', .8], ['f1', a, 1], [a, 'out', 1], [a, b, .5], ['sub', 'out', .8], ['noise', b, .3], [b, 'out', .6]],
        [['osc1', 'f1', 1], ['osc2', 'f1', .8], ['f1', c, .9], [c, b, .7], [b, d, .5], [d, 'out', 1], [c, 'out', .6], ['sub', 'out', .8]],
        [['osc1', 'f1', 1], ['osc2', 'f2', .7], ['f1', a, 1], ['f2', e, .6], [a, d, .5], [e, d, .5], [d, 'out', 1], [a, 'out', .7], ['sub', f, 1], [f, 'out', .9]],
        [['osc1', 'f1', 1], ['f1', 'f2', 1], ['f2', b, .8], [b, a, .5], [a, 'out', 1], [b, 'out', .5], ['sub', 'out', .8], ['noise', 'out', .2]]]);
      var m = mk(demo), lane = {}; ids.forEach(function (x, i) { lane[x] = i; });
      function ob(id) { return !isModule[id] || wiredAny(m, id); }
      chk('the board refuses ' + d + ' → ' + b + ' (B has ' + b + ' → ' + d + ' already)', !!why(m, d, b));
      var m0 = mk(demo); m0.setLevel(a, b, 0, null); var lsx = loopSet(m);
      chk('the loop wires are exactly ' + a + ' → ' + b + ' and ' + b + ' → ' + a, Object.keys(lsx).sort().join() === [a + '>' + b, b + '>' + a].sort().join(), Object.keys(lsx).join());
      chk('without A’s ' + a + ' → ' + b + ' there is no loop wire (control)', !Object.keys(loopSet(m0)).length);
      function cyclic(es) { var adj = {}, col = {}, hit = false; es.forEach(function (x) { (adj[x.w.u] = adj[x.w.u] || []).push(x.w.v); });
        function dfs(v) { col[v] = 1; (adj[v] || []).forEach(function (u) { if (col[u] === 1) hit = true; else if (!col[u]) dfs(u); }); col[v] = 2; }
        Object.keys(adj).forEach(function (v) { if (!col[v]) dfs(v); }); return hit; }
      var flipLoops = 0, blendLoops = 0, wayOut = true;
      for (var lx = 0; lx <= 4; lx++) for (var ly = 0; ly <= 4; ly++) { var Wl = wts(lx / 4, ly / 4), hf = edges(m, HEARD, Wl, 'glide');
        if (cyclic(hf)) flipLoops++; if (cyclic(edges(m, HEARD, Wl, 'glide', true))) blendLoops++;
        hf.forEach(function (x) { var n = x.w.v; if (m.node(n).kind === 'mod' && !hf.some(function (g) { return g.w.u === n; })) wayOut = false; }); }
      chk('Blend with loop wires flipping: no heard loop at any of 25 pad points', flipLoops === 0, flipLoops + ' looped');
      chk('…while blending them through would loop mid-pad (control, must be > 0)', blendLoops > 0, blendLoops + ' of 25 looped');
      chk('with a loop wire, every fed box still has a heard way out (25 pad points)', wayOut);
      chk('the voice boundary still refuses ' + b + ' → Filter 1', !!why(m, b, 'f1'));
      var overlaps = 0, worst = '';
      ['snap', 'glide'].forEach(function (mo) { ['cols', 'lanes'].forEach(function (la) {
        var op = { layout: la, lane: lane, motion: mo, onBoard: ob, prev: null };
        function test(T, tag) { var tk = Object.keys(T); for (var i = 0; i < tk.length; i++) for (var j = i + 1; j < tk.length; j++) { var p = T[tk[i]], q = T[tk[j]];
          if (p.a > .5 && q.a > .5 && Math.abs(p.x - q.x) < NW && Math.abs(p.y - q.y) < NH) { overlaps++; worst = tag + ': ' + tk[i] + '/' + tk[j]; } } }
        for (var k = 0; k < 4; k++) test(targets(m, k, [0, 0, 0, 0], op), mo + '/' + la + ' ' + LET[k]);
        for (var gx = 0; gx <= 4; gx++) for (var gy = 0; gy <= 4; gy++) test(targets(m, HEARD, wts(gx / 4, gy / 4), op), mo + '/' + la + ' pad ' + gx / 4 + ',' + gy / 4); }); });
      chk('no two heard boxes overlap (4 corners + 25 pad points × 4 variants)', overlaps === 0, overlaps ? overlaps + ', e.g. ' + worst : '');
      function maxStep(mo) { var op = { layout: 'cols', lane: lane, motion: mo, onBoard: ob, prev: null }, big = 0, prev = null;
        for (var i = 0; i <= 200; i++) { var t = i / 200, T = targets(m, HEARD, wts(t, t), op);
          if (prev) MODULES.forEach(function (x) { if (T[x.id] && prev[x.id]) big = Math.max(big, Math.hypot(T[x.id].x - prev[x.id].x, T[x.id].y - prev[x.id].y)); }); prev = T; }
        return big; }
      var g = maxStep('glide'), s = maxStep('snap');
      chk('Blend moves boxes smoothly along the A→D diagonal (largest step < 20 px per 0.5 %)', g < 20, g.toFixed(1) + ' px');
      chk('Quantum jumps somewhere on the same walk (control, must be > 40 px)', s > 40, s.toFixed(1) + ' px');
      var oA = { layout: 'cols', lane: lane, motion: 'glide', onBoard: ob, prev: null };
      chk(e + ' (wired only at C) is grey at corner A, Blend', targets(m, HEARD, [1, 0, 0, 0], oA)[e].a < .5);
      oA.motion = 'snap'; chk(e + ' is grey at corner A, Quantum', targets(m, HEARD, [1, 0, 0, 0], oA)[e].a < .5);
      chk(a + ' (wired at A) is not grey at corner A (control)', targets(m, HEARD, [1, 0, 0, 0], oA)[a].a > .9);
      /* Init (GUI-80 r8), as a model over this node set: no module wired, Osc 1 → Filter 1 → Out, the other sources straight to Out */
      var mi = mk([{ u: 'osc1', v: 'f1', lv: one }, { u: 'f1', v: 'out', lv: one }].concat(['osc2', 'sub', 'noise'].map(function (x) { return { u: x, v: 'out', lv: one }; })));
      chk('Init: no module is wired at any corner', MODULES.every(function (x) { return !wiredAny(mi, x.id); }));
      chk('demo: no fed node without a way out, at any corner', [0, 1, 2, 3].every(function (k) { return !deadEnds(m, k).length; }));
      var mp = mk([{ u: 'osc1', v: b, lv: [1, null, null, null] }]);
      chk('a planted dead end (Osc 1 → ' + b + ', nothing out) is seen (control)', deadEnds(mp, 0).join() === b);
      heal(mp, 0); chk('…and healed: ' + b + ' → Out added at A only', !deadEnds(mp, 0).length && mp.find(b, 'out').lv.join() === '1,,,');
      chk('removing ' + a + '’s last way out at A is refused', lastWayOut(m, a, 'out', 0));
      chk('removing ' + b + ' → Out at D is refused: its other way out is a loop wire and can flip away', lastWayOut(m, b, 'out', 3));
      chk('removing ' + a + ' → Out at C is allowed (' + a + ' → ' + d + ' still glides out; control)', !lastWayOut(m, a, 'out', 2));
      var qOK = true, bOK = true;
      for (var qx = 0; qx <= 4; qx++) for (var qy = 0; qy <= 4; qy++) { var Wq = wts(qx / 4, qy / 4), kq = pick(Wq, QU), hs = edges(m, HEARD, Wq, 'snap'), cs = edges(m, kq);
        if (hs.length !== cs.length || hs.some(function (x) { return x.w.lv[kq] !== x.L; })) qOK = false;
        var hb = edges(m, HEARD, Wq, 'glide'); hb.forEach(function (x) { var n = x.w.v; if (m.node(n).kind === 'mod' && !hb.some(function (y) { return y.w.u === n; })) bOK = false; }); }
      chk('Quantum: the heard routing is one corner’s whole wire set (25 pad points)', qOK);
      chk('Blend: every fed box has a heard way out (25 pad points)', bOK);
      /* the sound follows the board: HordeFxBoard.heard is the same edges, and under Quantum it is one corner's set */
      var W1 = wts(.3, .7);
      chk('heard() under Blend is the board’s Blend edges', publicHeard(m, W1, false).length === edges(m, HEARD, W1, 'glide').length);
      chk('heard() under Quantum is the board’s Quantum edges', publicHeard(m, W1, true).length === edges(m, HEARD, W1, 'snap').length);
      return { bad: bad, ok: ok }; }

    var api = { selfCheck: selfCheck, targets: targets };
    if (!host) return api;

    /* ---- VIEW ---- */
    host.innerHTML = ''; host.classList.add('fb-host');
    var root = document.createElement('div'); root.className = 'fb'; host.appendChild(root);
    var bar = document.createElement('div'); bar.className = 'fb-bar';
    bar.innerHTML = '<b>Show / edit</b><span class="fb-seg" role="group" aria-label="Which corner’s wires to show and edit, or what you hear"><button data-v="0">A</button><button data-v="1">B</button><button data-v="2">C</button><button data-v="3">D</button><button data-v="5" title="Edit all four corners at once (the board shows the last corner you picked)">All</button><button data-v="4">Heard</button></span>'
      + '<span class="fb-seg" data-redraw style="visibility:hidden"><button>Redraw the pick</button></span>'
      + '<span class="fb-seg"><button data-mx aria-pressed="false">Matrix</button></span>'
      + '<span class="fb-seg"><button data-clear title="Every module back to the bank at all four corners: the sources run through the filters straight to Out">Clear all</button></span><span class="fb-law"></span>';
    var board = el('svg', { viewBox: '0 0 ' + W_ + ' ' + H_, class: 'fb-board' }), bank = document.createElement('div'), status = document.createElement('div'), mxHost = document.createElement('div');
    bank.className = 'fb-bank'; status.className = 'fb-status'; status.setAttribute('role', 'status'); mxHost.className = 'fb-mx'; mxHost.style.display = 'none';
    root.appendChild(bar); root.appendChild(board); root.appendChild(bank); root.appendChild(status); root.appendChild(mxHost);
    var ghost = document.createElement('div'); ghost.className = 'fb-ghost'; document.body.appendChild(ghost);
    var lawNote = bar.querySelector('.fb-law'), redrawBtn = bar.querySelector('[data-redraw]'), mx = null, anim = 0, lastSig = '';
    function visible() { return !!host.offsetParent; }
    function say(t, no) { status.textContent = t; status.className = 'fb-status' + (no ? ' no' : ''); if (o.say) o.say(t); }
    function changed(label) { if (o.onChange) o.onChange(label); }
    function cable(id) { var m = isModule[id]; if (m) return 'var(--fxs-' + m.style + '-cable, var(--t2))'; if (id === 'f1' || id === 'f2') return 'var(--fxs-filter-cable)'; return 'var(--t2)'; }
    function opts() { return { layout: S.layout, lane: S.lane, motion: motion(), onBoard: onBoard, prev: S.disp }; }
    function step() { var T = targets(S.model, S.show, Wt(), opts()), moving = false;
      Object.keys(S.disp).forEach(function (id) { if (!T[id]) delete S.disp[id]; });
      Object.keys(T).forEach(function (id) { var d = S.disp[id], t = T[id];
        if (!d) { S.disp[id] = { x: t.x, y: t.y, a: t.a }; return; }
        if (S.drag && S.drag.kind === 'node' && S.drag.id === id) { d.a = t.a; d.x = t.x; return; }
        ['x', 'y', 'a'].forEach(function (k) { var er = t[k] - d[k]; if (Math.abs(er) > (k === 'a' ? .004 : .3)) { d[k] += er * .22; moving = true; } else d[k] = t[k]; }); });
      draw(); anim = moving ? requestAnimationFrame(step) : 0; }
    function kick() { if (!anim && visible()) anim = requestAnimationFrame(step); }
    function port(id, side) { var d = S.disp[id]; return { x: d.x + (side === 'out' ? NW / 2 : -NW / 2), y: d.y }; }
    /* A NODE'S FACE. Pinned boxes are the house chassis. A module is a small screen: horde's chassis around the module's own glass (G1), its name in
       the glass's ink and face, its subtitle in the glass's mid. */
    function face(g, id, n, pinned, a) { var m = isModule[id];
      el('rect', { width: NW, height: NH, rx: 6, fill: 'var(--panel)', stroke: 'var(--ink)', 'stroke-width': pinned ? 1 : 1.5, 'stroke-dasharray': a < .5 ? '3 3' : '' }, g);
      el('rect', { x: 0, y: 4, width: 4, height: NH - 8, rx: 2, fill: cable(id) }, g);
      if (!m) { el('text', { x: NW / 2 + 2, y: NH / 2 + 4, 'text-anchor': 'middle', fill: 'var(--ink)' }, g).textContent = n.name; return; }
      var gx = 7, gy = 4, gw = NW - 11, gh = NH - 8, v = function (k) { return 'var(--fxs-' + m.style + '-' + k + ')'; };
      el('rect', { x: gx, y: gy, width: gw, height: gh, rx: 3, fill: v('ground') }, g);
      if (m.face === 'crt') el('rect', { x: gx, y: gy, width: gw, height: gh, rx: 3, fill: 'url(#fbscan)' }, g);
      var cx = gx + gw / 2, nameY = m.sub ? gy + gh / 2 + 1 : gy + gh / 2 + 4;
      if (m.face === 'logo') { var im = el('image', { x: Math.round(cx - 48), y: gy + Math.round((gh - 24) / 2), width: 96, height: 24, style: 'image-rendering: pixelated' }, g); im.setAttributeNS('http://www.w3.org/1999/xlink', 'href', m.logo); im.setAttribute('href', m.logo); }
      else { var t = el('text', { x: cx, y: nameY, 'text-anchor': 'middle', fill: v('ink'), style: 'font-family: ' + FACE[m.face] + '; font-size: ' + (m.face === 'pixel' ? 9 : m.face === 'print' ? 14 : 12) + 'px; font-weight: ' + (m.face === 'glass' ? 400 : 700) + (m.face === 'print' ? '; font-style: italic' : '') + '; letter-spacing: ' + (m.face === 'glass' ? 2 : m.face === 'pixel' ? 0 : 1) + 'px' }, g);
        t.textContent = m.face === 'print' ? m.name : m.name.toUpperCase(); }
      if (m.sub) el('text', { x: cx, y: gy + gh - 4, 'text-anchor': 'middle', fill: v('ink'), 'fill-opacity': .72, style: 'font: 600 8.5px var(--font-sans); letter-spacing: .5px' }, g).textContent = m.sub;
      ctlFace(g, id, gx, gy, gw, gh, v); }
    /* GUI-89 (the human, 2026-12-15: "add on/off toggles (/bypass, or even mix knobs) to the FX routing modules; it makes it much easier
       to see what feeds into what"): each module box carries its own On switch as a lamp in the glass's top-left corner, and its Mix (Sluice:
       its dry/wet) as a bar along the glass's foot. They read and write the module's own rows through the demo's window.GUI3_FXCTL, at the
       corner the board shows (All: all four; Heard: the shell's editing corner, as the module card's own switch writes). An off module's
       glass is shaded and says OFF. Inside the box because the lanes are 49 px apart and the box is 40: a strip under it would collide. */
    function ctlFace(g, id, gx, gy, gw, gh, v) { var C = window.GUI3_FXCTL; if (!C || !C.has(id)) return; var st = C.read(id, S.show === HEARD ? null : S.show);
      if (!st.on) { el('rect', { x: gx, y: gy, width: gw, height: gh, rx: 3, fill: '#000', 'fill-opacity': .55, 'pointer-events': 'none' }, g);
        el('text', { x: gx + gw - 4, y: gy + 10, 'text-anchor': 'end', fill: 'var(--ink)', style: 'font: 700 8px var(--font-mono); letter-spacing: .5px', 'pointer-events': 'none' }, g).textContent = 'OFF'; }
      el('circle', { cx: gx + 6, cy: gy + 6, r: 3.4, fill: st.on ? v('ink') : 'var(--well)', stroke: st.on ? v('ink') : 'var(--ink)', 'stroke-width': 1, 'pointer-events': 'none' }, g);
      var lamp = el('rect', { x: gx - 3, y: gy - 3, width: 18, height: 18, fill: 'transparent', class: 'fb-pow', 'data-pow': id }, g);
      el('title', {}, lamp).textContent = (st.on ? 'On' : 'Off') + ': click to switch ' + (st.on ? 'off' : 'on') + ' at ' + ctlAt();
      if (st.mix === null) return;
      el('rect', { x: gx + 2, y: gy + gh - 3, width: gw - 4, height: 2, fill: v('ink'), 'fill-opacity': .22, 'pointer-events': 'none' }, g);
      el('rect', { x: gx + 2, y: gy + gh - 3, width: Math.max(0, (gw - 4) * st.mix), height: 2, fill: v('ink'), 'fill-opacity': st.on ? .95 : .4, 'pointer-events': 'none' }, g);
      var hit = el('rect', { x: gx, y: gy + gh - 8, width: gw, height: 11, fill: 'transparent', class: 'fb-mix', 'data-mix': id }, g);
      el('title', {}, hit).textContent = 'Mix ' + st.mixText + ': drag sideways to set it at ' + ctlAt(); }
    function ctlCorners() { return S.show === HEARD ? null : cs(); }
    function ctlAt() { return S.show === HEARD ? 'the editing corner' : at(); }
    function mixAt(id, pt) { var d = S.disp[id]; return Math.max(0, Math.min(1, (pt.x - (d.x - NW / 2 + 9)) / (NW - 15))); }
    function draw() { board.textContent = '';
      var defs = el('defs', {}, board), pat = el('pattern', { id: 'fbscan', width: 4, height: 3, patternUnits: 'userSpaceOnUse' }, defs);
      el('rect', { width: 4, height: 1, fill: '#000', 'fill-opacity': .28 }, pat); var es = edges(S.model, S.show, Wt(), motion());
      el('line', { x1: (X_FIL + X_M0) / 2 - 6, y1: 16, x2: (X_FIL + X_M0) / 2 - 6, y2: H_ - 16, stroke: 'var(--div)', 'stroke-dasharray': '4 4' }, board);
      el('text', { x: (X_FIL + X_M0) / 2 - 2, y: H_ - 10, fill: 'var(--hint)', 'font-size': 10 }, board).textContent = 'per voice | voices summed';
      var gw = el('g', {}, board), gn = el('g', {}, board), LS = loopSet(S.model);
      es.forEach(function (e) { var a = S.disp[e.w.u], b = S.disp[e.w.v]; if (!a || !b) return;
        var p = port(e.w.u, 'out'), q = port(e.w.v, 'in'), dx = Math.max(40, Math.abs(q.x - p.x) * .45), path = 'M' + p.x + ',' + p.y + ' C' + (p.x + dx) + ',' + p.y + ' ' + (q.x - dx) + ',' + q.y + ' ' + q.x + ',' + q.y;
        var op = Math.min(a.a, b.a) < .5 ? .35 : .9, sel = S.sel && S.sel.u === e.w.u && S.sel.v === e.w.v;
        el('path', { d: path, fill: 'none', stroke: 'var(--ink)', 'stroke-width': 1.5 + 6 * e.L + (sel ? 3 : 0), 'stroke-opacity': sel ? .9 : .18 * op }, gw);
        el('path', { d: path, fill: 'none', stroke: cable(e.w.u), 'stroke-width': .8 + 6 * e.L, 'stroke-opacity': op, 'stroke-linecap': isLoop(LS, e.w) ? 'butt' : 'round', 'stroke-dasharray': isLoop(LS, e.w) ? '9 5' : '' }, gw);
        el('path', { d: path, fill: 'none', stroke: 'transparent', 'stroke-width': 14, class: 'wire', 'data-u': e.w.u, 'data-v': e.w.v }, gw);
        if (sel || (S.hover && S.hover.u === e.w.u && S.hover.v === e.w.v)) { var mxp = (p.x + q.x) / 2, myp = (p.y + q.y) / 2;
          el('rect', { x: mxp - 22, y: myp - 9, width: 44, height: 18, rx: 4, fill: 'var(--panel)', stroke: 'var(--ink)' }, gw);
          el('text', { x: mxp, y: myp + 4, 'text-anchor': 'middle', class: 'chipL', fill: 'var(--ink)' }, gw).textContent = Math.round(e.L * 100) + ' %'; } });
      Object.keys(S.disp).forEach(function (id) { var d = S.disp[id], n = S.model.node(id), pinned = !isModule[id];
        /* an opaque backing, so a wire passing behind a grey (translucent) box doesn't read as entering it */
        el('rect', { x: d.x - NW / 2, y: d.y - NH / 2, width: NW, height: NH, rx: 6, fill: 'var(--well)' }, gn);
        var g = el('g', { class: pinned ? 'node pinned' : 'node', 'data-node': id, transform: 'translate(' + (d.x - NW / 2) + ',' + (d.y - NH / 2) + ')', opacity: (.25 + .75 * d.a).toFixed(3) }, gn);
        /* grey keeps a trace of the glass, and a logo face greys by fading only: Sluice's amber title and its Game Boy green have nearly the same luminance */
        if (d.a < .5 && !(isModule[id] && isModule[id].face === 'logo')) g.setAttribute('style', 'filter: grayscale(.7)');
        face(g, id, n, pinned, d.a);
        if (n.kind !== 'in') el('circle', { cx: 0, cy: NH / 2, r: 5, fill: 'var(--panel)', stroke: 'var(--ink)' }, g);
        if (n.kind !== 'out') { el('circle', { cx: NW, cy: NH / 2, r: 6, fill: 'var(--ink)', 'pointer-events': 'none' }, g);
          /* the hit target is wider than the dot: at the plug-in's scale a 6 px dot missed real mouse drags in testing */
          el('circle', { cx: NW, cy: NH / 2, r: 14, fill: 'transparent', class: 'port', 'data-port': id }, g); } });
      if (S.drag && S.drag.kind === 'wire') { var p0 = port(S.drag.u, 'out');
        el('line', { x1: p0.x, y1: p0.y, x2: S.drag.x, y2: S.drag.y, stroke: 'var(--ink)', 'stroke-width': 2, 'stroke-dasharray': '5 4' }, board); }
      drawBank(); }
    function drawBank() { var off = MODULES.filter(function (m) { return !onBoard(m.id); });
      bank.innerHTML = '<span class="lbl">Bank</span>';
      off.forEach(function (m) { var c = document.createElement('span'); c.className = 'chip'; c.dataset.mod = m.id; c.style.setProperty('--c', cable(m.id));
        c.style.background = 'var(--fxs-' + m.style + '-ground)'; c.style.color = 'var(--fxs-' + m.style + '-ink)'; c.style.fontFamily = FACE[m.face] || ''; c.title = m.name + (m.sub ? ', ' + m.sub : '');
        if (m.face === 'logo') { var im = document.createElement('img'); im.src = m.logo; im.width = 96; im.height = 24; im.alt = m.name; im.style.imageRendering = 'pixelated'; im.style.pointerEvents = 'none'; im.style.display = 'block'; c.appendChild(im); }
        else c.textContent = m.face === 'print' ? m.name : m.name.toUpperCase();
        if (m.sub) { var sb = document.createElement('small'); sb.textContent = m.sub; c.appendChild(sb); }
        bank.appendChild(c); });
      if (!off.length) bank.insertAdjacentHTML('beforeend', '<span class="empty">every module is on the board</span>'); }
    function syncUi() { Array.prototype.forEach.call(bar.querySelectorAll('[data-v]'), function (b) { var v = +b.dataset.v;
        b.setAttribute('aria-pressed', (S.all ? v === 5 : v === S.show) ? 'true' : 'false'); b.dataset.shown = S.all && v === S.show ? 'true' : 'false'; });
      var q = pad().quantum; redrawBtn.style.visibility = q ? 'visible' : 'hidden';
      lawNote.textContent = q ? 'Quantum (the Morph page’s law): a seeded draw picks one corner’s whole routing by the pad’s weights; the board jumps where the pick flips.'
        : 'Blend (the Morph page’s law): wires fade and modules slide with the pad. Dashed wires make a loop with another corner’s wires and flip with the quantum pick.'; }

    /* ---- GESTURES ---- */
    function svgPt(e) { var r = board.getBoundingClientRect(); return { x: (e.clientX - r.left) * W_ / r.width, y: (e.clientY - r.top) * H_ / r.height }; }
    function nodeAt(pt) { var hit = null; Object.keys(S.disp).forEach(function (id) { var d = S.disp[id]; if (Math.abs(pt.x - d.x) <= NW / 2 + 6 && Math.abs(pt.y - d.y) <= NH / 2 + 4) hit = id; }); return hit; }
    function overBank(e) { var r = bank.getBoundingClientRect(); return e.clientX >= r.left && e.clientX <= r.right && e.clientY >= r.top - 4 && e.clientY <= r.bottom + 4; }
    /* All (GUI-78 A15): an edit lands on every corner, as one undo step; the board draws S.show, the last corner picked */
    function cs() { return S.all ? [0, 1, 2, 3] : [S.show]; }
    function at() { return S.all ? 'all four corners' : LET[S.show]; }
    function needCorner() { if (S.show === HEARD) { say('Pick a corner (A to D) to edit. Heard is the pad’s blend and is never edited.', true); return true; } return false; }
    function wayOutWhy(u, c) { return S.model.node(u).name + ' would have no way out at ' + LET[c] + ': wire it on somewhere first'; }
    function tryWire(u, v) { if (needCorner()) return; var c = S.show, ex = S.model.find(u, v);
      if (S.all && !(ex && cs().every(function (k) { return ex.lv[k] !== null; }))) { var no0 = why(S.model, u, v); if (no0) { say('No wire: ' + no0 + '.', true); return; }
        var bad = cs().filter(function (k) { return !(ex && ex.lv[k] !== null) && !S.model.setLevel(u, v, k, 1); });
        S.sel = { u: u, v: v }; var h0 = healAll(S.model);
        say('Wire made at ' + (bad.length ? 'every corner but ' + bad.map(function (k) { return LET[k]; }).join(', ') : 'all four corners') + ': ' + S.model.node(u).name + ' → ' + S.model.node(v).name + ', 100 %.' + (h0.length ? ' ' + h0.map(function (n) { return S.model.node(n).name; }).join(', ') + ' → Out restored.' : ''), bad.length > 0);
        changed('FX wire ' + u + ' → ' + v + ' (all corners)'); return; }
      if (ex && ex.lv[c] !== null) { S.sel = { u: u, v: v }; say(S.model.node(u).name + ' → ' + S.model.node(v).name + ' at ' + LET[c] + ': ' + Math.round(ex.lv[c] * 100) + ' %'); return; }
      var no = why(S.model, u, v); if (no) { say('No wire: ' + no + '.', true); return; }
      if (!S.model.setLevel(u, v, c, 1)) { say('No wire: ' + (S.model.canAt(u, v, c) || 'it is not allowed') + '.', true); return; }
      S.sel = { u: u, v: v }; var auto = healAll(S.model), flips = isLoop(loopSet(S.model), S.model.find(u, v));
      say('Wire made at ' + LET[c] + ': ' + S.model.node(u).name + ' → ' + S.model.node(v).name + ', 100 %.' + (flips ? ' It makes a loop with another corner’s wires, so it flips with the quantum pick (dashed) rather than fading.' : '') + (auto.length ? ' ' + auto.map(function (n) { return S.model.node(n).name; }).join(', ') + ' → Out added, so it has a way out.' : ''));
      changed('FX wire ' + u + ' → ' + v); }
    board.addEventListener('pointerdown', function (e) { var pt = svgPt(e), t = e.target, C = window.GUI3_FXCTL;
      if (C && t.dataset && t.dataset.pow) { var on0 = C.read(t.dataset.pow, S.show === HEARD ? null : S.show).on, r0 = C.write(t.dataset.pow, 'on', on0 ? 0 : 1, ctlCorners(), isModule[t.dataset.pow].name + (on0 ? ' off' : ' on'));
        if (r0) say(isModule[t.dataset.pow].name + ': ' + r0.charAt(0).toLowerCase() + r0.slice(1)); draw(); e.preventDefault(); return; }
      if (C && t.dataset && t.dataset.mix) { var mid = t.dataset.mix; C.begin(isModule[mid].name + ' mix'); S.drag = { kind: 'mix', id: mid }; var r1 = C.write(mid, 'mix', mixAt(mid, pt), ctlCorners()); if (r1) say(isModule[mid].name + ': ' + r1);
        board.setPointerCapture(e.pointerId); draw(); e.preventDefault(); return; }
      if (t.dataset && t.dataset.port) { S.drag = { kind: 'wire', u: t.dataset.port, x: pt.x, y: pt.y }; }
      else if (t.classList && t.classList.contains('wire')) { var w = S.model.find(t.dataset.u, t.dataset.v); S.sel = { u: t.dataset.u, v: t.dataset.v };
        if (S.show !== HEARD) S.drag = { kind: 'level', w: w, y0: pt.y, L0: w.lv[S.show], moved: false }; else needCorner(); }
      else { var id = nodeAt(pt); if (id && isModule[id]) S.drag = { kind: 'node', id: id, dy: pt.y - S.disp[id].y }; else { S.sel = null; } }
      if (S.drag) board.setPointerCapture(e.pointerId); draw(); });
    board.addEventListener('pointermove', function (e) { var pt = svgPt(e);
      if (!S.drag) { var t = e.target, h = t.classList && t.classList.contains('wire') ? { u: t.dataset.u, v: t.dataset.v } : null;
        if ((h && (!S.hover || S.hover.u !== h.u || S.hover.v !== h.v)) || (!h && S.hover)) { S.hover = h; draw(); } return; }
      if (S.drag.kind === 'mix') { var r2 = window.GUI3_FXCTL.write(S.drag.id, 'mix', mixAt(S.drag.id, pt), ctlCorners()); if (r2) say(isModule[S.drag.id].name + ': ' + r2); draw(); return; }
      if (S.drag.kind === 'wire') { S.drag.x = pt.x; S.drag.y = pt.y; draw(); }
      else if (S.drag.kind === 'level') { var L = Math.round(Math.min(1, S.drag.L0 + (S.drag.y0 - pt.y) / 150) * 100) / 100, w = S.drag.w, c = S.show;
        var held = !(L > 0) ? cs().filter(function (k) { return lastWayOut(S.model, w.u, w.v, k); }) : [];
        if (held.length) { say('Not removed: ' + wayOutWhy(w.u, held[0]) + '.', true); L = .01; }
        cs().forEach(function (k) { if (S.all && w.lv[k] === null && !(L > 0)) return; S.model.setLevel(w.u, w.v, k, L > 0 ? L : null); }); S.drag.moved = true; if (L === .01) { kick(); draw(); return; } say(L > 0 ? S.model.node(w.u).name + ' → ' + S.model.node(w.v).name + ' at ' + at() + ': ' + Math.round(L * 100) + ' %' : 'Removed at ' + at() + ' (it reached 0).'); kick(); draw(); }
      else if (S.drag.kind === 'node') { var d = S.disp[S.drag.id]; d.y = Math.max(20, Math.min(H_ - 20, pt.y - S.drag.dy)); bank.classList.toggle('drop', overBank(e)); draw(); } });
    board.addEventListener('pointerup', function (e) { var pt = svgPt(e), dr = S.drag; S.drag = null; bank.classList.remove('drop');
      if (!dr) return;
      if (dr.kind === 'mix') { window.GUI3_FXCTL.end(); draw(); return; }
      if (dr.kind === 'wire') { var v = nodeAt(pt); if (v && v !== dr.u) tryWire(dr.u, v); else say('No wire: drop on a module, a filter or Out.'); }
      else if (dr.kind === 'level') { if (dr.moved) changed('FX wire level'); }
      else if (dr.kind === 'node') { var id = dr.id;
        if (overBank(e)) { var n = 0; S.model.wires.slice().forEach(function (w) { if (w.u === id || w.v === id) for (var c = 0; c < 4; c++) if (S.model.setLevel(w.u, w.v, c, null)) n++; });
          var healed = healAll(S.model);
          delete S.placed[id]; S.sel = null; say(S.model.node(id).name + ' went back to the bank; ' + n + ' corner wire' + (n === 1 ? '' : 's') + ' cleared.' + (healed.length ? ' ' + healed.map(function (x) { return S.model.node(x).name; }).join(', ') + ' → Out restored.' : '')); changed('FX module to the bank'); }
        else { /* a vertical drop picks the lane nearest the drop, shifting the others (page state here, not saved) */
          var want = Math.round((S.disp[id].y - 40) / ((H_ - 80) / Math.max(1, MODULES.length - 1))), order = MODULES.map(function (m) { return m.id; }).sort(function (a, b) { return S.lane[a] - S.lane[b]; });
          want = Math.max(0, Math.min(MODULES.length - 1, want)); order.splice(order.indexOf(id), 1); order.splice(want, 0, id); order.forEach(function (m, i) { S.lane[m] = i; }); } }
      sync(); kick(); draw(); });
    board.addEventListener('dblclick', function (e) { var t = e.target; if (!(t.classList && t.classList.contains('wire')) || needCorner()) return;
      cs().forEach(function (k) { S.model.setLevel(t.dataset.u, t.dataset.v, k, 1); }); say('Set to 100 % at ' + at() + '.'); changed('FX wire level'); sync(); kick(); draw(); });
    function onKey(e) { if (!(e.key === 'Delete' || e.key === 'Backspace') || !S.sel || !visible()) return; var tg = e.target && e.target.tagName; if (tg === 'INPUT' || tg === 'TEXTAREA' || tg === 'SELECT') return;
      if (needCorner()) return;
      var stuck = cs().filter(function (k) { return lastWayOut(S.model, S.sel.u, S.sel.v, k); });
      if (stuck.length) { say('Not removed: ' + wayOutWhy(S.sel.u, stuck[0]) + '.', true); e.preventDefault(); return; }
      cs().forEach(function (k) { S.model.setLevel(S.sel.u, S.sel.v, k, null); }); say('Removed at ' + at() + '.'); S.sel = null; changed('FX wire removed'); sync(); kick(); draw(); e.preventDefault(); }
    document.addEventListener('keydown', onKey);
    /* bank -> board */
    bank.addEventListener('pointerdown', function (e) { var id = e.target.dataset && e.target.dataset.mod; if (!id) return;
      ghost.textContent = isModule[id].name; ghost.style.display = 'block'; ghost.style.left = e.clientX - 30 + 'px'; ghost.style.top = e.clientY - 14 + 'px';
      function mv(ev) { ghost.style.left = ev.clientX - 30 + 'px'; ghost.style.top = ev.clientY - 14 + 'px'; }
      function up(ev) { document.removeEventListener('pointermove', mv); document.removeEventListener('pointerup', up); ghost.style.display = 'none';
        var r = board.getBoundingClientRect(); if (ev.clientX >= r.left && ev.clientX <= r.right && ev.clientY >= r.top && ev.clientY <= r.bottom) {
          S.placed[id] = 1; var pt = svgPt(ev); S.disp[id] = { x: pt.x, y: pt.y, a: .28 };
          say(isModule[id].name + ' is on the board. Drag from a port onto it, or from its port to another box, to wire it.'); kick(); draw(); } }
      document.addEventListener('pointermove', mv); document.addEventListener('pointerup', up); e.preventDefault(); });
    bar.addEventListener('click', function (e) { var t = e.target;
      if (t.dataset && t.dataset.v !== undefined) { var v = +t.dataset.v;
        if (v === 5) { S.all = true; if (S.show === HEARD) { var w5 = Wt(); S.show = w5.indexOf(Math.max.apply(null, w5)); } } else { S.all = false; S.show = v; }
        syncUi(); sync(); kick(); draw(); }
      else if (t.dataset && t.dataset.clear !== undefined) clearAll(t);
      else if (t.closest && t.closest('[data-redraw]')) { QU = RNG(); say('New quantum draw: threshold ' + QU.toFixed(3) + '.'); kick(); draw(); }
      else if (t.dataset && t.dataset.mx !== undefined) toggleMatrix(t); });
    /* GUI-89 (the human, 2026-12-15: "Let's add a 'clear all' button to the FX routing as well"): every module wire goes at all four corners,
       every module goes back to the bank, and the sources run through both filters to Out (the default chain without its modules). The
       board's wires are not on the shell's undo stack, so the button turns into Restore, which puts the cleared wires back, until the next
       routing edit (the wires change). Module switches and settings are not touched: only the routing is cleared. */
    var cleared = null;
    function clearAll(btn) {
      if (cleared && JSON.stringify(S.model.wires) === cleared.sig) { S.model.wires.slice().forEach(function (w) { for (var c = 0; c < 4; c++) S.model.setLevel(w.u, w.v, c, null); });
        cleared.wires.forEach(function (w) { for (var c = 0; c < 4; c++) if (w.lv[c] !== null) S.model.setLevel(w.u, w.v, c, w.lv[c]); });
        S.placed = cleared.placed; cleared = null; btn.textContent = 'Clear all'; say('Routing restored.'); changed('FX routing restored'); sync(); kick(); draw(); return; }
      var keep = { wires: S.model.wires.map(function (w) { return { u: w.u, v: w.v, lv: w.lv.slice() }; }), placed: S.placed };
      S.model.wires.slice().forEach(function (w) { for (var c = 0; c < 4; c++) S.model.setLevel(w.u, w.v, c, null); });
      var srcs = S.model.nodes.filter(function (n) { return n.kind === 'in'; }).map(function (n) { return n.id; });
      for (var c = 0; c < 4; c++) { srcs.forEach(function (u) { S.model.setLevel(u, 'f1', c, 1); }); S.model.setLevel('f1', 'f2', c, 1); S.model.setLevel('f2', 'out', c, 1); }
      healAll(S.model); S.placed = {}; S.sel = null; changed('FX routing cleared'); sync(); kick(); draw();
      keep.sig = JSON.stringify(S.model.wires); cleared = keep; btn.textContent = 'Restore';
      say('Cleared at all four corners: every module is back in the bank, and the sources run through the filters to Out. Restore puts it back until your next routing edit.'); }
    function clearWatch() { if (cleared && JSON.stringify(S.model.wires) !== cleared.sig) { cleared = null; var b = bar.querySelector('[data-clear]'); if (b) b.textContent = 'Clear all'; } }
    /* THE MATRIX ON DEMAND (GUI-80 r9): GUI-75's send matrix, for exact percentages. FxRouting draws the ladder over it; the ladder is hidden
       (.fb-mx .fr-wires), since it is superseded. A matrix edit isn't loop-checked by the matrix itself, so a way out is healed after it. */
    function toggleMatrix(btn) { var on = mxHost.style.display === 'none'; mxHost.style.display = on ? '' : 'none'; btn.setAttribute('aria-pressed', on ? 'true' : 'false');
      if (on && !mx && H && H.FxRouting) mx = H.FxRouting(mxHost, { model: S.model, weights: Wt, prevent: function () { return true; },   /* the board refuses loops, so the matrix must too: a loop at 0.5 grew to +52.7 dBFS in 2 s (GUI-78 A5) */
         keys: o.keys, start: S.show === HEARD ? 0 : S.show,
        onChange: function (l) { healAll(S.model); changed(l); }, say: say });
      if (on && mx) mx.redraw(); }
    /* signature of everything the picture depends on, polled each frame: the pad and the law move from outside, and Randomize, copy, undo and the
       matrix write the model without the board knowing */
    function sig() { var p = pad(), C = window.GUI3_FXCTL; return p.weights.map(function (x) { return x.toFixed(4); }).join() + (p.quantum ? 'q' : 'b') + QU + S.show + JSON.stringify(S.model.wires)
      + (C ? MODULES.map(function (m) { var r = C.has(m.id) ? C.read(m.id, S.show === HEARD ? null : S.show) : null; return r ? (r.on ? 1 : 0) + ':' + (r.mix === null ? '' : r.mix.toFixed(3)) : ''; }).join() : ''); }
    function sync() { lastSig = sig(); }
    function poll() { if (!host.isConnected) { document.removeEventListener('keydown', onKey); ghost.remove(); return; }
      clearWatch();
      if (visible()) { var s = sig(); if (s !== lastSig) { lastSig = s; syncUi(); kick(); if (!anim) draw(); if (mx && mxHost.style.display !== 'none') mx.step(); } }
      requestAnimationFrame(poll); }

    var w0 = Wt(); S.show = w0.indexOf(Math.max.apply(null, w0));   // starts at the dominant corner, as the card it replaces did
    syncUi(); say('Drag a module from the bank onto the board, then from a port onto another box to wire it.'); step(); requestAnimationFrame(poll);
    api.redraw = function () { if (mx) mx.redraw(); lastSig = ''; };
    api.step = function () { if (!anim && visible()) { var s = sig(); if (s !== lastSig) { lastSig = s; syncUi(); kick(); } } if (mx && mxHost.style.display !== 'none') mx.step(); };
    api.model = S.model;
    return api; }

  function publicHeard(model, weights, quantum) { return edges(model, HEARD, weights, quantum ? 'snap' : 'glide'); }
  var style = null;
  /* mount(host, o) draws the board into host and returns { redraw(), step(), selfCheck() } (the shape the shell's routing card keeps in `fxRouting`). */
  function mount(host, o) { if (!style) { style = document.createElement('style'); style.textContent = CSS; document.head.appendChild(style); }
    var api = make(o, host); last = api;
    var r = run(o.model); if (r.bad.length && window.console) console.warn('HordeFxBoard self-check:\n' + r.bad.join('\n'));   // the shell's own checks are off in the demo (page.py)
    return api; }
  var last = null;
  /* selfCheck(model?): the laws over a model's node set (default: the mounted board's). Returns { ok: [...], bad: [...] }. Never edits a live model. */
  function run(model) { var api = make({ model: model || (last && last.model) }, null), r = api.selfCheck();
    window.HordeFxBoard.lastCheck = r; if (typeof document !== 'undefined' && document.documentElement) document.documentElement.dataset.fxboardcheck = r.bad.length ? 'red' : 'green'; return r; }
  window.HordeFxBoard = { mount: mount, heard: publicHeard, selfCheck: run, loopSet: loopSet, deadEnds: deadEnds };
})();
