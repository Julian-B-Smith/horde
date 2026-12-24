# 2026-12-23 — The bench carry check, and where Cooperator's lab went (B762, B14)

- **Queue item:** ROADMAP B762 (ADR-436): edits made on the web bench must reach the real GUI, not be forgotten there.
- **What changed:** `tools/bench_carry_check.py`, wired into `./verify`. It fails when a web-bench ruling has no entry
  in the `bench_carry` map of `docs/design/design-ledger.json` saying what becomes of it in GUI 3.
- **Also:** the COOPERATOR section of ROADMAP (B14, PARKED) says its lab is retired and gives the command that reads it
  from the archive tag. The GUI session deletes the file (ADR-436 R5).
- **After reviewing the GUI session's first map** (51 fates, one reader per lens and a second told to refute): ten were
  wrong or incomplete and went back to that session. Two changes came here. A wait must name a B, GB or GN row, or the
  human, because the check reads DONE from rows and a ruling is never DONE (GUI-88 waited on ADR-430 alone). And B751's
  acceptance gains the port into GUI 3, which it could have closed without.
- **Order:** it merges after the map (GUI-99), which is on main since 2026-12-24 UTC.
- **Verify:** `./verify fast` exit 0 on this tree joined from its parts before they merged, and again on this branch's
  last commit (the receipt is in the PR). The check: 44 clauses, 3 carried, 33 waiting, 12 demo only, 6 not bench.
