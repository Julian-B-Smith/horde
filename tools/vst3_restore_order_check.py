#!/usr/bin/env python3
"""vst3_restore_order_check -- a VST3 host that restores a chunk before it sets a component handler gets the chunk
restored, not a crash (B714 S2, ADR-418 r6 and r7).

WIRED: ./verify full (after rack_check and clap_wrapper_patch_check --built-preview, on the preview tree rack_check's
       part C built)

  python3 tools/vst3_restore_order_check.py

WHY. state_load asks the host to rescan its values before it returns (ADR-418 r6), so inside clap-wrapper's VST3
setState it reaches ClapAsVst3::param_rescan, which ends in componentHandler->restartComponent. The handler is set only
by setComponentHandler, and a VST3 host may call that after setState. Unpatched, that order crashes in setState (a null
dereference); libs/patches/clap-wrapper-vst3-rescan-null-handler.patch guards the call (ADR-418 r7).
tools/clap_wrapper_patch_check.py reads the patch, its wiring and the built trees' compile rules: text. This runs the
outcome: the built bundle, loaded the way a host loads it, restoring a chunk with no handler set.

THE DRIVE. tools/vst3_save_bench.cpp: CFBundle, bundleEntry, GetPluginFactory, createInstance, initialize with a host
context, then (default) setupProcessing and setActive, or (--inactive) neither, then setState, then getState. It never
calls setComponentHandler. Built here as the preview tree's own `vst3_save_bench` target, against that tree's VST3 SDK,
so a worktree with no build-release can run it.

THE CHUNK. The patched bundle's own fresh save, with its `preset N` line set to another preset, so the restore has
something to change: a restore that did nothing reads as the fresh save, not as the chunk.

ROWS, each order (active: setActive before setState; inactive: setState right after initialize):
  PATCHED   the bundle part C built: exit 0, `setState(<chunk size> bytes) -> kResultOk`, and getState right after
            returns the chunk byte for byte (and not the fresh save).
  CONTROL   (must fail) the same preview, configured from the patched tree's own cache into
            build-rack/preview-vst3-unpatched-control, with the build tree's copy of wrapasvst3.cpp replaced by the
            bare submodule's before the VST3 is built: the same bench run must die on SIGSEGV or SIGBUS, after the
            order's last step before setState printed and before any setState result. The control tree is first held to
            compile the unpatched file (clap_wrapper_patch_check's BUILT rule must read it UNPATCHED), so the control is
            what it claims. A control that does not die is a drive that cannot see the crash: red.
The control replaces the one file in its own tree rather than giving the preview CMakeLists a no-patch switch: the
product build gets no seam that builds the wrapper unpatched, and apply_patch.cmake refuses an empty list. If a
configure re-runs during the control's build it re-applies the patch, the control then does not die, and this reads red:
it fails closed. The control tree persists, so after its first build (minutes, -j4, niced) a run recompiles one file.

SKIPPED, never GREEN, only where rack_check's part C had no engine to build on (the same reason
clap_wrapper_patch_check --built-preview gives). A missing preview tree or bundle otherwise is RED: this runs right
after the build that makes them.

WHAT THIS DOES NOT SHOW. That Live restores a set this way: the human's Live check (tools/engine-preview/README.md). The
AU wrapper's rescan on an early restore (not measured). That restored values read right through a controller once a
handler is set: a scratch harness measured that (README), this reads the chunk back through getState only.
"""
import os
import pathlib
import re
import shutil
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


def cache_args(tree):
    """-D for every HORDE_* and FETCHCONTENT_SOURCE_DIR_* entry of the patched tree's cache: the control is configured
    as that tree was (engine export, libs, module trees, page, SDK sources), but for its label and its bank."""
    text = (tree / "CMakeCache.txt").read_text(encoding="utf-8", errors="replace")
    out = [f"-D{k}={v}" for k, v in CARRIED.findall(text) if k not in ("HORDE_PREVIEW_BANK_INC", "HORDE_PREVIEW_BUILD_LABEL")]
    libs = dict(CARRIED.findall(text)).get("HORDE_LIBS_DIR")
    return out, pathlib.Path(libs) if libs else None


def bench(exe, bundle, chunk, out, inactive):
    cmd = [str(exe)] + (["--inactive"] if inactive else []) + [str(bundle), str(chunk), str(out)]
    try:
        r = subprocess.run(cmd, capture_output=True, text=True, timeout=TIMEOUT)
    except subprocess.TimeoutExpired:
        return None, f"timed out after {TIMEOUT} s"
    return r.returncode, r.stdout + r.stderr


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
    shutil.copyfile(pristine, CONTROL / COPY)   # a new mtime, so make recompiles it
    if rack_check.run(["nice", "-n", "10", "cmake", "--build", str(CONTROL), "-j4", "--target", "horde-engine-preview_vst3"],
                      log_dir / "vst3-control.build.log") != 0:
        print(f"vst3_restore_order_check: RED: the control did not build ({log_dir / 'vst3-control.build.log'})")
        return 1
    problems, _ = cwp.tree_problems(CONTROL, strict=True)
    if not any("UNPATCHED" in p for p in problems):
        errs.append(f"the control tree does not read as compiling the unpatched wrapper ({problems or 'it reads clean'}), "
                    "so its run would not be the control it claims")
    else:
        print("  ok    the control tree compiles the unpatched wrapper (clap_wrapper_patch_check's BUILT rule)")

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

    for inactive in (False, True):
        order = "inactive (initialize, setState)" if inactive else "active (initialize, setActive, setState)"
        before = "--inactive: no setupProcessing" if inactive else "setActive(true) -> ok"
        out = work / f"{'inactive' if inactive else 'active'}.patched.chunk"
        out.unlink(missing_ok=True)
        rc, text = bench(exe, tree / BUNDLE, chunk, out, inactive)
        said = f"setState({len(data)} bytes) -> kResultOk" in text
        back = out.read_bytes() if out.is_file() else None
        if rc == 0 and said and back == data and back != saved:
            print(f"  ok    PATCHED {order}: exit 0, setState({len(data)} bytes) -> kResultOk, getState returns the chunk")
        else:
            errs.append(f"PATCHED {order}: exit {rc}, setState kResultOk {'printed' if said else 'NOT printed'}, getState "
                        f"{'missing' if back is None else 'the chunk' if back == data else 'the fresh save' if back == saved else 'other bytes'}:\n{text}")
        out = work / f"{'inactive' if inactive else 'active'}.control.chunk"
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

    for e in errs:
        print(f"  FAIL  {e}")
    if errs:
        print(f"vst3_restore_order_check: RED ({len(errs)} problem(s))")
        return 1
    print("vst3_restore_order_check: GREEN (the patched VST3 restores a chunk with no handler set, active and inactive; "
          "the unpatched control dies in setState in both)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
