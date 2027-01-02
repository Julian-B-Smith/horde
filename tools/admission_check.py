#!/usr/bin/env python3
"""admission_check — horde's hosted-module admission test, run against a module's own code.

WIRED: ./verify full

ROADMAP B561, ADR-295. The test is specified in docs/proposals/rack-slot-contract.md §2.2 (rows
A1-A21, each with a must-fail control), read with its §12 amendments (ADR-218, ADR-234). This runs
the MODULE-ONLY rows, standalone, before horde 2's shell exists:

  A1-A5; A6 tests 1-3 and 7 (docs/proposals/module-io-gain.md); A8-A12; A15; A17-A20; and A21 for
  a module that declares morphPosition.

The SLOT rows wait for the shell (B398) and are listed in the report as such, never as passes:
A6 tests 4-6, A7, A13, A14, A16. CPU is never a gate (ADR-187 §8, RS-8.3): A10's one timing is a
reported figure.

    tools/admission_check.py [--module scape|kiln-eq|kiln-drive|mangle|bulwark-limiter|bulwark-comp|echo]

With no argument (what ./verify full calls) EVERY module below is run, in order: Scape, Kiln's EQ,
Kiln's drive (B605, ADR-351), Mangle (B726, Mangle seq 8), Bulwark's limiter and compressor, Echo. Each is judged on its own and the run is
RED if any one is.

THE MODULE'S TREE is located at run time, never committed: $HORDE_SCAPE_DIR, else
~/Documents/Claude/synthetic-worlds/Scape; $HORDE_KILN_DIR, else ~/Documents/Claude/synthetic-worlds/Kiln;
$HORDE_MANGLE_DIR, else ~/Documents/Claude/synthetic-worlds/Mangle; $HORDE_BULWARK_DIR and $HORDE_ECHO_DIR likewise (all
expanded here). A missing tree prints SKIPPED for that module and does not fail the run:
nothing was measured, and nothing says GREEN (the convention of tools/rtsan_check.py). When only
SOME modules are skipped, the last stdout line and the `KIT-GATE skipped:` receipt line name the
modules that were not measured and the ones that were: a green run beside a skip is a partial
measurement, and the gate says so rather than reading as a full pass. The tree
is only READ: tools/admission/CMakeLists.txt builds its sources with its own build into
build-admission/ here (Kiln's EQ and drive share one build, one binary). Point the variable at a
clean export when the sibling's resident has work in progress (`git -C <tree> archive origin/main
| tar -x -C <dir>`); set $HORDE_SCAPE_REV / $HORDE_KILN_REV / $HORDE_MANGLE_REV to label an export,
which has no .git to read a revision from.

THE FOUNDATIONS HEADERS. Kiln and Mangle vendor no copy of foundations/fx_operator.h (Scape does,
inside its own tree; Mangle's mangle/fx_decl.h is its own mirror, which module.h does not read), and
FOUNDATIONS is private, so its headers are never copied into this repo (the human's ruling of
2026-08-15). A Kiln or Mangle module is therefore built against a FOUNDATIONS tree located like a
module's: $HORDE_FOUNDATIONS_DIR, else ~/Documents/Claude/synthetic-worlds/FOUNDATIONS, marker
core/include/foundations/fx_operator.h. Absent: the Kiln and Mangle modules print SKIPPED. The header's sha256
is printed, so two runs on different trees say whether they read the same text.

ADR-351's TWO AMENDMENTS to the contract's A4 and A6 are in tools/admission/harness.cpp: A4's
causality clause reads a leading-edge threshold (nothing above -60 dB of the response's peak),
whose window ADR-402 (the human's poll, 2026-11-15) sets by what the module DECLARES: offsets <
latency - 3 for a declared early residual (an IIR oversampler: Kiln's drive, Shriek's half-band),
offsets < latency for a module with none; every A4 report line names the window it judged. A6 for a module that declares no exact dry setting is judged against its
own reference renders. The planted faults for both are in plants.h (pre-echo; io-jump and
io-opens-ramped, which a non-exact module now reads too).

A19's FIGURE (ADR-401, B701). Each module's ruled per-corner budget is read from ONE table,
tools/admission/state_budgets.json (the mirror of the contract's §12.9 table, held to it by
tools/state_budget_check.py in ./verify fast), and passed to the harness as --budget, with the row's `counts` (what the figure counts, ADR-401
r1: patch-text or state) as --counts. The harness holds no figure of its own: a module with no row
in the table is RED here, and a harness run with no --budget fails A19 (`no-figure`), one with no
--counts too (`no-measure`). Both are shown on every run: A19 is run once with each left out, and
each must read red, or A19 is NOT PROVEN. The two plants on patch text (PATCH_TEXT_PLANTS) run only
for a module whose figure counts its patch text; on any other the row does not judge patch text.

HOW A ROW IS JUDGED. tools/admission/harness.cpp prints, per row, the sub-checks that failed, each
with a stable tag. Then every plant (tools/admission/plants.h: a wrapper that injects one fault
through the neutral ABI) is run on its row. A control FIRED when its run reports a failure tag the
clean run did not have, so a control still proves something on a row the clean module already
fails. Verdicts:
  PASS        no failure, and every control of the row fired
  FAIL        a sub-check failed (its controls are still judged and shown)
  NOT PROVEN  no failure, but a control did not fire: the row's detector is not shown to see
  NOT RUN     the row could not run here (A10 with no RealtimeSanitizer compiler), with its reason
  N/A         the row does not apply (A21 for a module that does not declare morphPosition)

RED (exit 1): a build or run failure; any NOT PROVEN; any failure not in PINNED below; a PINNED
failure that no longer fails (a stale pin hides nothing, so it is removed in the PR that fixes it).

PINNED is a ledger of known failures, each a debt with a name and a reason, so the gate is red on
anything NEW while a module's open item is worked; the report prints a pinned row as FAIL, never
as a pass. Adding a pin is weakening this gate: it is the human's call (CLAUDE.md, human gates).

A10, REAL TIME. The harness is rebuilt with RealtimeSanitizer: the compiler rule is
tools/rtsan_check.py's, imported, not restated ($HORDE_SANITIZER_CXX, else Homebrew LLVM, with the
SDK passed as the sysroot). Order: the planted malloc in process (plants.h MallocInProcess) through
the full session FIRST, and it must be reported, or nothing after it is believed; then an empty
scope, which must read zero; then the clean session, which must read zero. No compiler: NOT RUN.
The first block after a reset() whose parameters moved is TIMED and reported (Scape owes a decay
design there), never judged. Observed 2026-11-15 under `nice -n 10` (Kiln drive): A10 PASS with
the planted malloc reported, so nice did not blind it there. Kiln L0006 recorded a zero-violation
read under /usr/bin/nice; that is not reproduced here and nothing more is claimed. The planted
malloc runs first on every run, so a blinded sanitizer reads NOT PROVEN, never a pass. Mangle
(seq 8 §4, citing Kiln seq 6) asks that its A10 is not run under `nice`: run `--module mangle`
unwrapped.

MANGLE'S A5 CAUTION (seq 8 §4). Its default and stress patches declare tail 0, so A5's `tail-short`
control (the tail divided by 4) can fire only on its `Classic` preset at 96 and 192 kHz, and only for
some input lengths: on the harness's pinned input (mulberry32 seed 31, 1 s, blocks of 512) it fires
with a factor of 2 to spare. If that input changes and Mangle's A5 reads NOT PROVEN, the fault is the
input's, not Mangle's: tell Mangle by notice, and do not read it as a defect in the module.

The report is written whole to build-admission/<module>/admission-report.{md,json}; stdout carries
the per-row table.
"""
import hashlib
import json
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
from rtsan_check import CALLEE, sanitizer_cxx, sdk_path  # ADR-199: one compiler rule, imported

