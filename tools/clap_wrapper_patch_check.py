#!/usr/bin/env python3
"""clap_wrapper_patch_check -- the vendored clap-wrapper carries its patches, and the
builds compile the patched copy, never the bare submodule (B714 S2, ADR-418 r6, r7, r8).

WIRED: ./verify fast (the source rows, and the built trees present as WARNINGs);
       ./verify full (--built on build-release after its build, and --built-preview
       on rack_check's preview tree after rack_check), where a tree that compiled the
       unpatched wrapper is RED.

  python3 tools/clap_wrapper_patch_check.py
  python3 tools/clap_wrapper_patch_check.py --built <build dir>
  python3 tools/clap_wrapper_patch_check.py --built-preview

WHY. horde tells the host after every load (ADR-418 r6): state_load asks the host to
rescan its values before it returns, so it runs inside clap-wrapper's VST3 setState.
The wrapper's ClapAsVst3::param_rescan ends in componentHandler->restartComponent
with no null check, and the handler is set only by setComponentHandler, which a VST3
host may call after setState. libs/patches/clap-wrapper-vst3-rescan-null-handler.patch
guards that call (ADR-418 r7). And the wrapper's AU WrapAsAUV2::SaveState and
::RestoreState refused while the unit was uninitialised (`if (!IsInitialized()) return
kAudioUnitErr_Uninitialized;`), so a host saving with its audio engine off got an
error in place of the work; libs/patches/clap-wrapper-auv2-state-uninitialized.patch
guards on the CLAP instance alone (`if (!_plugin) ...`), the human's ruling ADR-418 r8
("AU saves and loads always reach horde"). A patch carried beside a submodule is lost quietly: a
bump stops it applying, a build stops listing it, or a build compiles the submodule's
own file instead (clap-wrapper sets its source-location variable CACHE without FORCE,
so a tree configured before the patch keeps the bare submodule). Each is a row here.

THE LIST. The root CMakeLists.txt's HS_CLAP_WRAPPER_PATCHES, read through
tools/gen_sbom.py's carried_patches (the reader the SBOM uses).

ROWS.
  LIST     HS_CLAP_WRAPPER_PATCHES names exactly the libs/patches/clap-wrapper-*.patch
           files, each once; tools/engine-preview/CMakeLists.txt's
           PREVIEW_CLAP_WRAPPER_PATCHES names the same files in the same order; the
           README names each.
  PIN      each patch's `Base:` line names the commit libs/clap-wrapper is pinned to
           (the gitlink in the index). A bump is red until a person re-checks the
           patch and its removal condition.
  SHAPE    each patch's header states PURPOSE, UPSTREAM STATUS and REMOVAL CONDITION.
           The VST3 one writes only clap-wrapper/src/wrapasvst3.cpp; every line it
           removes it adds back (so it removes no behaviour), and what it adds beyond
           them is only a guard `if (this->componentHandler)` or `if (componentHandler)`.
           The AU one writes only clap-wrapper/src/wrapasauv2.cpp, removes exactly the
           two `if (!IsInitialized()) return kAudioUnitErr_Uninitialized;` lines and
           adds exactly two `if (!_plugin) return kAudioUnitErr_Uninitialized;`.
  APPLY    libs/patches/apply_patch.cmake (the build's own mechanism, run here)
           applies the list to a copy of libs/clap-wrapper, and in the result's
           param_rescan every componentHandler-> call is guarded on the line before
           (the file's own idiom, latency_changed and onIdle), the guard comes after
           the first setNormalized, and from the signature to the guard, the refresh
           loop included, there is no return but upstream's `if (vstflags == 0)
           return;` (no flag asked, nothing to refresh), no break, continue, goto or
           throw, and no line naming componentHandler. A BACKUP ONLY: the gate on
           "a handler set later reads the restored values" is the outcome,
           tools/vst3_restore_order_check.py reading every value through the built
           VST3's controller (./verify full). A text rule can be dodged by another
           spelling; review rounds 5 and 6 each found one.
           AU: in the result's WrapAsAUV2::SaveState and ::RestoreState there is no
           IsInitialized test and the only kAudioUnitErr_Uninitialized return is the
           `if (!_plugin)` one. A BACKUP ONLY as well: the gate on "AU saves and loads
           always reach horde" is the outcome, tools/au_restore_order_check.py's
           UNINIT-SAVE, PRE-INIT-RESTORE and AFTER-CLEANUP-RESTORE legs on the built
           .component (./verify full).
  UPSTREAM the unpatched param_rescan has an unguarded componentHandler-> call, and the
           unpatched AU SaveState and RestoreState test IsInitialized. Each is red the
           day upstream changes it: that patch's removal condition arriving.
  WIRING   in both CMakeLists: apply_patch.cmake runs on libs/clap-wrapper with the
           quoted list, add_subdirectory names the patched copy, no add_subdirectory
           names the bare submodule, and CLAP_WRAPPER_CMAKE_CURRENT_SOURCE_DIR is set
           CACHE ... FORCE to the copy before the add_subdirectory. No other tracked
           CMakeLists.txt outside libs/ adds the wrapper.
  BUILT    each build tree's compile rule for wrapasvst3.cpp and for wrapasauv2.cpp
           (Unix Makefiles' build.make) names a file that passes APPLY's rule for it,
           and its object, where one exists, is not older than that file. In the default
           run every tree under build*/ and build-rack/preview/build-*/ that compiles
           the wrapper is read and a failure is a WARNING (a local tree configured
           before the patch is not this tree's fault; it is rebuilt by its next
           build). --built DIR and --built-preview are RED on any failure, on a tree
           that compiles no VST3 or no AU wrapper, and on a missing tree: they run in
           ./verify full (macOS, where both builds make the AU) right after the build
           that made the tree.
  Where libs/clap-wrapper is not checked out (CI's fast job) APPLY, UPSTREAM and the
  controls that need the source print a WARNING; every CI build job configures, and so
  applies the patch with a hard stop.

MUST-FAIL CONTROLS, every run: a wrapper with the call's context changed makes
apply_patch.cmake exit nonzero (C1); the unpatched param_rescan fails APPLY (C2); a
gitlink other than Base fails PIN (C3); a patch that adds an unguarded call fails
SHAPE (C4); a patch that removes a line without adding it back fails SHAPE (C5); a
root CMakeLists adding the bare submodule (C6), one without the FORCE (C7), one with
the list unquoted (C8), and a preview CMakeLists adding the bare submodule (C9) fail
WIRING; a list missing the patch (C10) and a preview list in another order or set
(C11) fail LIST; a guard that returns before the value cache is refreshed fails APPLY,
written `!componentHandler` (C12a) or `== nullptr` (C12b, so the position rule, not the
negation's spelling, holds it), as does the guarded call moved above the refresh (C12c),
the upstream no-flags return widened to test the handler (C12d), and an exit inside the
refresh loop right after its first setNormalized, a `return` (C12e) or a `break` (C12f),
each by its own rule's message; a fixture build tree compiling the bare submodule's file (C13), and one whose
object predates its patched source (C14), fail BUILT. The AU patch: the unpatched
wrapasauv2.cpp fails AU APPLY (C15), as does the patched one with SaveState's refusal
alone restored (C16, au_restore_order_check's SAVE-REFUSAL plant as text) and with
RestoreState's alone (C17); an AU patch adding any other line fails SHAPE (C18); a list
missing the AU patch fails LIST (C19); a fixture tree compiling the bare wrapasauv2.cpp
fails BUILT (C20). The carry patch: a gitlink other than its Base fails PIN (C21); the wrapper
without it fails CARRY APPLY (C22), as does RestoreState sending the marks (C23) and, since
round 11, a carry in id order with its sort by stamp deleted (C26), and, since round 12, onIdle
without its carry (C27), the carry deaf to the plug-in's flush request (C28) and an empty
param_request_flush (C29), each for its own rule alone; a list missing it fails LIST (C24); a
carry patch writing another file fails SHAPE (C25). If any control reads green the check is
red.

WHAT THIS DOES NOT SHOW. That the built bundle restoring a chunk before a handler is set
now loads it and its controller reads every restored value: tools/vst3_restore_order_check.py
runs that, and it is the gate (./verify full), and which order
Live uses stays the human's Live check (tools/engine-preview/README.md). That the object compiled
from the patched file is the one linked into the bundle (CMake's own dependency
graph is trusted for that). That an AU host's save or restore while uninitialised now
reaches horde: tools/au_restore_order_check.py runs that on the built .component.
"""
import argparse
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import gen_sbom  # after the path insert above: carried_patches is the one reader of HS_<NAME>_PATCHES

