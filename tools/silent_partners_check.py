#!/usr/bin/env python3
"""silent_partners_check -- the silent-partner data the GUI reads is PA-9's table, and claims no proof it lacks.

WIRED: ./verify fast

WHY. ADR-432 (b) and A1 (B751; asked for by the GUI session's GN-69): Make blendable turns a switch inside a source,
module or modulator on at a corner where it is off, with its partner at a silent value, and ticks the row only once a
check proves that exactly silent. The table of those pairs is SPEC-ENGINE PA-9's (round 71). The GUI must read it as
data, never guess it (ADR-432 (b)), so the lead writes `specs/silent-partners.json` from the spec; the GUI session
reads it and does not edit it (ADR-336: specs/ is the lead's, docs/design/** the GUI session's). Three ways that file
can lie, each silent by construction: it drifts from the spec's table; it states a silent value whose law does not
decode to the x the spec claims (a value that is silent on paper and not in the build); or it says `proven` with no
record of the engine run that proved it.

WHAT IS CHECKED (each BLOCK; the clause each rests on):
  table     PA-9's table is found under its heading and reads: five cells a row, the switch and partner single
            backticked keys, each option an option of the switch's row, v_s and x numbers (PA-9).
  keys      the switch is a stepped row and the partner a row, of section 5 (read by gen_gui3_controls.read_spec) or
            of E.5 to E.8's settings tables (read by modsource_contract_check.settings_rows) (PA-9; 5.1).
  decode    v_s decodes through the partner's law to exactly the x the table states, in double and in single
            precision (PA-9 (4); 5.1; the spec lets the build compute in single precision, its preamble). Only the
            simple maps are decoded here: `lin` and `pow` (a sum and products, each correctly rounded). Any other law
            prints a HOLE line, never a pass. The trap this closes: a mid-range `lin` point is not exact, e.g.
            `sub.pulseWidth` v 0.5 decodes to 0.49999999999999994 in double (0.05 + 0.9 * 0.5 rounds).
  json      the data file holds exactly the spec's entries, one per (switch, option), in the table's order, each with
            the same partner, v_s and x, and no field outside the schema.
  status    each entry's status is `not run`, `proven` or `failed`; `not run` has no engine_result; `proven` and
            `failed` carry an engine_result {item, engine_commit, tests_commit, date} with item 42, two hex commit
            ids and an ISO date. The lead fills it from its own run of the test author's item 42 on a clean export
            (ADR-432 A1); a proof claimed with no record is the failure this exists for.

MUST-FAIL PLANTS, every run (a plant that stays green turns the run red): a fake entry `sub.wave` pulse ->
`sub.pulseWidth` 0.5 (x 0.5) (decode); `proven` with no record (status); `proven` with a record missing its tests
commit (status); an entry dropped from the file (json); a partner renamed in the file (json); the table's heading
gone (table); a switch option the switch's row lacks (keys). The real files are the must-read-clean control.
`--plant NAME` runs the whole check with one plant applied to the real inputs and exits as the check does (1),
so a human can watch it go red.

`--write` regenerates the data file from the spec, keeping each entry's status and engine_result where its
(switch, option, partner, v_s, x) is unchanged; a changed entry goes back to `not run` (an old proof is of an old
entry). Python only, well under 1 s. Engine-free: it proves the data, never the sound; item 42 proves the sound.
"""
import json
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import gen_gui3_controls as g3           # section 5's one reader (imported after the path insert above)
import modsource_contract_check as msc   # E.5 to E.8's one reader

