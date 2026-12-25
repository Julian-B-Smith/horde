#!/usr/bin/env python3
"""rt_lint_check -- no construct in engine2/core/ or shared/ that can allocate, lock, block or throw.

WIRED: ./verify fast

The engine-neutral half of the real-time lint (ROADMAP B448 P16, risk row R1), cut out of
tools/h2_rt_lint_check.py so that it outlives h2/ (B761, ADR-437). The one rule list is here;
the h2 check imports it and adds what only h2/ needs (its exempt harness, its frozen waivers).

SCOPE. Two trees, whole, with no exemption: engine2/core/ (the clean-room engine's real-time
sources, B535) and shared/ (B761, what the engines, the rack and the shell all include).
engine2/tests, tools, wasm and data are not on the audio thread and are not scanned.
engine2/core's anchor is "some code file was scanned", because the builder adapts that layout
(engine2/README.md, BD-1); shared/'s anchor is flush_to_zero.h.

WHAT A GREEN HERE IS WORTH: little for engine2/core while it holds only stubs. The scan reads
text, so it judges the real engine only once its sources are in this tree.

WHY A TEXT SCAN beside a RealtimeSanitizer run. The sanitizer judges the calls one build makes
on the scenarios it is given; a growth call on a path no scenario reaches is invisible to it
and plain in the source.

WHAT IS BANNED, on code with comments and string literals removed (so prose about
a rule cannot trip it). Each class is a row of BANS below:
  growth     a growing call on a container: push_back, emplace_back, push_front,
             emplace_front, emplace, insert, resize, reserve, append, assign,
             shrink_to_fit. The scan cannot see the receiver's type, so ANY
             member call by these names is red: a fixed-size container in h2/
             names its methods otherwise, or carries a waiver.
  heap       new, delete (not `= delete`), malloc and its family, make_unique,
             make_shared, alloca.
  owning     a std type that owns heap memory: vector, deque, list, map, set,
             their unordered and multi forms, queue, stack, any, unique_ptr,
             shared_ptr, and their headers.
  string     std::string and its builders (to_string, the string streams),
             <string>, <sstream>.
  lock       std::mutex and friends: every std mutex and lock type,
             condition_variable, call_once, thread, future, promise, semaphore,
             the pthread and os_unfair_lock calls, and their headers.
  blocking   sleep_for, sleep_until, usleep, nanosleep, sleep(), sched_yield,
             this_thread::yield.
  io         iostream and stdio: cout, cerr, clog, the printf and file families,
             <iostream>, <fstream>, <cstdio>, <stdio.h>.
  throw      throw, and <stdexcept>.
  function   std::function, <functional>.

A function-local static whose first use takes a guard lock, and anything libc does inside a
call the text cannot see into, are a sanitizer's to find, not this scan's. A clock or an
unseeded random source is tools/playbook_check.py's.

WAIVERS. Construction-time code may need a banned construct. It carries, ON THE
SAME LINE:

    // RT-LINT-WAIVER: <the reason, in words>

Every waiver in use is printed on every run, with its file, line, construct and
reason. A waiver with no reason is red. A waiver on a line with nothing banned is
red too (stale: the construct left and the excuse stayed).

ONE BOUNDARY RULE (carried from tools/h2_rules_check.py rule 1, the only one of its rules that
is not about h2/ itself): shared/ includes neither src/ nor h2/, because both sides include it.

MUST-FAIL CONTROLS, every run (LIBRARY L0032), through the same scan() as the verdict:
  EACH    every construct the rules know (FORBIDDEN, written out by hand so that a name dropped
          from a pattern turns its own line red), planted in temporary copies of engine2/core
          and of shared/: each line is red, by number, class and construct.
  PLANT2  a `push_back` in a new file under a copy of engine2/core is red at that line; the
          same line under engine2/tests/ is not scanned.
  PLANT3  the same in a copy of shared/flush_to_zero.h; a shared/ without that file is red.
  EMPTY   a tree with no code file is red, for both trees.
  BOUNDARY a planted src/ and h2/ include in a copy of shared/ is red.
  CLASS / WAIVER  look-alike lines read clean; a waived line is listed and not red, a bare or
          reasonless waiver is red.

    tools/rt_lint_check.py
"""
import pathlib
import re
import shutil
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
CODE = {".h", ".hh", ".hpp", ".hxx", ".inc", ".ipp", ".tpp", ".c", ".cc", ".cpp", ".cxx", ".m", ".mm"}
DATA = {".md", ".json", ".txt"}   # anything else in a scanned tree is red: decide whether it is code
SHARED_ANCHOR = "flush_to_zero.h"
WAIVER = re.compile(r"//.*?RT-LINT-WAIVER:(.*)$")

