#!/usr/bin/env python3
"""sound_document_check -- a saved sound comes back exactly, whatever happened to the bank, and damage is refused whole.

WIRED: ./verify fast

  python3 tools/sound_document_check.py [output folder]

WHY. ADR-418 r5 (B719): a save holds the sound itself, every value outright and by name. Losing or bending a saved sound
is the severest fault this plug-in can have, and the format (tools/engine-preview/sound_document.h, preset_library.h) is
host-free so it can be held to that here, in seconds, with no plug-in, no engine and no submodule.

WHAT RUNS. tools/engine-preview/sound_document_test.cpp, built twice from the sources the plug-in links:
  - with the address and undefined-behaviour sanitizers: 500 random full documents there and back bit for bit; every cut
    of a file, wrong types, versions and numbers refused with nothing applied; missing keys, unknown keys, options and
    tables said, by the save as well as the load; an effect this build lacks still in its next save; the migration
    chain; a save against one bank read under another (with the old difference format as the control that must move);
    20,000 damaged texts; the preset folder; the page's preset and undo messages (preset_session.h) over a stand-in plug-in; the modulation's own member (mod_patch.h): 200 random tables there and
    back, what this build can't use given back, wrong types refused whole, 4,000 damaged texts.
  - with the plants compiled in: each must-fail plant below must turn the run red under its own tag, and the same build
    with no plant must be green.
Apple's own compiler ships an address sanitizer that dies as it starts on macOS 26 (as ADR-199 found of its thread
sanitizer), so on a Mac the first build uses Homebrew's clang; without one it runs unsanitized and a HOLE line says so.
"""
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from tsan_stress_check import sanitizer_cxx, sysroot_flags  # noqa: E402  (one rule for which compiler can sanitize)

HERE = Path(__file__).resolve().parent / "engine-preview"
SOURCES = [str(HERE / f) for f in ("sound_document.cpp", "preset_library.cpp", "preset_session.cpp", "mod_patch.cpp", "../mapping/mapping.cpp", "sound_document_test.cpp")]
# In the order of sound_document.h's Plant, from 1: what is planted, and the tag that must read red.
PLANTS = [("a key dropped from one corner", "round-trip"), ("two corners swapped", "round-trip"),
          ("values rounded to six places", "round-trip"), ("the file cut short", "round-trip"),
          ("a refused text half applied", "damage"), ("unknown keys forgotten", "unknown"),
          ("a missing table not said", "tables"), ("a preset replaced without being told", "library"),
          ("a preset written in place", "library"), ("a save that loads differently not said", "honest"),
          ("a leftover temporary file written over", "leftover"), ("an effect this build lacks dropped at a save", "carried"),
          ("a corner of a route dropped from the save", "mod"), ("a deleted preset erased", "library"),
          ("an undo that takes back what the host moved", "history"),
          ("a rename that names whatever sound is playing", "session"), ("a file that is not UTF-8 taken", "library"),
          ("a delete that leaves the preset and says it worked", "library"), ("a closed window's last step left open", "history"),
          ("a table saved as its place in the list not read", "numbered")]


def main(argv):
    cxx = next((c for c in (os.environ.get("CXX"), "c++", "clang++", "g++") if c and shutil.which(c)), None)
    if not cxx:
        print("sound_document_check: FAIL no C++ compiler")
        return 1
    out = Path(argv[0]) if argv else Path(tempfile.mkdtemp(prefix="sound-document-"))
    out.mkdir(parents=True, exist_ok=True)
    flags = ["-std=c++20", "-Wall", "-Wextra", "-Werror", "-g", "-O1", "-I", str(HERE.parent)]
    if sys.platform == "darwin":
        flags.append("-mmacosx-version-min=13.3")   # std::to_chars for double, as the preview's own build
    bad = 0

    def build(name, extra, compiler=cxx):
        r = subprocess.run([compiler, *flags, *extra, *SOURCES, "-o", str(out / name)], capture_output=True, text=True)
        if r.returncode:
            print(f"sound_document_check: FAIL {name} does not build\n{r.stderr[:4000]}")
        return r.returncode == 0

    def run(name, *args):
        r = subprocess.run([str(out / name), str(out / "scratch"), *args], capture_output=True, text=True)
        return r.returncode, r.stdout + r.stderr

    san, sanitize = sanitizer_cxx() if sys.platform == "darwin" else cxx, ["-fsanitize=address,undefined", "-fno-sanitize-recover=all"]
    if not san:
        print("sound_document_check: HOLE no compiler here can sanitize; the checks run without it, NOT a memory-safety pass")
        san, sanitize = cxx, []
    elif san != cxx:
        sanitize += sysroot_flags()
    if not build("whole", sanitize, san) or not build("planted", ["-DHORDE_SOUND_PLANTS"]):
        return 1
    code, text = run("whole")
    print(text.rstrip()[:6000])
    bad += code != 0
    code, text = run("planted", "0")
    if code:
        print(f"sound_document_check: FAIL the plant build is red with no plant\n{text[:2000]}")
        bad += 1
    for i, (what, tag) in enumerate(PLANTS, 1):
        code, text = run("planted", str(i))
        fired = code == 1 and f"FAIL [{tag}]" in text
        print(f"  plant {i} ({what}): {'red under [' + tag + '], as it must be' if fired else 'NOT CAUGHT'}")
        bad += not fired
    if not argv:
        shutil.rmtree(out, ignore_errors=True)
    print(f"sound_document_check: {'RED' if bad else 'GREEN'}")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
