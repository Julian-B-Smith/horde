#!/usr/bin/env python3
"""lean_proof_check -- the wavetable read path's anti-aliasing proof still compiles, proves what it said it
proved, and rests on nothing but Lean's three standard axioms (ADR-433, ROADMAP B753; the human, 2026-12-17:
"yes, wire the proof into verify").

WIRED: ./verify fast

  python3 tools/lean_proof_check.py           controls, then the proof
  python3 tools/lean_proof_check.py --setup   fill the build folder (downloads Mathlib's cache, about 5 GB)
  python3 tools/lean_proof_check.py --pin     print the model pin of the file as it stands (to re-take it ON PURPOSE)

THE PROOF is proofs/antialias/ReadPath.lean (README.md beside it says what it models and what it does not). It is
about the level choice of the wavetable member in the builder's repo (horde-wavetable, pinned at MODEL_COMMIT): which
harmonic indices a read may carry at a given read rate. It is NOT a proof that the output is alias-free.

RED WHEN:
  (a) COMPILE. `lake env lean` on the file reports an error, or a `sorry`.
  (b) AXIOMS. `#print axioms` on any theorem in the file names an axiom outside propext, Classical.choice and
      Quot.sound: sorryAx (a sorry), Lean.ofReduceBool (native_decide), or any `axiom` the file declares.
  (c) THEOREMS. A theorem in REQUIRED is missing from the file or from the axioms output. Deleting a hard theorem
      must not turn the gate green.
  (d) MODEL. The text of a `def`, or the STATEMENT (everything before its `:=`) of a REQUIRED theorem, no longer
      matches MODEL_PIN. A weakened statement (a conclusion swapped for True, a hypothesis that assumes the
      conclusion: the vacuous form a critic caught in round 1) compiles fine and is exactly what (a)-(c) cannot see.
      Proofs may change freely; statements and definitions change only with a re-pin a reviewer sees in the diff.
  (e) TEXT. Outside comments the file uses sorry, admit, axiom, native_decide, implemented_by, extern, unsafe or
      a debug.skipKernelTC option (a backup to (b); the outcome check is (b)).
  (f) CONTROLS. Every run first proves the detector on the real toolchain: a sorry plant, an axiom plant, a
      native_decide plant and a type-error plant must each read red, a clean theorem must read green, and in pure
      Python a mutated statement, a missing theorem and a code-level sorry must read red while a sorry inside a
      comment must not. A control that reads wrong is red: a blind detector never reports green.

SKIPPED (printed as `KIT-GATE skipped:`, so .harness/last-verify.json records a skip, never a pass) when this
machine has no Lean toolchain at the pinned version, or the build folder has no Mathlib at the manifest's commit
(public CI has neither). `--setup` fixes the second; installing elan fixes the first (README.md).

ADVISORY (printed, never red): when the builder's repo is present ($HORDE_WAVETABLE_DIR, default below), whether the
C++ files the proof models changed since MODEL_COMMIT. The proof describes that commit; a change means re-reading the
model against the new code. Whether that should be red is an open question for the human (B753).

The build folder lives OUTSIDE the repo ($HORDE_LEAN_DIR) because Mathlib's oleans are about 7.6 GB; one folder is
shared by every worktree. This tool copies the three project files into it only when they differ, and writes its
check file to a fresh temporary folder, so two worktrees running at once share nothing they write.
"""
import hashlib
import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PROOF_DIR = os.path.join(ROOT, "proofs", "antialias")
PROOF = os.path.join(PROOF_DIR, "ReadPath.lean")
PROJECT_FILES = ("lakefile.toml", "lean-toolchain", "lake-manifest.json")
BUILD_DIR = os.path.abspath(os.path.expanduser(os.environ.get("HORDE_LEAN_DIR") or "~/.cache/horde-lean/antialias"))
WAVETABLE_DIR = os.path.abspath(os.path.expanduser(os.environ.get("HORDE_WAVETABLE_DIR")
                                                   or "~/Documents/Claude/horde-wavetable"))
MODEL_COMMIT = "a7a826e"
MODEL_FILES = ("core/level/ladder.h", "core/api/pitch_member.h", "core/api/pitch_member.cpp",
               "member/inline_math.h")
STANDARD_AXIOMS = {"propext", "Classical.choice", "Quot.sound"}
NAMESPACE = "Aliasproof"
TIMEOUT_S = 900

