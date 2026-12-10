#!/usr/bin/env python3
"""Build <out>/screens/Sluice.js: Sluice's own screen (its GBC glass) plus the job demo's adapter, in one IIFE.

    python3 sluice_build.py <out>

Reads <out>/src/Sluice/plugin/src/gui/glass.html, the page Sluice's plugin shows in its window: the plugin's page maker
generated it from the design glass, it is committed there, and it makes no network call (its manifest is embedded as
SL_EMBED). The page is Sluice's own renderer, so it is carried whole into an iframe's srcdoc and not redrawn here.
Sluice D-094 keeps its code out of horde's public repo: this script reads it at build time and writes only under <out>.

Three edits to the page, each asserted to match exactly once, so a changed glass fails loudly instead of silently
shipping the old shape:
  1. the host seam (window.slGet, slSet, slCommand, ...) is put in the page's <head>, forwarding to the adapter through
     window.frameElement (same origin, because srcdoc), so the page's boot finds a host exactly as in the plugin;
  2. the lab-only fetch fallback `readText` is cut (the embedded SL_EMBED always answers; the demo makes no fetch);
  3. `</` and `<!--` inside the string are escaped for the demo's inline <script> (page.py inlines this bundle).
The page has no Math.random call (checked below), so the demo stays deterministic.
Output is byte-identical run to run: no clock, no random, no paths."""
import json
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
GLASS = Path("src/Sluice/plugin/src/gui/glass.html")

# The names the page calls on its host (glass_facade.js). A name not listed here resolves to null in the page, as in
# the plugin (fxCall); the three file calls get an honest refusal in the adapter instead.
SEAM = ["slGet", "slSet", "slGesture", "slPreview", "slCommand", "slReleaseFocus", "slOpenFile", "slSaveFile"]
SEAM_JS = ("<script>(function(){var S=function(){return window.frameElement&&window.frameElement.__sluiceSeam;};"
           "[" + ",".join(json.dumps(n) for n in SEAM) + "].forEach(function(n){window[n]=function(){var s=S();"
           "return s&&s[n]?s[n].apply(null,arguments):null;};});})();</script>")


def once(text, old, new, what):
    n = text.count(old)
    if n != 1:
        sys.exit(f"sluice_build: expected exactly one {what}, found {n} (the glass changed: read it, then update this script)")
    return text.replace(old, new)


def main():
    if len(sys.argv) != 2:
        sys.exit("usage: sluice_build.py <out>")
    out = Path(sys.argv[1]).expanduser()
    html = (out / GLASS).read_text(encoding="utf-8")
    if re.search(r"Math\.random\s*\(", html):
        sys.exit("sluice_build: the glass calls Math.random; seed it (mulberry32 from 'Sluice') before bundling")
    html = once(html, "<head>", "<head>" + SEAM_JS, "<head>")
    html = once(html, "const r = await fetch(SPEC_DIR + f, { cache: 'no-store' });",
                "const r = { ok: false, status: 'no network in the demo' };", "fetch fallback")
    adapter = (HERE / "sluice.js").read_text(encoding="utf-8")
    blob = json.dumps(html, ensure_ascii=True).replace("</", "<\\/").replace("<!--", "<\\!--")
    bundle = "(function () {\n'use strict';\nconst GLASS_HTML = " + blob + ";\n" + adapter + "\n})();\n"
    (out / "screens").mkdir(parents=True, exist_ok=True)
    (out / "screens" / "Sluice.js").write_text(bundle, encoding="utf-8")
    print(f"  screens/Sluice.js ({len(bundle)} chars)")


main()
