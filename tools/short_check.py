#!/usr/bin/env python3
"""short_check -- is this build safe and sound enough to listen to? One to two minutes, one line a check (ADR-439).

UNWIRED: it needs a built plug-in, which takes an engine commit and minutes to make, and it is run by hand on every change

  tools/engine-preview/build.sh <engine commit> --play
  python3 tools/short_check.py [<build folder>] [--patch <preset number | saved state file>]... [--jobs 4]
  python3 tools/short_check.py --prove       plants a fault for each audio check; every one must turn it red
  python3 tools/short_check.py --learn       after listening: this build's levels and click events become the known ones
  python3 tools/short_check.py --plant click:note      one of the faults in PLANTS, on two presets

With no folder: the newest play build under HORDE_PREVIEW_OUT. With no patch: every preset in the bank. Exit 0 all
green, 1 a check is red, 2 it couldn't run. Details of every red are printed under its line; the whole run, with the CPU
count, is written to short-check.json in the build folder.

  Every patch plays a four-note chord and a single held note, each with its release. Every check judges both but
  reload and blocks, which compare the chord.
  sound       in each channel the level over the held part is no more than 6 dB under what known_levels.json has for that
              preset, and never under the floor in short_probe.cpp. A patch it doesn't list has the floor alone, and the line
              counts those. One panned hard to one side reads red
  clicks      no more click events, and no worse a one, than known_clicks.json has for that preset. A gate, a crush or a
              detuned stack makes events of its own (tools/click_detector.mjs), so the known ones aren't all clicks, nor
              all innocent. A patch it doesn't list is allowed none. The chord is judged coarsely, since the detector
              follows one pitch: on 2026-12-29 it saw a half-scale click in all 99 presets' chords, one a tenth of the
              chord's peak in 27
  numbers     no sample that isn't a number, before the plug-in's own guard zeroes it
  loudness    with the master limiter out, the peak and the loudest 100 ms are under the limits in short_probe.cpp, and the
              guard never muted it, limiter in or out
  allocation  the audio thread never calls the allocator, a preset change under held notes included
  reload      edited, saved and opened in a new instance, it plays the same samples and saves the same bytes
  blocks      the same samples at block sizes 1, 97, 512 and 1024
  guard       the trip guard mutes a burst, says so, survives nothing it shouldn't, and clears clean
  bundles     the three formats are signed and carry the frozen identity of the plug-in their file name says they are
              (tools/product_identity_check.py): CLAP id, bundle identifiers, AU codes
  sources     no private name, home path or user name in the tracked files
  cpu         instructions a sample and share of a core at 8 and 16 voices. Reported, never red: the ratchet is elsewhere.
              On a busy or niced run the share reads several times too high; the instructions hardly move

The CPU count runs alone, after everything else has finished; the rest runs side by side. This is the quick check, not
the full one: that is `build.sh` without --play (smoke.cpp and its must-fail builds) and `./verify full`.
"""
import argparse
import glob
import json
import os
import pathlib
import plistlib
import statistics
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor

from product_identity_check import FROZEN

ROOT = pathlib.Path(__file__).resolve().parent.parent
KNOWN_CLICKS = ROOT / "tools" / "engine-preview" / "known_clicks.json"
KNOWN_LEVELS = ROOT / "tools" / "engine-preview" / "known_levels.json"   # preset: the chord's and the note's quieter channel, dBFS
QUIETER_DB = 6   # a change of voicing moves a level a few dB; a dead layer, a lost note or a broken gain moves it more
AUDIO = ["sound", "clicks", "numbers", "loudness", "allocation", "reload", "blocks"]
# What each plant must turn red, and nothing about the others: a burst is rightly loud, muted and clicking at once. The
# ones that can live in one render go in each alone, so each render is shown to be judged.
PLANTS = {f"{fault}:{render}": check for render in ("chord", "note")
          for fault, check in (("silence", "sound"), ("right", "sound"), ("quiet", "sound"), ("cut", "sound"), ("click", "clicks"), ("burst", "loudness"), ("nan", "numbers"))}