# The theorems README.md presents as the result. Every one must be present and axiom-clean.
REQUIRED = (
    "choose_spec", "static_band_limit", "margin_44100", "margin_48000", "interval_band_limit",
    "monotone_le_max_ends", "loglinear_glide_le_max", "overshoot_band_limit", "overshoot_44100_iff",
    "overshoot_48000_iff", "wBright_eq_zero", "bright_band_limit", "bright_tolerant_band_limit",
    "bright_tolerant_44100_iff", "dark_band_limit", "masked_read_band_limit", "masked_read_nonvacuous",
    "masked_read_tight", "choose_tight_witness_44100", "masked_tight_44100", "dark_safe_iff",
    "rho2_factor_44100", "rho2_condition_44100", "negative_peak_admits_1024", "static_band_limit_abs",
    "warp_slope_le", "warp_slope_ge", "read_rate_le",
)

# sha256[:16] of the whitespace-normalised, comment-free text: each `def` whole, each REQUIRED theorem up to its
# `:=`. Re-take ONLY on purpose, with `--pin`, and say why in the PR: a changed statement is a changed claim.
MODEL_PIN = {
    "def InLadder": "206dd1aaab771a35",
    "def ceiling": "f11765c6e4777cdd",
    "def choose": "e5a269b3ac1bd8cc",
    "def chooseAbs": "381189266ef494b5",
    "def chooseFrom": "6c19d034c5ba73f8",
    "def clamp01": "5fbb681a0bd37171",
    "def raisedCos": "748cd69d8b9775a5",
    "def wBright": "2b448af9b659e191",
    "def wDark": "cab42c2a7f04ec78",
    "theorem bright_band_limit": "bf4a30d9fed07afd",
    "theorem bright_tolerant_44100_iff": "7588a9a9760417c1",
    "theorem bright_tolerant_band_limit": "44fe130bd6b145bd",
    "theorem choose_spec": "5965f0c195e9bbc8",
    "theorem choose_tight_witness_44100": "a487b1a9e2357389",
    "theorem dark_band_limit": "4fe4ba242f36c9e4",
    "theorem dark_safe_iff": "64ed4a493be93739",
    "theorem interval_band_limit": "bf787a5fdc07c10d",
    "theorem loglinear_glide_le_max": "9e45c1a69c0d46fb",
    "theorem margin_44100": "a8a75b5b8b6eaa06",
    "theorem margin_48000": "2df108c9a6b37932",
    "theorem masked_read_band_limit": "b0caadb0164e4e23",
    "theorem masked_read_nonvacuous": "b97ee5be1f671213",
    "theorem masked_read_tight": "b81b7ca9d7267749",
    "theorem masked_tight_44100": "f75d82e4c61763b6",
    "theorem monotone_le_max_ends": "82fa48dc5b944338",
    "theorem negative_peak_admits_1024": "d915b3cdfa932b89",
    "theorem overshoot_44100_iff": "734d4f0d7f55e8ff",
    "theorem overshoot_48000_iff": "e923b595cdf06c33",
    "theorem overshoot_band_limit": "23ac64f0d1cff320",
    "theorem read_rate_le": "41b6ee673fee8093",
    "theorem rho2_condition_44100": "5f0c050e94751534",
    "theorem rho2_factor_44100": "073201a91b90058e",
    "theorem static_band_limit": "a397ff78c29b75dd",
    "theorem static_band_limit_abs": "f67580fd03c8e5fd",
    "theorem wBright_eq_zero": "fd3b76d34545a4ed",
    "theorem warp_slope_ge": "bf6c4348c7c970f9",
    "theorem warp_slope_le": "9b0ca66b8fc10706",
}

BANNED = re.compile(r"\b(sorry|admit|axiom|native_decide|implemented_by|extern|unsafe)\b|debug\.skipKernelTC")
DECL_START = re.compile(r"^(?:@\[[^\]]*\]\s*)?(?:private\s+|protected\s+)?(?:noncomputable\s+)?"
                        r"(theorem|lemma|def|abbrev|instance|structure|inductive|axiom|opaque)\b\s*([^\s(:{\[]*)")
TOP_LEVEL = re.compile(r"^(?:@\[|private\b|protected\b|noncomputable\b|theorem\b|lemma\b|def\b|abbrev\b|instance\b|"
                       r"structure\b|inductive\b|axiom\b|opaque\b|namespace\b|section\b|end\b|open\b|variable\b|#|"
                       r"set_option\b|import\b)")