ROOT = pathlib.Path(__file__).resolve().parent.parent
PATCH_DIR = ROOT / "libs/patches"
PATCH = "libs/patches/clap-wrapper-vst3-rescan-null-handler.patch"
AU_PATCH = "libs/patches/clap-wrapper-auv2-state-uninitialized.patch"
CARRY_PATCH = "libs/patches/clap-wrapper-auv2-uninit-param-carry.patch"
LATENCY_PATCH = "libs/patches/clap-wrapper-vst3-latency-inactive.patch"
README = PATCH_DIR / "README.md"
SCRIPT = PATCH_DIR / "apply_patch.cmake"
WRAPPER = ROOT / "libs/clap-wrapper"
TARGET = "clap-wrapper/src/wrapasvst3.cpp"
AU_TARGET = "clap-wrapper/src/wrapasauv2.cpp"
CMAKELISTS = ROOT / "CMakeLists.txt"
PREVIEW_CMAKELISTS = ROOT / "tools/engine-preview/CMakeLists.txt"
GUARD = re.compile(r"^\s*if \((this->)?componentHandler\)\s*$")
# The one return param_rescan has before its refresh upstream: it leaves when the host asked for no flag, so there is no
# value to refresh and nothing to tell the host. Exempt by its exact text: any other return there is red (C12d).
NO_FLAGS_RETURN = re.compile(r"^\s*if \(vstflags == 0\) return;\s*$")
# Every way out of the refresh region (a return, or a jump out of the per-parameter loop): any one above the guard can stop
# the refresh part-way.
EXIT = re.compile(r"\b(return|break|continue|goto|throw)\b")
RULE = re.compile(r"^(\S+wrapasvst3\.cpp\.o): (\S+wrapasvst3\.cpp)\s*$", re.M)
AU_RULE = re.compile(r"^(\S+wrapasauv2\.cpp\.o): (\S+wrapasauv2\.cpp)\s*$", re.M)
# The AU patch, line for line: upstream's refusal on the unit's render state, and the guard on the CLAP instance alone.
AU_REFUSAL = "if (!IsInitialized()) return kAudioUnitErr_Uninitialized;"
AU_GUARD = "if (!_plugin) return kAudioUnitErr_Uninitialized;"
AU_STATE_FUNCS = ("OSStatus WrapAsAUV2::SaveState(", "OSStatus WrapAsAUV2::RestoreState(")
# The carry patch (ADR-418 r9): the files it writes, in diff order, and the one line it rewrites (RestoreState's load,
# made conditional so a refused chunk keeps the marks).
CARRY_TARGETS = ["clap-wrapper/src/detail/auv2/auv2_base_classes.h", "clap-wrapper/src/detail/auv2/parameter.h",
                 AU_TARGET]
CARRY_REWRITTEN = ["_plugin->_ext._state->load(_plugin->_plugin, chunk);"]
CARRY_DROP = "      if (_plugin->_ext._state->load(_plugin->_plugin, chunk)) dropPendingParameters();"
# Round 11: the carry orders the marked values by arrival stamp before its flush (au_restore_order_check's ID-ORDER plant
# deletes exactly these two lines).
CARRY_SORT = ("  std::sort(_carryOrder.begin(), _carryOrder.end(),\n"
              "            [](const auto &a, const auto &b) { return a.first < b.first; });\n")
# Round 12: onIdle carries (tried, never waited for), the carry makes a flush the plug-in asked for with nothing marked,
# and param_request_flush (the header) records the request. au_restore_order_check's IDLE-ABSENT and ASKED-IGNORED
# plants delete or deafen exactly CARRY_IDLE and CARRY_ASKED.
CARRY_IDLE = "    if (carryLock.owns_lock()) carryPendingParameters();\n"
CARRY_ASKED = "  if (events.empty() && !asked) return;\n"
CARRY_REQUEST = "    _carryFlushAsked.store(true, std::memory_order_release);\n"


# ---------------------------------------------------------------- pure rules
def listed_patches(cmake_text):
    try:
        return gen_sbom.carried_patches(cmake_text).get("clap-wrapper", [])
    except gen_sbom.SbomError:
        return []


