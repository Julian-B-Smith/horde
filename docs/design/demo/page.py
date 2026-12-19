"""The job demo's page (GUI-78): GUI 3 itself (docs/design/gui3.html), patched at build time, as one self-contained file.

build.py calls assemble(out, revs) last. The shell's own files are never edited; each patch below names an exact
anchor and the build stops if an anchor is gone or appears twice, so a change to the shell fails here, loudly, instead
of shipping a page that silently lost its sound. The patches:
  1. the page data: <out>/demo-data.js in place of gui3/shell-data.js (demo_data.py says what it changes);
  1b. the device: the shell's `dev` lives inside its main(), so one line hands it to demo-host.js;
  2. the wavetable picture: vizView draws `kind: 'wt'` through demo-host.js (the shell's only picture kinds are its
     own), and redraws it every paced frame, since the frame moves with the sound, not only with a control;
  3. the lab chrome: the header names the prototype, everything around the window (size bar, notes, the seam, the
     self-check panel) is hidden, the FX page's MOCK routing graph is not built (the demo's rack is serial), and
     the self-checks are off (they probe the stub's state with test edits, which would reach the audio);
  4. the demo: the wavetable engine, the FX chain, the modules' WebAssembly (base64), Sluice's engine and presets
     (build-time only, never committed: Sluice D-094), the About text and demo-host.js, after the shell's script.
Then every <script src> and stylesheet is put inline, as tools/gui3_inline.py does for the plug-in's web view.
"""
import base64
import os
import json
import re
from pathlib import Path

HERE = Path(__file__).resolve().parent
DESIGN = HERE.parent

