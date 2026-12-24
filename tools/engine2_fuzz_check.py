#!/usr/bin/env python3
"""engine2_fuzz_check -- the new engine's output bound under random and extreme settings, with a plant that fires (B761).

WIRED: ./verify full (right before rack_check, on the same engine commit)

  python3 tools/engine2_fuzz_check.py [seed]

WHY. ADR-426 ruling 15 keeps h2/ until the new engine's fuzz has an output bound whose must-fail plant fires. The clean
room's own check (4.p) judges three runs against the largest level, mix and volume of the whole run; this one judges each
case against its own, and reads the engine's counters, because the engine writes zero over a non-finite sample.

WHAT RUNS (tools/engine2_fuzz/fuzz.cpp, seeded, no clock): every manifest row that is not reserved at its minimum and its
maximum, each source alone, seeded stacks of rows (every other one moving rows while the notes sound) and a few 12 s
holds; 1 to 4 notes, 44.1, 48 and 96 kHz, mixed block sizes.
JUDGES: (1) no non-finite sample, and none counted or latched; (2) the peak within 4.p's ratified formula, on this case's
own values; (3) after release, silent() and exact zero; (4) every row read back from the engine at both ends; (5) each
source alone sounds; (6) a host with another rounding mode, flush-to-zero off, gets the same bits. Growth over the 12 s
holds is printed, not judged.
PLANTS, every run, before the verdict: PLANTS below, each a wrapper around the public API. Each must turn its own judge
red and no other; two controls must read green. A plant line that is missing is red here, whatever the program said.

LIMITS. This Mac only until the engine moves into this repo: elsewhere the engine is absent and this prints SKIPPED.
One engine commit, the one rack_check builds on: run it again when that moves, when the blade code leaves the engine and
at S7. nonfinite_voice_resets is judged but the engine never counts one (spec RT-3 says it should), so a voice that
goes non-finite is seen only if the fault reaches the output or its counter. Notes, parameters and one volume expression
are fuzzed; streams, pitch bends, the pedal, `ratios` texts, states and the morph resolver are not. Envelope times are
capped after 20 ms of release (printed), so a long release is not heard to its end. Not a soak: 12 s at most.
tolerance_registry_check does not see this file's numbers (4.p's, the -60 dB of judge 5): its scan reads other spellings.

The engine comes from `git archive` of the commit, never the builder's working tree; the export and its Release build are
kept in build-engine2-fuzz/ under the commit's name, so only the first run on a commit builds the engine.
"""
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import rack_check  # preview_engine(): the engine commit, one copy of the rule (imported after its path is added)

BUILD = ROOT / "build-engine2-fuzz"
CONTROLS = ["control: no fault", "control: a rise ending 1 % under the bound"]
PLANTS = {   # plant: the judge it must turn red
    "a runaway ending 1 % over the bound": "bound",
    "growth of 4 dB/s, over the bound only on the long hold": "bound",
    "a non-finite sample counted, clean samples": "non-finite",
    "the non-finite latch alone": "non-finite",
    "a non-finite voice reset alone": "non-finite",
    "deaf to note-offs": "silence",
    "1e-20 left behind silent()": "silence",
    "sub.bumpAmount never reaches the engine": "coverage",
    "a silent engine": "sounds",
    "the flush-to-zero switch removed": "host mode",
}


def exported(repo, engine):
    """engine2/ as the commit has it. Unpacked beside its final name and renamed whole, so a cut-short export is never
    taken for a finished one."""
    final = BUILD / f"engine-{engine[:12]}"
    if not final.is_dir():
        part = tempfile.mkdtemp(prefix="export-", dir=BUILD)
        archive = subprocess.Popen(["git", "-C", repo, "archive", engine, "engine2"], stdout=subprocess.PIPE)
        untar = subprocess.run(["tar", "-x", "-C", part], stdin=archive.stdout)
        if archive.wait() != 0 or untar.returncode != 0:
            return None
        os.rename(part, final)
    return final / "engine2"


def judge(rc, text):
    """What is wrong with a run, from its own lines: an empty list is green."""
    bad = [f"the program exited {rc}"] if rc != 0 else []
    for name in CONTROLS:
        if f"\nplant {name}: GREEN\n" not in "\n" + text:
            bad.append(f"no green line for {name}")
    for name, by in PLANTS.items():
        if not re.search(rf"^plant {re.escape(name)}: FIRED {by} x[1-9]\d* -- ", text, re.M):
            bad.append(f"the plant did not fire: {name}")
    if not re.search(r"^engine2_fuzz: GREEN \([1-9]\d* cases: ", text, re.M):
        bad.append("no green verdict line")
    return bad


def main():
    engine, repo, why = rack_check.preview_engine()
    if engine is None:
        print(f"KIT-GATE skipped: engine2_fuzz_check ({why})")
        print(f"engine2_fuzz_check: SKIPPED ({why}); a HOLE: nothing was measured, and this is NOT a pass")
        return 0
    BUILD.mkdir(exist_ok=True)
    source = exported(repo, engine)
    if source is None:
        print(f"engine2_fuzz_check: RED (could not export engine2 at {engine[:10]})")
        return 1
    build, log = BUILD / f"build-{engine[:12]}", BUILD / "build.log"
    # No build type here: tools/engine2_fuzz/CMakeLists.txt defaults to Release itself, as the rack's tests do.
    for step in (["cmake", "-S", str(ROOT / "tools/engine2_fuzz"), "-B", str(build), "-G", "Unix Makefiles", f"-DHORDE_ENGINE2_DIR={source}"],
                 ["nice", "-n", "10", "cmake", "--build", str(build), "-j4", "--target", "engine2_fuzz"]):
        if rack_check.run(step, log) != 0:
            print(f"engine2_fuzz_check: RED (the build failed: {log})")
            return 1
    r = subprocess.run(["nice", "-n", "10", str(build / "engine2_fuzz")] + sys.argv[1:2], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    print(r.stdout, end="")
    bad = judge(r.returncode, r.stdout)
    for b in bad:
        print(f"engine2_fuzz_check: RED  {b}")
    cases = re.search(r"\((\d+) cases", r.stdout)
    print(f"engine2_fuzz_check: {'RED' if bad else 'GREEN'} ({cases.group(1) if cases else 0} cases on engine {engine[:10]}, {len(PLANTS)} plants)")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