PLANTS |= {"alloc": "allocation", "state": "reload", "blocks": "blocks"}
CLICKS_JS = """
import { readFileSync } from 'node:fs';
const { detectClicks, readWav } = await import(process.argv.pop());   // last: first, the detector would take it for a call to its own CLI
for (const file of process.argv.slice(1)) {
  let out;
  try {
    const { sr, chans } = readWav(readFileSync(file));
    out = chans.flatMap((x, c) => detectClicks(x, sr).map(e => ({ channel: c, seconds: e.sample / sr, score: e.score })));
  } catch (e) { out = String(e.message || e); }
  console.log(JSON.stringify({ file, out }));
}
"""


def run(cmd, **kw):
    return subprocess.run([str(c) for c in cmd], capture_output=True, text=True, **kw)


def newest_build():
    out = os.environ.get("HORDE_PREVIEW_OUT") or os.path.join(os.environ.get("TMPDIR", "/tmp"), "horde-engine-preview")
    builds = [b for b in glob.glob(os.path.join(out, "build-*-play")) if os.path.exists(os.path.join(b, "preview-short-probe"))]
    return max(builds, key=lambda b: os.path.getmtime(os.path.join(b, "preview-short-probe")), default=None)


class Report:
    def __init__(self):
        self.lines, self.red = {}, []

    def add(self, check, bad, summary):
        """One line; `bad` is a list of what is wrong, empty when green."""
        self.lines[check] = {"ok": not bad, "summary": summary, "red": bad}
        print(f"{'ok ' if not bad else 'RED'} {check:<11}{summary}", flush=True)
        for b in bad[:12]:
            print(f"      {b}")
        if len(bad) > 12:
            print(f"      and {len(bad) - 12} more")
        if bad:
            self.red.append(check)


def rows(text):
    """The probe's lines: check, ok or RED, patch, figures."""
    return [r for r in (line.split("\t") for line in text.splitlines()) if len(r) == 4]


def known(path):
    return json.loads(path.read_text(encoding="utf-8"))


def levels(figures):
    """The probe's sound line: the quieter channel of the chord and of the note."""
    w = figures.split()
    return [min(float(x) for x in w[w.index(which) + 1:][:2]) for which in ("chord", "note")]


def audio(probe, clap, patches, names, jobs, plant=None):
    """Every audio check on every patch: {check: [(ok, patch, figures)]}, and what stopped a run."""
    found, broken = {c: [] for c in AUDIO}, []
    extra = ["--plant", plant] if plant else []
    known_levels, known_clicks = known(KNOWN_LEVELS), known(KNOWN_CLICKS)
    with tempfile.TemporaryDirectory() as wavs, ThreadPoolExecutor(jobs) as pool:
        ran = list(pool.map(lambda k: run([probe, "--audio", clap, wavs, f"{k}/{jobs}", *extra, *patches]), range(jobs)))
        for r in ran:
            if r.returncode not in (0, 1):
                broken.append(f"the probe stopped with {r.returncode}: {r.stderr.strip()[-300:]}")
            for check, verdict, patch, figures in rows(r.stdout):
                ok = verdict == "ok"
                if check == "sound" and patch in known_levels and "chord" in figures:
                    for which, now, had in zip(("chord", "note"), levels(figures), known_levels[patch]):
                        if now < had - QUIETER_DB:
                            ok, figures = False, f"{figures}; the {which} was {had}"
                found[check].append((ok, patch, figures))
        files = sorted(glob.glob(os.path.join(wavs, "*.wav")))
        shares = [files[k::jobs] for k in range(jobs) if files[k::jobs]]
        judged = list(pool.map(lambda s: run(["node", "--input-type=module", "-e", CLICKS_JS, *s, ROOT / "tools" / "click_detector.mjs"]), shares))
        for r in judged:
            if r.returncode:
                broken.append("the click detector stopped: " + r.stderr.strip()[-300:])
            for line in r.stdout.splitlines():
                one = json.loads(line)
                name, render = os.path.basename(one["file"])[:-4].rsplit(".", 1)
                name = names.get(name, name) + (" [chord]" if render == "chord" else "")
                if isinstance(one["out"], str):
                    found["clicks"].append((False, name, one["out"]))
                    continue
                count, worst = len(one["out"]), max((round(e["score"], 1) for e in one["out"]), default=0)
                had, had_worst = known_clicks.get(name, (0, 0))
                text = f"{count} event(s), worst score {worst}; known {had}, {had_worst}"
                if count:
                    text += f"; first at {min(e['seconds'] for e in one['out']):.4f} s"
                found["clicks"].append((count <= had and worst <= 1.25 * had_worst, name, text))
    for check in AUDIO:
        due = len(patches) * (2 if check == "clicks" else 1)   # its chord and its note
        if len(found[check]) < due:
            broken.append(f"{check}: judged {len(found[check])} of {due}")
    return found, broken