SPEC = "specs/SPEC-ENGINE.md"
DATA = "specs/silent-partners.json"
HEAD = "**Silent partners** (PA-9):"
COLS = ["switch S", "option o", "partner P", "v_s (x)", "why it is silent"]
STATUSES = ("not run", "proven", "failed")
ENTRY_FIELDS = {"switch", "option", "partner", "silent_v", "silent_x", "status", "engine_result"}
RESULT_FIELDS = {"item", "engine_commit", "tests_commit", "date"}
TOP_FIELDS = {"provenance", "spec", "clause", "entries"}
PROVENANCE = ("Generated from specs/SPEC-ENGINE.md PA-9's table (round 71; ADR-432, ADR-432 A1; B751; GN-69) by "
              "tools/silent_partners_check.py --write; held to it by that check in ./verify fast. The lead's file: "
              "the GUI session reads it and does not edit it. An entry is `proven` only with an engine_result from "
              "the lead's run of the test author's item 42 on a clean export.")


class Red(Exception):
    pass


# ---------------------------------------------------------------- reading the spec

def read_table(text):
    """PA-9's table as [(switch, [options], partner, v, x)]."""
    i = text.find(HEAD)
    if i < 0:
        raise Red(f"table: the heading {HEAD!r} is gone")
    lines = text[i:].splitlines()[1:]
    run = []
    for line in lines:
        if line.startswith("|"):
            run.append(line)
        elif run:
            break
    if len(run) < 3 or g3.cells(run[0]) != COLS:
        raise Red(f"table: the header under {HEAD!r} is not {COLS}")
    out = []
    for line in run[2:]:
        c = g3.cells(line)
        if len(c) != 5:
            raise Red(f"table: a row without five cells: {line[:70]!r}")
        sw, pa = (re.fullmatch(r"`([\w.]+)`", c[n]) for n in (0, 2))
        num = re.fullmatch(r"(-?[\d.]+) \((-?[\d.]+)\)", c[3])
        if not (sw and pa and num):
            raise Red(f"table: a row this reader cannot read: {line[:70]!r}")
        opts = [o.strip() for o in c[1].split(",")]
        out.append((sw.group(1), opts, pa.group(1), float(num.group(1)), float(num.group(2))))
    if not out:
        raise Red("table: no entries")
    return out


def read_rows(text):
    """{key: (law, lo, hi, options or None)} over section 5 and E.5 to E.8."""
    rows = {}
    for r in g3.read_spec(text)[0]:
        opts = [o.strip() for o in r["range_text"].split(",")] if r["law"] == "step" else None
        rows[r["key"]] = (r["law"], r.get("lo"), r.get("hi"), opts)
    sett, _, _ = msc.settings_rows(text, msc.lf1_list(text))
    for r in sett:
        rng = r["range"]
        m = re.fullmatch(r"(-?[\d.]+) to (-?[\d.]+), (lin|log|pow)", rng)
        for k in r["exp"]:
            if m:
                rows[k] = (m.group(3), float(m.group(1)), float(m.group(2)), None)
            elif r["cls"].startswith("S"):
                rows[k] = ("step", None, None, [o.strip() for o in rng.split(",")])
            else:
                rows[k] = ("other: " + rng, None, None, None)
    return rows


# ---------------------------------------------------------------- the decode (5.1's simple maps)

def f32(x):
    return struct.unpack("<f", struct.pack("<f", x))[0]


def decode(law, lo, hi, v, single):
    """x(v) by 5.1, each operation rounded as the precision rounds it. A double op on two singles, rounded to single,
    is the correctly rounded single op (53 >= 2 * 24 + 2), so f32 after each step is exact single arithmetic."""
    r = f32 if single else (lambda z: z)
    lo, hi, v = r(lo), r(hi), r(v)
    span = r(hi - lo)
    if law == "lin":
        return r(lo + r(span * v))
    if law == "pow":
        return r(lo + r(span * r(v * v)))
    return None


# ---------------------------------------------------------------- the checks

def expected_entries(table):
    return [{"switch": s, "option": o, "partner": p, "silent_v": v, "silent_x": x}
            for s, opts, p, v, x in table for o in opts]