CSS = """
.col > :not(#win):not(#bar):not(.dm-dock) { display: none !important; }   /* the lab chrome around the window */
.dm-screen { display: block; flex: 0 0 100%; width: 100%; height: auto !important; min-height: 24px !important; padding: 0 !important; margin: 0 0 6px; overflow: hidden; }   /* GUI-78 A3: a full row of the Face tier */
.dm-ring { display: flex; flex-direction: column; gap: 4px; margin: 6px 0; }   /* GUI-78 A5: each Osc page's phase ring and corner tables */
.dm-ring > canvas { width: 100%; max-width: 320px; aspect-ratio: 1; align-self: center; border: 1px solid var(--hint); border-radius: 4px; }
#page-fx .pv-secs { grid-template-columns: minmax(0, 1fr) !important; }   /* GUI-78 A5 (the human: "set up the FX modules in one column so they can be full size") */
#page-fx .pv-secs > .hd-fold { border-style: solid; border-width: 3px 1px 1px; border-radius: 4px; padding-left: 8px; padding-right: 8px; }   /* "And they need borders": the card's own colour, as its top stripe */
#page-fx .dm-screen > canvas, #page-fx .dm-screen > iframe { max-width: 960px; margin: 0 auto; display: block; }
#page-fx .dm-screen > canvas, #page-fx .dm-screen > iframe { box-sizing: border-box; border: 2px solid var(--ink); border-radius: 6px; }   /* GUI-78 A9: plain white, like every other border */
.dm-screen > canvas { display: block; width: 100%; height: auto; image-rendering: pixelated; }
.dm-screen > .hd-hint { display: block; padding: 10px; }
.dm-dock { margin: 0 0 8px; padding: 8px 10px; border: 1px solid var(--div); border-radius: 8px; background: var(--bg); }
.dm-row { display: flex; flex-wrap: wrap; align-items: center; gap: 8px 12px; }
.dm-lab { display: inline-flex; align-items: center; gap: 6px; font: 600 12px/1.2 var(--font-sans); color: var(--ink); }
.dm-vknob { --u: .9; width: 26px; height: 26px; border-radius: 50%; cursor: ns-resize; touch-action: none; background: radial-gradient(circle, var(--bg) 54%, transparent 56%), conic-gradient(from -135deg, var(--ink) calc(var(--u) * 270deg), var(--div) 0 270deg, transparent 0); }   /* GUI-78 A13 */
.dm-vol b { min-width: 6ch; font: 600 11px var(--font-mono, monospace); }
.dm-send { margin-left: auto; padding: 1px 8px; font-size: 11px; }   /* GUI-78 A12 */
.dm-gainrow { margin: 4px 0 0; display: flex; gap: 8px; align-items: baseline; flex-wrap: wrap; }   /* GUI-88 */
.dm-gain { font: 12px/1.5 var(--font-mono); color: var(--ink); }
.dm-all { margin-left: 6px; padding: 1px 8px; font-size: 11px; letter-spacing: .06em; }   /* GUI-81: Edit All */
.dm-all.dm-all-on { background: var(--accent); color: var(--bg); border-color: var(--accent); }
.dm-all.dm-all-held { outline: 1px dashed var(--accent); outline-offset: 1px; }
/* above the cell's top-left corner, never on the face: a press on the face must stay a drag (the utility knob puts its face at the right) */
.dm-kall { position: absolute; top: -12px; left: 0; z-index: 3; padding: 0 3px; font: 600 9px/12px var(--font-mono); letter-spacing: .04em;
  color: var(--ink); background: var(--panel, var(--bg)); border: 1px solid var(--line, currentColor); border-radius: 3px; cursor: pointer; opacity: 0; }
[data-key]:hover > .dm-kall, .dm-kall:focus-visible { opacity: .9; }
.dm-smenu { position: fixed; z-index: 60; display: flex; flex-direction: column; min-width: 160px; padding: 4px; background: var(--panel); border: 1px solid var(--hint); border-radius: 6px; box-shadow: 0 8px 24px rgba(0,0,0,.45); }
.dm-smenu button { text-align: left; padding: 5px 8px; background: none; border: 0; color: var(--ink); font: 12px var(--font-sans); cursor: pointer; border-radius: 4px; }
.dm-smenu button:hover, .dm-smenu button:focus-visible { background: var(--div); outline: none; }
/* GUI-95: Make blendable, the button under the corners and its review sheet */
.dm-mb { margin-left: 6px; padding: 1px 8px; font-size: 11px; letter-spacing: .04em; }
.mb-sheet { position: fixed; inset: 0; z-index: 70; display: flex; align-items: center; justify-content: center; background: rgba(0,0,0,.45); }
.mb-card { width: min(720px, 94vw); max-height: 86vh; display: flex; flex-direction: column; background: var(--panel); color: var(--ink); border: 1px solid var(--hint); border-radius: 10px; box-shadow: 0 16px 48px rgba(0,0,0,.5); font: 13px/1.4 var(--font-sans); }
.mb-hd { display: grid; grid-template-columns: 1fr auto; gap: 2px 12px; padding: 12px 14px 8px; border-bottom: 1px solid var(--div); }
.mb-hd b { font-size: 15px; } .mb-hd span { grid-column: 1; color: var(--t2); font-size: 12px; } .mb-x { grid-row: 1 / 3; grid-column: 2; align-self: start; }
.mb-card section { padding: 8px 14px; border-bottom: 1px solid var(--div); overflow: auto; }
.mb-card section:nth-of-type(3) { flex: 1; min-height: 80px; }
.mb-card h4 { margin: 0 0 2px; font: 700 11px/1.4 var(--font-sans); text-transform: uppercase; letter-spacing: .05em; }
.mb-note { margin: 0 0 6px; color: var(--t2); font-size: 12px; } .mb-none { margin: 0; color: var(--hint); font-size: 12px; }
.mb-card ul { list-style: none; margin: 0; padding: 0; }
.mb-card li { display: grid; grid-template-columns: minmax(150px, 1.2fr) 1fr auto; gap: 10px; align-items: center; padding: 3px 0; border-top: 1px solid var(--div); }
.mb-card li:first-child { border-top: 0; }
.mb-c { font: 700 11px var(--font-mono); margin-right: 3px; }
.mb-on { color: var(--t2); font-size: 12px; }
.mb-st { font-size: 11px; padding: 1px 6px; border-radius: 4px; border: 1px solid var(--div); } .mb-st.ok { border-color: var(--cB, #3a3); } .mb-st.wait { color: var(--t2); }
.mb-vals i { font: 600 11px var(--font-mono); font-style: normal; margin-right: 8px; }
.mb-norm { display: flex; gap: 3px; } .mb-norm button { padding: 0 7px; font: 700 11px var(--font-mono); }
.mb-ft { display: flex; gap: 8px; align-items: center; padding: 10px 14px; } .mb-msg { flex: 1; color: var(--t2); font-size: 12px; }
.mb-apply:disabled { opacity: .45; cursor: default; }
.dm-lab select { font: 13px var(--font-sans); max-width: 260px; padding: 4px 6px; }
.dm-go { font-weight: 700; }
.dm-meter { display: inline-block; width: 120px; height: 8px; border-radius: 4px; background: var(--div); overflow: hidden; }
.dm-meter > span { display: block; height: 100%; width: 0; background: var(--lumen-meter, #00857f); transition: width .08s linear; }
.dm-meter > span.hot { background: var(--alarm, #d00); }
.dm-keys { display: flex; height: 54px; margin: 8px 0 4px; user-select: none; touch-action: none; }
.dm-key { flex: 1 1 0; position: relative; border: 1px solid var(--div); border-radius: 0 0 4px 4px; background: #fbfafc; padding: 0; cursor: pointer; }
.dm-key.blk { background: #2a2433; flex: 0 0 0; width: 0; margin: 0 -1.6%; z-index: 1; height: 62%; min-width: 3.2%; }
.dm-key.lit { background: var(--value); }
.dm-desc { margin: 4px 0 0; font: 13px/1.45 var(--font-sans); color: var(--ink); }
.dm-status { margin: 4px 0 0; }
.dm-about { margin-top: 8px; font: 13px/1.5 var(--font-sans); color: var(--ink); max-width: 980px; }
.dm-about h3 { font-size: 14px; margin: 10px 0 4px; }
.dm-about ul { margin: 2px 0 6px 18px; padding: 0; }
.dm-about code { font: 12px var(--font-mono); }
.dm-lib { position: fixed; z-index: 60; width: 300px; max-height: 360px; display: flex; flex-direction: column; gap: 6px; padding: 8px; background: var(--panel); color: var(--ink); border: 1px solid var(--ink); border-radius: 6px; box-shadow: 0 6px 24px rgba(0,0,0,.35); font: 12px/1.35 var(--font-sans) }
.dm-lib-h { margin: 0; } .dm-lib-h span { color: var(--hint); font-size: 11px; margin-left: 4px }
.dm-lib-q { font: inherit; padding: 3px 6px; border: 1px solid var(--div); border-radius: 4px; background: var(--well); color: var(--ink) }
.dm-lib-list { overflow: auto; display: flex; flex-direction: column; gap: 2px }
.dm-lib-row { display: grid; grid-template-columns: 1fr repeat(4, 24px); gap: 3px; align-items: center }
.dm-lib-row span { white-space: nowrap; overflow: hidden; text-overflow: ellipsis }
.dm-lib-row button { font: 600 11px var(--font-mono); padding: 2px 0; border: 1px solid var(--div); border-radius: 3px; background: var(--well); color: var(--ink); cursor: pointer }
.dm-lib-row button:hover, .dm-lib-row button:focus-visible { border-color: var(--ink) }
#cornersHost .cname { cursor: pointer } #cornersHost .cname:hover { text-decoration: underline }
"""

