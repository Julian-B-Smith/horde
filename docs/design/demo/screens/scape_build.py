#!/usr/bin/env python3
"""Build <out>/screens/Scape.js: Scape's own CAD glass (glass/scape-glass.html) plus the demo adapter (scape.js), one IIFE.

Usage: python3 scape_build.py <OUT>     reads <OUT>/src/Scape/{glass,core}/..., writes <OUT>/screens/Scape.js

CHOICE: ADAPT THE PAGE'S SCRIPT, not extract a renderer. Scape's glass is one 1260-line page whose drawing code
(GLASS-BEGIN..GLASS-END), stroke font, schemes, input handlers and tap analysis share module state (`values`, `lastWrite`,
`clock`, `TAP`, `pageIx`...) with no renderer boundary to cut along; extracting would mean re-inventing that boundary and
copying state around it. So this script lifts the page's own segments VERBATIM, by marker, and applies a short list of
asserted replacements (PATCHES below); anything the demo cannot feed, or the page does through a network, a worklet or
its chassis DOM, is replaced by scape.js. Each patch must match exactly once, so a changed glass fails the build loudly.

WHAT COMES FROM WHERE
  lifted unchanged : the model (norm, denorm, fmt, hidden), the tap state, FONT, SCHEMES, the whole glass block, onMeters,
                     the pointer/wheel input handlers (wrapped in wireInput so they run when the card mounts)
  inlined data     : glass/glass.json (with every row's `marks` off, see below) and core/manifest.lock.json, which is the
                     file the lab server's /manifest serves (scape_render --manifest, minus memory_bytes)
  dropped          : the engine start, wasm, worklet and sources, the chassis knobs, the DOM list, the lab (logo gallery,
                     A/B pickers), the keyboard-mode switch, the page's own init
  rate-limited     : the head's logotype (80 % of a frame's cost) is redrawn 12 times a second and blitted between (logoCached)
  seeded           : Math.random (a ripple's birth time) and crypto.getRandomValues (the logos' generation seeds)
                     become mulberry32 streams seeded from the module name, so the demo is deterministic
  `marks` off      : the corner balloons and phantom modulation limits are MOCK in the page itself (glass.json `marks.mock`:
                     "the live bench has no corners"); the demo has no corners or modulation into Scape, so they are not drawn
Deterministic: files read in a fixed order, no clock, no paths in the output."""
import json, sys
from pathlib import Path

if len(sys.argv) != 2:
    sys.exit(__doc__)
out = Path(sys.argv[1])
src = out / 'src' / 'Scape'
here = Path(__file__).resolve().parent

html = (src / 'glass' / 'scape-glass.html').read_text()
a, b = html.index('<script type="module">') + len('<script type="module">'), html.index('</script>', html.index('<script type="module">'))
js = html[a:b]


def between(start, end, inclusive_end=False):
    i = js.index(start)
    j = js.index(end, i + len(start))
    if js.count(start) != 1:
        sys.exit(f'marker not unique: {start!r}')
    return js[i:j + (len(end) if inclusive_end else 0)]


def patch(text, old, new, count=1):
    if text.count(old) != count:
        sys.exit(f'glass changed: expected {count} of {old!r}, found {text.count(old)}')
    return text.replace(old, new)


model = between('let G, M, byAddr,', '// THE WRITERS: one per manifest key')
model = patch(model, 'let G, M, byAddr,', 'let byAddr,')

tapstate = between('const TAP = {', 'function readTap()')
onmeters = between('function onMeters(m) {', '// THE ONSET:')
glass_head = between('const FONT = ', 'const cv = $("#glass")')   # FONT, SCHEMES, inks, MOCK, the UI-state line
glass = between('/*GLASS-BEGIN*/', '/*GLASS-END*/', True)
inputs = between('const U = e =>', '// ---------------------------------------------------------------- THE CHASSIS KNOBS')

