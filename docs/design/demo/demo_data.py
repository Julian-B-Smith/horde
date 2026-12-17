"""The job demo's page data (GUI-78): GUI 3's own GUI3_DATA, with the pages fitted to the engine the demo plays.

build.py calls make(out) after it has cut the wavetable engine and generated the FX rows. It reads the shell's generated
data (docs/design/gui3/shell-data.js) and writes <out>/demo-data.js, which the demo page loads IN PLACE of shell-data.js.
Nothing in the shell's own files changes.

What changes, and why (each is the smallest change that keeps a control from lying about what it does):
  - The wavetable lab's rows (78: the wavetable, swarm, pitch and FM of both oscillators, ENV 1 and 2, the two LFO
    rates, Weir's filter, the six route depths) become engine rows with the lab's own ranges and laws. A key the
    shell already has keeps its label and block; its range and law become the lab's, because the lab's engine is
    what plays them.
  - The Osc 1 and Osc 2 pages lose their blade groups and gain Wavetable and FM groups, with a wavetable picture
    (`viz.kind = 'wt'`, drawn by demo-host.js) in place of the blade picture.
  - Filters gets Weir's filter; Mod gets ENV 2, the LFO rates and the route depths; the FX page gets the eight
    modules as the demo's rack plays them, from the rows fx_rows.mjs kept.
  - Rows the demo's engine has no use for (the SCALPEL blades, the sub's and noise's rows wt_sources.py does not play,
    ENV 3 and 4, curves, holds) stay in the data, so nothing in the shell that names them breaks, but leave every page:
    a dead control is never drawn. The Sub, Noise and Mix pages play (wt_sources.py); Ledger leaves the Set menu (the
    human, 2026-12-09); History stays, marked as a prototype page.
"""
import json
import math
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
DESIGN = HERE.parent

UNITS = {"attack": "s", "decay": "s", "release": "s", "rate": "Hz", "syncHz": "Hz", "hz": "Hz", "cutoff": "Hz",
         "fine": "cents", "envAmt": "oct", "velocity": "oct", "sustain": "%", "detune": "%", "width": "%",
         "unison": "voices", "octave": "oct", "semitone": "st", "ratio": "×", "index": "rad", "mix": "%"}
PDEF_DUMP = """
global.window = globalThis; require(process.argv[1]);
const W = window.HordeWT;
process.stdout.write(JSON.stringify([...W.PDEF].map(([k, d]) => [k, {cls: d.cls, label: d.label, law: d.law, lo: d.lo,
  hi: d.hi, def: d.def, options: d.options || null, range: d.range}])));
"""


SCREENS = {"echo": "Echo", "scape": "Scape", "shriek": "Shriek", "comp": "Bulwark"}
# GUI-78 A3: the module whose own screen each slot shows (screens/host.js); Echo and Kiln have none yet, and say so
GLASS = {"shriek": "Shriek", "mangle": "Mangle", "drive": "Kiln", "filter": "Weir", "eq": "Kiln", "comp": "Bulwark",
         "echo": "Echo", "sluice": "Sluice", "scape": "Scape"}


def ctl(key, widget, sub=None, abbr=None, live=None, role=None, short=None, size=None):
    return {"abbr": abbr, "advanced": False, "follow": None, "key": key, "live": live, "override": None, "role": role,
            "short": short, "size": size, "sub": sub, "widget": widget}


def group(gid, title, controls, tag=None, viz=None, fold=False, title_power=False):
    return {"controls": controls, "fold": fold, "follow": None, "id": gid, "master": False, "matrix": None,
            "minimized": False, "num": None, "rule": None, "screen": None, "side": False, "source": None, "strip": None,
            "tag": tag, "title": title, "titlePower": title_power, "viz": viz}


def widget_of(r):
    if r["law"] != "step":
        return "knob"
    if not r.get("options"):
        return "stepper"   # an integer range too long to list (the shell's stepped face for it)
    if r["n"] == 2 and r.get("options") == ["off", "on"]:
        return "toggle"
    return "pills" if r["n"] <= 5 else "select"


