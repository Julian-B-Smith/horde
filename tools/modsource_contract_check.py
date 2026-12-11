#!/usr/bin/env python3
"""modsource_contract_check -- every modulation source and modulator setting keeps the modularity contract.

WIRED: ./verify fast

WHY. The human, 2026-12-08: "every new parameter plays well with the mod matrix and the morph, and that should be
enforced automatically and deterministically upon ingest", then by poll the same rule for modulation sources
(ADR-429; docs/standards/MODULARITY.md section 2, B742). A source enters horde 2 as a row of SPEC-ENGINE's MS-8
table (E.1), and a modulator's settings as rows of E.5 to E.8's key tables. The matrix reads MS-8's scope and
polarity cells to warn and refuse (MS-46, MS-47) and to start a route (MS-13); a saved route keeps its source id
(MS-13, MS-16, MS-36); the morph resolves the settings by their class (MS-27) and the matrix admits the M rows
(MS-12 (b)); MS-40 puts some of them in the host table. A row whose cells the reader skips or cannot classify does
not fail loudly: it is a dead route, a refusal that never fires, or a setting the morph blends where it should
flip. This check holds those declarations to the clauses they rest on, every row, every run. It is section 1's
sibling (tools/param_contract_check.py) in shape, and reuses its readers.

TRIAGE (docs/standards/TEST-STANDARD.md, ADR-426): normal use x moderate -> BLOCK for every spec rule below: every
source or modulator ingest edits these tables, and a row outside the contract is a dead or wrong route or control
in ordinary use (section 1's precedent, tools/param_contract_check.py:16-18). src-delivery is REPORT (normal x
minor; TEST-STANDARD section 4 item 2: the clean room's files are the test author's, ADR-247). lab-morph is REPORT:
B737 (QUEUED) owns the lab's fix and its refusal plant, so a BLOCK here would hold main red on another row.
TRIAGE B742-lab: the lab's morph routes are visible here as a derived count that reaches 0 the day B737 lands.

THE DECLARATIONS READ (no new manifest: the spec's tables are the declaration).
  MS-8's `| source id | what | scope | s | new route starts | ruling |` table, the one table under '### E.1'; and
  E.5 to E.8's `| key |` tables. Named and never read: E.1's two `| id | requirement |` clause tables (exempt by
  exact header, as NON_PARAM_TABLES is in param_contract_check.py:130); PM-8's `| source id |` table and E.10's
  settings (after 1.0, E.10's banner and PM-8's "not written there now"); E.7's keyless per-body row, matched on
  its whole text (PER_BODY_ROW), a NOTE until the human names its keys.

WHAT EACH TAG GATES (BLOCK; the clause each rests on):
  src-structure  every table line under E.1 is a row of the one source table or of an exempt clause table; every
                 source row has six cells with id, scope, s and new-route non-empty (MS-8 names exactly those; the
                 ruling cell is not required, no clause asks for it); no `| source id |` table outside E.1 except
                 PM-8's in E.10 (MS-8; PM-8; MODULARITY.md "A part the check cannot classify fails")
  src-ids        every id cell expands through a closed expander (expand_ids) and the ids are unique across MS-8
                 (MS-13 "its source", MS-16 a route's identity is (source, destination), MS-36 routes are saved)
  src-scope      each scope cell is `per-note`, `global`, or "`global` or `per-note`, by `<key>` (<clause>)" with
                 only MS-8's literal qualifiers; a by-setting key is an E.5 to E.8 row whose options are exactly
                 "Global, Per note" (MS-8 "exactly one of two values"; MS-46; MS-47; LF-2)
  src-polarity   each new-route cell is `unipolar` or `bipolar`, optionally `[Xnn]` (MS-13 "its source's natural
                 polarity (MS-8)"); closed because an unreadable value is an undefined default
  src-path       MS-41's engine-local phrase still reads verbatim and each source it names resolves with the scope
                 the engine path needs (MS-41; MS-3, MS-4; LF-2). Section 2's "rate" field, read as MS-41 states it
  src-lists      every second listing of MS-8's ids agrees: LF-1's lfos, MK-5's Kuramoto ids, MB-9's bodies and
                 its count of sources, MR-1's xy ids (the shape of section 1's `sources` tag)
  src-default-route  MS-11's default route resolves: its sources are MS-8 ids and `coupling` is a key of every
                 oscillator block (MS-11; X21; the shape of section 1's `pa8-names`)
  dest-morph     ADR-425 R2 on the declarations: MS-12's (d), its "may not move ... a morph setting of D.2 (the
                 position included)", its closed destination-kind list, and MS-29's sentence read verbatim; and no
                 E.5 to E.8 key equals a morph key (D.2's or IF-11's list). Grounding, every class: MS-27 resolves
                 the modulation manifest's keys with the engine's one law, so they share one key space with D.2's;
                 IF-11 appends the morph's and the modulators' host blocks to one table; for M rows also MS-12 (b)
                 admits them while MS-12 forbids D.2's settings (the recheck's must-fix 3, option (a))
  dest-scope     MS-12's destination-scope list reads verbatim from "(a) an engine key" to "(e) a route's depth,
                 the scope of that route's destination", and every Appendix E heading holding a `| key |` table
                 (E.10 named out) maps, through the closed HEADING_MODULATOR, to a modulator that list scopes
                 (MS-12; MS-46 and MS-47 compute from "the two scope columns")
  mod-structure  E.5 to E.8 each hold exactly one `| key |` table, every table line is a settings row the reader
                 reached or a clause-table line, and the keys are unique after expanding `lfoN` over LF-1's list and
                 splitting comma lists (MS-27; MS-12 (b); section 1's `structure` and `parse`)
  mod-class      each class cell is `M` or `S`, optionally `, host` (MS-27; E.5's preamble; MS-40)
  mod-continuity an M row's range is a numeric span, never an option list or a table reference (MS-12 (b) "a
                 continuous setting of a modulator (E.5 to E.8: the rows marked M)"). PM-6 is not cited: it sits in
                 E.10, after 1.0, and states the other direction. The converse is a NOTE
  mod-host       MS-40's named keys resolve to rows of E.6 to E.8; E.5's host rows, expanded, collide with no
                 section-5 key (closing the hole param_contract_check's `keys` docstring names at :336); a `host`
                 mark in E.6 to E.8 that MS-40's list does not name is refused (MS-40 defines that membership by its
                 list, not by class marks; IF-11)

REPORT legs (printed with a count, never in the exit code):
  src-delivery   horde's MS-8 (ids, scope, polarity) and E.5 to E.8 (keys, classes) against the clean room's spec
                 copy at origin/main, located by param_contract_check.cleanroom() (ADR-247: read, never write). An
                 absent clone, a path that is no clone (that LocateError is param_contract_check's BLOCK, not
                 repeated here), or a copy these readers cannot read prints a HOLE, never a pass
  lab-morph      the wavetable lab's routes to the morph position: DESTS entries `morph.x`/`morph.y`, preset routes
                 to them, and the 2-D random's map to the pad (ADR-425 R2; B737's acceptance). Bad: any. A lab
                 whose DESTS line cannot be found prints a HOLE, never 0

THE LEAD'S READINGS (the design's, after its one review round; TEST-STANDARD section 4 item 3 and ADR-215 item 5:
test tooling gets one review round, so no further critic pass; later blind spots are TRIAGE lines):
  - Section 2's "rate" is MS-41's rule (a source per-note and engine-local, with PA-4, picks the path), not a
    per-source column; no clause gives a source a rate. Its "range" is the polarity a new route starts with (MS-8's
    column, MS-13); MS-35 puts every s in [0, 1]. Its "whether it may be a route source" is membership in MS-8,
    which "lists every routable source in 1.0". Its scope words are MS-8's `global` and `per-note`; "per voice" is
    MS-12's destination word. (MODULARITY.md: "the clause wins and this file is the bug"; section 2 corrected.)
  - Horde 2's sources only: the legacy shell's slots stay under mod_check in ./verify full (ADR-187, ADR-224).
  - Section 2 covers a modulator's settings tables too: they join the morph (MS-27), the matrix (MS-12 (b)) and the
    host list (MS-40), and MODULARITY.md says nothing joins those undeclared.
  - The FX device's sources are MS-8's rows (MS-38 "the same matrix, modulators and laws"); availability there is
    a NOTE, and MS-38's ambiguity a FINDING.
  - The id expander is closed to today's forms; a new form is red (MODULARITY.md: unclassifiable fails).
  - `orb.b1.x` … `orb.b4.accel` is a product of bodies 1 to 4 with the whole observable list, not a sequence: MB-9's
    "34 sources" is 4 x 6 + 4 x 2 + 2. Its end point `accel` (not the list's last, `angle`) prints a FINDING.
  - ORBITAL's per-body settings are keys of the morph already (MS-27, MS-25, E.7's M and S marks, MB-10). Open for
    the human: their key names, and whether home and initial velocity are keys or preset data.
  - MS-40's E.6 to E.8 members are its named list, not class marks.
THE HUMAN'S TWO OPEN QUESTIONS print as NOTE lines every run, never red and never skipped silently.

FINDING lines (printed, never in the exit code): a spec defect this check can see, derived each run from the text,
so each disappears when the spec is amended. A FINDING is the lead's to route as a spec item; specs/ is read only.

MUST-FAIL CONTROLS, every run, on in-memory copies, BLOCK (they test this file): one plant or more per rule, each
must come back with its own tag; the real spec must read zero findings and its expansion must hold no `sub.` or
`noise.` id (the must-read-zero controls); src-delivery's self-comparison must read zero and a copy lacking
`kuro.R` and differing in `vel`'s scope must show exactly those two; lab-morph must count a planted DESTS entry and
must read zero on text holding only the lab's non-route uses of `morph.x`.

Usage: python3 tools/modsource_contract_check.py     gate; exit 0 green, 1 red (REPORT and FINDING never set it)
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import gen_gui3_controls as g3           # after the path insert: cells, section, d2_rows
import param_contract_check as pc        # read_rows, sources_of, clause_keys, cleanroom, LocateError

SPEC = ROOT / "specs/SPEC-ENGINE.md"
LAB = ROOT / "docs/wavetable/lab/wavetable-lab.html"
NAME = "modsource_contract_check"

SRC_HEAD = "| source id | what | scope | s | new route starts | ruling |"
CLAUSE_HEAD = "| id | requirement |"
SEP = re.compile(r"\|(?:\s*:?-+:?\s*\|)+")
SETTINGS = ("E.5", "E.6", "E.7", "E.8")
# The whole row, not its leading text: a new per-body setting added inside it must not enter unread (the recheck's
# should-fix; MODULARITY.md: unclassifiable fails). Lifted when the human names the per-body keys.
PER_BODY_ROW = ("| per body j (2 to 8 bodies) | mass m (0.1 to 16, log; M), pinned (S), instant mass (S), home x₀, y₀ "
                "(0 to 1), initial velocity (vx₀, vy₀) | | the preset's | |")
# Closed: the heading each modulator's settings live under, and the names MS-12's scope list gives it. A new
# settings heading is red until it is named here and MS-12 scopes it.
HEADING_MODULATOR = {"E.5": ("a per-note LFO", "a global LFO"), "E.6": ("the Kuramoto LFO",), "E.7": ("ORBITAL",),
                     "E.8": ("the 2-D random",)}

ID_RE = re.compile(r"[a-z][A-Za-z0-9]*(?:\.[A-Za-z0-9]+)*")
MARK = r"(?: \[X\d+\])?"
# The qualifiers MS-8 carries today, as literal text (closed, as CLASS_RE closes section 5's, param_contract_check
# :141). A new gloss changes what the page reads (MS-46), so it is red until it is read here.
SCOPE_RE = re.compile(r"`(per-note|global)`" + MARK + r"(?: \(each voice reads its channel's value; T9\))?")
BY_RE = re.compile(r"`global` or `per-note`, by `([\w.]+)` \(([A-Z]{1,3}-\d+)\)")
POL_RE = re.compile(r"(unipolar|bipolar)" + MARK)
CLASS_RE = re.compile(r"[MS](?:, host)?")
# An M row's range, written out against every real M cell: '0.001 to 4 s, log', '0 to 360°', '−1 to 1, lin',
# '0.05 to 20 pads per s, log', '0 to 5 s, pow', and E.8's '0 to 1 each' on a two-key row. The unit is open words
# (a new unit is no stepped setting); the law is 5.1's set. The Unicode minus is the spec's.
NUM = r"[−-]?\d+(?:\.\d+)?"
SPAN_RE = re.compile(rf"(?P<lo>{NUM}) to (?P<hi>{NUM})(?:°|(?: (?!each\b)[A-Za-z]+)+)?"
                     r"(?P<tail>, (?:lin, wraps|log, off zone|lin|log|pow|dB)| each)?")

MS41_PHRASE = "its source is per-note and engine-local (ENV 1 to ENV 4, `vel`, or an LFO whose `lfoN.voice` is Per note)"
# '(engine key, ... route depth;' keeps its ';' on purpose: without it an appended ', morph position' still matches.
DEST_MORPH_PHRASES = (("MS-12", "(d) not the morph position"),
                      ("MS-12", "It may not move a stepped row, a reserved row, a morph setting of D.2 (the position included)"),
                      ("MS-12", "(engine key, modulator setting, FX value, route depth;"),
                      ("MS-29", "No modulation source moves the morph position's x or y"))
MS12_SCOPE = ("(a) an engine key, **`per-voice`**; (b) a setting of a per-note LFO, **`per-voice`**; a setting of a "
              "global LFO, the Kuramoto LFO, ORBITAL or the 2-D random, **`shared`**; (c) an FX value, **`shared`** "
              "(the rack runs once, after the voices); (e) a route's depth, the scope of that route's destination")


class Unread(Exception):
    """A text this check reads no longer reads as written here: red under the reading's tag, never skipped."""


