#!/usr/bin/env python3
"""rack_check -- the generic module slot's generated tests, its plants and its real-time gate (ROADMAP B714
acceptance (5), (6), (9); critic findings 7, 8, 9).

WIRED: ./verify full

  python3 tools/rack_check.py

WHY. Before B714 the test plug-in's FX checks ran only from tools/engine-preview/build.sh, so ./verify never gated them
(critic finding 9). The slot library is meant for S8's shell too, so its own tests, its must-fail plants and a
real-time run of its audio path are gated here, in full: they need every hosted module's sibling tree at its pin and a
FOUNDATIONS tree, which CI does not have.

FOUR PARTS, each printed, none silently passed:
  A  TESTS     tools/rack/tests: rack_test against every module tools/rack/modules.json names (its test-only one too),
               then each plant build, the PLANTS list below (off-keeps-gains, deaf, no-values, idle-cut, level-cut,
               never-cut, drop-slot-state, ignore-legacy, guard-no-latch, infinite-as-finite, apply-via-dry,
               no-const-cap, adopt-no-restart, load-drops-device, adopt-stale, restore-no-wait (its race held open by
               events, never a deadline: S2 round 6), after-outside (the caller's part of a load, the late sets' replay,
               outside the one-writer rule: S2 round 7), hard-switch and no-mod (ADR-439);
               tools/rack/tests/CMakeLists.txt says what each breaks). The clean run must read GREEN;
               patch_test holds the patch a module keeps whole (patch_host.h), with a toy and with every hosted one, and
               its own plant is patch-stays (a patch load keeps the patch before);
               each plant must read RED with at least one FAIL line. A plant that passes is a check that cannot see
               its fault: red.
  B  REAL TIME rack_rtsan_probe under RealtimeSanitizer, every module's DSP compiled by the sanitizer compiler (the rule
               is tools/rtsan_check.py's, imported, not restated: $HORDE_SANITIZER_CXX, else Homebrew LLVM, with the SDK
               passed as the sysroot). Order: the planted malloc must be reported; an empty scope must read zero; the
               rack whose process() allocates (HORDE_RACK_PLANT_ALLOC) must be reported; then the clean schedule must
               read zero. On top of main's schedule, unchanged, a staged patch load's adoption (S2), staged outside the
               scope: wet, dry and stale, each counted, the probe red unless each happened.
  C  PREVIEW   the test plug-in's own smoke and bridge test (tools/engine-preview/build.sh: the rack through a host,
               the whole bank, the page's keys, the third module by data alone and its planted-branch control, the
               migration and its goldens, the loud refusal and its silent plant). It needs the clean-room engine's
               export: it builds on the engine the migration goldens were made on (fixtures/migration-goldens.json
               `engine`), or the one $HORDE_PREVIEW_ENGINE names, from build.sh's default repo ($HORDE_ENGINE2_REPO,
               else ~/Documents/Claude/cleanroom-engine). SKIPPED only when that repo or commit is absent. Minutes of
               builds.
  D  SHELL RT  B718: the test plug-in's shell under RealtimeSanitizer. The shell, the clean-room engine at C's commit
               (from the same export) and every hosted module, all compiled by the sanitizer compiler (B's rule, the same
               import: $HORDE_SANITIZER_CXX, else Homebrew LLVM, the SDK as the sysroot), as bare CLAPs
               (tools/engine-preview/CMakeLists.txt, HORDE_PREVIEW_RTSAN), driven by smoke.cpp's --rtsan mode: every
               audio-thread call (process, flush while active, start and stop processing, reset) in a realtime scope,
               through notes, a preset change staged on the main thread and swapped in with its FX adopted, dry and the
               test configuration's wet entry, the window's preset edit, the late sets replayed after a change (the later
               event wins), a state restore while a preset waits (refused at the swap), a deactivation with a preset
               waiting, activate again, reset and the idle path. Order, as B's: the planted malloc must be reported; an
               empty scope must read zero; the build with one allocation in the swap (HORDE_PREVIEW_PLANT_SWAP_ALLOC,
               where adopt and retire happen) must be reported; only then does the clean run count, and it must read zero
               with its schedule run whole (each step's outcome read back and counted). NOT RUN (SKIPPED, its reason
               printed) when there is no sanitizer compiler, no engine (as C), or no tree. Minutes of builds.
A part that cannot run (a tree, the compiler or the engine missing) is SKIPPED with its reason, and the last line and
the `KIT-GATE skipped:` receipt line name it. The verdict word is GREEN only when every part ran whole (A to D);
PARTIAL when some part, or some of the smoke, did not run; SKIPPED when nothing ran; RED on any failure.

Builds go to build-rack/ under the repo root (never into a sibling tree). choc's JSON header comes from
$HORDE_LIBS_DIR/choc, the repo's libs/choc, or the main checkout's (a worktree has no submodules checked out).
"""
import json
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import rtsan_check  # the compiler rule, one copy (imported after the path it lives on is added)

