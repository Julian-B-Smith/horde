#!/usr/bin/env python3
"""vst3_restore_order_check -- a VST3 host that restores a chunk before it sets a component handler gets the chunk
restored, not a crash, and its controller then reads every restored value (B714 S2, ADR-418 r6 and r7).

WIRED: ./verify full (after rack_check and clap_wrapper_patch_check --built-preview, on the preview tree rack_check's
       part C built)

  python3 tools/vst3_restore_order_check.py

WHY. state_load asks the host to rescan its values before it returns (ADR-418 r6), so inside clap-wrapper's VST3
setState it reaches ClapAsVst3::param_rescan, which refreshes the wrapper's value cache (setNormalized, one parameter at
a time) and ends in componentHandler->restartComponent. The handler is set only by setComponentHandler, and a VST3 host
may call that after setState. Unpatched, that order crashes in setState (a null dereference);
libs/patches/clap-wrapper-vst3-rescan-null-handler.patch guards the call (ADR-418 r7). THIS IS THE GATE on that patch:
it runs the outcome. tools/clap_wrapper_patch_check.py's APPLY rule reads param_rescan's text and is a cheap backup
only: a text rule can be dodged by another spelling (two review rounds found one each), an outcome cannot.

THE DRIVE. tools/vst3_save_bench.cpp: CFBundle, bundleEntry, GetPluginFactory, createInstance, initialize with a host
context, then (default) setupProcessing and setActive, or (--inactive) neither, then setState, then its stub component
handler (--handler-first: the handler before setState instead), then IEditController::getParamNormalized for every
parameter, printed as a count and a digest with the handler's restartComponent count, then getState. Built here as the
preview tree's own `vst3_save_bench` target, against that tree's VST3 SDK, so a worktree with no build-release can run
it.

THE CHUNK. The patched bundle's own fresh save, with its `preset N` line set to another preset, so the restore has
something to change: a restore that did nothing reads as the fresh save, not as the chunk.

ROWS, each order (active: setActive before setState; inactive: setState right after initialize):
  BASELINE  the patched bundle, handler first: exit 0, setState -> kResultOk, every value read, at least one
            restartComponent (the drive reached the rescan). Its control: a fresh instance (no setState) must read at
            least 2 values apart from it, or the digest could not tell a whole restore from one that refreshed one
            value and stopped.
  PATCHED   the bundle part C built, no handler at setState: exit 0, `setState(<chunk size> bytes) -> kResultOk`,
            getState right after returns the chunk byte for byte (and not the fresh save), and the controller reads
            every value as BASELINE does (count and digest equal).
  CONTROL   (must fail) the same preview, configured from the patched tree's own cache into
            build-rack/preview-vst3-unpatched-control, with the build tree's copy of wrapasvst3.cpp replaced by the
            bare submodule's before the VST3 is built: the same bench run must die on SIGSEGV or SIGBUS, after the
            order's last step before setState printed and before any setState result. The control tree is first held to
            compile the unpatched file (clap_wrapper_patch_check's BUILT rule must read it UNPATCHED, and its object
            must be newer than the file), so the control is what it claims. A control that does not die is a drive that
            cannot see the crash: red.
  PLANT     (must fail, by the digest) the same control tree rebuilt with the patched copy plus one line,
            `if (componentHandler == nullptr) return;`, right after the refresh loop's first setNormalized: the round-6
            review's mutation, which refreshes one value and leaves the rest of the cache stale, with no crash and
            setState -> kResultOk. Calibrated first: its handler-first restore (where the exit is never taken) must read
            BASELINE's digest, so a difference is the early exit's alone. Then, no handler at setState, it must exit 0,
            print kResultOk and read a digest other than BASELINE's: getState cannot see it, only the controller can.
The control replaces the one file in its own tree rather than giving the preview CMakeLists a no-patch switch: the
product build gets no seam that builds the wrapper unpatched or planted, and apply_patch.cmake refuses an empty list. If
a configure re-runs during a control's build it re-applies the patch, that control then does not die or read apart, and
this reads red: it fails closed. The control tree persists, so after its first build (minutes, -j4, niced) a run
recompiles one file twice (the control, then the plant).

SKIPPED, never GREEN, only where rack_check's part C had no engine to build on (the same reason
clap_wrapper_patch_check --built-preview gives). A missing preview tree or bundle otherwise is RED: this runs right
after the build that makes them.

WHAT THIS DOES NOT SHOW. That Live restores a set this way: the human's Live check (tools/engine-preview/README.md). The
AU wrapper's rescan on an early restore (not measured). That a host shows the restored values without the
restartComponent the guard skips when no handler is set: the values are in the controller's cache (PATCHED reads them),
and a host that sets its handler after setState reads them from there.
"""
import os
import pathlib
import re
import signal
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import clap_wrapper_patch_check as cwp  # after the path insert above: the preview tree's location and the BUILT rule
import rack_check  # after the path insert above: the build folder and its run()

