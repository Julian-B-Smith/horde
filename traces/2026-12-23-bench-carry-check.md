# 2026-12-23 — The bench carry check, and where Cooperator's lab went (B762, B14)

- **Queue item:** ROADMAP B762 (ADR-436): edits made on the web bench must reach the real GUI, not be forgotten there.
- **What changed:** `tools/bench_carry_check.py`, wired into `./verify`. It fails when a web-bench ruling has no entry
  in the `bench_carry` map of `docs/design/design-ledger.json` saying what becomes of it in GUI 3.
- **Also:** the COOPERATOR section of ROADMAP (B14, PARKED) says its lab is retired and gives the command that reads it
  from the archive tag. The GUI session deletes the file (ADR-436 R5).
- **Waits on:** the `bench_carry` map, which the GUI session writes after "Make blendable" merges. Until the map is on
  main this check is red, so this branch can't open as a PR.
- **Verify:** not run in full yet, for that reason.
