#!/usr/bin/env python3
"""engine2_heard_check -- three faults the human heard in the old engine, judged on the new one, each with its plants (B761).

WIRED: ./verify full (right after engine2_fuzz_check, on the same export and build)

  python3 tools/engine2_heard_check.py

WHY. h2/ went, and three of its checks guarded faults the human heard. ADR-436 R2: none is dropped until its replacement
exists and fires on a plant. ADR-426 ruling 15 points HG-24's checks at the new engine. This stands in for
its steal fade, output headroom and spread ramp checks. It runs tools/engine2_fuzz/heard.cpp: the public
API only, seeded, no clock, 44.1 and 48 kHz.

1 STEAL (B459, "very clicky"; VO-2, VO-3). Triads and a fast line that take 7 or 12 voices, on item 10's plain saw and on
a pad (two oscillators of nine and seven members, the sub and noise; those three kinds have a gain loop each). What must
sound is rendered by the same engine with 64 voices, where nothing is taken: the notes taken at one moment alone, times
C.0's fade over 5 ms, plus every other note, the late ones struck and released late. The output must be that sum at every
sample: inside a fade within item 10.3's allowance, elsewhere within 1e-6 (10.3's number, which it allows inside the fade
alone). The new notes start at or under its 0.005, read on that reference. Two block plans give the same bits; no held note
is taken while a released one sounds.
2 HEADROOM (B486, B489, "brief clipping"; QS-5). OU-2's chord at the default level on six sounds with no blade: under
0 dBFS, and heard. QS-5 is ratified for the bank's presets; these sounds are held to the same line.
3 SPREAD STEPS (B460, B485; BL-17, SW-16). At Motion grain 0 every wandering spread value fed to oscillator 1's first blade
moves by equal shares across the control interval, within item 10.b10's 1e-9, its boundary samples included. The sound at C2
is read too, against two controls in the same run: nearer to the note whose spreads stand still than to Motion grain 1.
Both are read in Sync and in FM reset. The engine ramps the spreads in three places: for Sync (the default mode, and the pad
the human heard), for the other modes, and in the general routine, which FM reset reaches wherever a window opens. The Sync
rows never read that last one, and a step planted there turns FM reset's value rows red, not its sound rows.

PLANTS, every run: PLANTS below. No fault can be put into the engine from outside, so the steal's cut, short ramp and early
start are summed from the engine's own separate renders, and the taken held note is an engine that is not told of the
line's note-offs. Four times the level is out.level at +12.04 dB. Motion grain 1 steps by design: it is the spread's control.

LIMITS. This Mac only: where there is no engine repo this prints SKIPPED. One engine commit; run it again when the pin
moves and at S7, when the blades leave and the wavetable's frame spread takes the place of the three kSpread tables
(until then an engine without blades is RED here, never green). A new note is compared with the same note struck on a free
voice, so a click in every note's own onset is not seen (QS-4, item 9). Not covered: mono, legato, the pedal, the voice cap
and its cull (a cull that cuts a note dead reads green here),
a voice taken twice, which released note is taken (VO-2: the quietest), Retrigger off (SW-10), streams, blades under a
steal, the bank's presets, rotate spread, the five other blade modes and mirrors by themselves, spreads on the second blade
or oscillator 2, the quantized cut's jumps (B487), and clipping after the engine. The sound row is coarse: it fires only past
halfway to Motion grain 1; the values are the proof.
"""
import re
import sys

from engine2_fuzz_check import run_program   # one export, one build, one skip rule

RATES = ("44100 Hz", "48000 Hz")
STEALS = [f"{patch}, {score}" for patch in ("plain", "pad")
          for score in ("8 voices, some taken", "3 voices, tails", "3 voices, all held", "a line over a held chord")]
SOUNDS = ["default", "osc 2 added", "sub added", "noise added", "every source on", "nine locked members"]
SPREADS = [f"{name}, {mode}" for mode in ("Sync", "FM reset") for name in ("position", "width", "depth", "shape", "FM index", "cut", "heard")]
ROWS = [f"{part} {name}, {rate}" for rate in RATES for part, names in (("steal", STEALS), ("headroom", SOUNDS), ("spread", SPREADS)) for name in names]
STEAL_PLANTS = {"a cut with no ramp": "fade", "a ramp that stops at a sixteenth": "fade", "new notes one sample early": "start",
                "new notes heard from 20 ms into their attack": "silence", "a note one sample late in the other block plan": "bits",
                "a wait two samples too long": "wait", "a pool that is never full": "empty", "a taken held note": "held"}
PLANTS = {   # plant: the judge it must turn red
    **{f"{name}, {patch}, {STEALS[3 if by == 'held' else 0].split(', ', 1)[1]}, 44100 Hz": by for name, by in STEAL_PLANTS.items()
       for patch in (("plain", "pad") if by in ("fade", "start", "held") else ("plain",))},
    **{f"four times the level, {name}, {rate}": "headroom" for name in SOUNDS for rate in RATES},
    **{f"Motion grain 1, {name}, {rate}": "spread" for name in SPREADS for rate in RATES}}


def judge(rc, text):
    """What is wrong with a run, from its own lines: a line that is missing is red, whatever the program said."""
    bad = [f"the program exited {rc}"] if rc != 0 else []
    bad += [f"no green line for {name}" for name in ROWS if f"\n{name}: ok -- " not in "\n" + text]
    bad += [f"the plant did not fire: {name}" for name, by in PLANTS.items()
            if not re.search(rf"^plant {re.escape(name)}: FIRED (?:[a-z]+ )*{by} (?:[a-z]+ )*-- ", text, re.M)]
    return bad + ([] if text.endswith("\nengine2_heard: GREEN\n") else ["no green verdict line"])


def main():
    ran = run_program("engine2_heard_check", "engine2_heard")
    if isinstance(ran, int):
        return ran
    rc, text, engine = ran
    print(text, end="")
    bad = judge(rc, text)
    for b in bad:
        print(f"engine2_heard_check: RED  {b}")
    print(f"engine2_heard_check: {'RED' if bad else 'GREEN'} ({len(ROWS)} rows and {len(PLANTS)} plants on engine {engine[:10]})")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
