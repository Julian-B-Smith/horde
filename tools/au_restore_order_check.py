#!/usr/bin/env python3
"""au_restore_order_check -- an AU host that sets a chunk as the plug-in's ClassInfo gets noErr and then reads every
restored value, the CLAP plug-in's own, through the wrapper's parameter store (B714 S2, ADR-418 r6 and r7, stage A
review round 8; the human: "Yes, check the AU in Live too").

WIRED: ./verify full (right after vst3_restore_order_check, on the preview tree rack_check's part C built)

  python3 tools/au_restore_order_check.py

WHY. state_load asks its host to rescan values before it returns (ADR-418 r6). Through clap-wrapper's AU that rescan
(WrapAsAUV2::param_rescan, libs/clap-wrapper/src/wrapasauv2.cpp) ignores its flags: it rebuilds the parameter list
(setupParameters, which writes each value into the AU's store) and sends ParameterList, ParameterInfo and ClassInfo
property changes, synchronously, while the host's SetProperty(ClassInfo) is still on the stack. tools/
vst3_restore_order_check.py drives only the VST3; this is its AU twin (round 8 reviewer finding: nothing checked the AU
path). It GATES what a host reads after the restore; it REPORTS, never gates, the notifications and their re-entry:
whether the rescan should behave otherwise is the lead's and the human's call, not this check's.

THE DRIVE. tools/au_restore_bench.cpp: the built .component's factory (CFBundle, the Info.plist's factoryFunction),
registered for this process only (AudioComponentRegister: nothing installed, the system registrar untouched), then
AudioComponentInstanceNew, AudioUnitInitialize (the wrapper activates the CLAP there; it refuses a ClassInfo set before
it), property listeners counting ParameterList, ParameterInfo and ClassInfo and how many fired inside SetProperty, then
SetProperty(ClassInfo) with the host's own fresh dictionary, its `data` the chunk, then AudioUnitGetParameter for every
id. THE CHUNK is vst3_restore_order_check's make_chunk, moved from what the AU holds before a restore (the instance's
own values, away="current"; the VST3 check's chunk moves from the info defaults its controller starts at, and the two
differ only at a two-step parameter whose value is not its default), and the CLAP-level
truth is tools/clap_state_bench.cpp's read of the same chunk on the same tree's .clap, activated as the AU is: an AU
value is a Float32, so the two are compared as Float32.

ROWS:
  BASELINE  a fresh AU (no SetProperty): exit 0, its parameter ids are the CLAP ids, each reads a fresh CLAP instance's
            value (the drive reads the values at all), and COVERAGE: each reads apart from the restored CLAP value, so
            a refresh skipped at any parameter reads apart below.
  RESTORE   the patched preview's AU, the chunk set: exit 0, SetProperty -> 0, no unread parameter, every value the
            restored CLAP value, and GetProperty(ClassInfo) after returns the chunk byte for byte. Its notification
            lines are printed verbatim (REPORTED).
  LISTENER  the same with the ClassInfo listener calling GetProperty(ClassInfo), as a host that saves on change would:
            the same requirements; the in-listener saves are printed verbatim with whether each returned the chunk
            (REPORTED). A listener nesting past 8 (a recursion) is red.
  NORESCAN  (must fail) the control tree's AU (vst3_restore_order_check's tree, configured from this tree's cache) with
            param_rescan returning at once: calibrated first (its fresh read is the patched fresh read), then the chunk
            set must give exit 0, SetProperty -> 0 and values apart from the restored CLAP values: the store is stale.
  TAIL      (must fail) the same with setupParameters skipping the store write of the LAST parameter on a rescan only
            (`piter == end` keeps the first build's): it must read apart at exactly that parameter's id.
The plants replace the control tree's copy of wrapasauv2.cpp (as vst3_restore_order_check replaces wrapasvst3.cpp
there), so the product build gets no seam; the copy persists planted until the next run writes it again.

SKIPPED, never GREEN, only where rack_check's part C had no engine to build on (vst3_restore_order_check's reason). A
missing preview tree or bundle otherwise is RED.

WHAT THIS DOES NOT SHOW. What Live does with a ClassInfo change sent while it is restoring, or whether it restores on
the main thread: the human's Live check (tools/engine-preview/README.md). A restore before AudioUnitInitialize: the
wrapper refuses it (RestoreState: kAudioUnitErr_Uninitialized), not measured here. A refused chunk: the wrapper's
RestoreState returns noErr whatever state_load returns (upstream), so an AU host is not told; not driven here.
"""
import pathlib
import re
import struct
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import clap_wrapper_patch_check as cwp  # after the path insert above: the preview tree's location
import rack_check  # after the path insert above: the build folder and its run()
import vst3_restore_order_check as vro  # after the path insert above: the chunk, the control tree, the rebuild

