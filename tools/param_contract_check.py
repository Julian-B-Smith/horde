#!/usr/bin/env python3
"""param_contract_check -- every engine parameter keeps the modularity contract: the mod matrix and the morph can use it.

WIRED: ./verify fast

WHY. The human, 2026-12-08: "Part of the modularity contract must be that every new parameter plays well with
the mod matrix and the morph, and that should be enforced automatically and deterministically upon ingest."
A parameter enters the engine as a row of SPEC-ENGINE section 5. Its class column is the morph's input (IF-4),
its PV and rate columns decide whether a route can reach it and how (MS-12, PA-2, PA-4), and its law decides
how v maps to a value for the host, the morph and the matrix alike (IF-11). A row whose cells disagree with
each other does not fail loudly: it silently drops out of the matrix, or blends where it should flip, or
crossfades where it should glide. tools/gen_gui3_controls.py parses those cells but validates only the law,
the class's first letter and the default; this check holds the rest of the contract, on every row, every run.
The ~77 wavetable rows (docs/wavetable/CONTRACT.md §2) enter section 5 by exactly this path.

TRIAGE (docs/standards/TEST-STANDARD.md, ADR-426): normal use x moderate -> BLOCK for the spec rules. A row
outside the contract is a dead or wrong control in ordinary use (a destination the matrix cannot reach, a key
the morph steps). The clean-room legs are REPORT (section 4 item 2: in the clean room a BLOCK is a spec item the
test author writes, never a horde-side gate on their files): they print every difference with its count and
never set the exit code, so a transcription only the test author may fix (ADR-247) cannot halt horde's work.

ONE PARSER. Rows come from tools/gen_gui3_controls.py's read_spec (imported, never re-written); this file only
keeps the two raw cells read_spec folds away (the class qualifier and the PV text), by wrapping make_row while
read_spec runs. PA-8's table is read by tools/patch_check.py's read_pa8. The new readings here are of prose
that no tool read before: PA-4's list, 5.8's reserved sentence, MO-26's switch and level-key lists, and the
clean room's C++ transcription. Each fails red (never green) when its text stops reading as written here.

WHAT EACH TAG GATES (on every section-5 row after the expansion; the clause each rule rests on):
  parse        read_spec itself raised (gen_gui3_controls' own refusals: law, class letter, range, default,
               duplicate key, 5.8's counts; also a log row whose range makes the inverse undefined, and a key
               holding '/', which its key regex cannot read)
  structure    every table line under '## 5.' is a row read_spec read: the `| key |` headers number
               READ_SPEC_TABLES and the other table lines equal read_spec's table-row count. 5.8's counts are
               kept by hand; without this, a new `### 5.9` table, a row after a blank line inside a table, or an
               indented table would reach no rule at all. Only NON_PARAM_TABLES (5.1's law table, 5.7's
               behaviours) are exempt, so any new table in section 5 is red until it is read or named there.
  rate         the rate cell is one of C, A, N, T (5.1 Rate)
  pv-cell      the PV cell is `yes` or `—` (5.1 PV); read_spec reads anything but `yes` as no, so a typo
               would silently drop a destination
  class        the class cell is M, S or D, with only the qualifiers section 5 uses: `, reserved (5.1)`
               (5.1's reserved bullet) and `, advanced` on any class, and D's `(Settings, not a sound parameter)`
               and `, saved with the patch` (5.1 Class; IF-4: the class column is the morph's input)
  step-rate    a rate-T row is stepped (5.1 Rate T "stepped, changed by the rule of PA-5"; PA-5), and a stepped
               row is never rate C or A: C is "ramped" and PA-1's glide is for continuous parameters, A is an
               audio-rate destination and routes never move a stepped row (PA-2, PA-4, MS-12)
  step-pv      a stepped row takes no per-voice modulation (5.1 PV "stepped ones do not"; MS-12 "It may not
               move a stepped row")
  pv           a continuous row has PV yes exactly when it is not reserved (5.1 PV "Every continuous parameter
               does"; MS-12 (a) "every continuous row of the engine's manifest (PV yes, 5.1)" and "may not move
               ... a reserved row"; IF-3: every destination is a host parameter, and a reserved row is not one)
  structural   a Structural row is stepped and rate T (5.1 Class S "flipped by PA-5"; PA-5; MO-5 never glides a
               Structural key; MO-13)
  law-range    a dB row's range starts at −∞ (5.1 law table: "−∞ (silence) at v = 0"; IF-11; SN-4's true off),
               and a `log, off zone` row's range ends above the off zone (5.1 law table, its 0.004 read from it)
  host-range   a host stepped row has at least two options (v steps in 1/(n − 1), IF-11; 5.1 step law) and a
               host continuous row a finite range with lo != hi (5.1's laws map v over [lo, hi] and need two
               ends; none requires them ascending, and make_row reads a default against min..max)
  reserved     a reserved row's one 1.0 value is v = 0: a stepped row has one option, its default; a continuous
               row's range is the single point of its default; and the reserved rows are exactly the ones 5.8
               names (5.1 reserved bullet; 5.8; PA-7; MO-13; RC-9.4)
  keys         no engine key equals a key of the blocks IF-11 appends to the same host table: the morph's (D.2's
               settings and IF-11's own list) and the modulators' (the keys MS-40 names). An exact collision
               is two host parameters under one key. The `morph.` prefix as such is a convention, not gated.
  sources      MO-26's sources agree everywhere they are listed: the source blocks of 5.3 to 5.6, 5.2's on
               switches, 5.2's `mix.<source>` level rows, and MO-26's own switch and level-key lists
  rate-a       the rate-A rows are exactly PA-4's audio-rate destinations (5.1 Rate A; PA-4 "Every other parameter
               is control-rate"; MS-41: the engine path exists only for PA-4's keys)
  pa4-reading  PA-4's text still reads as PA4_READING below (a new or moved name in PA-4 needs a re-read here)
  pa8-names    every backticked name in PA-8's live-when table is a key, a key's last part, a key prefix
               (`env1`), or a named non-row (`ratios`, oscillator state, 5.3), so no condition silently applies
               to nothing (PA-8; 10.1 item 11 tests every manifest row against it)
  transcription-locate  BLOCK: the clean-room tests path exists but is no clone with an origin/main. A mistyped
                      $HORDE_CLEANROOM_TESTS_DIR or a remote not named origin would otherwise switch the legs
                      below off for good on the one machine where they matter; that is horde's own setup to fix.

THE CLEAN-ROOM LEGS (REPORT: printed under their tag with a count, never in the exit code). The clean-room tests
repo is located by $HORDE_CLEANROOM_TESTS_DIR, default ~/Documents/Claude/cleanroom-tests, and read at origin/main
with git show; the label carries origin/main's commit date, so a stale (unfetched) reading shows. Reading it is
ADR-247-safe: horde reads, never writes. When the path does not exist the legs print as a HOLE, never a pass.
  transcription       the test author's hand transcription (engine2/tests/harness/spec_manifest.h, which test 12.1
                      holds the engine to) against THEIR spec copy (cleanroom-tests specs/SPEC-ENGINE.md, read by
                      the same read_spec), keys both ways and class, rate, PV, law, steps, range, default,
                      reserved. A difference is the test author's defect; the lead routes it as a spec item.
  transcription-read  the transcription or the spec copy does not read as this check expects (the file moved, its
                      Row struct or helpers changed, a statement this reader does not know, the copy fails
                      read_spec): the transcription comparison did not run, a HOLE until it is re-read here.
  delivery            horde's section 5 against the clean room's spec copy: delivery lag, not a transcription
                      error (spec changes are delivered to the clean room the same turn; a section-5 ingest
                      shows here until they are).

NOT GATED, printed as NOTE lines every run (a rule no clause states, or one the spec text cannot show): no
stepped Morphable row; no continuous Device row; stepped rows of rate N; ids and id order; RC-9.2's neutral
default of a new row; PA-5's exception list; PA-8's completeness; an engine key's per-voice scope.

MUST-FAIL CONTROLS, every run, on in-memory copies, BLOCK (they test this file, which is horde's): one plant
per rule (a blank rate, a PV of `ye`, an unknown class qualifier, a stepped row of rate C, a continuous row of
rate T, a stepped row with PV yes, a continuous host row with PV —, a reserved row with PV yes, a continuous
Structural row, a dB row without −∞, an off-zone row inside its off zone, a one-option host row, an empty host
range, a reserved row with two options, 5.8 naming another reserved row, an engine key equal to a morph key, a
renamed level key, an A row PA-4 does not list, a PA-4 name with no reading, a PA-8 name that is no row, a new
`### 5.9` table, a row after a blank line inside 5.3's table) and, on a transcription this file emits from
section 5's own rows, a flipped class, a missing key, an unreadable statement and (when the real header is
present) changed helpers; on the delivery comparison, a spec copy that lacks a row and differs in one. Each must
come back with its own tag. The emitted transcription must read back with zero differences, and section 5
compared with itself must show no delivery lag (the must-read-zero controls).

Usage: python3 tools/param_contract_check.py     gate; exit 0 green, 1 red (the REPORT legs never set it)
"""
import hashlib
import math
import os
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import gen_gui3_controls as g3       # after the path insert: the one reader of section 5
from patch_check import read_pa8     # the one reader of PA-8's table