# ---------------------------------------------------------------- reading the declarations

def clause(text, cid):
    """The one-line text of clause row `| cid |`."""
    i = text.find(f"\n| {cid} |")
    if i < 0:
        raise Unread(f"{cid}'s row is gone")
    return text[i + 1:text.index("\n", i + 1)]


def tables_in(body):
    """Every run of table lines in `body`, each a list of stripped lines ([0] the header). Stripped and line by
    line, so an indented table or a row after a blank line (which starts a run of its own) is still seen."""
    out, cur = [], None
    for ln in body.split("\n"):
        s = ln.strip()
        if s.startswith("|"):
            if cur is None:
                cur = []
                out.append(cur)
            cur.append(s)
        else:
            cur = None
    return out


def heading_of(text, i):
    j = text.rfind("\n### ", 0, i)
    return text[j + 5:text.index(" ", j + 5)] if j >= 0 else ""


def read_sources(text):
    """(MS-8's rows as dicts, src-structure findings)."""
    out, rows = [], []
    try:
        body = g3.section(text, "E.1 ")
    except ValueError:
        raise Unread("'### E.1 ' is gone")
    runs = tables_in(body)
    src = [t for t in runs if t[0] == SRC_HEAD]
    for t in runs:
        if t[0] not in (SRC_HEAD, CLAUSE_HEAD):
            out.append(f"E.1 holds a table this check neither reads nor exempts, header {t[0]!r} (a row after a "
                       "blank line starts one; a new table must be read here or named)")
    if len(src) != 1:
        out.append(f"E.1 holds {len(src)} `| source id |` tables; MS-8 states one")
    for m in re.finditer(r"(?m)^\s*\| source id \|", text):
        h = heading_of(text, m.start())
        if h not in ("E.1", "E.10"):
            out.append(f"a `| source id |` table under '### {h}': only MS-8's (E.1) is read and only PM-8's (E.10, "
                       "after 1.0) is named")
    for t in src:
        if len(t) < 2 or not SEP.fullmatch(t[1]):
            out.append("MS-8's table has no separator line under its header")
        for line in t[2:]:
            c = g3.cells(line)
            if len(c) != 6:
                out.append(f"an MS-8 row with {len(c)} cells, not 6: {line[:60]!r}")
                continue
            r = dict(zip(("ids", "what", "scope", "s", "pol", "ruling"), c), line=line)
            for col, name in (("ids", "source id"), ("scope", "scope"), ("s", "s"), ("pol", "new route starts")):
                if not r[col]:
                    out.append(f"MS-8 row {c[0] or line[:40]!r}: its {name} cell is empty (MS-8 lists each source's "
                               "id, scope, s and polarity)")
            rows.append(r)
    return rows, out