def preview_listed(preview_text):
    m = re.search(r"set\(PREVIEW_CLAP_WRAPPER_PATCHES\b(.*?)\)", preview_text, re.S)
    return re.findall(r"\$\{HORDE_REPO_ROOT\}/(\S+?\.patch)\b", m.group(1)) if m else []


def rule_list(listed, preview, on_disk, readme_text):
    errs = []
    if not listed:
        errs.append("CMakeLists.txt has no set(HS_CLAP_WRAPPER_PATCHES ...) list")
    for rel in sorted({r for r in listed if listed.count(r) > 1}):
        errs.append(f"HS_CLAP_WRAPPER_PATCHES names {rel} {listed.count(rel)} times")
    for rel in sorted(set(on_disk) - set(listed)):
        errs.append(f"{rel} is not in HS_CLAP_WRAPPER_PATCHES, so the build does not apply it")
    for rel in listed:
        if rel not in on_disk:
            errs.append(f"HS_CLAP_WRAPPER_PATCHES lists {rel}, which does not exist")
        if pathlib.PurePosixPath(rel).name not in readme_text:
            errs.append(f"libs/patches/README.md does not name {pathlib.PurePosixPath(rel).name}")
    for rel in (PATCH, AU_PATCH, CARRY_PATCH, LATENCY_PATCH):
        if rel not in listed:
            errs.append(f"HS_CLAP_WRAPPER_PATCHES does not list {rel}")
    if preview != listed:
        errs.append(f"tools/engine-preview/CMakeLists.txt's PREVIEW_CLAP_WRAPPER_PATCHES {preview} is not the root "
                    f"list {listed} in the same order")
    return errs


def rule_pin(patch_text, gitlink):
    m = re.search(r"^Base:\s+clap-wrapper\s+([0-9a-f]{40})\b", patch_text, re.M)
    if not m:
        return ["the patch header has no `Base:     clap-wrapper <40-hex commit>` line"]
    if m.group(1) != gitlink:
        return [f"libs/clap-wrapper is pinned to {gitlink} but the patch was made against {m.group(1)}. Re-check that "
                "it still applies and whether upstream now guards the call (its REMOVAL CONDITION), then update Base"]
    return []


def rule_shape(patch_text):
    body_at = patch_text.find("\n--- a/")
    if body_at < 0:
        return ["the patch has no `--- a/` diff body"]
    head, body = patch_text[:body_at], patch_text[body_at + 1:]
    errs = [f"the patch header lacks its {k[:-1]} paragraph"
            for k in ("PURPOSE.", "UPSTREAM STATUS.", "REMOVAL CONDITION.") if k not in head]
    targets = re.findall(r"^\+\+\+ b/(\S+)", body, re.M)
    if targets != [TARGET]:
        errs.append(f"the patch writes {targets}, not only {TARGET}")
    lines = body.splitlines()
    removed = [l[1:].strip() for l in lines if l.startswith("-") and not l.startswith("---")]
    added = [l[1:].strip() for l in lines if l.startswith("+") and not l.startswith("+++")]
    rest = list(added)
    for r in removed:
        if r in rest:
            rest.remove(r)
        else:
            errs.append(f"the patch removes `{r}` and does not add it back")
    for a in rest:
        if not GUARD.match(a):
            errs.append(f"the patch adds `{a}`, which is not a componentHandler guard")
    if not rest:
        errs.append("the patch adds no componentHandler guard")
    return errs


def rule_shape_au(patch_text):
    """SHAPE for the AU patch: the header's paragraphs, only wrapasauv2.cpp written, and exactly the two refusals
    replaced by the two instance guards, nothing else removed or added."""
    body_at = patch_text.find("\n--- a/")
    if body_at < 0:
        return ["the AU patch has no `--- a/` diff body"]
    head, body = patch_text[:body_at], patch_text[body_at + 1:]
    errs = [f"the AU patch header lacks its {k[:-1]} paragraph"
            for k in ("PURPOSE.", "UPSTREAM STATUS.", "REMOVAL CONDITION.") if k not in head]
    targets = re.findall(r"^\+\+\+ b/(\S+)", body, re.M)
    if targets != [AU_TARGET]:
        errs.append(f"the AU patch writes {targets}, not only {AU_TARGET}")
    lines = body.splitlines()
    removed = [l[1:].strip() for l in lines if l.startswith("-") and not l.startswith("---")]
    added = [l[1:].strip() for l in lines if l.startswith("+") and not l.startswith("+++")]
    if removed != [AU_REFUSAL, AU_REFUSAL]:
        errs.append(f"the AU patch removes {removed}, not exactly the two `{AU_REFUSAL}` lines")
    if added != [AU_GUARD, AU_GUARD]:
        errs.append(f"the AU patch adds {added}, not exactly the two `{AU_GUARD}` lines")
    return errs


def rule_shape_carry(patch_text):
    """SHAPE for the carry patch: the header's paragraphs, only its three files written, and the one line it removes
    RestoreState's load (made conditional): it removes no other behaviour."""
    body_at = patch_text.find("\n--- a/")
    if body_at < 0:
        return ["the carry patch has no `--- a/` diff body"]
    head, body = patch_text[:body_at], patch_text[body_at + 1:]
    errs = [f"the carry patch header lacks its {k[:-1]} paragraph"
            for k in ("PURPOSE.", "UPSTREAM STATUS.", "REMOVAL CONDITION.") if k not in head]
    targets = re.findall(r"^\+\+\+ b/(\S+)", body, re.M)
    if targets != CARRY_TARGETS:
        errs.append(f"the carry patch writes {targets}, not {CARRY_TARGETS}")
    removed = [l[1:].strip() for l in body.splitlines() if l.startswith("-") and not l.startswith("---")]
    if removed != CARRY_REWRITTEN:
        errs.append(f"the carry patch removes {removed}, not only {CARRY_REWRITTEN}")
    return errs


