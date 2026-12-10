#!/usr/bin/env python3
"""build.py: compiles horde's FX modules for the job demo (GUI-78) and writes them under build/ (gitignored).

WHY THIS EXISTS. The demo plays every FX module's own DSP, the code each module's repo treats as its reference:
the shipping C++ compiled to WebAssembly for Weir, Kiln (EQ and Drive), Shriek, Mangle, Echo, Scape and Bulwark,
and Sluice's JavaScript engine, which is Sluice's ratified reference (its D-062). Nothing is re-implemented here.

WHERE THE SOURCES COME FROM. Each module's ORIGIN/MAIN, exported with `git archive` into build/src/<repo>, never the
sibling's working tree: those sit on feature branches with work in progress, and an in-progress edit must not leak
into what the demo plays. Each module's commit is written to build/manifest.json beside the output.

WHAT STAYS OUT OF HORDE'S REPO. Sluice's engine is read at build time and written only under build/ (gitignored):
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
OUT = HERE / "build"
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
    """origin/main of a sibling repo into build/src/<repo>; returns its short hash."""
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


def main():
    OUT.mkdir(exist_ok=True)
    WASM.mkdir(parents=True, exist_ok=True)
    abi = HERE / "abi"
    revs = {}
    for repo in ["Weir", "Kiln", "Maw", "Mangle", "Echo", "Scape", "Bulwark", "Sluice"]:
        revs[repo] = export(repo)
        print(f"{repo}: origin/main {revs[repo]}")

    emxx("Weir", ["-ffp-contract=off", "-fno-exceptions", "-fno-rtti", "-Iinclude", f'-DWEIR_BUILD="{revs["Weir"]}"',
                  "-sFILESYSTEM=0", "lab/weir_abi.cpp"], "weir.wasm", "16MB")
    emxx("Kiln", ["-ffp-contract=off", "-fno-exceptions", "-Icore/include",
                  f"-sEXPORTED_FUNCTIONS={FX_EXPORTS},_fx_get", "-sERROR_ON_UNDEFINED_SYMBOLS=1",
                  *sources("Kiln", "core/src/*.cpp"), str(abi / "kiln_abi.cpp")], "kiln.wasm", "16MB")
    emxx("Maw", ["-ffp-contract=off", "-Imawcore/include", "-Imawcore/third_party/foundations/include",
                 "-sEXPORTED_FUNCTIONS=_io,_nameBuf,_blockSize,_init,_setp,_rst,_proc,_lvl,_latency,_oversampled",
                 "mawcore/wasm/engine.cpp"], "shriek.wasm", "32MB")
    emxx("Mangle", ["-ffp-contract=off", "-fno-exceptions", "-Icore/include",
                    f"-sEXPORTED_FUNCTIONS={FX_EXPORTS},_fx_get", "-sERROR_ON_UNDEFINED_SYMBOLS=1",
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
    n = extract_sluice()
    print(f"  sluice-engine.js ({n} chars)")
    files = {p.name: p.stat().st_size for p in sorted(WASM.glob("*.wasm"))}
    (OUT / "manifest.json").write_text(json.dumps({"origin_main": revs, "wasm_bytes": files}, indent=1) + "\n")
    print("wrote", OUT)


if __name__ == "__main__":
    main()
