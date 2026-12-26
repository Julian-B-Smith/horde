#!/usr/bin/env python3
"""h2_rt_lint_check -- no construct in h2/, engine2/core/ or shared/ that can allocate, lock, block or throw.

WIRED: ./verify fast

ROADMAP B448 phase 2, package P16 (docs/strategy/blind-spot-armor-phase2.md §3);
risk row R1, the engine-level slice. h2/README.md rule 5 says "render() allocates
nothing, locks nothing"; until now nothing read the text to hold it there.

SCOPE (B535, repo audit 2026-10-21 H4). Three trees, one rule set: h2/ (all of it, bar the
OFF_AUDIO_PATH harness) and engine2/core/ (the clean-room engine's real-time sources, which
ADR-223 says replace h2/engine). engine2/tests, engine2/tools, engine2/wasm and engine2/data
are NOT scanned, on purpose: the suite, the click detector and the build stub are not on the
audio thread, and a lint applied to them would force waivers onto code the rule is not about
(the same reason OFF_AUDIO_PATH exempts h2/harness/). engine2/core is scanned whole, with no
FROZEN entry and no exemption. Its anchor is "some code file was scanned" rather than a
named file, because the builder adapts that layout (engine2/README.md, BD-1); a scan that
saw no code at all is red. And shared/ (B761), the code the engines, the rack and the shell
all include, whole, with no FROZEN entry and no exemption; its anchor is flush_to_zero.h.

WHY A TEXT SCAN beside tools/h2_engine_rtsan_check.py. RealtimeSanitizer judges
the calls one build makes on the scenarios it is given. A growth call on a path
no scenario reaches, or an allocation one optimiser removes and another keeps, is
invisible to it and plain in the source. The scan is the other half: every line
of h2/, whether or not anything runs it.

WHAT IS BANNED, AND THE SCAN ITSELF, are in tools/rt_lint_check.py (B761): the one rule
list, the comment stripper, the waiver grammar and the engine2/core and shared/ verdicts live
there and outlive h2/. This file adds what only h2/ needs, and still reports all three trees.

WHAT IT DOES NOT BAN, and who does: a clock or an unseeded random source
(tools/playbook_check.py rule 3 scans src/ for those; it does not scan h2/, see
the hand-back of P16); an include across the legacy boundary and the contraction
flag (tools/h2_rules_check.py); a function-local static whose first use takes a
guard lock, and anything libc does inside a call the text cannot see into
(std::strtod in the engine's setString path): those are the RealtimeSanitizer
check's, which runs them.

FROZEN WAIVERS. A lifted core is its legacy source byte for byte (h2/README.md
rule 8, gated by tools/h2_lift_check.py), so it cannot carry a comment the
legacy file lacks. Its waivers live in FROZEN below instead, keyed by file and
the exact code of the line (not its number), and are printed with the others. A
FROZEN entry that matches no line is red. The list is short and adding to it is
visible in review; h2/engine/ takes no FROZEN entry (FROZEN_DIRS).

MUST-FAIL CONTROLS, every run (LIBRARY L0032): all of tools/rt_lint_check.py's, and
  PLANT   a temporary copy of h2/ with one `push_back` planted inside
          Engine::render in its engine.h: exactly that line is red, by number,
          and the unplanted copy reads the same as the tree (the plant is the
          only difference). The anchor the plant hangs on is asserted, so a plant
          that planted nothing cannot pass as a clean scan.
  FROZEN  a frozen line in h2/engine/, where no FROZEN entry applies, is red.

    tools/h2_rt_lint_check.py
"""
import pathlib
import shutil
import sys
import tempfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import rt_lint_check as rt   # the one rule list

ROOT = pathlib.Path(__file__).resolve().parent.parent
ANCHOR = "engine/engine.h"        # must be among the scanned files, or the scan is looking at nothing

# Directories under h2/ that are test tooling and never run on the audio thread. They are
# not scanned, and each is printed on every run so the exemption stays visible. The engine
# harness (B448 P2) renders offline through the engine's public interface; its render tool
# reads and writes files by design.
OFF_AUDIO_PATH = {"harness/": "the engine harness: an offline test tool, never on the audio thread (B448 P2)"}

# (file under h2/, the line's code with runs of whitespace collapsed) -> reason.
FROZEN_DIRS = ("cores/swarm/",)   # only a byte-frozen lifted core may take a FROZEN entry
_LIFTED = ("lifted from src/ byte for byte (h2/README.md rule 8), so it cannot carry a comment; a test reference since "
           "B385, not the engine; ")