def rule_shape_latency(patch_text):
    """SHAPE for the latency patch: the header's paragraphs, only the VST3 wrapper's two files, and the two lines it
    rewrites: the restart asked for at every activation, and the 0 told while inactive. A BACKUP to vst3_save_bench
    --sound, the gate by outcome."""
    head, _, body = patch_text.partition("\n--- a/")
    errs = [f"the latency patch header lacks its {k[:-1]} paragraph"
            for k in ("PURPOSE.", "UPSTREAM STATUS.", "REMOVAL CONDITION.") if k not in head]
    targets = re.findall(r"^\+\+\+ b/(\S+)", body, re.M)
    if targets != [TARGET, TARGET.replace(".cpp", ".h")]:
        errs.append(f"the latency patch writes {targets}")
    lines = body.splitlines()
    removed = [l[1:].strip() for l in lines if l.startswith("-") and not l.startswith("---")]
    if removed != ["if (_missedLatencyRequest)", "return 0;"]:
        errs.append(f"the latency patch removes {removed}")
    if not any(l.startswith("+") and "latency != _lastLatency" in l for l in lines):
        errs.append("the latency patch asks for a restart without comparing the latency")
    return errs


def rule_carry(text, param_h, base_h):
    """CARRY APPLY, a BACKUP to tools/au_restore_order_check.py's UNINIT-EDIT legs (the gate, by outcome): the parameter
    carries its mark (an arrival stamp since round 11), SetParameter with no ProcessAdapter stamps it from the wrapper's
    one clock, the carry sends the marked values in stamp order (CARRY_SORT; the PRESET-FIRST leg is its gate),
    Initialize carries before activateCLAP, SaveState carries, and RestoreState clears the marks after a load the
    plug-in took and sends none; since round 12 onIdle carries (CARRY_IDLE; WINDOW-PRESET-LAST is its gate), the
    carry flushes when the plug-in asked with nothing marked (CARRY_ASKED, after taking the flag), and the header's
    param_request_flush records the request (CARRY_REQUEST)."""
    errs = []
    if "std::atomic<uint64_t> pendingCarry" not in param_h:
        errs.append("Clap::AUv2::Parameter has no std::atomic<uint64_t> pendingCarry (the arrival stamp)")
    sp = func_body(text, "OSStatus WrapAsAUV2::SetParameter(") or ""
    if "pendingCarry.store(_carryClock.fetch_add(" not in sp:
        errs.append("WrapAsAUV2::SetParameter stamps no parameter from the carry clock while the CLAP is inactive")
    carry = func_body(text, "void WrapAsAUV2::carryPendingParameters()") or ""
    if CARRY_SORT not in carry:
        errs.append("WrapAsAUV2::carryPendingParameters does not order the marked values by their stamps: an edit "
                    "would go in id order, and a Preset set before it would land after it")
    init = func_body(text, "OSStatus WrapAsAUV2::Initialize()") or ""
    at, act = init.find("carryPendingParameters();"), init.find("activateCLAP();")
    if at < 0 or act < 0 or at > act:
        errs.append("WrapAsAUV2::Initialize does not carry the marked values before activateCLAP")
    if "carryPendingParameters();" not in (func_body(text, AU_STATE_FUNCS[0]) or ""):
        errs.append("WrapAsAUV2::SaveState does not carry the marked values")
    rs = func_body(text, AU_STATE_FUNCS[1]) or ""
    if CARRY_DROP.strip() not in [l.strip() for l in rs.splitlines()]:
        errs.append("WrapAsAUV2::RestoreState does not clear the marks after a load the plug-in took")
    if "carryPendingParameters" in rs:
        errs.append("WrapAsAUV2::RestoreState sends the marked values: an edit made before a restore would land on it")
    if CARRY_IDLE not in (func_body(text, "void WrapAsAUV2::onIdle()") or ""):
        errs.append("WrapAsAUV2::onIdle does not carry: the plug-in's queued window edits wait for the save's carry, "
                    "which applies them before every host value marked earlier")
    if CARRY_ASKED not in carry or "_carryFlushAsked.exchange(" not in carry:
        errs.append("WrapAsAUV2::carryPendingParameters makes no flush the plug-in asked for: with nothing marked its "
                    "queued edits are never flushed while it is inactive")
    # The header's inline member: its body ends at the first two-space-indented brace after the signature.
    at = base_h.find("  void param_request_flush() override")
    rf = base_h[at:base_h.find("\n  }\n", at) + 5] if at >= 0 else ""
    if CARRY_REQUEST not in rf:
        errs.append("WrapAsAUV2::param_request_flush does not record the plug-in's request (upstream's empty body)")
    return errs


def func_body(text, signature):
    at = text.find(signature)
    if at < 0:
        return None
    end = text.find("\n}\n", at)
    return text[at:end + 2] if end > 0 else None


def rule_au_state(text):
    """AU APPLY: SaveState and RestoreState test no IsInitialized, and their one kAudioUnitErr_Uninitialized return is
    the instance guard. A BACKUP to tools/au_restore_order_check.py's legs, the gate by outcome."""
    errs = []
    for sig in AU_STATE_FUNCS:
        name = sig.split("::")[1].rstrip("(")
        body = func_body(text, sig)
        if body is None:
            errs.append(f"wrapasauv2.cpp has no WrapAsAUV2::{name}")
            continue
        if "IsInitialized" in body:
            errs.append(f"WrapAsAUV2::{name} tests IsInitialized: an AU host's {name} while uninitialised is refused")
        refusals = [l.strip() for l in body.splitlines() if "kAudioUnitErr_Uninitialized" in l]
        if refusals != [AU_GUARD]:
            errs.append(f"WrapAsAUV2::{name}'s kAudioUnitErr_Uninitialized returns are {refusals}, not the one "
                        f"`{AU_GUARD}`")
    return errs


def rescan_body(text):
    at = text.find("void ClapAsVst3::param_rescan(")
    if at < 0:
        return None
    end = text.find("\n}\n", at)
    return text[at:end + 2] if end > 0 else None