def expand_ids(r, osc_blocks):
    """(ids, findings) for one MS-8 id cell. Closed to today's forms; anything else is red, never guessed."""
    cell, out = r["ids"], []
    m = re.fullmatch(r"`orb\.b(\d+)\.(\w+)`, `orb\.b\1\.(\w+)` … `orb\.b(\d+)\.\3`", cell)
    if m:                                     # each body's sin and cos: bodies i..j x the pair
        i, a, b, j = int(m.group(1)), m.group(2), m.group(3), int(m.group(4))
        if j <= i:
            return [], [f"{cell!r}: a body range that does not ascend"]
        return [f"orb.b{n}.{o}" for n in range(i, j + 1) for o in (a, b)], out
    m = re.fullmatch(r"`orb\.b(\d+)\.(\w+)` … `orb\.b(\d+)\.(\w+)`", cell)
    if m:                                     # a product, not a sequence: MB-9's "34 sources" is 4x6 + 4x2 + 2
        i, o1, j, o2 = int(m.group(1)), m.group(2), int(m.group(3)), m.group(4)
        span = re.search(r"\beach (.*?) \(MB-6\)", r["what"])
        # Only the span from 'each' to '(MB-6)': the cell's trailing "; `angle` is circular" is outside it.
        obs = re.findall(r"`(\w+)`", span.group(1)) if span else []
        if not span:
            return [], [f"{cell!r}: its what cell no longer reads 'each … (MB-6)', so the observables are unread"]
        if o1 not in obs or o2 not in obs:
            return [], [f"{cell!r}: end points `{o1}`, `{o2}` are not both observables of the list {obs}"]
        if j <= i:
            return [], [f"{cell!r}: a body range that does not ascend"]
        return [f"orb.b{n}.{o}" for n in range(i, j + 1) for o in obs], out
    m = re.fullmatch(r"`([a-z][\w.]*?)(\d+)` … `\1(\d+)`", cell)
    if m:                                     # env1 … env4, lfo1 … lfo4, kuro.v1 … kuro.v8
        a, b = int(m.group(2)), int(m.group(3))
        if b <= a:
            return [], [f"{cell!r}: a range that does not ascend"]
        return [f"{m.group(1)}{n}" for n in range(a, b + 1)], out
    if re.fullmatch(r"`[^`]+`(?:, `[^`]+`)*", cell):
        ids = []
        for k in re.findall(r"`([^`]+)`", cell):
            n = re.fullmatch(r"oscN\.(\w+)", k)
            if n:                             # 5.3's oscillator blocks only: sub and noise are no oscN (PA4_READING)
                ids += [f"{o}.{n.group(1)}" for o in osc_blocks]
            elif ID_RE.fullmatch(k):
                ids.append(k)
            else:
                out.append(f"{cell!r}: `{k}` is no id this expander can read")
        return ids, out
    return [], [f"{cell!r}: an id form this expander does not know (env1 … env4, a comma list, oscN.*, the ORBITAL "
                "forms); a new form is red until it is read here"]


def settings_rows(text, lfo_list):
    """(E.5 to E.8's settings rows, mod-structure findings). Each row: sec, keys (the key cell's names), exp (after
    expanding `lfoN`), range, cls, line."""
    rows, out, excluded = [], [], 0
    for sec in SETTINGS:
        try:
            body = g3.section(text, sec + " ")
        except ValueError:
            out.append(f"'### {sec} ' is gone")
            continue
        runs = tables_in(body)
        keyt = [t for t in runs if t[0].startswith("| key |")]
        if len(keyt) != 1:
            out.append(f"{sec} holds {len(keyt)} `| key |` tables; the reader reads one")
        for t in runs:
            if not t[0].startswith("| key |") and t[0] != CLAUSE_HEAD:
                out.append(f"{sec} holds a table this check neither reads nor exempts, header {t[0]!r}")
        for t in keyt:
            head = g3.cells(t[0])
            col = {h: n for n, h in enumerate(head)}
            if not {"key", "range", "class"} <= set(col) or len(t) < 2 or not SEP.fullmatch(t[1]):
                out.append(f"{sec}'s key table lacks key, range or class, or its separator")
                continue
            for line in t[2:]:
                if sec == "E.7" and line == PER_BODY_ROW:
                    excluded += 1
                    continue
                c = g3.cells(line)
                if len(c) != len(head) or not re.fullmatch(r"`[\w.]+`(?:, `[\w.]+`)*", c[col["key"]]):
                    out.append(f"{sec}: a row this reader cannot read (cells or key cell): {line[:70]!r}")
                    continue
                keys = re.findall(r"`([\w.]+)`", c[col["key"]])
                exp = []
                for k in keys:
                    if "N." in k:
                        if k.split("N.")[0] != "lfo" or not lfo_list:
                            out.append(f"{sec} `{k}`: an N key with no list to expand over (only `lfoN`, LF-1's)")
                            continue
                        exp += [k.replace("lfoN.", f"{l}.", 1) for l in lfo_list]
                    else:
                        exp.append(k)
                rows.append({"sec": sec, "keys": keys, "exp": exp, "range": c[col["range"]], "cls": c[col["class"]],
                             "line": line})
    if excluded > 1:
        out.append(f"E.7 holds the per-body row {excluded} times")
    seen = {}
    for r in rows:
        for k in r["exp"]:
            if k in seen:
                out.append(f"`{k}`: a settings key twice ({seen[k]} and {r['sec']})")
            seen[k] = r["sec"]
    return rows, out, excluded


