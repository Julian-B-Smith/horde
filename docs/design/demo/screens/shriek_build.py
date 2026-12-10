#!/usr/bin/env python3
"""Build <out>/screens/Shriek.js: Shriek's own glass renderer plus the demo adapter, in one IIFE (GUI-78 A3).

Usage: python3 shriek_build.py <out>   (reads <out>/src/Maw/design/glass/shriek-glass.html)

WHY THIS SHAPE. The glass page is one HTML file: a manifest/preset data script, a pure model+renderer script (the 1-bit
framebuffer `fb`, the controls list, every page), a self-check script and a DOM adapter. We keep the first two verbatim and
replace the other two: the check block is the page's own test bench (not part of the screen), and the DOM adapter wants the
page's chassis. Our adapter (screens/shriek.js) gives the model its canvas, pointer and key input, and the host.
Weighed against a same-origin srcdoc iframe: that would run the whole page (chassis, self-check table, a network fetch for the
lock) and need a postMessage bridge for every value; extracting the two scripts keeps the glass's own code and lets the
adapter call its writers directly. Only two textual edits are made to the model, each asserted to match exactly once.
"""
import re
import sys
from pathlib import Path

SRC = 'src/Maw/design/glass/shriek-glass.html'

# (old, new): the only edits to the glass's own code.
EDITS = [
    # resolve() posts what the glass "would play" to a parent page when embedded. The demo page is not that parent, and the
    # artifact may itself be framed, so the post would go to a stranger. The demo reads values through the host instead.
    ("if(window.parent&&window.parent!==window)window.parent.postMessage({shriek:'heard',H},'*');", ""),
]


def blocks(html):
    return re.findall(r'<script>(.*?)</script>', html, re.S)


def pick(bs, marker):
    hit = [b for b in bs if marker in b]
    if len(hit) != 1:
        sys.exit('shriek_build: expected exactly one script block containing %r, found %d' % (marker, len(hit)))
    return hit[0].strip('\n')


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    out = Path(sys.argv[1]).expanduser()
    html = (out / SRC).read_text(encoding='utf-8')
    bs = blocks(html)
    data = pick(bs, 'const MANIFEST=')
    model = pick(bs, '/* ===== LAWS =====')
    for old, new in EDITS:
        if model.count(old) != 1:
            sys.exit('shriek_build: the glass changed: edit target not found exactly once: %r' % old[:60])
        model = model.replace(old, new)
    # No network, no clock-seeded randomness may ride in with the glass's own code.
    for bad in ('fetch(', 'XMLHttpRequest', 'Math.random()', 'http://', 'https://'):
        if bad in data + model:
            sys.exit('shriek_build: glass code contains %r' % bad)
    adapter = Path(__file__).with_name('shriek.js').read_text(encoding='utf-8').strip('\n')
    text = '\n'.join([
        '/* Shriek screen for the job demo: built by screens/shriek_build.py from the Maw repo\'s design/glass/shriek-glass.html.',
        '   Everything between GLASS and ADAPTER is the glass\'s own data and renderer. */',
        '(function () {',
        '/* ===== GLASS: data ===== */', data,
        '/* ===== GLASS: model and renderer ===== */', model,
        '/* ===== ADAPTER ===== */', adapter,
        '})();', ''])
    (out / 'screens').mkdir(parents=True, exist_ok=True)
    (out / 'screens' / 'Shriek.js').write_text(text, encoding='utf-8')


main()