HARNESS_SRC = os.path.join(ROOT, "tools", "admission")
BUDGETS = os.path.join(HARNESS_SRC, "state_budgets.json")   # A19's figures (ADR-401, B701)
# A19's plants that judge patch text: they run only where the figure counts patch text (Ctx::counts)
PATCH_TEXT_PLANTS = ("patch-text-over", "preset-text-over")
OWN_COUNT_PLANTS = ("own-over",)   # and those that judge a count the adapter gives (counts: own)

# Kiln's sources and the harness's, for naming a sanitizer report's frame (both Kiln modules)
KILN_SOURCES = ("eq.cpp", "eq_design.cpp", "drive.cpp", "drive_dsp.cpp", "manifest.cpp", "patch.cpp", "eq.h", "drive.h",
                "io_gain.h", "ramp.h", "nonfinite.h", "harness.cpp", "kiln_adapter.cpp", "plants.h")
# Mangle's (its seq 8 §1 list, plus period lock, which reached Mangle's main after the brief)
MANGLE_SOURCES = ("classic_crush.cpp", "engine.cpp", "modes.cpp", "period_lock.cpp", "mangle_module.cpp", "manifest.cpp",
                  "patch.cpp", "classic_crush_impl.h", "engine_impl.h", "period_lock_impl.h", "mangle_module_impl.h",
                  "harness.cpp", "mangle_adapter.cpp", "plants.h")

BULWARK_SOURCES = ("abi.h", "limiter.h", "compressor.h", "state.h", "ramp.h", "meters.h", "harness.cpp", "bulwark_adapter.cpp", "plants.h")

