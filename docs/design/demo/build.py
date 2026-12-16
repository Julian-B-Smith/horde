#!/usr/bin/env python3
"""build.py: compiles horde's FX modules for the job demo (GUI-78) and writes them under $HORDE_DEMO_OUT (default ~/.cache/horde-demo, outside the tree).

WHY THIS EXISTS. The demo plays every FX module's own DSP, the code each module's repo treats as its reference:
the shipping C++ compiled to WebAssembly for Weir, Kiln (EQ and Drive), Shriek, Mangle, Echo, Scape and Bulwark,
and Sluice's JavaScript engine, which is Sluice's ratified reference (its D-062). Nothing is re-implemented here.

WHERE THE SOURCES COME FROM. Each module's ORIGIN/MAIN, exported with `git archive` into <out>/src/<repo>, never the
sibling's working tree: those sit on feature branches with work in progress, and an in-progress edit must not leak
into what the demo plays. Each module's commit is written to <out>/manifest.json beside the output.

WHAT STAYS OUT OF HORDE'S REPO. Sluice's engine is read at build time and written only under $HORDE_DEMO_OUT (default ~/.cache/horde-demo, outside the tree):
Sluice's D-094 keeps its code out of horde's public repo, and the human ruled the demo build-time only (GUI-78).
The built .wasm files are not committed either; the published demo page carries them.

The adapters in abi/ are horde's: a flat C surface over each module's own interface (prepare, resolve/setParam by
key, planar double process). Weir, Shriek, Scape and Bulwark bring their own adapters, used as they are.

    python3 docs/design/demo/build.py            # needs em++ (emscripten) and the sibling repos beside horde
    SIBLINGS=/path/to/synthetic-worlds python3 docs/design/demo/build.py
"""
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
# The output lives OUTSIDE horde's tree (default ~/.cache/horde-demo, or $HORDE_DEMO_OUT). Inside docs/design it was
# read by the lab checks that scan the folder on disk (lab_wheel_scroll_check found the page and the siblings' exported
# labs, untracked though they were), and Sluice's code is better nowhere near the public tree (GUI-78 ruling 4).
OUT = Path(os.environ.get("HORDE_DEMO_OUT", "~/.cache/horde-demo")).expanduser()
SRC = OUT / "src"
WASM = OUT / "wasm"
# The sibling repos sit beside horde. Found through git's COMMON dir (horde/.git), not this file's depth: a worktree
# under .claude/worktrees/ is deeper than the main checkout.
_COMMON = subprocess.run(["git", "-C", str(HERE), "rev-parse", "--path-format=absolute", "--git-common-dir"],
                         capture_output=True, text=True).stdout.strip()
SIBLINGS = Path(os.path.expanduser(os.environ.get("SIBLINGS", str(Path(_COMMON).parent.parent))))
EMXX = os.environ.get("EMXX", "em++")

# Shared by every build: no FMA fusing unless the module's own build fuses (Scape's does, -ffp-contract=fast, and its
# bench is built that way); STANDALONE_WASM + --no-entry gives a module an AudioWorklet can instantiate from bytes with
# no emscripten glue; fixed memory, so no view the worklet holds is ever detached by a grow.
BASE = ["-std=c++20", "-O3", "-DNDEBUG", "--no-entry", "-sSTANDALONE_WASM", "-sALLOW_MEMORY_GROWTH=0"]
FX_EXPORTS = "_fx_io,_fx_key,_fx_block,_fx_init,_fx_set,_fx_proc,_fx_reset"


def export(repo):
    """origin/main of a sibling repo into <out>/src/<repo>; returns its short hash."""
    root = SIBLINGS / repo
    if not (root / ".git").exists():
        sys.exit(f"build.py: {root} is not a git repo (set SIBLINGS to the folder holding horde's sibling repos)")
    subprocess.run(["git", "-C", str(root), "fetch", "-q", "origin"], check=False)
    rev = subprocess.run(["git", "-C", str(root), "rev-parse", "--short", "origin/main"], check=True,
                         capture_output=True, text=True).stdout.strip()
    dst = SRC / repo
    if dst.exists():
        shutil.rmtree(dst)
    dst.mkdir(parents=True)
    arc = subprocess.run(["git", "-C", str(root), "archive", "origin/main"], check=True, capture_output=True).stdout
    subprocess.run(["tar", "-x", "-C", str(dst)], input=arc, check=True)
    return rev