AU_BUNDLE = "assets/horde-engine-preview.component"
AU_COPY = "clap-wrapper-patched/clap-wrapper/src/wrapasauv2.cpp"
AU_RULE = re.compile(r"^(\S+wrapasauv2\.cpp\.o): (\S+wrapasauv2\.cpp)\s*$", re.M)
AU_TARGET = "horde-engine-preview_auv2"
AU_VALUES = re.compile(r"^au_restore_bench: values (\d+) digest ([0-9a-f]{16}) unread (\d+)$", re.M)
REPORTED = re.compile(r"^au_restore_bench: (notified .*|listener nesting .*|GetProperty\(ClassInfo\) in the listener.*)$", re.M)
RESCAN_AT = "void WrapAsAUV2::param_rescan(clap_param_rescan_flags flags)\n{\n"
STORE_AT = "          Globals()->SetParameter(paraminfo.id, result);"
STORE_TAIL = "          if (piter == _parametertree.end() || i + 1 != numparams) Globals()->SetParameter(paraminfo.id, result);"


def au_bench(exe, bundle, chunk, values=None, save=None, in_listener=False):
    cmd = [str(exe)] + (["--save-in-listener"] if in_listener else []) + [str(bundle), str(chunk)] + \
        ([str(values)] if values else []) + ([str(save)] if save else [])
    try:
        r = subprocess.run(cmd, capture_output=True, text=True, timeout=vro.TIMEOUT, env=vro.quiet_env())
    except subprocess.TimeoutExpired:
        return None, f"timed out after {vro.TIMEOUT} s"
    return r.returncode, r.stdout + r.stderr