def bundle_facts(build, probe, clap):
    """What the built files say of themselves, for judge_bundles: apart, so --prove can falsify one fact at a time."""
    facts = {"id": run([probe, "--id", clap]).stdout.split("\t")[0]}
    for ext in ("clap", "vst3", "component"):
        found = glob.glob(os.path.join(build, "assets", f"*.{ext}"))
        if len(found) != 1:
            facts[ext] = {"count": len(found)}
            continue
        info = plistlib.loads(pathlib.Path(found[0], "Contents", "Info.plist").read_bytes())
        facts[ext] = {"count": 1, "file": os.path.basename(found[0]).rsplit(".", 1)[0], "bundle": info.get("CFBundleIdentifier"),
                      "signed": run(["codesign", "--verify", "--deep", "--strict", found[0]]).returncode == 0,
                      "au": [f"{c.get('type')} {c.get('manufacturer')} {c.get('subtype')}" for c in info.get("AudioComponents", [])]}
    return facts


def judge_bundles(facts):
    """Against the identity the CLAP's file name claims. The source check can't see these: build.sh puts the AU's in by hand."""
    want = {f["file"]: f for f in FROZEN.values()}.get(facts["clap"].get("file"))
    if not want:
        return [f"the CLAP's file name, {facts['clap'].get('file')!r}, is no plug-in's in product_identity_check.py"], ""
    bad = [] if facts["id"] == want["clapId"] else [f"the CLAP says it is {facts['id']!r}, not {want['clapId']!r}"]
    for ext, suffix in (("clap", "clap"), ("vst3", "vst3"), ("component", "auv2")):
        f = facts[ext]
        if f["count"] != 1:
            bad.append(f"{f['count']} .{ext} bundles")
            continue
        if not f["signed"]:
            bad.append(f"{f['file']}.{ext}: its signature doesn't verify, so a host skips it")
        for what, got, due in (("file name", f["file"], want["file"]), ("bundle identifier", f["bundle"], f"{want['bundle']}.{suffix}"),
                               ("AU type and codes", f["au"], [f"aumu {want['au']}"] if ext == "component" else [])):
            if got != due:
                bad.append(f".{ext}: its {what} is {got!r}, not {due!r}")
    return bad, f"held to {want['clapId']}, AU aumu {want['au']}" if bad else f"CLAP, VST3 and AU signed, {want['clapId']}, AU aumu {want['au']}"