def strip_comments(src):
    """Lean comments: `--` to end of line, and `/- ... -/` blocks, which NEST (`/-!` and `/--` docstrings are
    blocks too). Strings are not handled: the proof has none, and a string holding `--` would only blank text."""
    out, i, depth, n = [], 0, 0, len(src)
    while i < n:
        if src.startswith("/-", i):
            depth += 1
            i += 2
            continue
        if depth and src.startswith("-/", i):
            depth -= 1
            i += 2
            continue
        if depth:
            out.append("\n" if src[i] == "\n" else " ")
            i += 1
            continue
        if src.startswith("--", i):
            j = src.find("\n", i)
            i = n if j < 0 else j
            continue
        out.append(src[i])
        i += 1
    return "".join(out)


def declarations(code):
    """[(kind, name, text)] for every top-level declaration of comment-free code, text running to the next
    top-level line."""
    lines = code.split("\n")
    starts = [k for k, ln in enumerate(lines) if DECL_START.match(ln)]
    decls = []
    for idx, k in enumerate(starts):
        end = len(lines)
        for j in range(k + 1, len(lines)):
            if TOP_LEVEL.match(lines[j]):
                end = j
                break
        m = DECL_START.match(lines[k])
        decls.append((m.group(1), m.group(2), "\n".join(lines[k:end])))
    return decls


def norm(text):
    return " ".join(text.split())


def fingerprint(text):
    return hashlib.sha256(norm(text).encode()).hexdigest()[:16]


def model_of(code):
    """{"def name": fp, "theorem name": fp}: every def whole, every REQUIRED theorem's statement."""
    pin = {}
    for kind, name, text in declarations(code):
        if kind in ("def", "abbrev"):
            pin["def " + name] = fingerprint(text)
        elif kind in ("theorem", "lemma") and name in REQUIRED:
            cut = text.find(":=")
            pin["theorem " + name] = fingerprint(text if cut < 0 else text[:cut])
    return pin


def static_problems(src, pin):
    """(c)'s presence half, (d) and (e), on the source alone."""
    problems = []
    code = strip_comments(src)
    for m in BANNED.finditer(code):
        line = code.count("\n", 0, m.start()) + 1
        problems.append("TEXT: `%s` outside a comment at ReadPath.lean:%d" % (m.group(0), line))
    names = {name for kind, name, _ in declarations(code) if kind in ("theorem", "lemma")}
    for r in REQUIRED:
        if r not in names:
            problems.append("THEOREMS: required theorem %s is not in the file" % r)
    have = model_of(code)
    for key in sorted(set(pin) | set(have)):
        if key not in have:
            problems.append("MODEL: pinned %s is gone" % key)
        elif key not in pin:
            problems.append("MODEL: %s is new and unpinned (re-take the pin with --pin, on purpose)" % key)
        elif have[key] != pin[key]:
            problems.append("MODEL: %s changed (pin %s, now %s): a changed definition or statement is a changed "
                            "claim; re-review it, then re-take the pin with --pin" % (key, pin[key], have[key]))
    return problems


AXIOM_LINE = re.compile(r"^'([^']+)' depends on axioms: \[(.*)\]\s*$")
NO_AXIOM_LINE = re.compile(r"^'([^']+)' does not depend on any axioms\s*$")


def judge_output(out, rc, expected):
    """(a), (b) and (c)'s output half from one `lake env lean` run: [problem], empty when clean."""
    problems = []
    if rc != 0:
        problems.append("COMPILE: lean exited %d" % rc)
    for ln in out.splitlines():
        if re.search(r"\berror\b", ln) and ":" in ln and not AXIOM_LINE.match(ln):
            problems.append("COMPILE: " + ln.strip())
        if "declaration uses 'sorry'" in ln:
            problems.append("COMPILE: " + ln.strip())
    seen = set()
    for ln in out.splitlines():
        m = AXIOM_LINE.match(ln.strip())
        if m:
            seen.add(m.group(1))
            bad = {a.strip() for a in m.group(2).split(",") if a.strip()} - STANDARD_AXIOMS
            if bad:
                problems.append("AXIOMS: %s depends on %s" % (m.group(1), ", ".join(sorted(bad))))
            continue
        m = NO_AXIOM_LINE.match(ln.strip())
        if m:
            seen.add(m.group(1))
    for name in expected:
        if name not in seen:
            problems.append("THEOREMS: no axioms line for %s (not compiled, or missing)" % name)
    return problems


def lake():
    return shutil.which("lake") or os.path.expanduser("~/.elan/bin/lake")