_GROW = r"push_back|emplace_back|push_front|emplace_front|emplace|insert|resize|reserve|append|assign|shrink_to_fit"
_OWN = (r"vector|deque|list|forward_list|map|multimap|set|multiset|unordered_map|unordered_multimap|unordered_set"
        r"|unordered_multiset|queue|priority_queue|stack|any|unique_ptr|shared_ptr|weak_ptr")
_LOCK = (r"mutex|timed_mutex|recursive_mutex|recursive_timed_mutex|shared_mutex|shared_timed_mutex|lock_guard|unique_lock"
         r"|shared_lock|scoped_lock|condition_variable|condition_variable_any|call_once|once_flag|thread|jthread|future"
         r"|shared_future|promise|async|counting_semaphore|binary_semaphore|latch|barrier")


def _inc(names):
    return r"#\s*include\s*[<\"](?:" + names + r")[>\"]"


# (class, why, pattern). Each token is specific enough not to occur by accident:
# `renewal` is not `new`, `insertBlade(` is not `.insert(`.
BANS = [
    ("growth", "a growing call on a container can allocate",
     re.compile(r"(?:\.|->)\s*(?:" + _GROW + r")\s*\(")),
    ("heap", "heap allocation or release",
     re.compile(r"\bnew\b|(?<![=\s])\s*\bdelete\b|^\s*delete\b|\b(?:malloc|calloc|realloc|reallocf|valloc|aligned_alloc|posix_memalign|strdup|alloca)\s*\("
                r"|\bfree\s*\(|\bmake_(?:unique|shared)\b|" + _inc("new|memory"))),
    ("owning", "a std type that owns heap memory",
     re.compile(r"\bstd\s*::\s*(?:" + _OWN + r")\b|" + _inc(_OWN.replace("unique_ptr|shared_ptr|weak_ptr", "memory_resource")))),
    ("string", "std::string and its builders allocate",
     re.compile(r"\bstd\s*::\s*(?:w?string|basic_string|to_w?string|[io]?stringstream|sto(?:i|l|ll|ul|ull|f|d|ld))\b|" + _inc("string|sstream"))),
    ("lock", "a lock, a thread or a wait",
     re.compile(r"\bstd\s*::\s*(?:" + _LOCK + r")\b|\bpthread_\w+\s*\(|\bos_unfair_lock\w*|\bdispatch_\w+\s*\("
                r"|" + _inc("mutex|shared_mutex|condition_variable|thread|future|semaphore|latch|barrier|stop_token|pthread\\.h"))),
    ("blocking", "a blocking call",
     re.compile(r"\bsleep_(?:for|until)\b|\b(?:usleep|nanosleep|sleep|sched_yield)\s*\(|\bthis_thread\s*::\s*yield\b")),
    ("io", "stream or file I/O",
     re.compile(r"\bstd\s*::\s*(?:cout|cerr|clog|cin|endl|[io]?fstream|ostream|istream)\b"
                r"|\b(?:std\s*::\s*)?(?:f|s|sn|vf|vs|vsn|v)?printf\s*\(|\b(?:std\s*::\s*)?(?:fopen|fclose|fread|fwrite|fputs|fputc|fgets|fgetc|fflush|puts|putchar|perror)\s*\("
                r"|" + _inc("iostream|fstream|ostream|istream|iomanip|cstdio|stdio\\.h"))),
    ("throw", "an exception",
     re.compile(r"\bthrow\b|" + _inc("stdexcept"))),
    ("function", "std::function type-erases onto the heap",
     re.compile(r"\bstd\s*::\s*function\b|" + _inc("functional"))),
]