def lf1_list(text):
    m = re.search(r"\*\*Four LFOs\*\*, `lfo(\d+)` to `lfo(\d+)`", clause(text, "LF-1"))
    if not m:
        raise Unread("LF-1's '**Four LFOs**, `lfo1` to `lfo4`' is gone or reworded")
    return [f"lfo{n}" for n in range(int(m.group(1)), int(m.group(2)) + 1)]


def read_all(text):
    """Everything the rules read, and the findings the readers raised, by tag."""
    found = []
    try:
        engine_rows, _ = pc.read_rows(text)
    except Exception as e:                     # section 5 is param_contract_check's to report; here it is unread
        engine_rows = None
        found.append(("src-ids", f"section 5 did not read ({type(e).__name__}: {e}); oscN.* cannot expand"))
    osc = [b for b in pc.sources_of(engine_rows) if b.startswith("osc")] if engine_rows else []
    try:
        src, f = read_sources(text)
    except Unread as e:
        src, f = [], [str(e)]
    found += [("src-structure", m) for m in f]
    ids, by_row = [], []
    for r in src:
        got, f = expand_ids(r, osc)
        found += [("src-ids", m) for m in f]
        by_row.append((r, got))
        ids += got
    counts = {}
    for i in ids:
        counts[i] = counts.get(i, 0) + 1
    found += [("src-ids", f"`{i}` twice in MS-8 (a route's identity is its source, MS-16)") for i, n in counts.items() if n > 1]
    try:
        lfos = lf1_list(text)
    except Unread as e:
        lfos = []
        found.append(("mod-structure", str(e)))
    sett, f, excluded = settings_rows(text, lfos)
    found += [("mod-structure", m) for m in f]
    return {"engine": engine_rows, "osc": osc, "src": src, "by_row": by_row, "ids": ids, "sett": sett,
            "lfos": lfos, "excluded": excluded}, found


def scope_kind(cell):
    """'per-note', 'global', ('by', key, clause) or None (unreadable)."""
    m = SCOPE_RE.fullmatch(cell)
    if m:
        return m.group(1)
    m = BY_RE.fullmatch(cell)
    return ("by", m.group(1), m.group(2)) if m else None


def id_scope(d):
    return {i: scope_kind(r["scope"]) for r, got in d["by_row"] for i in got}


def setting_row(d, key):
    return next((r for r in d["sett"] if key in r["keys"]), None)


# ---------------------------------------------------------------- the rules (one tag each)

def rule_scope(d, text):
    out = []
    for r in d["src"]:
        k = scope_kind(r["scope"])
        if k is None:
            out.append(f"MS-8 {r['ids']}: scope {r['scope']!r} is none of `per-note`, `global`, or the by-setting form "
                       "with MS-8's own qualifiers")
        elif isinstance(k, tuple):
            s = setting_row(d, k[1])
            if s is None:
                out.append(f"MS-8 {r['ids']}: scope by `{k[1]}`, which is no key of E.5 to E.8")
            elif s["range"] != "Global, Per note":
                out.append(f"MS-8 {r['ids']}: scope by `{k[1]}`, whose options {s['range']!r} are not 'Global, Per note'")
    return out


def rule_polarity(d, text):
    return [f"MS-8 {r['ids']}: new route starts {r['pol']!r}, neither `unipolar` nor `bipolar` (MS-13)"
            for r in d["src"] if r["pol"] and not POL_RE.fullmatch(r["pol"])]


def rule_path(d, text):
    if MS41_PHRASE not in clause(text, "MS-41"):
        return [f"MS-41 no longer reads {MS41_PHRASE!r}: re-read its engine-local sources here"]
    sc, out = id_scope(d), []
    for i in [f"env{n}" for n in range(1, 5)] + ["vel"]:
        if sc.get(i) != "per-note":
            out.append(f"MS-41 names `{i}` as per-note and engine-local; MS-8 gives it "
                       + (f"scope {sc[i]!r}" if i in sc else "no row"))
    for i in d["lfos"]:
        k = sc.get(i)
        s = setting_row(d, k[1]) if isinstance(k, tuple) else None
        if not (isinstance(k, tuple) and k[1] == "lfoN.voice" and s and "Per note" in s["range"].split(", ")):
            out.append(f"MS-41 names an LFO whose `lfoN.voice` is Per note; MS-8's `{i}` is not scoped by "
                       "`lfoN.voice` with a Per note option")
    return out


def rule_lists(d, text):
    ids, out = set(d["ids"]), []
    lf = set(d["lfos"])
    if lf != {i for i in ids if re.fullmatch(r"lfo\d+", i)}:
        out.append(f"LF-1 lists {sorted(lf)}; MS-8 holds {sorted(i for i in ids if re.fullmatch(r'lfo[0-9]+', i))}")
    m = re.search(r"\*\*Sources:\*\* `kuro\.v(\d+)` to `kuro\.v(\d+)` and `kuro\.R` \(MS-8\)", clause(text, "MK-5"))
    if not m:
        out.append("MK-5's '**Sources:** `kuro.v1` to `kuro.v8` and `kuro.R` (MS-8)' is gone or reworded")
    else:
        mk = {f"kuro.v{n}" for n in range(int(m.group(1)), int(m.group(2)) + 1)} | {"kuro.R"}
        if mk != {i for i in ids if i.startswith("kuro.")}:
            out.append(f"MK-5 lists {sorted(mk)}; MS-8 holds {sorted(i for i in ids if i.startswith('kuro.'))}")
    mb = clause(text, "MB-9")
    b, n = re.search(r"\*\*Sources: bodies (\d+) to (\d+)\*\*", mb), re.search(r": (\d+) sources\.", mb)
    if not (b and n):
        out.append("MB-9's '**Sources: bodies 1 to 4**' or its 'N sources.' is gone or reworded")
    else:
        orb = {i for i in ids if i.startswith("orb.")}
        bodies = {int(x) for x in re.findall(r"^orb\.b(\d+)\.", "\n".join(orb), re.M)}
        if bodies != set(range(int(b.group(1)), int(b.group(2)) + 1)):
            out.append(f"MB-9 routes bodies {b.group(1)} to {b.group(2)}; MS-8's ids hold bodies {sorted(bodies)}")
        if len(orb) != int(n.group(1)):
            out.append(f"MB-9 counts {n.group(1)} sources; MS-8 expands to {len(orb)} `orb.*` ids")
    m = re.search(r"the sources `([\w.]+)` and `([\w.]+)` \(MS-8\)", clause(text, "MR-1"))
    if not m:
        out.append("MR-1's 'the sources `xy.x` and `xy.y` (MS-8)' is gone or reworded")
    elif set(m.groups()) != {i for i in ids if i.startswith("xy.")}:
        out.append(f"MR-1 lists {sorted(m.groups())}; MS-8 holds {sorted(i for i in ids if i.startswith('xy.'))}")
    return out