def rule_guarded(text):
    """param_rescan's every componentHandler-> call is guarded on the line before, and nothing above that guard can
    leave early or test the handler. A BACKUP to tools/vst3_restore_order_check.py, whose digest of the controller's
    values is the gate: a text rule can always be dodged by another spelling, so this one reads by position over the
    whole region from the signature to the guard, the refresh loop included (round 6 scanned only to the first
    setNormalized( and missed an exit one line below it, C12e). In that region: no return but upstream's no-flags one,
    no break, continue, goto or throw, and no line naming componentHandler at all."""
    body = rescan_body(text)
    if body is None:
        return ["wrapasvst3.cpp has no ClapAsVst3::param_rescan"]
    lines = body.splitlines()
    errs, guards, calls = [], [], []
    for i, l in enumerate(lines):
        if "componentHandler->" in l:
            calls.append(i)
            if i == 0 or not GUARD.match(lines[i - 1]):
                errs.append(f"param_rescan calls `{l.strip()}` with no `if (this->componentHandler)` on the line before")
            else:
                guards.append(i - 1)
        if re.search(r"!\s*(this->)?componentHandler\b", l):
            errs.append(f"param_rescan tests `{l.strip()}`: a negated handler test can leave before the cache is refreshed")
    refresh = next((i for i, l in enumerate(lines) if "setNormalized(" in l), None)
    if refresh is None:
        errs.append("param_rescan no longer refreshes the value cache (setNormalized)")
        return errs
    if any(g < refresh for g in guards):
        errs.append("param_rescan's handler guard comes before the value cache is refreshed")
    # The region: from the signature (line 0) to the first guard, or to the first handler call where none is guarded.
    end = min(guards + calls) if guards + calls else len(lines)
    for i in range(1, end):
        l = lines[i]
        if EXIT.search(l) and not NO_FLAGS_RETURN.match(l):
            errs.append(f"param_rescan can leave before the value cache is fully refreshed (an exit above its handler "
                        f"guard): `{l.strip()}`")
        if "componentHandler" in l:
            errs.append(f"param_rescan tests the handler before its guard, where the value cache is refreshed: "
                        f"`{l.strip()}`")
    return errs


def rule_wiring(cmake_text, preview_text, others):
    errs = []
    for name, text, var, lst in (("CMakeLists.txt", cmake_text, "HS_CLAP_WRAPPER_DIR", "HS_CLAP_WRAPPER_PATCHES"),
                                 ("tools/engine-preview/CMakeLists.txt", preview_text, "PREVIEW_CLAP_WRAPPER_DIR",
                                  "PREVIEW_CLAP_WRAPPER_PATCHES")):
        if not re.search(r'-DSRC=\$\{\w+\}(?:/libs)?/clap-wrapper\b', text) or \
                not re.search(r'"-DPATCH=\$\{' + lst + r'\}"', text) or "apply_patch.cmake" not in text:
            errs.append(f"{name} does not run apply_patch.cmake on libs/clap-wrapper with \"-DPATCH=${{{lst}}}\" (quoted)")
        adds = re.findall(r"add_subdirectory\(([^)]*clap-wrapper[^)]*)\)", text)
        if not any(a.startswith("${" + var + "}/clap-wrapper ") for a in adds):
            errs.append(f"{name} does not add_subdirectory the patched copy ${{{var}}}/clap-wrapper")
        for a in adds:
            if not a.startswith("${" + var + "}/"):
                errs.append(f"{name} adds the wrapper from `{a.split()[0]}`, not the patched copy")
        force = re.search(r"set\(CLAP_WRAPPER_CMAKE_CURRENT_SOURCE_DIR \$\{" + var + r"\}/clap-wrapper CACHE STRING [^)]*\bFORCE\)", text)
        add = re.search(r"add_subdirectory\(\$\{" + var + r"\}/clap-wrapper ", text)
        if not force:
            errs.append(f"{name} does not FORCE CLAP_WRAPPER_CMAKE_CURRENT_SOURCE_DIR to the patched copy, so a tree "
                        "configured before the patch keeps compiling the submodule's sources")
        elif add and force.start() > add.start():
            errs.append(f"{name} FORCEs CLAP_WRAPPER_CMAKE_CURRENT_SOURCE_DIR after the add_subdirectory")
    for rel, text in others.items():
        if re.search(r"add_subdirectory\([^)]*clap-wrapper", text):
            errs.append(f"{rel} adds clap-wrapper too; patch it the same way and add it here")
    return errs


def tree_problems(tree, strict):
    """BUILT, one tree -> (problems, rules read). Each wrapper file the patches write, by its own APPLY rule: the VST3
    file's problems read `UNPATCHED wrapper` (tools/vst3_restore_order_check.py reads that), the AU file's `UNPATCHED
    AU wrapper`."""
    errs, total = [], 0
    makes = [bm.read_text(encoding="utf-8", errors="replace") for bm in sorted(pathlib.Path(tree).rglob("build.make"))]
    for rule, check, what, file in ((RULE, rule_guarded, "wrapper", "wrapasvst3.cpp"),
                                    (AU_RULE, rule_au_state, "AU wrapper", "wrapasauv2.cpp")):
        n = built = 0
        for text in makes:
            for obj, src in rule.findall(text):
                n += 1
                # Unix Makefiles writes a path inside the build tree (the patched copy, the object) relative to its top,
                # in every subdirectory, and one outside it (the bare submodule) absolute.
                s = pathlib.Path(src) if os.path.isabs(src) else pathlib.Path(tree) / src
                o = pathlib.Path(obj) if os.path.isabs(obj) else pathlib.Path(tree) / obj
                built += o.is_file()
                if not s.is_file():
                    errs.append(f"{tree}: compiles {src}, which is missing")
                    continue
                bad = check(s.read_text(encoding="utf-8", errors="replace"))
                if bad:
                    errs.append(f"{tree}: compiles the UNPATCHED {what} {src} ({bad[0]}); reconfigure and rebuild it")
                    continue
                if o.is_file() and o.stat().st_mtime < s.stat().st_mtime:
                    errs.append(f"{tree}: its object {o.name} is older than {src}: built before the patch; rebuild it")
        if strict and n == 0:
            errs.append(f"{tree}: no compile rule for {file} (not a tree that builds the wrapped formats)")
        elif strict and not built:
            errs.append(f"{tree}: no {file} object: the wrapped formats were not built")
        total += n
    return errs, total


def present_trees():
    out = []
    for c in sorted(ROOT.glob("build*/CMakeCache.txt")) + sorted(ROOT.glob("build-rack/preview/build-*/CMakeCache.txt")):
        out.append(c.parent)
    return out


# ---------------------------------------------------------------- tree access
def run_apply(src, out, patches):
    return subprocess.run(["cmake", f"-DSRC={src}", f"-DOUT={out}", "-DPATCH=" + ";".join(str(p) for p in patches),
                           "-P", str(SCRIPT)], capture_output=True, text=True)


def gitlink():
    r = subprocess.run(["git", "-C", str(ROOT), "ls-files", "-s", "libs/clap-wrapper"], capture_output=True, text=True)
    m = re.match(r"160000 ([0-9a-f]{40}) ", r.stdout)
    return m.group(1) if m else None