def make(out):
    sys.path.insert(0, str(DESIGN.parent.parent / "tools"))
    import gen_gui3_controls as G

    text = (DESIGN / "gui3" / "shell-data.js").read_text()
    head = text.index("window.GUI3_DATA = ") + len("window.GUI3_DATA = ")
    data = json.loads(text[head:text.rindex(";")])
    by = {r["key"]: r for r in data["params"]}

    # --- the wavetable lab's rows, in the shell's row form ---
    pdef = json.loads(subprocess.run(["node", "-e", PDEF_DUMP, str((out / "wt-engine.js").resolve())], check=True,
                                     capture_output=True, text=True).stdout)
    src = {"name": "the wavetable lab (docs/wavetable/lab)", "target": "engine"}
    lab_keys = []
    for order, (key, d) in enumerate(pdef):
        law = {"db": "dB", "int": "step"}.get(d["law"], d["law"])
        opts = d["options"]
        last = key.split(".")[-1]
        unit = UNITS.get(last, "")
        if key.startswith("mix."):
            unit = "dB"
        base = by.get(key)
        label = base["label"] if base else d["label"]
        block = base["block"] if base else key.split(".")[0]
        if law == "step" and opts is None:
            r = G.module_row(src, key, label, unit, "step", d["cls"], d["lo"], d["hi"], None, d["def"], "", order, block)
        elif law == "step":
            r = G.module_row(src, key, label, unit, "step", d["cls"], 0, len(opts) - 1, opts, d["def"], "", order, block)
        else:
            r = G.module_row(src, key, label, unit, law, d["cls"], d["lo"], d["hi"], None, d["def"], "", order, block)
        r["range_text"] = d["range"]
        r["spec"] = (base or {}).get("spec") or ""
        r["wt_lab"] = True
        if r["law"] == "step" and opts is None:
            r["wt_lo"] = d["lo"]   # the lab's value is lo + the option's index
        if base:
            base.update({k: v for k, v in r.items() if k not in ("label", "block", "order", "spec", "advanced", "pv", "rate")})
        else:
            data["params"].append(r)
            by[key] = r
        lab_keys.append(key)

    # --- the FX rows (fx_rows.mjs kept the ones the modules accept) ---
    fx = json.loads((out / "fx-rows.json").read_text())
    data["params"] = [r for r in data["params"] if r.get("target") != "rack"] + fx["rows"]
    # The demo opens with Scape (the reverb) on at its own defaults, so a first note has a room around it (GUI-78);
    # every other slot starts off. This is the demo page's default only: no module's default changes.
    scape_on = next(r for r in fx["rows"] if r["key"] == "fx.scape.on")
    scape_on.update(default_index=1, default_v=1, default_text="1")
    # ADR-430 ruling 2 (demo only): the drive modules open with their own auto-gain on, so turning up drive stops making a
    # corner much louder. A step row's on is its second option; a preset that sets the row keeps its own value.
    for k in ("fx.shriek.auto", "fx.drive.drive.autogain"):
        r = next(r for r in fx["rows"] if r["key"] == k)
        if r["law"] == "step":   # Kiln's: off | on
            r.update(default_index=1, default_v=1, default_text=r["options"][1])
        else:                    # Shriek's: 0..1, its own full auto-gain at 1
            r.update(default_v=1, default_x=r["hi"], default_text="1")
    # ADR-430 ruling 1 (GUI-88): the corner trim, a Morphable gain after the rack and before the volume, written by Match
    # corners and editable like any knob. Demo only: the instrument's key waits for the human's listen (ADR-430 (c)).
    # The dB law here is linear in dB over lo..hi, as out.level's is, so 0 dB sits at v = 0.5.
    data["params"].append({"advanced": False, "block": "out", "class": "M", "default_text": "0", "default_v": 0.5,
        "default_x": 0.0, "desc_source": "demo", "hi": 24.0, "host": False, "key": "out.trim", "label": "Corner trim",
        "label_declared": True, "law": "dB", "law_declared": True, "lo": -24.0, "neg_inf": False, "order": 17, "pv": False,
        "range_text": "−24..+24", "rate": "C", "reserved": False, "section": None, "see": None, "source": "ADR-430 (demo)",
        "spec": "A gain per corner after the FX rack, before the volume. Match corners writes it so each corner plays at the "
                "patch's median corner loudness; it morphs between corners like any level.", "target": "demo", "unit": "dB"})
    by = {r["key"]: r for r in data["params"]}

    def c(key, sub=None, **k):
        return ctl(key, widget_of(by[key]), sub, **k)

    pages = {p["id"]: p for p in data["pages"]}

    for n in (1, 2):
        o = f"osc{n}"
        viz = {"kind": "wt", "osc": n - 1, "keys": {"frame": f"{o}.wt.frame", "on": f"{o}.on", "unison": f"{o}.unison",
                                                    "spread": f"{o}.wt.frameSpread", "law": f"{o}.wt.law",
                                                    "detune": f"{o}.detune", "coupling": f"{o}.coupling"}}
        sync_ratio = {"key": f"{o}.wt.syncIn", "is": ["× pitch"]}
        sync_hz = {"key": f"{o}.wt.syncIn", "is": ["Hz"]}
        fm_on = {"key": f"{o}.fm.index", "not": []}
        p = pages[o]
        p["viz"] = viz
        p["groups"] = [
            group(f"{o}/osc", f"Osc {n}", [
                c(f"{o}.on", role="power"), c(f"{o}.unison", "Swarm", abbr="UNI"), c(f"{o}.detune", "Swarm", abbr="DET"),
                c(f"{o}.coupling", "Swarm", abbr="CPL"), c(f"{o}.width", "Swarm", abbr="WID"),
                c(f"{o}.octave", "Pitch", abbr="OCT"), c(f"{o}.semitone", "Pitch", abbr="SEMI"), c(f"{o}.fine", "Pitch", abbr="FINE"),
                c(f"mix.{o}", "Level", abbr="LVL")], title_power=False),
            group(f"{o}/wavetable", "Wavetable", [
                c(f"{o}.wt.frame", "Read", abbr="FRM"), c(f"{o}.wt.frameSpread", "Read", abbr="FSPR"),
                c(f"{o}.wt.law", "Read", abbr="BLND"),
                c(f"{o}.wt.syncIn", "Sync", abbr="SYNC"), c(f"{o}.wt.sync", "Sync", abbr="RAT", live=sync_ratio),
                c(f"{o}.wt.syncHz", "Sync", abbr="HZ", live=sync_hz), c(f"{o}.wt.syncSoft", "Sync", abbr="SOFT"),
                c(f"{o}.wt.window", "Warp", abbr="WIN"), c(f"{o}.wt.asym", "Warp", abbr="ASYM"), c(f"{o}.wt.bend", "Warp", abbr="BEND")],
                tag="16 frames × 1,024 harmonics"),
            group(f"{o}/fm", "FM / PM", [
                c(f"{o}.fm.source", "Modulator", abbr="SRC"), c(f"{o}.fm.type", "Modulator", abbr="TYPE"),
                c(f"{o}.fm.shape", "Modulator", abbr="SHP"), c(f"{o}.fm.rateUnit", "Rate", abbr="UNIT"),
                c(f"{o}.fm.ratio", "Rate", abbr="RAT", live={"key": f"{o}.fm.rateUnit", "is": ["Ratio"]}),
                c(f"{o}.fm.hz", "Rate", abbr="HZ", live={"key": f"{o}.fm.rateUnit", "is": ["Fixed Hz"]}),
                c(f"{o}.fm.index", "Depth", abbr="IDX"), c(f"{o}.fm.mix", "Depth", abbr="MIX"),
                c(f"{o}.fm.members", "Depth", abbr="PER")]),
        ]
        del fm_on
        p["status"] = "designed"
        p["note"] = (f"Osc {n} reads a wavetable: 16 frames, each a band-limited cycle of 1,024 harmonics, read by "
                     "every member of the oscillator's swarm. Each morph corner has its own table, and the tables "
                     "blend as the morph moves (the lab's spectral blend).")

    # Filters: Weir's SVF 12, one per voice
    pages["filters"].update(status="designed", note="Weir's SVF 12 on every voice: a 2-pole state-variable filter, "
                            "Weir's own C++ compiled to WebAssembly. Ring adds Weir's resonant ring.", groups=[
        group("filters/weir", "Filter", [c("filter.mode", abbr="MODE"), c("filter.cutoff", "Cutoff", abbr="CUT"),
                                         c("filter.keytrack", "Cutoff", abbr="KEY"), c("filter.envAmt", "Cutoff", abbr="ENV"),
                                         c("filter.velocity", "Cutoff", abbr="VEL"), c("filter.resonance", "Tone", abbr="RES"),
                                         c("filter.ring", "Tone", abbr="RING")], tag="Weir · SVF 12")])

    # Mod: ENV 2 (the lab's modulation envelope), the LFO rates, the route depths
    adsr = lambda e: [c(f"{e}.attack", abbr="A"), c(f"{e}.decay", abbr="D"), c(f"{e}.sustain", abbr="S"), c(f"{e}.release", abbr="R")]
    for i in range(1, 7):
        by[f"mod.r{i}.depth"]["label"] = f"Route {i}"
    pages["mod"].update(status="designed", note="ENV 2, the two drawn LFOs and the six routes come with each preset; the "
                        "knobs here set ENV 2, the LFO rates and each route's depth.", groups=[
        group("mod/env2", "ENV 2", adsr("env2")),
        group("mod/lfo", "LFOs", [c("lfo1.rate", abbr="LFO 1"), c("lfo2.rate", abbr="LFO 2")]),
        group("mod/routes", "Routes", [c(f"mod.r{i}.depth", abbr=f"R{i}") for i in range(1, 7)], tag="depth")])

    # Main: ENV 1's four stages and the level; the deck's tabs that the demo's engine plays
    main = pages["main"]
    # GUI-92: voicing and glide. voice.mode is the instrument's own row (SPEC-ENGINE VO-6); the glide rows are the demo's,
    # the legacy glide core's parameters (src/glide_core.h, ADR-103, ADR-111) under demo keys, because horde's pitch system
    # (B504, RC-3) has no rows yet. wt_voice.py plays them. They hold a value per corner like every other row (S steps,
    # M blends), so a patch can glide at one corner and not another; no preset sets them, so a load leaves them as they are.
    def demo_row(key, label, cls, spec, options=None, default=0, law="lin", lo=0.0, hi=1.0, unit="", fmt=None, order=0):
        r = {"advanced": False, "block": "glide", "class": cls, "desc_source": "demo", "host": False, "key": key,
             "label": label, "label_declared": True, "law_declared": True, "order": order, "pv": False, "rate": "C",
             "reserved": False, "section": "demo", "see": None, "source": "demo", "spec": spec, "target": "demo", "unit": unit}
        if options:
            r.update(law="step", n=len(options), options=options, default_index=default, default_text=options[default],
                     default_v=default / (len(options) - 1), range_text=", ".join(options))
        else:
            v = {"log": lambda x: math.log(x / lo) / math.log(hi / lo), "pow": lambda x: math.sqrt((x - lo) / (hi - lo))}.get(
                law, lambda x: (x - lo) / (hi - lo))(default)
            r.update(law=law, lo=lo, hi=hi, default_x=default, default_v=v, neg_inf=False,
                     default_text=(fmt or "{:g}").format(default) + (" " + unit if unit else ""),
                     range_text=f"{lo:g} to {hi:g}{' ' + unit if unit else ''}, {law}")
        return r

    names = ["C", "C♯", "D", "E♭", "E", "F", "F♯", "G", "A♭", "A", "B♭", "B"]
    # the legacy scale list, names and masks as src/gui/gui2.html's SCALES (copied from bend-lab.html)
    scales = [("major (ionian)", [0, 2, 4, 5, 7, 9, 11]), ("natural minor", [0, 2, 3, 5, 7, 8, 10]),
              ("harmonic minor", [0, 2, 3, 5, 7, 8, 11]), ("melodic minor", [0, 2, 3, 5, 7, 9, 11]),
              ("dorian", [0, 2, 3, 5, 7, 9, 10]), ("phrygian", [0, 1, 3, 5, 7, 8, 10]), ("lydian", [0, 2, 4, 6, 7, 9, 11]),
              ("mixolydian", [0, 2, 4, 5, 7, 9, 10]), ("locrian", [0, 1, 3, 5, 6, 8, 10]),
              ("major pentatonic", [0, 2, 4, 7, 9]), ("minor pentatonic", [0, 3, 5, 7, 10]), ("blues", [0, 3, 5, 6, 7, 10]),
              ("whole tone", [0, 2, 4, 6, 8, 10]), ("diminished (h-w)", [0, 1, 3, 4, 6, 7, 9, 10]),
              ("phrygian dominant", [0, 1, 4, 5, 7, 8, 10]), ("hirajoshi", [0, 2, 3, 7, 8]), ("in-sen", [0, 1, 5, 7, 10])]
    glide_rows = [
        demo_row("glide.law", "Glide", "S", "How a note's pitch travels to it: off (it jumps), constant time (every glide "
                 "takes the same time), constant rate (semitones per second, so a far note takes longer), lag (a one-pole, "
                 "fast then slow) or spring (true inertia: it overshoots and rings). The legacy instrument's four laws.",
                 options=["off", "time", "rate", "lag", "spring"]),
        demo_row("glide.time", "Time", "M", "Constant time: how long every glide takes.", law="log", lo=5, hi=1500,
                 default=120, unit="ms"),
        demo_row("glide.rate", "Rate", "M", "Constant rate: semitones per second.", law="log", lo=0.5, hi=200, default=24,
                 unit="st/s"),
        demo_row("glide.lag", "Lag", "M", "Lag: the one-pole's time constant (63 % of the way there).", law="log", lo=1,
                 hi=2000, default=60, unit="ms"),
        demo_row("glide.spring", "Spring", "M", "Spring: how fast it rings.", law="log", lo=0.5, hi=20, default=4,
                 unit="Hz"),
        demo_row("glide.damping", "Damping", "M", "Spring: 0 rings on, 1 arrives with no overshoot.", default=0.6),
        demo_row("glide.distance", "Distance", "M", "Spring: how the overshoot grows with the distance travelled; 1 is "
                 "the same overshoot for every interval, above 1 a far leap overshoots more.", hi=2, default=1),
        demo_row("glide.from", "From", "S", "When a note glides: held (only while another key is down, classic legato), "
                 "ringing (while another note still sounds, its release included) or always (from the last note, after "
                 "silence too). In poly every new note glides from the nearest note of the one before.",
                 options=["held", "ringing", "always"]),
        demo_row("glide.quantize", "Quantize", "S", "Snaps the pitch you hear to steps while the glide travels underneath: "
                 "chromatic (semitones) or the scale. A spring with quantize lands its overshoot on the grid.",
                 options=["off", "chromatic", "scale"]),
        demo_row("glide.scale", "Scale", "S", "The scale Quantize uses. The note you play is always allowed, so a note "
                 "outside the scale is never retuned.", options=[n for n, _ in scales]),
        demo_row("glide.root", "Root", "S", "The scale's root.", options=names),
        demo_row("glide.hysteresis", "Stick", "M", "How many cents the next step must win by before the pitch moves to "
                 "it, so a glide resting near a boundary does not flicker.", hi=50, default=8, unit="c"),
        demo_row("glide.stepTime", "Step time", "M", "The shortest time between two steps: 0 follows the glide; longer "
                 "turns it into a run of notes.", law="pow", hi=500, default=0, unit="ms"),
    ]
    for i, r in enumerate(glide_rows):
        r["order"] = i
    glide_rows[9]["masks"] = [m for _, m in scales]
    data["params"].extend(glide_rows)
    by.update({r["key"]: r for r in glide_rows})
    law_is = lambda *opts: {"key": "glide.law", "is": list(opts)}
    quant_on = {"all": [{"key": "glide.law", "not": ["off"]}, {"key": "glide.quantize", "not": ["off"]}]}
    glide_group = group("settings/glide", "Glide", [c("voice.mode", "Voicing", abbr="VOIC"),
                          c("glide.law", "Travel", abbr="LAW"), c("glide.time", "Travel", abbr="TIME", live=law_is("time")),
                          c("glide.rate", "Travel", abbr="RATE", live=law_is("rate")),
                          c("glide.lag", "Travel", abbr="LAG", live=law_is("lag")),
                          c("glide.spring", "Travel", abbr="HZ", live=law_is("spring")),
                          c("glide.damping", "Travel", abbr="DAMP", live=law_is("spring")),
                          c("glide.distance", "Travel", abbr="DIST", live=law_is("spring")),
                          c("glide.from", "From", abbr="FROM", live={"key": "glide.law", "not": ["off"]}),
                          c("glide.quantize", "Quantize", abbr="QNT", live={"key": "glide.law", "not": ["off"]}),
                          c("glide.scale", "Quantize", abbr="SCL",
                            live={"all": [{"key": "glide.law", "not": ["off"]}, {"key": "glide.quantize", "is": ["scale"]}]}),
                          c("glide.root", "Quantize", abbr="ROOT",
                            live={"all": [{"key": "glide.law", "not": ["off"]}, {"key": "glide.quantize", "is": ["scale"]}]}),
                          c("glide.hysteresis", "Quantize", abbr="STCK", live=quant_on),
                          c("glide.stepTime", "Quantize", abbr="STEP", live=quant_on)], tag="legacy laws")
    main["groups"] = [group("main/voice", "Voice", [c("out.level"), c("out.trim"), c("voice.polyphony")]),
                      group("main/env1", "ENV 1", adsr("env1"))]
    tabs = []
    for t in main["deck"]["tabs"]:
        if t["id"] in ("osc1", "osc2"):
            o = t["id"]
            t = dict(t, rows=[[f"{o}.on", f"{o}.unison", f"{o}.detune", f"{o}.coupling"],
                              [f"{o}.wt.frame", f"{o}.wt.frameSpread", f"{o}.wt.sync", f"{o}.wt.window", f"{o}.wt.asym", f"{o}.wt.bend"],
                              [f"{o}.fm.index", f"{o}.fm.ratio", f"mix.{o}"]])
        elif t["id"] == "sub":
            t = dict(t, rows=[["sub.on", "sub.wave", "sub.octave", "sub.pan"]])
        elif t["id"] == "noise":
            t = dict(t, rows=[["noise.on", "noise.type", "noise.colour", "noise.pan"]])
        elif t["id"] == "filter":
            t = {"id": "filter", "label": "Filter", "source": "filters",
                 "rows": [["filter.mode", "filter.cutoff", "filter.resonance", "filter.ring"],
                          ["filter.keytrack", "filter.envAmt", "filter.velocity"]]}
        elif t["id"] == "bend":
            # GUI-92: GUI 3's Bend tab is a mock until the pitch system's rows land (B504, B586); the demo has no pitch wheel,
            # so the tab carries the voicing and the glide, and says so in its label. A deck row is the control its source page's groups
            # hold, and the deck shows that page's first picture: Settings holds the Glide group and has no picture.
            t = {"id": "bend", "label": "Glide", "source": "settings",
                 "rows": [["voice.mode", "glide.law", "glide.from"],
                          ["glide.time", "glide.rate", "glide.lag", "glide.spring", "glide.damping", "glide.distance"]]}
        elif t["id"] == "scale":
            t = {"id": "scale", "label": "Scale", "source": "settings",
                 "rows": [["glide.quantize", "glide.scale", "glide.root"], ["glide.hysteresis", "glide.stepTime"]]}
        elif t["id"] == "voice":
            t = dict(t, rows=[["mix.osc1", "mix.osc2", "mix.sub", "mix.noise"]])
        tabs.append(t)
    main["deck"]["tabs"] = tabs

    # Dashboard: the two oscillators, with their wavetable pictures
    dash = pages["dashboard"]
    dash["groups"] = [g for g in dash["groups"] if g["title"] in ("Osc 1", "Osc 2")]
    for g in dash["groups"]:
        o = "osc1" if g["title"] == "Osc 1" else "osc2"
        g["viz"] = pages[o]["viz"]
        g["controls"] = [c(f"{o}.on", role="power"), c(f"mix.{o}", size="utility"), c(f"{o}.wt.frame", size="utility"),
                         c(f"{o}.detune", size="utility"), c(f"{o}.wt.sync", size="utility"), c(f"{o}.fm.index", size="utility")]

    # Sub and Noise (wt_sources.py): the rows the worklet plays stay on their pages, the rest leave (a dead control is
    # never drawn). The envelope menus offer ENV 1 and ENV 2, the two the engine has. What stays off: the sub's voice mode and
    # Mono follows (SN-7's one-sub-for-the-instrument is not a per-voice row) and the reserved rows (pitch mode, stream, the
    # sampler's), which are not host parameters; the shell's own live-when table (PA-8) greys what is idle.
    sub_keep = {"sub.on", "mix.sub", "sub.pan", "sub.mute", "sub.solo", "sub.env", "sub.wave", "sub.pulseWidth",
                "sub.softness", "sub.bumpHarmonic", "sub.bumpAmount", "sub.bumpPhase", "sub.bump2Harmonic",
                "sub.bump2Amount", "sub.bump2Phase", "sub.octave", "sub.order", "sub.semitones", "sub.pitch", "sub.fine",
                "sub.startPhase", "sub.keytrack", "sub.erode", "sub.drive", "sub.crunch", "sub.character", "sub.tone"}
    noise_keep = {"noise.on", "mix.noise", "noise.mute", "noise.solo", "noise.env", "noise.type", "noise.density",
                  "noise.rate", "noise.length", "noise.lfsrKeytrack", "noise.colour", "noise.pitch", "noise.pan",
                  "noise.resonator", "noise.feedback", "noise.whisper", "noise.vowel", "noise.wind", "noise.gust",
                  "noise.filter", "noise.cutoff", "noise.resonance", "noise.keytrack", "noise.spread"}
    for k in ("sub.env", "noise.env"):
        by[k].update(options=["ENV 1", "ENV 2"], n=2, range_text="ENV 1, ENV 2")
    lab_set = set(lab_keys)
    for pid, keep in (("sub", sub_keep), ("noise", noise_keep)):
        pg = pages[pid]
        for g in pg["groups"]:
            g["controls"] = [x for x in g["controls"] if x["key"] in keep or (x["key"].startswith("env") and x["key"] in lab_set)]
            for x in g["controls"]:
                if x["key"] in ("sub.env", "noise.env"):
                    x["short"] = ["ENV1", "ENV2"]
        pg["groups"] = [g for g in pg["groups"] if g["controls"]]
        pg["note"] = ("Plays: mixed with the oscillators before the amp envelope and Weir's filter. " +
                      ("Every row plays but the mono voice mode and Mono follows (SN-7)." if pid == "sub" else
                       "Every row plays; the reserved sampler rows are not host parameters."))
    pages["mix"]["note"] = ("The four sources' level, on, mute and solo play. The meters, the flow picture and the scope under "
                            "the strips are the shell's MOCK until the demo's engine reports levels.")

    # (Mix: its meters stay the stub's, labelled MOCK by the page itself)
    pages["settings"]["groups"][0]["controls"] = [c("voice.polyphony")]
    pages["settings"]["groups"].insert(1, glide_group)   # GUI-92: also the Glide and Scale tabs' rows on Main

    # FX: the demo's rack, in the order it plays
    fxp = pages["fx"]
    kinds = {"shriek": "Saturator", "mangle": "Crush", "drive": "Drive", "filter": "Filter", "eq": "EQ",
             "comp": "Compressor", "echo": "Delay", "sluice": "FX network", "scape": "Reverb"}
    fx_groups = []
    for i, g in enumerate(fx["groups"]):
        ctls = []
        for k in g["keys"]:
            r = by[k]
            parts = r.get("fx_key", r.get("fx_host", "")).split(".")
            sub = None if r.get("fx_host") else (".".join(parts[:-1]) or None)
            ctls.append(ctl(k, widget_of(r), sub, role="power" if r.get("fx_host") == "on" else None))
        gr = group(f"fx/{g['slot']}", g["name"], ctls, tag=f"SLOT {i + 1} · {kinds[g['slot']]}", fold=True)
        gr["screen"] = SCREENS.get(g["slot"])   # the bundle's glass screen, for the four modules it draws one for
        gr["glass"] = GLASS[g["slot"]]
        fx_groups.append(gr)
    fxp.update(groups=fx_groups, status="designed",
               note="Nine slots, eight modules, each running its own reference C++ compiled to WebAssembly (Sluice's "
                    "lab engine in JavaScript). Switch a slot on with its power; each module mixes itself, except Weir "
                    "and Bulwark, whose mix the rack applies.")

    # The menus: Ledger leaves Set; History stays, marked
    for nav in data["nav"]:
        nav["pages"] = [p for p in nav["pages"] if p != "ledger"]
    data["nav"] = [nav for nav in data["nav"] if nav["pages"]]
    # The pages the demo wires get notes that say what is live; the shell's own notes say MOCK, true of the shell alone
    # GUI-90 (the human, 2026-12-15: "There needs to be a way to turn on chord without the chord being audible (i.e. have
    # it just drive directly into the arp)"): Chord sound, a demo row beside the Arp's three switches. At "arp only" the
    # host drops the chord stage's own notes (stream "chord", demo-host.js arpFire) while the arp still reads the chord
    # set (the Arp's SPEC 14 H'). The Arp's core is not touched; the row is the demo's (target "demo", not the Arp's manifest).
    ch = next(r for r in data["params"] if r["key"] == "arp.chord_enabled")
    heard_row = dict(ch, key="arp.chord_heard", label="Chord sound", options=["heard", "arp only"], range_text="heard, arp only",
                     default_index=0, default_text="heard", default_v=0.0, target="demo", host=False, source="demo",
                     section="demo", desc_source="demo", order=ch["order"] + 0.5,
                     spec="heard: the chord stage's notes sound; arp only: they feed the arp and are not played")
    data["params"].insert(data["params"].index(ch) + 1, heard_row)
    for g in pages["arp"]["groups"]:
        ks = [x["key"] for x in g["controls"]]
        if "arp.chord_enabled" in ks:
            g["controls"].insert(ks.index("arp.chord_enabled") + 1, ctl("arp.chord_heard", "toggle", abbr="CSND"))
    sw = pages["arp"]["form"]["switches"]
    sw.insert(sw.index("arp.chord_enabled") + 1, "arp.chord_heard")
    pages["arp"]["note"] = ("Plays. Switch Arp module on, then hold a chord: your keys go through the Arp's own core (cut "
                            "from its lab at build time) and its notes play the wavetable engine at 120 bpm. The piano "
                            "roll above Order is still the shell's sample picture, not the notes you hear.")
    pages["random"]["note"] = ("Plays. Randomize patch writes the oscillators, envelopes and the rack's modules through the "
                               "same device as every knob, so a draw is heard at once and Undo takes it back. FX routing "
                               "has nothing to reach in this demo.")
    hist = pages["history"]
    hist["note"] = "PROTOTYPE PAGE. " + (hist.get("note") or "")
    data["pages"] = [p for p in data["pages"] if p["id"] != "ledger"]

    data["demo"] = {"lab_keys": lab_keys, "fx_refused": fx["refused"]}
    # GUI-95 A3: the lead's silent-partner table (PA-9, ADR-432 A1, GN-69), read as data and never edited here. It is a
    # lead-owned file; until it reaches main the demo falls back to its own mirror (demo-host.js, SILENT_PARTNERS).
    sp = DESIGN.parent.parent / "specs" / "silent-partners.json"
    data["silentPartners"] = ({"source": "specs/silent-partners.json", "entries": json.loads(sp.read_text())["entries"]}
                              if sp.exists() else None)
    js = ("/* GENERATED by docs/design/demo/build.py (demo_data.py) from GUI 3's shell-data.js, the wavetable lab's rows and\n"
          "   the FX modules' manifests. The job demo loads this in place of shell-data.js (GUI-78). Do not edit. */\n"
          "window.GUI3_DATA = " + json.dumps(data, ensure_ascii=False) + ";\n")
    (out / "demo-data.js").write_text(js)
    return len(lab_keys), len(fx["rows"])