def skip(reason):
    print("WARNING  lean_proof_check: SKIPPED -- %s" % reason)
    print("KIT-GATE skipped: lean_proof did not run (%s)" % reason)
    return 0


def toolchain_missing():
    want = open(os.path.join(PROOF_DIR, "lean-toolchain")).read().strip()
    elan = shutil.which("elan") or os.path.expanduser("~/.elan/bin/elan")
    if not os.path.exists(lake()) or not os.path.exists(elan):
        return "no Lean toolchain (elan) on this machine; see proofs/antialias/README.md"
    r = subprocess.run([elan, "toolchain", "list"], capture_output=True, text=True)
    if want not in r.stdout:
        return "the pinned toolchain %s is not installed (elan toolchain install %s)" % (want, want)
    return None


def manifest_rev(name):
    import json
    for p in json.load(open(os.path.join(PROOF_DIR, "lake-manifest.json")))["packages"]:
        if p["name"] == name:
            return p["rev"]
    return None


def sync_build_dir():
    os.makedirs(BUILD_DIR, exist_ok=True)
    for f in PROJECT_FILES:
        src, dst = os.path.join(PROOF_DIR, f), os.path.join(BUILD_DIR, f)
        if not os.path.exists(dst) or open(src, "rb").read() != open(dst, "rb").read():
            shutil.copyfile(src, dst)


def mathlib_missing():
    pkg = os.path.join(BUILD_DIR, ".lake", "packages", "mathlib")
    if not os.path.isdir(pkg):
        return "no Mathlib in %s; run python3 tools/lean_proof_check.py --setup" % "$HORDE_LEAN_DIR"
    r = subprocess.run(["git", "-C", pkg, "rev-parse", "HEAD"], capture_output=True, text=True)
    if r.stdout.strip() != manifest_rev("mathlib"):
        return "the build folder's Mathlib is not at the manifest's commit; run --setup"
    return None


def start_lean(src_text, path):
    """Start `lake env lean` on src_text written to path; finish_lean collects it. The proof and the plants run at
    once (the plants are import-free and light), so the plants add little to the gate's wall time."""
    with open(path, "w") as fh:
        fh.write(src_text)
    return subprocess.Popen(["nice", "-n", "10", lake(), "env", "lean", path], cwd=BUILD_DIR,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)


def finish_lean(proc):
    try:
        out, _ = proc.communicate(timeout=TIMEOUT_S)
    except subprocess.TimeoutExpired:
        proc.kill()
        proc.communicate()
        return "error: lean timed out after %d s" % TIMEOUT_S, 124
    return out, proc.returncode


TOOLCHAIN_PLANTS = (
    # (name, source, expected names, must be red)
    ("sorry plant", "theorem plantS : (1 : Nat) = 2 := sorry\n#print axioms plantS\n", ["plantS"], True),
    ("axiom plant", "axiom plantCheat : False\ntheorem plantA : (1 : Nat) = 2 := plantCheat.elim\n"
                    "#print axioms plantA\n", ["plantA"], True),
    ("native_decide plant", "theorem plantN : 2 + 2 = 4 := by native_decide\n#print axioms plantN\n",
     ["plantN"], True),
    ("type-error plant", "theorem plantE : (1 : Nat) = 2 := rfl\n#print axioms plantE\n", ["plantE"], True),
    ("clean control", "theorem plantOK : (2 : Nat) + 2 = 4 := rfl\n#print axioms plantOK\n", ["plantOK"], False),
)


def python_controls(src):
    """[problem] when a pure-Python control reads wrong."""
    bad = []
    if static_problems(src, MODEL_PIN):
        bad.append("control: the real file must read clean before its plants mean anything")
        return bad
    code = strip_comments(src)
    decls = {name: text for kind, name, text in declarations(code) if kind in ("theorem", "lemma")}
    target = decls.get("static_band_limit", "")
    cut = target.find(":=")
    if cut < 0:
        return ["control: cannot find static_band_limit's statement to mutate"]
    weakened = src.replace(target[:cut].rstrip(), target[:cut].rstrip() + " ∧ True", 1)
    if weakened == src or not any(p.startswith("MODEL: theorem static_band_limit")
                                  for p in static_problems(weakened, MODEL_PIN)):
        bad.append("control: a mutated statement of static_band_limit was not caught")
    dropped = re.sub(r"\btheorem warp_slope_ge\b", "theorem warp_slope_ge_renamed", src, count=1)
    if not any("warp_slope_ge is not in the file" in p for p in static_problems(dropped, MODEL_PIN)):
        bad.append("control: a missing required theorem was not caught")
    planted = src.replace(":= by", ":= by\n  sorry\n  ", 1)
    if not any(p.startswith("TEXT: `sorry`") for p in static_problems(planted, MODEL_PIN)):
        bad.append("control: a sorry in code was not caught")
    commented = src + "\n-- a sorry in a comment is prose, not a proof hole\n/- nor is axiom here -/\n"
    if any(p.startswith("TEXT") for p in static_problems(commented, MODEL_PIN)):
        bad.append("control: a sorry inside a comment was read as code")
    fake = "'%s.static_band_limit' depends on axioms: [propext, sorryAx]\n" % NAMESPACE
    if not any(p.startswith("AXIOMS") for p in judge_output(fake, 0, [NAMESPACE + ".static_band_limit"])):
        bad.append("control: an axioms line naming sorryAx was not caught")
    return bad