def emxx(repo, args, out, memory):
    root = SRC / repo
    # -ffile-prefix-map: an assert's __FILE__ would otherwise carry this machine's build path into the binary,
    # and the binary is published (doctrine: never commit or publish machine identity).
    cmd = [EMXX, *BASE, f"-sINITIAL_MEMORY={memory}", f"-ffile-prefix-map={root}=.",
           f"-ffile-prefix-map={HERE}=demo", *args, "-o", str(WASM / out)]
    print("  em++", out)
    subprocess.run(cmd, cwd=root, check=True)
    blob = (WASM / out).read_bytes()
    if re.search(rb"/(Users|home|private/tmp)/", blob):
        sys.exit(f"build.py: a machine path is inside {out}")


def sources(repo, *globs):
    root = SRC / repo
    return [str(p.relative_to(root)) for g in globs for p in sorted(root.glob(g))]


def extract_sluice():
    """Sluice's engine, ENGINE_FACTORY, cut from its lab whole (the lab writes it to run as its own toString() in a
    worklet, lab/sluice-lab.html: 'deliberately self-contained'), plus the built-in preset library's patches."""
    html = (SRC / "Sluice" / "lab" / "sluice-lab.html").read_text()
    start = html.index("function ENGINE_FACTORY()")
    # The factory ends where the lab instantiates it.
    end = html.index("var ENG = ENGINE_FACTORY()")
    body = html[start:end].rstrip()
    (OUT / "sluice-engine.js").write_text("/* Sluice's engine, ENGINE_FACTORY, from its lab at the commit in manifest.json. "
                                         "Not edited; not in horde's repo (Sluice D-094). */\n" + body + "\n")
    # The built-in preset library (PRESETLIB): data, a JS array literal with comments, so Node evaluates it (no page
    # code runs; the literal holds only objects). Each preset's patch at its stored macro values IS its sound (G-70),
    # so the demo applies the patch as it is.
    a = html.index("var PRESETLIB = [")
    b = html.index("\n];", a) + 3
    lit = html[a + len("var PRESETLIB = "):b - 1]
    js = subprocess.run(["node", "-e", "const L = (new Function('return ' + require('fs').readFileSync(0, 'utf8')))();"
                         "process.stdout.write(JSON.stringify(L.map(p => ({name: p.name, class: p.class, tags: p.tags, patch: p.patch}))))"],
                        input=lit, capture_output=True, text=True, check=True).stdout
    (OUT / "sluice-presets.json").write_text(js + "\n")
    return len(body)


LAB = HERE.parents[1] / "wavetable" / "lab" / "wavetable-lab.html"


def cut(text, start, end, what):
    a, b = text.find(start), text.find(end)
    if a < 0 or b < 0 or b <= a:
        sys.exit(f"build.py: the wavetable lab changed shape ({what}: {start[:40]!r} .. {end[:40]!r}); update the cut")
    return text[a:b]


def extract_arp():
    """The Arp's core: the engine half of the Arp lab (lab/arp-lab.html on Arp's origin/main), from its first script to
    the line where its UI begins ("/* ===== UI ====="), cut whole into window.HordeArp. The Arp is a MIDI module: it
    makes notes, and the demo's host plays them on the wavetable engine (demo-host.js)."""
    html = (OUT / "src" / "Arp" / "lab" / "arp-lab.html").read_text()
    a = html.index("\n<script>\n") + len("\n<script>\n")
    b = html.index("/* ================= UI =================")
    if not (0 < a < b):
        sys.exit("build.py: the Arp lab changed shape; update the cut")
    out = ("/* The Arp's core, cut from the Arp lab (lab/arp-lab.html) by build.py. Generated: do not edit. */\n"
           "window.HordeArp = (function () {\n" + html[a:b] + "\nreturn { ARP_PARAMS, ArpCore, simHost };\n})();\n")
    (OUT / "arp-engine.js").write_text(out)
    return len(out)


