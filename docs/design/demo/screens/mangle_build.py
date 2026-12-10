#!/usr/bin/env python3
"""Build <out>/screens/Mangle.js: Mangle's own glass renderer plus the demo adapter (screens/mangle.js), in one IIFE.

Usage: python3 mangle_build.py <out>      (reads <out>/src/Mangle/docs/design/glass/*.js, writes <out>/screens/Mangle.js)

Why dsp-engine.js and the mode-*.js are here although the demo's audio is the real C++: the glass reads R.KEYS and
R.clampToSpec from the engine part, and each mode's derive() (the POINTS PER CYCLE / CLOCK / BITS readouts) from its
part. Nothing of them runs per sample; sources.js (the lab's test signals) is left out.
Each source file is an IIFE called with (globalThis); that call becomes (H), a private object, so no global is touched.
"""
import sys
from pathlib import Path

PARTS = ["crt.js", "dsp-engine.js", "mode-period-lock.js", "mode-delta-mod.js", "mode-classic-crush.js", "mangle-glass.js"]
CALL = "(typeof globalThis !== 'undefined' ? globalThis : this);"


def main(out):
    out = Path(out).expanduser()
    glass = out / "src" / "Mangle" / "docs" / "design" / "glass"
    pieces = ["/* Mangle's glass: renderer files from the Mangle repo's docs/design/glass (unchanged but for the host argument), then the demo adapter. */",
              "(function () {", "'use strict';", "const H = {};"]
    for name in PARTS:
        text = (glass / name).read_text(encoding="utf-8")
        tail = text.rstrip()
        # The call sits on the file's last line; anything else would mean the file's shape changed and this edit is blind.
        if not tail.endswith("})" + CALL):
            sys.exit(f"{name}: its closing call is not the expected '{CALL}'")
        pieces.append(f"/* ---- {name} ---- */")
        pieces.append(tail[: -len(CALL)] + "(H);")
    pieces.append("/* ---- adapter (screens/mangle.js) ---- */")
    pieces.append((Path(__file__).with_name("mangle.js")).read_text(encoding="utf-8").rstrip())
    pieces.append("})();")
    dest = out / "screens"
    dest.mkdir(parents=True, exist_ok=True)
    (dest / "Mangle.js").write_text("\n".join(pieces) + "\n", encoding="utf-8")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(sys.argv[1])