SPEC = ROOT / "specs/SPEC-ENGINE.md"
CLEANROOM = {"env": "HORDE_CLEANROOM_TESTS_DIR", "default": "~/Documents/Claude/cleanroom-tests",
             "ref": "origin/main", "path": "engine2/tests/harness/spec_manifest.h", "spec": "specs/SPEC-ENGINE.md"}
REPORT_TAGS = ("transcription", "transcription-read", "delivery")   # printed with a count, never in the exit code
# read_spec reads 5.2's two key tables (the voice's, ENV 2 to ENV 4's) and one each in 5.3 to 5.6; a second table
# in 5.3 to 5.6 already raises there (its one-table unpacking), so six is read_spec's shape, not a count to tune.
READ_SPEC_TABLES = 6
# Tables in section 5 that hold no parameter rows. Matched on the header line, stripped of indentation.
NON_PARAM_TABLES = ("| law | x(v) | notes |", "| behaviour | value |")
# sha256 prefix of the transcription's `struct Row` through `}  // namespace detail` (cleanroom-tests d176328).
# The reader below re-implements those helpers' defaults (cont() is M with PV, step() is rate T without), so a
# change there must be re-read before this check believes the transcription again.
HELPERS_SHA = "c0fb71ec7e576ec6"

RATES = ("C", "A", "N", "T")
PV_CELLS = ("yes", "—")
# Closed on purpose: the qualifiers section 5 uses today. A new kind (CONTRACT §2.4's `retired`, WT-53's
# spectral-blend class) changes what the morph and the matrix do with a row, so it is red here until the rules
# above say how it behaves; read_spec's first-letter test would let it through as plain M, S or D.
CLASS_RE = re.compile(r"[MSD](?:, reserved \(5\.1\)|, advanced)?|D(?: \(Settings, not a sound parameter\)|, saved with the patch)")
NON_ROWS = {"ratios": "oscillator state, not a host parameter (5.3; MO-13)"}


# ---------------------------------------------------------------- reading section 5 (through gen_gui3_controls)

def read_rows(text):
    """(read_spec's rows, each with its raw class and PV cells kept; read_spec's counts). read_spec folds the class
    to its first letter and PV to `== 'yes'`, which is exactly what hides a typo; the wrapper keeps the cells
    without a second parser."""
    real = g3.make_row

    def keep_cells(c, head, key, *a, **k):
        row = real(c, head, key, *a, **k)
        col = {h: i for i, h in enumerate(head)}
        row["class_cell"], row["pv_cell"] = c[col["class"]], c[col["PV"]]
        return row

    g3.make_row = keep_cells
    try:
        rows, have = g3.read_spec(text)
    finally:
        g3.make_row = real
    for r in rows:   # 5.2's on switches come from its sentence ("gate, class S, rate T"), not from a table row
        r.setdefault("class_cell", r["class"])
        r.setdefault("pv_cell", "—")
    return rows, have


def structure_findings(text, have):
    """Every table line under '## 5.' that read_spec did not read. Counted line by line, so a blank line inside a
    table (which ends read_spec's table) or an indented table (which read_spec's column-0 match skips) still
    counts here; 5.8's hand-kept counts are not consulted."""
    i = text.index("\n## 5. ")
    body = text[i:text.index("\n## 6. ", i)]
    heads, lines, exempt = 0, 0, False
    for ln in body.split("\n"):
        s = ln.strip()
        if not s.startswith("|"):
            exempt = False
            continue
        if s in NON_PARAM_TABLES:
            exempt = True
        if exempt or re.fullmatch(r"\|(?:\s*:?-+:?\s*\|)+", s):
            continue
        if s.startswith("| key |"):
            heads += 1
        else:
            lines += 1
    out = []
    if heads != READ_SPEC_TABLES:
        out.append(f"section 5 has {heads} `| key |` tables; read_spec reads {READ_SPEC_TABLES} (a table it does "
                   "not read reaches no rule: read it in gen_gui3_controls.read_spec, or name it in NON_PARAM_TABLES)")
    if lines != have["table_rows"]:
        out.append(f"section 5 has {lines} table rows; read_spec read {have['table_rows']} (a row after a blank line, "
                   "an indented row or a new table reaches no rule)")
    return out