def model_drift():
    if not os.path.isdir(os.path.join(WAVETABLE_DIR, ".git")) and not os.path.isfile(
            os.path.join(WAVETABLE_DIR, ".git")):
        return "model pin: horde-wavetable %s, not compared (the builder's repo is not on this machine)" % MODEL_COMMIT
    g = ["git", "-C", WAVETABLE_DIR]
    if subprocess.run(g + ["cat-file", "-e", MODEL_COMMIT + "^{commit}"], capture_output=True).returncode:
        return "WARNING  model pin: commit %s is not in the builder's repo" % MODEL_COMMIT
    head = subprocess.run(g + ["rev-parse", "--short", "HEAD"], capture_output=True, text=True).stdout.strip()
    r = subprocess.run(g + ["diff", "--name-only", MODEL_COMMIT, "HEAD", "--"] + list(MODEL_FILES),
                       capture_output=True, text=True)
    changed = [x for x in r.stdout.split() if x]
    if not changed:
        return "model pin: horde-wavetable %s; the modelled files are unchanged at its HEAD %s" % (MODEL_COMMIT, head)
    return ("WARNING  model pin: the modelled C++ changed between %s and the builder's HEAD %s (%s); the proof "
            "describes %s, so re-read its model against the new code (advisory, B753)"
            % (MODEL_COMMIT, head, ", ".join(changed), MODEL_COMMIT))


def main(argv):
    src = open(PROOF, encoding="utf-8").read()
    if "--pin" in argv:
        for k, v in sorted(model_of(strip_comments(src)).items()):
            print('    "%s": "%s",' % (k, v))
        return 0
    if "--setup" in argv:
        sync_build_dir()
        return subprocess.call([lake(), "exe", "cache", "get"], cwd=BUILD_DIR)

    problems = python_controls(src)
    problems += static_problems(src, MODEL_PIN)
    if problems:
        for p in problems:
            print("RED  lean_proof_check: " + p)
        return 1

    why = toolchain_missing()
    if why:
        print(model_drift())
        return skip(why)
    sync_build_dir()
    why = mathlib_missing()
    if why:
        print(model_drift())
        return skip(why)

    work = tempfile.mkdtemp(prefix="lean-proof-")
    try:
        code = strip_comments(src)
        theorems = [n for k, n, _ in declarations(code) if k in ("theorem", "lemma")]
        expected = ["%s.%s" % (NAMESPACE, n) for n in theorems]
        check = src + "\n" + "".join("#print axioms %s\n" % e for e in expected)
        proof = start_lean(check, os.path.join(work, "ReadPathCheck.lean"))
        try:
            for k, (name, text, names, must_red) in enumerate(TOOLCHAIN_PLANTS):
                out, rc = finish_lean(start_lean(text, os.path.join(work, "Plant%d.lean" % k)))
                red = bool(judge_output(out, rc, names))
                if red != must_red:
                    problems.append("control: the %s read %s (expected %s)" % (
                        name, "red" if red else "green", "red" if must_red else "green"))
        finally:
            out, rc = finish_lean(proof)
        problems += judge_output(out, rc, expected)
    finally:
        shutil.rmtree(work, ignore_errors=True)

    print(model_drift())
    if problems:
        for p in problems:
            print("RED  lean_proof_check: " + p)
        return 1
    print("GREEN  lean_proof_check: ReadPath.lean compiles; %d theorems (%d required), every one on propext, "
          "Classical.choice and Quot.sound only; model pinned (%d entries); %d toolchain plants and 6 Python "
          "controls read as expected" % (len(theorems), len(REQUIRED), len(MODEL_PIN), len(TOOLCHAIN_PLANTS)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
