#!/usr/bin/env python3
"""GUI 3 as one self-contained page, for a plug-in's web view (B628, docs/proposals/gui-on-engine.md).

  python3 tools/gui3_inline.py <out.html>

Reads docs/design/gui3.html and puts every <link rel=stylesheet> and <script src> it names inline, in place, so the page
loads nothing. The plug-in's build then hands the result to tools/embed_file.py, which adds the Content-Security-Policy
(every inline script allowed by its hash, inline styles, everything else 'none') and embeds the bytes. So this writes no
policy of its own, and it changes nothing the shell does: inside the plug-in the page finds `window.hordeNativeSend`,
bound before it loads, and talks to the engine through it (engine-stub.js, NativeTransport).

What it strips, and why: the master's Google Fonts @import. Under the policy no font may load, so the page falls back to
the system's fonts, as the legacy GUI does. Nothing else in GUI 3 reaches outside the page: every storage use is wrapped,
and `url(#…)` names in-page SVG. gui3_browser_check loads the output under embed_file's policy, on recorded frames, and
fails on any policy violation or uncaught error, so a new external reference fails there, not in a host.

The page's manifest hash is taken again over the rows the engine still has. GUI 3's data holds the blade engine's 136 rows
until SPEC-ENGINE section 5 drops them, and the hash is all the page tells the engine about its rows, so without this every
window opened on a banner saying the page doesn't match, over nothing a player can act on. Any other difference still shows
it: the list is the 1.0 scope's own (engine-preview/scope.json, `blades`), and gui_shot fails on a page with the banner up.

`</script` inside a script is escaped, or it would end the inline block early.
"""
import json
import pathlib
import re
import sys

import gen_gui3_controls

ROOT = pathlib.Path(__file__).resolve().parent.parent
DESIGN = ROOT / "docs" / "design"
SCOPE = ROOT / "tools" / "engine-preview" / "scope.json"
DATA = re.compile(r"(window\.GUI3_DATA = )(\{.*\});\n", re.S)
IMPORT = re.compile(r"@import\s+url\([^)]*\)\s*;?")


def without_blades(script):
    """shell-data.js with its manifest_hash over the rows the engine still has."""
    data = json.loads(DATA.search(script).group(2))
    gone = set(json.loads(SCOPE.read_text(encoding="utf-8"))["blades"])
    kept = gen_gui3_controls.manifest_hash([r for r in data["params"] if r["key"] not in gone])
    return script.replace(data["manifest_hash"], kept)


def inline(design=DESIGN):
    page = (design / "gui3.html").read_text(encoding="utf-8")

    def css(m):
        text = IMPORT.sub("", (design / m.group(1)).read_text(encoding="utf-8"))
        return "<style>\n" + text + "\n</style>"

    def js(m):
        text = (design / m.group(1)).read_text(encoding="utf-8")
        if m.group(1).endswith("shell-data.js"):
            text = without_blades(text)
        return "<script>\n" + text.replace("</script", "<\\/script") + "\n</script>"

    page = re.sub(r'<link rel="stylesheet" href="([^"]+)">', css, page)
    page = re.sub(r'<script src="([^"]+)"></script>', js, page)
    left = re.findall(r'<link[^>]+href=|<script[^>]+src=', page)
    if left:   # a reference written another way would load nothing under the policy, silently
        raise ValueError("gui3_inline: references left after inlining: " + ", ".join(left[:4]))
    return page


def main():
    if len(sys.argv) != 2:
        print(__doc__.strip().splitlines()[2].strip(), file=sys.stderr)
        return 2
    out = pathlib.Path(sys.argv[1])
    text = inline()
    out.write_text(text, encoding="utf-8")
    print(f"gui3_inline: wrote {out} ({len(text.encode('utf-8'))} bytes)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
