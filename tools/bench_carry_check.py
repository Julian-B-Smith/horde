#!/usr/bin/env python3
"""bench_carry_check — every web-bench ruling says what becomes of it in GUI 3 (ADR-436, B762).

WIRED: ./verify fast (wired in the PR that creates it, under ADR-180 §1)

WHY. The web bench (docs/design/demo/) is built FROM the GUI 3 shell, so shell edits reach the bench and
bench edits reach nothing. Before this, a feature the human approved on the bench could be forgotten and
no gate would notice.

THE RECORD. `bench_carry` in docs/design/design-ledger.json, written by the GUI session: one string per
ruling from GUI-78 on, and one per numbered amendment to one ("GUI-78 A12"). An amendment holding several
edits may have lettered keys instead ("GUI-78 A5(a)"), never both, so there is one answer. A string is:
  carried: <path>: <needle>    the needle is in that GUI 3 or design-master file
  carried: GUI-n               the ruling that carried it
  waiting: <id>[, ids], <for what>   B, GB, GN, ADR or GUI, at least one of them a B, GB or GN: a ruling
                               is never DONE, so a wait on rulings alone could never be reported as over
  waiting: the human: <question>
  demo only: <reason>
  not bench: <reason>
EVERY ruling needs one, bench or not. Reading the scope from a label instead would trust the label, and
GUI-89 was labelled "Demo only" while its own text said it carries over.

THE ANCHORS. docs/design/demo/page.py patches gui3.html by exact text and stops the bench's build if an
anchor is gone or doubled. No gate builds the bench, so its anchors are counted here too.

WHAT ONLY REPORTS. A wait on a row that is now DONE: the edit can be carried. Failing would turn the PR
that finishes the row red for a record its author doesn't own.

THE LIMIT. A bench edit no ruling or amendment names is not caught, and a stated fate can be wrong.

  bench_carry_check.py [--root <checkout>]
"""
import ast
import json
import re
import sys
from pathlib import Path

FIRST = 78      # the ruling that started the bench
FLOOR = 42      # clauses on 2026-12-23. Only grows: the log is append-only, so fewer means the pattern broke
CARRY_ROOTS = ("docs/design/gui3.html", "docs/design/gui3/", "docs/design-system/master/")
IDS = r"(?:GUI|ADR|GN|GB|B)-?\d+"


def clauses_of(decisions):
    """Ruling and amendment keys. File order is not number order, so the number is tested, not the place."""
    out, cur = set(), None
    for line in decisions.splitlines():
        if line.startswith("## "):
            m = re.match(r"## (GUI-(\d+)) —", line)
            cur = m.group(1) if m and int(m.group(2)) >= FIRST else None
            if cur:
                out.add(cur)
            continue
        m = re.match(r"### (GUI-(\d+)) A(\d+) —", line)
        if m:
            if int(m.group(2)) >= FIRST:
                out.add(f"{m.group(1)} A{m.group(3)}")
            continue
        m = re.match(r"(?:- )?\*\*A(\d+)\b", line)      # the bold is load-bearing: a plain "A1" is prose
        if m and cur:
            out.add(f"{cur} A{m.group(1)}")
    return out


def known_ids(decisions, roadmap, needs):
    ids = set(re.findall(r"^## ((?:GUI|ADR)-\d+)\b", decisions, re.M))
    ids |= set(re.findall(r"^\|\s*(G?B\d+)\s*\|", roadmap, re.M))
    return ids | set(re.findall(r"^\|\s*(GN-\d+)\s*\|", needs, re.M))


def done_rows(roadmap):
    """Rows whose LAST cell starts with DONE. A `|` inside that cell hides the row, which only shortens the report."""
    out = set()
    for line in roadmap.splitlines():
        m = re.match(r"^\|\s*(G?B\d+)\s*\|", line)
        if m and re.search(r"\|\s*DONE\b[^|]*\|\s*$", line):
            out.add(m.group(1))
    return out


def waits_on(value):
    m = re.match(rf"waiting: ((?:{IDS})(?:(?:, | / | and ){IDS})*)", value)
    return re.findall(IDS, m.group(1)) if m else []