MODULES = {
    "scape": {
        "name": "Scape",
        "env": "HORDE_SCAPE_DIR",
        "rev_env": "HORDE_SCAPE_REV",
        "default": "~/Documents/Claude/synthetic-worlds/Scape",
        "marker": os.path.join("core", "include", "scape", "fx_module.h"),
        "cmake_var": "HORDE_SCAPE_DIR",
        # the module's own sources and the harness's, for naming a sanitizer report's frame
        "sources": ("reverb.cpp", "design.cpp", "fx_module.cpp", "patch.cpp", "dsp_math.h", "reverb.h",
                    "design.h", "fx_module.h", "patch.h", "harness.cpp", "scape_adapter.cpp", "plants.h"),
    },
    # Kiln's two modules (B605, ADR-351). One build serves both: the binary holds both adapters
    # and --module picks one, so "build" names the shared directory under build-admission/ while
    # each module's report still lands in its own.
    "kiln-eq": {
        "name": "Kiln EQ",
        "env": "HORDE_KILN_DIR",
        "rev_env": "HORDE_KILN_REV",
        "default": "~/Documents/Claude/synthetic-worlds/Kiln",
        "marker": os.path.join("core", "include", "kiln", "module.h"),
        "cmake_var": "HORDE_KILN_DIR",
        "build": "kiln",
        "needs_foundations": True,
        "sources": KILN_SOURCES,
    },
    "kiln-drive": {
        "name": "Kiln drive",
        "env": "HORDE_KILN_DIR",
        "rev_env": "HORDE_KILN_REV",
        "default": "~/Documents/Claude/synthetic-worlds/Kiln",
        "marker": os.path.join("core", "include", "kiln", "module.h"),
        "cmake_var": "HORDE_KILN_DIR",
        "build": "kiln",
        "needs_foundations": True,
        "sources": KILN_SOURCES,
    },
    # Mangle (B726, Mangle seq 8): one module, its own build directory. Like Kiln it vendors no
    # foundations/fx_operator.h, so the FOUNDATIONS lookup serves it too.
    "mangle": {
        "name": "Mangle",
        "env": "HORDE_MANGLE_DIR",
        "rev_env": "HORDE_MANGLE_REV",
        "default": "~/Documents/Claude/synthetic-worlds/Mangle",
        "marker": os.path.join("core", "include", "mangle", "mangle_module.h"),
        "cmake_var": "HORDE_MANGLE_DIR",
        "needs_foundations": True,
        "sources": MANGLE_SOURCES,
    },
    # Bulwark's two faces share one build and one budget row; Bulwark and Echo ship no manifest in the shape A1 reads, so
    # A1's text half judges horde's transcription of it (tools/rack/manifests/), the one the rack reads.
    "bulwark-limiter": {
        "name": "Bulwark limiter",
        "env": "HORDE_BULWARK_DIR",
        "rev_env": "HORDE_BULWARK_REV",
        "default": "~/Documents/Claude/synthetic-worlds/Bulwark",
        "marker": os.path.join("core", "include", "bulwark", "abi.h"),
        "cmake_var": "HORDE_BULWARK_DIR",
        "build": "bulwark",
        "budget": "bulwark",
        "sources": BULWARK_SOURCES,
    },
    "bulwark-comp": {
        "name": "Bulwark compressor",
        "env": "HORDE_BULWARK_DIR",
        "rev_env": "HORDE_BULWARK_REV",
        "default": "~/Documents/Claude/synthetic-worlds/Bulwark",
        "marker": os.path.join("core", "include", "bulwark", "abi.h"),
        "cmake_var": "HORDE_BULWARK_DIR",
        "build": "bulwark",
        "budget": "bulwark",
        "sources": BULWARK_SOURCES,
    },
    "echo": {
        "name": "Echo",
        "env": "HORDE_ECHO_DIR",
        "rev_env": "HORDE_ECHO_REV",
        "default": "~/Documents/Claude/synthetic-worlds/Echo",
        "marker": os.path.join("core", "include", "echo", "engine.h"),
        "cmake_var": "HORDE_ECHO_DIR",
        "sources": ("engine.h", "state.h", "params.h", "ftz.h", "harness.cpp", "echo_adapter.cpp", "plants.h"),
    },
}

FOUNDATIONS = {
    "env": "HORDE_FOUNDATIONS_DIR",
    "default": "~/Documents/Claude/synthetic-worlds/FOUNDATIONS",
    "marker": os.path.join("core", "include", "foundations", "fx_operator.h"),
}

# (row, what) in contract order; the slot rows are listed so the report shows them as waiting.
ROWS = [
    ("A1", "Declarations"), ("A2", "Reset identity"), ("A3", "Block independence"), ("A4", "Latency truth"),
    ("A5", "Silence and tails"), ("A6", "I/O gain, tests 1-3 and 7"), ("A8", "Stereo image"), ("A9", "Non-finite"),
    ("A10", "Real-time"), ("A11", "Parameter classes"), ("A12", "Macros"), ("A15", "Determinism"),
    ("A17", "State completeness"), ("A18", "Restore exactness"), ("A19", "State size"),
    ("A20", "Live-state exclusion"), ("A21", "Morph position"),
]
SLOT_ROWS = [("A6 tests 4-6", "I/O gain at the slot"), ("A7", "Off"), ("A13", "Corner presets"),
             ("A14", "Feedback"), ("A16", "Sleep and wake")]

