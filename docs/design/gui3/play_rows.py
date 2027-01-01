#!/usr/bin/env python3
"""The plug-in's own rows for the 1.0 page (ADR-439): glide, LFOs, macros, effects, and the approved scope.

  python3 docs/design/gui3/play_rows.py <PAGE-NEEDS.md> <scope.json>

Reads the play lane's list of what the plug-in publishes and the scope the human approved (2026-12-31), and writes
play-rows.js beside this file. play.js turns those into the page. The engine's own new rows (oscillator 3, the tables,
sync and shape, the two filters) are in play.js, because they copy oscillator 1's rows from shell-data.js.

The effects' order comes from tools/rack/modules.json. A module that a build may lack (`optional` there, its manifest horde's own) is
read from that manifest, not from PAGE-NEEDS.md; its slot is marked `late`: the plug-in's hello says whether it is there, and brings the
option names, which are never written here.
"""
import json
import math
import pathlib
import re
import sys

HERE = pathlib.Path(__file__).resolve().parent
RACK = HERE.parents[2] / "tools" / "rack"
LOG_GLIDE = {"glide.time", "glide.rate", "glide.lag", "glide.spring"}   # glide_voice.cpp's log column


def split_options(text):
    return [o.strip() for o in text.split(",")]


def rack_slots(slots, rows):
    """Each slot's place in the chain, and the late modules' slots and rows. Slots number the shipped modules from 1, as slot_table.cpp does."""
    shipped = [m for m in json.loads((RACK / "modules.json").read_text(encoding="utf-8"))["modules"] if not m["test_only"]]
    for n, m in enumerate(shipped, 1):
        slot = next((s for s in slots if s["slot"] == n), None)
        if slot is None:
            if not (m.get("optional") and m.get("manifest_in_repo")):
                sys.exit(f"play_rows: PAGE-NEEDS.md has no slot {n} ({m['name']})")
            slot = {"slot": n, "name": m["name"], "module": m["module"], "on": False, "late": True}
            slots.append(slot)
            laws = json.loads((RACK.parents[1] / m["overlay"]).read_text(encoding="utf-8"))["keys"]
            for p in json.loads((RACK.parents[1] / m["manifest"]).read_text(encoding="utf-8"))["params"]:
                lo, hi, x, law = p["min"], p["max"], p["default"], laws[p["address"]]
                r = {"key": f"fx/{n}/{p['address']}", "label": p.get("label") or p["address"].split(".")[-1], "unit": p["unit"]}
                if law["law"] == "step":
                    r.update(law="step", n=p["steps"], d=int(x - lo), options=p["values"])
                else:
                    r.update(law=law["law"], lo=lo, hi=hi, x=x, d=(x - lo) / (hi - lo))
                rows.append({**r, "route": law["mod"]})
        elif slot["name"] != m["name"]:
            sys.exit(f"play_rows: slot {n} is {slot['name']} in PAGE-NEEDS.md and {m['name']} in the rack")
        slot["chain"] = m["chain"]


def main():
    needs, scope = (pathlib.Path(p).read_text(encoding="utf-8") for p in sys.argv[1:3])
    slot, slots, rows = None, [], []
    for line in needs.splitlines():
        m = re.match(r"\*\*Slot (\d), (\w+)\*\* \(`(\w+)`\).*default (on|off)", line)
        if m:
            slot = {"slot": int(m[1]), "name": m[2], "module": m[3], "on": m[4] == "on"}
            slots.append(slot)
            continue
        m = re.match(r"\| `([^`]+)` \| (.*?) \| (\S+) to (\S+) \| (\S+) \| (.*?) \| (.*?) \|$", line)
        if not m or m[1].startswith("osc"):
            continue
        key, label, lo, hi, default, unit, opts = m[1], m[2], float(m[3]), float(m[4]), float(m[5]), m[6].strip(), m[7].strip()
        marks = {"log", "lin", "route", "io", "io-cut", "host", "route target", "step", ""}
        flags = [] if not opts else split_options(re.sub(r".*\(([^)]*)\)$", r"\1", opts) if key.startswith("lfo") and opts.endswith(")") else opts)
        names = None
        if key.startswith("lfo"):
            body = re.sub(r"\s*\([^)]*\)$", "", opts)
            names = split_options(body) if body else None
        elif opts and not set(flags) <= marks:
            names = split_options(opts)
        r = {"key": key, "label": label, "unit": {"deg": "°"}.get(unit, "" if unit == "enum" else unit)}
        if names or flags == ["step"]:
            r.update(law="step", n=int(hi - lo) + 1, d=int(default - lo))
            if names:
                r["options"] = names
                if len(names) != r["n"]:      # Compressor Bands: 1 to 3 with two names
                    r["n"] = len(names)
                    r["d"] = 0 if default == lo else len(names) - 1
            else:
                r["lo"] = int(lo)
        else:
            law = "log" if "log" in flags or key in LOG_GLIDE else next((f for f in flags if f in ("io", "io-cut")), "lin")
            v = {"log": lambda: math.log(default / lo) / math.log(hi / lo), "io": lambda: 0.5 + default / 48,
                 "io-cut": lambda: 0.5 + default / 48}.get(law, lambda: (default - lo) / (hi - lo))()
            r.update(law=law, lo=lo, hi=hi, x=default, d=v)
        r["route"] = "route" in flags or "route target" in flags
        rows.append(r)
    rack_slots(slots, rows)
    sc = json.loads(scope)
    macros = [{"key": f"macro{i}", "label": f"Macro {i}", "unit": "%", "law": "lin", "lo": 0, "hi": 1, "x": 0, "d": 0, "route": False}
              for i in range(1, 9)]
    data = {"origin": sc["origin"], "slots": slots, "rows": rows + macros,
            "keep": sc["engine_keep"], "bake": sc["engine_bake"], "blades": sc["blades"]}
    (HERE / "play-rows.js").write_text("/* GENERATED by docs/design/gui3/play_rows.py. Do not edit. */\nwindow.HORDE_PLAY_ROWS = "
                                       + json.dumps(data, ensure_ascii=False, indent=0) + ";\n", encoding="utf-8")
    print(f"play_rows: {len(slots)} slots, {len(rows)} rows, {len(macros)} macros, {len(sc['engine_keep'])} kept engine keys")


if __name__ == "__main__":
    main()
