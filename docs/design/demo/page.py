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
.dm-screen > canvas { display: block; width: 100%; height: auto; image-rendering: pixelated; }
.dm-screen > .hd-hint { display: block; padding: 10px; }
.dm-dock { margin: 0 0 8px; padding: 8px 10px; border: 1px solid var(--div); border-radius: 8px; background: var(--bg); }
.dm-row { display: flex; flex-wrap: wrap; align-items: center; gap: 8px 12px; }
.dm-lab { display: inline-flex; align-items: center; gap: 6px; font: 600 12px/1.2 var(--font-sans); color: var(--ink); }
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
"""

PATCHES = [
    ('<script src="gui3/shell-data.js"></script>', '<script src="demo/build/demo-data.js"></script>'),
    ("} else if (v.kind === 'osc') {",
     "} else if (v.kind === 'wt') {\n      if (window.GUI3_DEMO) window.GUI3_DEMO.drawWt(main, v, pid, big);   // GUI-78: the job demo's wavetable\n    } else if (v.kind === 'osc') {"),
    ("if (sig === last && v.kind !== 'noise') return;", "if (sig === last && v.kind !== 'noise' && v.kind !== 'wt') return;"),
    ("dev = DEV.create(DATA, transport, { seed: SEED, adopt: !!BRIDGE });",
     "dev = DEV.create(DATA, transport, { seed: SEED, adopt: !!BRIDGE });\nwindow.GUI3_DEMO_HOOK = { dev, selectPage: id => selectPage(id),   // GUI-78: the job demo's host reads the device\n"
     "  pinned: () => S.pinned, writable: (k, i) => S.writable({ key: k, name: ROW[k] ? ROW[k].label : k, locked: false }, i) };   // GUI-78 A4"),
    ("  if (pg.id === 'fx') el.insertBefore(fxRack(pg), el.children[1] || null);",
     "  // GUI-78: the job demo plays a fixed serial rack, so the shell's MOCK routing graph (sources, two filters) is not drawn"),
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
    # GUI-78 A4 (the human: "Land where I drag"): with the morph on and no corner pinned, a control's write to a blended
    # setting moves the heard value by the control's own step (demo-host.js GUI3_DEMO_LAND); a pinned corner is edited alone
    ("  return dev.set(row.key, v, { corner });",
     "  return S.pinned === null && window.GUI3_DEMO_LAND ? GUI3_DEMO_LAND.by(row.key, v, corner, row.label) : dev.set(row.key, v, { corner });"),
    ("  if (dev.set(row.key, v, { corner: ai, label: path + ' → ' + optLabel(row, v) }) !== null) S.say",
     "  if ((S.pinned === null && window.GUI3_DEMO_LAND ? GUI3_DEMO_LAND.to(row.key, v, path + ' → ' + optLabel(row, v), ai) : dev.set(row.key, v, { corner: ai, label: path + ' → ' + optLabel(row, v) })) !== null) S.say"),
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
Main, Osc, Filters, Mod, FX, Arp and Random pages reach the sound; a part marked MOCK is the interface's own picture,
not yet fed by the engine. The Sub and Noise oscillators and the Ledger page are left out rather than drawn dead.</p>
<h3>The sound</h3>
<ul><li><b>Two wavetable oscillators</b>, each a swarm of up to nine detuned members reading 16-frame tables of
1,024 harmonics, with sync, warp and FM/PM, through a per-voice filter (Weir's SVF 12, its C++ compiled to
WebAssembly).</li>
<li><b>The morph.</b> Every setting has a value in each of four corners, and the pad blends them; each corner has its
own table, and the tables blend spectrally. Some presets move the pad by themselves with an LFO.</li>
<li><b>The FX rack</b>, in playing order, each module running its own reference DSP (C++ compiled to WebAssembly;
Sluice's in JavaScript):<ul>{li}</ul>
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
<li>The Sub and Noise oscillators, the Ledger page and the blade (SCALPEL) controls are not in this prototype.</li>
<li>The Arp's notes are timed from the page, so they can drift by a few milliseconds when the browser is busy.</li>
<li>Only one table per corner, from the factory set; the table editor and import are not here yet.</li>
<li>The modules' screens are their designers' current drafts.</li></ul>
<h3>Editing with the morph on</h3>
<p>A knob or a screen moves the value you hear by as much as you drag: all four corners move together and keep their
differences. To shape one corner on its own, pin it (its chip on the pad) and edit.</p>"""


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
            "window.HORDE_DEMO_ABOUT = " + json.dumps(about(revs)) + ";\n")
    (out / "demo-blobs.js").write_text(data)
    tail = "\n".join(f'<script src="{s}"></script>' for s in
                     ["demo/fx-chain.js", "demo/build/demo-blobs.js", "demo/build/wt-engine.js", "demo/build/arp-engine.js",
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
        return "<script>\n" + path.read_text(encoding="utf-8").replace("</script", "<\\/script") + "\n</script>"

    page = re.sub(r'<link rel="stylesheet" href="([^"]+)">', css, page)
    page = re.sub(r'<script src="([^"]+)"></script>', js, page)
    left = re.findall(r'<link[^>]+href=|<script[^>]+src=', page)
    if left:
        raise SystemExit("page.py: references left after inlining: " + ", ".join(left[:4]))
    # HORDE_DEMO_PAGE names another output file, so a screen's builder can assemble its own copy without racing others
    (out / os.environ.get("HORDE_DEMO_PAGE", "horde-demo.html")).write_text(page, encoding="utf-8")
    return len(page.encode("utf-8"))