def rule_default_route(d, text):
    m = re.search(r"`([\w.]+)` and `([\w.]+)` to `(\w+)` on both oscillators", clause(text, "MS-11"))
    if not m:
        return ["MS-11's '`pressure` and `mpe.pressure` to `coupling` on both oscillators' is gone or reworded"]
    keys = {r["key"] for r in d["engine"] or []}
    out = [f"MS-11's default route reads `{s}`, which is no MS-8 id" for s in m.group(1, 2) if s not in d["ids"]]
    return out + [f"MS-11's default route reaches `{o}.{m.group(3)}`, which is no section-5 key" for o in d["osc"]
                  if f"{o}.{m.group(3)}" not in keys] + ([] if d["osc"] else ["no oscillator block to expand MS-11 over"])


def morph_keys(text):
    return {r["key"] for r in g3.d2_rows(text)} | pc.clause_keys(text, "IF-11")


def rule_dest_morph(d, text):
    out = [f"{cid} no longer reads {p!r} (ADR-425 R2: the morph position is no destination)"
           for cid, p in DEST_MORPH_PHRASES if p not in clause(text, cid)]
    mk = morph_keys(text)
    return out + [f"{r['sec']} `{k}`: a modulator setting that is also a morph key (MS-27: one key space; IF-11: one "
                  "host table; MS-12 forbids moving a morph setting)" for r in d["sett"] for k in r["exp"] if k in mk]


def rule_dest_scope(d, text):
    out = []
    if MS12_SCOPE not in clause(text, "MS-12"):
        out.append("MS-12's destination-scope list no longer reads as MS12_SCOPE: re-read it here")
    for sec, names in HEADING_MODULATOR.items():
        out += [f"HEADING_MODULATOR gives {sec} the name {n!r}, which MS12_SCOPE does not hold" for n in names
                if n not in MS12_SCOPE]
    i = text.index("\n## Appendix E.")
    j = text.find("\n## ", i + 5)
    app = text[i:j if j > 0 else len(text)]
    for m in re.finditer(r"\n### (E\.\d+) ", app):
        sec = m.group(1)
        if sec == "E.10":                      # after 1.0 (E.10's banner); named, never read
            continue
        body = g3.section(app, sec + " ")
        if any(t[0].startswith("| key |") for t in tables_in(body)) and sec not in HEADING_MODULATOR:
            out.append(f"{sec} holds a settings table, and no modulator MS-12 scopes is mapped to it "
                       "(MS-46 and MS-47 need its destination scope)")
    return out


def rule_mod_class(d, text):
    return [f"{r['sec']} {', '.join(r['keys'])}: class {r['cls']!r} is not `M` or `S`, optionally `, host` (MS-27)"
            for r in d["sett"] if not CLASS_RE.fullmatch(r["cls"])]


def rule_mod_continuity(d, text):
    out = []
    for r in d["sett"]:
        if not r["cls"].startswith("M"):
            continue
        m = SPAN_RE.fullmatch(r["range"])
        bad = None
        if not m:
            bad = "not a numeric span (an option list or a table reference is stepped)"
        elif m.group("tail") == " each" and len(r["keys"]) < 2:
            bad = "'each' on a one-key row"
        else:
            lo, hi = (float(m.group(g).replace("−", "-")) for g in ("lo", "hi"))
            if lo == hi:
                bad = "a span with equal ends"
        if bad:
            out.append(f"{r['sec']} {', '.join(r['keys'])}: class M with range {r['range']!r}, {bad} (MS-12 (b): the "
                       "rows marked M are the continuous settings)")
    return out


def rule_mod_host(d, text):
    named = pc.clause_keys(text, "MS-40")
    if not named:
        return ["MS-40 no longer lists its keys in backticks: re-read it here"]
    late = {k for r in d["sett"] if r["sec"] != "E.5" for k in r["exp"]}
    out = [f"MS-40 names `{k}`, which is no row of E.6 to E.8" for k in sorted(named - late)]
    engine = {r["key"] for r in d["engine"] or []}
    out += [f"E.5's host row `{k}` (expanded) equals a section-5 engine key: two host parameters under one key "
            "(IF-11)" for r in d["sett"] if r["sec"] == "E.5" and r["cls"].endswith(", host") for k in r["exp"]
            if k in engine]
    return out + [f"{r['sec']} `{k}`: marked host, which MS-40's list for E.6 to E.8 does not name" for r in d["sett"]
                  if r["sec"] != "E.5" and r["cls"].endswith(", host") for k in r["exp"] if k not in named]


RULES = (("src-scope", rule_scope), ("src-polarity", rule_polarity), ("src-path", rule_path), ("src-lists", rule_lists),
         ("src-default-route", rule_default_route), ("dest-morph", rule_dest_morph), ("dest-scope", rule_dest_scope),
         ("mod-class", rule_mod_class), ("mod-continuity", rule_mod_continuity), ("mod-host", rule_mod_host))
TAGS = ("src-structure", "src-ids") + tuple(t for t, _ in RULES) + ("mod-structure",)


def check_spec(text):
    """(what was read, [(tag, message)]); no findings is green."""
    d, out = read_all(text)
    for tag, rule in RULES:
        try:
            out += [(tag, m) for m in rule(d, text)]
        except (Unread, g3.Red, ValueError, KeyError, IndexError, AttributeError) as e:   # unread prose is red
            out.append((tag, f"{type(e).__name__}: {e}"))
    return d, out


# ---------------------------------------------------------------- FINDING, NOTE and the REPORT legs

def findings(d, text):
    """Spec defects this check can see, derived from the text each run (never in the exit code)."""
    out = []
    for r in d["src"]:
        m = re.fullmatch(r"`orb\.b\d+\.(\w+)` … `orb\.b\d+\.(\w+)`", r["ids"])
        span = re.search(r"\beach (.*?) \(MB-6\)", r["what"])
        obs = re.findall(r"`(\w+)`", span.group(1)) if span else []
        if m and obs and (m.group(1), m.group(2)) != (obs[0], obs[-1]):
            out.append(f"MS-8's {r['ids']} ends on `{m.group(2)}`, not the list's last observable `{obs[-1]}`: read as "
                       f"a product by MB-9's count; a spec tidy would write `orb.b4.{obs[-1]}`")
        k = scope_kind(r["scope"])
        s = setting_row(d, k[1]) if isinstance(k, tuple) else None
        if s and s["cls"].startswith("S"):
            out.append(f"MS-8's {r['ids']} takes its scope from `{k[1]}`, an S corner key (MS-27), so the scope can "
                       "flip with the morph (MO-13); MS-46 and MS-47 do not say what a mid-play flip from Global to Per "
                       "note does under Refuse")
    ms38 = clause(text, "MS-38")
    if "every engine source have nothing to follow without it" in ms38 and "since it has no engine" in ms38:
        out.append("MS-38: engine sources have 'nothing to follow without [MIDI]', yet the device 'has no engine'; "
                   "whether `oscN.*` exist on the FX device is unstated (FX paused, ADR-421)")
    return out