def fnv(data):
    """FNV-1a 64 of bytes, as the benches print it."""
    h = 1469598103934665603
    for c in data:
        h = ((h ^ c) * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    return f"{h:016x}"


def f32(text):
    return struct.unpack("f", struct.pack("f", float(text)))[0]


def apart(au, clap):
    """The ids an AU dump and a CLAP dump read apart as Float32, in the CLAP dump's order (an id one lacks is apart)."""
    a = dict(vro.dump(au))
    return [k for k, v in vro.dump(clap) if k not in a or f32(a[k]) != f32(v)]


def main():
    tree, why = cwp.preview_tree()
    if tree is None:
        print(f"KIT-GATE skipped: no preview engine ({why}); nothing was measured")   # read by the kit's receipt (`gate`)
        print(f"au_restore_order_check: SKIPPED ({why}); rack_check's part C did not run either")
        return 0
    if not (tree / "CMakeCache.txt").is_file() or not (tree / AU_BUNDLE).is_dir():
        print(f"au_restore_order_check: RED: {tree} has no configured tree with {AU_BUNDLE} (rack_check's part C builds it)")
        return 1
    log = rack_check.BUILD / "au-bench.build.log"
    # The AU target too, a no-op after part C: a configure re-run since (a CMakeLists edit) rewrites the bundle's
    # Info.plist without its AudioComponents, which only the AU target's build helper writes back (measured round 8).
    if not vro.build_tools(tree, ("au_restore_bench", "clap_state_bench", AU_TARGET), log):
        print(f"au_restore_order_check: RED: au_restore_bench, clap_state_bench or {AU_TARGET} did not build ({log})")
        return 1
    exe = tree / "au_restore_bench"
    work = rack_check.BUILD / "au-restore-order"
    work.mkdir(parents=True, exist_ok=True)
    chunk, real, clap_v, why = vro.make_chunk(tree, tree / "clap_state_bench", work, away="current")
    if chunk is None:
        print(f"au_restore_order_check: RED: {why}")
        return 1
    data = chunk.read_bytes()
    clap_fresh = work / "clap.fresh.values"
    last = [k for k, _ in vro.dump(clap_fresh)][-1]
    errs = []

    # BASELINE: a fresh AU reads the CLAP ids and a fresh CLAP instance's values, and every one apart from the restore.
    rc, text = au_bench(exe, tree / AU_BUNDLE, "-", values=work / "au.fresh.values")
    fv = AU_VALUES.search(text)
    ids = {k for k, _ in vro.dump(work / "au.fresh.values")}
    off_fresh = apart(work / "au.fresh.values", clap_fresh)
    covered = apart(work / "au.fresh.values", clap_v)
    if rc != 0 or fv is None or ids != real or off_fresh:
        print(f"au_restore_order_check: RED: BASELINE: the fresh AU (exit {rc}) reads {len(ids)} ids "
              f"({'the CLAP ids' if ids == real else 'NOT the CLAP ids'}), {len(off_fresh)} of them not a fresh CLAP "
              f"instance's ({off_fresh[:12]}):\n{text}")
        return 1
    if len(covered) != len(real):
        print(f"au_restore_order_check: RED: control read green: BASELINE COVERAGE: a fresh AU reads {len(covered)} of "
              f"{len(real)} values apart from the restored CLAP values, so a refresh skipped elsewhere could not read "
              "apart")
        return 1
    print(f"  ok    BASELINE: a fresh AU reads the {len(real)} CLAP ids at a fresh CLAP instance's values (digest "
          f"{fv.group(2)}), every one apart from the restored CLAP value (COVERAGE)")

    # RESTORE and LISTENER: the patched preview's AU.
    for row, in_listener in (("RESTORE", False), ("LISTENER", True)):
        vals, back = work / f"au.{row.lower()}.values", work / f"au.{row.lower()}.chunk"
        back.unlink(missing_ok=True)
        rc, text = au_bench(exe, tree / AU_BUNDLE, chunk, values=vals, save=back, in_listener=in_listener)
        rv = AU_VALUES.search(text)
        said = f"SetProperty(ClassInfo, {len(data)} bytes) -> 0" in text
        off = apart(vals, clap_v)
        got = back.read_bytes() if back.is_file() else None
        for line in REPORTED.findall(text):
            print(f"  REPORTED {row}: {line}")
        if in_listener:
            saves = re.findall(r"in the listener, (inside|outside) SetProperty -> (-?\d+), data (\d+) bytes digest "
                               r"([0-9a-f]{16})", text)
            for where, r, n, d in saves:
                print(f"  REPORTED {row}: the in-listener save, {where} SetProperty, returned {r} with "
                      f"{'the chunk, byte for byte by its digest' if d == fnv(data) else f'{n} bytes, NOT the chunk'}")
            if not saves:
                print(f"  REPORTED {row}: no ClassInfo notification fired, so no in-listener save was made")
        if "RECURSION" in text:
            errs.append(f"{row}: the listener recursed past 8 levels:\n{text}")
        if rc == 0 and said and rv is not None and rv.group(3) == "0" and not off and got == data:
            print(f"  ok    {row}: exit 0, SetProperty(ClassInfo, {len(data)} bytes) -> 0, every one of the "
                  f"{rv.group(1)} AU values the restored CLAP value (digest {rv.group(2)}), and the ClassInfo after "
                  "is the chunk")
        else:
            errs.append(f"{row}: exit {rc}, SetProperty -> 0 {'printed' if said else 'NOT printed'}, values {rv and rv.groups()}, "
                        f"{len(off)} apart from the restored CLAP values ({off[:12]}), ClassInfo after "
                        f"{'missing' if got is None else 'the chunk' if got == data else f'{len(got)} other bytes'}:\n{text}")

    # NORESCAN and TAIL (must fail): the control tree's AU, its wrapasauv2.cpp planted.
    if not vro.configure_control(tree, errs):
        return report(errs)
    patched = (tree / AU_COPY).read_text(encoding="utf-8")
    if patched.count(RESCAN_AT) != 1 or patched.count(STORE_AT) != 1:
        errs.append("the AU plants have no single anchor in the patched copy: update RESCAN_AT / STORE_AT")
        return report(errs)
    want_fresh = fv.group(2)
    plants = (("NORESCAN", "the no-rescan AU plant", patched.replace(RESCAN_AT, RESCAN_AT + "  return;\n", 1), None),
              ("TAIL", "the tail-store AU plant", patched.replace(STORE_AT, STORE_TAIL, 1), [last]))
    for row, what, planted, only in plants:
        if not vro.build_replaced(planted.encode("utf-8"), what, errs, copy=AU_COPY, rule=AU_RULE, target=AU_TARGET):
            return report(errs)
        rc, text = au_bench(exe, vro.CONTROL / AU_BUNDLE, "-")
        cv = AU_VALUES.search(text)
        if rc != 0 or cv is None or cv.group(2) != want_fresh:
            errs.append(f"{row} miscalibrated: its fresh read (exit {rc}, digest {cv and cv.group(2)}) is not the "
                        f"patched AU's ({want_fresh}), so a difference below would not be the plant's alone:\n{text}")
            continue
        vals = work / f"au.{row.lower()}.values"
        rc, text = au_bench(exe, vro.CONTROL / AU_BUNDLE, chunk, values=vals)
        said = f"SetProperty(ClassInfo, {len(data)} bytes) -> 0" in text
        off = apart(vals, clap_v)
        where = "" if only is None or off == only else f"; it must read apart at the last id {only[0]} alone, not {off[:12]}"
        if rc == 0 and said and off and not where:
            print(f"  PASS  control {row}: {what} reads {len(off)} value(s) apart from the restored CLAP values"
                  f"{f', id {off[0]}, the last parameter' if only else ''}, with exit 0 and SetProperty -> 0")
        else:
            errs.append(f"control read green: {row} (exit {rc}, SetProperty -> 0 {'printed' if said else 'NOT printed'}, "
                        f"{len(off)} apart) did not read apart from the restored CLAP values{where}:\n{text}")
    return report(errs)


def report(errs):
    for e in errs:
        print(f"  FAIL  {e}")
    if errs:
        print(f"au_restore_order_check: RED ({len(errs)} problem(s))")
        return 1
    print("au_restore_order_check: GREEN (the patched AU takes the chunk as its ClassInfo with noErr and then reads "
          "every value as the CLAP plug-in does, with a host saving inside the notification too; the no-rescan and "
          "tail-store plants read apart; notifications REPORTED above, not gated)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