def strip(text):
    """Comments and string/char literals become spaces; newlines stay, so line numbers hold."""
    out, i, n = [], 0, len(text)
    while i < n:
        c, d = text[i], text[i:i + 2]
        if d == "//":
            j = text.find("\n", i)
            j = n if j < 0 else j
            out.append(" " * (j - i))
            i = j
        elif d == "/*":
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append("".join(ch if ch == "\n" else " " for ch in text[i:j]))
            i = j
        elif c in "\"'":
            # a digit separator (1'000) is not a char literal
            if c == "'" and i > 0 and text[i - 1].isalnum() and i + 1 < n and text[i + 1].isalnum():
                out.append(c)
                i += 1
                continue
            j = i + 1
            while j < n and text[j] != c and text[j] != "\n":
                j += 2 if text[j] == "\\" else 1
            j = min(j + 1, n)
            # an #include "path" keeps its text: the include bans read it
            keep = c == '"' and re.match(r"\s*#\s*include\s*$", text[text.rfind("\n", 0, i) + 1:i])
            out.append(text[i:j] if keep else c + " " * (j - i - 2) + (c if j - i >= 2 else ""))
            i = j
        else:
            out.append(c)
            i += 1
    return "".join(out)


def scan(tree, anchor=None, frozen={}, off_path={}, frozen_dirs=()):
    """One tree -> (reds, waivers, nfiles). anchor: a file that must be among those scanned
    (None: any code file). frozen/frozen_dirs/off_path are h2/'s (tools/h2_rt_lint_check.py).
    reds: [(file, line, class, construct, message)]; waivers: [(file, line, class, construct, reason)]."""
    reds, waivers, nfiles, frozen_hit = [], [], 0, set()
    files = sorted(p for p in tree.rglob("*") if p.is_file())
    for path in files:
        rel = path.relative_to(tree).as_posix()
        if rel.startswith(tuple(off_path)):
            continue
        if path.suffix not in CODE:
            if path.suffix not in DATA:
                reds.append((rel, 0, "scope", path.suffix or path.name, "a file kind this scan does not know: decide whether it is code"))
            continue
        nfiles += 1
        raw = path.read_text(encoding="utf-8", errors="replace").split("\n")
        code = strip("\n".join(raw)).split("\n")
        for n, (line, src) in enumerate(zip(code, raw), 1):
            hits = [(cls, why, m.group(0).strip()) for cls, why, rx in BANS for m in [rx.search(line)] if m]
            w = WAIVER.search(src)
            reason = w.group(1).strip() if w else None
            key = (rel, " ".join(line.split()))
            if w and not hits:
                reds.append((rel, n, "waiver", "RT-LINT-WAIVER", "a waiver on a line with nothing banned (stale)"))
            if w and hits and not reason:
                reds.append((rel, n, "waiver", "RT-LINT-WAIVER", "a waiver with no reason"))
            for cls, why, tok in hits:
                if reason:
                    waivers.append((rel, n, cls, tok, reason))
                elif key in frozen and rel.startswith(frozen_dirs):
                    frozen_hit.add(key)
                    waivers.append((rel, n, cls, tok, "FROZEN: " + frozen[key]))
                elif not w:
                    reds.append((rel, n, cls, tok, why))
    if anchor is None:
        if not nfiles:
            reds.append(("", 0, "scope", "absent", "no code file was scanned: the scan is looking at the wrong tree (a scan that saw nothing is not a clean tree)"))
    elif not any(p.relative_to(tree).as_posix() == anchor for p in files):
        reds.append((anchor, 0, "scope", "absent", "the engine's own file was not scanned: the scan is looking at the wrong tree"))
    for key in frozen:
        if not key[0].startswith(frozen_dirs):
            reds.append((key[0], 0, "waiver", "FROZEN", "a FROZEN entry outside the byte-frozen lifted cores"))
        elif key not in frozen_hit and (tree / key[0]).exists():
            reds.append((key[0], 0, "waiver", "FROZEN", f"a FROZEN entry that matches no line (stale): `{key[1]}`"))
    return reds, waivers, nfiles