# Known failures: (module, row, failure tag) -> the human's ref. See the docstring: adding one
# is the human's call. A pinned failure still prints as FAIL [PINNED] with its readings; when it
# stops failing, the run is RED with a STALE PIN notice until the entry is deleted here.
PINNED = {
    # Empty since 2026-10-29: Scape's Era crossfade (its 11e1698, ADR-296 / B562) cleared the
    # only pin, A11 method[verb.era], once the adapter read the declared method (ADR-309).
}

LINE = re.compile(r"^(FAIL|NOTE|DETAIL|ROW) (A\d+)(?: (\S+))? :: (.*)$")


def ruled_budget(module):
    """-> (bytes, row) of the module's ruled per-corner figure in tools/admission/state_budgets.json,
    or (None, reason). Read on every call, so the table is the one place a figure lives."""
    module = MODULES.get(module, {}).get("budget", module)   # two faces of one module share its row
    try:
        with open(BUDGETS, encoding="utf-8") as f:
            row = json.load(f)["modules"][module]
    except (OSError, ValueError, KeyError, TypeError) as e:
        return None, f"no ruled budget for {module!r} in tools/admission/state_budgets.json ({type(e).__name__}: {e})"
    b = row.get("bytes") if isinstance(row, dict) else None
    if not isinstance(b, int) or isinstance(b, bool) or b <= 0:
        return None, f"tools/admission/state_budgets.json: {module!r} has no positive integer 'bytes'"
    return b, row


def resolve_tree(mod):
    env = os.environ.get(mod["env"])
    return os.path.abspath(os.path.expanduser(env if env else mod["default"]))


def resolve_foundations():
    """-> (include dir, header sha256) of the located FOUNDATIONS tree, or (None, reason)."""
    env = os.environ.get(FOUNDATIONS["env"])
    tree = os.path.abspath(os.path.expanduser(env if env else FOUNDATIONS["default"]))
    header = os.path.join(tree, FOUNDATIONS["marker"])
    if not os.path.isfile(header):
        return None, f"no FOUNDATIONS tree at {tree} (set {FOUNDATIONS['env']})"
    with open(header, "rb") as f:
        digest = hashlib.sha256(f.read()).hexdigest()
    return os.path.join(tree, "core", "include"), digest


def revision(tree, mod):
    label = os.environ.get(mod["rev_env"])
    if label:
        return label
    r = subprocess.run(["git", "-C", tree, "rev-parse", "HEAD"], capture_output=True, text=True)
    if r.returncode != 0:
        return "unknown (not a git checkout; set " + mod["rev_env"] + ")"
    dirty = subprocess.run(["git", "-C", tree, "status", "--porcelain", "--untracked-files=no"],
                           capture_output=True, text=True).stdout.strip()
    return r.stdout.strip() + (" + UNCOMMITTED CHANGES" if dirty else "")


def sh(cmd, log, env=None):
    with open(log, "w", encoding="utf-8") as f:
        return subprocess.run(cmd, stdout=f, stderr=subprocess.STDOUT, cwd=ROOT, env=env).returncode


def build(build_dir, tree, mod, extra=()):
    os.makedirs(build_dir, exist_ok=True)
    jobs = os.environ.get("HORDE_ADMISSION_JOBS", "2")
    if sh(["cmake", "-S", HARNESS_SRC, "-B", build_dir, "-G", "Unix Makefiles",
           f"-D{mod['cmake_var']}={tree}", *extra], os.path.join(build_dir, "configure.log")) != 0:
        return f"configure FAILED (see {build_dir}/configure.log)"
    if sh(["cmake", "--build", build_dir, "--target", "admission_harness", f"-j{jobs}"],
          os.path.join(build_dir, "build.log")) != 0:
        return f"build FAILED (see {build_dir}/build.log)"
    return None


def harness(exe, module, tree, *args, omit=()):
    # A19's figure and count ride on every run, the plants' included (three A19 plants land one byte
    # past the figure). No figure or no count: the harness then fails A19 itself rather than guess.
    # `omit` leaves one out on purpose, for A19's no-figure and no-measure controls.
    b, row = ruled_budget(module)
    ruled = []
    if b and "--budget" not in omit:
        ruled += ["--budget", str(b)]
    if b and isinstance(row.get("counts"), str) and "--counts" not in omit:
        ruled += ["--counts", row["counts"]]
    r = subprocess.run([exe, "--module", module, "--tree", tree, *ruled, *args], capture_output=True, text=True, cwd=ROOT)
    return r.returncode, r.stdout, r.stderr