FROZEN = {
    ("cores/swarm/swarm_core.h", "#include <string>"): _LIFTED + "the header for the three parameter-by-name methods below",
    ("cores/swarm/swarm_core.h", "double getParam(const std::string &k) const"): _LIFTED + "a by-name parameter read, control side",
    ("cores/swarm/swarm_core.h", "bool setParam(const std::string &k, double v)"): _LIFTED + "a by-name parameter write, control side",
    ("cores/swarm/swarm_core.h", "double *paramSlot(const std::string &k)"): _LIFTED + "the name lookup behind the two above",
}


def scan(tree):
    """The h2/ verdict: its anchor, its frozen waivers, its exempt harness."""
    return rt.scan(tree, anchor=ANCHOR, frozen=FROZEN, off_path=OFF_AUDIO_PATH, frozen_dirs=FROZEN_DIRS)


PLANT_ANCHOR = "  void render(double* L, double* R, int n) {\n"
PLANT_LINE = "    scratchPlant.push_back(static_cast<double>(n));\n"


def selftest():
    """-> failures of h2's own controls. Every one goes through scan(), the code that judges."""
    bad = []
    with tempfile.TemporaryDirectory() as d:
        p = pathlib.Path(d) / ANCHOR
        p.parent.mkdir(parents=True)
        p.write_text("  double getParam(const std::string &k) const\n", encoding="utf-8")
        if not any(r[2] == "string" for r in scan(pathlib.Path(d))[0]):
            bad.append("FROZEN: a frozen line was waived in h2/engine/, where no FROZEN entry applies")

    # PLANT: a real copy of h2/, one growth call inside Engine::render.
    with tempfile.TemporaryDirectory() as d:
        copy = pathlib.Path(d) / "h2"
        shutil.copytree(ROOT / "h2", copy)
        base = scan(copy)
        if (base[0], base[1]) != scan(ROOT / "h2")[:2]:
            bad.append("PLANT: the unplanted copy of h2/ does not read the same as the tree")
        eng = copy / "engine" / "engine.h"
        text = eng.read_text(encoding="utf-8")
        if text.count(PLANT_ANCHOR) != 1:
            return bad + [f"PLANT: the anchor `{PLANT_ANCHOR.strip()}` is in engine.h {text.count(PLANT_ANCHOR)} time(s), not once: nothing was planted"]
        at = text[:text.index(PLANT_ANCHOR)].count("\n") + 2
        eng.write_text(text.replace(PLANT_ANCHOR, PLANT_ANCHOR + PLANT_LINE), encoding="utf-8")
        planted = scan(copy)
        new = [r for r in planted[0] if r not in base[0]]
        if new != [("engine/engine.h", at, "growth", ".push_back(", "a growing call on a container can allocate")]:
            bad.append(f"PLANT: a push_back planted at engine.h:{at} read {new}")
        else:
            print(f"PASS  control PLANT  a temporary copy of h2/ with `push_back` planted inside Engine::render is RED at "
                  f"engine/engine.h:{at} [growth], and the unplanted copy reads the same as the tree")

    return bad


def main():
    bad = rt.controls() + selftest()
    if bad:
        for b in bad:
            print("FAIL  control  " + b)
        print("h2_rt_lint_check: RED — a must-fail control did not behave, so the scan below proves nothing")
        return 1
    print(f"PASS  control SHARED  tools/rt_lint_check.py's controls: {len(rt.FORBIDDEN)} forbidden lines across "
          f"{len(rt.BANS)} classes fire, look-alikes read clean, engine2/core and shared/ plants are red")

    reds, waivers, nfiles = scan(ROOT / "h2")
    for d, why in sorted(OFF_AUDIO_PATH.items()):
        if (ROOT / "h2" / d).is_dir():
            print(f"EXEMPT  h2/{d}  not scanned — {why}")
    r2, w2, n2, n3 = rt.scan_neutral()
    # prefix h2's paths so a line names its real file
    reds = [("h2/" + r[0],) + r[1:] for r in reds] + r2
    waivers = [("h2/" + w[0],) + w[1:] for w in waivers] + w2
    rt.report(reds, waivers)
    in_file = sum(1 for w in waivers if not w[4].startswith("FROZEN: "))
    print(f"h2_rt_lint_check: {'RED' if reds else 'GREEN'} — {nfiles} source files under h2/, {n2} under engine2/core/, {n3} under shared/, "
          f"{len(reds)} banned construct(s), "
          f"{len(waivers)} waiver(s) in use ({in_file} in-file, {len(waivers) - in_file} FROZEN)")
    return 1 if reds else 0


if __name__ == "__main__":
    sys.exit(main())
