#!/usr/bin/env python3
"""Bulwark's screen bundle for the job demo (GUI-78 A3).

Run as `python3 bulwark_build.py <OUT>`. It reads Bulwark's own glass sources from <OUT>/src/Bulwark and writes ONE
file, <OUT>/screens/Bulwark.js: the module's renderer (docs/glass/glass-draw.js, docs/glass/logos.js) and the data
live.html is generated with (layout.json, live-when.json, the compressor face of core/manifest.lock.json, presets/bulwark-module-presets.json for the preset strip), then
screens/bulwark.js (the adapter), all inside one IIFE so names like `clamp` and `mulberry32` never reach the page's
global scope. The renderer is inlined as it is, minus its `'use strict'` line (it is a directive only at the top of a
script, and a stray statement in the middle of the IIFE would be dead text). Nothing is fetched: tools/glass_mock_sync.mjs
inlines the same JSON, and so do we. Neither source calls Math.random or a clock (they say so in their headers), so
there is nothing to seed. Deterministic: no clock, no RNG, sorted JSON separators fixed.
"""
import json
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
STRICT = re.compile(r"^'use strict';[ \t]*\n", re.M)


def main(out):
    src = Path(out) / "src" / "Bulwark"
    read = lambda p: (src / p).read_text(encoding="utf-8")
    lock = json.loads(read("core/manifest.lock.json"))
    face = next(f for f in lock["faces"] if f["face"] == "compressor")
    # [name, unit, min, max, default, law, morph, labels]: the same row glass_mock_sync.mjs builds for @@KEYS@@
    keys = {k["key"]: [k["name"], k["unit"], k["min"], k["max"], k["default"], k["law"], k["morph"], k.get("labels")]
            for k in face["keys"]}
    parts = [
        "/* Bulwark's screen for the job demo: Bulwark's own glass renderer (docs/glass/glass-draw.js, logos.js) plus the demo's adapter.",
        "   Written by screens/bulwark_build.py; do not edit. */",
        "(function () {",
        "'use strict';",
        "const KEYS = " + json.dumps(keys, separators=(",", ":")) + ";",
        "const LAYOUT = " + json.dumps(json.loads(read("docs/glass/layout.json")), separators=(",", ":")) + ";",
        "const PRESETS = " + json.dumps(json.loads(read("presets/bulwark-module-presets.json"))["presets"], separators=(",", ":")) + ";",
        "const LW = " + json.dumps(json.loads(read("docs/glass/live-when.json")), separators=(",", ":")) + ";",
        STRICT.sub("", read("docs/glass/glass-draw.js")),
        STRICT.sub("", read("docs/glass/logos.js")),
        (HERE / "bulwark.js").read_text(encoding="utf-8"),
        "})();",
        "",
    ]
    dest = Path(out) / "screens"
    dest.mkdir(parents=True, exist_ok=True)
    (dest / "Bulwark.js").write_text("\n".join(parts), encoding="utf-8")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: bulwark_build.py <out>")
    main(sys.argv[1])