def check(text, data, table_override=None):
    """(findings, holes). Findings are 'tag: message'."""
    out, holes = [], []
    try:
        table = table_override if table_override is not None else read_table(text)
    except Red as e:
        return [str(e)], holes
    rows = read_rows(text)
    for s, opts, p, v, x in table:
        if s not in rows or rows[s][0] != "step":
            out.append(f"keys: switch `{s}` is no stepped row of section 5 or E.5 to E.8")
        else:
            for o in opts:
                if o not in rows[s][3]:
                    out.append(f"keys: `{s}` has no option {o!r} (its options: {rows[s][3]})")
        if p not in rows:
            out.append(f"keys: partner `{p}` is no row of section 5 or E.5 to E.8")
            continue
        law, lo, hi, _ = rows[p]
        if law not in ("lin", "pow"):
            holes.append(f"HOLE decode: `{p}`'s law is {law!r}, not a simple map; v_s {v} is not checked here")
            continue
        for single in (False, True):
            got = decode(law, lo, hi, v, single)
            want = f32(x) if single else x
            if got != want:
                out.append(f"decode: `{p}` v {v!r} decodes to {got!r} in {'single' if single else 'double'}, "
                           f"not the table's x {want!r} ({law} {lo}..{hi})")
    if not isinstance(data, dict) or set(data) - TOP_FIELDS or not isinstance(data.get("entries"), list):
        return out + ["json: the file is not {provenance, spec, clause, entries[]}"], holes
    want = expected_entries(table)
    got = data["entries"]
    keyf = ("switch", "option", "partner", "silent_v", "silent_x")
    if [tuple(e.get(k) for k in keyf) for e in got] != [tuple(e[k] for k in keyf) for e in want]:
        out.append(f"json: {DATA} does not hold PA-9's entries in order; regenerate with --write "
                   f"(file {[tuple(e.get(k) for k in keyf) for e in got]}, spec {[tuple(e[k] for k in keyf) for e in want]})")
    for e in got:
        name = f"{e.get('switch')} {e.get('option')}"
        extra = set(e) - ENTRY_FIELDS
        if extra:
            out.append(f"json: {name}: fields outside the schema {sorted(extra)}")
        st, res = e.get("status"), e.get("engine_result")
        if st not in STATUSES:
            out.append(f"status: {name}: status {st!r} is not one of {STATUSES}")
        elif st == "not run":
            if res is not None:
                out.append(f"status: {name}: `not run` with an engine_result")
        else:
            bad = (not isinstance(res, dict) or set(res) != RESULT_FIELDS or res.get("item") != 42
                   or not all(isinstance(res.get(k), str) and re.fullmatch(r"[0-9a-f]{7,40}", res[k])
                              for k in ("engine_commit", "tests_commit"))
                   or not (isinstance(res.get("date"), str) and re.fullmatch(r"\d{4}-\d{2}-\d{2}", res["date"])))
            if bad:
                out.append(f"status: {name}: `{st}` needs an engine_result {{item: 42, engine_commit, tests_commit, "
                           f"date}} (got {res!r})")
    return out, holes


# ---------------------------------------------------------------- plants (each must turn the check red)