PATCHES = [
    # GUI-90: Randomize skips the rows the demo names (the Arp's switches and Latch, demo-host.js GUI3_RAND_SKIP)
    ("  const usable = r => !r.reserved && r.class !== 'D' && !RAND_EXEMPT.concat(RAND_NEVER).includes(r.key.split('.').pop());",
     "  const usable = r => !r.reserved && r.class !== 'D' && !RAND_EXEMPT.concat(RAND_NEVER).includes(r.key.split('.').pop()) && !(window.GUI3_RAND_SKIP && GUI3_RAND_SKIP(r));"),
    ('<script src="gui3/shell-data.js"></script>', '<script src="demo/build/demo-data.js"></script>'),
    ("} else if (v.kind === 'osc') {",
     "} else if (v.kind === 'wt') {\n      if (window.GUI3_DEMO) window.GUI3_DEMO.drawWt(main, v, pid, big);   // GUI-78: the job demo's wavetable\n    } else if (v.kind === 'osc') {"),
    ("if (sig === last && v.kind !== 'noise') return;", "if (sig === last && v.kind !== 'noise' && v.kind !== 'wt') return;"),
    ("dev = DEV.create(DATA, transport, { seed: SEED, adopt: !!BRIDGE });",
     "dev = DEV.create(DATA, transport, { seed: SEED, adopt: !!BRIDGE });\nwindow.GUI3_DEMO_HOOK = { dev, selectPage: id => selectPage(id),   // GUI-78: the job demo's host reads the device\n"
     "  pinned: () => S.pinned, locks: () => S.locks, fxModel: () => fxModel };   // GUI-78 A5: the routing model, for the rack"),
    # GUI-78 A5 (the human: "add the routing diagrams"): the FX routing graph is drawn and PLAYS: the rack follows its
    # module wires as heard (fx-chain.js setGraph, demo-host.js routeGraph). Its modules are the demo's nine slots, and
    # Loops are refused by the board (GUI-80) and by the matrix it opens (prevent on), so no back edge is heard (a test loop through Weir and Echo grew to +52 dBFS).
    ("  pg.groups.forEach(g => { const k = (g.screen || '').toLowerCase(); if (k && !seen.has(k) && order.includes(k)) { seen.add(k); modules.push({ id: k, name: g.screen, short: g.screen.slice(0, 4), style: k }); } });",
     "  const SHORT = { shriek: 'Shri', mangle: 'Mang', drive: 'Drv', filter: 'Weir', eq: 'EQ', comp: 'Bulw', echo: 'Echo', sluice: 'Slui', scape: 'Scap' };\n  const STY = { shriek: 'shriek', mangle: 'drive', drive: 'drive', filter: 'filter', eq: 'eq', comp: 'bulwark', echo: 'echo', sluice: 'sluice', scape: 'scape' };   // GUI-78 A5: the demo's slots\n"
     "  pg.groups.forEach(g => { const k = g.glass ? g.id.split('/')[1] : ''; if (k && STY[k] && !seen.has(k)) { seen.add(k); modules.push({ id: k, name: g.title, short: SHORT[k], style: STY[k] }); } });"),
    # GUI-80 (the human, 2026-12-10: "the new FX routing is pretty much ready to wire in and test out"): the card mounts the FX board
    # (demo/fx-board.js) over the same live model, in place of GUI 3's ladder. The pad and the law are the demo's morph; the board
    # refuses loops itself (a cross-corner loop flips with the quantum pick, GUI-80 A2), so Prevent feedback has nothing left to hold.
    ('fxRouting = H.FxRouting(host, { model, weights: () => dev.morph().weights, prevent: () => false, keys: () => S.keys, start: w.indexOf(Math.max(...w)), onChange: l => S.say(l), say: t => S.say(t) });',
     "fxRouting = window.HordeFxBoard.mount(host, { model, pad: () => ({ weights: dev.morph().weights, quantum: !!(window.GUI3_DEMO && window.GUI3_DEMO.quantum()) }), keys: () => S.keys, onChange: l => S.say(l), say: t => S.say(t) });"),
    ("const c = card('FX routing', 'MOCK', [host,", "const c = card('FX routing', 'PLAYS', [host,"),
    ('One graph from the sources to Out: each source and filter can go to either filter, any module or Out. Left of the dashed line runs per voice, right of it on the voices summed, and nothing crosses it backwards; the filters go in either order, never both at one corner. Each corner is its own set of wires, each with its own level; Heard is what the pad makes of the four. Forward wires run above the boxes; wires back among the modules run below, one sample late. Drag from a box onto another to make a wire at 100 %; drag a level up or down in either view, and to 0 to remove it; double-click a cell for 100 %. The source and filter wires are MOCK: drawn, not live until measured (ADR-414). Filters 1 and 2 are Weir, and Sluice has no manifest yet.',
     "The routing is a board. Drag a module from the bank onto it, then from a box’s right-hand port onto another box to make a wire at 100 % on the corner shown; "
     "drag a wire up or down to set its level (0 removes it), and drag a module back to the bank to remove it. A wire that would close a loop is refused, and a box always keeps a way out. "
     "Blend fades wires and slides modules with the pad; Quantum picks one corner’s whole routing. A grey module has no heard wire reaching it where you are. "
     "In this demo the voices (both oscillators, the sub, the noise and Weir’s filter) are one signal, so a module that any source or filter box feeds hears the voices at the highest of those levels."),
    # GUI-81: Edit All. The shell's write funnel asks the demo's window.GUI3_EDIT_ALL (demo-host.js) first: while ALL is on
    # (the chip latched, or ⌘ / Ctrl held) a write to a row with corners lands on every unlocked corner as one value,
    # and S.writable lets the edit through unless all four corners are locked (rule 4: skip a locked corner, name it).
    ("  return dev.set(row.key, v, { corner });\n}",
     "  return (window.GUI3_EDIT_ALL && GUI3_EDIT_ALL.on(row)) ? GUI3_EDIT_ALL.write(row, v) : dev.set(row.key, v, { corner });   // GUI-81\n}"),
    ("  if (dev.set(row.key, v, { corner: ai, label: path + ' → ' + optLabel(row, v) }) !== null) S.say(path + ' → ' + optLabel(row, v));",
     "  if (((window.GUI3_EDIT_ALL && GUI3_EDIT_ALL.on(row)) ? GUI3_EDIT_ALL.write(row, v) : dev.set(row.key, v, { corner: ai, label: path + ' → ' + optLabel(row, v) })) !== null) S.say(path + ' → ' + optLabel(row, v));   // GUI-81"),
    ("S.writable = function (p, i) { const m = dev.morph();\n",
     "S.writable = function (p, i) { const m = dev.morph();\n  if (window.GUI3_EDIT_ALL && ROW[p.key] && GUI3_EDIT_ALL.on(ROW[p.key])) { if (GUI3_EDIT_ALL.writable()) return true; this.say('Every corner is locked'); return false; }   // GUI-81\n"),
    ("if (!(m.on && S.locks[ai]) && dev.set(r.key, r.default_v, { corner: ai, label: 'Reset ' + r.label }) !== null)",
     "if ((window.GUI3_EDIT_ALL && GUI3_EDIT_ALL.on(r)) ? GUI3_EDIT_ALL.write(r, r.default_v) !== null : !(m.on && S.locks[ai]) && dev.set(r.key, r.default_v, { corner: ai, label: 'Reset ' + r.label }) !== null)"),
    ("      modeHost,\n      ctl && ctl.live",
     "      window.GUI3_EDIT_ALL && r.class !== 'D' && dev.mode(key) !== 'exempt' ? item('Set all corners to this value', () => GUI3_EDIT_ALL.collapseHeard(key)) : null,   // GUI-81\n      modeHost,\n      ctl && ctl.live"),
    # GUI-86: the demo mounts GUI 3's own wavetable viewer and corner tables (GUI-84) on its Osc pages and binds them to the
    # engine (demo-host.js); GUI 3 builds them only for its own SCALPEL-era pictures, so the demo asks for them by page.
    ("window.GUI3_WT = {\n  bound: null,", "window.GUI3_WT = {\n  bound: null,\n  mount: (src, pid) => wtPictures(src, pid),   // GUI-86: the job demo mounts the viewer on its own Osc pages"),
    # the wavetable picture is drawn from the engine's own tables, so its caption says so (the shell's SAMPLE caption
    # is true of its other pictures)
    ("wrap.append(h('span', { class: 'hd-hint vz-cap', text: big ? 'SAMPLE, not the engine’s output'",
     "wrap.append(h('span', { class: 'hd-hint vz-cap', text: v.kind === 'wt' ? 'The tables the engine reads, blended as the morph blends them' : big ? 'SAMPLE, not the engine’s output'"),
    # GUI-78 A1: who moves the morph position. The shell's rule (device follows the pad, the pad follows only a hosted
    # device) fought the demo, which moves the device every tick with the preset's LFOs: the render loop put it back on the
    # pad ~33 times a second, so the resolved values flipped between the two positions. In the demo the pad follows the
    # device unless the pad itself moved since the last frame (your drag), and then the device follows the pad.
    ("let devSeen = null;", "let devSeen = null, padSeen = null;"),
    ("  if (dev.hosted() && m.on && devSeen && (m.x !== devSeen.x || m.y !== devSeen.y)) { S.pad.x = m.x; S.pad.y = m.y; }",
     "  const padMoved = !!padSeen && (S.pad.x !== padSeen.x || S.pad.y !== padSeen.y);\n"
     "  if ((dev.hosted() || (window.GUI3_DEMO_HOOK && !padMoved)) && m.on && devSeen && (m.x !== devSeen.x || m.y !== devSeen.y)) { S.pad.x = m.x; S.pad.y = m.y; }"),
    ("  devSeen = { x: dev.morph().x, y: dev.morph().y };",
     "  devSeen = { x: dev.morph().x, y: dev.morph().y }; padSeen = { x: S.pad.x, y: S.pad.y };"),
    # GUI-78 A3: a module card asks the screens runtime (screens/host.js) for the module's own screen before drawing the
    # shell's placeholder. The demo's FX groups carry `glass` (the module's name), not `screen`: `screen` also makes
    # Random levels and routing entries (gui3.html), which the demo leaves as they were.
    ("  } else if (g.screen) {\n    // A module card (the FX page) carries an inset where the module's own screen will go: a labelled placeholder (ADR-235).\n    picture = h('div', { class: 'viz', role: 'img', 'aria-label': g.screen + ' screen placeholder' }, h('span', { class: 'hd-hint', text: g.screen + '’s own screen goes here (placeholder)' }));",
     "  } else if (g.screen || g.glass) {\n    // A module card (the FX page) carries an inset where the module's own screen will go: a labelled placeholder (ADR-235).\n    picture = (window.HORDE_SCREENS && HORDE_SCREENS.box(g.glass || g.screen, g.id)) || h('div', { class: 'viz', role: 'img', 'aria-label': g.screen + ' screen placeholder' }, h('span', { class: 'hd-hint', text: g.screen + '’s own screen goes here (placeholder)' }));"),
    ("    const screen = g.screen ? h('div', { class: 'viz', role: 'img', 'aria-label': g.screen + ' screen placeholder' },\n      h('span', { class: 'hd-hint', text: g.screen + '’s own screen goes here (placeholder)' })) : null;",
     "    const screen = (g.screen || g.glass) ? ((window.HORDE_SCREENS && HORDE_SCREENS.box(g.glass || g.screen, g.id)) || h('div', { class: 'viz', role: 'img', 'aria-label': g.screen + ' screen placeholder' },\n      h('span', { class: 'hd-hint', text: g.screen + '’s own screen goes here (placeholder)' }))) : null;"),
    # GUI-78 A3: a folded section (the demo's FX cards) has no picture slot, so the module's screen leads its Face tier
    ("faceItems = [].concat(power && !inTitle ? [mk(power)] : [],", "faceItems = [].concat(g.glass && picture ? [picture] : [], power && !inTitle ? [mk(power)] : [],"),
    ("horde · GUI 3 shell", "horde"),
    ("NO AUDIO · B584", "PROTOTYPE · WORKING NAMES"),
    ('aria-label="horde window (no audio engine)"', 'aria-label="horde window"'),
    ('<script src="arp-face/bundle.js"></script>', '<script>window.GUI3_NOCHECKS = true;</script>\n<script src="arp-face/bundle.js"></script>'),
    ("</head>", "<style>" + CSS + "</style>\n</head>"),
]