def notes(d, text):
    ms6 = clause(text, "MS-6")
    mx = re.search(r"(\d+) LFOs", ms6), re.search(r"Kuramoto LFO's (\d+) phases", ms6), re.search(r"ORBITAL's (\d+) bodies", ms6)
    kv = re.search(r"\| `kuro\.voices` \| Voices \| (\d+) to (\d+) \|", text)
    orb_b = sorted({int(x) for x in re.findall(r"orb\.b(\d+)\.", " ".join(d["ids"]))})
    s_span = sum(1 for r in d["sett"] if r["cls"].startswith("S") and re.match(r"\d+ to ", r["range"]))
    return (
        "HUMAN QUESTION 1, open, not decided here: how are the macros, X and Y named as route sources? MS-10 makes them "
        "a route's source into a modulator setting or a depth; MS-8, which lists every routable source in 1.0, has no "
        "row for them; a route's identity is its source and destination (MS-13, MS-16) and routes are saved (MS-36). "
        "Not checked until ruled",
        f"HUMAN QUESTION 2, open, not decided here: the key names of ORBITAL's per-body settings (mass, pinned, instant "
        f"mass; j = 2 to 8, MS-6) and whether home x0/y0 and the initial velocity are keys or preset data. They are keys "
        f"of the morph already (MS-27, MS-25, E.7's marks, MB-10); E.7's per-body row is a named exclusion "
        f"({d['excluded']} row) until ruled",
        f"MS-6's maxima (4 LFOs, 8 Kuramoto phases, 8 bodies: read {[m.group(1) if m else None for m in mx]}) against "
        f"MS-8's {len(d['lfos'])} LFOs, {sum(1 for i in d['ids'] if i.startswith('kuro.v'))} Kuramoto voices and "
        f"routable bodies {orb_b}: allocation, stated, not gated",
        f"`kuro.voices` spans {kv.groups() if kv else 'unread'} against `kuro.v1` to `kuro.v8`: stated, not gated",
        f"continuous implies M (the converse of mod-continuity) is not gated: no clause tells an integer span from a "
        f"continuous one ({s_span} S rows with a numeric span today, the seeds and `kuro.voices` among them)",
        "rest values (MS-42), per-source cost (MS-39: never a gate), and the modulators' host-block ids and id order "
        "(the id lock is a stub): not gated",
        "the GUI session's Mod lab's own sources (docs/design/shape-lab-mod.html defSrc) are GUI-owned (ADR-336) and "
        "bound to MS-8 by no clause: not read",
        "per-source availability on the FX device (MS-38) is declared by no clause: not gated",
        "known future trips when E.10 is built: src-scope's by-setting form on `pathN.voice`, mod-class's class "
        "`patch`, and src-structure's PM-8 exclusion all go red until E.10 is read here",
    )


def delivery_view(text):
    """{'src:<id>': (scope, polarity), 'set:<key>': class} as `text` declares them."""
    d, _ = read_all(text)
    if not d["src"] or not d["sett"]:
        raise Unread("MS-8 or E.5 to E.8 did not read")
    v = {f"src:{i}": (str(scope_kind(r["scope"])), (POL_RE.fullmatch(r["pol"]) or [None, r["pol"]])[1])
         for r, got in d["by_row"] for i in got}
    v.update({f"set:{k}": r["cls"] for r in d["sett"] for k in r["exp"]})
    return v


def delivery_diff(horde, copy):
    out = [f"`{k[4:]}`: in horde's spec, missing from the clean room's copy" for k in sorted(horde.keys() - copy.keys())]
    out += [f"`{k[4:]}`: in the clean room's copy, not in horde's spec" for k in sorted(copy.keys() - horde.keys())]
    return out + [f"`{k[4:]}`: horde {horde[k]!r}, clean room's copy {copy[k]!r}" for k in sorted(horde.keys() & copy.keys())
                  if horde[k] != copy[k]]


LAB_RES = (("DESTS entries", re.compile(r"DESTS\.push\(([^;]*)\);"), re.compile(r"code: \"morph\.[xy]\"")),
           ("preset routes", None, re.compile(r"\bR\(\d+, \d+, \"morph\.[xy]\"")),
           ("2-D random map", None, re.compile(r"route xy → morph\.x")))


def lab_count(lab):
    """{kind: count} of the lab's routes to the morph position, or None when DESTS cannot be found (a HOLE)."""
    if lab is None or "const DESTS = [" not in lab:
        return None
    out = {}
    for kind, outer, inner in LAB_RES:
        scope = [m.group(1) for m in outer.finditer(lab)] if outer else [lab]
        out[kind] = sum(len(inner.findall(s)) for s in scope)
    return out


# ---------------------------------------------------------------- must-fail controls

def edit_cell(text, first, col, new, within=None):
    """`text` with one cell of the table row whose first cell is `first` set to `new` (after heading `within`)."""
    base = text.index("\n### " + within) if within else 0
    i = text.index(f"\n| {first} |", base) + 1
    j = text.index("\n", i)
    h = i
    while text.rfind("\n", 0, h - 1) >= 0 and text[text.rfind("\n", 0, h - 1) + 1:].startswith("|"):
        h = text.rfind("\n", 0, h - 1) + 1     # back to the run's first line, its header
    head = g3.cells(text[h:text.index("\n", h)])
    c = g3.cells(text[i:j])
    c[head.index(col)] = new
    return text[:i] + "| " + " | ".join(c) + " |" + text[j:]