def parse(out):
    rows = {}
    for line in out.splitlines():
        m = LINE.match(line)
        if not m:
            continue
        kind, row, tag, text = m.groups()
        r = rows.setdefault(row, {"fails": {}, "notes": [], "details": [], "status": None, "summary": ""})
        if kind == "FAIL":
            r["fails"][tag] = text
        elif kind == "NOTE":
            r["notes"].append(text)
        elif kind == "DETAIL":
            r["details"].append(text)
        else:
            r["status"], r["summary"] = tag, text
    return rows


# ---- A1's manifest-text half: the module's own manifest, as it ships, parsed as JSON ----------

MANIFEST_FIELDS = ("address", "class", "rate", "min", "max", "default", "unit")


def manifest_faults(text):
    """Faults of a manifest text: unparseable, or a parameter missing a field or a legal class."""
    try:
        doc = json.loads(text)
    except ValueError as e:
        return [f"json[parse] :: the manifest is not valid JSON ({e})"]
    params = doc.get("params") if isinstance(doc, dict) else None
    if not isinstance(params, list) or not params:
        return ["json[params] :: no parameter list"]
    out = []
    for p in params:
        addr = p.get("address", "?") if isinstance(p, dict) else "?"
        for f in MANIFEST_FIELDS:
            if not isinstance(p, dict) or f not in p:
                out.append(f"json[{f}:{addr}] :: parameter {addr} has no '{f}'")
        if isinstance(p, dict) and p.get("class") not in ("morph", "flip", "device"):
            out.append(f"json[class:{addr}] :: parameter {addr} has class {p.get('class')!r}")
    for f in ("changes_image", "changes_level"):
        if not isinstance(doc.get(f), bool):
            out.append(f"json[{f}] :: '{f}' is not declared (RS-2.4)")
    return out


def manifest_half(exe, module, tree):
    """-> (faults, control_fired, note). The control: the same text with one parameter's class
    removed must read red through the same function."""
    rc, out, err = harness(exe, module, tree, "--manifest-json")
    if rc != 0:
        return [f"json[run] :: --manifest-json exited {rc}: {err.strip()[:200]}"], False, ""
    faults = manifest_faults(out)
    fired = False
    try:
        doc = json.loads(out)
        del doc["params"][0]["class"]
        fired = bool(manifest_faults(json.dumps(doc)))
    except (ValueError, KeyError, IndexError, TypeError):
        fired = False
    mem = ""
    try:
        mb = json.loads(out).get("memory_bytes")
        if isinstance(mb, dict) and mb:
            lo, hi = min(mb.values()), max(mb.values())
            # the bytes too: a figure under 0.05 MiB (Mangle's) would otherwise print as 0.0
            mem = (f"memory per instance (RS-2.6, the module's figure): {lo / 2**20:.1f} MiB to {hi / 2**20:.1f} MiB "
                   f"({lo} B to {hi} B) over {len(mb)} rates")
    except ValueError:
        pass
    return faults, fired, mem


# ---- A10 -------------------------------------------------------------------------------------

def rtsan_violations(text, sources):
    """-> (count, [first few 'callee at file:line'])."""
    blocks = text.split("ERROR: RealtimeSanitizer: ")[1:]
    named = []
    frame = re.compile(r"^\s+#\d+ 0x[0-9a-f]+ in (.*?) (\S+?):(\d+)")
    for b in blocks[:5]:
        m = CALLEE.search(b)
        callee = m.group(1) if m else b.split("\n", 1)[0].strip()
        loc = "(no module or harness frame)"
        for line in b.splitlines():
            fm = frame.match(line)
            if fm and os.path.basename(fm.group(2)) in sources:
                loc = f"{os.path.basename(fm.group(2))}:{fm.group(3)}"
                break
        named.append(f"{callee} at {loc}")
    return len(blocks), named


