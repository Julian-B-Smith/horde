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
only: a text rule can be dodged by another spelling (two review rounds found one each); the outcome over every real
parameter cannot (round 8: BASELINE's COVERAGE holds the chunk to move each one, so a skip at any loop position reads
apart).

THE DRIVE. tools/vst3_save_bench.cpp: CFBundle, bundleEntry, GetPluginFactory, createInstance, initialize with a host
context, then (default) setupProcessing and setActive, or (--inactive) neither, then setState, then its stub component
handler (--handler-first: the handler before setState instead), then IEditController::getParamNormalized for every
parameter, printed as a count and a digest with the handler's restartComponent count, then getState. Built here as the
preview tree's own `vst3_save_bench` target, against that tree's VST3 SDK, so a worktree with no build-release can run
it.

THE CHUNK (make_chunk, shared with tools/au_restore_order_check.py). Every value the drive's wrapper holds before the
restore, moved (round 8, reviewer finding: the old chunk, a fresh save naming another preset, moved 34 values, all in
the first 298 of the 358 real loop positions, so a skip placed after them read green). tools/clap_state_bench.cpp on
the preview's .clap loads a fresh save naming another preset (that moves Preset), then one params flush gives every
other parameter an absolute value (the farthest of its range's ends, quarters and middle) apart from both its value and
its info default where its range allows, and from the default where it does not (--away-from-default: a fresh VST3
controller holds the info defaults until a rescan, measured; see make_chunk); the chunk is its save, loaded and saved
once more (a fixed point: a state reloads to the same bytes, so getState can be held to return it). BASELINE's
COVERAGE then holds it to have moved every real value the VST3 controller held.

ROWS, each order (active: setActive before setState; inactive: setState right after initialize):
  BASELINE  the patched bundle, handler first: exit 0, setState -> kResultOk, every value read, at least one
            restartComponent (the drive reached the rescan). Its control, COVERAGE: a fresh instance (no setState) must
            read EVERY real parameter (the CLAP ids, not clap-wrapper's MIDI-mapping range) apart from it, so the
            count moved equals the real count and the highest moved loop position is the last real one; otherwise a
            refresh skipped anywhere the chunk did not move could not read apart.
  PATCHED   the bundle part C built, no handler at setState: exit 0, `setState(<chunk size> bytes) -> kResultOk`,
            getState right after returns the chunk byte for byte (and not the fresh save), and the controller reads
            every value as BASELINE does (count and digest equal). Round 9: also on a second input, round 7's chunk
            (the VST3's own fresh save naming another preset, the rename alone), against its own handler-first restore,
            whose digest must differ from a fresh instance's.
  NORMALISED (round 9) each input's handler-first restore, each order: every real parameter the controller reads is
            the CLAP plug-in's value for the same chunk loaded in the same order (tools/clap_state_bench.cpp, active
            or --inactive), normalised as the wrapper normalises it (--vst3-out: Vst3Parameter::asVst3Value's own
            expression, a stepped parameter at its float step, clamped as setNormalized clamps), compared exactly. So
            the outcome gate is held to the plug-in's values, not only to the wrapper agreeing with itself. Its control:
            a fresh controller must read apart from the same values, at every real parameter for the every-value
            chunk and at one at least for the rename.
  F1        (REPORTED, never gating; round 9) a fresh controller (no setState, active order) against the instance's own
            values normalised the same way: with no run loop, the drive's default, and with --pump 10 (CFRunLoop run
            10 x 20 ms right after setActive, so the wrapper's 10 ms idle timer runs onIdle and the plug-in's
            on_main_thread, as in a host with a run loop). The count apart is printed for each.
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
  TAIL      (must fail, by the digest; round 8, reviewer finding) the same, with the refresh's setNormalized made
            `if (componentHandler || <not the last real parameter>)`: a handler-conditional skip of the LAST real
            parameter only, the position the old chunk never moved. Calibrated the same way; then, no handler at
            setState, it must read apart by the digest at exactly one value, the last real parameter's.
  EDIT      (round 10, REPORTED; ADR-418 r9 and the human: "Let's make sure to remember to test the VST as well")
            vst3_save_bench --leg, one edit of each parameter kind (pick_edits), normalised as the wrapper does: a host's
            value change made while the component is not processing, getState, then a reopened instance given that save;
            each edit reads KEPT, LOST (the fresh value) or RESTORED. setParamNormalized while inactive, then active, or
            processing with no process after it; a 0-sample process carrying IParameterChanges while inactive or
            active-but-not-processing (the wrapper answers kNotInitialized); setState after the edits. Its control,
            gated: a 0-sample process while processing must read every edit KEPT, or the drive cannot see a kept edit.
            The SDK gives setParamNormalized to the display only and process to the value (libs/patches/README.md's
            carry row and tools/engine-preview/README.md say why no VST3 carry was made).
            PINNED since round 11 (the human ruled round 10's open window "Find out first", ADR-418 r10: Live is
            measured before anything is patched): every other leg's verdicts, as measured, are gated EXPECTED values,
            so a change either way turns red and is looked at; their lines say "pinned pending the human's ruling",
            never PASS: setParamNormalized while inactive, inactive then setActive, and processing with no process
            call: every edit LOST; a 0-sample process while inactive or active-but-not-processing: process ->
            kNotInitialized and every edit LOST; setState after the edits: every edit RESTORED (ADR-418 r3, gated as
            the restore's order, not a pin).
  CALIBRATION (round 9's minor) CONTROL's BUILT calibration matches only a VST3-file problem; a fixture tree whose AU file
            alone is bare must not satisfy it, and one whose VST3 file alone is bare must.
  THE WINDOW LEGS (round 13; ADR-418 r3 for every window and page edit and r2, the save holds what the plug-in was
            sent; the human: "test the VST as well"). vst3_save_bench's window legs, horde's own window edit call and the
            page's value set reaching the wrapper's CLAP instance through the preview's test-only export; W a preset
            neither a fresh instance nor the chunk names, the page's set the continuous edit's key on a 0..1 row:
            WINDOW-THEN-SETSTATE (gated) the window's Preset W and the page's set with the component only initialised,
            no idle, setState with the chunk, getState: the chunk byte for byte. INACTIVE-WINDOW-EDIT (gated)
            setActive(true), setActive(false), the two edits, getState, a reopened instance: both KEPT (the VST3
            wrapper runs no idle while inactive, so horde's own save applies them). WINDOW-ACTIVE-UNPROCESSED PINNED
            (processing, no process call before getState) at its measured verdict, an OPEN HOLE pending the human's
            ruling: ADR-418 r2 names a queued edit, and r10 ruled on the host's edits, not horde's queue (round 14).
  HORDE'S PLANTS (round 13, must fail) the patched wrapper with the control tree's preview-impl compiled with smoke.cpp's
            plant define (build_horde_planted, the define in its flags.make): EDIT-BEATS-RESTORE reads
            WINDOW-THEN-SETSTATE red (getState is not the chunk) and INACTIVE-WINDOW-EDIT green; SAVE-NO-DRAIN reads
            INACTIVE-WINDOW-EDIT LOST at both edits and WINDOW-THEN-SETSTATE green. The tree is unplanted after them.
The control replaces the one file in its own tree rather than giving the preview CMakeLists a no-patch switch: the
product build gets no seam that builds the wrapper unpatched or planted, and apply_patch.cmake refuses an empty list. If
a configure re-runs during a control's build it re-applies the patch, that control then does not die or read apart, and
this reads red: it fails closed. The control tree persists, so after its first build (minutes, -j4, niced) a run
recompiles one file three times (the control, the plant, the tail plant).

SKIPPED, never GREEN, only where rack_check's part C had no engine to build on (the same reason
clap_wrapper_patch_check --built-preview gives). A missing preview tree or bundle otherwise is RED: this runs right
after the build that makes them.

WHAT THIS DOES NOT SHOW. That Live restores a set this way: the human's Live check (tools/engine-preview/README.md). The
drive runs no idle (no run loop) in every gated row: the gap F1 measures is a fresh controller's before its first rescan,
which an activation's requested callback closes in a host whose run loop turns; F1's --pump row measures how much of it
is left after a few ticks, and gates nothing. The
AU wrapper's restore: tools/au_restore_order_check.py, beside this in ./verify full. That a host shows the restored values without the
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
AU_COPY_FOR_CALIB = "clap-wrapper-patched/" + cwp.AU_TARGET   # the patched tree's AU copy, for the calibration fixtures
CARRIED = re.compile(r"^((?:HORDE_|FETCHCONTENT_SOURCE_DIR_)\w+):\w+=(.*)$", re.M)
TIMEOUT = 300
VALUES = re.compile(r"^vst3_save_bench: values (\d+) digest ([0-9a-f]{16}) restarts (\d+)$", re.M)
# The plant's early exit: right after the refresh loop's first setNormalized, so the line above it is untouched and the
# text rule's old scan (signature to the first setNormalized, round 6) could not see it. The text rule is the backup;
# this plant is held red by the digest alone.
PLANT_AT = "          p->setNormalized(newval);"
PLANT_LINE = "          if (componentHandler == nullptr) return;"
# The tail plant: the reviewer's class (round 8), a handler-conditional skip the old chunk could not see, put at the one
# position it moved least, the last real parameter. param_index_for_clap_get_info is the CLAP index the parameter came
# from, so `+ 1 != count` is every real parameter but the last.
TAIL_LINE = ("          if (componentHandler || p->param_index_for_clap_get_info + 1 != "
             "_plugin->_ext._params->count(_plugin->_plugin)) p->setNormalized(newval);")
CLAP_BUNDLE = "assets/horde-engine-preview.clap"
# The edit legs (round 10): clap_param_info flags (clap/ext/params.h) and the order the kinds are picked in.
CLAP_STEPPED, CLAP_HIDDEN, CLAP_READONLY, CLAP_ENUM = 1 << 0, 1 << 2, 1 << 3, 1 << 16
KINDS = ("continuous", "stepped", "enum")
EDIT_AT = (0.37, 0.63, 0.21, 0.83)   # a continuous edit's place in its range, tried in order: not an end or a quarter
VST3_EDIT_LEGS = ("edit-inactive", "edit-inactive-process0", "edit-active-process0", "edit-inactive-then-active",
                  "edit-inactive-then-setstate", "edit-processing-unprocessed", "edit-processing-process0")
VST3_EDIT_CONTROL = "edit-processing-process0"
# Round 11 (ADR-418 r10, "Find out first"): every other edit leg's verdict and process result as measured on round 10,
# pinned pending the human's ruling on the Live check; edit-inactive-then-setstate is ADR-418 r3's order, gated.
VST3_EDIT_PINNED = {"edit-inactive": ("LOST", None), "edit-inactive-process0": ("LOST", "kNotInitialized"),
                    "edit-active-process0": ("LOST", "kNotInitialized"), "edit-inactive-then-active": ("LOST", None),
                    "edit-processing-unprocessed": ("LOST", None), "edit-inactive-then-setstate": ("RESTORED", None)}
VST3_EDIT = re.compile(r"^vst3_save_bench: edit (\d+) set (\S+) shows (\S+) reopen (\S+)$", re.M)
VST3_PROCESS = re.compile(r"^vst3_save_bench: process\(0 samples, \d+ changes\) -> (\w+)$", re.M)
CLAP_VALUES = re.compile(r"^clap_state_bench: params (\d+) digest ([0-9a-f]{16}) rescans (\d+)$", re.M)
# Round 13 (ADR-418 r2 and r3): the window's and the page's own edits (vst3_save_bench's window legs), and horde's own
# must-fail builds in the control tree's copy of preview-impl (smoke.cpp's preview-plant-edit-beats-restore and
# preview-plant-save-no-drain, the same defines), so a plant reads red in the CLAP, the AU and the VST3 alike. The define
# goes into that target's flags.make (its CXX_DEFINES line), never into a CMakeLists: the product build gets no seam. A
# configure re-run rewrites flags.make without it, and the plant's leg then reads green, so the check fails closed;
# configure_control strips any plant left by an interrupted run before a control is built.
IMPL_FLAGS = "CMakeFiles/preview-impl.dir/flags.make"
IMPL_OBJECT = "CMakeFiles/preview-impl.dir/preview_plugin.cpp.o"
PLANT_DEFINE = re.compile(r" -DHORDE_PREVIEW_PLANT_\w+")
EDIT_BEATS_RESTORE = "HORDE_PREVIEW_PLANT_EDIT_BEATS_RESTORE"
SAVE_NO_DRAIN = "HORDE_PREVIEW_PLANT_SAVE_NO_DRAIN"
VST3_WINDOW = re.compile(r"^vst3_save_bench: (window|page) (\d+) set (\S+) reopen (UNREAD )?(\S+)$", re.M)
VST3_QUEUED = re.compile(r"^vst3_save_bench: (?:window edit|page receive)\(.*\) -> (.+)$", re.M)


def cache_args(tree):
    """-D for every HORDE_* and FETCHCONTENT_SOURCE_DIR_* entry of the patched tree's cache: the control is configured
    as that tree was (engine export, libs, module trees, page, SDK sources), but for its label and its bank."""
    text = (tree / "CMakeCache.txt").read_text(encoding="utf-8", errors="replace")
    out = [f"-D{k}={v}" for k, v in CARRIED.findall(text) if k not in ("HORDE_PREVIEW_BANK_INC", "HORDE_PREVIEW_BUILD_LABEL")]
    libs = dict(CARRIED.findall(text)).get("HORDE_LIBS_DIR")
    return out, pathlib.Path(libs) if libs else None


def bench(exe, bundle, chunk, out, inactive, handler_first=False, values=None, pump=0):
    cmd = [str(exe)] + (["--inactive"] if inactive else []) + (["--handler-first"] if handler_first else []) + \
        (["--pump", str(pump)] if pump else []) + \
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


def dump(f):
    """An id=value dump -> [(id, value text)] in the order written (a bench's own parameter order); [] if missing."""
    return [tuple(l.split("=", 1)) for l in f.read_text().splitlines() if "=" in l] if f.is_file() else []


def diff_count(a, b):
    """How many parameters two id=value dumps read apart (a missing dump reads as every line apart)."""
    x, y = dict(dump(a)), dict(dump(b))
    return sum(x.get(k) != y.get(k) for k in set(x) | set(y))


def apart_ids(a, b):
    """The ids two dumps read apart, in a's order."""
    y = dict(dump(b))
    return [k for k, v in dump(a) if y.get(k) != v]


def coverage(fresh, restored, real):
    """COVERAGE: '' when the restored dump moves every real id the fresh dump holds and the highest moved position is
    the last real one; otherwise the named reason. `real` is the CLAP ids (clap_state_bench's dump)."""
    rows = dump(fresh)
    want = dict(dump(restored))
    pos = [i for i, (k, _) in enumerate(rows) if k in real]
    moved = [i for i in pos if want.get(rows[i][0]) != rows[i][1]]
    if len(pos) != len(real):
        return f"the fresh dump holds {len(pos)} of the {len(real)} real (CLAP) ids"
    if len(moved) != len(real) or not moved or moved[-1] != pos[-1]:
        still = [rows[i][0] for i in pos if i not in set(moved)]
        return (f"the chunk moves {len(moved)} of {len(real)} real values (highest moved position "
                f"{moved[-1] if moved else None}, last real {pos[-1] if pos else None}); unmoved ids {still[:12]}"
                f"{' ...' if len(still) > 12 else ''}: a refresh skipped there could not read apart")
    return ""


def clap_bench(exe, bundle, chunk, out, values=None, inactive=False, set_all=None, vst3_out=None, info_out=None):
    """set_all: None, or the value --set-all avoids first: "default" (--away-from-default) or an id=value file
    (--away-from). vst3_out: also write the values as clap-wrapper's VST3 controller normalises them. info_out: also
    write each parameter's params_get_info (id, flags, min, max, name)."""
    flags = [] if not set_all else ["--set-all", "--away-from-default"] if set_all == "default" else \
        ["--set-all", "--away-from", str(set_all)]
    flags += ["--vst3-out", str(vst3_out)] if vst3_out else []
    flags += ["--info-out", str(info_out)] if info_out else []
    cmd = [str(exe)] + (["--inactive"] if inactive else []) + flags + \
        [str(bundle), str(chunk), str(out)] + ([str(values)] if values else [])
    try:
        r = subprocess.run(cmd, capture_output=True, text=True, timeout=TIMEOUT, env=quiet_env())
    except subprocess.TimeoutExpired:
        return None, f"timed out after {TIMEOUT} s"
    return r.returncode, r.stdout + r.stderr


def quiet_env():
    """The benches' environment: HOME under the build folder, so the plug-in's session log is never the human's."""
    home = rack_check.BUILD / "restore-order-home"
    home.mkdir(parents=True, exist_ok=True)
    return dict(os.environ, HOME=str(home))


def make_chunk(tree, exe, work, away="default"):
    """THE CHUNK (module docstring) -> (chunk path, the CLAP ids, the restored CLAP dump, '') or (None, None, None,
    the named reason). Deterministic: the same preview tree makes the same bytes.

    The order is load, then edit: a fresh instance's save naming another preset is loaded (the instance then holds that
    preset), --set-all edits every value on it, and the save is loaded and saved once more. A save writes a row only
    where it differs from the preset it names, so an edit made BEFORE the rename (round 8's first try) that kept a
    row's value was not written, and the rename then loaded the other preset's value there; edited after it, every row
    the restore gives is the edit's.

    `away`: what the drive's wrapper holds before a restore, the value every edit avoids first. "default", this
    check's: clap-wrapper's VST3 controller holds each parameter's info default until a rescan (measured round 8: a
    fresh controller read 49 parameters apart from the instance's own values; three two-step ones, 4352, 4367 and
    20489, sat at their default where the instance holds the other step, so a chunk moved from the instance's values
    left them where the controller started). "current", tools/au_restore_order_check.py's: the AU's store holds a fresh
    instance's own values, and the restored CLAP read must move from that read at every parameter. The two chunks
    differ only at parameters with no value apart from all of them.

    The save format this describes (a row only where it differs from the named preset) is the one ADR-418 r5 replaces:
    r5's self-contained save writes every value absolute, so once it lands the rename alone moves only Preset and the
    edit after it is what moves the rest. Re-read this when r5's chunk version lands."""
    bundle = tree / CLAP_BUNDLE
    fresh_c, fresh_v, named, set_c, chunk, clap_v = (work / n for n in (
        "clap.fresh.chunk", "clap.fresh.values", "clap.named.chunk", "clap.set.chunk", "restore.chunk",
        "clap.restored.values"))
    rc, text = clap_bench(exe, bundle, "-", fresh_c, fresh_v)
    if rc != 0 or CLAP_VALUES.search(text) is None or not fresh_c.is_file():
        return None, None, None, f"clap_state_bench did not read and save a fresh instance (exit {rc}):\n{text}"
    saved = fresh_c.read_bytes()
    m = re.search(rb"^preset (\d+)$", saved, re.M)
    if not m:
        return None, None, None, (f"the fresh save has no `preset N` line to change ({saved[:80]!r}); the chunk "
                                  "format moved: update THE CHUNK here")
    other = b"3" if m.group(1) != b"3" else b"2"
    named.write_bytes(saved[:m.start(1)] + other + saved[m.end(1):])
    rc, text = clap_bench(exe, bundle, named, set_c, inactive=True, set_all="default" if away == "default" else fresh_v)
    if rc != 0 or "-> true" not in text or not set_c.is_file():
        return None, None, None, f"clap_state_bench --set-all did not load the named save and save (exit {rc}):\n{text}"
    rc, text = clap_bench(exe, bundle, set_c, chunk, clap_v)
    if rc != 0 or "-> true" not in text or not chunk.is_file():
        return None, None, None, f"clap_state_bench did not load and save the edited chunk (exit {rc}):\n{text}"
    real = [k for k, _ in dump(fresh_v)]
    apart = apart_ids(fresh_v, clap_v)
    if away == "current" and len(apart) != len(real):
        still = sorted(set(real) - set(apart))
        return None, None, None, (f"the chunk moves {len(apart)} of {len(real)} CLAP values from a fresh instance's "
                                  f"(unmoved ids {still[:12]}): --set-all or the preset rename no longer moves them all")
    print(f"  ok    the chunk: a fresh save naming preset {other.decode()} (not {m.group(1).decode()}), every value "
          f"edited on it away from the {'info default' if away == 'default' else 'fresh value'} first, saved again "
          f"({chunk.stat().st_size} bytes): {len(apart)} of the {len(real)} CLAP values moved from a fresh instance's")
    return chunk, set(real), clap_v, ""


def param_info(f):
    """clap_state_bench --info-out -> [(id, flags, min, max, name)], in params_get_info order."""
    out = []
    for line in f.read_text().splitlines() if f.is_file() else []:
        i, fl, lo, hi, name = line.split(" ", 4)
        out.append((i, int(fl), float(lo), float(hi), name))
    return out


def kind_of(flags):
    return "enum" if flags & CLAP_ENUM else "stepped" if flags & CLAP_STEPPED else "continuous"


def pick_edits(info, avoid):
    """THE EDITS (round 10): one parameter of each kind (continuous, stepped, enum), the first in params_get_info order
    that is neither hidden nor read-only, is not Preset (a Preset value is a preset change, not an edit), has, if
    stepped or enum, at least three values, and has a value apart (as Float32, the AU's type) from what every dump in
    `avoid` reads there (a fresh instance's and the restored chunk's). -> [(id, kind, plain value, min, max)], or []
    if a kind has none. A continuous value sits at EDIT_AT of its range, a stepped or enum one on a step."""
    import struct

    def f32(x):
        return struct.unpack("f", struct.pack("f", float(x)))[0]
    reads = [dict(dump(a)) for a in avoid]
    picks = []
    for kind in KINDS:
        for i, fl, lo, hi, name in info:
            if kind_of(fl) != kind or fl & (CLAP_HIDDEN | CLAP_READONLY) or name == "Preset":
                continue
            if kind == "continuous":
                cands = [lo + (hi - lo) * a for a in EDIT_AT]
            else:
                cands = [float(v) for v in range(int(lo), int(hi) + 1)] if int(hi) - int(lo) >= 2 else []
            taken = {f32(r[i]) for r in reads if i in r}
            v = next((c for c in cands if f32(c) not in taken), None)
            if v is not None:
                picks.append((i, kind, v, lo, hi))
                break
        else:
            return []
    return picks


def vst3_norm(kind, v, lo, hi):
    """A plain value as clap-wrapper's VST3 parameter normalises it (Vst3Parameter::asVst3Value, as
    clap_state_bench --vst3-out writes it): stepped and enum floor(v - min) / steps, steps the range as an int."""
    import math
    if kind != "continuous":
        return math.floor(v - lo) / int(hi - lo)
    return (v - lo) / (hi - lo)


def vst3_unpatched(problems):
    """CONTROL's calibration: a BUILT problem naming the VST3 file unpatched (`compiles the UNPATCHED wrapper
    <...>wrapasvst3.cpp (...`). The AU file's problem reads `UNPATCHED AU wrapper` and must not satisfy it (stage A
    review round 9's minor: `"UNPATCHED" in p` matched it, so a control tree whose AU file alone was planted passed)."""
    return any("compiles the UNPATCHED wrapper " in p and "wrapasvst3.cpp (" in p for p in problems)


def calibration_fixture(base, vst3_src, au_src):
    """A fixture build tree, as Unix Makefiles writes one, compiling the two named wrapper files (absolute paths), each
    object fresh: for the calibration's own must-fail controls, no build."""
    import shutil
    if base.exists():
        shutil.rmtree(base)
    d = base / "CMakeFiles/x.dir"
    d.mkdir(parents=True)
    rules = []
    for src in (vst3_src, au_src):
        obj = d / (pathlib.Path(src).name + ".o")
        obj.write_bytes(b"")
        rules.append(f"{obj}: {src}\n")
    (d / "build.make").write_text("".join(rules), encoding="utf-8")
    return base


def normalised_apart(controller, clap_vst3, real):
    """The real ids a controller dump reads apart from clap_state_bench's --vst3-out of the CLAP values (exact, both
    %.17g of a double), in the controller dump's order; an id the controller lacks is apart."""
    c, want = dict(dump(controller)), dict(dump(clap_vst3))
    return [k for k in want if k in real and c.get(k) != want[k]]


def build_tools(tree, targets, log):
    """Each bench target built in `tree`, one make each. A make that re-runs the configure first (the CMakeLists moved)
    resolved its targets before the configure added a new one ("No rule to make target"): that one make is run once
    more, and any other failure, or a second, is a failed build."""
    for t in targets:
        cmd = ["nice", "-n", "10", "cmake", "--build", str(tree), "-j4", "--target", t]
        if rack_check.run(cmd, log) != 0 and ("No rule to make target" not in log.read_text(errors="replace")
                                              or rack_check.run(cmd, log) != 0):
            return False
    return True


def plant_impl(defines):
    """The control tree's preview-impl flags with exactly `defines` among horde's plants (none: unplanted). On a change
    the target's objects are aged, as build_replaced ages the wrapper's, so the next build of anything linking it
    recompiles them. -> the flags.make problem, or ''."""
    flags = CONTROL / IMPL_FLAGS
    if not flags.is_file():
        return f"no {flags} (the control tree is not configured)"
    text = flags.read_text(encoding="utf-8")
    m = re.search(r"^CXX_DEFINES = (.*)$", text, re.M)
    if not m:
        return f"no CXX_DEFINES line in {flags}: update plant_impl"
    planted = text[:m.start(1)] + PLANT_DEFINE.sub("", m.group(1)) + "".join(f" -D{d}" for d in defines) + text[m.end(1):]
    if planted != text:
        flags.write_text(planted, encoding="utf-8")
        t = flags.stat().st_mtime - 2
        for o in flags.parent.rglob("*.o"):
            os.utime(o, (t, t))
    return ""


def build_horde_planted(defines, content, what, errs, copy=COPY, rule=cwp.RULE, target="horde-engine-preview_vst3"):
    """The control tree with preview-impl compiled with horde's plant `defines` and its wrapper copy `content` (the
    patched one, or a wrapper plant), `target` rebuilt; then held to be that build: the flags still name the defines (a
    configure since would have dropped them) and the plug-in's object is newer than the flags."""
    why = plant_impl(defines)
    if why:
        errs.append(f"{what}: {why}")
        return False
    if not build_replaced(content, what, errs, copy=copy, rule=rule, target=target):
        return False
    flags, obj = CONTROL / IMPL_FLAGS, CONTROL / IMPL_OBJECT
    held = all(f" -D{d}" in flags.read_text(encoding="utf-8") for d in defines)
    if not held or not obj.is_file() or obj.stat().st_mtime < flags.stat().st_mtime:
        errs.append(f"the control tree's preview-impl is not built with {defines} ({what}): the flags "
                    f"{'name them' if held else 'lost them (a configure ran)'}, its object "
                    f"{'is older than the flags' if obj.is_file() else 'is missing'}, so its run would not be the plant it claims")
        return False
    print(f"  ok    the control tree's preview-impl rebuilt with {' '.join(defines) or 'no plant'} ({what})")
    return True


def window_verdicts(text, fresh_plain, restored_plain=None):
    """A window leg's reopened plain values -> [(kind, id, verdict)]: KEPT (the value the step set), LOST (a fresh
    instance's), RESTORED (the restored chunk's) or OTHER, compared as doubles (the CLAP instance's own values)."""
    out = []
    for kind, i, set_, unread, got in VST3_WINDOW.findall(text):
        g = float(got)
        out.append((kind, i, "UNREAD" if unread else "KEPT" if g == float(set_) else "LOST" if i in fresh_plain and g == float(fresh_plain[i])
                    else "RESTORED" if restored_plain and i in restored_plain and g == float(restored_plain[i]) else f"OTHER ({got})"))
    return out


def configure_control(tree, errs):
    """The control tree (CONTROL), configured from the patched tree's own cache. True if it configured. Any horde
    plant an interrupted run left in its preview-impl is stripped first (plant_impl)."""
    args, libs = cache_args(tree)
    CONTROL.mkdir(parents=True, exist_ok=True)
    bank = tree / "generated/bank_embedded.inc"
    # No build type here, as rack_check's part D: tools/engine-preview/CMakeLists.txt defaults to Release itself, as
    # the patched tree (build.sh's Release) is built.
    cfg = ["cmake", "-S", str(cwp.ROOT / "tools/engine-preview"), "-B", str(CONTROL), "-G", "Unix Makefiles",
           "-DHORDE_PREVIEW_BUILD_LABEL=unpatched-wrapper control"] + args
    if bank.is_file():
        cfg.append(f"-DHORDE_PREVIEW_BANK_INC={bank}")   # the bank part C levelled: the same data, not levelled again
    log = rack_check.BUILD / "vst3-control.configure.log"
    if rack_check.run(cfg, log) != 0:
        errs.append(f"the control did not configure ({log})")
        return False
    why = plant_impl(())
    if why:
        errs.append(f"the control's preview-impl: {why}")
        return False
    return True


def build_replaced(content, what, errs, copy=COPY, rule=cwp.RULE, target="horde-engine-preview_vst3"):
    """The control tree with its copy of a wrapper file (wrapasvst3.cpp unless told) replaced by `content`, `target`
    rebuilt, and the file's object held to be newer than the file written (so the bundle run next is that file's, not
    the last build's)."""
    dst = CONTROL / copy
    dst.write_bytes(content)
    objs = [CONTROL / o for bm in CONTROL.rglob("build.make") for o, _ in rule.findall(bm.read_text(errors="replace"))]
    # A new mtime is not enough: make compares whole seconds here, and the plant is written within a second of the
    # control's build (measured: the plant's object read older than its file, and make had not rebuilt it). The old
    # object is aged instead, so make must recompile it.
    m = dst.stat().st_mtime - 2
    for o in objs:
        if o.is_file():
            os.utime(o, (m, m))
    log = rack_check.BUILD / "vst3-control.build.log"
    if rack_check.run(["nice", "-n", "10", "cmake", "--build", str(CONTROL), "-j4", "--target", target], log) != 0:
        errs.append(f"the control tree did not build with {what} ({log})")
        return False
    if dst.read_bytes() != content or not objs or any(not o.is_file() or o.stat().st_mtime < dst.stat().st_mtime for o in objs):
        errs.append(f"the control tree's wrapasvst3.cpp object is not built from {what} ({objs}), so its run would not "
                    "be the control it claims")
        return False
    print(f"  ok    the control tree rebuilt {target} with {what} (its object newer than the file)")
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
    if not build_tools(tree, ("vst3_save_bench", "clap_state_bench"), log_dir / "vst3-bench.build.log"):
        print(f"vst3_restore_order_check: RED: vst3_save_bench or clap_state_bench did not build "
              f"({log_dir / 'vst3-bench.build.log'})")
        return 1
    exe = tree / "vst3_save_bench"

    # The control: the same configure, the bare submodule's wrapasvst3.cpp in place of the patched copy.
    _, libs = cache_args(tree)
    pristine = (libs or cwp.ROOT / "libs") / "clap-wrapper/src/wrapasvst3.cpp"
    if not pristine.is_file():
        print(f"vst3_restore_order_check: RED: no bare clap-wrapper at {pristine} to build the control from")
        return 1
    if not cwp.rule_guarded(pristine.read_text(encoding="utf-8")):
        print("vst3_restore_order_check: RED: the bare wrapper already guards param_rescan's handler call, so no "
              "unpatched control can be built (the patch's REMOVAL CONDITION: see clap_wrapper_patch_check UPSTREAM)")
        return 1
    if not configure_control(tree, errs):
        return report(errs)

    # The chunk (make_chunk): every value moved. `saved`, the VST3's own fresh save, is what a restore that did nothing
    # would give back.
    work = rack_check.BUILD / "vst3-restore-order"
    work.mkdir(parents=True, exist_ok=True)
    fresh = work / "fresh.chunk"
    rc, text = bench(exe, tree / BUNDLE, "-", fresh, inactive=False)
    if rc != 0 or not fresh.is_file():
        print(f"vst3_restore_order_check: RED: the fresh save did not run (exit {rc}):\n{text}")
        return 1
    saved = fresh.read_bytes()
    clap_exe = tree / "clap_state_bench"
    chunk, real, _, why = make_chunk(tree, clap_exe, work)
    if chunk is None:
        print(f"vst3_restore_order_check: RED: {why}")
        return 1
    data = chunk.read_bytes()
    # The second PATCHED input, round 7's chunk: the VST3's own fresh save with another preset named (the rename alone).
    m = re.search(rb"^preset (\d+)$", saved, re.M)
    if not m:
        print(f"vst3_restore_order_check: RED: the fresh save has no `preset N` line to change ({saved[:80]!r}); the "
              "chunk format moved: update the rename-only input here")
        return 1
    rename = work / "rename.chunk"
    rename.write_bytes(saved[:m.start(1)] + (b"3" if m.group(1) != b"3" else b"2") + saved[m.end(1):])

    # F1 (REPORTED, never gating): a fresh controller against the instance's own values, normalised as the wrapper
    # does, with no run loop (the drive's default) and after a few run-loop ticks past setActive (a host with a run
    # loop: the activation's requested callback reaches on_main_thread through the wrapper's idle timer).
    rc_c, text_c = clap_bench(clap_exe, tree / CLAP_BUNDLE, "-", work / "scratch.chunk", vst3_out=work / "clap.fresh.vst3")
    for pump in (0, 10):
        vf = work / f"active.fresh.pump{pump}.values"
        rc, text = bench(exe, tree / BUNDLE, "-", work / "scratch.chunk", False, values=vf, pump=pump)
        off = normalised_apart(vf, work / "clap.fresh.vst3", real) if rc == 0 and rc_c == 0 else None
        how = "no run loop" if not pump else f"CFRunLoop pumped {pump} x 20 ms after setActive"
        print(f"  REPORTED F1 ({how}): a fresh controller reads "
              f"{'(not measured: exit ' + str(rc) + '/' + str(rc_c) + ')' if off is None else len(off)} of the "
              f"{len(real)} real values apart from the instance's own, normalised as the wrapper does"
              f"{f' (ids {off[:8]}' + (' ...)' if len(off) > 8 else ')') if off else ''}")

    # PATCHED and the outcome's baseline, each order: the handler-first restore (the order the wrapper was written
    # for) is what the controller must read; a fresh instance must read apart from it, or the digest cannot see a
    # restore at all.
    ORDERS = (False, True)
    name_of = {False: "active (initialize, setActive, setState)", True: "inactive (initialize, setState)"}
    tag = {False: "active", True: "inactive"}
    want = {}
    for inactive in ORDERS:
        order = name_of[inactive]
        # THE SECOND INPUT, the rename-only chunk: the same PATCHED requirements against its own handler-first restore,
        # and both restores' controller values against the CLAP values of the same chunk loaded in the same order.
        fresh_f = work / f"{tag[inactive]}.fresh-for-normalised.values"
        fresh_v = values(bench(exe, tree / BUNDLE, "-", work / "scratch.chunk", inactive, values=fresh_f)[1])
        for label, inp in (("rename-only", rename), ("every-value", chunk)):
            idata = inp.read_bytes()
            hf = work / f"{tag[inactive]}.{label}.handler-first.values"
            cv3 = work / f"{tag[inactive]}.{label}.clap.vst3"
            rc_h, text_h = bench(exe, tree / BUNDLE, inp, work / "scratch.chunk", inactive, handler_first=True, values=hf)
            rc_c, text_c = clap_bench(clap_exe, tree / CLAP_BUNDLE, inp, work / "scratch.chunk", inactive=inactive,
                                      vst3_out=cv3)
            hv = values(text_h)
            off = normalised_apart(hf, cv3, real)
            if rc_h != 0 or rc_c != 0 or hv is None or f"setState({len(idata)} bytes) -> kResultOk" not in text_h or off:
                errs.append(f"NORMALISED {order}, {label}: the handler-first restore (exit {rc_h}, values {hv}) reads "
                            f"{len(off)} of the {len(real)} real values apart from the CLAP values of the same chunk "
                            f"(exit {rc_c}) normalised as the wrapper does ({off[:12]}):\n{text_h}\n{text_c}")
            else:
                print(f"  ok    NORMALISED {order}, {label}: the handler-first restore reads all {len(real)} real values "
                      "as the CLAP plug-in holds them, normalised as the wrapper does (stepped at its precision)")
            # Its control: a fresh controller (no setState) must read apart from the same CLAP values, at every real
            # parameter for the every-value chunk and at one at least for the rename, or NORMALISED could not see a
            # restore that did not happen.
            moved = normalised_apart(fresh_f, cv3, real)
            if len(moved) == (len(real) if label == "every-value" else max(len(moved), 1)):
                print(f"  PASS  control NORMALISED {order}, {label}: a fresh controller reads {len(moved)} of the "
                      f"{len(real)} real values apart from them")
            else:
                errs.append(f"control read green: NORMALISED {order}, {label}: a fresh controller reads only "
                            f"{len(moved)} of the {len(real)} real values apart from the chunk's CLAP values")
            if label != "rename-only" or hv is None:
                continue
            out = work / f"{tag[inactive]}.rename.patched.chunk"
            out.unlink(missing_ok=True)
            rc, text = bench(exe, tree / BUNDLE, inp, out, inactive, values=work / f"{tag[inactive]}.rename.patched.values")
            back = out.read_bytes() if out.is_file() else None
            pv = values(text)
            if rc == 0 and f"setState({len(idata)} bytes) -> kResultOk" in text and back == idata and pv is not None \
                    and pv[:2] == hv[:2] and fresh_v is not None and hv[1] != fresh_v[1]:
                print(f"  ok    PATCHED {order}, rename-only (round 7's chunk): exit 0, kResultOk, getState returns it, "
                      f"and the controller reads all {pv[0]} values as its handler-first restore (digest {pv[1]})")
            else:
                errs.append(f"PATCHED {order}, rename-only: exit {rc}, getState "
                            f"{'missing' if back is None else 'the chunk' if back == idata else 'other bytes'}, controller "
                            f"values {pv} against its handler-first {hv} (or that equals a fresh instance's):\n{text}")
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
        short = coverage(work / f"{tag[inactive]}.fresh.values", work / f"{tag[inactive]}.handler-first.values", real)
        if fv[1] == hv[1] or short:
            errs.append(f"control read green: BASELINE COVERAGE {order}: {short or 'the digests are equal'}")
            continue
        want[inactive] = hv
        print(f"  ok    BASELINE {order}: the handler-first restore reads {hv[0]} values (digest {hv[1]}, {hv[2]} "
              f"restartComponent); a fresh instance reads {apart} of them apart, every one of the {len(real)} real "
              f"parameters among them, the last real loop position included (COVERAGE)")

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

    # THE EDIT LEGS (round 10, REPORTED; ADR-418 r9 and the human: "Let's make sure to remember to test the VST as
    # well"): a host's value change made while the component is not processing, then getState, then a reopened instance
    # given that save. Each edit reads KEPT (the reopened controller reads the value the edit set), LOST (it reads the
    # fresh instance's value, the CLAP plug-in's own normalised) or the restored chunk's (RESTORED). The control,
    # edit-processing-process0 (the one channel the VST3 SDK gives a host to hand the processor a value, process,
    # here a 0-sample parameter flush while processing), must read KEPT at every edit, or the drive cannot see a kept
    # edit and every LOST below means nothing: that alone is gated.
    info = work / "clap.info"
    rc_i, text_i = clap_bench(clap_exe, tree / CLAP_BUNDLE, "-", work / "scratch.chunk", info_out=info,
                              vst3_out=work / "clap.fresh.vst3")
    picks = pick_edits(param_info(info), [work / "clap.fresh.values", work / "clap.restored.values"])
    if rc_i != 0 or len(picks) != len(KINDS):
        errs.append(f"EDIT: no edit of every kind {KINDS} to make (clap_state_bench --info-out exit {rc_i}, picked "
                    f"{picks}):\n{text_i}")
        return report(errs)
    fresh_n = {k: float(v) for k, v in dump(work / "clap.fresh.vst3")}
    restored_n = work / "clap.restored.vst3"
    clap_bench(clap_exe, tree / CLAP_BUNDLE, chunk, work / "scratch.chunk", vst3_out=restored_n)
    restored_n = {k: float(v) for k, v in dump(restored_n)}
    edit_args = []
    for i, kind, v, lo, hi in picks:
        edit_args += ["--edit", f"{int(i) & 0x7FFFFFFF}={vst3_norm(kind, v, lo, hi)!r}"]
    print(f"  ok    EDIT: the edits, one per kind: " + ", ".join(
        f"{kind} {i} to {v!r} (normalised {vst3_norm(kind, v, lo, hi)!r})" for i, kind, v, lo, hi in picks))
    control_kept = None
    for leg in VST3_EDIT_LEGS:
        inp = chunk if leg == "edit-inactive-then-setstate" else "-"
        try:
            r = subprocess.run([str(exe), "--leg", leg] + edit_args + [str(tree / BUNDLE), str(inp), str(work / f"{leg}.chunk")],
                               capture_output=True, text=True, timeout=TIMEOUT, env=quiet_env())
            rc, text = r.returncode, r.stdout + r.stderr
        except subprocess.TimeoutExpired:
            rc, text = None, f"timed out after {TIMEOUT} s"
        rows = VST3_EDIT.findall(text)
        proc = VST3_PROCESS.search(text)
        verdicts = []
        for i, set_, shows, reopen in rows:
            got = float(reopen)
            what = ("KEPT" if got == float(set_) else "LOST" if got == fresh_n.get(i) else
                    "RESTORED" if got == restored_n.get(i) else f"OTHER ({reopen})")
            kind = next((k for j, k, *_ in picks if int(j) & 0x7FFFFFFF == int(i)), "?")
            verdicts.append(what)
            print(f"  REPORTED EDIT {leg.upper()}: {kind} {i} set {set_}, the first controller shows {shows}, the "
                  f"reopened save reads {reopen}: {what}")
        if proc:
            print(f"  REPORTED EDIT {leg.upper()}: process(0 samples) -> {proc.group(1)}")
        if rc != 0 or len(rows) != len(picks):
            errs.append(f"EDIT {leg.upper()}: the leg did not run (exit {rc}, {len(rows)} of {len(picks)} edit lines):\n{text}")
        if leg == VST3_EDIT_CONTROL:
            control_kept = rc == 0 and len(rows) == len(picks) and all(v == "KEPT" for v in verdicts)
        elif leg in VST3_EDIT_PINNED:
            pin_want, pin_proc = VST3_EDIT_PINNED[leg]
            got_proc = proc.group(1) if proc else None
            pinned = leg != "edit-inactive-then-setstate"
            if rc == 0 and len(rows) == len(picks) and all(v == pin_want for v in verdicts) and got_proc == pin_proc:
                print(f"  {'PINNED' if pinned else 'ok   '} EDIT {leg.upper()}: every edit {pin_want}"
                      f"{f', process -> {pin_proc}' if pin_proc else ''}"
                      + (", as measured; pinned pending the human's ruling (ADR-418 r10)" if pinned else
                         ": the restore replaces the edits before it (ADR-418 r3)"))
            else:
                errs.append(f"{'PINNED ' if pinned else ''}EDIT {leg.upper()} CHANGED: the edits read {verdicts}, process "
                            f"-> {got_proc}, not every edit {pin_want}{f' with process -> {pin_proc}' if pin_proc else ''}"
                            + (" as measured. The window's behaviour moved: look at it; the pin moves only with the "
                               "human's ruling (ADR-418 r10)" if pinned else " (ADR-418 r3)") + f":\n{text}")
    if control_kept:
        print(f"  PASS  control EDIT {VST3_EDIT_CONTROL.upper()}: a value handed over in a 0-sample process while "
              "processing reads KEPT at every edit, so the drive sees a kept edit and the LOST rows above are real")
    else:
        errs.append(f"control read red: EDIT {VST3_EDIT_CONTROL.upper()} did not read KEPT at every edit, so the drive "
                    "cannot tell a kept edit from a lost one")

    # THE WINDOW LEGS (round 13; ADR-418 r3 and r2, the lead's direction: every fix gated on the AU, the VST3 and the
    # CLAP smoke). W: a preset neither a fresh instance nor the chunk names; the page's set: the continuous edit's key.
    fresh_plain, restored_plain = dict(dump(work / "clap.fresh.values")), dict(dump(work / "clap.restored.values"))
    info_rows = param_info(info)
    preset_id = next((i for i, _, _, _, name in info_rows if name == "Preset"), None)
    # The page sends v and a continuous host row's host form is its v (preview_plugin.cpp v_to_host), so the page's
    # value is the continuous pick's on a 0..1 row.
    page = next(((i, name, v) for i, kind, v, lo, hi in picks if kind == "continuous" and (lo, hi) == (0.0, 1.0)
                 for j, _, _, _, name in info_rows if j == i), None)
    taken = {float(x) for x in (fresh_plain.get(preset_id), restored_plain.get(preset_id)) if x is not None}
    W = next((w for w in range(0, 99) if float(w) not in taken), None)
    if preset_id is None or page is None or W is None:
        errs.append(f"WINDOW: no Preset parameter ({preset_id}), continuous page edit ({page}) or preset apart from the "
                    f"fresh and restored ones ({taken})")
        return report(errs)
    window_args = ["--window", f"{preset_id}={W}", "--page", f"{page[0]}={page[1]}={page[2]!r}"]
    print(f"  ok    WINDOW: the window's Preset {W} (id {preset_id}) and the page's {page[1]} (id {page[0]}) to {page[2]!r}")

    def window_leg(bundle, leg, tag):
        out = work / f"{tag}.{leg}.chunk"
        out.unlink(missing_ok=True)
        try:
            r = subprocess.run([str(exe), "--leg", leg] + window_args + [str(bundle), str(chunk) if leg == "window-then-setstate" else "-",
                                                                         str(out)],
                               capture_output=True, text=True, timeout=TIMEOUT, env=quiet_env())
            rc, text = r.returncode, r.stdout + r.stderr
        except subprocess.TimeoutExpired:
            rc, text = None, f"timed out after {TIMEOUT} s"
        queued = VST3_QUEUED.findall(text)
        calls = [] if rc == 0 and queued == ["queued", "queued"] else [f"exit {rc}, the steps {queued or 'not printed'}"]
        return calls, text, (out.read_bytes() if out.is_file() else None), window_verdicts(text, fresh_plain, restored_plain)

    def then_setstate(bundle, tag):
        """WINDOW-THEN-SETSTATE: the window's pick and the page's set, no idle, setState with the chunk, getState."""
        calls, text, back, _ = window_leg(bundle, "window-then-setstate", tag)
        said = f"setState({len(data)} bytes) -> kResultOk" in text
        bad = calls + ([] if said else ["setState not kResultOk"]) + \
            ([] if back == data else [f"getState {'missing' if back is None else f'{len(back)} bytes, not the chunk'}"])
        return bad, text

    def inactive_edits(bundle, tag):
        """INACTIVE-WINDOW-EDIT: setActive(true) then (false), the window's pick and the page's set, getState, reopen."""
        calls, text, _, v = window_leg(bundle, "window-inactive", tag)
        return calls, v, text
    bad, text = then_setstate(tree / BUNDLE, "patched")
    if bad:
        errs.append(f"WINDOW-THEN-SETSTATE: {'; '.join(bad)} (ADR-418 r3: the restore replaces the window and page edits "
                    f"that arrived before it):\n{text}")
    else:
        print(f"  ok    WINDOW-THEN-SETSTATE: the window's Preset {W} and the page's set queued with the component inactive, "
              f"then setState -> kResultOk with no idle between: getState returns the chunk byte for byte (ADR-418 r3)")
    calls, v, text = inactive_edits(tree / BUNDLE, "patched")
    if calls or len(v) != 2 or any(x != "KEPT" for _, _, x in v):
        errs.append(f"INACTIVE-WINDOW-EDIT: {'; '.join(calls) or 'the calls ran'}, the reopened save reads {v}, each must "
                    f"read KEPT (ADR-418 r2: the save holds what the plug-in was sent):\n{text}")
    else:
        print(f"  ok    INACTIVE-WINDOW-EDIT: setActive(false), the window's Preset {W} and the page's set, getState, a "
              f"reopened instance reads {v} (ADR-418 r2)")
    # PINNED (the lead's direction: window and page edits queued while active but rendering nothing, measured, not
    # fixed): setProcessing(true), the steps, getState with no process call. Round 14 (reviewer finding): r10 does not
    # cover them (ADR-418 r2 names a queued edit), so the pin is an open hole pending the human's ruling, said as one.
    calls, text, _, v = window_leg(tree / BUNDLE, "window-active-unprocessed", "patched")
    if calls or len(v) != 2 or any(x != "LOST" for _, _, x in v):
        errs.append(f"PINNED WINDOW-ACTIVE-UNPROCESSED CHANGED: {'; '.join(calls) or 'the calls ran'}, the reopened save "
                    f"reads {v}, not every step LOST as measured. The window's behaviour moved: look at it; the pin moves "
                    f"only with the human's ruling (ADR-418 r2's queued edit, not covered by r10):\n{text}")
    else:
        print(f"  PINNED WINDOW-ACTIVE-UNPROCESSED: the window's and the page's edits made while processing with no "
              f"process call read {v} in the reopened save, as measured; an OPEN HOLE, pinned pending the human's ruling "
              f"(ADR-418 r2 names a queued edit; r10 does not cover it)")

    # CONTROL (must fail): the bare wrapper dies in setState.
    if not build_replaced(pristine.read_bytes(), "the unpatched wrapper", errs):
        return report(errs)
    # The calibration's own controls (round 9's minor), on fixture trees: the AU file alone bare must NOT read as the
    # VST3 control, and the VST3 file alone bare must.
    au_pristine = pristine.parent / "wrapasauv2.cpp"
    au_only = cwp.tree_problems(calibration_fixture(work / "calib-au-only", tree / COPY, au_pristine), strict=True)[0]
    vst3_only = cwp.tree_problems(calibration_fixture(work / "calib-vst3-only", pristine, tree / AU_COPY_FOR_CALIB),
                                  strict=True)[0]
    if vst3_unpatched(au_only) or not any("UNPATCHED AU wrapper" in p for p in au_only):
        errs.append(f"control read green: a tree whose AU file alone is bare ({au_only}) satisfies the VST3 CONTROL "
                    "calibration, or does not read UNPATCHED AU at all")
    elif not vst3_unpatched(vst3_only):
        errs.append(f"the VST3 CONTROL calibration does not see a tree whose VST3 file alone is bare ({vst3_only})")
    else:
        print("  PASS  control CALIBRATION: a tree whose AU file alone is bare does not satisfy the VST3 CONTROL "
              "calibration, and one whose VST3 file alone is bare does")
    problems, _ = cwp.tree_problems(CONTROL, strict=True)
    if not vst3_unpatched(problems):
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

    # PLANT and TAIL (must fail, by the digest): the patched copy with an early exit inside the refresh loop, right after
    # the first setNormalized, on the handler being null (round 6's mutation, one line down); then the refresh of the
    # last real parameter skipped when no handler is set (round 8's class, at the tail). Neither crashes and setState
    # returns kResultOk: only the controller's values can see them.
    patched_text = (tree / COPY).read_text(encoding="utf-8")
    if patched_text.count(PLANT_AT) != 1:
        errs.append(f"the plants have no single `{PLANT_AT.strip()}` to follow in the patched copy: update PLANT_AT")
        return report(errs)
    last = [k for k, _ in dump(work / "active.fresh.values") if k in real][-1:] if real else []
    plants = (("PLANT", "the early-exit plant", patched_text.replace(PLANT_AT, PLANT_AT + "\n" + PLANT_LINE, 1), None),
              ("TAIL", "the tail-skip plant", patched_text.replace(PLANT_AT, TAIL_LINE, 1), last))
    for row, what, planted, only in plants:
        if not build_replaced(planted.encode("utf-8"), what, errs):
            return report(errs)
        for inactive in ORDERS:
            if inactive not in want:
                continue
            order, hv = name_of[inactive], want[inactive]
            rc_h, text_h = bench(exe, CONTROL / BUNDLE, chunk, work / "scratch.chunk", inactive, handler_first=True)
            cv = values(text_h)
            if rc_h != 0 or cv is None or cv[:2] != hv[:2]:
                errs.append(f"{row} {order} miscalibrated: its handler-first restore (exit {rc_h}, values {cv}) is not "
                            f"the patched tree's ({hv}), so a difference below would not be the plant's alone:\n{text_h}")
                continue
            lv_file = work / f"{tag[inactive]}.{row.lower()}.values"
            rc, text = bench(exe, CONTROL / BUNDLE, chunk, work / "scratch.chunk", inactive, values=lv_file)
            lv = values(text)
            said = f"setState({len(data)} bytes) -> kResultOk" in text
            ids = apart_ids(lv_file, work / f"{tag[inactive]}.handler-first.values")
            where = "" if only is None or ids == only else f"; it must read apart at the last real id {only} alone, not {ids[:12]}"
            if rc == 0 and said and lv is not None and lv[1] != hv[1] and not where:
                print(f"  PASS  control {row} {order}: {what} reads {len(ids)} value(s) apart by the digest "
                      f"({lv[1]}, not {hv[1]}){f', id {ids[0]}, the last real parameter' if only else ''}, with exit 0 "
                      f"and setState -> kResultOk")
            else:
                errs.append(f"control read green: {row} {order} (exit {rc}, setState kResultOk "
                            f"{'printed' if said else 'NOT printed'}, values {lv}) did not read apart from the "
                            f"handler-first restore by the digest{where}:\n{text}")

    # HORDE'S PLANTS (round 13, must fail, each in its own leg alone): the patched wrapper, preview-impl planted.
    # EDIT-BEATS-RESTORE (the drain applies an edit whatever restore it arrived before): WINDOW-THEN-SETSTATE's save is
    # not the chunk; INACTIVE-WINDOW-EDIT green. SAVE-NO-DRAIN (an inactive save leaves the queue): INACTIVE-WINDOW-EDIT
    # reads both edits LOST; WINDOW-THEN-SETSTATE green (the stale edits are never applied at all).
    try:
        for row, define in (("EDIT-BEATS-RESTORE", EDIT_BEATS_RESTORE), ("SAVE-NO-DRAIN", SAVE_NO_DRAIN)):
            what = f"horde's {row.lower()} plant"
            if not build_horde_planted((define,), patched_text.encode("utf-8"), what, errs):
                return report(errs)
            bad, text = then_setstate(CONTROL / BUNDLE, row.lower())
            calls, v, text_i = inactive_edits(CONTROL / BUNDLE, row.lower())
            lost = not calls and len(v) == 2 and all(x == "LOST" for _, _, x in v)
            kept = not calls and len(v) == 2 and all(x == "KEPT" for _, _, x in v)
            red_then = bool(bad) and "setState not kResultOk" not in bad and not any(b.startswith("exit") for b in bad)
            if row == "EDIT-BEATS-RESTORE":
                if red_then:
                    print(f"  PASS  control {row} WINDOW-THEN-SETSTATE: {what} reads red by its outcome: {'; '.join(bad)}")
                else:
                    errs.append(f"control read green: {row} WINDOW-THEN-SETSTATE: {what} did not lose the restore to the "
                                f"earlier window and page edits ({'; '.join(bad) or 'it reads green'}):\n{text}")
                if kept:
                    print(f"  ok    {row} INACTIVE-WINDOW-EDIT: {what} reads green here, as it must")
                else:
                    errs.append(f"{row} INACTIVE-WINDOW-EDIT: {what} must read green here, so the leg it reads red is red "
                                f"for its order alone: {'; '.join(calls) or v}:\n{text_i}")
            else:
                if lost:
                    print(f"  PASS  control {row} INACTIVE-WINDOW-EDIT: {what} reads both edits LOST in the reopened save, "
                          "red by its outcome")
                else:
                    errs.append(f"control read green: {row} INACTIVE-WINDOW-EDIT: {what} did not lose both edits "
                                f"({'; '.join(calls) or v}):\n{text_i}")
                if not bad:
                    print(f"  ok    {row} WINDOW-THEN-SETSTATE: {what} reads green here, as it must")
                else:
                    errs.append(f"{row} WINDOW-THEN-SETSTATE: {what} must read green here: {'; '.join(bad)}:\n{text}")
    finally:
        why = plant_impl(())   # the control tree unplanted for the next check that builds it (au_restore_order_check)
        if why:
            errs.append(f"the control's preview-impl could not be unplanted: {why}")
    return report(errs)


def report(errs):
    for e in errs:
        print(f"  FAIL  {e}")
    if errs:
        print(f"vst3_restore_order_check: RED ({len(errs)} problem(s))")
        return 1
    print("vst3_restore_order_check: GREEN (the patched VST3 restores a chunk with no handler set, active and inactive, "
          "and its controller then reads every value as a handler-first restore, on the every-value chunk and on round 7's "
          "rename-only one, each handler-first read the CLAP plug-in's own values normalised as the wrapper does; the "
          "unpatched control dies in setState in both; the early-exit and tail-skip plants read apart by the digest in "
          "both, the chunk moving every real value; a value handed over in a process while processing is kept and a "
          "setState after edits replaces them; a window pick and a page set before a setState lose to it and made while "
          "inactive are in the save, and horde's edit-beats-restore and save-no-drain plants read each red; F1 REPORTED "
          "above, not gated. NOT A PASS: the no-process edit legs and WINDOW-ACTIVE-UNPROCESSED are PINNED above at their "
          "measured LOST, pending the human's ruling on the Live check, ADR-418 r10)")
    return 0

if __name__ == "__main__":
    sys.exit(main())