def fate_error(key, v, known, read):
    if not isinstance(v, str):
        return "a fate is one string"
    if re.match(r"(demo only|not bench): \S", v):
        return None
    if v.startswith("carried: "):
        rest = v[len("carried: "):]
        m = re.match(r"(GUI-\d+)\b", rest)
        if m:
            if m.group(1) == key.split(" ")[0]:
                return "carried by itself: name the file and the text in it"
            return None if m.group(1) in known else f"carried by {m.group(1)}, which is no ruling"
        path, sep, needle = rest.partition(": ")
        if not sep or not needle.strip():
            return "carried needs `<path>: <text in it>` or a GUI-n"
        if not path.startswith(CARRY_ROOTS) or ".." in path:
            return f"{path} is not a GUI 3 or design-master file"
        text = read(path)
        if text is None:
            return f"{path} doesn't exist"
        return None if needle in text else f"{needle!r} is not in {path}"
    if v.startswith("waiting: "):
        if re.match(r"waiting: the human: \S", v):
            return None
        ids = waits_on(v)
        if not ids:
            return "waiting needs an id, or `the human: <question>`"
        gone = [i for i in ids if i not in known]
        if gone:
            return f"waits on {', '.join(gone)}, which doesn't exist"
        return None if any(i.startswith(("B", "GB", "GN")) for i in ids) else "waits on rulings alone, which are never DONE: name the row that does the work"
    return "starts with none of carried, waiting, demo only, not bench"


def check(decisions, carry, roadmap, needs, read, anchors, shell):
    errs = []
    clauses = clauses_of(decisions)
    if len(clauses) < FLOOR:
        errs.append(f"only {len(clauses)} clauses found, under the floor of {FLOOR}: the pattern stopped matching")
    if carry is None:
        return errs + ["design-ledger.json has no bench_carry map"]
    known = known_ids(decisions, roadmap, needs)
    lettered = {}
    for k in carry:
        m = re.fullmatch(r"(GUI-\d+(?: A\d+)?)\([a-z]\)", k)
        if m:
            lettered.setdefault(m.group(1), []).append(k)
    for c in sorted(clauses):
        if c not in carry and c not in lettered:
            errs.append(f"{c}: no fate")
        if c in carry and c in lettered:
            errs.append(f"{c}: has a fate and lettered ones, so two answers")
    for k, v in sorted(carry.items()):
        if re.sub(r"\([a-z]\)$", "", k) not in clauses:
            errs.append(f"{k}: a fate for no ruling or amendment")
        e = fate_error(k, v, known, read)
        if e:
            errs.append(f"{k}: {e}")
    if not anchors:
        errs.append("page.py: no patches found")
    for a in anchors:
        n = shell.count(a)
        if n != 1:
            errs.append(f"page.py: {a[:60]!r} appears {n} times in gui3.html (expected once)")
    return errs


def anchors_of(page_py):
    """The first text of each PATCHES pair, read without running the bench's code."""
    for node in ast.parse(page_py).body:
        if isinstance(node, ast.Assign) and any(getattr(t, "id", None) == "PATCHES" for t in node.targets):
            return [ast.literal_eval(pair.elts[0]) for pair in node.value.elts]
    return []