BUILD = ROOT / "build-rack"
PLANTS = ["off-keeps-gains", "deaf", "no-values", "idle-cut", "level-cut", "never-cut", "drop-slot-state", "ignore-legacy", "guard-no-latch",
          "infinite-as-finite", "apply-via-dry", "no-const-cap", "adopt-no-restart", "load-drops-device", "adopt-stale",
          "restore-no-wait", "after-outside", "hard-switch", "no-mod"]
GOLDENS = ROOT / "tools/engine-preview/fixtures/migration-goldens.json"
LEDGERS = [ROOT / "tools/engine-preview/host_ids.lock.json"] + sorted((ROOT / "tools/rack/test").glob("host_ids*.json"))


def run(cmd, log, env=None, cwd=None):
    with open(log, "w", encoding="utf-8") as f:
        return subprocess.run(cmd, stdout=f, stderr=subprocess.STDOUT, cwd=str(cwd or ROOT), env=env).returncode


def choc_dir():
    cands = []
    if os.environ.get("HORDE_LIBS_DIR"):
        cands.append(Path(os.environ["HORDE_LIBS_DIR"]) / "choc")
    cands.append(ROOT / "libs/choc")
    r = subprocess.run(["git", "-C", str(ROOT), "rev-parse", "--git-common-dir"], capture_output=True, text=True)
    if r.returncode == 0:
        cands.append((ROOT / r.stdout.strip()).resolve().parent / "libs/choc")
    for c in cands:
        if (c / "choc/text/choc_JSON.h").is_file():
            return c
    return None


def trees():
    """{variable: path} for every module tree modules.json names and FOUNDATIONS, resolved as the CMake resolves them
    (the variable from the environment, else its ~-relative default), and passed to every configure as -D, so a cached
    build never keeps a tree the environment no longer names."""
    out = {}
    for m in json.loads((ROOT / "tools/rack/modules.json").read_text(encoding="utf-8"))["modules"]:
        t = m.get("tree")
        if t and (os.environ.get(t["var"]) or not m.get("optional")):   # an optional module's tree has no default: unset, it is not built
            out[t["var"]] = os.environ.get(t["var"]) or os.path.expanduser(t["default"])
    out["HORDE_FOUNDATIONS_DIR"] = os.environ.get("HORDE_FOUNDATIONS_DIR") or os.path.expanduser("~/Documents/Claude/synthetic-worlds/FOUNDATIONS")
    return out


def missing_trees():
    return [f"{var} (no tree at {path})" for var, path in trees().items() if not Path(path).is_dir()]


def configure(build, choc, extra, log):
    build.mkdir(parents=True, exist_ok=True)
    # No build type here: tools/rack/tests/CMakeLists.txt defaults to Release itself, as tools/admission's does.
    cmd = ["cmake", "-S", str(ROOT / "tools/rack/tests"), "-B", str(build), "-G", "Unix Makefiles",
           f"-DHORDE_RACK_CHOC_DIR={choc}", "-DHORDE_RACK_LEDGERS=" + ";".join(str(l) for l in LEDGERS)] + \
          [f"-D{var}={path}" for var, path in trees().items()] + extra
    return run(cmd, log)