def other_cmakelists():
    r = subprocess.run(["git", "-C", str(ROOT), "ls-files", "--", "*CMakeLists.txt", "*.cmake"],
                       capture_output=True, text=True)
    out = {}
    for rel in r.stdout.split():
        if rel.startswith("libs/") or rel in ("CMakeLists.txt", "tools/engine-preview/CMakeLists.txt"):
            continue
        out[rel] = (ROOT / rel).read_text(encoding="utf-8", errors="replace")
    return out


def preview_tree():
    import rack_check  # its engine choice and its build folder: the tree its part C built
    engine, repo, why = rack_check.preview_engine()
    if engine is None:
        return None, why
    r = subprocess.run(["git", "-C", repo, "rev-parse", "--short", engine], capture_output=True, text=True)
    return rack_check.BUILD / "preview" / f"build-{r.stdout.strip()}", None


# ---------------------------------------------------------------- main
def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--built", help="a build tree: RED unless it compiles the patched wrapper, fresh")
    ap.add_argument("--built-preview", action="store_true", help="rack_check's preview tree, as --built")
    a = ap.parse_args()
    if a.built or a.built_preview:
        tree = pathlib.Path(a.built) if a.built else None
        if a.built_preview:
            tree, why = preview_tree()
            if tree is None:
                print(f"clap_wrapper_patch_check --built-preview: SKIPPED ({why}); rack_check's part C did not run either")
                return 0
        if not (tree / "CMakeCache.txt").is_file():
            print(f"clap_wrapper_patch_check --built: RED: {tree} is not a configured build tree")
            return 1
        errs, n = tree_problems(tree, strict=True)
        for e in errs:
            print(f"  FAIL  {e}")
        print(f"clap_wrapper_patch_check --built {tree}: {'RED' if errs else 'OK'} ({n} wrapasvst3.cpp and wrapasauv2.cpp rule(s) read)")
        return 1 if errs else 0

    errs, warns, controls = [], [], []
    cmake_text = CMAKELISTS.read_text(encoding="utf-8")
    preview_text = PREVIEW_CMAKELISTS.read_text(encoding="utf-8")
    readme_text = README.read_text(encoding="utf-8")
    patch_text = (ROOT / PATCH).read_text(encoding="utf-8") if (ROOT / PATCH).is_file() else ""
    au_patch_text = (ROOT / AU_PATCH).read_text(encoding="utf-8") if (ROOT / AU_PATCH).is_file() else ""
    carry_text = (ROOT / CARRY_PATCH).read_text(encoding="utf-8") if (ROOT / CARRY_PATCH).is_file() else ""
    latency_text = (ROOT / LATENCY_PATCH).read_text(encoding="utf-8") if (ROOT / LATENCY_PATCH).is_file() else ""
    listed = listed_patches(cmake_text)
    on_disk = sorted(p.relative_to(ROOT).as_posix() for p in PATCH_DIR.glob("clap-wrapper-*.patch"))
    pin = gitlink()

    errs += rule_list(listed, preview_listed(preview_text), on_disk, readme_text)
    for text in (patch_text, au_patch_text, carry_text, latency_text):
        errs += rule_pin(text, pin) if pin else ["libs/clap-wrapper has no gitlink in the index"]
    errs += rule_shape(patch_text)
    errs += rule_shape_au(au_patch_text)
    errs += rule_shape_carry(carry_text)
    errs += rule_shape_latency(latency_text)
    others = other_cmakelists()
    errs += rule_wiring(cmake_text, preview_text, others)

    def control(label, red):
        controls.append((label, bool(red)))

    # Controls that need no checkout.
    if pin:
        control("C3 a gitlink other than Base fails PIN", rule_pin(patch_text, "0" * 40))
        control("C3 (AU) a gitlink other than the AU patch's Base fails PIN", rule_pin(au_patch_text, "0" * 40))
    control("C18 an AU patch adding any other line fails SHAPE",
            rule_shape_au(au_patch_text.replace("+  " + AU_GUARD + "\n", "+  " + AU_GUARD + "\n+  _initialized = true;\n", 1)))
    control("C30 a latency patch that asks at every activation fails SHAPE",
            rule_shape_latency(latency_text.replace(" && latency != _lastLatency", "")))
    control("C19 a list missing the AU patch fails LIST",
            rule_list([p for p in listed if p != AU_PATCH], [p for p in preview_listed(preview_text) if p != AU_PATCH],
                      on_disk, readme_text))
    if pin:
        control("C21 a gitlink other than the carry patch's Base fails PIN", rule_pin(carry_text, "0" * 40))
    control("C24 a list missing the carry patch fails LIST",
            rule_list([p for p in listed if p != CARRY_PATCH], [p for p in preview_listed(preview_text) if p != CARRY_PATCH],
                      on_disk, readme_text))
    control("C25 a carry patch writing another file fails SHAPE",
            rule_shape_carry(carry_text.replace("+++ b/clap-wrapper/src/detail/auv2/parameter.h",
                                                "+++ b/clap-wrapper/src/detail/auv2/process.h", 1)))
    control("C4 a patch adding an unguarded call fails SHAPE",
            rule_shape(patch_text.replace("+  if (this->componentHandler)\n", "+  this->componentHandler->restartComponent(0);\n", 1)))
    control("C5 a patch removing a line it does not add back fails SHAPE",
            rule_shape(patch_text.replace("+    this->componentHandler->restartComponent(vstflags);\n", "", 1)))
    control("C6 a root CMakeLists adding the bare submodule fails WIRING",
            rule_wiring(cmake_text.replace("add_subdirectory(${HS_CLAP_WRAPPER_DIR}/clap-wrapper ",
                                           "add_subdirectory(libs/clap-wrapper ", 1), preview_text, others))
    control("C7 a root CMakeLists without the FORCE fails WIRING",
            rule_wiring(re.sub(r"(set\(CLAP_WRAPPER_CMAKE_CURRENT_SOURCE_DIR \$\{HS_CLAP_WRAPPER_DIR\}[^)]*) FORCE\)",
                               r"\1)", cmake_text, count=1), preview_text, others))
    control("C8 the list unquoted fails WIRING",
            rule_wiring(cmake_text.replace('"-DPATCH=${HS_CLAP_WRAPPER_PATCHES}"', "-DPATCH=${HS_CLAP_WRAPPER_PATCHES}", 1),
                        preview_text, others))
    control("C9 a preview CMakeLists adding the bare submodule fails WIRING",
            rule_wiring(cmake_text, preview_text.replace("add_subdirectory(${PREVIEW_CLAP_WRAPPER_DIR}/clap-wrapper ",
                                                         "add_subdirectory(${HORDE_LIBS_DIR}/clap-wrapper ", 1), others))
    control("C10 a list missing the patch fails LIST", rule_list([], preview_listed(preview_text), on_disk, readme_text))
    control("C11 a preview list unlike the root's fails LIST",
            rule_list(listed, preview_listed(preview_text) + [PATCH], on_disk, readme_text))

    with tempfile.TemporaryDirectory() as tmp:
        tmp = pathlib.Path(tmp)
        pristine = WRAPPER / "src/wrapasvst3.cpp"
        if not pristine.is_file():
            warns.append("libs/clap-wrapper is not checked out: APPLY, UPSTREAM and controls C1, C2, C12-C17, C20 NOT RUN "
                         "(every build job configures, and so applies the patch with a hard stop)")
        else:
            r = run_apply(WRAPPER, tmp / "ok", [ROOT / p for p in listed])
            if r.returncode != 0:
                errs.append(f"APPLY: apply_patch.cmake failed on the list:\n{r.stdout}{r.stderr}")
            else:
                patched = (tmp / "ok" / TARGET).read_text(encoding="utf-8")
                errs += [f"APPLY: {e}" for e in rule_guarded(patched)]
                errs += [f"APPLY (AU): {e}" for e in rule_au_state((tmp / "ok" / AU_TARGET).read_text(encoding="utf-8"))]
                carried = (tmp / "ok" / AU_TARGET).read_text(encoding="utf-8")
                param_h = (tmp / "ok" / CARRY_TARGETS[1]).read_text(encoding="utf-8")
                base_h = (tmp / "ok" / CARRY_TARGETS[0]).read_text(encoding="utf-8")
                errs += [f"APPLY (carry): {e}" for e in rule_carry(carried, param_h, base_h)]
                # C22, C23: the wrapper without the carry (the state patch alone), and RestoreState sending the marks
                # (au_restore_order_check's RESTORE-CARRIES plant, as text).
                state_only = (WRAPPER / "src/wrapasauv2.cpp").read_text(encoding="utf-8").replace(
                    "  " + AU_REFUSAL, "  " + AU_GUARD)
                control("C22 the wrapper without the carry patch fails CARRY APPLY", rule_carry(state_only, param_h, base_h))
                sends = carried.replace(CARRY_DROP, CARRY_DROP.replace("dropPendingParameters", "carryPendingParameters"), 1)
                bad = rule_carry(sends, param_h, base_h)
                control("C23 RestoreState sending the marks fails CARRY APPLY",
                        sends != carried and bad and all("RestoreState" in e for e in bad) and not rule_carry(carried, param_h, base_h))
                # C26 (round 11): the carry without its sort, the id order (au_restore_order_check's ID-ORDER plant, as
                # text), must fail for the order alone.
                id_order = carried.replace(CARRY_SORT, "", 1)
                bad = rule_carry(id_order, param_h, base_h)
                control("C26 a carry in id order (no sort by stamp) fails CARRY APPLY",
                        id_order != carried and bad and all("order the marked values" in e for e in bad))
                # C27-C29 (round 12): onIdle without its carry (au_restore_order_check's IDLE-ABSENT plant, as text),
                # the carry deaf to the request (ASKED-IGNORED, as text), and upstream's empty param_request_flush; each
                # must fail for its own rule alone.
                for name, said, t_cpp, t_h in (
                        ("C27 onIdle without its carry fails CARRY APPLY", "WrapAsAUV2::onIdle does not carry",
                         carried.replace(CARRY_IDLE, "", 1), base_h),
                        ("C28 a carry deaf to the plug-in's flush request fails CARRY APPLY", "makes no flush the plug-in",
                         carried.replace(CARRY_ASKED, "  if (events.empty()) return;\n", 1), base_h),
                        ("C29 an empty param_request_flush fails CARRY APPLY", "param_request_flush does not record",
                         carried, base_h.replace(CARRY_REQUEST, "", 1))):
                    bad = rule_carry(t_cpp, param_h, t_h)
                    control(name, (t_cpp, t_h) != (carried, base_h) and bad and all(said in e for e in bad))
            text = pristine.read_text(encoding="utf-8")
            if not rule_guarded(text):
                errs.append("UPSTREAM: the pinned clap-wrapper already guards every componentHandler call in "
                            "param_rescan: the patch's REMOVAL CONDITION has arrived")
            control("C2 the unpatched param_rescan fails APPLY", rule_guarded(text))
            au_text = (WRAPPER / "src/wrapasauv2.cpp").read_text(encoding="utf-8")
            if au_text.count("  " + AU_REFUSAL) != 2:
                errs.append(f"UPSTREAM (AU): the pinned wrapasauv2.cpp no longer has its two `{AU_REFUSAL}` lines: the AU "
                            "patch's REMOVAL CONDITION may have arrived (or its context moved)")
            control("C15 the unpatched AU SaveState and RestoreState fail AU APPLY", rule_au_state(au_text))
            # C16, C17: the patched copy with one refusal restored, SaveState's (au_restore_order_check's SAVE-REFUSAL
            # plant, as text) or RestoreState's; each must fail for that function alone.
            au_ok = au_text.replace("  " + AU_REFUSAL, "  " + AU_GUARD)
            for label, sig in (("C16 SaveState's refusal alone restored fails AU APPLY", AU_STATE_FUNCS[0]),
                               ("C17 RestoreState's refusal alone restored fails AU APPLY", AU_STATE_FUNCS[1])):
                at = au_ok.find(sig)
                one = au_ok[:at] + au_ok[at:].replace("  " + AU_GUARD, "  " + AU_REFUSAL, 1) if at >= 0 else au_ok
                name = sig.split("::")[1].rstrip("(")
                bad = rule_au_state(one)
                control(label, bad and all(f"::{name}" in e for e in bad) and not rule_au_state(au_ok))
            # C12a-d: each variant keeps the guarded call at the end, so only the early exit it adds can fail it, and
            # each must fail for its own rule (the message named), never only for a neighbour's.
            len_line = "  auto len = parameters.getParameterCount();"
            call = "  this->componentHandler->restartComponent(vstflags);"
            guarded = text.replace(call, "  if (this->componentHandler)\n  " + call, 1)

            def fires(errs, needle, absent=()):
                return any(needle in e for e in errs) and not any(a in e for e in errs for a in absent)

            leave = "leave before the value cache"
            control("C12a a guard written `!componentHandler` that returns before the cache refresh fails APPLY",
                    fires(rule_guarded(guarded.replace(len_line, "  if (!this->componentHandler) return;\n" + len_line, 1)),
                          leave))
            control("C12b the same return written `== nullptr` fails APPLY by position, not by the negation",
                    fires(rule_guarded(guarded.replace(len_line, "  if (componentHandler == nullptr)\n    return;\n" + len_line, 1)),
                          leave, absent=("negated handler test",)))
            control("C12c the guarded call moved before the cache refresh fails APPLY (the guard's position)",
                    fires(rule_guarded(text.replace(call, "", 1).replace(
                        len_line, "  if (this->componentHandler)\n  " + call + "\n" + len_line, 1)),
                          "guard comes before", absent=("leave before", "tests the handler before")))
            control("C12d the upstream no-flags return widened to the handler fails APPLY (its exemption is exact)",
                    fires(rule_guarded(guarded.replace("  if (vstflags == 0) return;",
                                                       "  if (vstflags == 0 || componentHandler == nullptr) return;", 1)),
                          leave))
            # C12e, C12f: round 6's mutation one line down, inside the refresh loop right after its first setNormalized
            # (the region the old scan stopped short of); tools/vst3_restore_order_check.py's PLANT is the same line,
            # held red by the controller's values.
            refreshed = "          p->setNormalized(newval);"
            for label, exit_line in (("C12e an in-loop `== nullptr) return;` after the first setNormalized fails APPLY",
                                      "if (componentHandler == nullptr) return;"),
                                     ("C12f the same exit written as a `break` out of the refresh loop fails APPLY",
                                      "if (componentHandler == nullptr) break;")):
                control(label, guarded.count(refreshed) == 1 and fires(rule_guarded(
                    guarded.replace(refreshed, refreshed + "\n          " + exit_line, 1)), leave))
            # C1: the call's context moved under the patch: apply_patch.cmake must stop.
            drift = tmp / "drift/clap-wrapper"
            shutil.copytree(WRAPPER, drift, ignore=shutil.ignore_patterns(".git"))
            f = drift / "src/wrapasvst3.cpp"
            f.write_text(text.replace("  this->componentHandler->restartComponent(vstflags);",
                                      "  this->componentHandler->restartComponent(vstflags | 0u);", 1), encoding="utf-8")
            control("C1 a wrapper whose call drifted stops apply_patch.cmake",
                    run_apply(drift, tmp / "drift-out", [ROOT / p for p in listed]).returncode != 0)
            # C13, C14, C20: fixture trees holding both wrapper files, written as Unix Makefiles writes them: the bare
            # submodule's file by its absolute path, the patched copy (APPLY's, copied into the tree) and the objects
            # relative to the tree's top. Each breaks one file and keeps the other patched and fresh, so it is red for
            # that file alone; the calibration below (both patched, fresh) reads clean.
            def fixture(name, bare=None, stale=None):
                t = tmp / name
                d = t / "CMakeFiles/x.dir"
                d.mkdir(parents=True)
                rules = []
                for target in (TARGET, AU_TARGET):
                    if target == bare:
                        src = str(WRAPPER.parent / target)
                    else:
                        src = "clap-wrapper-patched/" + target
                        (t / src).parent.mkdir(parents=True, exist_ok=True)
                        shutil.copyfile(tmp / "ok" / target, t / src)
                    obj = f"CMakeFiles/x.dir/{src.lstrip('/')}.o"
                    rules.append(f"{obj}: {src}\n")
                    o = t / obj
                    o.parent.mkdir(parents=True, exist_ok=True)
                    o.write_bytes(b"")
                    if target == stale:
                        m = (t / src).stat().st_mtime - 60
                        os.utime(o, (m, m))
                (d / "build.make").write_text("".join(rules), encoding="utf-8")
                return t

            if (tmp / "ok" / AU_TARGET).is_file():
                for label, name, bare, stale, needle in (
                        ("C13 a tree compiling the bare submodule's wrapasvst3.cpp fails BUILT", "t13", TARGET, None,
                         "UNPATCHED wrapper"),
                        ("C14 a tree whose object predates its patched source fails BUILT", "t14", None, TARGET,
                         "is older than"),
                        ("C20 a tree compiling the bare submodule's wrapasauv2.cpp fails BUILT", "t20", AU_TARGET, None,
                         "UNPATCHED AU wrapper")):
                    bad = tree_problems(fixture(name, bare, stale), strict=True)[0]
                    control(label, len(bad) == 1 and needle in bad[0])
                # The calibration: the same tree with both files patched and fresh reads clean, so each control above is
                # red for its own file alone.
                clean = tree_problems(fixture("tclean"), strict=True)[0]
                if clean:
                    errs.append(f"BUILT miscalibrated: a fixture tree compiling the patched copy, fresh, reads {clean}")

    for t in present_trees():
        problems, n = tree_problems(t, strict=False)
        for p in problems:
            warns.append(f"BUILT: {p}")
        if n and not problems:
            print(f"  ok    BUILT {t.relative_to(ROOT)}: compiles the patched wrapper ({n} rule(s))")

    for label, red in controls:
        print(f"  {'PASS' if red else 'FAIL'}  control {label}")
        if not red:
            errs.append(f"control read green: {label}")
    for w in warns:
        print(f"  WARNING  {w}")
    for e in errs:
        print(f"  FAIL  {e}")
    if errs:
        print(f"clap_wrapper_patch_check: RED ({len(errs)} problem(s))")
        return 1
    print(f"clap_wrapper_patch_check: OK ({len(listed)} patches; list, pin, shape, wiring"
          f"{', apply, upstream' if (WRAPPER / 'src/wrapasvst3.cpp').is_file() else ''}; "
          f"{sum(r for _, r in controls)} controls red as designed; {len(warns)} warning(s))")
    return 0


if __name__ == "__main__":
    sys.exit(main())
