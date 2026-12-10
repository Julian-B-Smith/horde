#!/usr/bin/env python3
"""Build <out>/screens/Weir.js: Weir's own Teletext glass (docs/glass) plus the demo adapter (weir.js), in one IIFE.

Usage: python3 weir_build.py <OUT>     reads <OUT>/src/Weir/docs/{glass,fx}/..., writes <OUT>/screens/Weir.js

WHAT IS TRANSFORMED, and nothing else: glass.js, face.js and curve.js lose their ES `import`/`export` (the module
bodies are concatenated, so the names resolve inside the one IIFE), and the four JSON files page.js would fetch are
inlined as constants. page.js itself (the stand-in chassis, the network read of the wasm, the MOCK modulation) is NOT
inlined: weir.js is the demo's replacement for it. None of the three renderer files calls Math.random.
Deterministic: no clock, no paths in the output, files read in a fixed order."""
import re, sys, json
from pathlib import Path

if len(sys.argv) != 2:
    sys.exit(__doc__)
out = Path(sys.argv[1])
glass, fx = out / 'src' / 'Weir' / 'docs' / 'glass', out / 'src' / 'Weir' / 'docs' / 'fx'
here = Path(__file__).resolve().parent


def strip_es(src, name):
    # `import ... from '...';` (single line in all three files) goes; `export ` is dropped from declarations.
    src = re.sub(r"^import\b[^\n]*\n", '', src, flags=re.M)
    src = re.sub(r"^export (?=(const|function|class|let)\b)", '', src, flags=re.M)
    if re.search(r"^(import|export)\b", src, flags=re.M):
        sys.exit(f'{name}: an import/export form this build does not strip')
    if 'Math.random' in src:
        sys.exit(f'{name}: Math.random needs a seeded replacement')
    return src


def compact(path):
    return json.dumps(json.loads(path.read_text()), separators=(',', ':'), sort_keys=True)


parts = ["/* Weir's own glass (OUT/src/Weir/docs/glass: glass.js, face.js, curve.js) and the demo adapter, one IIFE. Built by screens/weir_build.py. */",
         "(function () {", "'use strict';",
         "const MANIFEST = " + compact(fx / 'manifest-fxfilter.json') + ";",
         "const LIVE_WHEN = " + compact(glass / 'live-when.json') + ";",
         "const WRITERS = " + compact(glass / 'writers.json') + ";",
         "const TELETEXT = " + compact(glass / 'teletext.json') + ";"]
for f in ('glass.js', 'face.js', 'curve.js'):
    parts.append(f"/* ---- {f} (Weir, unchanged but for import/export) ---- */")
    parts.append(strip_es((glass / f).read_text(), f))
parts.append("/* ---- the demo adapter (screens/weir.js) ---- */")
parts.append((here / 'weir.js').read_text())
parts.append("})();")
dest = out / 'screens'
dest.mkdir(parents=True, exist_ok=True)
(dest / 'Weir.js').write_text("\n".join(parts) + "\n")