def build_targets(build, targets, log):
    return run(["nice", "-n", "10", "cmake", "--build", str(build), "-j4", "--target"] + targets, log)


def part_a(choc):
    b = BUILD / "tests"
    if configure(b, choc, [], BUILD / "tests.configure.log") != 0:
        print(f"A  RED: configure failed (see {BUILD}/tests.configure.log)")
        return False
    if build_targets(b, ["rack_test", "patch_test", "patch_test_patch-stays"] + [f"rack_test_{p}" for p in PLANTS], b / "build.log") != 0:
        print(f"A  RED: build failed (see {b}/build.log)")
        return False
    ok = True
    rc = run([str(b / "rack_test")], b / "rack_test.log")
    text = (b / "rack_test.log").read_text(encoding="utf-8", errors="replace")
    clean = rc == 0 and "rack_test: GREEN" in text
    oks = sum(1 for l in text.splitlines() if l.startswith("ok  "))
    print(f"A  clean: {'GREEN' if clean else 'RED'} ({oks} ok lines; {b}/rack_test.log)")
    for line in text.splitlines():
        if line.startswith("FAIL"):
            print("   " + line)
    ok = ok and clean
    rc = run([str(b / "patch_test")], b / "patch_test.log")   # carries its own toy, so it runs whatever the trees are
    text = (b / "patch_test.log").read_text(encoding="utf-8", errors="replace")
    clean = rc == 0 and "PASS: 0 failure(s)" in text
    print(f"A  a module's own patch: {'GREEN' if clean else 'RED'} ({b}/patch_test.log)")
    for line in text.splitlines():
        if line.startswith("FAIL "):
            print("   " + line)
    ok = ok and clean
    for p in PLANTS + ["patch-stays"]:
        name = ("patch_test_" if p == "patch-stays" else "rack_test_") + p
        log = b / f"{name}.log"
        rc = run([str(b / name)], log)
        t = log.read_text(encoding="utf-8", errors="replace")
        fired = rc != 0 and any(l.startswith("FAIL") for l in t.splitlines())
        first = next((l for l in t.splitlines() if l.startswith("FAIL")), "")
        print(f"A  plant {p}: {'FIRED' if fired else 'DID NOT FIRE'}{' -- ' + first if first else ''}")
        ok = ok and fired
    return ok


def part_b(choc):
    cxx, sdk = rtsan_check.sanitizer_cxx(), rtsan_check.sdk_path()
    if not cxx or not sdk:
        return None, "no RealtimeSanitizer compiler (HORDE_SANITIZER_CXX, or brew install llvm)" if not cxx else "xcrun finds no SDK"
    b = BUILD / "rtsan"
    if configure(b, choc, [f"-DCMAKE_CXX_COMPILER={cxx}", f"-DCMAKE_OSX_SYSROOT={sdk}", "-DHORDE_RACK_RTSAN=ON"], BUILD / "rtsan.configure.log") != 0:
        print(f"B  RED: configure failed (see {BUILD}/rtsan.configure.log)")
        return False, None
    if build_targets(b, ["rack_rtsan_probe", "rack_rtsan_probe_alloc"], b / "build.log") != 0:
        print(f"B  RED: build failed (see {b}/build.log)")
        return False, None
    env = dict(os.environ, RTSAN_OPTIONS="halt_on_error=false")

    def probe(exe, mode, argv):
        log = b / f"rtsan.{mode}.log"
        rc = run([str(b / exe)] + argv, log, env=env)
        total, distinct = rtsan_check.violations(str(log))
        return rc, total, distinct, log

    rc, total, _, log = probe("rack_rtsan_probe", "plant", ["--plant"])
    print(f"B  planted malloc: {total} violation(s) (must be >= 1)")
    if total == 0:
        print(f"B  RED: RealtimeSanitizer did not report the planted malloc, so nothing else here is believed ({log})")
        return False, None
    rc, total, _, log = probe("rack_rtsan_probe", "control", ["--control"])
    print(f"B  empty scope: {total} violation(s), exit {rc} (must be 0)")
    if total or rc != 0:
        print(f"B  RED: an empty realtime scope reported ({log})")
        return False, None
    rc, total, distinct, log = probe("rack_rtsan_probe_alloc", "alloc", [])
    print(f"B  the rack whose process() allocates: {total} violation(s) (must be >= 1)")
    if total == 0:
        print(f"B  RED: the planted allocation in the rack's process path was not reported ({log})")
        return False, None
    rc, total, distinct, log = probe("rack_rtsan_probe", "full", [])
    tail = [l.strip() for l in open(log, encoding="utf-8", errors="replace") if l.startswith("rack_rtsan_probe:")]
    for l in tail:
        print("   " + l)
    for (kind, callee, loc), n in sorted(distinct.items()):
        print(f"   [{kind}] {callee} at {loc} ({n} stack(s))")
    green = total == 0 and rc == 0 and bool(tail)
    print(f"B  the rack's audio path: {total} violation(s), exit {rc}: {'GREEN' if green else 'RED'} ({log})")
    return green, None