CONTROL = rack_check.BUILD / "preview-vst3-unpatched-control"
BUNDLE = "assets/horde-engine-preview.vst3"
COPY = "clap-wrapper-patched/" + cwp.TARGET   # the build tree's copy of wrapasvst3.cpp that the VST3 compiles
CARRIED = re.compile(r"^((?:HORDE_|FETCHCONTENT_SOURCE_DIR_)\w+):\w+=(.*)$", re.M)
TIMEOUT = 300
VALUES = re.compile(r"^vst3_save_bench: values (\d+) digest ([0-9a-f]{16}) restarts (\d+)$", re.M)
# The plant's early exit: right after the refresh loop's first setNormalized, so the line above it is untouched and the
# text rule's old scan (signature to the first setNormalized, round 6) could not see it. The text rule is the backup;
# this plant is held red by the digest alone.
PLANT_AT = "          p->setNormalized(newval);"
PLANT_LINE = "          if (componentHandler == nullptr) return;"


def cache_args(tree):
    """-D for every HORDE_* and FETCHCONTENT_SOURCE_DIR_* entry of the patched tree's cache: the control is configured
    as that tree was (engine export, libs, module trees, page, SDK sources), but for its label and its bank."""
    text = (tree / "CMakeCache.txt").read_text(encoding="utf-8", errors="replace")
    out = [f"-D{k}={v}" for k, v in CARRIED.findall(text) if k not in ("HORDE_PREVIEW_BANK_INC", "HORDE_PREVIEW_BUILD_LABEL")]
    libs = dict(CARRIED.findall(text)).get("HORDE_LIBS_DIR")
    return out, pathlib.Path(libs) if libs else None


def bench(exe, bundle, chunk, out, inactive, handler_first=False, values=None):
    cmd = [str(exe)] + (["--inactive"] if inactive else []) + (["--handler-first"] if handler_first else []) + \
        [str(bundle), str(chunk), str(out)] + ([str(values)] if values else [])
    try:
        r = subprocess.run(cmd, capture_output=True, text=True, timeout=TIMEOUT)
    except subprocess.TimeoutExpired:
        return None, f"timed out after {TIMEOUT} s"
    return r.returncode, r.stdout + r.stderr


def values(text):
    """The bench's controller read -> (count, digest, restartComponent calls), or None if it printed none."""
    m = VALUES.search(text)
    return (int(m.group(1)), m.group(2), int(m.group(3))) if m else None


def diff_count(a, b):
    """How many parameters two id=value dumps read apart (a missing dump reads as every line apart)."""
    def read(f):
        return dict(l.split("=", 1) for l in f.read_text().splitlines() if "=" in l) if f.is_file() else {}
    x, y = read(a), read(b)
    return sum(x.get(k) != y.get(k) for k in set(x) | set(y))