# Lines that only LOOK banned. Each must read clean.
MUST_PASS = [
    "  // a new voice: push_back would allocate, std::mutex would lock, throw would unwind",
    "  /* v.resize(n); new; malloc(1); std::string */",
    "  const char* why = \"new std::vector<int> via push_back(\";",
    "  Engine(const Engine&) = delete;",
    "  Engine& operator=(const Engine&) =delete;",
    "  double renewal = news + deleted;   int newest = 1'000;",
    "  void insertBlade(int i); void reserveVoice(); bool resized = false;",
    "  void f() { assignVoice(v); appendix(); throwaway = 1; freeSlot(i); sleepy(); }",
    "  double x = std::sin(a) + std::floor(b); std::memset(p, 0, n);",
    "#include <cmath>",
    "#include \"swarm.h\"",
]
def _each(cls, fmt, names):
    return [(cls, fmt.format(n), n) for n in names.split()]


# Every construct the rules know, as (class, a line, the construct it must be named by).
# Written out, NOT derived from the patterns above: a list built from the rules would shrink with them.
_STD_OWNING = ("vector deque list forward_list map multimap set multiset unordered_map unordered_multimap "
               "unordered_set unordered_multiset queue priority_queue stack any unique_ptr shared_ptr weak_ptr")
FORBIDDEN = (
    _each("growth", "  v.{}(x);", "push_back emplace_back push_front emplace_front emplace insert resize reserve append assign shrink_to_fit")
    + [("growth", "  p->resize(n);", "resize")]
    + _each("heap", "  void* p = {}(64);", "malloc calloc realloc reallocf valloc aligned_alloc posix_memalign strdup alloca free")
    + [("heap", "  double* b = new double[n];", "new"), ("heap", "  delete[] b;", "delete"), ("heap", "  if (b) delete b;", "delete")]
    + _each("heap", "  auto p = std::{}<Voice>();", "make_unique make_shared")
    + _each("heap", "#include <{}>", "new memory")
    + _each("owning", "  std::{}<int> x;", _STD_OWNING)
    + _each("owning", "#include <{}>", "vector deque list forward_list map set unordered_map unordered_set queue stack any memory_resource")
    + _each("string", "  std::{} x;", "string wstring basic_string to_string to_wstring stringstream istringstream ostringstream "
                                   "stoi stol stoll stoul stoull stof stod stold")
    + _each("string", "#include <{}>", "string sstream")
    + _each("lock", "  std::{} x;", "mutex timed_mutex recursive_mutex recursive_timed_mutex shared_mutex shared_timed_mutex "
                                 "lock_guard unique_lock shared_lock scoped_lock condition_variable condition_variable_any "
                                 "call_once once_flag thread jthread future shared_future promise async counting_semaphore "
                                 "binary_semaphore latch barrier")
    + _each("lock", "  {}(&m);", "pthread_mutex_lock os_unfair_lock_lock dispatch_sync")
    + _each("lock", "#include <{}>", "mutex shared_mutex condition_variable thread future semaphore latch barrier stop_token pthread.h")
    + _each("blocking", "  {}(d);", "sleep_for sleep_until usleep nanosleep sleep sched_yield")
    + [("blocking", "  std::this_thread::yield();", "yield")]
    + _each("io", "  std::{} x;", "cout cerr clog cin endl fstream ifstream ofstream ostream istream")
    + _each("io", "  {}(f);", "printf fprintf sprintf snprintf vfprintf vsprintf vsnprintf vprintf fopen fclose fread fwrite "
                            "fputs fputc fgets fgetc fflush puts putchar perror")
    + _each("io", "#include <{}>", "iostream fstream ostream istream iomanip cstdio stdio.h")
    + [("throw", "  if (bad) throw 1;", "throw"), ("throw", "#include <stdexcept>", "stdexcept"),
       ("function", "  std::function<void()> cb;", "function"), ("function", "#include <functional>", "functional")]
)
PLANT_STMT = "    scratchPlant.push_back(1.0);\n"
GROWTH_RED = ("growth", ".push_back(", "a growing call on a container can allocate")
SHARED_INCLUDE = re.compile(r'^\s*#\s*include\s*["<]([^">]+)[">]', re.M)


def scan_shared(tree):
    """The shared/ verdict: whole, anchored on the header both sides include."""
    return scan(tree, anchor=SHARED_ANCHOR)


def scan_engine2(core):
    """The engine2 verdict: engine2/core, whole, no named anchor."""
    return scan(core)