def row_a10(build_root, tree, module, mod, exe, extra=()):
    """-> row dict for A10, in parse()'s shape plus 'controls'."""
    r = {"fails": {}, "notes": [], "details": [], "status": None, "summary": "", "controls": []}
    rc, out, _ = harness(exe, module, tree, "--timing")
    r["notes"] += [l.split(" :: ", 1)[1] for l in out.splitlines() if l.startswith("NOTE A10 :: ")]
    cxx, sdk = sanitizer_cxx(), sdk_path()
    if not cxx or not sdk:
        r["status"] = "NOTRUN"
        r["summary"] = ("no RealtimeSanitizer compiler (set HORDE_SANITIZER_CXX, or `brew install llvm`); Apple clang has none"
                        if not cxx else "xcrun finds no SDK")
        return r
    bdir = os.path.join(build_root, mod.get("build", module) + "-rtsan")
    err = build(bdir, tree, mod, (*extra, "-DCMAKE_CXX_COMPILER=" + cxx, "-DCMAKE_OSX_SYSROOT=" + sdk, "-DADMISSION_RTSAN=ON"))
    if err:
        r["fails"]["build"] = "the sanitizer build: " + err
        r["status"] = "FAIL"
        return r
    rexe = os.path.join(bdir, "admission_harness")
    env = dict(os.environ, RTSAN_OPTIONS="halt_on_error=false")

    def probe(name, *args):
        log = os.path.join(bdir, f"rtsan.{name}.log")
        with open(log, "w", encoding="utf-8") as f:
            code = subprocess.run([rexe, "--module", module, "--tree", tree, *args], stdout=f,
                                  stderr=subprocess.STDOUT, cwd=ROOT, env=env).returncode
        text = open(log, encoding="utf-8", errors="replace").read()
        n, named = rtsan_violations(text, mod["sources"])
        return code, n, named, text

    # THE PLANT FIRST: a clean session means nothing unless this binary reports the malloc.
    code, n, named, _ = probe("plant", "--rtsan", "session", "--plant", "malloc-in-process")
    fired = n >= 1 and any(x.startswith("malloc") for x in named)
    r["controls"].append({"plant": "malloc-in-process", "what": "a malloc in process", "fired": fired,
                          "new": [f"{n} violation(s): " + "; ".join(named[:2])] if n else []})
    if not fired:
        r["status"] = "NOTPROVEN"
        r["summary"] = f"the planted malloc in process was NOT reported ({n} violations): RealtimeSanitizer is not judging this build"
        return r
    code, n, _, _ = probe("control", "--rtsan", "control")
    if n or code != 0:
        r["status"] = "NOTPROVEN"
        r["summary"] = f"an EMPTY realtime scope reported {n} violation(s) (exit {code}): the session's verdict cannot be trusted"
        return r
    code, n, named, text = probe("session", "--rtsan", "session")
    done = [l for l in text.splitlines() if l.startswith("rtsan: session done")]
    if n:
        r["fails"]["violations"] = f"{n} RealtimeSanitizer report(s) in the session; first: " + "; ".join(named[:3])
    if code != 0 or not done:
        r["fails"]["session"] = f"the session did not complete (exit {code})"
    r["status"] = "FAIL" if r["fails"] else "PASS"
    r["summary"] = (done[0][len("rtsan: "):] if done else "session incomplete") + \
        f"; compiler {os.path.basename(os.path.dirname(os.path.dirname(cxx)))}/{os.path.basename(cxx)}"
    return r


# ---- the run ----------------------------------------------------------------------------------

def verdict(row):
    st = row["status"]
    if st == "NA":
        return "N/A"
    if st == "NOTRUN":
        return "NOT RUN"
    if st == "NOTPROVEN":
        return "NOT PROVEN"
    if row["fails"]:
        return "FAIL"
    if not row["controls"] or not all(c["fired"] for c in row["controls"]):
        return "NOT PROVEN"
    return "PASS"


