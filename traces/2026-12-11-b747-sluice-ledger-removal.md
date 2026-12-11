# 2026-12-11 — B747: the 2026-12-10 Sluice hold ledger entries removed

**What changed.** ROADMAP B747 records the human's ruling ("Draft the row, remove today's entries", 2026-12-11) and the
removal it authorised: 14,013 entries dated 2026-12-10 taken out of the untracked never-credit ledger
(`local/sluice-hold-ledger.json` in the main checkout), listed by hash in `local/sluice-hold-removed-2026-12-11.json`
(sha256 8b7960c7cc26cfc959ffba8f6c1b7318794ad80caf0c20dbfe8cdc92d3742eb4).

**Why.** The lead ran `./verify fast` in the root checkout on 2026-12-10 without moving the `local/sluice` link aside;
`sluice_hold_check` ran and ledgered every failing window. The ledger allows removal only on a human ruling in a
ROADMAP row naming hash and reason; this row is that record.

**Evidence.** Before: 14,201 entries, 14,013 dated 2026-12-10, all reason "failed 2026-12-10" (13,809 from
docs/design/sluice-gui-lab.html). After: 188 entries, none dated 2026-12-10. The lead's next run, with the link moved
aside, printed "7 gates recorded, 1 skipped: sluice_hold" and left the ledger byte-identical.

**Verify.** ./verify fast on this branch (a worktree with no local/sluice link): recorded in the PR.