def about(revs):
    mods = [("Shriek", "saturator", "Maw"), ("Mangle", "bit crusher", "Mangle"), ("Kiln Drive", "drive", "Kiln"),
            ("Weir", "filter", "Weir"), ("Kiln EQ", "EQ", "Kiln"), ("Bulwark", "compressor", "Bulwark"),
            ("Echo", "delay", "Echo"), ("Sluice", "FX network", "Sluice"), ("Scape", "reverb", "Scape")]
    li = "".join(f"<li><b>{n}</b>, {k} <span class=hd-hint>(build {revs.get(r, '?')})</span></li>" for n, k, r in mods)
    return f"""
<h3>What this is</h3>
<p>A working browser prototype of <b>horde</b>, a synthesizer in development: the real interface (GUI 3) driving a
wavetable synth engine, an arpeggiator and a rack of nine effect slots. Names are working names. The controls on the
Main, Osc, Sub, Noise, Mix, Filters, Mod, FX, Arp and Random pages reach the sound; a part marked MOCK is the
interface's own picture, not yet fed by the engine. The Ledger page is left out rather than drawn dead.</p>
<h3>The sound</h3>
<ul><li><b>Two wavetable oscillators</b>, each a swarm of up to nine detuned members reading 16-frame tables of
1,024 harmonics, with sync, warp and FM/PM, through a per-voice filter (Weir's SVF 12, its C++ compiled to
WebAssembly). Each Osc page has a <b>phase ring</b>: the swarm of the note you hold, drawn from the engine, where
dragging across sets Detune and up sets Coupling; under it, the table each corner reads, A to D.</li>
<li><b>A sub oscillator and a noise source</b> per voice (seven sub shapes, four noise types, four colours), mixed on
the Mix page with the oscillators.</li>
<li><b>The morph.</b> Every setting has a value in each of four corners, and the pad blends them; each corner has its
own table, and the tables blend spectrally. Some presets move the pad by themselves with an LFO.</li>
<li><b>The FX rack</b>, in playing order, each module running its own reference DSP (C++ compiled to WebAssembly;
Sluice's in JavaScript):<ul>{li}</ul>
The <b>FX routing</b> board at the top of the FX page plays: drag modules from the bank onto it and wire them in any
order or in parallel (a wire that would close a loop is refused), each wire with its own level at each corner. Blend fades
the wires with the pad; Quantum picks one corner's whole routing.
Six of them show <b>their own screens</b> on the FX page, drawn by each module's own screen code and fed by the
demo's values and the signal it is processing: Shriek, Mangle, Weir, Bulwark, Sluice and Scape. Echo and Kiln have not
drawn theirs yet. What a screen cannot get from the demo is drawn idle and labelled.</li>
<li><b>The Arp</b>, its own core from its lab: switch Arp module on (Arp page) and hold a chord.</li>
<li><b>A safety limiter</b> at the very end, at -1 dBFS; the meter turns hot and the status line says so whenever it
acts.</li></ul>
<h3>Playing it</h3>
<p>Start audio, then use the on-screen keys, switch <b>Play keys</b> on to play from the computer keyboard (A to the
apostrophe, Z and X for the octave), or press <b>MIDI</b>. Turn FX slots on from the FX page. Random draws a new patch at
a click. Undo and Redo cover every edit, and History shows them as a tree.</p>
<h3>Prototype limits</h3>
<ul><li>The browser engine runs the wavetable lab's code, a sketch of the spec; the plug-in's engine is C++.</li>
<li>The Ledger page, the blade (SCALPEL) controls and some sub and noise settings (sub tone and drive, noise
resonator) are not in this prototype. The voices reach the FX graph as one signal: the oscillator, sub, noise and
filter boxes are drawn, not separately routed.</li>
<li>The Arp's notes are timed from the page, so they can drift by a few milliseconds when the browser is busy.</li>
<li>Only one table per corner, from the factory set; the table editor and import are not here yet.</li>
<li>The modules' screens are their designers' current drafts.</li></ul>
<h3>Editing with the morph on</h3>
<p>A knob, the phase ring or a screen edits the corner that owns the setting: the one whose colour dominates the
knob. To move what you hear further, go to that corner or add a node on the Morph page. To shape a particular corner,
pin it (its chip on the pad) and edit.</p>"""