def step(r):
    return r["law"] == "step"


def sources_of(rows):
    """MO-26's sources as section 5 builds them: the blocks of 5.3 (each oscillator), 5.5 and 5.6, in order."""
    out = []
    for r in rows:
        if r["section"] in ("5.3", "5.5", "5.6") and r["block"] not in out:
            out.append(r["block"])
    return out


# ---------------------------------------------------------------- row-shape rules (one tag each)

def rule_rate(rows, text):
    return [f"`{r['key']}`: rate {r['rate']!r} is none of C, A, N, T" for r in rows if r["rate"] not in RATES]


def rule_pv_cell(rows, text):
    return [f"`{r['key']}`: PV {r['pv_cell']!r} is neither `yes` nor `—`" for r in rows if r["pv_cell"] not in PV_CELLS]


def rule_class(rows, text):
    return [f"`{r['key']}`: class {r['class_cell']!r} is not one of 5.1's classes with a qualifier section 5 uses"
            for r in rows if not CLASS_RE.fullmatch(r["class_cell"])]


def rule_step_rate(rows, text):
    out = [f"`{r['key']}`: rate T on a continuous row (T is stepped, 5.1, PA-5)" for r in rows
           if r["rate"] == "T" and not step(r)]
    return out + [f"`{r['key']}`: a stepped row of rate {r['rate']} (C ramps and A is a destination; neither is "
                  f"stepped, PA-1, PA-2, MS-12)" for r in rows if step(r) and r["rate"] in ("C", "A")]


def rule_step_pv(rows, text):
    return [f"`{r['key']}`: a stepped row with PV yes (5.1, MS-12)" for r in rows if step(r) and r["pv"]]


def rule_pv(rows, text):
    out = []
    for r in rows:
        if not step(r) and r["pv"] == r["reserved"]:
            out.append(f"`{r['key']}`: a continuous {'reserved' if r['reserved'] else 'host'} row with PV "
                       f"{'yes' if r['pv'] else '—'}: " + ("a reserved row is no destination (MS-12, IF-3)"
                                                          if r["reserved"] else "the mod matrix cannot reach it (5.1 PV, MS-12 (a))"))
    return out


def rule_structural(rows, text):
    return [f"`{r['key']}`: class S on a row that is not stepped and rate T (S flips by PA-5; MO-5, MO-13)"
            for r in rows if r["class"] == "S" and not (step(r) and r["rate"] == "T")]


def off_zone(text):
    """The `log, off zone` law's threshold, read from 5.1's law table ('… else 0.004·(hi/0.004)^…')."""
    m = re.search(r"\| `log, off zone` \| .*?else ([\d.]+)·\(hi/", g3.section(text, "5.1 "))
    if not m:
        raise ValueError("5.1's `log, off zone` row no longer states its threshold as this check reads it")
    return float(m.group(1))


def rule_law_range(rows, text):
    out = [f"`{r['key']}`: a dB row whose range {r['range_text']!r} has no −∞ (5.1: v = 0 is silence)"
           for r in rows if r["law"] == "dB" and not r.get("neg_inf")]
    try:
        oz = off_zone(text)
    except ValueError as e:
        return out + [str(e)]
    return out + [f"`{r['key']}`: an off-zone row whose range ends at {r['hi']}, inside the off zone ({oz})"
                  for r in rows if r["law"] == "log, off zone" and not r["hi"] > oz]


def rule_host_range(rows, text):
    out = []
    for r in rows:
        if r["reserved"]:
            continue
        if step(r) and r["n"] < 2:
            out.append(f"`{r['key']}`: a host stepped row with {r['n']} option (v steps in 1/(n − 1), IF-11)")
        if not step(r) and not (math.isfinite(r["lo"]) and math.isfinite(r["hi"]) and r["lo"] != r["hi"]):
            out.append(f"`{r['key']}`: a host continuous row with range {r['lo']}..{r['hi']} (a law needs two ends, 5.1)")
    return out


def reserved_named(text, rows):
    """The reserved keys 5.8 names: '(5.1: the four sources' `pitchMode` and `stream`, `noise.mode` and the
    sampler's four rows)'. 'The sampler's four rows' are the noise's `sample…` rows (SN-13)."""
    m = re.search(r"are reserved \(5\.1: ([^)]*)\)", g3.section(text, "5.8 "))
    if not m:
        raise ValueError("5.8's reserved sentence is gone or reworded: re-read it here")
    inner, keys = m.group(1), set()
    per = re.search(r"the (\w+) sources' `(\w+)` and `(\w+)`", inner)
    if per:
        keys |= {f"{s}.{n}" for s in sources_of(rows) for n in per.group(2, 3)}
        inner = inner.replace(per.group(0), "")
    if "the sampler's four rows" in inner:
        sampler = {r["key"] for r in rows if r["key"].startswith("noise.sample")}
        if len(sampler) != 4:
            raise ValueError(f"5.8 names the sampler's four rows; section 5 has {len(sampler)} `noise.sample…` rows")
        keys |= sampler
        inner = inner.replace("the sampler's four rows", "")
    full = re.findall(r"`(\w+\.\w+)`", inner)
    keys |= set(full)
    rest = re.sub(r"`\w+\.\w+`|,|\band\b|\s", "", inner)
    if rest:
        raise ValueError(f"5.8's reserved sentence holds words this check has no reading for: {rest!r}")
    return keys


def rule_reserved(rows, text):
    out = []
    for r in rows:
        if not r["reserved"]:
            continue
        if step(r) and not (r["n"] == 1 and r["default_index"] == 0):
            out.append(f"`{r['key']}`: a reserved stepped row with {r['n']} options (its one 1.0 value is v = 0)")
        if not step(r) and not (r["lo"] == r["hi"] == r["default_x"]):
            out.append(f"`{r['key']}`: a reserved continuous row whose range is not its default alone")
    try:
        named = reserved_named(text, rows)
    except ValueError as e:
        return out + [str(e)]
    have = {r["key"] for r in rows if r["reserved"]}
    out += [f"`{k}`: reserved in its table, not named by 5.8" for k in sorted(have - named)]
    return out + [f"`{k}`: named reserved by 5.8, not reserved in its table (or no row)" for k in sorted(named - have)]


def clause_keys(text, cid):
    """The dotted backticked names in one clause row (`| IF-11 |`), which is how IF-11 and MS-40 list keys."""
    i = text.index(f"\n| {cid} |") + 1
    return set(re.findall(r"`(\w+\.\w+)`", text[i:text.index("\n", i)]))