def main_checkout():
    """The checkout that holds libs/ and build-release/ (a worktree has neither): the git common dir's parent."""
    r = subprocess.run(["git", "-C", str(ROOT), "rev-parse", "--git-common-dir"], capture_output=True, text=True)
    return (ROOT / r.stdout.strip()).resolve().parent if r.returncode == 0 else ROOT


def preview_engine():
    """(engine commit, repo, None), or (None, None, why): the engine the migration goldens were made on (their `engine`,
    a full commit) unless $HORDE_PREVIEW_ENGINE names another, from build.sh's own default repo. C and D build on it."""
    engine = os.environ.get("HORDE_PREVIEW_ENGINE")
    if not engine:
        try:
            engine = json.loads(GOLDENS.read_text(encoding="utf-8"))["engine"]
        except (OSError, ValueError, KeyError):
            return None, None, f"no engine commit named and none in {GOLDENS.relative_to(ROOT)}"
    repo = os.environ.get("HORDE_ENGINE2_REPO") or os.path.expanduser("~/Documents/Claude/cleanroom-engine")
    if subprocess.run(["git", "-C", repo, "cat-file", "-e", f"{engine}^{{commit}}"], capture_output=True).returncode != 0:
        return None, None, f"the engine repo ({repo}) is absent or lacks commit {engine[:10]}"
    return engine, repo, None


def part_c(choc):
    """The preview's smoke and bridge test, on preview_engine()'s commit. SKIPPED only when that repo or commit is not
    there. Returns (verdict, why): True, False, "partial" (some of it not run), or None (skipped)."""
    engine, repo, why = preview_engine()
    if engine is None:
        return None, why
    if choc is None:
        return None, "no libs/ with clap, clap-wrapper and choc (HORDE_LIBS_DIR)"
    out = BUILD / "preview"
    out.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ, HORDE_PREVIEW_OUT=str(out), HORDE_ENGINE2_REPO=repo, HORDE_LIBS_DIR=os.environ.get("HORDE_LIBS_DIR") or str(choc.parent))
    cache = main_checkout() / "build-release/_deps"
    if "HORDE_SDK_CACHE" not in env and (cache / "horde_vst3sdk-src").is_dir():
        env["HORDE_SDK_CACHE"] = str(cache)
    env.update({var: path for var, path in trees().items()})
    log = BUILD / "preview.log"
    rc = run(["bash", str(ROOT / "tools/engine-preview/build.sh"), engine], log, env=env)
    text = log.read_text(encoding="utf-8", errors="replace")
    for l in text.splitlines():
        if l.startswith(("FAIL", "NOT RUN", "KIT-GATE skipped:")) or ": GREEN" in l or ": RED" in l or ": PARTIAL" in l or l.startswith("     migration") or "CPU" in l:
            print("   " + l)
    smoke_green, smoke_partial = "engine-preview smoke: GREEN" in text, "engine-preview smoke: PARTIAL" in text
    ok = rc == 0 and "bridge_test: GREEN" in text and (smoke_green or smoke_partial)
    word = "RED" if not ok else "PARTIAL" if smoke_partial else "GREEN"
    print(f"C  the preview's smoke and bridge test on engine {engine[:10]}: {word} ({log})")
    if not ok:
        return False, None
    return ("partial", "the smoke ran with parts NOT RUN (its KIT-GATE line above)") if smoke_partial else (True, None)


