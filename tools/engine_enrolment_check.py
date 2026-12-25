#!/usr/bin/env python3
"""engine_enrolment_check -- no engine code arrives in engine2/ or shared/ without a harness that tests it.

WIRED: ./verify fast

WHY (B448 phase 2, package P2, ADR-209; armor row S5, "happy-path tests"). An engine the harness does not
know is never fuzzed and never soaked, and nothing would say so. This check is what says so.

TODAY IT HOLDS A PROMISE, NOT A TEST. The old blade engine and its harness are deleted (B761, ADR-424), and
engine2/core (the clean-room engine, ADR-223) holds stubs here until S7 brings the real one. A GREEN says exactly that:
no engine code is in this tree, so no engine is tested by it. The old rules for a registry entry (adapter, table row,
reference patches, includes) went with the harness they read; the archive tag archive-2026-12-23 keeps them for
whoever writes the next one.

WHAT IT CHECKS. It finds the code itself, tracked or new-and-not-ignored (`ls-files -co --exclude-standard`):
  UNENROLLED  a C or C++ file in engine2/core holds a line of real code (anything but comments, blank lines,
              `#pragma once` and `#include`). There is no harness to enrol it in, so it is red until there is one.
  ADAPTER     docs/armor/engines.json lists a unit. Nothing can check that it is enrolled.
  SHAPE       that registry has no `units` list, or an entry with no path.
  STRAY       a code file in engine2/ outside core/ and outside the directories E2_NON_ENGINE names with their reason
              (B535: a new engine directory dropped beside core/ is seen, not skipped).
  TOPLEVEL    a code file anywhere in shared/ (code the engines, the rack and the shell run under, and no engine)
              that TOP_LEVEL_SUPPORT does not name, or a name there whose file is gone.
  RETIRED     any file under h2/, the deleted engine's directory: code there would be read by no gate.
  BLIND       no C or C++ file under engine2/core at all: a scan that saw nothing is not a clean tree.

MUST-FAIL CONTROLS, every run (LIBRARY L0032: a probe must prove it can go red). Each plants one fault in a copy of the
tree's model, asserts the plant changed it, and demands the matching verdict by name, once on a small synthetic tree
and once on the REAL one. The conforming synthetic tree must read green, and so must both trees with a new STUB header
in engine2/core and a code file under engine2/tests (the quiet controls). One more control runs the DISCOVERY end to
end in a scratch repository: tracked and new files are listed, an ignored one is not.

Exit 0 green, 1 red. No clock, no randomness.
"""
import copy
import json
import os
import pathlib
import posixpath
import re
import subprocess
import sys
import tempfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
# the C/C++ lexer is reused, not copied (and no lint-suppression comment here: weakening_check counts those)
from banned_api_check import strip_noncode