def rule_keys(rows, text):
    """An engine key equal to a key of the blocks IF-11 appends to the one host table: the morph's (D.2 and
    IF-11's list) and the modulators' (MS-40's named keys; E.5's host rows are not read here, a NOTE)."""
    other = {"D.2": {r["key"] for r in g3.d2_rows(text)}, "IF-11": clause_keys(text, "IF-11"),
             "MS-40": clause_keys(text, "MS-40")}
    if not other["IF-11"] or not other["MS-40"]:
        raise ValueError("IF-11 or MS-40 no longer lists its keys in backticks: re-read them here")
    return [f"`{r['key']}`: an engine key that is also a key of " + ", ".join(w for w, ks in other.items() if r["key"] in ks)
            + " (one host table, IF-11)" for r in rows if any(r["key"] in ks for ks in other.values())]


def mo26_lists(text):
    """MO-26's backticked switch list and level-key list."""
    i = text.index("| MO-26 |")
    row = text[i:text.index("\n", i)]
    sw = re.search(r"its \*\*switch\*\* \(([^)]*)\)", row)
    lv = re.search(r"the manifest's gain row for it \(([^;)]*); 5\.2\)", row)
    if not (sw and lv):
        raise ValueError("MO-26's switch or level-key list is gone or reworded: re-read it here")
    return set(re.findall(r"`([\w.]+)`", sw.group(1))), set(re.findall(r"`([\w.]+)`", lv.group(1)))


def rule_sources(rows, text):
    src = sources_of(rows)
    want_on, want_mix = {f"{s}.on" for s in src}, {f"mix.{s}" for s in src}
    on = {r["key"] for r in rows if r["section"] == "5.2" and r["key"].endswith(".on")}
    mix = {r["key"] for r in rows if r["section"] == "5.2" and r["key"].startswith("mix.")}
    out = []
    try:
        mo_on, mo_mix = mo26_lists(text)
    except ValueError as e:
        out.append(str(e))
        mo_on, mo_mix = want_on, want_mix
    for what, have, want in (("5.2's on switches", on, want_on), ("5.2's level rows", mix, want_mix),
                             ("MO-26's switches", mo_on, want_on), ("MO-26's level keys", mo_mix, want_mix)):
        if have != want:
            out.append(f"{what} {sorted(have)} disagree with the sources {src} (expected {sorted(want)})")
    return out


# PA-4 names most keys bare and qualifies them in prose. Each entry is a phrase that must appear verbatim in PA-4
# (before its **Forward:** clause) and the blocks its backticked names expand over. A dotted name outside the
# phrases is a full key. Any other backticked name is unread, and that is red: PA-4 changed, so re-read it here.
PA4_READING = (
    ("the oscillator `pitch` and `fine`", lambda rows: [s for s in sources_of(rows) if s.startswith("osc")]),
    ("the sub's `pitch` and `fine`", lambda rows: ["sub"]),
    # goes with the blades (ADR-424): the removal PR deletes this entry with PA-4's phrase
    ("the blades' `cut`, `cutHz`, `fmDepth`, **`position` and `width`** (both blades of both oscillators)",
     lambda rows: sorted({r["block"] for r in rows if r["section"] == "5.4"})),
    ("the noise filter's `cutoff`", lambda rows: ["noise"]),
)


def pa4_keys(text, rows):
    i = text.index("| PA-4 |")
    cell = text[i:text.index("\n", i)]
    cell = cell.split("**Forward:**")[0]
    keys, missing = set(), []
    for phrase, blocks in PA4_READING:
        if phrase not in cell:
            missing.append(phrase)
            continue
        keys |= {f"{b}.{n}" for b in blocks(rows) for n in re.findall(r"`(\w+)`", phrase)}
        cell = cell.replace(phrase, "")
    keys |= set(re.findall(r"`(\w+\.\w+)`", cell))
    unread = re.findall(r"`(\w+)`", cell)
    return keys, missing, unread


def rule_pa4_reading(rows, text):
    _, missing, unread = pa4_keys(text, rows)
    return ([f"PA-4 no longer has the phrase {p!r}" for p in missing]
            + [f"PA-4 names `{n}` outside every phrase this check reads" for n in unread])


def rule_rate_a(rows, text):
    listed, _, _ = pa4_keys(text, rows)
    a = {r["key"] for r in rows if r["rate"] == "A"}
    return ([f"`{k}`: rate A, not in PA-4's list" for k in sorted(a - listed)]
            + [f"`{k}`: in PA-4's list, not a rate-A row" for k in sorted(listed - a)])


def rule_pa8_names(rows, text):
    keys = {r["key"] for r in rows}
    lasts = {k.rsplit(".", 1)[-1] for k in keys}
    prefixes = {k.split(".", 1)[0] for k in keys}
    out = []
    for cell, cond in read_pa8(text)[1]:
        for n in re.findall(r"`([\w.]+)`", cell + " " + cond):
            if n not in keys and n not in lasts and n not in prefixes and n not in NON_ROWS:
                out.append(f"PA-8 row {cell!r} names `{n}`, which is no key, key part or known non-row")
    return out


RULES = (("rate", rule_rate), ("pv-cell", rule_pv_cell), ("class", rule_class), ("step-rate", rule_step_rate),
         ("step-pv", rule_step_pv), ("pv", rule_pv), ("structural", rule_structural), ("law-range", rule_law_range),
         ("host-range", rule_host_range), ("reserved", rule_reserved), ("keys", rule_keys),
         ("sources", rule_sources), ("pa4-reading", rule_pa4_reading), ("rate-a", rule_rate_a),
         ("pa8-names", rule_pa8_names))


def check_spec(text):
    """(rows or None, [(tag, message)]) for every rule on section 5 as `text` states it; no findings is green."""
    try:
        rows, have = read_rows(text)
    except g3.Red as e:
        return None, [("parse", str(e))]
    except (ValueError, KeyError, IndexError, ZeroDivisionError) as e:   # read_spec's own unguarded arithmetic
        return None, [("parse", f"read_spec raised {type(e).__name__}: {e}")]
    try:
        out = [("structure", m) for m in structure_findings(text, have)]
    except ValueError as e:                  # '## 5.' or '## 6.' is gone: the scan would read nothing
        out = [("structure", f"section 5's bounds no longer read as '## 5. ' .. '## 6. ': {e}")]
    for tag, rule in RULES:
        try:
            out += [(tag, m) for m in rule(rows, text)]
        except (g3.Red, ValueError, KeyError, IndexError) as e:   # a reading of prose that no longer holds is red, never skipped
            out.append((tag, f"{type(e).__name__}: {e}"))
    return rows, out


# ---------------------------------------------------------------- the clean room's transcription

class ReadError(Exception):
    pass