def shared_include_fails(files):
    """files: {relpath: text}. -> the shared/ files that include src/ or h2/ (both sides include shared/)."""
    return [f"{rel}: includes {path} (shared/ includes neither src/ nor h2/: both sides include it)"
            for rel, text in files.items() if rel.startswith("shared/")
            for path in SHARED_INCLUDE.findall(text) if re.search(r"(^|/)(src|h2)/", path)]


def read_shared(tree):
    return {"shared/" + p.relative_to(tree).as_posix(): p.read_text(encoding="utf-8", errors="replace")
            for p in sorted(tree.rglob("*")) if p.is_file() and p.suffix in CODE}


def scan_text(text, rel="planted.h"):
    """scan() over one synthetic file, for the controls."""
    with tempfile.TemporaryDirectory() as d:
        p = pathlib.Path(d) / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(text, encoding="utf-8")
        reds, waivers, _ = scan(pathlib.Path(d))
    return reds, waivers


def control_lines():
    """CLASS and WAIVER: what fires and what must not. -> failures."""
    bad = []
    for line in MUST_PASS:
        reds, _ = scan_text(line + "\n")
        if reds:
            bad.append(f"CLASS: the clean line `{line.strip()}` fired as {[(r[2], r[3]) for r in reds]}")
    unplanted = {cls for cls, _, _ in BANS} - {cls for cls, _, _ in FORBIDDEN}
    if unplanted:
        bad.append(f"CLASS: no plant for the class(es) {sorted(unplanted)}")

    grow = "  std::vector<double> table;"
    reds, waivers = scan_text(grow + "   // RT-LINT-WAIVER: built once in the constructor\n")
    if reds or [(w[2], w[4]) for w in waivers] != [("owning", "built once in the constructor")]:
        bad.append(f"WAIVER: a waived line read red {reds} or was not listed {waivers}")
    reds, _ = scan_text(grow + "   // RT-LINT-WAIVER:\n")
    if not any(r[4] == "a waiver with no reason" for r in reds):
        bad.append("WAIVER: a waiver with no reason was accepted")
    reds, _ = scan_text("  double x = 1;   // RT-LINT-WAIVER: nothing here needs one\n")
    if not any("stale" in r[4] for r in reds):
        bad.append("WAIVER: a waiver on a clean line was accepted")
    return bad


