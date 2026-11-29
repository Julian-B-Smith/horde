#!/usr/bin/env python3
"""clap_wrapper_patch_check -- the vendored clap-wrapper carries its patch, and the
builds compile the patched copy, never the bare submodule (B714 S2, ADR-418 r6 and r7).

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
guards that call (ADR-418 r7). A patch carried beside a submodule is lost quietly: a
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
  SHAPE    the patch writes only clap-wrapper/src/wrapasvst3.cpp; its header states
           PURPOSE, UPSTREAM STATUS and REMOVAL CONDITION; every line it removes it
           adds back (so it removes no behaviour), and what it adds beyond them is
           only a guard `if (this->componentHandler)` or `if (componentHandler)`.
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
  UPSTREAM the unpatched param_rescan has an unguarded componentHandler-> call. Red
           the day upstream guards it: that is the removal condition arriving.
  WIRING   in both CMakeLists: apply_patch.cmake runs on libs/clap-wrapper with the
           quoted list, add_subdirectory names the patched copy, no add_subdirectory
           names the bare submodule, and CLAP_WRAPPER_CMAKE_CURRENT_SOURCE_DIR is set
           CACHE ... FORCE to the copy before the add_subdirectory. No other tracked
           CMakeLists.txt outside libs/ adds the wrapper.
  BUILT    each build tree's compile rule for wrapasvst3.cpp (Unix Makefiles'
           build.make) names a file whose param_rescan passes APPLY's guard rule, and
           its object, where one exists, is not older than that file. In the default
           run every tree under build*/ and build-rack/preview/build-*/ that compiles
           the wrapper is read and a failure is a WARNING (a local tree configured
           before the patch is not this tree's fault; it is rebuilt by its next
           build). --built DIR and --built-preview are RED on any failure, on a tree
           that compiles no wrapper, and on a missing tree: they run in ./verify full
           right after the build that made the tree.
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
object predates its patched source (C14), fail BUILT. If any control reads green the
check is red.

WHAT THIS DOES NOT SHOW. That the built bundle restoring a chunk before a handler is set
now loads it and its controller reads every restored value: tools/vst3_restore_order_check.py
runs that, and it is the gate (./verify full), and which order
Live uses stays the human's Live check (tools/engine-preview/README.md). That the object compiled
from the patched file is the one linked into the bundle (CMake's own dependency
graph is trusted for that).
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
README = PATCH_DIR / "README.md"
SCRIPT = PATCH_DIR / "apply_patch.cmake"
WRAPPER = ROOT / "libs/clap-wrapper"
TARGET = "clap-wrapper/src/wrapasvst3.cpp"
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
    if PATCH not in listed:
        errs.append(f"HS_CLAP_WRAPPER_PATCHES does not list {PATCH}")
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
    """BUILT, one tree -> (problems, rules read)."""
    errs, n, built = [], 0, 0
    for bm in sorted(pathlib.Path(tree).rglob("build.make")):
        for obj, src in RULE.findall(bm.read_text(encoding="utf-8", errors="replace")):
            n += 1
            # Unix Makefiles writes a path inside the build tree (the patched copy, the object) relative to its top, in
            # every subdirectory, and one outside it (the bare submodule) absolute.
            s = pathlib.Path(src) if os.path.isabs(src) else pathlib.Path(tree) / src
            o = pathlib.Path(obj) if os.path.isabs(obj) else pathlib.Path(tree) / obj
            built += o.is_file()
            if not s.is_file():
                errs.append(f"{tree}: compiles {src}, which is missing")
                continue
            bad = rule_guarded(s.read_text(encoding="utf-8", errors="replace"))
            if bad:
                errs.append(f"{tree}: compiles the UNPATCHED wrapper {src} ({bad[0]}); reconfigure and rebuild it")
                continue
            if o.is_file() and o.stat().st_mtime < s.stat().st_mtime:
                errs.append(f"{tree}: its object {o.name} is older than {src}: built before the patch; rebuild it")
    if strict and n == 0:
        errs.append(f"{tree}: no compile rule for wrapasvst3.cpp (not a tree that builds the wrapped formats)")
    elif strict and not built:
        errs.append(f"{tree}: no wrapasvst3.cpp object: the wrapped formats were not built")
    return errs, n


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
        print(f"clap_wrapper_patch_check --built {tree}: {'RED' if errs else 'OK'} ({n} wrapasvst3.cpp rule(s) read)")
        return 1 if errs else 0

    errs, warns, controls = [], [], []
    cmake_text = CMAKELISTS.read_text(encoding="utf-8")
    preview_text = PREVIEW_CMAKELISTS.read_text(encoding="utf-8")
    readme_text = README.read_text(encoding="utf-8")
    patch_text = (ROOT / PATCH).read_text(encoding="utf-8") if (ROOT / PATCH).is_file() else ""
    listed = listed_patches(cmake_text)
    on_disk = sorted(p.relative_to(ROOT).as_posix() for p in PATCH_DIR.glob("clap-wrapper-*.patch"))
    pin = gitlink()

    errs += rule_list(listed, preview_listed(preview_text), on_disk, readme_text)
    errs += rule_pin(patch_text, pin) if pin else ["libs/clap-wrapper has no gitlink in the index"]
    errs += rule_shape(patch_text)
    others = other_cmakelists()
    errs += rule_wiring(cmake_text, preview_text, others)

    def control(label, red):
        controls.append((label, bool(red)))

    # Controls that need no checkout.
    if pin:
        control("C3 a gitlink other than Base fails PIN", rule_pin(patch_text, "0" * 40))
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
            warns.append("libs/clap-wrapper is not checked out: APPLY, UPSTREAM and controls C1, C2, C12-C14 NOT RUN "
                         "(every build job configures, and so applies the patch with a hard stop)")
        else:
            r = run_apply(WRAPPER, tmp / "ok", [ROOT / p for p in listed])
            if r.returncode != 0:
                errs.append(f"APPLY: apply_patch.cmake failed on the list:\n{r.stdout}{r.stderr}")
            else:
                patched = (tmp / "ok" / TARGET).read_text(encoding="utf-8")
                errs += [f"APPLY: {e}" for e in rule_guarded(patched)]
            text = pristine.read_text(encoding="utf-8")
            if not rule_guarded(text):
                errs.append("UPSTREAM: the pinned clap-wrapper already guards every componentHandler call in "
                            "param_rescan: the patch's REMOVAL CONDITION has arrived")
            control("C2 the unpatched param_rescan fails APPLY", rule_guarded(text))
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
            # C13, C14: fixture trees, written as Unix Makefiles writes them: the bare submodule's file by its absolute
            # path, the patched copy (APPLY's, copied into the tree) and the objects relative to the tree's top.
            src_ok = tmp / "ok" / TARGET
            for label, stale in (("C13 a tree compiling the bare submodule's file fails BUILT", False),
                                 ("C14 a tree whose object predates its patched source fails BUILT", True)):
                t = tmp / ("t14" if stale else "t13")
                d = t / "CMakeFiles/x.dir"
                d.mkdir(parents=True)
                if stale:
                    src = "clap-wrapper-patched/" + TARGET
                    (t / src).parent.mkdir(parents=True)
                    shutil.copyfile(src_ok, t / src)
                else:
                    src = str(pristine)
                obj = f"CMakeFiles/x.dir/{src.lstrip('/')}.o"
                (d / "build.make").write_text(f"{obj}: {src}\n", encoding="utf-8")
                o = t / obj
                o.parent.mkdir(parents=True, exist_ok=True)
                o.write_bytes(b"")
                if stale:
                    m = (t / src).stat().st_mtime - 60
                    os.utime(o, (m, m))
                control(label, tree_problems(t, strict=True)[0])
            # The calibration of C14: the same tree with its object fresh reads clean, so C14 is red for the age alone.
            t = tmp / "t14"
            os.utime(next(t.rglob("*.o")), None)
            if tree_problems(t, strict=True)[0]:
                errs.append(f"BUILT miscalibrated: a fixture tree compiling the patched copy, fresh, reads {tree_problems(t, strict=True)[0]}")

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
    print(f"clap_wrapper_patch_check: OK ({len(listed)} patch; list, pin, shape, wiring"
          f"{', apply, upstream' if (WRAPPER / 'src/wrapasvst3.cpp').is_file() else ''}; "
          f"{sum(r for _, r in controls)} controls red as designed; {len(warns)} warning(s))")
    return 0


if __name__ == "__main__":
    sys.exit(main())