ROOT = pathlib.Path(__file__).resolve().parent.parent
REGISTRY = "docs/armor/engines.json"
RETIRED_DIR = "h2"
E2_CORE = "engine2/core"
# Directories of engine2/ whose code is not the engine. Each is exempt from discovery, with its reason.
E2_NON_ENGINE = {
    "engine2/tests": "the acceptance suite and its runner: they test the engine, they are not an engine or a module",
    "engine2/tools": "tooling (the click detector); no engine code",
    "engine2/wasm": "the WebAssembly build stub; build files, no engine code",
}
CODE_EXTS = {".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".ipp", ".tpp", ".inc"}


# ---- discovery -----------------------------------------------------------------

def list_files(cwd):
    """-> (sorted repo-relative files under h2/, engine2/ and shared/, error). Tracked files and new files
    git does not ignore, so a directory nobody has committed yet is seen."""
    env = {k: v for k, v in os.environ.items() if not k.startswith("GIT_")}
    r = subprocess.run(["git", "ls-files", "-co", "--exclude-standard", "-z", "--", RETIRED_DIR, "engine2", "shared"],
                       cwd=cwd, capture_output=True, text=True, env=env)
    if r.returncode != 0:
        return None, f"git ls-files failed (exit {r.returncode}): {r.stderr.strip()[:200]}"
    files = [f for f in r.stdout.split("\0") if f and (pathlib.Path(cwd) / f).is_file()]
    return sorted(set(files)), None


# Every code file in shared/, by name: support code that every unit may include and that is no engine or module
# itself. Anything else there is red until it moves into a unit or is entered here with its reason (a critic
# planted an engine at a level nothing read, 2026-10-11).
TOP_LEVEL_SUPPORT = {
    "shared/flush_to_zero.h": "the flush-to-zero switch (ADR-211): floating-point environment, no engine or module",
}


def core_code(files):
    """The C or C++ files anywhere under engine2/core."""
    return [f for f in files if f.startswith(E2_CORE + "/") and posixpath.splitext(f)[1] in CODE_EXTS]


def is_stub(text):
    """True when the file holds nothing but comments, blank lines, `#pragma once` and `#include`."""
    for line in strip_noncode(text).split("\n"):
        t = line.strip()
        if t and not re.match(r"#\s*(?:pragma\s+once|include\b)", t):
            return False
    return True


def stray_engine2(files):
    """Code files in engine2/ that are neither under core/ nor under a E2_NON_ENGINE directory."""
    return sorted(f for f in files
                  if f.startswith("engine2/") and posixpath.splitext(f)[1] in CODE_EXTS
                  and not f.startswith(E2_CORE + "/")
                  and not any(f.startswith(d + "/") for d in E2_NON_ENGINE))


def stray_shared(files):
    """Code files anywhere in shared/ that TOP_LEVEL_SUPPORT does not name."""
    return sorted(f for f in files
                  if f.startswith("shared/") and posixpath.splitext(f)[1] in CODE_EXTS and f not in TOP_LEVEL_SUPPORT)


def load_model(cwd):
    """-> (model, error). The model is everything judge() reads, so a control can
    plant a fault in a copy of it without touching the tree."""
    files, err = list_files(cwd)
    if err:
        return None, err
    root = pathlib.Path(cwd)
    texts = {f: (root / f).read_text(encoding="utf-8", errors="replace")
             for f in files if posixpath.splitext(f)[1] in CODE_EXTS}
    try:
        registry = json.loads((root / REGISTRY).read_text(encoding="utf-8"))
    except FileNotFoundError:
        return None, f"{REGISTRY} is missing"
    except ValueError as e:
        return None, f"{REGISTRY} is not JSON ({e})"
    return {"files": files, "texts": texts, "registry": registry}, None


# ---- the judge -------------------------------------------------------------------

def judge(model):
    """-> sorted list of failure strings, each starting with its verdict name. Pure."""
    files, texts, reg = model["files"], model["texts"], model["registry"]
    if not core_code(files):
        return [f"BLIND: no C or C++ file was found under {E2_CORE}/ (a scan that saw nothing is not a clean tree)"]
    units = reg.get("units") if isinstance(reg, dict) else None
    if not isinstance(units, list):
        return [f"SHAPE: {REGISTRY} has no `units` list"]
    fails = []
    for f in files:
        if f.startswith(RETIRED_DIR + "/"):
            fails.append(f"RETIRED: {f} is in the deleted old engine's directory (B761), which no gate reads")
    for f in stray_shared(files):
        fails.append(f"TOPLEVEL: {f} is code in shared/ that nothing names. Move it into a unit, or "
                     f"enter it in TOP_LEVEL_SUPPORT with the reason it is support code and no engine")
    for f in sorted(TOP_LEVEL_SUPPORT):
        if f not in files:
            fails.append(f"TOPLEVEL: {f} is named in TOP_LEVEL_SUPPORT and does not exist (a stale entry)")
    for f in stray_engine2(files):
        fails.append(f"STRAY: {f} is engine2 code outside {E2_CORE}/ and outside {', '.join(sorted(E2_NON_ENGINE))}. "
                     f"Move it into {E2_CORE}/ (one unit), or name its directory in E2_NON_ENGINE with the reason it is no engine")
    for u in units:
        path = u.get("path") if isinstance(u, dict) else None
        if not isinstance(path, str) or not path:
            fails.append(f"SHAPE: {REGISTRY} has an entry with no path")
        else:
            fails.append(f"ADAPTER: {REGISTRY} lists {path}, but there is no engine harness in this tree, so nothing can "
                         f"check that it is enrolled. A harness and its rules come first")
    real = [f for f in core_code(files) if not is_stub(texts.get(f, ""))]
    if real:
        more = f" and {len(real) - 1} more" if len(real) > 1 else ""
        fails.append(f"UNENROLLED: {E2_CORE} holds code ({real[0]}{more}) and there is no engine harness to enrol it in. "
                     f"The engine has arrived: give it a harness before it is trusted")
    return sorted(set(fails))


# ---- must-fail controls -------------------------------------------------------------

def clean_model():
    """A small conforming tree, independent of the real one: the must-read-zero."""
    texts = {
        "engine2/core/api/engine.h": "#pragma once\n// a stub: the engine is not built yet\n",
        "engine2/core/api/engine.cpp": '#include "engine.h"\n',
        "engine2/tests/runner.cpp": "int main() { return 0; }\n",
    }
    return {"files": sorted(list(texts) + sorted(TOP_LEVEL_SUPPORT)), "texts": texts, "registry": {"units": []}}


def add_file(m, rel, text):
    m["files"] = sorted(set(m["files"]) | {rel})
    m["texts"][rel] = text


def plants():
    """-> [(name, mutate, verdict, needle)]."""
    support = sorted(TOP_LEVEL_SUPPORT)[0]

    def real_code(m):
        add_file(m, "engine2/core/planted/planted.cpp", "int planted() { return 1; }\n")

    def real_code_entered(m):
        real_code(m)
        m["registry"]["units"].append({"path": E2_CORE, "kind": "engine", "id": "planted", "adapter": "planted.h"})

    def entry(path):
        return lambda m: m["registry"]["units"].append({"path": path, "kind": "test-reference", "why_not_enrolled": "planted"})

    def drop(prefix):
        def mutate(m):
            m["files"] = [f for f in m["files"] if not f.startswith(prefix)]
            m["texts"] = {f: t for f, t in m["texts"].items() if not f.startswith(prefix)}
        return mutate

    def no_units(m):
        m["registry"] = {}

    def add(rel):
        return lambda m: add_file(m, rel, "#pragma once\n")

    return [
        ("real code in engine2/core, no entry", real_code, "UNENROLLED", "no engine harness"),
        ("real code in engine2/core with an entry nothing can check", real_code_entered, "ADAPTER", "lists engine2/core,"),
        ("an entry with no code behind it", entry("engine2/core"), "ADAPTER", "check that it is enrolled"),
        ("a code file in an unnamed engine2 directory", add("engine2/newengine/newengine.h"), "STRAY", "engine2/newengine/newengine.h "),
        ("a code file directly in engine2/", add("engine2/rogue.cpp"), "STRAY", "engine2/rogue.cpp "),
        ("a new code file in shared/", add("shared/rogue_engine.h"), "TOPLEVEL", "shared/rogue_engine.h "),
        ("a new directory in shared/", add("shared/newengine/engine.cpp"), "TOPLEVEL", "shared/newengine/engine.cpp "),
        ("the named support header gone", drop(support), "TOPLEVEL", support),
        ("an engine file back under h2/", add("h2/engine/engine.h"), "RETIRED", "h2/engine/engine.h "),
        ("a note back under h2/", lambda m: m["files"].append("h2/README.md"), "RETIRED", "h2/README.md "),
        ("an entry with no path", lambda m: m["registry"]["units"].append({"kind": "engine"}), "SHAPE", "no path"),
        ("engine2/core gone", drop(E2_CORE + "/"), "BLIND", E2_CORE),
        ("a registry with no units list", no_units, "SHAPE", "units"),
    ]


def discovery_control():
    """-> problem string or None. Runs list_files in a scratch repository."""
    env = {k: v for k, v in os.environ.items() if not k.startswith("GIT_")}
    with tempfile.TemporaryDirectory(prefix="enrolment-") as tmp:
        root = pathlib.Path(tmp)
        for rel in ("h2/back/a.h", "shared/new.h", "engine2/core/api/a.cpp", "engine2/core/fresh/b.h",
                    "engine2/core/ignored/c.h", "engine2/data/x.json", "src/not_listed.h"):
            (root / rel).parent.mkdir(parents=True, exist_ok=True)
            (root / rel).write_text("x\n")
        (root / ".gitignore").write_text("engine2/core/ignored/\n")
        for cmd in (["git", "init", "-q"], ["git", "add", "engine2/core/api/a.cpp"]):
            r = subprocess.run(cmd, cwd=tmp, capture_output=True, text=True, env=env)
            if r.returncode != 0:
                return f"the discovery control could not run `{' '.join(cmd)}` ({r.stderr.strip()[:120]})"
        files, err = list_files(tmp)
        if err:
            return f"the discovery control: {err}"
        want = ["engine2/core/api/a.cpp", "engine2/core/fresh/b.h", "engine2/data/x.json", "h2/back/a.h", "shared/new.h"]
        if files != want:
            return f"the discovery control listed {files}, want {want} (tracked and new files are seen, an ignored one is not)"
    return None


def controls(model):
    """-> (problems, fired). A non-empty `problems` means this check cannot be trusted."""
    problems, fired = [], 0
    zero = judge(clean_model())
    if zero:
        problems.append(f"must-read-zero: the conforming synthetic tree read red: {zero[0]}")
    # The real tree too: the judge must catch each fault in the files as they really are.
    bases = [("synthetic", clean_model()), ("real", model)]
    for base_name, base in bases:
        for name, mutate, verdict, needle in plants():
            m = copy.deepcopy(base)
            mutate(m)
            if m == base:
                problems.append(f"control [{base_name}] {name}: the plant changed nothing (its anchor is gone)")
                continue
            if any(f.startswith(verdict + ":") and needle in f for f in judge(m)):
                fired += 1
            else:
                problems.append(f"control [{base_name}] {name}: did NOT read {verdict} (looked for {needle!r})")
    # QUIET controls: what must NOT turn the check red. A judge that is red for every engine2 change would
    # pass every plant above and make the stub-only allowance a lie.
    quiet = [("a new stub header in engine2/core", lambda m: add_file(m, "engine2/core/newconcept/newconcept.h",
                                                                       "#pragma once\n// Pan and density.\n#include \"x.h\"\n")),
             ("a code file under engine2/tests", lambda m: add_file(m, "engine2/tests/items/item_x.cpp", "int x() { return 1; }\n"))]
    for base_name, base in bases:
        for name, mutate in quiet:
            m = copy.deepcopy(base)
            mutate(m)
            if m == base:
                problems.append(f"quiet control [{base_name}] {name}: the change did nothing (its anchor is gone)")
            elif judge(m) != judge(base):
                problems.append(f"quiet control [{base_name}] {name}: turned the check red: {sorted(set(judge(m)) - set(judge(base)))[0]}")
            else:
                fired += 1
    err = discovery_control()
    if err:
        problems.append(err)
    else:
        fired += 1
    return problems, fired


def main():
    model, err = load_model(ROOT)
    if err:
        print(f"engine_enrolment_check: FAILED -- {err}", file=sys.stderr)
        return 1
    problems, fired = controls(model)
    if problems:
        print(f"engine_enrolment_check: FAILED (the check itself is broken) -- {len(problems)} control(s) misbehaved:", file=sys.stderr)
        for p in problems:
            print("    " + p, file=sys.stderr)
        return 1
    fails = judge(model)
    if fails:
        print(f"engine_enrolment_check: FAILED -- {len(fails)} problem(s):", file=sys.stderr)
        for f in fails:
            print("    " + f, file=sys.stderr)
        return 1
    print(f"engine_enrolment_check: GREEN ({E2_CORE}: {len(core_code(model['files']))} stub files, NO engine code and so NO "
          f"engine is tested; no stray code in engine2/ or shared/; {fired} must-fail controls fired on the synthetic and the real tree)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