def build_replaced(content, what, errs):
    """The control tree with its copy of wrapasvst3.cpp replaced by `content`, rebuilt, and its object held to be newer
    than the file written (so the bundle run next is that file's, not the last build's)."""
    dst = CONTROL / COPY
    dst.write_bytes(content)
    objs = [CONTROL / o for bm in CONTROL.rglob("build.make") for o, _ in cwp.RULE.findall(bm.read_text(errors="replace"))]
    # A new mtime is not enough: make compares whole seconds here, and the plant is written within a second of the
    # control's build (measured: the plant's object read older than its file, and make had not rebuilt it). The old
    # object is aged instead, so make must recompile it.
    m = dst.stat().st_mtime - 2
    for o in objs:
        if o.is_file():
            os.utime(o, (m, m))
    log = rack_check.BUILD / "vst3-control.build.log"
    if rack_check.run(["nice", "-n", "10", "cmake", "--build", str(CONTROL), "-j4", "--target", "horde-engine-preview_vst3"],
                      log) != 0:
        errs.append(f"the control tree did not build with {what} ({log})")
        return False
    if dst.read_bytes() != content or not objs or any(not o.is_file() or o.stat().st_mtime < dst.stat().st_mtime for o in objs):
        errs.append(f"the control tree's wrapasvst3.cpp object is not built from {what} ({objs}), so its run would not "
                    "be the control it claims")
        return False
    print(f"  ok    the control tree rebuilt with {what} (its object newer than the file)")
    return True