LAW_ENUM = {"Law::Lin": "lin", "Law::Log": "log", "Law::Pow": "pow", "Law::LinWraps": "lin, wraps",
            "Law::LogOffZone": "log, off zone", "Law::Db": "dB", "Law::Step": "step"}
NAMES = dict(LAW_ENUM, M="M", S="S", D="D", C="C", A="A", N="N", T="T", true=True, false=False)


def tr_row(key, lo, hi, d, law, cls, rate, pv, steps, reserved=False):
    return {"key": key, "lo": lo, "hi": hi, "def": d, "law": law, "cls": cls, "rate": rate, "pv": pv,
            "steps": steps, "reserved": reserved}


def h_cont(k, lo, hi, d, law, rate):
    return tr_row(k, lo, hi, d, law, "M", rate, True, 0)


def h_step(k, n, d, cls, lo=0, hi=-1):
    if hi < lo:
        hi = n - 1
    return tr_row(k, lo, hi, d, "step", cls, "T", False, n)


def h_reserved_step(k):
    return dict(h_step(k, 1, 0, "S"), reserved=True)


def h_reserved_cont(k):
    return tr_row(k, 0, 0, 0, "lin", "M", "C", False, 0, True)


HELPERS = {"cont": (h_cont, 6, 6), "step": (h_step, 4, 6), "reserved_step": (h_reserved_step, 1, 1),
           "reserved_cont": (h_reserved_cont, 1, 1)}
TOKEN = re.compile(r'\s*(?:(?P<num>\d+\.\d*(?:[eE][-+]?\d+)?|\d+(?:[eE][-+]?\d+)?)|(?P<str>"[^"\\]*")'
                   r'|(?P<id>[A-Za-z_]\w*(?:::[A-Za-z_]\w*)*)|(?P<op>==|\?|:|\(|\)|,|\+|-))')


def evaluate(src, env):
    """One C++ expression of the transcription's dialect: numbers, strings and +, unary -, ==, ?:, names,
    std::to_string and the four helpers. Anything else raises ReadError (never a guess)."""
    toks, pos = [], 0
    while pos < len(src.rstrip()):
        m = TOKEN.match(src, pos)
        if not m or m.end() == pos:
            raise ReadError(f"cannot read {src[pos:]!r}")
        kind = m.lastgroup
        toks.append((kind, m.group(kind)))
        pos = m.end()
    toks.append(("end", ""))
    i = [0]

    def peek():
        return toks[i[0]][1]

    def take(want=None):
        kind, val = toks[i[0]]
        if want is not None and val != want:
            raise ReadError(f"expected {want!r}, read {val!r} in {src!r}")
        i[0] += 1
        return kind, val

    def expr():
        c = eq()
        if peek() == "?":
            take("?")
            a = expr()
            take(":")
            b = expr()
            return a if c else b
        return c

    def eq():
        a = add()
        if peek() == "==":
            take("==")
            return a == add()
        return a

    def add():
        v = unary()
        while peek() in ("+", "-"):
            op = take()[1]
            w = unary()
            if isinstance(v, str) != isinstance(w, str) or (op == "-" and isinstance(v, str)):
                raise ReadError(f"mixed string arithmetic in {src!r}")
            v = v + w if op == "+" else v - w
        return v

    def unary():
        if peek() == "-":
            take("-")
            return -unary()
        return primary()

    def primary():
        kind, val = take()
        if kind == "num":
            return float(val) if any(ch in val for ch in ".eE") else int(val)
        if kind == "str":
            return val[1:-1]
        if val == "(":
            v = expr()
            take(")")
            return v
        if kind != "id":
            raise ReadError(f"unexpected {val!r} in {src!r}")
        if peek() == "(":
            take("(")
            args = []
            while peek() != ")":
                args.append(expr())
                if peek() == ",":
                    take(",")
            take(")")
            if val == "std::to_string" and len(args) == 1 and isinstance(args[0], int):
                return str(args[0])
            if val not in HELPERS:
                raise ReadError(f"unknown call {val}() in {src!r}")
            fn, lo, hi = HELPERS[val]
            if not lo <= len(args) <= hi:
                raise ReadError(f"{val}() with {len(args)} arguments in {src!r}")
            return fn(*args)
        if val in env:
            return env[val]
        if val in NAMES:
            return NAMES[val]
        raise ReadError(f"unknown name {val!r} in {src!r}")

    v = expr()
    if peek() != "":
        raise ReadError(f"trailing {peek()!r} in {src!r}")
    return v


STMTS = (
    ("skip", re.compile(r"(?:using namespace detail;|std::vector<Row> r;)")),
    ("for", re.compile(r"for \(int (\w+) = (.+?); (\w+) <= (.+?); \+\+(\w+)\) \{")),
    ("if", re.compile(r"if \((.+)\) \{")),
    ("close", re.compile(r"\}")),
    ("let", re.compile(r"(?:const std::string|const bool|constexpr double) (\w+) = (.+);")),
    ("push", re.compile(r"r\.push_back\((.+)\);")),
    ("return", re.compile(r"return r;")),
)


def strip_comment(line):
    out, quoted = [], False
    for j, ch in enumerate(line):
        if ch == '"':
            quoted = not quoted
        if not quoted and line.startswith("//", j):
            break
        out.append(ch)
    return "".join(out).strip()


def read_transcription(header, check_helpers=True):
    """The rows expected_manifest() returns, by reading its body statement by statement."""
    if check_helpers:
        try:
            i, j = header.index("struct Row {"), header.index("}  // namespace detail") + len("}  // namespace detail")
        except ValueError:
            raise ReadError("its `struct Row` or `namespace detail` block is gone")
        sha = hashlib.sha256(header[i:j].encode("utf-8")).hexdigest()[:16]
        if sha != HELPERS_SHA:
            raise ReadError(f"its Row struct or helpers changed (sha {sha}, read against {HELPERS_SHA}): re-read them, "
                            "then update h_cont/h_step/h_reserved_* and HELPERS_SHA")
    start = header.find("inline std::vector<Row> expected_manifest() {")
    if start < 0:
        raise ReadError("expected_manifest() is gone")
    root, stack = [], []
    cur = root
    for raw in header[start:].split("\n")[1:]:
        line = strip_comment(raw)
        if not line:
            continue
        for kind, rx in STMTS:
            m = rx.fullmatch(line)
            if m:
                break
        else:
            raise ReadError(f"a statement this reader cannot read: {line!r}")
        if kind == "skip":
            continue
        if kind in ("for", "if"):
            if kind == "for" and not (m.group(1) == m.group(3) == m.group(5)):
                raise ReadError(f"a loop this reader cannot read: {line!r}")
            node = (kind, m.groups(), [])
            cur.append(node)
            stack.append(cur)
            cur = node[2]
        elif kind == "close":
            if not stack:
                break                       # the function's own closing brace
            cur = stack.pop()
        elif kind == "return":
            if stack:
                raise ReadError("`return r;` inside a block")
            cur.append(("return", (), []))
        else:
            cur.append((kind, m.groups(), []))
    rows = []

    def run(nodes, env):
        env = dict(env)
        for kind, gr, body in nodes:
            if kind == "let":
                env[gr[0]] = evaluate(gr[1], env)
            elif kind == "push":
                row = evaluate(gr[0], env)
                if not isinstance(row, dict):
                    raise ReadError(f"push_back of a non-row: {gr[0]!r}")
                rows.append(row)
            elif kind == "if":
                if evaluate(gr[0], env):
                    run(body, env)
            elif kind == "for":
                lo, hi = evaluate(gr[1], env), evaluate(gr[3], env)
                if not (isinstance(lo, int) and isinstance(hi, int) and hi - lo < 64):
                    raise ReadError(f"a loop bound this reader will not run: {gr}")
                for v in range(lo, hi + 1):
                    run(body, dict(env, **{gr[0]: v}))
            elif kind == "return":
                return

    run(root, {})
    return rows