def plants(text, data):
    """[(name, tag, planted text, planted data, table override)]."""
    import copy
    out = []
    table = read_table(text)

    fake = table + [("sub.wave", ["pulse"], "sub.pulseWidth", 0.5, 0.5)]
    d = copy.deepcopy(data)
    d["entries"] += [{"switch": "sub.wave", "option": "pulse", "partner": "sub.pulseWidth", "silent_v": 0.5,
                      "silent_x": 0.5, "status": "not run", "engine_result": None}]
    out.append(("pulse-width", "decode", text, d, fake))

    d = copy.deepcopy(data)
    d["entries"][0].update(status="proven", engine_result=None)
    out.append(("proven-no-record", "status", text, d, None))

    d = copy.deepcopy(data)
    d["entries"][0].update(status="proven", engine_result={"item": 42, "engine_commit": "0123abc",
                                                           "tests_commit": "", "date": "2026-12-16"})
    out.append(("proven-partial-record", "status", text, d, None))

    d = copy.deepcopy(data)
    d["entries"].pop()
    out.append(("entry-dropped", "json", text, d, None))

    d = copy.deepcopy(data)
    d["entries"][0]["partner"] = "noise.vowel"
    out.append(("partner-renamed", "json", text, d, None))

    out.append(("table-gone", "table", text.replace(HEAD, "**Silent partner list** (PA-9):"), data, None))

    bad_opt = [(s, opts + ["Spiral"] if s == "xy.bias" else opts, p, v, x) for s, opts, p, v, x in table]
    d = copy.deepcopy(data)
    d["entries"].insert(next(i for i, e in enumerate(d["entries"]) if e["switch"] == "xy.bias") + 3,
                        {"switch": "xy.bias", "option": "Spiral", "partner": "xy.biasAmount", "silent_v": 0.0,
                         "silent_x": 0.0, "status": "not run", "engine_result": None})
    out.append(("option-missing", "keys", text, d, bad_opt))
    return out


# ---------------------------------------------------------------- main

def write(text):
    path = os.path.join(ROOT, DATA)
    old = {}
    if os.path.exists(path):
        with open(path, encoding="utf-8") as f:
            for e in json.load(f).get("entries", []):
                old[(e.get("switch"), e.get("option"), e.get("partner"), e.get("silent_v"), e.get("silent_x"))] = e
    entries = []
    for e in expected_entries(read_table(text)):
        prev = old.get(tuple(e.values()))
        e["status"] = prev["status"] if prev else "not run"
        e["engine_result"] = prev["engine_result"] if prev else None
        entries.append(e)
    doc = {"provenance": PROVENANCE, "spec": SPEC, "clause": "PA-9", "entries": entries}
    with open(path, "w", encoding="utf-8") as f:
        json.dump(doc, f, indent=2, ensure_ascii=False)
        f.write("\n")
    print(f"silent_partners_check: wrote {DATA}, {len(entries)} entries")


def main(argv):
    with open(os.path.join(ROOT, SPEC), encoding="utf-8") as f:
        text = f.read()
    if "--write" in argv:
        write(text)
        return 0
    try:
        with open(os.path.join(ROOT, DATA), encoding="utf-8") as f:
            data = json.load(f)
    except (OSError, ValueError) as e:
        print(f"silent_partners_check: RED — {DATA} unreadable ({e})")
        return 1
    all_plants = plants(text, data)
    if "--plant" in argv:
        name = argv[argv.index("--plant") + 1] if argv.index("--plant") + 1 < len(argv) else ""
        chosen = [p for p in all_plants if p[0] == name]
        if not chosen:
            print(f"silent_partners_check: no plant {name!r}; plants: {[p[0] for p in all_plants]}")
            return 2
        _, _, t, d, tab = chosen[0]
        found, holes = check(t, d, tab)
        for line in holes + found:
            print(f"  {line}")
        print(f"silent_partners_check: {'RED' if found else 'GREEN'} — planted {name!r}")
        return 1 if found else 0
    found, holes = check(text, data)
    fails = list(found)
    for name, tag, t, d, tab in all_plants:
        got, _ = check(t, d, tab)
        if not any(g.startswith(tag + ":") for g in got):
            fails.append(f"plant {name!r} did not turn `{tag}` red (got {got})")
    for line in holes:
        print(f"  {line}")
    if fails:
        for line in fails:
            print(f"  RED {line}")
        print(f"silent_partners_check: RED — {len(fails)} finding(s)")
        return 1
    n = len(data["entries"])
    proven = sum(e["status"] == "proven" for e in data["entries"])
    print(f"silent_partners_check: GREEN — PA-9's {len(read_table(text))} rows = {n} entries in {DATA}, "
          f"each decoding exactly in double and single; {proven} proven, {n - proven} not proven; "
          f"{len(all_plants)} must-fail plants red")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