def controls(text, d):
    out = []

    def plant(name, tag, mutate, need=None):
        try:
            sp = mutate(text)
        except ValueError as e:
            out.append(f"{name}: its anchor is gone from the spec ({e})")
            return
        if sp == text:
            out.append(f"{name}: changed nothing (vacuous)")
            return
        got = check_spec(sp)[1]
        if not any(t == tag and (need is None or need in m) for t, m in got):
            out.append(f"{name}: expected [{tag}]{' naming ' + need if need else ''}, got "
                       f"{sorted({t for t, _ in got}) or 'GREEN'}")

    def rep(old, new):
        def f(t):
            if t.count(old) != 1:              # a second occurrence elsewhere would plant the fault in the wrong clause
                raise ValueError(f"{old!r} occurs {t.count(old)} times, not once")
            return t.replace(old, new, 1)
        return f

    def both(*fs):
        def f(t):
            for g in fs:
                t = g(t)
            return t
        return f

    wheel = "| `wheel` | the mod wheel (MIDI CC 1), c/127 | `global` | c/127 | unipolar [X44] | ADR-371 MQ11 |"
    # src-structure
    plant("a blank line before MS-8's `xy.x` row", "src-structure", rep("\n| `xy.x`, `xy.y` |", "\n\n| `xy.x`, `xy.y` |"), "`xy.x`")
    plant("a second source table in E.1", "src-structure",
          rep("\n| id | requirement |\n|---|---|\n| MS-9 |",
              f"\n{SRC_HEAD}\n|---|---|---|---|---|---|\n{wheel.replace('wheel', 'wheel2')}"
                                                       "\n\n| id | requirement |\n|---|---|\n| MS-9 |"), "2 `| source id |`")
    plant("an `| id | note |` table in E.1", "src-structure",
          rep("\n| id | requirement |\n|---|---|\n| MS-9 |", "\n| id | note |\n|---|---|\n| MS-9a | a note |"
                                                       "\n\n| id | requirement |\n|---|---|\n| MS-9 |"), "| id | note |")
    plant("an empty s cell on `wheel`", "src-structure", lambda t: edit_cell(t, "`wheel`", "s", ""), "s cell")
    plant("a `| source id |` table under E.9", "src-structure",
          rep("\n### E.9 State, the FX device, the CPU, and what follows 1.0\n",
              f"\n### E.9 State, the FX device, the CPU, and what follows 1.0\n\n{SRC_HEAD}\n|---|---|---|---|---|---|\n"
              f"{wheel.replace('wheel', 'wheel3')}\n"), "E.9")
    # src-ids
    plant("a duplicate `wheel` row", "src-ids", rep(wheel, wheel + "\n" + wheel), "`wheel` twice")
    plant("`lfo1..lfo4`", "src-ids", rep("| `lfo1` … `lfo4` |", "| `lfo1..lfo4` |"), "lfo1..lfo4")
    plant("ORBITAL's observables without backticks", "src-ids",
          rep("each `x`, `y`, `speed`, `accel`, `near`, `angle` (MB-6)", "each x, y, speed, accel, near, angle (MB-6)"), "end points")
    plant("'; `angle` is circular' inside the observables' span", "src-ids",
          rep("`near`, `angle` (MB-6); `angle` is circular", "`near`, `angle`; `angle` is circular (MB-6)"),
          "orb.b1.angle")
    # src-scope
    plant("`pressure`'s scope `voice`", "src-scope", lambda t: edit_cell(t, "`pressure`", "scope", "`voice`"), "`pressure`")
    plant("`vel`'s scope with a new gloss", "src-scope",
          lambda t: edit_cell(t, "`vel`", "scope", "`per-note` (except in mono)"), "except in mono")
    plant("the lfo row scoped by `lfoN.mode`", "src-scope",
          rep("`global` or `per-note`, by `lfoN.voice` (LF-2)", "`global` or `per-note`, by `lfoN.mode` (LF-2)"),
          "lfoN.mode")
    plant("`lfoN.voice`'s options 'Global, Voice'", "src-scope",
          lambda t: edit_cell(t, "`lfoN.voice`", "range", "Global, Voice", "E.5 "), "Global, Voice")
    # src-polarity
    plant("`bend` starts `bipoler`", "src-polarity", lambda t: edit_cell(t, "`bend`", "new route starts", "bipoler"), "bipoler")
    plant("`wheel` starts `inverse`", "src-polarity", lambda t: edit_cell(t, "`wheel`", "new route starts", "inverse"), "inverse")
    # src-path
    plant("`vel`'s scope `global`", "src-path", lambda t: edit_cell(t, "`vel`", "scope", "`global` [X42]"), "`vel`")
    plant("`env1` … `env4` renamed `eg1` … `eg4`", "src-path", rep("| `env1` … `env4` |", "| `eg1` … `eg4` |"), "env1")
    plant("MS-41's parenthesis reworded", "src-path",
          rep("(ENV 1 to ENV 4, `vel`, or an LFO whose `lfoN.voice` is Per note)",
              "(the envelopes, velocity or a per-note LFO)"), "MS-41 no longer reads")
    # src-lists
    orb_row = next(r["line"] for r in d["src"] if r["ids"].startswith("`orb.energy`"))
    plant("a row `orb.b5.x` in MS-8 (35 against MB-9's 34)", "src-lists",
          rep(orb_row, orb_row + "\n" + orb_row.replace("`orb.energy`, `orb.spread`", "`orb.b5.x`")), "34")
    plant("MK-5 lists `kuro.v1` to `kuro.v6`", "src-lists",
          rep("**Sources:** `kuro.v1` to `kuro.v8`", "**Sources:** `kuro.v1` to `kuro.v6`"), "MK-5")
    plant("MR-1's `xy.y` becomes `xy.z`", "src-lists", rep("the sources `xy.x` and `xy.y` (MS-8)",
                                                          "the sources `xy.x` and `xy.z` (MS-8)"), "MR-1")
    # src-default-route
    plant("`mpe.pressure` renamed `mpe.press`", "src-default-route", rep("| `mpe.pressure` |", "| `mpe.press` |"),
          "mpe.pressure")
    plant("MS-11's destination `couple`", "src-default-route",
          rep("`mpe.pressure` to `coupling` on both", "`mpe.pressure` to `couple` on both"), "couple")
    # dest-morph
    plant("a row `morph.x` of class M in E.8", "dest-morph",
          rep("| `xy.seed` | Seed |", "| `morph.x` | Morph x | 0 to 1, lin | 0 | M |\n| `xy.seed` | Seed |"), "morph.x")
    plant("E.5's `lfoN.smooth` renamed `morph.law`", "dest-morph", rep("| `lfoN.smooth` |", "| `morph.law` |"),
          "morph.law")
    plant("', morph position' in MS-12's kind list", "dest-morph",
          rep("FX value, route depth; the morph", "FX value, route depth, morph position; the morph"), "route depth;")
    plant("MS-29 reworded to 'No LFO moves the morph position'", "dest-morph",
          rep("No modulation source moves the morph position's x or y", "No LFO moves the morph position"), "MS-29")
    # dest-scope
    plant("'ORBITAL' removed from MS-12's scope list", "dest-scope",
          rep("the Kuramoto LFO, ORBITAL or the 2-D random, **`shared`**",
              "the Kuramoto LFO or the 2-D random, **`shared`**"), "MS12_SCOPE")
    plant("a heading '### E.11 The foo' with a key table", "dest-scope",
          rep("\n### E.9 ", "\n### E.11 The foo\n\n| key | label | range | default | class |\n|---|---|---|---|---|\n"
                            "| `foo.bar` | Bar | 0 to 1, lin | 0 | M |\n\n### E.9 "), "E.11")
    # mod-structure
    plant("a blank line before `kuro.anchor`", "mod-structure", rep("\n| `kuro.anchor` |", "\n\n| `kuro.anchor` |"), "`kuro.anchor`")
    plant("a second row `xy.rate`", "mod-structure",
          rep("| `xy.seed` | Seed |", "| `xy.rate` | Rate | 0.1 to 20 Hz, log | 1.5 Hz | M |\n| `xy.seed` | Seed |"),
          "xy.rate")
    plant("a second per-body row with altered text", "mod-structure",
          rep(PER_BODY_ROW, PER_BODY_ROW + "\n" + PER_BODY_ROW.replace("instant mass (S)", "instant mass (S), charge (M)")),
          "per body j")
    # mod-class
    plant("`kuro.K`'s class `D`", "mod-class", lambda t: edit_cell(t, "`kuro.K`", "class", "D"), "kuro.K")
    plant("`lfoN.rate`'s class `M, hots`", "mod-class", lambda t: edit_cell(t, "`lfoN.rate`", "class", "M, hots"), "M, hots")
    # mod-continuity
    plant("`lfoN.envMode` (off, on) of class M", "mod-continuity",
          lambda t: edit_cell(t, "`lfoN.envMode`", "class", "M"), "lfoN.envMode")
    plant("`xy.division` (RC-7.4's table) of class M", "mod-continuity",
          lambda t: edit_cell(t, "`xy.division`", "class", "M"), "xy.division")
    # mod-host
    plant("MS-40 names `kuro.speed`", "mod-host", rep("(`kuro.rate`, `kuro.retrig`;", "(`kuro.speed`, `kuro.retrig`;"),
          "kuro.speed")
    plant("E.5's `lfoN.rate` renamed `lfoN.pitch` and a section-5 row `lfo1.pitch`", "mod-host",
          both(rep("| `lfoN.rate` |", "| `lfoN.pitch` |"), rep("| `voice.gravity` | Gravity |", "| `lfo1.pitch` | Gravity |")),
          "lfo1.pitch")
    plant("`kuro.K` marked `M, host`", "mod-host", lambda t: edit_cell(t, "`kuro.K`", "class", "M, host"), "kuro.K")
    n = 39

    # The must-read-zero control on the expansion: 5.5's sub and 5.6's noise are no oscN.
    stray = [i for i in d["ids"] if i.startswith(("sub.", "noise."))]
    if stray:
        out.append(f"the expansion holds {stray}: oscN.* reached a non-oscillator block")
    # src-delivery's controls, on in-memory views, so they run where the clean room is absent.
    try:
        h = delivery_view(text)
        if delivery_diff(h, h):
            out.append("MS-8 compared with itself shows delivery lag (must read zero)")
        lag = delivery_view(rep("| `kuro.R` | the Kuramoto LFO's coherence R | `global` | R | unipolar | ADR-375 |\n", "")(
            edit_cell(text, "`vel`", "scope", "`global` [X42]")))
        got = delivery_diff(h, lag)
        if not (len(got) == 2 and any("`kuro.R`" in m for m in got) and any("`vel`" in m for m in got)):
            out.append(f"a copy lacking `kuro.R` with `vel` global: expected exactly those two, got {got}")
    except (Unread, ValueError) as e:
        out.append(f"src-delivery's controls did not run: {e}")
    # lab-morph's controls: a planted DESTS entry counts; the lab's non-route uses of morph.x never do.
    lab = LAB.read_text(encoding="utf-8") if LAB.exists() else None
    if lab is not None and lab_count(lab) is not None:
        planted = lab.replace("const DESTS = [];", 'const DESTS = []; DESTS.push({code: "morph.x", label: "planted"});', 1)
        if sum(lab_count(planted).values()) != sum(lab_count(lab).values()) + 1:
            out.append("lab-morph did not count a planted DESTS entry for `morph.x`")
    else:
        out.append("lab-morph's positive control did not run: the lab or its DESTS line is gone")
    quiet = ('const DESTS = []; ST.morph.x = 0; title="morph.x, morph.y"; if (R.dst === "morph.x") x += a; '
             'const morphRouted = () => 0; DESTS.push({code: "osc1.pitch"});')
    if lab_count(quiet) != {k: 0 for k, _, _ in LAB_RES}:
        out.append(f"lab-morph counted the lab's non-route uses of morph.x: {lab_count(quiet)} (must read zero)")
    return out, n + 6


