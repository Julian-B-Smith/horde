#!/usr/bin/env python3
"""engine2_fuzz_check -- the new engine's output bound under random and extreme settings, with a plant that fires (B761).

WIRED: ./verify full (right before rack_check, on the same engine commit)

  python3 tools/engine2_fuzz_check.py [seed]

WHY. ADR-426 ruling 15 let h2/ go only once the new engine's fuzz had an output bound whose must-fail plant fires. The clean
room's own check (4.p) judges three runs against the largest level, mix and volume of the whole run; this one judges each
case against its own, and reads the engine's counters, because the engine writes zero over a non-finite sample.

WHAT RUNS (tools/engine2_fuzz/fuzz.cpp, seeded, no clock, on 4 threads with the same output as on one). Every manifest
row that is not reserved: at its two ends in one patch, at every option of a stepped row (16 or fewer), and swept through
its range under held notes. Each source alone. Seeded stacks of 4 to 40 rows held 0.5 s, every other one moving several
rows in one block. Three 12 s holds. Seeded keys (24 to 107) and velocities, 1 to 4 notes and one more struck over them,
44.1, 48 and 96 kHz, mixed block sizes.
JUDGES: (1) no non-finite sample, and none counted or latched; (2) the peak within 4.p's ratified formula, on this case's
own values; (3) after release, silent() and exact zero; (4) every value sent reads back, and every row's two ends SOUND
different, in one of 8 seeded patches (a row another row selects has that selector set: kSelectors, each with its reason);
(5) each source alone sounds; (6) a host with another rounding mode, flush-to-zero off, gets the same bits.
PLANTS, every run, before the verdict: PLANTS below, each a wrapper around the public API that must turn its own judge
red; two controls must read green. A plant line that is missing is red here, whatever the program said. The three counter
plants prove that judge 1 READS the counters, not that the engine raises them.

THE BOUND IS A RUNAWAY ALARM, NOT A LEVEL CHECK. The loudest case reaches about a seventeenth of it, so an engine that
is steadily some 24 dB too loud passes. A tighter number would be a new one, and that is the human's to rule.

LIMITS. This Mac only until the engine moves into this repo: where there is no engine repo this prints SKIPPED. One engine
commit, the one rack_check builds on: run it again when that moves, when the blade code leaves the engine and at S7.
nonfinite_voice_resets is judged but the engine never counts one (spec RT-3 says it should), so a voice that goes
non-finite is seen only if the fault reaches the output or its counter. Notes, parameters and one volume expression are
fuzzed; streams, pitch bends, the pedal, `ratios` texts, states and the morph resolver are not. Envelope times are capped
after 20 ms of release (printed), so a long release is not heard to its end. A slow growth is seen only if it crosses the
bound within 12 s. tolerance_registry_check does not see this check's numbers (4.p's, judge 5's -60 dB): its scan reads
other spellings.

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
TIMEOUT = 900   # seconds, for the build and for the run: a hang is red, never a wait. A clean run takes one to two minutes
CONTROLS = ["control: no fault", "control: a rise ending 1 % under the bound"]
PLANTS = {   # plant: the judge it must turn red
    "a runaway ending 1 % over the bound": "bound",
    "growth of 4 dB/s, over the bound only on the long hold": "bound",
    "a level doubling every 40 ms, on the short holds alone": "bound",
    "a runaway in the right channel at one end of one row": "bound",
    "a non-finite sample counted, clean samples": "non-finite",
    "the non-finite latch alone": "non-finite",
    "a non-finite voice reset alone": "non-finite",
    "deaf to note-offs": "silence",
    "1e-20 left behind silent()": "silence",
    "sub.bumpAmount never reaches the engine": "coverage",
    "sub.bumpAmount reads back and is never heard": "coverage",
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
        if not re.search(rf"^plant {re.escape(name)}: FIRED (?:[a-z -]+ x\d+ )*{by} x[1-9]\d* -- ", text, re.M):
            bad.append(f"the plant did not fire: {name}")
    if not re.search(r"^engine2_fuzz: GREEN \([1-9]\d* cases: ", text, re.M):
        bad.append("no green verdict line")
    return bad


def run_program(check, target, args=()):
    """Exports and builds the pinned engine and `target` (tools/engine2_fuzz/), and runs it. Returns (its exit code, its
    output, the engine commit), or a finished verdict: this check's own exit code, already printed. Shared with
    engine2_heard_check, so that there is one export, one build and one skip rule."""
    engine, repo, why = rack_check.preview_engine()
    # The repo preview_engine() looks in. It gives one answer for "no repo" and "no such commit"; only the first is a skip.
    if engine is None and not Path(os.environ.get("HORDE_ENGINE2_REPO") or os.path.expanduser("~/Documents/Claude/cleanroom-engine")).is_dir():
        print(f"KIT-GATE skipped: {check} ({why})")
        print(f"{check}: SKIPPED ({why}); a HOLE: nothing was measured, and this is NOT a pass")
        return 0
    if engine is None:   # the engine is here, and the pin that names its commit is broken
        print(f"{check}: RED ({why})")
        return 1
    BUILD.mkdir(exist_ok=True)
    source = exported(repo, engine)
    if source is None:
        print(f"{check}: RED (could not export engine2 at {engine[:10]})")
        return 1
    build = BUILD / f"build-{engine[:12]}"
    # No build type here: tools/engine2_fuzz/CMakeLists.txt defaults to Release itself, as the rack's tests do.
    steps = {"configure": ["cmake", "-S", str(ROOT / "tools/engine2_fuzz"), "-B", str(build), "-G", "Unix Makefiles", f"-DHORDE_ENGINE2_DIR={source}"],
             "build": ["nice", "-n", "10", "cmake", "--build", str(build), "-j4", "--target", target],
             "run": ["nice", "-n", "10", str(build / target), *args]}
    for name, cmd in steps.items():
        log = BUILD / (f"{name}.log" if target == "engine2_fuzz" else f"{target}-{name}.log")
        try:
            with open(log, "w", encoding="utf-8") as f:
                rc = subprocess.run(cmd, stdout=f, stderr=subprocess.STDOUT, timeout=TIMEOUT).returncode
        except subprocess.TimeoutExpired:
            print(f"{check}: RED (the {name} was still going after {TIMEOUT} s: {log})")
            return 1
        if rc != 0 and name != "run":
            print(f"{check}: RED (the {name} failed: {log})")
            return 1
    return rc, log.read_text(encoding="utf-8", errors="replace"), engine


def main():
    ran = run_program("engine2_fuzz_check", "engine2_fuzz", sys.argv[1:2])
    if isinstance(ran, int):
        return ran
    rc, text, engine = ran
    print(text, end="")
    bad = judge(rc, text)
    for b in bad:
        print(f"engine2_fuzz_check: RED  {b}")
    cases = re.search(r"\((\d+) cases", text)
    print(f"engine2_fuzz_check: {'RED' if bad else 'GREEN'} ({cases.group(1) if cases else 0} cases on engine {engine[:10]}, {len(PLANTS)} plants)")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
