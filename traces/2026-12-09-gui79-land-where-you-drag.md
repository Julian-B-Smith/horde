# 2026-12-09 — GUI-79: with the morph on, an edit lands where you drag (by weight), both rules switchable (provisional, flagged)

**What changed.**
- `docs/design/gui3/device.js`: `D.lands(key)` and `D.land(key, d, o)`, the weighted share of an edit across the
  corners (ADR-109's continuous answer), with clamping, locked corners skipped and a gesture's start passed in.
- `docs/design/gui3.html`: `write()` lands a control's edit to its editing corner when the morph is on and no corner is
  pinned, never a write from the Morph page's grid. A drag measures from its start. Both reset paths bring what you
  hear home. A Settings › Interface switch, "Edits land where you drag (morph on)", turns it off and restores the
  owner-corner rule. There is a new self-check, "Land where you drag (GUI-79)", with a must-fail control.
- Records: GUI-79 in DECISIONS.md, GB45, GN-64 in ENGINE-NEEDS.md, and the ledger's `not_design` and `engine_impact`
  entries.

**Why.** The human, asked from the job demo (GUI-78 A4): "Land where I drag", then "Yes, in GUI 3 too". Asked about
ADR-109's weighted spread against the demo's even one: "By weight (Recommended)". Then: "Let's also flag the morph drag
discrepancy because I think this new system contradicts my original plan and I want to test both versions later".

**Evidence consulted.** ADR-109 and its amendments in DECISIONS.md, read before building. `device.js` heard() and
reown(). The bundle's Session.editing and its knob (the arc draws the heard value, the dot the editing corner). The
Morph page's self-check, which caught the first draft letting a grid cell land.

**Verify.** `gui3_browser_check` GREEN (96 self-checks before the switch); final `./verify fast` in the PR.