def run_module(module):
    """Run one module's admission test. -> (ran, red, why): ran False = SKIPPED (nothing measured;
    why names the cause), red True = this module is red."""
    mod = MODULES[module]
    tree = resolve_tree(mod)
    if not os.path.isfile(os.path.join(tree, mod["marker"])):
        print(f"admission_check: WARNING — no {mod['name']} tree at {tree} (set {mod['env']})")
        print(f"admission_check: SKIPPED {mod['name']} — nothing was measured; this is NOT a pass")
        return False, False, f"{mod['name']}: no module tree"
    extra, found = (), ""
    if mod.get("needs_foundations"):
        inc, what = resolve_foundations()
        if inc is None:
            print(f"admission_check: WARNING — {what}")
            print(f"admission_check: SKIPPED {mod['name']} — nothing was measured; this is NOT a pass")
            return False, False, f"{mod['name']}: no FOUNDATIONS tree"
        extra = (f"-DHORDE_FOUNDATIONS_INCLUDE={inc}",)
        found = f"foundations/fx_operator.h sha256 {what[:12]}"
    figure, brow = ruled_budget(module)
    if figure is None:
        print(f"admission_check: RED — {mod['name']}: {brow}; A19 has no figure to judge against (ADR-401)")
        return True, True, ""
    found = "; ".join(x for x in (found, f"A19 figure {figure} B per corner counting {brow.get('counts', '(no count)')} "
                                  f"({brow.get('status', '?')}, {brow.get('adr', '?')}, tools/admission/state_budgets.json)") if x)
    rev = revision(tree, mod)
    build_root = os.path.join(ROOT, "build-admission")
    bdir = os.path.join(build_root, mod.get("build", module))
    rdir = os.path.join(build_root, module)   # the report: one per module, even on a shared build
    os.makedirs(rdir, exist_ok=True)
    err = build(bdir, tree, mod, extra)
    if err:
        print(f"admission_check: RED — {mod['name']}: {err}")
        return True, True, ""
    exe = os.path.join(bdir, "admission_harness")

    rc, out, errout = harness(exe, module, tree)
    if rc != 0:
        print(f"admission_check: RED — {mod['name']}: the harness exited {rc} on the clean module:\n{errout.strip()[-800:]}")
        return True, True, ""
    rows = parse(out)
    for row in rows.values():
        row["controls"] = []

    rc, out, _ = harness(exe, module, tree, "--list-plants")
    plants = [l.split(" ", 3) for l in out.splitlines() if l.startswith("PLANT ")]
    for _, pid, prow, rest in plants:
        if prow == "A10":
            continue   # run under the sanitizer, below
        what = rest.removeprefix(":: ")
        if pid in PATCH_TEXT_PLANTS and brow.get("counts") != "patch-text":
            continue   # the row judges no patch text for this module (its figure counts something else)
        if pid in OWN_COUNT_PLANTS and brow.get("counts") != "own":
            continue
        rc, pout, perr = harness(exe, module, tree, "--plant", pid, "--rows", prow, "--no-readings")
        clean = set(rows.get(prow, {}).get("fails", {}))
        planted = parse(pout).get(prow, {"fails": {}})["fails"] if rc == 0 else {}
        new = sorted(set(planted) - clean)
        entry = {"plant": pid, "what": what, "fired": bool(new), "new": [f"{t}: {planted[t]}" for t in new[:2]]}
        if rc != 0:
            entry["new"] = [f"the planted run exited {rc}: {perr.strip()[-200:]}"]
        rows.setdefault(prow, {"fails": {}, "notes": [], "details": [], "status": None, "summary": "", "controls": []})
        rows[prow]["controls"].append(entry)

    # A19's figure and count come only from the table: shown by running the row with each left out
    a19 = rows.setdefault("A19", {"fails": {}, "notes": [], "details": [], "status": None, "summary": "", "controls": []})
    for flag, tag in (("--budget", "no-figure"), ("--counts", "no-measure")):
        rc, pout, perr = harness(exe, module, tree, "--rows", "A19", "--no-readings", omit=(flag,))
        got = parse(pout).get("A19", {"fails": {}})["fails"] if rc == 0 else {}
        a19["controls"].append({"plant": tag, "what": f"the row run with no {flag}", "fired": tag in got,
                                "new": [f"{tag}: {got[tag]}"] if tag in got else
                                       [f"the run exited {rc}: {perr.strip()[-200:]}"] if rc != 0 else []})

    faults, fired, mem = manifest_half(exe, module, tree)
    a1 = rows.setdefault("A1", {"fails": {}, "notes": [], "details": [], "status": None, "summary": "", "controls": []})
    for f in faults:
        tag, _, text = f.partition(" :: ")
        a1["fails"][tag] = text
    a1["controls"].append({"plant": "json-class-removed", "what": "the manifest text with one class removed", "fired": fired,
                           "new": ["read red by the manifest-text check"] if fired else []})
    if mem:
        a1["notes"].append(mem)

    rows["A10"] = row_a10(build_root, tree, module, mod, exe, extra)

    # ---- verdicts, pins, the report
    red = []
    table = []
    for rid, what in ROWS:
        row = rows.get(rid)
        if row is None:
            red.append(f"{rid}: the harness printed no verdict")
            table.append((rid, what, "MISSING", "", "", []))
            continue
        v = verdict(row)
        pinned = {t for t in row["fails"] if (module, rid, t) in PINNED}
        unpinned = sorted(set(row["fails"]) - pinned)
        if v == "NOT PROVEN":
            red.append(f"{rid}: NOT PROVEN — " + (row["summary"] if row["status"] == "NOTPROVEN" else
                       "control(s) that did not fire: " + ", ".join(c["plant"] for c in row["controls"] if not c["fired"])))
        if unpinned:
            red.append(f"{rid}: FAIL — " + "; ".join(f"{t}: {row['fails'][t]}" for t in unpinned[:3]))
        ctl = ", ".join(f"{c['plant']} {'fired' if c['fired'] else 'DID NOT FIRE'}" for c in row["controls"]) or "-"
        table.append((rid, what, v + (" PINNED" if pinned and not unpinned else ""), ctl, row["summary"], row))
    for (m, rid, tag), why in PINNED.items():
        if m == module and tag not in rows.get(rid, {}).get("fails", {}):
            red.append(f"{rid}: STALE PIN — {tag} no longer fails: remove its entry from PINNED in "
                       f"tools/admission_check.py ({why})")

    head = git_head()
    write_report(rdir, mod, module, rev, head, table, found)
    print(f"== admission_check: {mod['name']} at {rev} (horde {head})" + (f"; {found}" if found else ""))
    for rid, what, v, ctl, summary, _ in table:
        print(f"   {rid:<4} {v:<11} {what:<26} controls: {ctl}")
    for rid, what in SLOT_ROWS:
        print(f"   {rid:<4} {'SLOT':<11} {what:<26} waits for horde 2's shell (B398)")
    for rid, _, v, _, _, row in table:
        if not row:
            continue
        for t, d in row["fails"].items():
            pin = PINNED.get((module, rid, t))
            print(f"   {rid} FAIL {t}{' [PINNED: ' + pin + ']' if pin else ''}: {d}")
        if v.startswith("NOT RUN"):
            print(f"   {rid} NOT RUN: {row['summary']}")
        for n in row["notes"]:
            print(f"   {rid} note: {n}")
    print(f"   report: build-admission/{module}/admission-report.md")
    if red:
        print(f"== admission_check: RED ({mod['name']})")
        for r in red:
            print("   " + r)
        return True, True, ""
    held = [f"{r} {t}" for (m, r, t) in PINNED if m == module]
    print("== admission_check: GREEN (every module-only row judged or reported; every control fired"
          + (f"; {len(held)} PINNED failure(s) still failing, shown above: {', '.join(held)})" if held else ")")
          + f" [{mod['name']}]")
    return True, False, ""


