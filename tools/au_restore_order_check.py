#!/usr/bin/env python3
"""au_restore_order_check -- an AU host that sets a chunk as the plug-in's ClassInfo gets noErr and then reads every
restored value, the CLAP plug-in's own, through the wrapper's parameter store; and a save or a restore made while the
unit is uninitialised reaches horde (B714 S2, ADR-418 r6, r7 and r8, stage A review rounds 8 and 9; the human: "Yes,
check the AU in Live too", and r8: "AU saves and loads always reach horde").

WIRED: ./verify full (right after vst3_restore_order_check, on the preview tree rack_check's part C built)

  python3 tools/au_restore_order_check.py

WHY. state_load asks its host to rescan values before it returns (ADR-418 r6). Through clap-wrapper's AU that rescan
(WrapAsAUV2::param_rescan, libs/clap-wrapper/src/wrapasauv2.cpp) ignores its flags: it rebuilds the parameter list
(setupParameters, which writes each value into the AU's store) and sends ParameterList, ParameterInfo and ClassInfo
property changes, synchronously, while the host's SetProperty(ClassInfo) is still on the stack. tools/
vst3_restore_order_check.py drives only the VST3; this is its AU twin (round 8 reviewer finding: nothing checked the AU
path). It GATES what a host reads after the restore; it REPORTS, never gates, the notifications and their re-entry:
whether the rescan should behave otherwise is the lead's and the human's call, not this check's.
Round 9 (review finding, ruled r8): the wrapper's SaveState and RestoreState refused while the unit was uninitialised
(`if (!IsInitialized()) return kAudioUnitErr_Uninitialized;`), so a host saving its document with its audio engine off,
or restoring before it initialises, lost the work; libs/patches/clap-wrapper-auv2-state-uninitialized.patch guards on
the CLAP instance alone. THIS IS THE GATE on that patch, by outcome (the LEGS below); tools/clap_wrapper_patch_check.py's
AU text rule is a cheap backup to it.

THE DRIVE. tools/au_restore_bench.cpp: the built .component's factory (CFBundle, the Info.plist's factoryFunction),
registered for this process only (AudioComponentRegister: nothing installed, the system registrar untouched), then
AudioComponentInstanceNew, AudioUnitInitialize (the wrapper activates the CLAP there; unpatched, it refused a ClassInfo
set before it, which THE LEGS drive since round 9), property listeners counting ParameterList, ParameterInfo and ClassInfo and how many fired inside SetProperty, then
SetProperty(ClassInfo) with the host's own fresh dictionary, its `data` the chunk, then AudioUnitGetParameter for every
id. THE CHUNK is vst3_restore_order_check's make_chunk, moved from what the AU holds before a restore (the instance's
own values, away="current"; the VST3 check's chunk moves from the info defaults its controller starts at, and the two
differ only at a two-step parameter whose value is not its default), and the CLAP-level
truth is tools/clap_state_bench.cpp's read of the same chunk on the same tree's .clap, activated as the AU is: an AU
value is a Float32, so the two are compared as Float32.

ROWS:
  BASELINE  a fresh AU (no SetProperty): exit 0, its parameter ids are the CLAP ids, each reads a fresh CLAP instance's
            value (the drive reads the values at all), its fresh ClassInfo `data` is not the chunk (by digest: a
            restore that did nothing cannot hand back the chunk), and COVERAGE: each value reads apart from the
            restored CLAP value, so a refresh skipped at any parameter reads apart below.
  RESTORE   the patched preview's AU, the chunk set: exit 0, SetProperty -> 0, no unread parameter, every value the
            restored CLAP value, and GetProperty(ClassInfo) after returns the chunk byte for byte. Its notification
            lines are printed verbatim (REPORTED).
  LISTENER  the same with the ClassInfo listener calling GetProperty(ClassInfo), as a host that saves on change would:
            the same requirements, and every in-listener save must return noErr with the chunk (by digest): a save a
            host makes on the change notification is the work. Their count is printed on the GREEN line (whether a
            notification fires at all stays REPORTED, not gated). A listener nesting past 8 (a recursion) is red.
  THE LEGS (round 9, ADR-418 r8), au_restore_bench --leg, each with the bench's own dictionary (the wrapper's save
  format, `data` the chunk), on the patched preview's AU:
  UNINIT-SAVE            AudioUnitInitialize, SetProperty(ClassInfo) -> 0, AudioUnitUninitialize (Cleanup deactivates
                         the CLAP), then GetProperty(ClassInfo) -> 0 with the chunk byte for byte.
  PRE-INIT-RESTORE       SetProperty(ClassInfo) -> 0 before any AudioUnitInitialize, AudioUnitInitialize -> 0, every
                         AudioUnitGetParameter the restored CLAP value (no unread), GetProperty(ClassInfo) the chunk.
  AFTER-CLEANUP-RESTORE  AudioUnitInitialize, AudioUnitUninitialize, SetProperty(ClassInfo) -> 0, AudioUnitInitialize,
                         the same equalities.
            The notification lines of PRE-INIT-RESTORE and AFTER-CLEANUP-RESTORE are printed verbatim (REPORTED).
  NORESCAN  (must fail) the control tree's AU (vst3_restore_order_check's tree, configured from this tree's cache) with
            param_rescan returning at once: calibrated first (its fresh read is the patched fresh read), then the chunk
            set must give exit 0, SetProperty -> 0 and values apart from the restored CLAP values: the store is stale.
  TAIL      (must fail) the same with setupParameters skipping the store write of the LAST parameter on a rescan only
            (`piter == end` keeps the first build's): it must read apart at exactly that parameter's id.
  UNPATCHED (must fail, each leg) the control tree's AU built from the bare submodule's wrapasauv2.cpp: every leg must
            read red by its outcome, the refused call answering kAudioUnitErr_Uninitialized (-10867): UNINIT-SAVE's
            save, PRE-INIT-RESTORE's and AFTER-CLEANUP-RESTORE's SetProperty.
  SAVE-REFUSAL (must fail, in UNINIT-SAVE alone) the patched copy with SaveState's refusal restored and RestoreState's
            guard kept: UNINIT-SAVE must read red (the save answers -10867) and the two restore legs green, so each leg
            is red for its own call.
  NEVER-INIT-SAVE (round 10's minor) GetProperty(ClassInfo) with no AudioUnitInitialize at all: noErr and BASELINE's fresh
            initialised save (size and digest). UNPATCHED and SAVE-REFUSAL must refuse it (-10867).
  THE EDIT LEGS (round 10, ADR-418 r9, the human: "Carry them over"; libs/patches/clap-wrapper-auv2-uninit-param-carry.patch),
  au_restore_bench --leg with one --edit of each parameter kind (vst3_restore_order_check's pick_edits over
  clap_state_bench --info-out: the first continuous, stepped and enum parameter, not Preset, hidden or read-only, with a
  value apart from both the fresh AU's and the restored chunk's), then the host's save, then a SECOND instance given it
  (the reopened document):
  UNINIT-EDIT-CLEANUP     AudioUnitInitialize, AudioUnitUninitialize, the edits, the save: every edit KEPT (the reopened
                          document reads the value set, as Float32), the first instance showing it, and the reopened
                          document a fresh one's at every other id.
  UNINIT-EDIT-NEVER       the edits and the save with no AudioUnitInitialize at all: the same.
  UNINIT-EDIT-REINIT      the edits, AudioUnitInitialize, the save: the same.
  UNINIT-EDIT-THEN-RESTORE the edits, then SetProperty(ClassInfo) with the chunk, then the save: every edit RESTORED (the
                          chunk's value) and the whole reopened document the chunk's (ADR-418 r3: a restore replaces the
                          edits before it).
  REFUSED-RESTORE (round 11, gated: the lead's reading of round 10's departure, open to the human's overrule) the restore
                          leg with a chunk horde refuses: every edit KEPT (the marks stay, so the edits are carried).
  UNINIT-EDIT-PRESET-FIRST and UNINIT-EDIT-PRESET-LAST (round 11, the carry's ORDER; ADR-417 r3 and ADR-418 r3: the
                          later event wins), each on uninit-edit-cleanup and on uninit-edit-never, with one edit of each
                          kind picked apart from preset P's values too (P the preset make_chunk names): Preset set to P
                          FIRST, then the three edits: every edit KEPT, Preset P, and every other value of the reopened
                          document P's own (the CLAP read of a fresh save naming P); the edits FIRST, then Preset: P's
                          values everywhere, the edits included (each reads PRESET).
  THE WINDOW'S OWN EDITS (round 12, review finding: horde's window and page edits, its preset menu, Prev and Next among
  them, wait in horde's queue while the CLAP is inactive, and the carry's flush applied that queue BEFORE the host's
  marked values, so a host edit made before a window preset pick landed after it, ADR-417 r3 and ADR-418 r3). The
  bench's --window step is the window's own edit call (preview::edit, through the bridge extension on the AU's own CLAP
  instance) and --idle runs the main run loop, so the wrapper's onIdle timer does (the patch carries there and makes
  the flush horde asks for). Preset P through the window, the three edits picked apart from P's values through the
  host, 50 ms of run loop after each, on uninit-edit-never and uninit-edit-cleanup:
  WINDOW-PRESET-LAST      the host's edits, then the window's Preset P: every edit reads PRESET (lost to the pick made
                          after it), the window's Preset P in the reopened save, the whole reopened document P's, and
                          the first instance SHOWS P (the host's panel heard the window's pick while uninitialised).
  WINDOW-PRESET-FIRST     the window's Preset P, then the host's edits: every edit KEPT, Preset P, and the reopened
                          document P's but exactly at the edits.
  UNINIT-EDIT-CLEANUP-IDLE UNINIT-EDIT-CLEANUP with 50 ms of run loop between the edits and the save, as a host's main
                          thread runs between a user's edit and the save: every edit KEPT, as UNINIT-EDIT-CLEANUP.
                          Measured in round 12: without the idle carry every edit is LOST here (the rescan horde asks
                          for when deactivated runs on that tick, from on_main_thread, and writes horde's values into
                          the AU's store over the edits; the save's carry then hands horde its own values), so round
                          11's UNINIT-EDIT-CLEANUP was green only because the bench ran no run loop.
  IDLE-ABSENT (must fail) the patch without its onIdle carry: UNINIT-EDIT-CLEANUP-IDLE reads every edit LOST with the
            save noErr; WINDOW-PRESET-LAST (uninit-edit-never) every edit KEPT over P with the save noErr (the save's
            carry applies the window's queue first); green in both WINDOW-PRESET-FIRST legs. Its WINDOW-PRESET-LAST
            (uninit-edit-cleanup) is REPORTED: the edits are wiped as in UNINIT-EDIT-CLEANUP-IDLE before the pick, and
            at the picked ids P's value is a fresh instance's, so LOST reads as PRESET there.
  ASKED-IGNORED (must fail in WINDOW-PRESET-HEARD since round 13; it was both WINDOW-PRESET-LAST legs) the carry
            ignoring horde's flush request (no flush with nothing marked): the host's panel never hears a window pick
            made while uninitialised before the save. Round 12 measured the pick LOST from the LAST saves too, because
            horde's save wrote no queued edit; since round 13 horde's own save applies the queue while inactive
            (ADR-418 r2), so the LAST legs read green here and are gated so, and the pick's loss from them is held by
            SAVE-NO-DRAIN+ASKED-IGNORED below (neither guard). Green in WINDOW-PRESET-FIRST (the host's later edits make
            a flush, which drains the pick first) and in UNINIT-EDIT-CLEANUP-IDLE.
  THE WINDOW AND PAGE EDITS (round 13; ADR-418 r3 for every window and page edit, the reviewer's measured hole: a
  window Preset pick queued before a restore was applied after it, replacing the restored document, FX included; and
  ADR-418 r2, the save holds what the plug-in was sent). W is a preset neither a fresh instance nor the chunk names;
  the page's set is the continuous edit's key on a 0..1 row, through the bridge's receive (the web view's call):
  WINDOW-THEN-RESTORE     the window's Preset W and the page's set while uninitialised, no idle, SetProperty(ClassInfo)
                          with the chunk, the save: the chunk BYTE FOR BYTE and the reopened document the chunk's.
  INACTIVE-WINDOW-EDIT    AudioUnitInitialize, AudioUnitUninitialize, the window's Preset W and the page's set, no
                          idle, the save, the reopen: both KEPT.
  WINDOW-PRESET-HEARD     the window's Preset W with the unit never initialised, 50 ms of run loop, then the host's
                          panel (AudioUnitGetParameter) before any save: W. The leg the carry's flush on request is
                          kept for: horde's save drain makes it unneeded for the save, never for the panel.
  INIT-WINDOW-UNRENDERED  PINNED at its measured verdict, an OPEN HOLE pending the human's ruling: the window's and the
                          page's edits with the unit initialised, the save before any render. ADR-418 r2 names a
                          queued edit; r10 ruled on the host's own edits there, not horde's queue (stage A review
                          round 14), so no ruling covers this LOST yet.
  HORDE'S PLANTS (round 13, vst3_restore_order_check.build_horde_planted: the control tree's preview-impl compiled with
  smoke.cpp's plant defines, the patched wrapper or ASKED-IGNORED's; calibrated as every control):
  EDIT-BEATS-RESTORE (must fail in WINDOW-THEN-RESTORE alone) the drain applies an edit whatever restore it arrived
            before: the save is not the chunk; green in INACTIVE-WINDOW-EDIT.
  SAVE-NO-DRAIN (green, gated) an inactive save leaves the queue: INACTIVE-WINDOW-EDIT still reads KEPT on the AU,
            because the carry's flush on request at SaveState applies the queue first. The AU has two guards.
  SAVE-NO-DRAIN+ASKED-IGNORED (must fail) neither guard: INACTIVE-WINDOW-EDIT reads both steps LOST, and both
            WINDOW-PRESET-LAST legs lose the window's pick from the save (round 12's ASKED-IGNORED rows, retargeted);
            green in WINDOW-PRESET-FIRST and WINDOW-THEN-RESTORE.
  THE WINDOW PINNED (round 11; the human ruled round 10's open window "Find out first", ADR-418 r10: Live is measured
  before anything is patched): the AU's initialised-but-not-rendering window, at its measured verdicts as EXPECTED
  values, so a change either way turns red and is looked at; each line says "pinned pending the human's ruling", never
  PASS or GREEN:
  INIT-EDIT-UNRENDERED    AudioUnitInitialize, the edits, the save with no render: every edit LOST (the wrapper queues
                          them in its ProcessAdapter for the next render), the reopened document a fresh one.
  INIT-EDIT-CLEANUP       AudioUnitInitialize, the edits, AudioUnitUninitialize before any render, the save: the same
                          (Cleanup resets the ProcessAdapter, its queue with it, and no mark is set while initialised).
  INIT-EDIT-RENDERED      (their control, gated) the same with ONE AudioUnitRender before the save: AudioUnitRender ->
                          0 and every edit KEPT, so the drive sees a kept edit in that window and a LOST above is the
                          missing render's.
  CARRY-ABSENT (must fail, each keep leg) the wrapper without the carry patch (the bare wrapasauv2.cpp with the round-9
            patch's two lines): every edit LOST with the save noErr; green in the restore leg.
  RESTORE-CARRIES (REPORTED) the marks sent where RestoreState clears them: green in every leg, since horde's rescan
            inside its load has written the restored values into the AU's store before any carry reads it.
  HELD      (must fail, in UNINIT-EDIT-THEN-RESTORE alone) the marked values read before the load and handed over after
            it: every edit KEPT over the restore; green in the keep legs. The restore leg's must-fail in place of
            RESTORE-CARRIES (the lead's reading of round 10, open to the human's overrule).
  ID-ORDER  (must fail, in the two UNINIT-EDIT-PRESET-FIRST legs alone; round 11) the carry with its sort by stamp
            deleted, so it sends in the parameter tree's id order and Preset (the highest id) goes last: every edit
            reads PRESET (lost to the preset) with the save noErr; green in the keep, restore and PRESET-LAST legs.
  Every control build is calibrated first: its fresh read must be the patched AU's (the digest), so a difference is the
  plant's alone.
The plants replace the control tree's copy of wrapasauv2.cpp (as vst3_restore_order_check replaces wrapasvst3.cpp
there), so the product build gets no seam; the copy persists planted until the next run writes it again.

SKIPPED, never GREEN, only where rack_check's part C had no engine to build on (vst3_restore_order_check's reason). A
missing preview tree or bundle otherwise is RED.

WHAT THIS DOES NOT SHOW. What Live does with a ClassInfo change sent while it is restoring, whether it restores on the
main thread, and whether it saves or restores with the unit uninitialised at all, and whether it sets a value while the unit is
uninitialised: the human's Live check
(tools/engine-preview/README.md), which includes saving a Set with Live's audio engine off and reopening it; since
round 11 horde's session log (its `# host session` lines) says whether horde was active at each save and whether
each edit arrived by a flush or a process, so the check can say which window it ran. A refused
chunk: the wrapper's RestoreState returns noErr whatever state_load returns (upstream, unchanged by the r8 patch), so an
AU host is never told; the plug-in's refusal is loud in its session log and frame; not driven here. The legs drive no
render and no run loop: the wrapper's onIdle second rescan (after the load's build, through on_main_thread) is not run,
except in the WINDOW-PRESET legs, which run it. A host value and a window edit that arrive within one idle tick (10 ms)
still meet in one flush, the window's first, as they meet in one process block while the CLAP is active: not driven.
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
FRESH_INFO = re.compile(r"^au_restore_bench: fresh GetProperty\(ClassInfo\) -> (-?\d+), data (\d+) bytes digest ([0-9a-f]{16})$", re.M)
SET_RESULT = re.compile(r"^au_restore_bench: SetProperty\(ClassInfo, (\d+) bytes\) -> (-?\d+)$", re.M)
STEP_RESULT = re.compile(r"^au_restore_bench: (AudioUnitInitialize|AudioUnitUninitialize) -> (-?\d+)$", re.M)
AFTER_RESULT = re.compile(r"^au_restore_bench: GetProperty\(ClassInfo\) after -> (-?\d+), data (\d+) bytes digest ([0-9a-f]{16})$", re.M)
LISTENER_SAVE = re.compile(r"in the listener, (inside|outside) SetProperty -> (-?\d+), data (\d+) bytes digest ([0-9a-f]{16})")
UNINITIALIZED = -10867   # kAudioUnitErr_Uninitialized (AudioToolbox/AUComponent.h)
LEGS = ("uninit-save", "pre-init-restore", "after-cleanup-restore")
# Round 10 (ADR-418 r9, "Carry them over"): a host's AudioUnitSetParameter while the CLAP is inactive.
KEEP_LEGS = ("uninit-edit-cleanup", "uninit-edit-never", "uninit-edit-reinit")
RESTORE_LEG = "uninit-edit-then-restore"
EDIT_LINE = re.compile(r"^au_restore_bench: edit (\d+) set (\S+) shows (\S+) reopen (UNREAD )?(\S+)$", re.M)
SET_PARAM = re.compile(r"^au_restore_bench: AudioUnitSetParameter\((\d+), \S+\) -> (-?\d+)$", re.M)
REOPEN = re.compile(r"^au_restore_bench: reopen: (AudioUnitInitialize|SetProperty\(ClassInfo, \d+ bytes\)) -> (-?\d+)$", re.M)
# Round 11: the carry's order (Preset first or last among the edits), on two uninitialised bases.
PRESET_BASES = ("uninit-edit-cleanup", "uninit-edit-never")
PRESET_ORDERS = ("first", "last")
# Round 11: the AU's initialised-but-not-rendering window, pinned at its measured verdict pending the human's ruling
# (ADR-418 r10), and the control that renders once.
PINNED = (("init-edit-unrendered", "LOST", "the edits with the unit initialised, saved before any render"),
          ("init-edit-cleanup", "LOST", "the edits with the unit initialised, then AudioUnitUninitialize before any "
                                        "render, then the save"))
RENDERED = "init-edit-rendered"
PINNED_WINDOW = "LOST"   # round 13: the window's and the page's edits in that window, as measured (see main)
RENDER_RESULT = re.compile(r"^au_restore_bench: AudioUnitRender\((\d+) frames, .*\) -> (-?\d+)$", re.M)
# Round 12: the window's own edits against the host's while uninitialised (the WINDOW-PRESET legs and their plants).
WINDOW_ORDERS = ("first", "last")
IDLE_MS = 50   # five of the wrapper's 10 ms idle ticks after each group of steps
WINDOW_LINE = re.compile(r"^au_restore_bench: window (\d+) set (\S+) shows (\S+) reopen (UNREAD )?(\S+)$", re.M)
WINDOW_QUEUED = re.compile(r"^au_restore_bench: window edit\((\d+), \S+\) -> (\S+.*)$", re.M)
# Round 13 (ADR-418 r2 and r3): the page's value set (--page), what the panel shows before the save (--show), and both
# kinds of step's reopened lines.
STEP_LINE = re.compile(r"^au_restore_bench: (window|page) (\d+) set (\S+) shows (\S+) reopen (UNREAD )?(\S+)$", re.M)
STEP_QUEUED = re.compile(r"^au_restore_bench: (?:window edit|page receive)\(.*\) -> (.+)$", re.M)
SHOW_LINE = re.compile(r"^au_restore_bench: show (\d+) (UNREAD )?(\S+)$", re.M)
# IDLE-ABSENT's anchor: onIdle's carry (the patch's one call there); ASKED-IGNORED's: the carry's return with nothing
# marked, made deaf to horde's flush request.
IDLE_AT = "    if (carryLock.owns_lock()) carryPendingParameters();\n"
ASKED_AT = "  if (events.empty() && !asked) return;\n"
ASKED_IGNORED = "  (void)asked;  // the ASKED-IGNORED plant: the request read and ignored\n  if (events.empty()) return;\n"
# The ID-ORDER plant's anchor: the carry's sort by stamp (clap_wrapper_patch_check.CARRY_SORT, the same two lines).
SORT_AT = cwp.CARRY_SORT
# The carry patch's one RestoreState line, the anchor of the two restore plants.
DROP_AT = "      if (_plugin->_ext._state->load(_plugin->_plugin, chunk)) dropPendingParameters();\n"
# RESTORE-CARRIES (REPORTED): the lead's plant, the marks sent where they are cleared.
DROP_SENDS = "      if (_plugin->_ext._state->load(_plugin->_plugin, chunk)) carryPendingParameters();\n"
# HELD (must fail): the marked values read before the load and handed over after it, so an edit made before a restore
# lands on it: the failure UNINIT-EDIT-THEN-RESTORE exists to catch, written the one way the store-read carry can make it.
DROP_HELD = ("      std::vector<std::pair<uint32_t, AudioUnitParameterValue>> held;\n"
             "      for (auto &i : _parametertree)\n"
             "        if (i.second->pendingCarry.load()) held.emplace_back(i.first, Globals()->GetParameter(i.first));\n"
             "      if (_plugin->_ext._state->load(_plugin->_plugin, chunk))\n"
             "      {\n"
             "        for (auto &h : held) Globals()->SetParameter(h.first, h.second);\n"
             "        carryPendingParameters();\n"
             "      }\n")
# The SAVE-REFUSAL plant's anchor: SaveState's guard in the patched copy (the first of the two the patch writes).
SAVE_AT = "OSStatus WrapAsAUV2::SaveState(CFPropertyListRef *ptPList)\n{\n  if (!ptPList) return kAudioUnitErr_InvalidParameter;\n\n"
RESCAN_AT = "void WrapAsAUV2::param_rescan(clap_param_rescan_flags flags)\n{\n"
STORE_AT = "          Globals()->SetParameter(paraminfo.id, result);"
STORE_TAIL = "          if (piter == _parametertree.end() || i + 1 != numparams) Globals()->SetParameter(paraminfo.id, result);"


def au_bench(exe, bundle, chunk, values=None, save=None, in_listener=False, leg=None):
    cmd = [str(exe)] + (["--save-in-listener"] if in_listener else []) + (["--leg", leg] if leg else []) + \
        [str(bundle), str(chunk)] + \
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


def leg_problems(leg, rc, text, vals, back, data, clap_v):
    """One leg's outcome -> [] (green) or the named failures. UNINIT-SAVE gates the save alone (the values it reads after
    AudioUnitUninitialize are printed, not gated); the restore legs gate the restore, every value and the save after."""
    errs = []
    sets = [int(r) for _, r in SET_RESULT.findall(text)]
    steps = [(s, int(r)) for s, r in STEP_RESULT.findall(text)]
    after = AFTER_RESULT.search(text)
    got = back.read_bytes() if back.is_file() else None
    if rc != 0:
        errs.append(f"exit {rc}")
    if sets != [0]:
        errs.append(f"SetProperty(ClassInfo) -> {sets or 'not printed'}")
    if not steps or any(r != 0 for _, r in steps):
        errs.append(f"the Initialize/Uninitialize steps {steps or 'not printed'}")
    if after is None or after.group(1) != "0" or got != data:
        errs.append(f"the save after -> {after.group(1) if after else 'not printed'} with "
                    f"{'no data' if got is None else 'the chunk' if got == data else f'{len(got)} bytes, not the chunk'}")
    if leg != "uninit-save":
        rv = AU_VALUES.search(text)
        off = apart(vals, clap_v)
        if rv is None or rv.group(3) != "0" or off:
            errs.append(f"values {rv and rv.groups()}, {len(off)} apart from the restored CLAP values ({off[:12]})")
    return errs


def run_edit_leg(exe, bundle, leg, picks, chunk, work, tag, after=()):
    """`after`: bench steps after the edits (round 12: ["--idle", ms] for UNINIT-EDIT-CLEANUP-IDLE)."""
    vals, back = work / f"au.{tag}.{leg}.values", work / f"au.{tag}.{leg}.chunk"
    for p in (vals, back):
        p.unlink(missing_ok=True)
    cmd = [str(exe), "--leg", leg]
    for i, _, v, _, _ in picks:
        cmd += ["--edit", f"{i}={v!r}"]
    cmd += list(after) + [str(bundle), str(chunk) if chunk else "-", str(vals), str(back)]
    try:
        r = subprocess.run(cmd, capture_output=True, text=True, timeout=vro.TIMEOUT, env=vro.quiet_env())
        return r.returncode, r.stdout + r.stderr, vals
    except subprocess.TimeoutExpired:
        return None, f"timed out after {vro.TIMEOUT} s", vals


def edit_verdicts(text, picks, fresh, restored):
    """Each edit -> KEPT (the reopened document reads the value set), LOST (a fresh instance's value), RESTORED (the
    restored chunk's) or OTHER, as Float32."""
    a, b = dict(vro.dump(fresh)), dict(vro.dump(restored))
    out = {}
    for i, set_, shows, unread, reopen in EDIT_LINE.findall(text):
        got = f32(reopen)
        out[i] = ("UNREAD" if unread else "KEPT" if got == f32(set_) else "LOST" if i in a and got == f32(a[i]) else
                  "RESTORED" if i in b and got == f32(b[i]) else f"OTHER ({reopen})")
    return out


def edit_problems(leg, rc, text, vals, picks, fresh, restored):
    """An edit leg's outcome -> [] (green) or the named failures. Every call noErr, the save made and reopened; a keep
    leg reads every edit KEPT, in the first instance and the reopened one, and the reopened document is a fresh one but
    for the edits (no other value moved); UNINIT-EDIT-THEN-RESTORE reads every edit RESTORED and the whole reopened
    document the restored chunk's."""
    errs = []
    after = AFTER_RESULT.search(text)
    sets = [int(r) for _, r in SET_PARAM.findall(text)]
    reopen = [int(r) for _, r in REOPEN.findall(text)]
    if rc != 0:
        errs.append(f"exit {rc}")
    if len(sets) != len(picks) or any(sets):
        errs.append(f"AudioUnitSetParameter -> {sets or 'not printed'}")
    if after is None or after.group(1) != "0":
        errs.append(f"the save -> {after.group(1) if after else 'not printed'}")
    if reopen != [0, 0]:
        errs.append(f"the reopen (AudioUnitInitialize, SetProperty) -> {reopen or 'not printed'}")
    v = edit_verdicts(text, picks, fresh, restored)
    want = "RESTORED" if leg == RESTORE_LEG else "KEPT"
    bad = {i: w for i, w in v.items() if w != want}
    if len(v) != len(picks) or bad:
        errs.append(f"the edits read {v} (each must read {want})")
    if leg != RESTORE_LEG:
        shown = [(i, s) for i, set_, s, _, _ in EDIT_LINE.findall(text) if f32(s) != f32(set_)]
        if shown:
            errs.append(f"the first instance shows {shown}, not the values set")
        moved = sorted(apart(vals, fresh), key=int)
        if moved != sorted((i for i, *_ in picks), key=int):
            errs.append(f"the reopened document reads {moved[:12]} apart from a fresh one, not exactly the edits")
    else:
        off = apart(vals, restored)
        if off:
            errs.append(f"the reopened document reads {len(off)} values apart from the restored chunk ({off[:12]})")
    return errs, v


def edit_calls(text, n):
    """The calls every edit leg makes -> the named failures: each AudioUnitSetParameter, the save and the reopen
    (AudioUnitInitialize, SetProperty) noErr."""
    errs = []
    after = AFTER_RESULT.search(text)
    sets = [int(r) for _, r in SET_PARAM.findall(text)]
    reopen = [int(r) for _, r in REOPEN.findall(text)]
    if len(sets) != n or any(sets):
        errs.append(f"AudioUnitSetParameter -> {sets or 'not printed'}")
    if after is None or after.group(1) != "0":
        errs.append(f"the save -> {after.group(1) if after else 'not printed'}")
    if reopen != [0, 0]:
        errs.append(f"the reopen (AudioUnitInitialize, SetProperty) -> {reopen or 'not printed'}")
    return errs


def preset_verdicts(text, preset_v, fresh):
    """Round 11's order legs: each edit -> KEPT (the reopened document reads the value set), PRESET (preset P's value:
    lost to the preset), LOST (a fresh instance's) or OTHER, as Float32."""
    pv, a = dict(vro.dump(preset_v)), dict(vro.dump(fresh))
    out = {}
    for i, set_, _, unread, reopen in EDIT_LINE.findall(text):
        got = f32(reopen)
        out[i] = ("UNREAD" if unread else "KEPT" if got == f32(set_) else "PRESET" if i in pv and got == f32(pv[i]) else
                  "LOST" if i in a and got == f32(a[i]) else f"OTHER ({reopen})")
    return out


def run_steps(exe, bundle, leg, steps, chunk, work, tag):
    """Round 13: an edit leg with the bench steps `steps` as given (window, page, idle, show) -> (exit, text, the save's
    bytes or None, the reopened values file)."""
    vals, back = work / f"au.{tag}.{leg}.values", work / f"au.{tag}.{leg}.chunk"
    for p in (vals, back):
        p.unlink(missing_ok=True)
    cmd = [str(exe), "--leg", leg] + list(steps) + [str(bundle), str(chunk) if chunk else "-", str(vals), str(back)]
    try:
        r = subprocess.run(cmd, capture_output=True, text=True, timeout=vro.TIMEOUT, env=vro.quiet_env())
        rc, text = r.returncode, r.stdout + r.stderr
    except subprocess.TimeoutExpired:
        rc, text = None, f"timed out after {vro.TIMEOUT} s"
    return rc, text, (back.read_bytes() if back.is_file() else None), vals


def step_verdicts(text, fresh, restored=None):
    """Each window or page step's reopened value -> (kind, id, KEPT | LOST | RESTORED | OTHER), as Float32."""
    a, b = dict(vro.dump(fresh)), dict(vro.dump(restored)) if restored else {}
    out = []
    for kind, i, set_, _, unread, reopen in STEP_LINE.findall(text):
        got = f32(reopen)
        out.append((kind, i, "UNREAD" if unread else "KEPT" if got == f32(set_) else "LOST" if i in a and got == f32(a[i]) else
                    "RESTORED" if i in b and got == f32(b[i]) else f"OTHER ({reopen})"))
    return out


def step_calls(rc, text, n):
    """The calls a window leg makes -> the named failures: exit 0, each step queued, the save and the reopen noErr."""
    errs = [] if rc == 0 else [f"exit {rc}"]
    queued = STEP_QUEUED.findall(text)
    if queued != ["queued"] * n:
        errs.append(f"the window and page steps -> {queued or 'not printed'}")
    after = AFTER_RESULT.search(text)
    if after is None or after.group(1) != "0":
        errs.append(f"the save -> {after.group(1) if after else 'not printed'}")
    reopen = [int(r) for _, r in REOPEN.findall(text)]
    if reopen != [0, 0]:
        errs.append(f"the reopen (AudioUnitInitialize, SetProperty) -> {reopen or 'not printed'}")
    return errs


def run_window_leg(exe, bundle, base, order, edits, preset_id, preset, work, tag):
    """A WINDOW-PRESET leg: on `base`, Preset `preset` through the window and `edits` through the host, in `order`
    (the window's pick first or last), the run loop for IDLE_MS after each, then the save and the reopen."""
    vals, back = work / f"au.{tag}.window-{order}.{base}.values", work / f"au.{tag}.window-{order}.{base}.chunk"
    for p in (vals, back):
        p.unlink(missing_ok=True)
    host = [a for i, _, v, _, _ in edits for a in ("--edit", f"{i}={v!r}")]
    window = ["--window", f"{preset_id}={float(preset)!r}"]
    pause = ["--idle", str(IDLE_MS)]
    steps = (window + pause + host + pause) if order == "first" else (host + pause + window + pause)
    cmd = [str(exe), "--leg", base] + steps + [str(bundle), "-", str(vals), str(back)]
    try:
        r = subprocess.run(cmd, capture_output=True, text=True, timeout=vro.TIMEOUT, env=vro.quiet_env())
        return r.returncode, r.stdout + r.stderr, vals
    except subprocess.TimeoutExpired:
        return None, f"timed out after {vro.TIMEOUT} s", vals


def window_problems(order, rc, text, vals, edits, preset, preset_v, fresh):
    """A WINDOW-PRESET leg's outcome -> (problems, the verdicts, the window's Preset in the reopened save). The window's
    edit queued and its Preset P in the reopened save in both. FIRST: every host edit KEPT and the reopened document
    P's but exactly at the edits; LAST: every host edit PRESET, the whole reopened document P's, and the first instance
    showing P (the host's panel heard the pick)."""
    errs = ([f"exit {rc}"] if rc != 0 else []) + edit_calls(text, len(edits))
    queued = WINDOW_QUEUED.findall(text)
    if [q for _, q in queued] != ["queued"]:
        errs.append(f"the window's edit -> {queued or 'not printed'} (the bridge on the AU's own CLAP instance)")
    w = WINDOW_LINE.findall(text)
    if len(w) != 1 or w[0][3] or f32(w[0][4]) != f32(preset):
        errs.append(f"the window's Preset reads {w[0][4] if w else 'nothing'} in the reopened save, not P {preset}")
    v = preset_verdicts(text, preset_v, fresh)
    want = "KEPT" if order == "first" else "PRESET"
    if len(v) != len(edits) or any(x != want for x in v.values()):
        errs.append(f"the host's edits read {v} (each must read {want})")
    off = sorted(apart(vals, preset_v), key=int)
    edited = sorted((i for i, *_ in edits), key=int)
    if order == "first" and off != edited:
        errs.append(f"the reopened document reads {off[:12]} apart from preset P's, not exactly the edits {edited}")
    if order == "last" and off:
        errs.append(f"the reopened document reads {len(off)} values apart from preset P's ({off[:12]})")
    if order == "last" and (len(w) != 1 or f32(w[0][2]) != f32(preset)):
        errs.append(f"the first instance shows Preset {w[0][2] if w else 'nothing'}, not the window's pick P {preset}: "
                    "the host's panel never heard it while the unit was uninitialised")
    return errs, v, (w[0][4] if len(w) == 1 and not w[0][3] else None)


def preset_problems(order, rc, text, vals, edits, preset_id, preset_v, fresh):
    """An order leg's outcome -> ([] or the named failures, the verdicts). Preset must read KEPT (P) in both. FIRST:
    every edit KEPT and the reopened document P's but exactly at the edits; LAST: every edit PRESET and the whole
    reopened document P's (the later event wins, ADR-417 r3 and ADR-418 r3)."""
    errs = ([f"exit {rc}"] if rc != 0 else []) + edit_calls(text, len(edits))
    v = preset_verdicts(text, preset_v, fresh)
    want = "KEPT" if order == "first" else "PRESET"
    bad = {i: w for i, w in v.items() if w != ("KEPT" if i == preset_id else want)}
    if len(v) != len(edits) or bad:
        errs.append(f"the edits read {v} (Preset must read KEPT, each edit {want})")
    off = sorted(apart(vals, preset_v), key=int)
    edited = sorted((i for i, *_ in edits if i != preset_id), key=int)
    if order == "first" and off != edited:
        errs.append(f"the reopened document reads {off[:12]} apart from preset P's, not exactly the edits {edited}")
    if order == "last" and off:
        errs.append(f"the reopened document reads {len(off)} values apart from preset P's ({off[:12]})")
    return errs, v


def refused_call(leg, text):
    """The leg's refused call answered kAudioUnitErr_Uninitialized: the save (UNINIT-SAVE) or the SetProperty."""
    if leg == "uninit-save":
        after = AFTER_RESULT.search(text)
        return after is not None and int(after.group(1)) == UNINITIALIZED
    return [int(r) for _, r in SET_RESULT.findall(text)][:1] == [UNINITIALIZED]


def run_leg(exe, bundle, leg, chunk, work, tag):
    vals, back = work / f"au.{tag}.{leg}.values", work / f"au.{tag}.{leg}.chunk"
    for p in (vals, back):
        p.unlink(missing_ok=True)
    rc, text = au_bench(exe, bundle, chunk, values=vals, save=back, leg=leg)
    return rc, text, vals, back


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
    fi = FRESH_INFO.search(text)
    ids = {k for k, _ in vro.dump(work / "au.fresh.values")}
    off_fresh = apart(work / "au.fresh.values", clap_fresh)
    covered = apart(work / "au.fresh.values", clap_v)
    if rc != 0 or fv is None or ids != real or off_fresh:
        print(f"au_restore_order_check: RED: BASELINE: the fresh AU (exit {rc}) reads {len(ids)} ids "
              f"({'the CLAP ids' if ids == real else 'NOT the CLAP ids'}), {len(off_fresh)} of them not a fresh CLAP "
              f"instance's ({off_fresh[:12]}):\n{text}")
        return 1
    if fi is None or fi.group(1) != "0" or fi.group(3) == fnv(data):
        print(f"au_restore_order_check: RED: control read green: BASELINE: the fresh ClassInfo "
              f"({fi.groups() if fi else 'not printed'}) {'IS the chunk' if fi and fi.group(3) == fnv(data) else 'was not read'}"
              f", so a restore that did nothing could hand back the chunk and read as one:\n{text}")
        return 1
    if len(covered) != len(real):
        print(f"au_restore_order_check: RED: control read green: BASELINE COVERAGE: a fresh AU reads {len(covered)} of "
              f"{len(real)} values apart from the restored CLAP values, so a refresh skipped elsewhere could not read "
              "apart")
        return 1
    print(f"  ok    BASELINE: a fresh AU reads the {len(real)} CLAP ids at a fresh CLAP instance's values (digest "
          f"{fv.group(2)}), every one apart from the restored CLAP value (COVERAGE); its fresh ClassInfo is "
          f"{fi.group(2)} bytes, not the chunk (digest {fi.group(3)}, the chunk's {fnv(data)})")

    # RESTORE and LISTENER: the patched preview's AU.
    listener_saves = 0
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
            saves = LISTENER_SAVE.findall(text)
            listener_saves = len(saves)
            for where, r, n, d in saves:
                print(f"  REPORTED {row}: the in-listener save, {where} SetProperty, returned {r} with "
                      f"{'the chunk, byte for byte by its digest' if d == fnv(data) else f'{n} bytes, NOT the chunk'}")
                if r != "0" or d != fnv(data):
                    errs.append(f"{row}: an in-listener save, {where} SetProperty, returned {r} with {n} bytes "
                                f"{'(the chunk)' if d == fnv(data) else f'digest {d}, not the chunk'}: a host saving on "
                                f"the change notification would save that:\n{text}")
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

    # THE LEGS (ADR-418 r8): a save and two restores made with the unit uninitialised, on the patched preview's AU.
    for leg in LEGS:
        rc, text, vals, back = run_leg(exe, tree / AU_BUNDLE, leg, chunk, work, "patched")
        if leg != "uninit-save":
            for line in REPORTED.findall(text):
                print(f"  REPORTED {leg.upper()}: {line}")
        bad = leg_problems(leg, rc, text, vals, back, data, clap_v)
        if bad:
            errs.append(f"{leg.upper()}: {'; '.join(bad)}:\n{text}")
        else:
            rv = AU_VALUES.search(text)
            what = ("gated: the save alone, made after AudioUnitUninitialize, returns noErr and the restored chunk "
                    "byte for byte (the values it reads after Uninitialize are printed, not gated)" if leg == "uninit-save" else
                    f"SetProperty -> 0 with the unit uninitialised, then every one of the {rv.group(1)} AU values the "
                    f"restored CLAP value (digest {rv.group(2)}) and the ClassInfo the chunk")
            print(f"  ok    {leg.upper()}: exit 0, {what}")

    # NEVER-INIT-SAVE (round 10's minor): a save of a unit the host never initialised gets noErr and the fresh
    # initialised save's bytes (BASELINE's fresh ClassInfo, by size and digest).
    rc, text, _, _ = run_leg(exe, tree / AU_BUNDLE, "never-init-save", "-", work, "patched")
    after = AFTER_RESULT.search(text)
    if rc == 0 and after and after.group(1) == "0" and after.group(2) == fi.group(2) and after.group(3) == fi.group(3):
        print(f"  ok    NEVER-INIT-SAVE: exit 0, a save with no AudioUnitInitialize at all returns noErr and the fresh "
              f"initialised save ({fi.group(2)} bytes, digest {fi.group(3)})")
    else:
        errs.append(f"NEVER-INIT-SAVE: exit {rc}, the save {after.groups() if after else 'not printed'}, not noErr with "
                    f"the fresh initialised save ({fi.group(2)} bytes, digest {fi.group(3)}):\n{text}")

    # THE EDIT LEGS (round 10, ADR-418 r9, the human: "Carry them over"): a host's AudioUnitSetParameter while the
    # wrapper's CLAP is inactive, then the save, then a reopened instance given it. One edit of each parameter kind.
    info = work / "clap.info"
    rc_i, text_i = vro.clap_bench(tree / "clap_state_bench", tree / vro.CLAP_BUNDLE, "-", work / "scratch.chunk",
                                  info_out=info)
    picks = vro.pick_edits(vro.param_info(info), [work / "au.fresh.values", clap_v])
    if rc_i != 0 or len(picks) != len(vro.KINDS):
        errs.append(f"EDIT: no edit of every kind {vro.KINDS} (clap_state_bench --info-out exit {rc_i}, picked {picks}):"
                    f"\n{text_i}")
        return report(errs)
    print("  ok    EDIT: the edits, one per kind: " + ", ".join(f"{k} {i} to {v!r}" for i, k, v, _, _ in picks))
    fresh_au = work / "au.fresh.values"
    for leg in KEEP_LEGS + (RESTORE_LEG,):
        rc, text, vals = run_edit_leg(exe, tree / AU_BUNDLE, leg, picks, chunk if leg == RESTORE_LEG else None, work,
                                      "patched")
        bad, v = edit_problems(leg, rc, text, vals, picks, fresh_au, clap_v)
        if bad:
            errs.append(f"{leg.upper()}: {'; '.join(bad)}:\n{text}")
        else:
            print(f"  ok    {leg.upper()}: exit 0, every call noErr, the edits read {v} in the reopened save"
                  + ("; the whole reopened document is the restored chunk's" if leg == RESTORE_LEG else
                     "; the first instance shows them, and no other value moved"))
    # REFUSED-RESTORE (round 11, gated; the lead's reading of round 10's departure, open to the human's overrule): a
    # chunk the plug-in refuses after the edits replaced nothing, so the marks stay and every edit is carried: KEPT.
    junk = work / "refused.chunk"
    junk.write_bytes(b"not a horde chunk\n")
    rc, text, vals = run_edit_leg(exe, tree / AU_BUNDLE, RESTORE_LEG, picks, junk, work, "refused")
    v = edit_verdicts(text, picks, fresh_au, clap_v)
    bad = ([f"exit {rc}"] if rc != 0 else []) + edit_calls(text, len(picks))
    if bad or len(v) != len(picks) or any(w != "KEPT" for w in v.values()):
        errs.append(f"REFUSED-RESTORE: a refused chunk after the edits: the edits read {v}, each must read KEPT (the "
                    f"marks stay); {'; '.join(bad) or 'the calls were noErr'}:\n{text}")
    else:
        print(f"  ok    REFUSED-RESTORE: a chunk horde refuses after the edits replaced nothing: the edits read {v} "
              "(the lead's reading: the marks stay; open to the human's overrule)")

    # THE ORDER LEGS (round 11): Preset set first or last among the edits while uninitialised. P is the preset
    # make_chunk's named save names; its values are the CLAP read of that save (a fresh save naming P: P's own values).
    named = work / "clap.named.chunk"
    pm = re.search(rb"^preset (\d+)$", named.read_bytes(), re.M) if named.is_file() else None
    preset_v = work / "clap.preset.values"
    rc_p, text_p = vro.clap_bench(tree / "clap_state_bench", tree / vro.CLAP_BUNDLE, named, work / "scratch.chunk",
                                  preset_v) if pm else (None, "no named chunk")
    preset_id = next((i for i, _, _, _, name in vro.param_info(info) if name == "Preset"), None)
    picks_p = vro.pick_edits(vro.param_info(info), [fresh_au, clap_v, preset_v])
    if pm is None or rc_p != 0 or preset_id is None or len(picks_p) != len(vro.KINDS):
        errs.append(f"ORDER: no preset P, its values, a Preset parameter or edits of every kind apart from P's (named "
                    f"save {'found' if pm else 'missing'}, clap_state_bench exit {rc_p}, Preset id {preset_id}, picked "
                    f"{picks_p}):\n{text_p}")
        return report(errs)
    P = int(pm.group(1))
    preset_edit = (preset_id, "preset", float(P), None, None)
    order_edits = {"first": [preset_edit] + picks_p, "last": picks_p + [preset_edit]}
    print(f"  ok    ORDER: preset P {P} (Preset id {preset_id}); the edits, apart from P's values too: "
          + ", ".join(f"{k} {i} to {v!r}" for i, k, v, _, _ in picks_p))

    def order_legs(bundle, tag):
        """-> {(order, base): (problems, verdicts, text)} for the four order legs on `bundle`."""
        out = {}
        for order in PRESET_ORDERS:
            for base in PRESET_BASES:
                rc, text, vals = run_edit_leg(exe, bundle, base, order_edits[order], None, work, f"{tag}.preset-{order}")
                bad, v = preset_problems(order, rc, text, vals, order_edits[order], preset_id, preset_v, fresh_au)
                out[(order, base)] = (bad, v, text)
        return out
    for (order, base), (bad, v, text) in order_legs(tree / AU_BUNDLE, "patched").items():
        row = f"UNINIT-EDIT-PRESET-{order.upper()} ({base})"
        if bad:
            errs.append(f"{row}: {'; '.join(bad)}:\n{text}")
        else:
            print(f"  ok    {row}: Preset {'before' if order == 'first' else 'after'} the edits, the reopened save "
                  f"reads {v}, " + ("the rest preset P's: each edit lands on the preset picked before it" if order == "first"
                                    else "everything preset P's: the preset picked after the edits replaces them"))

    # THE WINDOW'S OWN EDITS (round 12): Preset P through horde's window, the edits through the host, the run loop
    # between, so the wrapper's onIdle carries and flushes as a host's main thread lets it.
    def window_legs(bundle, tag):
        """-> {(order, base): (problems, verdicts, the window's reopened Preset, text)} for the four WINDOW-PRESET legs."""
        out = {}
        for order in WINDOW_ORDERS:
            for base in PRESET_BASES:
                rc, text, vals = run_window_leg(exe, bundle, base, order, picks_p, preset_id, P, work, tag)
                out[(order, base)] = window_problems(order, rc, text, vals, picks_p, P, preset_v, fresh_au) + (text,)
        return out
    for (order, base), (bad, v, _, text) in window_legs(tree / AU_BUNDLE, "patched").items():
        row = f"WINDOW-PRESET-{order.upper()} ({base})"
        if bad:
            errs.append(f"{row}: {'; '.join(bad)}:\n{text}")
        else:
            print(f"  ok    {row}: the window's Preset P {'before' if order == 'first' else 'after'} the host's edits, "
                  f"the reopened save reads {v}, " +
                  ("the rest preset P's: each host edit lands on the window's pick made before it" if order == "first"
                   else "everything preset P's, and the first instance shows P: the window's pick made after the "
                        "host's edits replaces them, and the host heard it"))
    # UNINIT-EDIT-CLEANUP-IDLE (round 12): the cleanup keep leg with the run loop running before the save.
    idle_after = ("--idle", str(IDLE_MS))

    def cleanup_idle(bundle, tag):
        rc, text, vals = run_edit_leg(exe, bundle, "uninit-edit-cleanup", picks, None, work, f"{tag}.idle", idle_after)
        bad, v = edit_problems("uninit-edit-cleanup", rc, text, vals, picks, fresh_au, clap_v)
        return bad, v, text
    bad, v, text = cleanup_idle(tree / AU_BUNDLE, "patched")
    if bad:
        errs.append(f"UNINIT-EDIT-CLEANUP-IDLE: {'; '.join(bad)}:\n{text}")
    else:
        print(f"  ok    UNINIT-EDIT-CLEANUP-IDLE: {IDLE_MS} ms of run loop between the edits and the save, the edits read "
              f"{v} in the reopened save; the first instance shows them, and no other value moved")

    # THE WINDOW AND PAGE EDITS (round 13; ADR-418 r3 and r2, the lead's direction: every fix gated on the AU, the VST3
    # and the CLAP smoke). W: a preset neither a fresh instance nor the chunk names; the page's set: the continuous
    # edit's key, on a 0..1 row (its host form is its v, preview_plugin.cpp v_to_host).
    page = next(((i, name, v) for i, kind, v, lo, hi in picks if kind == "continuous" and (lo, hi) == (0.0, 1.0)
                 for j, _, _, _, name in vro.param_info(info) if j == i), None)
    taken = {f32(x) for x in (dict(vro.dump(fresh_au)).get(preset_id), dict(vro.dump(clap_v)).get(preset_id)) if x is not None}
    W = next((w for w in range(0, 99) if f32(w) not in taken), None)
    if page is None or W is None:
        errs.append(f"WINDOW: no continuous page edit on a 0..1 row ({picks}) or preset apart from the fresh and restored "
                    f"ones ({taken})")
        return report(errs, listener_saves)
    both = ["--window", f"{preset_id}={float(W)!r}", "--page", f"{page[0]}={page[1]}={page[2]!r}"]
    heard_steps = ["--window", f"{preset_id}={float(W)!r}", "--idle", str(IDLE_MS), "--show", str(preset_id)]
    print(f"  ok    WINDOW: the window's Preset {W} (id {preset_id}) and the page's {page[1]} (id {page[0]}) to {page[2]!r}")

    def then_restore(bundle, tag):
        """WINDOW-THEN-RESTORE: the window's pick and the page's set while uninitialised, no idle, SetProperty(ClassInfo)
        with the chunk, the save: the chunk byte for byte, and the reopened document the chunk's."""
        rc, text, back, vals = run_steps(exe, bundle, RESTORE_LEG, both, chunk, work, f"{tag}.window")
        bad = step_calls(rc, text, 2)
        if back != data:
            bad.append(f"the save is {'missing' if back is None else f'{len(back)} bytes, not the chunk'}")
        off = apart(vals, clap_v)
        if off:
            bad.append(f"the reopened document reads {len(off)} values apart from the restored chunk ({off[:12]})")
        return bad, text

    def inactive_edit(bundle, tag):
        """INACTIVE-WINDOW-EDIT: AudioUnitInitialize, AudioUnitUninitialize, the window's pick and the page's set, no
        idle, the save, the reopen: each step's verdict."""
        rc, text, _, _ = run_steps(exe, bundle, "uninit-edit-cleanup", both, None, work, f"{tag}.window")
        return step_calls(rc, text, 2), step_verdicts(text, fresh_au, clap_v), text

    def heard(bundle, tag):
        """WINDOW-PRESET-HEARD: the window's pick with the unit never initialised, 50 ms of run loop, then what the
        host's panel shows, before any save -> (the problems, the value shown)."""
        rc, text, _, _ = run_steps(exe, bundle, "uninit-edit-never", heard_steps, None, work, f"{tag}.heard")
        shown = SHOW_LINE.findall(text)
        bad = ([] if rc == 0 else [f"exit {rc}"]) + ([] if STEP_QUEUED.findall(text) == ["queued"] else ["the window's edit not queued"])
        if len(shown) != 1 or shown[0][1] or f32(shown[0][2]) != f32(W):
            bad.append(f"the panel shows Preset {shown[0][2] if shown else 'nothing'} {IDLE_MS} ms after the window's pick "
                       f"{W}, before any save")
        return bad, (shown[0][2] if len(shown) == 1 else None), text
    bad, text = then_restore(tree / AU_BUNDLE, "patched")
    if bad:
        errs.append(f"WINDOW-THEN-RESTORE: {'; '.join(bad)} (ADR-418 r3: the restore replaces the window and page edits "
                    f"that arrived before it):\n{text}")
    else:
        print(f"  ok    WINDOW-THEN-RESTORE: the window's Preset {W} and the page's set while uninitialised, then "
              f"SetProperty(ClassInfo) with no idle between: the save is the chunk byte for byte and the reopened document "
              f"the chunk's (ADR-418 r3)")
    calls, v, text = inactive_edit(tree / AU_BUNDLE, "patched")
    if calls or len(v) != 2 or any(x != "KEPT" for _, _, x in v):
        errs.append(f"INACTIVE-WINDOW-EDIT: {'; '.join(calls) or 'the calls ran'}, the reopened save reads {v}, each must "
                    f"read KEPT (ADR-418 r2):\n{text}")
    else:
        print(f"  ok    INACTIVE-WINDOW-EDIT: after AudioUnitUninitialize, the window's Preset {W} and the page's set with "
              f"no idle, the save, a reopened instance reads {v} (ADR-418 r2)")
    bad, shown, text = heard(tree / AU_BUNDLE, "patched")
    if bad:
        errs.append(f"WINDOW-PRESET-HEARD: {'; '.join(bad)}:\n{text}")
    else:
        print(f"  ok    WINDOW-PRESET-HEARD: the window's Preset {W} with the unit never initialised: {IDLE_MS} ms later, "
              f"before any save, the host's panel shows {shown} (the carry's flush on request; ASKED-IGNORED's leg)")

    # THE WINDOW PINNED (round 11; ADR-418 r10, the human: "Find out first"): the AU's initialised-but-not-rendering
    # window at its measured verdicts, pending the human's ruling on the Live check; and the control that renders.
    # Round 13 (the lead's direction): the window's and the page's edits made there, pinned at their measured LOST.
    # Round 14 (reviewer finding): r10 does not cover them (ADR-418 r2 names a queued edit), so the pin is an open hole
    # pending the human's ruling, said as one.
    rc, text, _, _ = run_steps(exe, tree / AU_BUNDLE, "init-edit-unrendered", both, None, work, "pinned.window")
    calls, v = step_calls(rc, text, 2), step_verdicts(text, fresh_au, clap_v)
    if calls or len(v) != 2 or any(x != PINNED_WINDOW for _, _, x in v):
        errs.append(f"PINNED INIT-WINDOW-UNRENDERED CHANGED (the window's and the page's edits with the unit initialised, "
                    f"saved before any render): {'; '.join(calls) or 'the calls ran'}, the reopened save reads {v}, not "
                    f"every step {PINNED_WINDOW} as measured. The window's behaviour moved: look at it, and the pin moves "
                    f"only with the human's ruling (ADR-418 r2's queued edit, not covered by r10):\n{text}")
    else:
        print(f"  PINNED INIT-WINDOW-UNRENDERED (the window's and the page's edits with the unit initialised, saved before "
              f"any render): {v}, as measured; an OPEN HOLE, pinned pending the human's ruling (ADR-418 r2 names a queued "
              f"edit; r10 does not cover it)")
    for leg, want, what in PINNED:
        rc, text, vals = run_edit_leg(exe, tree / AU_BUNDLE, leg, picks, None, work, "pinned")
        v = edit_verdicts(text, picks, fresh_au, clap_v)
        bad = ([f"exit {rc}"] if rc != 0 else []) + edit_calls(text, len(picks))
        moved = apart(vals, fresh_au)
        if bad or len(v) != len(picks) or any(w != want for w in v.values()) or moved:
            errs.append(f"PINNED {leg.upper()} CHANGED ({what}): the edits read {v} with {len(moved)} value(s) of the "
                        f"reopened document apart from a fresh one ({moved[:12]}), not every edit {want} on a fresh "
                        f"document as measured; {'; '.join(bad) or 'the calls were noErr'}. The window's behaviour moved: "
                        f"look at it, and the pin moves only with the human's ruling (ADR-418 r10):\n{text}")
        else:
            print(f"  PINNED {leg.upper()} ({what}): every edit {want}, the reopened document a fresh one, as measured; "
                  "pinned pending the human's ruling (ADR-418 r10)")
    rc, text, vals = run_edit_leg(exe, tree / AU_BUNDLE, RENDERED, picks, None, work, "pinned")
    rr = RENDER_RESULT.search(text)
    bad, v = edit_problems(RENDERED, rc, text, vals, picks, fresh_au, clap_v)
    if rr is None or rr.group(2) != "0":
        bad.append(f"AudioUnitRender -> {rr.group(2) if rr else 'not printed'}")
    if bad:
        errs.append(f"control read red: {RENDERED.upper()} (the pins' control: one render before the save) did not "
                    f"read every edit KEPT, so the drive cannot tell the window's LOST from a blind one: "
                    f"{'; '.join(bad)}:\n{text}")
    else:
        print(f"  PASS  control {RENDERED.upper()}: one AudioUnitRender ({rr.group(1)} frames) -> 0 before the save, "
              f"and the edits read {v}: the drive sees a kept edit in that window, so the pinned LOST rows are the "
              "missing render's")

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

    # UNPATCHED and SAVE-REFUSAL (must fail): the bare wrapper's AU is refused in every leg; the patched one with
    # SaveState's refusal alone restored is refused in UNINIT-SAVE alone.
    _, libs = vro.cache_args(tree)
    pristine = (libs or cwp.ROOT / "libs") / "clap-wrapper/src/wrapasauv2.cpp"
    guard = "  " + cwp.AU_GUARD + "\n"
    if not pristine.is_file() or patched.count(SAVE_AT + guard) != 1:
        errs.append(f"the refusal controls have no bare wrapasauv2.cpp at {pristine} or no single SaveState guard in "
                    "the patched copy: update SAVE_AT")
        return report(errs)
    save_refusal = patched.replace(SAVE_AT + guard, SAVE_AT + "  " + cwp.AU_REFUSAL + "\n", 1)
    for row, what, content, red_in in (("UNPATCHED", "the bare wrapper's wrapasauv2.cpp", pristine.read_bytes(), LEGS),
                                       ("SAVE-REFUSAL", "the SaveState-refusal AU plant", save_refusal.encode("utf-8"),
                                        ("uninit-save",))):
        if not vro.build_replaced(content, what, errs, copy=AU_COPY, rule=AU_RULE, target=AU_TARGET):
            return report(errs)
        rc, text = au_bench(exe, vro.CONTROL / AU_BUNDLE, "-")
        cv = AU_VALUES.search(text)
        if rc != 0 or cv is None or cv.group(2) != want_fresh:
            errs.append(f"{row} miscalibrated: its fresh read (exit {rc}, digest {cv and cv.group(2)}) is not the "
                        f"patched AU's ({want_fresh}):\n{text}")
            continue
        for leg in LEGS:
            rc, text, vals, back = run_leg(exe, vro.CONTROL / AU_BUNDLE, leg, chunk, work, row.lower())
            bad = leg_problems(leg, rc, text, vals, back, data, clap_v)
            if leg in red_in:
                if bad and refused_call(leg, text):
                    print(f"  PASS  control {row} {leg.upper()}: {what} is refused (kAudioUnitErr_Uninitialized, "
                          f"{UNINITIALIZED}) and the leg reads red by its outcome: {'; '.join(bad)}")
                else:
                    errs.append(f"control read green: {row} {leg.upper()}: {what} was not refused with "
                                f"kAudioUnitErr_Uninitialized and red by its outcome ({'; '.join(bad) or 'it reads green'}):"
                                f"\n{text}")
            elif bad:
                errs.append(f"{row} {leg.upper()}: {what} must read green here (it restores only SaveState's refusal), "
                            f"so the leg that reads it red is red for its own call alone: {'; '.join(bad)}:\n{text}")
            else:
                print(f"  ok    {row} {leg.upper()}: {what} reads green here, as it must (only the save is refused)")
        rc, text, _, _ = run_leg(exe, vro.CONTROL / AU_BUNDLE, "never-init-save", "-", work, row.lower())
        if refused_call("uninit-save", text):
            print(f"  PASS  control {row} NEVER-INIT-SAVE: {what} refuses a save with no AudioUnitInitialize "
                  f"(kAudioUnitErr_Uninitialized, {UNINITIALIZED})")
        else:
            errs.append(f"control read green: {row} NEVER-INIT-SAVE: {what} did not refuse a save with no "
                        f"AudioUnitInitialize with kAudioUnitErr_Uninitialized:\n{text}")
    # CARRY-ABSENT (must fail, each keep leg): the wrapper without the carry patch, the state patch alone (the bare
    # wrapasauv2.cpp with its two refusals made the instance guard): every edit must read LOST with the save noErr. And
    # the restore plants on the patched copy: RESTORE-CARRIES (the marks sent where RestoreState clears them; REPORTED)
    # and HELD (the marked values read before the load and handed over after it; must fail in UNINIT-EDIT-THEN-RESTORE
    # alone).
    if patched.count(DROP_AT) != 1:
        errs.append("the restore plants have no single DROP_AT anchor in the patched copy: update DROP_AT")
        return report(errs, listener_saves)
    state_only = pristine.read_text(encoding="utf-8").replace("  " + cwp.AU_REFUSAL, "  " + cwp.AU_GUARD)
    if patched.count(SORT_AT) != 1:
        errs.append("the ID-ORDER plant has no single SORT_AT anchor (the carry's sort) in the patched copy: update "
                    "clap_wrapper_patch_check.CARRY_SORT")
        return report(errs, listener_saves)
    for row, what, content in (("CARRY-ABSENT", "the wrapper without the carry patch", state_only),
                               ("RESTORE-CARRIES", "the restore-carries AU plant", patched.replace(DROP_AT, DROP_SENDS, 1)),
                               ("HELD", "the held-across-restore AU plant", patched.replace(DROP_AT, DROP_HELD, 1)),
                               ("ID-ORDER", "the id-order carry plant (its sort by stamp deleted)",
                                patched.replace(SORT_AT, "", 1))):
        if not vro.build_replaced(content.encode("utf-8"), what, errs, copy=AU_COPY, rule=AU_RULE, target=AU_TARGET):
            return report(errs, listener_saves)
        rc, text = au_bench(exe, vro.CONTROL / AU_BUNDLE, "-")
        cv = AU_VALUES.search(text)
        if rc != 0 or cv is None or cv.group(2) != want_fresh:
            errs.append(f"{row} miscalibrated: its fresh read (exit {rc}, digest {cv and cv.group(2)}) is not the "
                        f"patched AU's ({want_fresh}):\n{text}")
            continue
        for leg in KEEP_LEGS + (RESTORE_LEG,):
            rc, text, vals = run_edit_leg(exe, vro.CONTROL / AU_BUNDLE, leg, picks, chunk if leg == RESTORE_LEG else None,
                                          work, row.lower())
            bad, v = edit_problems(leg, rc, text, vals, picks, fresh_au, clap_v)
            if row == "RESTORE-CARRIES":
                print(f"  REPORTED {row} {leg.upper()}: {what} reads {'green' if not bad else 'red'}, the edits {v}")
                continue
            red_here = (row == "CARRY-ABSENT" and leg in KEEP_LEGS) or (row == "HELD" and leg == RESTORE_LEG)
            saved_ok = (AFTER_RESULT.search(text) or [None, None])[1] == "0"
            if red_here:
                wanted = "LOST" if row == "CARRY-ABSENT" else "KEPT"
                if bad and saved_ok and v and all(w == wanted for w in v.values()):
                    print(f"  PASS  control {row} {leg.upper()}: {what} reads every edit {wanted} with the save noErr, "
                          f"red by its outcome")
                else:
                    errs.append(f"control read green: {row} {leg.upper()}: {what} did not read every edit {wanted} "
                                f"with the save noErr (edits {v}; {'; '.join(bad) or 'it reads green'}):\n{text}")
            elif bad:
                errs.append(f"{row} {leg.upper()}: {what} must read green here, so the leg it reads red is red for its "
                            f"own reason alone: {'; '.join(bad)}:\n{text}")
            else:
                print(f"  ok    {row} {leg.upper()}: {what} reads green here, as it must")
        if row != "ID-ORDER":
            continue
        # ID-ORDER (must fail in the two PRESET-FIRST legs alone): Preset goes last whatever the host's order, so every
        # edit set after it reads PRESET (lost to it); PRESET-LAST, where Preset is last anyway, reads green.
        for (order, base), (bad, v, text) in order_legs(vro.CONTROL / AU_BUNDLE, "id-order").items():
            leg = f"UNINIT-EDIT-PRESET-{order.upper()} ({base})"
            saved_ok = (AFTER_RESULT.search(text) or [None, None])[1] == "0"
            if order == "first":
                if bad and saved_ok and v and all(w == ("KEPT" if i == preset_id else "PRESET") for i, w in v.items()):
                    print(f"  PASS  control {row} {leg}: {what} reads every edit PRESET (lost to the preset set before "
                          "it) with the save noErr, red by its outcome")
                else:
                    errs.append(f"control read green: {row} {leg}: {what} did not read every edit PRESET with the save "
                                f"noErr (edits {v}; {'; '.join(bad) or 'it reads green'}):\n{text}")
            elif bad:
                errs.append(f"{row} {leg}: {what} must read green here (Preset is last in the host's order too), so the "
                            f"leg it reads red is red for its order alone: {'; '.join(bad)}:\n{text}")
            else:
                print(f"  ok    {row} {leg}: {what} reads green here, as it must")
    # IDLE-ABSENT and ASKED-IGNORED (round 12, the rows in the docstring): the patch without its onIdle carry, and the
    # carry deaf to horde's flush request.
    if patched.count(IDLE_AT) != 1 or patched.count(ASKED_AT) != 1:
        errs.append("the round-12 plants have no single IDLE_AT or ASKED_AT anchor in the patched copy: update them")
        return report(errs, listener_saves)
    for row, what, content in (("IDLE-ABSENT", "the carry patch without its onIdle carry", patched.replace(IDLE_AT, "", 1)),
                               ("ASKED-IGNORED", "the carry deaf to horde's flush request",
                                patched.replace(ASKED_AT, ASKED_IGNORED, 1))):
        if not vro.build_replaced(content.encode("utf-8"), what, errs, copy=AU_COPY, rule=AU_RULE, target=AU_TARGET):
            return report(errs, listener_saves)
        rc, text = au_bench(exe, vro.CONTROL / AU_BUNDLE, "-")
        cv = AU_VALUES.search(text)
        if rc != 0 or cv is None or cv.group(2) != want_fresh:
            errs.append(f"{row} miscalibrated: its fresh read (exit {rc}, digest {cv and cv.group(2)}) is not the "
                        f"patched AU's ({want_fresh}):\n{text}")
            continue
        bad, v, text = cleanup_idle(vro.CONTROL / AU_BUNDLE, row.lower())
        saved_ok = (AFTER_RESULT.search(text) or [None, None])[1] == "0"
        if row == "IDLE-ABSENT":
            if bad and saved_ok and v and all(x == "LOST" for x in v.values()):
                print(f"  PASS  control {row} UNINIT-EDIT-CLEANUP-IDLE: {what} reads every edit LOST with the save "
                      "noErr (horde's rescan on that tick wrote its own values over them), red by its outcome")
            else:
                errs.append(f"control read green: {row} UNINIT-EDIT-CLEANUP-IDLE: {what} did not read every edit LOST "
                            f"with the save noErr (edits {v}; {'; '.join(bad) or 'it reads green'}):\n{text}")
        elif bad:
            errs.append(f"{row} UNINIT-EDIT-CLEANUP-IDLE: {what} must read green here (the host's marks still make a "
                        f"flush), so the legs it reads red are red for the request alone: {'; '.join(bad)}:\n{text}")
        else:
            print(f"  ok    {row} UNINIT-EDIT-CLEANUP-IDLE: {what} reads green here, as it must")
        for (order, base), (bad, v, wp, text) in window_legs(vro.CONTROL / AU_BUNDLE, row.lower()).items():
            leg = f"WINDOW-PRESET-{order.upper()} ({base})"
            saved_ok = (AFTER_RESULT.search(text) or [None, None])[1] == "0"
            if order == "first":
                if bad:
                    errs.append(f"{row} {leg}: {what} must read green here (the window's pick comes first, so the "
                                f"order it breaks is not in play), so the leg it reads red is red for its order alone: "
                                f"{'; '.join(bad)}:\n{text}")
                else:
                    print(f"  ok    {row} {leg}: {what} reads green here, as it must")
            elif row == "IDLE-ABSENT" and base == "uninit-edit-cleanup":
                print(f"  REPORTED {row} {leg}: {what} reads the edits {v} ({'red' if bad else 'green'}): wiped before "
                      "the pick, as in UNINIT-EDIT-CLEANUP-IDLE, and LOST reads as PRESET at these ids")
            elif row == "IDLE-ABSENT":
                if bad and saved_ok and v and all(x == "KEPT" for x in v.values()):
                    print(f"  PASS  control {row} {leg}: {what} reads every host edit KEPT over the window's later "
                          "pick with the save noErr, red by its outcome")
                else:
                    errs.append(f"control read green: {row} {leg}: {what} did not read every host edit KEPT over the "
                                f"window's later pick with the save noErr (edits {v}; {'; '.join(bad) or 'it reads green'}):"
                                f"\n{text}")
            elif not bad:
                # Round 13: horde's own save applies the queue while inactive (ADR-418 r2), so the pick is in the save
                # without the flush; its loss here moved to the combination below (ASKED-IGNORED with SAVE-NO-DRAIN).
                print(f"  ok    {row} {leg}: {what} reads green here, as it must since round 13: horde's save applies "
                      "the queued pick itself (ADR-418 r2)")
            else:
                errs.append(f"{row} {leg}: {what} must read green here since round 13 (horde's save applies the queued "
                            f"pick, ADR-418 r2): {'; '.join(bad)}:\n{text}")
        if row == "ASKED-IGNORED":
            # Round 13: the flush on request is still the AU's only way to tell the host's panel a pick made while the
            # unit is uninitialised before any save; this is the leg that holds it (the plant's must-fail since round 13).
            bad, shown, text = heard(vro.CONTROL / AU_BUNDLE, row.lower())
            if bad and shown is not None and f32(shown) != f32(W):
                print(f"  PASS  control {row} WINDOW-PRESET-HEARD: {what} leaves the host's panel at Preset {shown} {IDLE_MS} "
                      f"ms after the window's pick {W}, red by its outcome")
            else:
                errs.append(f"control read green: {row} WINDOW-PRESET-HEARD: {what} did not leave the panel apart from the "
                            f"window's pick ({'; '.join(bad) or 'it reads green'}):\n{text}")

    # HORDE'S PLANTS (round 13): preview-impl planted in the control tree (vro.build_horde_planted), each build
    # calibrated as every control here. EDIT-BEATS-RESTORE (the drain applies an edit whatever restore it arrived
    # before) must read WINDOW-THEN-RESTORE red and INACTIVE-WINDOW-EDIT green. SAVE-NO-DRAIN alone reads
    # INACTIVE-WINDOW-EDIT KEPT on the AU, gated so: the carry's flush on request at the save applies the queue first,
    # so the AU has two guards. SAVE-NO-DRAIN with ASKED-IGNORED (neither guard) must read both steps LOST and lose the
    # window's pick from both WINDOW-PRESET-LAST saves (round 12's ASKED-IGNORED rows, retargeted).
    asked_ignored = patched.replace(ASKED_AT, ASKED_IGNORED, 1)
    try:
        for row, defines, content in (("EDIT-BEATS-RESTORE", (vro.EDIT_BEATS_RESTORE,), patched),
                                      ("SAVE-NO-DRAIN", (vro.SAVE_NO_DRAIN,), patched),
                                      ("SAVE-NO-DRAIN+ASKED-IGNORED", (vro.SAVE_NO_DRAIN,), asked_ignored)):
            what = f"horde's {row.lower()} plant"
            if not vro.build_horde_planted(defines, content.encode("utf-8"), what, errs, copy=AU_COPY, rule=AU_RULE,
                                           target=AU_TARGET):
                return report(errs, listener_saves)
            rc, text = au_bench(exe, vro.CONTROL / AU_BUNDLE, "-")
            cv = AU_VALUES.search(text)
            if rc != 0 or cv is None or cv.group(2) != want_fresh:
                errs.append(f"{row} miscalibrated: its fresh read (exit {rc}, digest {cv and cv.group(2)}) is not the "
                            f"patched AU's ({want_fresh}):\n{text}")
                continue
            bad, text = then_restore(vro.CONTROL / AU_BUNDLE, row.lower())
            calls, v, text_i = inactive_edit(vro.CONTROL / AU_BUNDLE, row.lower())
            kept = not calls and len(v) == 2 and all(x == "KEPT" for _, _, x in v)
            lost = not calls and len(v) == 2 and all(x == "LOST" for _, _, x in v)
            if row == "EDIT-BEATS-RESTORE":
                if bad and not any(b.startswith("exit") or b.startswith("the save ->") for b in bad):
                    print(f"  PASS  control {row} WINDOW-THEN-RESTORE: {what} reads red by its outcome: {'; '.join(bad)}")
                else:
                    errs.append(f"control read green: {row} WINDOW-THEN-RESTORE: {what} did not lose the restore to the "
                                f"earlier window and page edits ({'; '.join(bad) or 'it reads green'}):\n{text}")
            elif bad:
                errs.append(f"{row} WINDOW-THEN-RESTORE: {what} must read green here: {'; '.join(bad)}:\n{text}")
            else:
                print(f"  ok    {row} WINDOW-THEN-RESTORE: {what} reads green here, as it must")
            if row == "SAVE-NO-DRAIN+ASKED-IGNORED":
                if lost:
                    print(f"  PASS  control {row} INACTIVE-WINDOW-EDIT: {what} reads both steps LOST, red by its outcome")
                else:
                    errs.append(f"control read green: {row} INACTIVE-WINDOW-EDIT: {what} did not lose both steps "
                                f"({'; '.join(calls) or v}):\n{text_i}")
                for (order, base), (wbad, wv, wp, wtext) in window_legs(vro.CONTROL / AU_BUNDLE, row.lower()).items():
                    leg = f"WINDOW-PRESET-{order.upper()} ({base})"
                    saved_ok = (AFTER_RESULT.search(wtext) or [None, None])[1] == "0"
                    if order == "first":
                        if wbad:
                            errs.append(f"{row} {leg}: {what} must read green here: {'; '.join(wbad)}:\n{wtext}")
                        else:
                            print(f"  ok    {row} {leg}: {what} reads green here, as it must")
                    elif wbad and saved_ok and wp is not None and f32(wp) != f32(P):
                        print(f"  PASS  control {row} {leg}: {what} reads Preset {wp} in the reopened save, not the "
                              f"window's pick P {P} (never flushed, never applied by the save), red by its outcome")
                    else:
                        errs.append(f"control read green: {row} {leg}: {what} did not lose the window's pick from the "
                                    f"reopened save with the save noErr (Preset {wp}; {'; '.join(wbad) or 'it reads green'}):"
                                    f"\n{wtext}")
            elif kept:
                print(f"  ok    {row} INACTIVE-WINDOW-EDIT: {what} reads {v}, green here, as it must"
                      + (" (the AU's second guard: the carry's flush on request at the save)" if row == "SAVE-NO-DRAIN" else ""))
            else:
                errs.append(f"{row} INACTIVE-WINDOW-EDIT: {what} must read green here: {'; '.join(calls) or v}:\n{text_i}")
    finally:
        why = vro.plant_impl(())   # the control tree's preview-impl unplanted for the next build of it
        if why:
            errs.append(f"the control's preview-impl could not be unplanted: {why}")
    return report(errs, listener_saves)


def report(errs, listener_saves=None):
    for e in errs:
        print(f"  FAIL  {e}")
    if errs:
        print(f"au_restore_order_check: RED ({len(errs)} problem(s))")
        return 1
    print(f"au_restore_order_check: GREEN (the patched AU takes the chunk as its ClassInfo with noErr and then reads "
          f"every value as the CLAP plug-in does, with a host saving inside the notification too ({listener_saves} "
          f"in-listener save(s), each noErr and the chunk); it saves with the unit uninitialised and restores before "
          f"its first AudioUnitInitialize and after an AudioUnitUninitialize, each noErr, the chunk and every value; "
          f"a save before any AudioUnitInitialize is the fresh save; a value set while the CLAP is inactive is in "
          f"the save and the reopened document after Uninitialize, before any Initialize and across a later one, "
          f"and a restore after it replaces it; the no-rescan and tail-store plants read apart; the bare wrapper is "
          f"refused in all three legs and NEVER-INIT-SAVE and the SaveState-refusal plant in UNINIT-SAVE and "
          f"NEVER-INIT-SAVE alone; without the carry patch every edit reads LOST and the held-across-restore plant "
          f"reads every edit KEPT over the restore; a refused restore keeps the edits; the carry keeps the host's "
          f"order, Preset before the edits or after them, and the id-order plant reads the edits lost to the preset; "
          f"a window preset pick after the host's edits replaces them in the save and shows on the host's panel, one "
          f"before them stays under them, and edits made after an Uninitialize survive the run loop; without the idle "
          f"carry they are lost to horde's rescan and kept over a later window pick, and a carry deaf to horde's flush "
          f"request leaves the host's panel without a window pick made before any save; a window pick and a page set "
          f"before a restore lose to it (the save is the chunk), and made while uninitialised are in the save with no "
          f"idle; horde's edit-beats-restore plant reads the restore lost, and with the save-no-drain plant and the deaf "
          f"carry together the pick and the page set are lost from the save; "
          f"notifications and RESTORE-CARRIES REPORTED above, not gated. NOT A PASS: the initialised-but-not-"
          f"rendering window, INIT-EDIT-UNRENDERED, INIT-EDIT-CLEANUP and INIT-WINDOW-UNRENDERED, is PINNED above at its measured LOST, "
          f"pending the human's ruling on the Live check, ADR-418 r10)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