PATCHES = [
    # determinism: a ripple's birth time
    ('q.born = clock - Math.random() *', 'q.born = clock - rand() *'),
    # the logotype (the rain of ripples) is ~80 % of a frame's cost: it is drawn into an offscreen canvas at LOGO_FPS and blitted
    ('logo(logoKind, t, 3, 3);', 'logoCached(t);'),
    # the demo has no PING (the engine's measurement action): its soft key says so, and the picture says what is missing
    ('drawing: ["MENU", "< PAGE", "PAGE >", "PING"]', 'drawing: ["MENU", "< PAGE", "PAGE >", "PING OFF"]'),
    ('big ? "PING FOR AN ONSET" : "PING"', 'big ? "ONSET: NOT IN THE DEMO" : "NO ONSET"'),
    ('big ? "PING FOR A TAIL" : "PING"', 'big ? "RELEASE A NOTE FOR A TAIL" : "TAIL"'),
    ('"ENGINE OFF: NO METER FEED"', '"NO METER FEED: START AUDIO"'),
    ('(engine ? "READY" : "ENGINE OFF")', '(engine ? "READY" : "NO AUDIO")'),
    # the demo's tap is mono: the image-by-octave panel has nothing to measure, so it says so instead of drawing a mono point
    ('const rel = TAP.bLev[q] - topLev; if (!TAP.live || rel < -60) continue;',
     'if (!STEREO_TAP) { if (q === 0 && (big || h > 9)) txt(big ? "NO STEREO TAP IN THE DEMO" : "MONO TAP", (lx + x1) / 2, (y0 + y1) / 2, big ? 1.5 : 1.2, I.grid, "c"); continue; } '
     'const rel = TAP.bLev[q] - topLev; if (!TAP.live || rel < -60) continue;'),
]
for old, new in PATCHES:
    glass = patch(glass, old, new)

# the input handlers: every cv.addEventListener goes through `listen`, which closes a value gesture (one undo step) after any
# event that does not leave a drag open
inputs = patch(inputs, 'cv.addEventListener(', 'listen(', count=inputs.count('cv.addEventListener('))
inputs = patch(inputs, 'let drag = null;', 'let drag = null;\nlisten("pointercancel", () => { drag = null; });')
wire = ("function wireInput() {\n"
        "const listen = (type, fn, o) => cv.addEventListener(type, e => { fn(e); dirty = true; if (!drag) endGesture(); }, o);\n"
        + inputs + "\n}\n")
for bad in ('$(', 'status(', 'engine.port', 'startEngine', 'fetch('):
    for name, text in (('glass', glass), ('wire', wire), ('model', model), ('onmeters', onmeters), ('tapstate', tapstate), ('head', glass_head)):
        if bad in text:
            sys.exit(f'{name}: still uses {bad!r}')

gj = json.loads((src / 'glass' / 'glass.json').read_text())
for p in gj['pages']:
    for r in p.get('rows', []):
        r['marks'] = False
manifest = json.loads((src / 'core' / 'manifest.lock.json').read_text())
compact = lambda o: json.dumps(o, separators=(',', ':'), sort_keys=True)

name = 'Scape'
seed = 2166136261   # FNV-1a of the module name: the seed of every stream here
for ch in name.encode():
    seed = ((seed ^ ch) * 16777619) & 0xFFFFFFFF

parts = ["/* Scape's own glass (OUT/src/Scape/glass/scape-glass.html, revision 2) and the demo adapter, one IIFE. Built by screens/scape_build.py. */",
         "(function () {", "'use strict';",
         f"const SEED = {seed};",
         "const G = " + compact(gj) + ";",
         "const M = " + compact({'params': manifest['params']}) + ";",
         "/* ---- the page's model and tap state (Scape, unchanged but for the patches in scape_build.py) ---- */",
         model, tapstate, onmeters,
         "/* ---- the page's stroke font, schemes and glass (Scape, patched where scape_build.py says) ---- */",
         glass_head, glass,
         "/* ---- the page's pointer and wheel handlers, run at mount ---- */",
         wire,
         "/* ---- the demo adapter (screens/scape.js) ---- */",
         (here / 'scape.js').read_text(),
         "})();"]
dest = out / 'screens'
dest.mkdir(parents=True, exist_ok=True)
(dest / 'Scape.js').write_text("\n".join(parts) + "\n")