# ---------------------------------------------------------------- the run

def main():
    text = SPEC.read_text(encoding="utf-8")
    d, found = check_spec(text)
    p = NAME + ": "
    for m in notes(d, text):
        print(p + "NOTE " + m)
    for m in findings(d, text):
        print(p + "FINDING " + m)

    # REPORT src-delivery: the clean room's spec copy, read with git show at origin/main (pc.cleanroom()).
    try:
        cr = pc.cleanroom()
    except pc.LocateError as e:
        print(p + f"REPORT src-delivery HOLE: the clean-room path did not read ({e}); NOT a pass")
    else:
        if cr is None:
            print(p + f"REPORT src-delivery HOLE: no path {pc.cleanroom_tree()[0]} (set ${pc.CLEANROOM['env']}); "
                  "nothing was compared, NOT a pass")
        elif cr["spec"] is None:
            print(p + f"REPORT src-delivery HOLE: {pc.CLEANROOM['spec']} is not at {pc.CLEANROOM['ref']}; NOT a pass")
        else:
            try:
                lag = delivery_diff(delivery_view(text), delivery_view(cr["spec"]))
            except (Unread, ValueError, KeyError, IndexError) as e:
                print(p + f"REPORT src-delivery HOLE: the clean room's spec copy does not read here ({e}); NOT a pass")
            else:
                for m in lag:
                    print(p + "REPORT [src-delivery] " + m)
                print(p + f"{cr['label']}: REPORT src-delivery {len(lag)} sources or settings differ from the clean "
                      "room's spec copy (bad: any left after a delivery turn)")

    # REPORT lab-morph: derived from the lab file, so it cannot rot; B737 owns the fix.
    lab = LAB.read_text(encoding="utf-8") if LAB.exists() else None
    lc = lab_count(lab)
    if lc is None:
        print(p + f"REPORT lab-morph HOLE: {LAB.relative_to(ROOT)} or its DESTS line is gone; NOT a pass and not 0")
    else:
        print(p + f"REPORT lab-morph {sum(lc.values())} routes to the morph position in the wavetable lab ("
              + ", ".join(f"{k} {v}" for k, v in lc.items()) + "; bad: any, against ADR-425 R2; B737 owns the fix)")

    bad, n_controls = controls(text, d) if d["src"] else (["MS-8 did not read"], 0)
    sys.stdout.flush()                       # NOTE, FINDING and REPORT first, then the findings on stderr
    for tag, msg in found:
        print(p + f"[{tag}] {msg}", file=sys.stderr)
    if bad:
        print(p + "RED, a must-fail control did not fail:\n  " + "\n  ".join(bad), file=sys.stderr)
    if found or bad:
        print(p + f"RED, {len(found)} findings [{', '.join(sorted({t for t, _ in found}))}]; "
              f"{n_controls - len(bad)} of {n_controls} must-fail controls fired", file=sys.stderr)
        return 1
    print(p + f"GREEN (spec rules), {len(d['ids'])} MS-8 source ids from {len(d['src'])} rows and "
          f"{sum(len(r['exp']) for r in d['sett'])} modulator settings keep {len(TAGS)} rules "
          f"({sum(1 for r in d['sett'] if r['cls'].startswith('M'))} M rows, every table line under E.1 and E.5 to "
          f"E.8 read); {n_controls} must-fail controls fired; the REPORT legs are on the lines above")
    return 0


if __name__ == "__main__":
    sys.exit(main())