def extract_wt():
    """The wavetable engine: the engine half of horde's own wavetable lab, cut whole (so the lab stays the one source),
    wrapped with wt-api.js into window.HordeWT. Two blocks: everything from the table library to the end of the corner
    resolver, and the audio-graph section; from the second, the three functions that drove the lab's page (fetching
    Weir, starting audio into the speakers, the warning box) are taken out, and wt-api.js supplies its own."""
    html = LAB.read_text()
    a0 = html.rfind("/* =====", 0, html.index("function wtlib(){"))
    block_a = html[a0:html.index("/* ---------------- generic controls")]
    b_head = html.index("   Audio graph, workers, messages")
    b0 = html.rfind("/* =====", 0, b_head)
    b1 = html.index("\n/* =====", b_head + 200)
    block_b = html[b0:b1]
    for what, s, e in [("loadWeir", "async function loadWeir(){", "// the curve instance"),
                       ("ensureAudio", "async function ensureAudio(){", "function showWarn("),
                       ("showWarn", "function showWarn(", "const dbLin")]:
        block_b = block_b.replace(cut(block_b, s, e, what), "")
    api = (HERE / "wt-api.js").read_text()
    # GUI-87: the demo's own presets and tables, spliced in beside the lab's code (demo-presets.js says what and why)
    kit = (HERE / "kit-tables.json").read_text().strip()
    presets = (HERE / "demo-presets.js").read_text()
    if presets.count("/*KIT_TABLES*/null") != 1:
        sys.exit("build.py: demo-presets.js lost its KIT_TABLES marker")
    api = presets.replace("/*KIT_TABLES*/null", kit) + "\n" + api
    out = ("/* The wavetable engine: horde's wavetable lab's engine (docs/wavetable/lab/wavetable-lab.html, cut by build.py)"
           " wrapped by docs/design/demo/wt-api.js. Generated: do not edit. */\nwindow.HordeWT = (function () {\n"
           + block_a + "\n" + block_b + "\n" + api + "\n})();\n")
    from wt_sources import patch; out = patch(out)   # the Sub and the Noise, added to the worklet (wt_sources.py)
    from wt_voice import patch as vpatch; out = vpatch(out)   # GUI-92: mono, legato and glide (wt_voice.py)
    (OUT / "wt-engine.js").write_text(out)
    return len(out)


# The FX rows: each module's controls in GUI 3's row form, generated from what the module declares TODAY (the shell's
# vendored manifests are older), by the shell's own generator (tools/gen_gui3_controls.py read_module), so a row here
# has the shape and laws every other rack row has. Kiln and Mangle declare theirs in code (manifestJson), so their
# manifests are read from the built binaries; the others are files in their repos. `slot` is fx-chain.js's slot id;
# `strip` is what the row key carries that the adapter's key does not.
FX_SOURCES = [
    ("shriek", "Shriek", "shriek-lock", "Maw/mawcore/manifest.lock.json", ""),
    ("mangle", "Mangle", "scape-lock", "@mangle:0", ""),
    ("drive", "Kiln Drive", "scape-lock", "@kiln:1", ""),
    ("filter", "Weir", "scape-lock", "Weir/docs/fx/manifest-fxfilter.json", "fxfilter."),
    ("eq", "Kiln EQ", "scape-lock", "@kiln:0", ""),
    ("comp", "Bulwark", "bulwark-lock", "Bulwark/core/manifest.lock.json", "compressor."),
    ("echo", "Echo", "echo-params", "Echo/spec/params.json", ""),
    ("scape", "Scape", "scape-lock", "Scape/core/manifest.lock.json", ""),
]
CODE_MANIFESTS = """
const fs = require('fs'), [wasm, slot] = process.argv.slice(1);
const x = new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync(wasm)), {wasi_snapshot_preview1: new Proxy({}, {get: () => () => 0})}).exports;
x._initialize(); x.fx_init(+slot, 48000);
const p = x.fx_manifest(+slot), b = new Uint8Array(x.memory.buffer); let t = ''; for (let i = p; b[i]; i++) t += String.fromCharCode(b[i]);
process.stdout.write(t);
"""