def main():
    tree, why = cwp.preview_tree()
    if tree is None:
        print(f"KIT-GATE skipped: no preview engine ({why}); nothing was measured")   # read by the kit's receipt (`gate`)
        print(f"vst3_restore_order_check: SKIPPED ({why}); rack_check's part C did not run either")
        return 0
    errs = []
    if not (tree / "CMakeCache.txt").is_file() or not (tree / BUNDLE).is_dir():
        print(f"vst3_restore_order_check: RED: {tree} has no configured tree with {BUNDLE} (rack_check's part C builds it)")
        return 1
    log_dir = rack_check.BUILD
    if rack_check.run(["nice", "-n", "10", "cmake", "--build", str(tree), "-j4", "--target", "vst3_save_bench"],
                      log_dir / "vst3-bench.build.log") != 0:
        print(f"vst3_restore_order_check: RED: vst3_save_bench did not build ({log_dir / 'vst3-bench.build.log'})")
        return 1
    exe = tree / "vst3_save_bench"

    # The control: the same configure, the bare submodule's wrapasvst3.cpp in place of the patched copy.
    args, libs = cache_args(tree)
    pristine = (libs or cwp.ROOT / "libs") / "clap-wrapper/src/wrapasvst3.cpp"
    if not pristine.is_file():
        print(f"vst3_restore_order_check: RED: no bare clap-wrapper at {pristine} to build the control from")
        return 1
    if not cwp.rule_guarded(pristine.read_text(encoding="utf-8")):
        print("vst3_restore_order_check: RED: the bare wrapper already guards param_rescan's handler call, so no "
              "unpatched control can be built (the patch's REMOVAL CONDITION: see clap_wrapper_patch_check UPSTREAM)")
        return 1
    CONTROL.mkdir(parents=True, exist_ok=True)
    bank = tree / "generated/bank_embedded.inc"
    # No build type here, as rack_check's part D: tools/engine-preview/CMakeLists.txt defaults to Release itself, as
    # the patched tree (build.sh's Release) is built.
    cfg = ["cmake", "-S", str(cwp.ROOT / "tools/engine-preview"), "-B", str(CONTROL), "-G", "Unix Makefiles",
           "-DHORDE_PREVIEW_BUILD_LABEL=unpatched-wrapper control"] + args
    if bank.is_file():
        cfg.append(f"-DHORDE_PREVIEW_BANK_INC={bank}")   # the bank part C levelled: the same data, not levelled again
    if rack_check.run(cfg, log_dir / "vst3-control.configure.log") != 0:
        print(f"vst3_restore_order_check: RED: the control did not configure ({log_dir / 'vst3-control.configure.log'})")
        return 1

    # The chunk: the patched bundle's fresh save with another preset named.
    work = rack_check.BUILD / "vst3-restore-order"
    work.mkdir(parents=True, exist_ok=True)
    fresh, chunk = work / "fresh.chunk", work / "restore.chunk"
    rc, text = bench(exe, tree / BUNDLE, "-", fresh, inactive=False)
    if rc != 0 or not fresh.is_file():
        print(f"vst3_restore_order_check: RED: the fresh save did not run (exit {rc}):\n{text}")
        return 1
    saved = fresh.read_bytes()
    m = re.search(rb"^preset (\d+)$", saved, re.M)
    if not m:
        print(f"vst3_restore_order_check: RED: the fresh save has no `preset N` line to change ({saved[:80]!r}); "
              "the chunk format moved: update THE CHUNK here")
        return 1
    other = b"3" if m.group(1) != b"3" else b"2"
    chunk.write_bytes(saved[:m.start(1)] + other + saved[m.end(1):])
    data = chunk.read_bytes()
    print(f"  ok    the chunk: the fresh save ({len(saved)} bytes, preset {m.group(1).decode()}) naming preset {other.decode()}")

    # PATCHED and the outcome's baseline, each order: the handler-first restore (the order the wrapper was written
    # for) is what the controller must read; a fresh instance must read apart from it, or the digest cannot see a
    # restore at all.
    ORDERS = (False, True)
    name_of = {False: "active (initialize, setActive, setState)", True: "inactive (initialize, setState)"}
    tag = {False: "active", True: "inactive"}
    want = {}
    for inactive in ORDERS:
        order = name_of[inactive]
        rc, text = bench(exe, tree / BUNDLE, "-", work / "scratch.chunk", inactive, values=work / f"{tag[inactive]}.fresh.values")
        fv = values(text)
        rc_h, text_h = bench(exe, tree / BUNDLE, chunk, work / "scratch.chunk", inactive, handler_first=True,
                             values=work / f"{tag[inactive]}.handler-first.values")
        hv = values(text_h)
        if rc != 0 or rc_h != 0 or fv is None or hv is None or hv[0] == 0 or hv[2] < 1 \
                or f"setState({len(data)} bytes) -> kResultOk" not in text_h:
            errs.append(f"BASELINE {order}: the fresh run (exit {rc}, values {fv}) or the handler-first restore (exit "
                        f"{rc_h}, values {hv}; it must read every value and see at least one restartComponent) did not "
                        f"run as a baseline:\n{text}\n{text_h}")
            continue
        apart = diff_count(work / f"{tag[inactive]}.fresh.values", work / f"{tag[inactive]}.handler-first.values")
        if fv[1] == hv[1] or apart < 2:
            errs.append(f"control read green: a fresh instance reads {apart} value(s) apart from the handler-first "
                        f"restore {order}; under 2, a restore that refreshed one value and stopped could not read apart")
            continue
        want[inactive] = hv
        print(f"  ok    BASELINE {order}: the handler-first restore reads {hv[0]} values (digest {hv[1]}, {hv[2]} "
              f"restartComponent); a fresh instance reads {apart} of them apart")

        out = work / f"{tag[inactive]}.patched.chunk"
        out.unlink(missing_ok=True)
        rc, text = bench(exe, tree / BUNDLE, chunk, out, inactive, values=work / f"{tag[inactive]}.patched.values")
        said = f"setState({len(data)} bytes) -> kResultOk" in text
        back = out.read_bytes() if out.is_file() else None
        pv = values(text)
        if rc == 0 and said and back == data and back != saved and pv is not None and pv[:2] == hv[:2]:
            print(f"  ok    PATCHED {order}: exit 0, setState({len(data)} bytes) -> kResultOk, getState returns the chunk, "
                  f"and the controller reads all {pv[0]} values as the handler-first restore (digest {pv[1]})")
        else:
            apart = diff_count(work / f"{tag[inactive]}.patched.values", work / f"{tag[inactive]}.handler-first.values")
            errs.append(f"PATCHED {order}: exit {rc}, setState kResultOk {'printed' if said else 'NOT printed'}, getState "
                        f"{'missing' if back is None else 'the chunk' if back == data else 'the fresh save' if back == saved else 'other bytes'}, "
                        f"controller values {pv} against the handler-first {hv} ({apart} apart):\n{text}")

    # CONTROL (must fail): the bare wrapper dies in setState.
    if not build_replaced(pristine.read_bytes(), "the unpatched wrapper", errs):
        return report(errs)
    problems, _ = cwp.tree_problems(CONTROL, strict=True)
    if not any("UNPATCHED" in p for p in problems):
        errs.append(f"the control tree does not read as compiling the unpatched wrapper ({problems or 'it reads clean'}), "
                    "so its run would not be the control it claims")
    else:
        print("  ok    the control tree compiles the unpatched wrapper (clap_wrapper_patch_check's BUILT rule)")
    for inactive in ORDERS:
        order = name_of[inactive]
        before = "--inactive: no setupProcessing" if inactive else "setActive(true) -> ok"
        out = work / f"{tag[inactive]}.control.chunk"
        out.unlink(missing_ok=True)
        rc, text = bench(exe, CONTROL / BUNDLE, chunk, out, inactive)
        sig = -rc if isinstance(rc, int) and rc < 0 else None
        died = sig in (signal.SIGSEGV, signal.SIGBUS) and before in text and "setState(" not in text
        name = signal.Signals(sig).name if sig else f"exit {rc}"
        if died:
            print(f"  PASS  control CONTROL {order}: the unpatched wrapper dies in setState ({name})")
        else:
            errs.append(f"control read green: CONTROL {order} did not die in setState on SIGSEGV/SIGBUS ({name}), so the "
                        f"drive cannot see the crash:\n{text}")

    # PLANT (must fail, by the digest): the patched copy with an early exit inside the refresh loop, right after the
    # first setNormalized, on the handler being null (round 6's mutation, one line down). It does not crash and setState
    # returns kResultOk: only the controller's values can see it.
    patched_text = (tree / COPY).read_text(encoding="utf-8")
    planted = patched_text.replace(PLANT_AT, PLANT_AT + "\n" + PLANT_LINE, 1)
    if patched_text.count(PLANT_AT) != 1:
        errs.append(f"the plant has no single `{PLANT_AT.strip()}` to follow in the patched copy: update PLANT_AT")
        return report(errs)
    if not build_replaced(planted.encode("utf-8"), "the early-exit plant", errs):
        return report(errs)
    for inactive in ORDERS:
        if inactive not in want:
            continue
        order, hv = name_of[inactive], want[inactive]
        rc_h, text_h = bench(exe, CONTROL / BUNDLE, chunk, work / "scratch.chunk", inactive, handler_first=True)
        cv = values(text_h)
        if rc_h != 0 or cv is None or cv[:2] != hv[:2]:
            errs.append(f"PLANT {order} miscalibrated: its handler-first restore (exit {rc_h}, values {cv}) is not the "
                        f"patched tree's ({hv}), so a difference below would not be the early exit's alone:\n{text_h}")
            continue
        rc, text = bench(exe, CONTROL / BUNDLE, chunk, work / "scratch.chunk", inactive,
                         values=work / f"{tag[inactive]}.plant.values")
        lv = values(text)
        said = f"setState({len(data)} bytes) -> kResultOk" in text
        apart = diff_count(work / f"{tag[inactive]}.plant.values", work / f"{tag[inactive]}.handler-first.values")
        if rc == 0 and said and lv is not None and lv[1] != hv[1]:
            print(f"  PASS  control PLANT {order}: the early exit reads {apart} value(s) apart by the digest "
                  f"({lv[1]}, not {hv[1]}), with exit 0 and setState -> kResultOk")
        else:
            errs.append(f"control read green: PLANT {order} (exit {rc}, setState kResultOk "
                        f"{'printed' if said else 'NOT printed'}, values {lv}) did not read apart from the handler-first "
                        f"restore by the digest:\n{text}")
    return report(errs)


def report(errs):
    for e in errs:
        print(f"  FAIL  {e}")
    if errs:
        print(f"vst3_restore_order_check: RED ({len(errs)} problem(s))")
        return 1
    print("vst3_restore_order_check: GREEN (the patched VST3 restores a chunk with no handler set, active and inactive, "
          "and its controller then reads every value as a handler-first restore; the unpatched control dies in setState "
          "in both; the early-exit plant reads apart by the digest in both)")
    return 0

if __name__ == "__main__":
    sys.exit(main())