def assemble(out, revs):
    page = (DESIGN / "gui3.html").read_text(encoding="utf-8")
    for old, new in PATCHES:
        n = page.count(old)
        if n != 1:
            raise SystemExit(f"page.py: the shell changed: {old[:60]!r} appears {n} times (expected once)")
        page = page.replace(old, new)

    wasm = {p.stem: base64.b64encode(p.read_bytes()).decode() for p in sorted((out / "wasm").glob("*.wasm"))}
    data = ("window.HORDE_DEMO_WASM = " + json.dumps(wasm) + ";\n"
            "window.HORDE_SLUICE_SRC = " + json.dumps((out / "sluice-engine.js").read_text()) + ";\n"
            "window.HORDE_SLUICE_PRESETS = " + (out / "sluice-presets.json").read_text() + ";\n"
            "window.HORDE_DEMO_ABOUT = " + json.dumps(about(revs)) + ";\n"
            # GUI-80: Sluice's own title still (assets/fx-logos/sluice.png) as a data URL, since the page is one file; the board's node face wears it
            "window.HORDE_FX_LOGOS = " + json.dumps({"sluice": "data:image/png;base64," + base64.b64encode((DESIGN / "assets/fx-logos/sluice.png").read_bytes()).decode()}) + ";\n")
    (out / "demo-blobs.js").write_text(data)
    tail = "\n".join(f'<script src="{s}"></script>' for s in
                     ["demo/fx-chain.js", "demo/fx-board.js", "demo/build/demo-blobs.js", "demo/build/wt-engine.js", "demo/build/arp-engine.js",
                      "demo/demo-host.js"])
    # GUI-78 A3: the screens runtime and each module's screen (as its screens/<module>_build.py left it; a missing one keeps
    # the shell's placeholder) load BEFORE the shell's own script, which builds the FX cards as it starts
    early = "\n".join(f'<script src="{s}"></script>' for s in
                      ["demo/screens/host.js"] + [f"demo/build/screens/{p.name}" for p in sorted((out / "screens").glob("*.js"))])
    anchor = '<script src="gui3/shell-logic.js"></script>'
    if page.count(anchor) != 1:
        raise SystemExit("page.py: the shell changed: shell-logic.js is not loaded exactly once")
    page = page.replace(anchor, early + "\n" + anchor)
    page = page.replace("</body></html>", tail + "\n</body></html>")
    page, n = re.subn(r"<title>.*?</title>", "<title>horde — browser prototype</title>\n<meta name=\"claude:search\" content=\""
                      "A working browser prototype of a wavetable synthesizer with a morph pad and a rack of effects. Play it "
                      "with the on-screen keys, the computer keyboard or MIDI, load presets and turn effects on.\">", page, count=1)
    if n != 1:
        raise SystemExit("page.py: the shell has no <title>")

    def css(m):
        return "<style>\n" + (DESIGN / m.group(1)).read_text(encoding="utf-8") + "\n</style>"   # the fonts' @import stays: the artifact allows Google Fonts

    def js(m):
        f = m.group(1)   # demo/build/<name> is the build's output, which lives outside the tree (build.py: OUT)
        path = out / f[len("demo/build/"):] if f.startswith("demo/build/") else DESIGN / f
        src = path.read_text(encoding="utf-8")
        return "<script>\n" + src.replace("</script", "<\\/script") + "\n</script>"

    page = re.sub(r'<link rel="stylesheet" href="([^"]+)">', css, page)
    page = re.sub(r'<script src="([^"]+)"></script>', js, page)
    left = re.findall(r'<link[^>]+href=|<script[^>]+src=', page)
    if left:
        raise SystemExit("page.py: references left after inlining: " + ", ".join(left[:4]))
    # HORDE_DEMO_PAGE names another output file, so a screen's builder can assemble its own copy without racing others
    (out / os.environ.get("HORDE_DEMO_PAGE", "horde-demo.html")).write_text(page, encoding="utf-8")
    return len(page.encode("utf-8"))