def sources():
    bad = []
    for name, cmd in (("leak gate", ["bash", "-c", ". .kit/kit-gates.sh; leak_gate"]), ("private names", ["python3", "tools/private_name_check.py"])):
        r = run(cmd, cwd=ROOT)
        if r.returncode:
            bad.append(f"{name}: " + (r.stdout + r.stderr).strip()[-600:])
    return bad


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("build", nargs="?", default=newest_build())
    ap.add_argument("--patch", action="append", default=[])
    ap.add_argument("--jobs", type=int, default=4)
    ap.add_argument("--plant", choices=PLANTS)
    ap.add_argument("--prove", action="store_true")
    ap.add_argument("--learn", action="store_true")
    a = ap.parse_args()
    started = time.time()
    probe = os.path.join(a.build or "", "preview-short-probe")
    claps = glob.glob(os.path.join(a.build or "", "assets", "*horde*.clap"))
    if not os.path.exists(probe) or not claps:
        print("short_check: no play build found; make one with tools/engine-preview/build.sh <engine commit> --play")
        return 2
    clap = claps[0]
    print(f"short_check: {a.build}")
    listed = run([probe, "--list", clap])
    names = dict(line.split("\t") for line in listed.stdout.splitlines())
    bank = list(names)
    if not bank:
        print("short_check: the plug-in wouldn't open: " + listed.stderr.strip())
        return 2
    patches = [os.path.abspath(p) if os.path.exists(p) else p for p in a.patch] or bank
    unknown = [p for p in patches if p not in bank and not os.path.isfile(p)]
    if unknown:
        print(f"short_check: neither a preset number (0 to {len(bank) - 1}) nor a file: {unknown}")
        return 2

    # The faults go in presets with a known level: on any other, "cut" and "quiet" have only the floor to be told by.
    recorded = [k for k, name in names.items() if name in known(KNOWN_LEVELS)][:2]
    if a.prove:
        if len(recorded) < 2:
            print("short_check: RED: known_levels.json lists fewer than two of this bank's presets, so nothing can be proved; --learn it")
            return 1
        bad = 0
        clean, broken = audio(probe, clap, recorded, names, 2)
        facts = bundle_facts(a.build, probe, clap)
        reds = [c for c in AUDIO if any(not ok for ok, _, _ in clean[c])] + judge_bundles(facts)[0]
        print(f"{'ok ' if not reds and not broken else 'RED'} unplanted: {'green' if not reds else reds} {broken or ''}")
        bad += bool(reds or broken)
        for plant, check in PLANTS.items():
            found, _ = audio(probe, clap, recorded, names, 2, plant)
            red = [(patch, text) for ok, patch, text in found[check] if not ok]
            caught = len({patch.removesuffix(" [chord]") for patch, _ in red}) == 2
            print(f"{'ok ' if caught else 'RED'} planted {plant:<14} {check} " + (f"is red: {red[0][1]}" if caught else "MISSED IT"), flush=True)
            bad += not caught
        legacy = "aumu LfTk Hsaw"
        for what, faulty in (("the legacy plug-in's AU codes", facts | {"component": facts["component"] | {"au": [legacy]}}),
                             ("another CLAP id", facts | {"id": "com.lifted-truck.hypersaw"}),
                             ("a broken signature", facts | {"vst3": facts["vst3"] | {"signed": False}}),
                             ("the preview's bundle identifier", facts | {"clap": facts["clap"] | {"bundle": "com.mindlathe.horde-engine-preview.clap"}})):
            caught = judge_bundles(faulty)[0]
            print(f"{'ok ' if caught else 'RED'} planted {what}: bundles " + (f"is red: {caught[0]}" if caught else "MISSED IT"))
            bad += not caught
        return 1 if bad else 0

    if a.learn:
        found, broken = audio(probe, clap, bank, names, a.jobs)
        clicks = {}
        for _, name, text in found["clicks"]:
            words = text.replace(";", "").split()
            clicks[name] = [int(words[0]), float(words[4])]
        if broken or len(clicks) != 2 * len(bank):
            print("short_check: not learned: " + "; ".join(broken))
            return 2
        heard = {name: levels(text) for _, name, text in found["sound"]}
        for path, table in ((KNOWN_CLICKS, {n: v for n, v in clicks.items() if v[0]}), (KNOWN_LEVELS, heard)):
            path.write_text("{\n" + ",\n".join(f" {json.dumps(n)}: {json.dumps(v)}" for n, v in sorted(table.items())) + "\n}\n", encoding="utf-8")
        print(f"short_check: levels of {len(heard)} presets, click events in {sum(v[0] > 0 for v in clicks.values())} of {len(clicks)} renders; "
              "read the diff of known_levels.json and known_clicks.json before committing them")
        return 0

    rep = Report()
    if a.plant:
        patches = recorded if len(recorded) == 2 else bank[:2]
    with ThreadPoolExecutor(3) as pool:
        side = [pool.submit(sources), pool.submit(lambda: judge_bundles(bundle_facts(a.build, probe, clap))), pool.submit(run, [probe, "--guard", clap])]
        found, broken = audio(probe, clap, patches, names, a.jobs, a.plant)
        src, (bun, bundle_line), guard = [s.result() for s in side]
    figures = {
        "sound": lambda f: f"quietest held {min(min(levels(r[2])) for r in f):.1f} dBFS, {sum(r[1] not in known(KNOWN_LEVELS) for r in f)} with no known level",
        "loudness": lambda f: "loudest " + max(f, key=lambda r: float(r[2].split()[1]) if r[2].startswith("peak") else 1e9)[2],
        "clicks": lambda f: f"{sum(int(r[2].split()[0]) for r in f if r[2][0].isdigit())} events, all known (in a chord only a big one shows)",
    }
    for check in AUDIO:
        f = found[check]
        bad = [f"{patch}: {what}" for ok, patch, what in f if not ok] + [b for b in broken if check == AUDIO[0] or b.startswith(check)]
        rep.add(check, bad, f"{len(patches)} patches" + ("" if bad or check not in figures else ", " + figures[check](f)))
    g = rows(guard.stdout)
    rep.add("guard", [r[2] for r in g if r[1] != "ok"] + ([] if g and guard.returncode in (0, 1) else [f"the probe stopped with {guard.returncode}"]), f"{len(g)} checks")
    rep.add("bundles", bun, bundle_line)
    rep.add("sources", src, "the leak gate and the private name check")

    cpu = {}
    if not a.plant:   # alone: what runs beside it would be counted in the time
        load = os.getloadavg()[0]
        ran = run([probe, "--cpu", clap, *patches])
        for _, _, patch, text in rows(ran.stdout):
            w = text.split()
            cpu.setdefault(w[1], {})[patch] = {w[i]: float(w[i + 1]) for i in range(2, len(w), 2)}
        parts = []
        for voices, by in cpu.items():
            ins = {p: v["instructions_per_sample"] for p, v in by.items()}
            worst = max(ins, key=ins.get)
            parts.append(f"{voices} voices: median {statistics.median(ins.values()):.0f} instructions a sample, "
                         f"{statistics.median(v['core_percent'] for v in by.values()):.1f} % of a core; most {ins[worst]:.0f}, {by[worst]['core_percent']:.1f} % ({worst})"
                         + (f", {quiet} patches with fewer sounding" if (quiet := sum(v["sounding"] < int(voices) for v in by.values())) else ""))
        rep.add("cpu", [] if len(cpu) == 2 and ran.returncode == 0 else [f"the count stopped with {ran.returncode}: {ran.stderr[-300:]}"], "; ".join(parts)
                + f" (load {load:.0f}{': the share is inflated, read the instructions' if load > 4 else ''})")
        json.dump({"clap": os.path.basename(clap), "checks": rep.lines, "cpu": cpu, "load": load, "seconds": round(time.time() - started, 1)},
                  open(os.path.join(a.build, "short-check.json"), "w", encoding="utf-8"), indent=1)
    print(f"short_check: {'GREEN' if not rep.red else 'RED: ' + ', '.join(rep.red)}, {len(patches)} patches, {time.time() - started:.0f} s")
    return 1 if rep.red else 0


if __name__ == "__main__":
    sys.exit(main())
