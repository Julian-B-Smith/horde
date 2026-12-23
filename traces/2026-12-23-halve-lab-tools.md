# 2026-12-23 — Halving, batch 3: the five tools that read mod-lab and feedback-lab (B760)

- **Queue item:** ROADMAP B760, the safe list of ADR-436 ruling 3 (the human, 2026-12-23, by poll: "Yes, all of it"),
  group "mod-lab and feedback-lab with their five tools". The tools go first, because each reads its lab by path; the GUI
  session deletes the two labs after this merges (ADR-436 R5).
- **Deleted, 672 lines:** `tools/feedback_scan.mjs` and, in `tools/labharness/`, `modlab_probe.mjs`, `modlab_reach.mjs`,
  `modlab_sweep.mjs`, `modlab_sweep_report.mjs`.
- **Changed with them:** their five rows in `tools/labharness/sandboxed_node.mjs`, and the two comments that named
  `feedback_scan.mjs` (`reverb_check`, `station_check`).
- **Added:** `docs/design-system/support.js` in `ALLOWED_FILES` of `tools/serve_labs.py`. The GUI session will point
  `docs/design/logo/text-distortion-reference.dc.html` at that copy when it deletes the identical one beside it, and the
  lab server would refuse it otherwise. The server already serves the same bytes from `docs/design/logo/`.

**What can no longer be measured.** The 216-routing sweep of the old modulation lab, its range check, and the feedback
lab's 29-configuration scan. All were run by hand; no gate, workflow or live tool called them. Promoting the sweep to a
gate (B15) was superseded by ADR-395. The results stay in ROADMAP and in
`docs/reports/2026-08-05-mod-matrix-sweep.html`, which nothing regenerates now.

**Evidence.** Each name was grepped over the tracked tree at `40fbc3dc`. Outside traces, what is left is history in
ROADMAP and an audit, and comments in `mod-lab.html` and `mod-matrix-lab.html`, which are the GUI session's.

**Waits on:** the archive tag (ADR-436 R1). `git show archive-2026-12-23:tools/feedback_scan.mjs` must work first.