def fx_rows():
    sys.path.insert(0, str(HERE.parents[2] / "tools"))
    import gen_gui3_controls as G
    seen = {}
    orig = G.module_row
    def module_row(src, key, *a, values=None, **k):   # keep the stored values the options stand for (Bulwark's labels)
        r = orig(src, key, *a, values=values, **k)
        if values is not None:
            seen[key] = values
        return r
    G.module_row = module_row
    rows, groups = [], []
    for slot, name, fmt, path, strip in FX_SOURCES:
        if path.startswith("@"):
            lib, n = path[1:].split(":")
            text = subprocess.run(["node", "-e", CODE_MANIFESTS, str(WASM / f"{lib}.wasm"), n], check=True,
                                  capture_output=True, text=True).stdout
            src_desc = f"{lib}.wasm fx_manifest({n})"
        else:
            text = (OUT / "src" / path).read_text()
            src_desc = path
        extra = {}
        # Bulwark's rows keep the shell's key prefix (fx.bulwark.compressor.*), which its glass screen reads
        pre = "bulwark" if slot == "comp" else slot
        src = {"format": fmt, "id": pre, "name": name, "target": "rack"}
        if fmt == "echo-params":
            src["lock"] = "lock"; extra["lock"] = (OUT / "src" / "Echo/core/manifest.lock.json").read_text()
        got = G.read_module(src, text, extra)
        if fmt == "bulwark-lock":   # the demo's Bulwark is its compressor face (the bench ABI); the limiter face waits
            got = [r for r in got if r["key"].startswith("fx.bulwark.compressor.")]
        for r in got:
            mk = r["key"][len("fx." + pre + "."):]
            r["fx_slot"], r["fx_key"] = slot, mk[len(strip):] if strip and mk.startswith(strip) else mk
            if r.get("law") == "step":
                r["fx_values"] = seen.get(r["key"]) or [r.get("lo", 0) + i for i in range(r["n"])]
            r["source"] = name + " (" + src_desc + ")"
        rows += [r for r in got if not r.get("reserved")]
        groups.append({"slot": slot, "name": name, "keys": [r["key"] for r in got if not r.get("reserved")]})
    # The host's rows: each slot's power (the rack's, not the module's), the host mix where the module has none, and
    # Sluice's two: its preset (a whole patch, PRESETLIB as it ships) and its Dry/Wet knob (globalKnobs.dryWet's law).
    sl = json.loads((OUT / "sluice-presets.json").read_text())
    host = lambda slot, key, *a, **k: dict(orig({"name": "horde demo rack", "target": "rack"},
                                                f"fx.{'bulwark' if slot == 'comp' else slot}.{key}", *a, **k),
                                           fx_slot=slot, fx_host=key, source="the demo's rack (GUI-78)")
    for g in groups:
        on = host(g["slot"], "on", "On", "", "step", "S", 0, 1, ["off", "on"], 0, "", -1, "fx." + g["slot"])
        rows.append(on); g["keys"].insert(0, on["key"])
    mix = host("comp", "mix", "Mix", "", "lin", "M", 0, 1, None, 1, "", 99, "fx.bulwark")
    rows.append(mix); next(g for g in groups if g["slot"] == "comp")["keys"].append(mix["key"])
    sk = [host("sluice", "on", "On", "", "step", "S", 0, 1, ["off", "on"], 0, "", -1, "fx.sluice"),
          host("sluice", "preset", "Preset", "", "step", "S", 0, len(sl) - 1, [p["name"] for p in sl], 0, "", 0, "fx.sluice"),
          host("sluice", "dryWet", "Dry/Wet", "", "lin", "M", 0, 1, None, 0.5, "", 1, "fx.sluice")]
    rows += sk
    groups.insert(7, {"slot": "sluice", "name": "Sluice", "keys": [r["key"] for r in sk]})
    G.module_row = orig
    (OUT / "fx-rows-raw.json").write_text(json.dumps({"rows": rows, "groups": groups}))
    return len(rows)


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    WASM.mkdir(parents=True, exist_ok=True)
    abi = HERE / "abi"
    revs = {}
    for repo in ["Weir", "Kiln", "Maw", "Mangle", "Echo", "Scape", "Bulwark", "Sluice", "Arp"]:
        revs[repo] = export(repo)
        print(f"{repo}: origin/main {revs[repo]}")

    emxx("Weir", ["-ffp-contract=off", "-fno-exceptions", "-fno-rtti", "-Iinclude", f'-DWEIR_BUILD="{revs["Weir"]}"',
                  "-sFILESYSTEM=0", "lab/weir_abi.cpp"], "weir.wasm", "16MB")
    emxx("Kiln", ["-ffp-contract=off", "-fno-exceptions", "-Icore/include",
                  f"-sEXPORTED_FUNCTIONS={FX_EXPORTS},_fx_get,_fx_manifest", "-sERROR_ON_UNDEFINED_SYMBOLS=1",
                  *sources("Kiln", "core/src/*.cpp"), str(abi / "kiln_abi.cpp")], "kiln.wasm", "16MB")
    emxx("Maw", ["-ffp-contract=off", "-Imawcore/include", "-Imawcore/third_party/foundations/include",
                 "-sEXPORTED_FUNCTIONS=_io,_nameBuf,_blockSize,_init,_setp,_rst,_proc,_lvl,_latency,_oversampled",
                 "mawcore/wasm/engine.cpp"], "shriek.wasm", "32MB")
    emxx("Mangle", ["-ffp-contract=off", "-fno-exceptions", "-Icore/include",
                    f"-sEXPORTED_FUNCTIONS={FX_EXPORTS},_fx_get,_fx_manifest", "-sERROR_ON_UNDEFINED_SYMBOLS=1",
                    *sources("Mangle", "core/src/*.cpp", "core/src/machinery/*.cpp"), str(abi / "mangle_abi.cpp")],
         "mangle.wasm", "16MB")
    emxx("Echo", ["-ffp-contract=off", "-fno-exceptions", "-Icore/include", "-Icore/third_party/foundations/include",
                  f"-sEXPORTED_FUNCTIONS={FX_EXPORTS},_fx_tempo", "-sERROR_ON_UNDEFINED_SYMBOLS=1",
                  str(abi / "echo_abi.cpp")], "echo.wasm", "32MB")
    emxx("Scape", ["-msimd128", "-ffp-contract=fast", "-Icore/include", "-Icore/third_party/foundations/include",
                   *sources("Scape", "core/src/reverb.cpp", "core/src/design.cpp", "core/src/fx_module.cpp",
                            "core/src/patch.cpp"), "tools/engine-lab/live/wasm_api.cpp"], "scape.wasm", "64MB")
    emxx("Bulwark", ["-ffp-contract=off", "-Icore/include", "-Icore/third_party/foundations/include",
                     "-sEXPORTED_FUNCTIONS=_bw_init,_bw_set,_bw_get,_bw_process,_bw_read_meters,_bw_m_in,_bw_m_out,"
                     "_bw_m_gr,_bw_m_boost,_bw_m_det,_bw_curve_gr,_bw_in_l,_bw_in_r,_bw_out_l,_bw_out_r,_bw_keybuf",
                     "-sDISABLE_EXCEPTION_CATCHING=1", "-sERROR_ON_UNDEFINED_SYMBOLS=1", "tools/wasm/bulwark_wasm.cpp"],
         "bulwark.wasm", "4MB")
    print(f"  wt-engine.js ({extract_wt()} chars)")
    print(f"  arp-engine.js ({extract_arp()} chars)")
    print(f"  fx-rows-raw.json ({fx_rows()} rows)")
    subprocess.run(["node", str(HERE / "fx_rows.mjs"), str(OUT)], check=True)
    sys.path.insert(0, str(HERE))
    import demo_data
    import page
    print("  demo-data.js (%d wavetable rows, %d FX rows)" % demo_data.make(OUT))
    n = extract_sluice()
    print(f"  sluice-engine.js ({n} chars)")
    # GUI-78 A3: each module's screen. screens/<module>_build.py reads that module's sources from <out>/src and writes
    # <out>/screens/<Name>.js (the module's renderer plus its adapter); page.py inlines every one it finds.
    (OUT / "screens").mkdir(exist_ok=True)
    for b in sorted((HERE / "screens").glob("*_build.py")):
        subprocess.run([sys.executable, str(b), str(OUT)], check=True)
        print(f"  screens: {b.name}")
    files = {p.name: p.stat().st_size for p in sorted(WASM.glob("*.wasm"))}
    (OUT / "manifest.json").write_text(json.dumps({"origin_main": revs, "wasm_bytes": files}, indent=1) + "\n")
    print(f"  horde-demo.html ({page.assemble(OUT, revs)} bytes)")
    print("wrote", OUT)


if __name__ == "__main__":
    main()