def rt_stacks(log, reports=6):
    """The first `reports` RealtimeSanitizer reports of a log, each as its first line and its first frames, verbatim: a
    violation in the shell or in the engine is named where it happened, never only counted."""
    text = open(log, encoding="utf-8", errors="replace").read()
    out = []
    for block in text.split("==ERROR: RealtimeSanitizer: ")[1:reports + 1]:
        lines = block.split("SUMMARY:")[0].splitlines()
        out.append(lines[0].strip())
        out += ["      " + l.strip() for l in lines[1:] if l.strip().startswith("#")][:8]
    return out


def part_d(choc):
    """B718: the shell under RealtimeSanitizer (the header's D). Returns (verdict, why): True, False, or None (NOT RUN)."""
    cxx, sdk = rtsan_check.sanitizer_cxx(), rtsan_check.sdk_path()
    if not cxx or not sdk:
        return None, "no RealtimeSanitizer compiler (HORDE_SANITIZER_CXX, or brew install llvm)" if not cxx else "xcrun finds no SDK"
    engine, repo, why = preview_engine()
    if engine is None:
        return None, why
    if choc is None:
        return None, "no libs/ with clap and choc (HORDE_LIBS_DIR)"
    # The engine from the same export C builds on (build.sh's naming: git archive of the commit, never a working tree).
    r = subprocess.run(["git", "-C", repo, "rev-parse", "--short", engine], capture_output=True, text=True)
    short = r.stdout.strip()
    out = BUILD / "preview"
    export = out / f"engine-{short}"
    if not (export / "engine2").is_dir():
        export.mkdir(parents=True, exist_ok=True)
        archive = subprocess.Popen(["git", "-C", repo, "archive", short, "engine2"], stdout=subprocess.PIPE)
        untar = subprocess.run(["tar", "-x", "-C", str(export)], stdin=archive.stdout)
        if archive.wait() != 0 or untar.returncode != 0:
            print(f"D  RED: could not export engine2 at {short} from {repo}")
            return False, None
    b = BUILD / "preview-rtsan"
    b.mkdir(parents=True, exist_ok=True)
    cc = str(Path(cxx).with_name("clang"))
    libs = os.environ.get("HORDE_LIBS_DIR") or str(choc.parent)
    # No build type here, as A's and B's: tools/engine-preview/CMakeLists.txt defaults to Release itself.
    cmd = ["cmake", "-S", str(ROOT / "tools/engine-preview"), "-B", str(b), "-G", "Unix Makefiles", "-DHORDE_PREVIEW_RTSAN=ON", f"-DCMAKE_CXX_COMPILER={cxx}", f"-DCMAKE_OBJCXX_COMPILER={cxx}", f"-DCMAKE_C_COMPILER={cc}",
           f"-DCMAKE_OBJC_COMPILER={cc}", f"-DCMAKE_OSX_SYSROOT={sdk}", f"-DHORDE_ENGINE2_DIR={export / 'engine2'}", f"-DHORDE_LIBS_DIR={libs}",
           f"-DHORDE_PREVIEW_BUILD_LABEL=engine {short}"] + [f"-D{var}={path}" for var, path in trees().items()]
    # The bank C levelled on this commit, when C has built it: the same data, minutes not spent levelling it again.
    bank = out / f"build-{short}" / "generated/bank_embedded.inc"
    if bank.is_file():
        cmd.append(f"-DHORDE_PREVIEW_BANK_INC={bank}")
    if run(cmd, BUILD / "preview-rtsan.configure.log") != 0:
        print(f"D  RED: configure failed (see {BUILD}/preview-rtsan.configure.log)")
        return False, None
    if run(["nice", "-n", "10", "cmake", "--build", str(b), "-j4", "--target", "preview-rtsan", "preview-rtsan-plant-swap-alloc", "preview-rtsan-smoke"],
           b / "build.log") != 0:
        print(f"D  RED: build failed (see {b}/build.log)")
        return False, None
    env = dict(os.environ, RTSAN_OPTIONS="halt_on_error=false")
    smoke = b / "preview-rtsan-smoke"

    def drive(mode, argv):
        log = b / f"rtsan.{mode}.log"
        rc = run([str(smoke)] + argv, log, env=env)
        total, _ = rtsan_check.violations(str(log))
        return rc, total, log

    rc, total, log = drive("plant", ["--rtsan-plant"])
    print(f"D  planted malloc: {total} violation(s) (must be >= 1)")
    if total == 0:
        print(f"D  RED: RealtimeSanitizer did not report the planted malloc, so nothing else here is believed ({log})")
        return False, None
    rc, total, log = drive("control", ["--rtsan-control"])
    print(f"D  empty scope: {total} violation(s), exit {rc} (must be 0)")
    if total or rc != 0:
        print(f"D  RED: an empty realtime scope reported ({log})")
        return False, None
    rc, total, log = drive("swap-alloc", ["--rtsan", str(b / "preview-rtsan-plant-swap-alloc.clap")])
    print(f"D  the shell whose swap allocates: {total} violation(s) (must be >= 1)")
    if total == 0:
        print(f"D  RED: the planted allocation in the shell's swap was not reported, so the clean run is not believed ({log})")
        return False, None
    rc, total, log = drive("full", ["--rtsan", str(b / "preview-rtsan.clap")])
    text = log.read_text(encoding="utf-8", errors="replace")
    tail = [l.strip() for l in text.splitlines() if l.startswith("preview_rtsan:")]
    for l in tail:
        print("   " + l)
    for l in rt_stacks(str(log)):
        print("   " + l)
    whole = "preview_rtsan: the schedule ran whole" in text
    green = total == 0 and rc == 0 and whole
    print(f"D  the shell's audio path, engine {short}: {total} violation(s), exit {rc}: {'GREEN' if green else 'RED'} ({log})")
    return green, None