def main():
    args = sys.argv[1:]
    if "--module" in args:
        wanted = [args[args.index("--module") + 1]]
        if wanted[0] not in MODULES:
            print(f"admission_check: unknown module {wanted[0]!r} (known: {', '.join(MODULES)})")
            return 2
    else:
        wanted = list(MODULES)
    measured, skipped, red, why = [], [], [], []
    for module in wanted:
        r, bad, reason = run_module(module)
        (measured if r else skipped).append(MODULES[module]["name"])
        if reason:
            why.append(reason)
        if bad:
            red.append(MODULES[module]["name"])
    if not measured:
        print(f"KIT-GATE skipped: nothing was measured ({'; '.join(why)})")   # read by the kit's receipt (`gate`)
        return 0
    if red:
        print(f"== admission_check: RED overall: {', '.join(red)}" + (f"; NOT MEASURED {', '.join(skipped)}" if skipped else ""))
        return 1
    if skipped:
        # The kit's receipt knows only `skipped` and `cases=`, so a partial run is reported as
        # skipped with the names: the receipt must never read as a full pass (ADR-402 review).
        print(f"== admission_check: PARTIAL, NOT a full pass: measured {', '.join(measured)}; NOT MEASURED {', '.join(skipped)}")
        print(f"KIT-GATE skipped: PARTIAL, not measured: {', '.join(skipped)} (measured and green: {', '.join(measured)})")
    return 0


def git_head():
    r = subprocess.run(["git", "-C", ROOT, "rev-parse", "--short", "HEAD"], capture_output=True, text=True)
    return r.stdout.strip() or "?"


def write_report(bdir, mod, module, rev, head, table, found=""):
    md = [f"# Admission test: {mod['name']}", "",
          f"- module revision: `{rev}`", f"- horde: `{head}`", *([f"- {found}"] if found else []),
          "- specification: docs/proposals/rack-slot-contract.md §2.2 with §12; tools/admission_check.py", "",
          "| row | result | controls fired | notes |", "|---|---|---|---|"]
    js = {"module": mod["name"], "revision": rev, "horde": head, "rows": []}
    for rid, what, v, ctl, summary, row in table:
        notes = summary
        if row and row["fails"]:
            notes = "; ".join(f"{t}: {d}" for t, d in row["fails"].items()) + " | " + summary
        md.append(f"| {rid} {what} | {v} | {ctl} | {notes} |")
        js["rows"].append({"row": rid, "what": what, "result": v, "summary": summary,
                           "pinned": {t: PINNED[(module, rid, t)] for t in (row["fails"] if row else {})
                                      if (module, rid, t) in PINNED},
                           "fails": row["fails"] if row else {}, "notes": row["notes"] if row else [],
                           "details": row["details"] if row else [],
                           "controls": row["controls"] if row else []})
    for rid, what in SLOT_ROWS:
        md.append(f"| {rid} {what} | SLOT | - | waits for horde 2's shell (B398) |")
    md.append("")
    for rid, what, v, ctl, summary, row in table:
        if not row:
            continue
        md += [f"## {rid} {what}: {v}", "", summary, ""]
        for c in row["controls"]:
            md.append(f"- control `{c['plant']}` ({c['what']}): {'fired' if c['fired'] else 'DID NOT FIRE'}"
                      + (" — " + "; ".join(c["new"]) if c["new"] else ""))
        for t, d in row["fails"].items():
            pin = PINNED.get((module, rid, t))
            md.append(f"- FAIL `{t}`{' **[PINNED: ' + pin + ']**' if pin else ''}: {d}")
        for n in row["notes"]:
            md.append(f"- note: {n}")
        for d in row["details"]:
            md.append(f"  - {d}")
        md.append("")
    with open(os.path.join(bdir, "admission-report.md"), "w", encoding="utf-8") as f:
        f.write("\n".join(md) + "\n")
    with open(os.path.join(bdir, "admission-report.json"), "w", encoding="utf-8") as f:
        json.dump(js, f, indent=1)


if __name__ == "__main__":
    sys.exit(main())
