#!/usr/bin/env python3
"""golden_pin_check -- every file pinned by content still IS the pinned blob.

WIRED: ./verify fast

WHY. h2_engine_parity_check judges the composed engine against golden files
pinned BY CONTENT (ADR-187 item 3): h2/README.md carries `<path>@<git blob>`.
That check lives in `./verify full`, and ci.yml's sanitize lanes run it.
B407 (#897) edited one meta line in docs/design/scalpel-interface-lab.html, a
pinned golden; the PIN row went red, but ci.yml skips docs/** (paths-ignore), so a
docs-only PR never runs the sanitize lanes that hold the PIN row, and docs.yml runs
only `verify fast`. The break merged unseen and was reverted in #905
(LIBRARY L0073). This check is the cheap half of that PIN row, moved into
`fast`, so a pinned file cannot move without a gate in every lane seeing it.

WHAT IT CHECKS. Every backticked `<path>@<40-hex>` in the pin source
(PIN_SOURCES) against `git hash-object --no-filters <path>` on the working
tree. Red when a pinned file is missing or its blob differs; the message names
the path, the pinned blob and the actual blob.

TWO PIN SOURCES, FOR NOW. h2/README.md is the file the pin logic of
h2_engine_parity_check (its `slurp("h2/README.md")` PIN rows) and of
h2_scalpel_parity_check / h2_rules_check (check_pin) reads.
docs/armor/content-pins.md is the home that stays when h2/ goes (B761): it holds
the README's pins and the source blobs of h2/cores/swarm/lift-ledger.json. If a
check reads pins from another file, add it to PIN_SOURCES in the same PR.

MUST-FAIL CONTROLS (LIBRARY L0032), on in-memory data, every run, never
touching the repo's files: (1) a pin altered by one hex digit reads red, (2) a
missing path reads red, (3) a README holding zero pins fails as BLIND (a
pattern that stops matching must not read as "all pins hold"). A positive
control (an intact pin reads green) keeps the judge from being always-red.
On real files in a temp directory, through the same reader and hasher as the run:
(4) a pinned file with one byte changed reads red, (5) a missing pin list reads
red, (6) a pin list holding zero pins reads red.

--no-filters: the parity stream hashes raw bytes (createHash over the file), so
an autocrlf/eol filter must not be allowed to make this check disagree with it.
"""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PIN_SOURCES = ["h2/README.md", "docs/armor/content-pins.md"]
# Backticked, so prose that merely mentions "@" never reads as a pin; the same
# `<path>@<blob>` shape the parity check's PIN row searches for.
PIN_RE = re.compile(r"`([^`\s@]+)@([0-9a-f]{40})`")
REPIN = "re-pin on purpose (ADR-187 item 3), never by editing the pin to match"


def parse_pins(text):
    """-> [(path, pinned_blob)], first occurrence order, duplicates collapsed."""
    seen, out = set(), []
    for path, blob in PIN_RE.findall(text):
        if (path, blob) not in seen:
            seen.add((path, blob))
            out.append((path, blob))
    return out


def judge(source, text, blob_of):
    """Pure judge for ONE pin source. blob_of(path) -> hex blob, or None when the
    file is missing. -> list of failure strings; an empty pin list is a failure."""
    pins = parse_pins(text)
    if not pins:
        return [f"{source}: holds ZERO `<path>@<blob>` pins; the check is blind, not green "
                f"(did the pin format change?)"]
    fails = []
    for path, pinned in pins:
        actual = blob_of(path)
        if actual is None:
            fails.append(f"{source}: pinned file {path} is MISSING (pinned {pinned}); {REPIN}")
        elif actual != pinned:
            fails.append(f"{source}: {path} pinned {pinned} but the file is now {actual}; {REPIN}")
    return fails


def git_blob(path, root=ROOT):
    """Working-tree blob id, or None if the file is not there."""
    if not (root / path).is_file():
        return None
    r = subprocess.run(["git", "hash-object", "--no-filters", "--", path],
                       cwd=root, capture_output=True, text=True)
    return r.stdout.strip() if r.returncode == 0 and r.stdout.strip() else None


def judge_source(source, root=ROOT):
    """-> (failures, pin count) for one pin list on disk. A missing list is a failure."""
    p = root / source
    if not p.is_file():
        return [f"{source}: pin source is missing"], 0
    text = p.read_text(encoding="utf-8")
    return judge(source, text, lambda path: git_blob(path, root)), len(parse_pins(text))


def disk_selftest():
    with tempfile.TemporaryDirectory() as d:
        root = Path(d)
        (root / "f.bin").write_bytes(b"pinned bytes\n")
        (root / "pins.md").write_text(f"`f.bin@{git_blob('f.bin', root)}`\n", encoding="utf-8")
        if judge_source("pins.md", root) != ([], 1):
            return "positive control: an intact pinned file read red"
        (root / "f.bin").write_bytes(b"pinned byteZ\n")
        if len(judge_source("pins.md", root)[0]) != 1:
            return "control 4: a pinned file with one byte changed did not read red"
        if not judge_source("absent.md", root)[0]:
            return "control 5: a missing pin list did not read red"
        (root / "pins.md").write_text("no pins\n", encoding="utf-8")
        if not judge_source("pins.md", root)[0]:
            return "control 6: a pin list holding zero pins did not read red"
    return None


def selftest():
    good = "a/b.js@" + "1" * 40
    readme = f"prose, then `{good}` and `c/d.html@{'2' * 40}` end"
    blobs = {"a/b.js": "1" * 40, "c/d.html": "2" * 40}
    if judge("synthetic", readme, blobs.get):
        return "positive control: intact pins read red"
    if len(judge("synthetic", readme, {**blobs, "a/b.js": "1" * 39 + "2"}.get)) != 1:
        return "control 1: a pin whose blob differs by one hex digit did not read red"
    if len(judge("synthetic", readme, {"a/b.js": "1" * 40}.get)) != 1:
        return "control 2: a missing path did not read red"
    if not judge("synthetic", "no pins here, only a@b and `x@123`", blobs.get):
        return "control 3: a README holding zero pins passed instead of failing as blind"
    return None


def main():
    err = selftest() or disk_selftest()
    if err:
        print("golden_pin_check: FAILED (the check itself is broken) -- " + err, file=sys.stderr)
        return 1
    fails, n = [], 0
    for src in PIN_SOURCES:
        src_fails, count = judge_source(src)
        fails += src_fails
        n += count
    if fails:
        print(f"golden_pin_check: FAILED -- {len(fails)} pin problem(s):", file=sys.stderr)
        for f in fails:
            print("    " + f, file=sys.stderr)
        return 1
    print(f"golden_pin_check: GREEN ({n} pins in {', '.join(PIN_SOURCES)} match their working-tree blobs; "
          f"must-fail controls fired: one-digit blob, missing path, zero pins, one changed byte, missing pin list)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