def control_trees():
    """EACH, PLANT2, PLANT3, EMPTY and BOUNDARY, on temporary copies of the real trees. -> failures."""
    bad = []
    with tempfile.TemporaryDirectory() as d:
        e2, sh = pathlib.Path(d) / "engine2", pathlib.Path(d) / "shared"
        shutil.copytree(ROOT / "engine2", e2)
        shutil.copytree(ROOT / "shared", sh)
        base_e2, base_sh = scan_engine2(e2 / "core"), scan_shared(sh)
        if base_e2 != scan_engine2(ROOT / "engine2" / "core"):
            bad.append("PLANT2: the unplanted copy of engine2/core does not read the same as the tree")
        if base_sh != scan_shared(ROOT / "shared"):
            bad.append("PLANT3: the unplanted copy of shared/ does not read the same as the tree")

        each = e2 / "core" / "planted_each.h"
        each.write_text("\n".join(line for _, line, _ in FORBIDDEN) + "\n", encoding="utf-8")
        (sh / "planted_each.h").write_text(each.read_text(encoding="utf-8"), encoding="utf-8")
        for label, reds in (("engine2/core", scan_engine2(e2 / "core")[0]), ("shared", scan_shared(sh)[0])):
            for n, (cls, line, tok) in enumerate(FORBIDDEN, 1):
                if not any(r[0] == "planted_each.h" and r[1] == n and r[2] == cls and tok in r[3] for r in reds):
                    bad.append(f"EACH {label} {cls}: `{line.strip()}` did not fire as {tok}")
        each.unlink()
        (sh / "planted_each.h").unlink()

        (e2 / "core" / "planted_rt.h").write_text("#pragma once\ninline void f() {\n" + PLANT_STMT + "}\n", encoding="utf-8")
        new = [r for r in scan_engine2(e2 / "core")[0] if r not in base_e2[0]]
        if new != [("planted_rt.h", 3) + GROWTH_RED]:
            bad.append(f"PLANT2: a push_back planted at engine2/core/planted_rt.h:3 read {new}")
        (e2 / "tests" / "planted_rt.cpp").write_text("void f() {\n" + PLANT_STMT + "}\n", encoding="utf-8")
        if scan_engine2(e2 / "core")[0] != base_e2[0] + new:
            bad.append("PLANT2: a push_back planted under engine2/tests/ changed the engine2/core verdict (the scope leaked)")

        ftz = sh / SHARED_ANCHOR
        text = ftz.read_text(encoding="utf-8")
        at = text.count("\n") + 2
        ftz.write_text(text + "inline void f() {\n" + PLANT_STMT + "}\n", encoding="utf-8")
        new = [r for r in scan_shared(sh)[0] if r not in base_sh[0]]
        if new != [(SHARED_ANCHOR, at) + GROWTH_RED]:
            bad.append(f"PLANT3: a push_back planted at shared/{SHARED_ANCHOR}:{at} read {new}")

        clean = shared_include_fails(read_shared(sh))
        ftz.write_text(text + '#include "../src/swarm_core.h"\n#include <h2/engine/engine.h>\n#include <cstdint>\n', encoding="utf-8")
        got = shared_include_fails(read_shared(sh))
        if len(got) != len(clean) + 2:
            bad.append(f"BOUNDARY: a src/ and an h2/ include planted in shared/{SHARED_ANCHOR} read {got}")

        ftz.rename(sh / "renamed.h")
        if not any(r[0] == SHARED_ANCHOR and r[3] == "absent" for r in scan_shared(sh)[0]):
            bad.append(f"PLANT3: a shared/ without {SHARED_ANCHOR} did not read red (the anchor is dead)")

        for tree, verdict in ((e2 / "core", scan_engine2), (sh, scan_shared)):
            shutil.rmtree(tree)
            if not any(r[3] == "absent" for r in verdict(tree)[0]):
                bad.append(f"EMPTY: a missing {tree.name}/ did not read red (a scan that saw nothing is not a clean tree)")
    return bad


def controls():
    return control_lines() + control_trees()


def report(reds, waivers):
    for rel, n, cls, tok, reason in waivers:
        print(f"WAIVER  {rel}:{n}  [{cls}] {tok}  — {reason}")
    for rel, n, cls, tok, why in reds:
        print(f"FAIL  {rel}:{n}  [{cls}] {tok}  — {why}")


def scan_neutral():
    """Both surviving trees, paths naming the real file. -> (reds, waivers, n engine2, n shared)."""
    r2, w2, n2 = scan_engine2(ROOT / "engine2" / "core")
    r3, w3, n3 = scan_shared(ROOT / "shared")
    reds = [("engine2/core/" + r[0].lstrip("/"),) + r[1:] for r in r2] + [("shared/" + r[0],) + r[1:] for r in r3]
    waivers = [("engine2/core/" + w[0],) + w[1:] for w in w2] + [("shared/" + w[0],) + w[1:] for w in w3]
    return reds, waivers, n2, n3


def main():
    bad = controls()
    if bad:
        for b in bad:
            print("FAIL  control  " + b)
        print("rt_lint_check: RED — a must-fail control did not behave, so the scan below proves nothing")
        return 1
    print(f"PASS  control EACH  {len(FORBIDDEN)} forbidden lines across {len(BANS)} classes fire in copies of engine2/core and shared/")
    print(f"PASS  control PLANT2/PLANT3/EMPTY/BOUNDARY/CLASS/WAIVER  plants are red by line, {len(MUST_PASS)} look-alike lines read clean")
    reds, waivers, n2, n3 = scan_neutral()
    report(reds, waivers)
    includes = shared_include_fails(read_shared(ROOT / "shared"))
    for f in includes:
        print("FAIL  " + f)
    red = reds or includes
    print(f"rt_lint_check: {'RED' if red else 'GREEN'} — {n2} source files under engine2/core/, {n3} under shared/, "
          f"{len(reds)} banned construct(s), {len(includes)} boundary break(s), {len(waivers)} waiver(s) in use")
    return 1 if red else 0


if __name__ == "__main__":
    sys.exit(main())