def main():
    BUILD.mkdir(exist_ok=True)
    skipped, red = [], False
    choc = choc_dir()
    trees = missing_trees()
    if choc is None or trees:
        why = "; ".join((["choc's JSON header (HORDE_LIBS_DIR)"] if choc is None else []) + trees)
        print(f"rack_check: WARNING -- A and B need {why}")
        skipped += [f"A tests ({why})", f"B real time ({why})"]
    else:
        red = not part_a(choc) or red
        got, why = part_b(choc)
        if got is None:
            print(f"B  SKIPPED: {why}; nothing was measured, and this is NOT a pass")
            skipped.append(f"B real time ({why})")
        else:
            red = red or not got
    got, why = part_c(choc)
    if got is None:
        print(f"C  SKIPPED: {why}; nothing was measured, and this is NOT a pass")
        skipped.append(f"C preview ({why})")
    elif got == "partial":
        skipped.append(f"C preview, in part ({why})")
    else:
        red = red or not got
    if choc is None or trees:
        why = "; ".join((["choc's JSON header (HORDE_LIBS_DIR)"] if choc is None else []) + trees)
        print(f"D  SKIPPED (NOT RUN): it needs {why}; nothing was measured, and this is NOT a pass")
        skipped.append(f"D shell real time ({why})")
    else:
        got, why = part_d(choc)
        if got is None:
            print(f"D  SKIPPED (NOT RUN): {why}; nothing was measured, and this is NOT a pass")
            skipped.append(f"D shell real time ({why})")
        else:
            red = red or not got
    if skipped:
        print("KIT-GATE skipped: " + "; ".join(skipped))
    # GREEN only when every part ran whole. PARTIAL when some ran green and some did not run; SKIPPED when none ran.
    word = "RED" if red else "GREEN" if not skipped else "SKIPPED" if len(skipped) == 4 and not any("in part" in s for s in skipped) else "PARTIAL"
    print(f"rack_check: {word}{' (' + str(len(skipped)) + ' not run: ' + '; '.join(skipped) + ')' if skipped else ''}")
    return 1 if red else 0


if __name__ == "__main__":
    sys.exit(main())