def spec_lohi(r):
    """A stepped row's lo/hi in the transcription's units (its header): the first and last option numbers when the
    options are consecutive integers, else 0 and n − 1; a huge integer range (seed) keeps its own lo and hi."""
    if r["options"] is None:
        return r["lo"], r["hi"]
    nums = [g3.num(o) if g3.is_num(o) else None for o in r["options"]]
    if None not in nums and all(b - a == 1 for a, b in zip(nums, nums[1:])):
        return nums[0], nums[-1]
    return 0, r["n"] - 1


def as_transcribed(r):
    """A section-5 row in the transcription's fields."""
    if step(r):
        lo, hi = spec_lohi(r)
        return tr_row(r["key"], lo, hi, r["default_index"], "step", r["class"], r["rate"], r["pv"], r["n"], r["reserved"])
    return tr_row(r["key"], r["lo"], r["hi"], r["default_x"], r["law"], r["class"], r["rate"], r["pv"], 0, r["reserved"])


FIELDS = ("cls", "rate", "pv", "law", "steps", "lo", "hi", "def", "reserved")


def compare(spec_rows, tr_rows, a="spec", b="transcription"):
    """Every difference between section-5 rows (read_spec's) and rows in the transcription's fields, keys both
    ways then field by field. `a` and `b` name the two sides in the messages."""
    want = {r["key"]: as_transcribed(r) for r in spec_rows}
    have = {}
    out = []
    for r in tr_rows:
        if r["key"] in have:
            out.append(f"`{r['key']}`: twice in the {b}")
        have[r["key"]] = r
    out += [f"`{k}`: in the {a}, missing from the {b}" for k in want if k not in have]
    out += [f"`{k}`: in the {b}, not in the {a}" for k in have if k not in want]
    for k, w in want.items():
        if k in have:
            diffs = [f"{f} {a} {w[f]!r}, {b} {have[k][f]!r}" for f in FIELDS if w[f] != have[k][f]]
            if diffs:
                out.append(f"`{k}`: " + "; ".join(diffs))
    return out


def emit_transcription(spec_rows):
    """Section 5's rows written in the transcription's dialect, flat. It is the must-read-zero control's input and
    the plants' base, so the transcription leg's controls run even where the clean room is absent. A row the
    dialect's helpers cannot express (a stepped row not of rate T, a continuous row not M) raises ReadError."""
    lines = ["inline std::vector<Row> expected_manifest() {", "  using namespace detail;", "  std::vector<Row> r;"]
    rev = {v: k for k, v in LAW_ENUM.items()}
    for r in spec_rows:
        t = as_transcribed(r)
        q = '"' + r["key"] + '"'
        if t["reserved"] and step(r):
            call = f"reserved_step({q})"
        elif t["reserved"]:
            call = f"reserved_cont({q})"
        elif step(r):
            call = f"step({q}, {t['steps']}, {t['def']}, {t['cls']}, {t['lo']!r}, {t['hi']!r})"
        else:
            call = f"cont({q}, {t['lo']!r}, {t['hi']!r}, {t['def']!r}, {rev[t['law']]}, {t['rate']})"
        if not all(math.isfinite(t[f]) for f in ("lo", "hi", "def")):
            raise ReadError(f"`{r['key']}`: a value the transcription's dialect cannot write")
        if evaluate(call, {}) != t:
            raise ReadError(f"`{r['key']}`: the transcription's helpers cannot express this row "
                            f"(class {t['cls']}, rate {t['rate']}, PV {t['pv']}, law {t['law']})")
        lines.append(f"  r.push_back({call});")
    return "\n".join(lines + ["  return r;", "}"]) + "\n"


class LocateError(Exception):
    pass


def git(tree, *args):
    return subprocess.run(["git", "-C", tree, *args], capture_output=True, text=True)


def cleanroom_tree():
    env = os.environ.get(CLEANROOM["env"])
    return os.path.abspath(os.path.expanduser(env if env else CLEANROOM["default"])), env


def cleanroom():
    """The clean-room tests repo at origin/main: {"label", "header", "spec"} with None for a file it cannot show,
    or None when the path does not exist (a HOLE). A path that exists but is no clone with an origin/main raises
    LocateError: that is horde's setup, and reading it as absent would switch the legs off silently."""
    tree, env = cleanroom_tree()
    if not os.path.exists(tree):
        return None
    rev = git(tree, "log", "-1", "--format=%h %cs", CLEANROOM["ref"])
    if rev.returncode != 0:
        how = f"${CLEANROOM['env']}" if env else "the default path"
        raise LocateError(f"{tree} ({how}) exists but has no {CLEANROOM['ref']}: not a clone of the clean-room "
                          f"tests repo, or its remote is not named origin; fix the path or the clone")
    sha, date = rev.stdout.split()
    got = {"label": f"cleanroom-tests {CLEANROOM['ref']} {sha} ({date}; fetch for a current reading)"}
    for what in ("path", "spec"):
        show = git(tree, "show", f"{CLEANROOM['ref']}:{CLEANROOM[what]}")
        got["header" if what == "path" else "spec"] = show.stdout if show.returncode == 0 else None
    return got


def transcription_findings(spec_rows, header, check_helpers=True):
    """The transcription against `spec_rows`, which in a run are the clean room's own spec copy's rows."""
    try:
        tr = read_transcription(header, check_helpers)
    except ReadError as e:
        return [("transcription-read", str(e))]
    return [("transcription", m) for m in compare(spec_rows, tr, "spec copy", "transcription")]