def selftest(decisions, carry, roadmap, needs, read, anchors, shell):
    """Each plant must add a failure the real records don't have; a clean copy must add none."""
    base = (decisions, carry, roadmap, needs, read, anchors, shell)
    real = set(check(*base))
    bad = [] if set(check(decisions, dict(carry), *base[2:])) == real else ["a clean copy changed the result"]
    plain = next((k for k in sorted(carry) if not k.endswith(")")), None)
    if plain is None or not anchors:
        return ["the map holds no plain key, or page.py no patch, so the plants can't run"], 0

    def put(v):
        return (decisions, dict(carry, **{plain: v}), *base[2:])
    plants = {
        "a clause with no fate": (decisions, {k: v for k, v in carry.items() if k != plain}, *base[2:]),
        "a new ruling": (decisions + "\n## GUI-99996 — planted\n", *base[1:]),
        "a new amendment, heading form": (decisions + "\n### GUI-99995 A1 — planted\n", *base[1:]),
        "a new amendment, bold form": (decisions + "\n## GUI-99994 — p\n**A7 (planted).**\n", dict(carry, **{"GUI-99994": "not bench: planted"}), *base[2:]),
        "a new amendment, bullet form": (decisions + "\n## GUI-99993 — p\n- **A7 (planted).**\n", dict(carry, **{"GUI-99993": "not bench: planted"}), *base[2:]),
        "the pattern matching nothing": (decisions.replace("## GUI-", "## GUI "), *base[1:]),
        "a fate for no clause": (decisions, dict(carry, **{"GUI-99999": "demo only: planted"}), *base[2:]),
        "two answers": (decisions, dict(carry, **{plain + "(a)": "demo only: planted"}), *base[2:]),
        "an unknown prefix": put("later: planted"),
        "an empty reason": put("demo only: "),
        "a wait on a row that doesn't exist": put("waiting: B99999, planted"),
        "a wait whose second id doesn't exist": put("waiting: ADR-436, B99999, planted"),
        "a wait on a ruling alone": put("waiting: ADR-436, planted"),
        "a wait on nothing": put("waiting: someday"),
        "a carried text that isn't in the file": put("carried: docs/design/gui3.html: planted-needle-that-is-absent"),
        "carried into the bench itself": put("carried: docs/design/demo/page.py: PATCHES"),
        "carried by itself": put("carried: " + plain.split(" ")[0]),
        "an anchor gone from the shell": (*base[:6], shell.replace(anchors[0], "")),
        "an anchor doubled in the shell": (*base[:6], shell + anchors[0]),
    }
    for name, a in plants.items():
        if not set(check(*a)) - real:
            bad.append(f"plant didn't fire: {name}")
    prose = decisions + "\n## GUI-99992 — p\n- A9 in a list is prose\n"
    if "GUI-99992 A9" in clauses_of(prose):
        bad.append("an unbolded A9 was read as an amendment")
    if done_rows("| B1 | x | DONE · y |\n| B2 | DONE things | OPEN · z |") != {"B1"}:
        bad.append("the DONE reader misreads a planted row")
    return bad, len(plants)


def main():
    a = sys.argv[1:]
    root = Path(a[1]) if len(a) == 2 and a[0] == "--root" else Path(__file__).resolve().parent.parent
    if a and not (len(a) == 2 and a[0] == "--root"):
        print("usage: bench_carry_check.py [--root <checkout>]")
        return 2

    def read(p):
        f = root / p
        return f.read_text(encoding="utf-8") if f.is_file() else None
    decisions, roadmap = read("DECISIONS.md"), read("ROADMAP.md")
    needs, shell = read("docs/design/gui3/ENGINE-NEEDS.md"), read("docs/design/gui3.html")
    carry = json.loads(read("docs/design/design-ledger.json")).get("bench_carry")
    args = (decisions, carry, roadmap, needs, read, anchors_of(read("docs/design/demo/page.py")), shell)
    errs = check(*args)
    bad, plants = [], 0
    if carry is not None:
        bad, plants = selftest(*args)
    for e in errs:
        print(f"bench_carry_check: FAIL {e}")
    for b in bad:
        print(f"bench_carry_check: FAIL selftest: {b}")
    if errs or bad:
        return 1
    done = done_rows(roadmap)
    ready = sorted(f"{k} ({i})" for k, v in carry.items() for i in waits_on(v) if i in done)
    kinds = {p: sum(v.startswith(p) for v in carry.values()) for p in ("carried", "waiting", "demo only", "not bench")}
    print(f"bench_carry_check: ok ({len(clauses_of(decisions))} clauses; " + ", ".join(f"{n} {p}" for p, n in kinds.items())
          + f"; {len(args[5])} bench anchors match; {plants} must-fail plants)"
          + (f"; waits now over: {', '.join(ready)}" if ready else ""))
    return 0


if __name__ == "__main__":
    sys.exit(main())
