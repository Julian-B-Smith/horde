# 2026-12-23: carry records for the web bench (GUI-99, ADR-436, B762)

- **What:** `bench_carry` added to `docs/design/design-ledger.json`, one entry per ruling from GUI-78 on and per numbered
  amendment (two amendments are split into lettered keys). GUI-89's ledger note and engine line corrected.
- **Why:** ADR-436: bench edits reach GUI 3 only if someone carries them, and no gate noticed one that nobody carried.
- **Evidence:** each fate was read from the ruling's own text in `DECISIONS.md`; the lead's `bench_carry_check.py` (its local
  branch at 798dd0a7) was run against this branch joined with GUI-98's (result in the PR).
- **Not verified:** the check is not wired yet, so `./verify` does not read these records until the lead's PR lands. The
  `GUI-98` key names a ruling that arrives with the lab deletion PR.
- **Verify:** `./verify fast` (result and hash in the PR).