def delivery_findings(horde_rows, copy_rows):
    """horde's section 5 against the clean room's spec copy: what has not been delivered yet."""
    return [("delivery", m) for m in compare(horde_rows, [as_transcribed(r) for r in copy_rows],
                                             "horde spec", "clean room's spec copy")]


def cleanroom_legs(cr, horde_rows):
    """(the REPORT legs' findings, {leg: ran}) read from the clean room as `cr` (from cleanroom())."""
    ran = {"transcription": False, "delivery": False}
    if cr["spec"] is None:
        return [("transcription-read", f"{CLEANROOM['spec']} is not at {CLEANROOM['ref']}: re-point this check")], ran
    try:
        copy_rows, _ = read_rows(cr["spec"])
    except (g3.Red, ValueError, KeyError, IndexError, ZeroDivisionError) as e:
        return [("transcription-read", f"the clean room's spec copy does not pass read_spec "
                                       f"({type(e).__name__}: {e}); neither comparison ran")], ran
    out = []
    if horde_rows is not None:
        out, ran["delivery"] = delivery_findings(horde_rows, copy_rows), True
    if cr["header"] is None:
        return out + [("transcription-read", f"{CLEANROOM['path']} is not at {CLEANROOM['ref']}: the transcription "
                                             "moved; re-point this check")], ran
    tr = transcription_findings(copy_rows, cr["header"])
    ran["transcription"] = not any(t == "transcription-read" for t, _ in tr)
    return out + tr, ran


# ---------------------------------------------------------------- must-fail controls

def edit_cell(text, key, col, new, within=None):
    """`text` with one cell of the table row whose key cell is `key` set to `new` (in section `within` if given)."""
    base = text.index("\n### " + within) if within else 0
    i = text.index(f"\n| `{key}` |", base) + 1
    j = text.index("\n", i)
    h = text.rindex("\n| key |", 0, i) + 1
    head = g3.cells(text[h:text.index("\n", h)])
    c = g3.cells(text[i:j])
    c[next(n for n, h in enumerate(head) if h.startswith(col))] = new   # 5.4's is "default (blade 1 / blade 2)"
    return text[:i] + "| " + " | ".join(c) + " |" + text[j:]


def controls(text, rows, real_header):
    """Each planted fault must come back red with its own tag; a plant that stays green is a blind rule."""
    out = []

    def plant(name, tag, mutate, need=None):
        try:
            sp = mutate(text)
        except ValueError as e:                      # an anchor is gone: the plant would test nothing
            out.append(f"{name}: its anchor is gone from the spec ({e})")
            return
        if sp == text:
            out.append(f"{name}: changed nothing (vacuous)")
            return
        got = check_spec(sp)[1]
        if not any(t == tag and (need is None or need in m) for t, m in got):
            out.append(f"{name}: expected [{tag}], got {sorted({t for t, _ in got}) or 'GREEN'}")

    def rep(old, new):
        def f(t):
            if old not in t:
                raise ValueError(f"no {old!r}")
            return t.replace(old, new, 1)
        return f

    plant("a row with a blank rate", "rate", lambda t: edit_cell(t, "voice.gravity", "rate", ""))
    plant("a PV of `ye`", "pv-cell", lambda t: edit_cell(t, "voice.gravity", "PV", "ye"))
    plant("an unknown class qualifier", "class", lambda t: edit_cell(t, "voice.gravity", "class", "M, retired"))
    plant("a stepped row of rate C", "step-rate", lambda t: edit_cell(t, "quality", "rate", "C"))   # D: no S rule co-fires
    plant("a continuous row of rate T", "step-rate", lambda t: edit_cell(t, "voice.gravity", "rate", "T"))
    plant("a stepped row with PV yes", "step-pv", lambda t: edit_cell(t, "voice.mode", "PV", "yes"))
    plant("a continuous host row with PV —", "pv", lambda t: edit_cell(t, "voice.gravity", "PV", "—"), "voice.gravity")
    plant("a reserved continuous row with PV yes", "pv",
          lambda t: edit_cell(t, "sampleStart", "PV", "yes", "5.6 "), "noise.sampleStart")
    plant("a continuous Structural row", "structural", lambda t: edit_cell(t, "voice.gravity", "class", "S"))
    plant("a dB row without −∞", "law-range", lambda t: edit_cell(t, "mix.osc1", "range", "−60..+6"))
    # ADR-424 removes 5.4's 136 blade rows before the first release, and with them the spec's only `log, off zone`
    # rows (this plant's anchor) and PA4_READING's blade phrase. That removal PR re-reads this check: retire the
    # off-zone plant and the law-range off-zone half (or move them to a remaining off-zone row) and PA4_READING.
    plant("an off-zone row inside its off zone", "law-range",
          lambda t: edit_cell(edit_cell(t, "width", "range", "0..0.003", "5.4 "), "width", "default", "0 / 0", "5.4 "))
    plant("a host stepped row with one option", "host-range",
          lambda t: edit_cell(t, "voice.mode", "range", "poly"))
    plant("a host continuous row with an empty range", "host-range",
          lambda t: edit_cell(t, "voice.gravity", "range", "0..0"))
    plant("a reserved row with a second option", "reserved",
          lambda t: edit_cell(t, "pitchMode", "range", "normal, ratio", "5.5 "), "sub.pitchMode")
    plant("5.8 naming another reserved row", "reserved",
          rep("`noise.mode` and the sampler's four rows", "`noise.type` and the sampler's four rows"), "noise.type")
    plant("an engine key equal to a morph key", "keys", rep("| `voice.gravity` |", "| `morph.glide` |"), "morph.glide")
    plant("a renamed source level key", "sources", rep("| `mix.noise` |", "| `mix.noyz` |"))
    plant("an A row PA-4 does not list", "rate-a", lambda t: edit_cell(t, "voice.gravity", "rate", "A"), "voice.gravity")
    plant("a PA-4 name with no reading", "pa4-reading",
          rep("the oscillator `pitch` and `fine`", "the oscillator `pitch`, `glide` and `fine`"), "glide")
    plant("a PA-8 name that is no row", "pa8-names",
          rep("| `priority` | `sub.voiceMode` is mono |", "| `priorty` | `sub.voiceMode` is mono |"), "priorty")
    bad_row = "| `bogus` | Bogus | | 0..1 | 0 | lin | M, retired | Q | maybe | nothing |"
    plant("a new `### 5.9` table", "structure",
          rep("\n### 5.8 ", "\n### 5.9 Retired\n\n| key | label | unit | range | default | law | class | rate | PV | "
                            "what it does |\n|---|---|---|---|---|---|---|---|---|---|\n" + bad_row + "\n\n### 5.8 "))

    def after_blank_in_53(t):
        i = t.index("\n### 5.3 ")
        j = t.index("\n### 5.4 ", i)
        k = t.rindex("\n| `", i, j)              # the last row of 5.3's table
        k = t.index("\n", k + 1)
        return t[:k] + "\n\n" + bad_row + t[k:]
    plant("a row after a blank line inside 5.3's table", "structure", after_blank_in_53)
    n_spec = 22

    # The transcription leg: a faithful copy emitted from section 5 must read back with zero differences.
    try:
        emitted = emit_transcription(rows)
    except ReadError as e:
        return out + [f"the emitted transcription: {e}"], n_spec
    zero = transcription_findings(rows, emitted, check_helpers=False)
    if zero:
        out.append(f"the emitted transcription read back with {len(zero)} differences (must read zero): {zero[0][1]}")

    def tplant(name, tag, old, new, need=None, header=emitted, helpers=False):
        if old not in header:
            out.append(f"{name}: its anchor {old!r} is gone (vacuous)")
            return
        got = transcription_findings(rows, header.replace(old, new, 1), helpers)
        if not any(t == tag and (need is None or need in m) for t, m in got):
            out.append(f"{name}: expected [{tag}], got {sorted({t for t, _ in got}) or 'GREEN'}")

    tplant("a transcription row with a flipped class", "transcription",
           'step("voice.mode", 3, 0, S,', 'step("voice.mode", 3, 0, D,', "voice.mode")
    tplant("a transcription missing a key", "transcription", '  r.push_back(step("quality", ', '  // (', "quality")
    tplant("a transcription statement this reader cannot read", "transcription-read",
           "  return r;", "  r.insert(r.begin(), r.back());\n  return r;")
    n_tr = 4
    if real_header is not None:
        tplant("changed transcription helpers", "transcription-read", "rate, true, 0}", "rate, false, 0}",
               header=real_header, helpers=True)
        n_tr += 1

    # The delivery leg: section 5 against itself reads zero; a copy lacking one row and differing in another
    # shows both. (The copy's rows are read_spec rows, so the plant edits them, not text.)
    if delivery_findings(rows, rows):
        out.append("section 5 compared with itself shows delivery lag (must read zero)")
    lag = [dict(r, rate="C") if r["key"] == "noise.cutoff" else r for r in rows if r["key"] != "quality"]
    got = [m for _, m in delivery_findings(rows, lag)]
    if not (any("`quality`" in m for m in got) and any("`noise.cutoff`" in m and "rate" in m for m in got)):
        out.append(f"a spec copy lacking `quality` and with `noise.cutoff` at rate C: expected [delivery] on both, got {got}")
    n_tr += 2
    return out, n_spec + n_tr


# ---------------------------------------------------------------- the run

NOTES = (
    "no stepped Morphable row: implied by MO-9 and MO-13's quote, stated only for modulator settings (PM-6); "
    "not gated until the human rules it ({stepped_m} such rows today)",
    "no continuous Device row: no clause forbids one (D.2's morph settings are continuous D); not gated "
    "({cont_d} such rows today)",
    "stepped rows of rate N: PA-5 ('Keys of rate N take effect at the next voice start') leaves them open; "
    "rate C and A are refused, N is allowed ({step_n} such rows today)",
    "ids and id order (5.1, 5.8, RC-9.1): section 5 carries no ids and horde-2's param_id_lock section is a stub",
    "RC-9.2's neutral default of a new row, PA-5's exception list, PA-8's completeness and an engine key's "
    "per-voice scope: not visible in the spec's text",
)


def main():
    text = SPEC.read_text(encoding="utf-8")
    rows, found = check_spec(text)
    cr, report, ran = None, [], {}
    try:
        cr = cleanroom()
    except LocateError as e:
        found.append(("transcription-locate", str(e)))
    if cr is not None:
        report, ran = cleanroom_legs(cr, rows)
    bad, n_controls = (controls(text, rows, cr["header"] if cr else None) if rows is not None
                       else (["section 5 did not parse"], 0))

    if rows is not None:
        counts = {"stepped_m": sum(1 for r in rows if step(r) and r["class"] == "M"),
                  "cont_d": sum(1 for r in rows if not step(r) and r["class"] == "D"),
                  "step_n": sum(1 for r in rows if step(r) and r["rate"] == "N")}
        for n in NOTES:
            print("param_contract_check: NOTE " + n.format(**counts))

    # The REPORT legs: every reading with its count, on stdout, never in the exit code.
    if cr is None and not any(t == "transcription-locate" for t, _ in found):
        legs = (f"clean-room legs HOLE: no path {cleanroom_tree()[0]} (set ${CLEANROOM['env']}); nothing was "
                "compared, this is NOT a pass")
    elif cr is None:
        legs = "clean-room legs HOLE: the path did not read (see [transcription-locate]); NOT a pass"
    else:
        for tag, msg in report:
            print(f"param_contract_check: REPORT [{tag}] {msg}")
        n = {t: sum(1 for x, _ in report if x == t) for t in REPORT_TAGS}
        hole = "HOLE, did not run (see [transcription-read]), NOT a pass"
        tr = (f"{n['transcription']} differences from the clean room's spec copy (bad: any; the test author's to fix)"
              if ran["transcription"] else hole)
        dl = (f"{n['delivery']} rows differ from the clean room's spec copy (bad: any left after a delivery turn)"
              if ran["delivery"] else hole)
        legs = f"{cr['label']}: REPORT transcription {tr}; REPORT delivery {dl}"
    print(f"param_contract_check: {legs}")
    sys.stdout.flush()                       # the NOTE and REPORT lines first, then the findings on stderr

    for tag, msg in found:
        print(f"param_contract_check: [{tag}] {msg}", file=sys.stderr)
    if bad:
        print("param_contract_check: RED, a must-fail control did not fail:\n  " + "\n  ".join(bad), file=sys.stderr)
    tags = sorted({t for t, _ in found})
    if found or bad:
        print(f"param_contract_check: RED, {len(found)} findings [{', '.join(tags)}]; "
              f"{n_controls - len(bad)} of {n_controls} must-fail controls fired", file=sys.stderr)
        return 1
    print(f"param_contract_check: GREEN (spec rules), {len(rows)} section-5 rows keep {len(RULES) + 1} rules "
          f"({sum(1 for r in rows if r['pv'])} destinations, {sum(1 for r in rows if r['rate'] == 'A')} rate-A rows "
          f"= PA-4's, {sum(1 for r in rows if r['reserved'])} reserved = 5.8's, every table row read); "
          f"{n_controls} must-fail controls fired, the emitted transcription read back with zero differences; "
          f"the clean-room legs are REPORT or HOLE, on the line above")
    return 0


if __name__ == "__main__":
    sys.exit(main())
